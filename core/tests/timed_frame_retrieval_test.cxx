
#include "retrace/concurrency/bounded_frame_queue.hxx"
#include "retrace/concurrency/frame_pipeline.hxx"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <opencv2/core.hpp>

namespace {

using namespace std::chrono_literals;

using retrace::bounded_frame_queue;
using retrace::Frame;
using retrace::frame_pipeline;
using retrace::frame_pop_status;
using retrace::IFrameSource;

bool expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';

        return false;
    }

    std::cout << "[PASS] " << message << '\n';

    return true;
}

Frame makeFrame(std::uint64_t sequenceNumber) {
    const cv::Mat image(3, 4, CV_8UC3, cv::Scalar(255, 0, 0));

    return Frame(image, sequenceNumber, Frame::Clock::now());
}

class acquisition_gate final {
  public:
    void open() {
        {
            std::lock_guard lock(m_mutex);

            m_open = true;
        }

        m_condition.notify_all();
    }

    [[nodiscard]] bool wait() {
        std::unique_lock lock(m_mutex);

        return m_condition.wait_for(lock, 5s, [this]() { return m_open; });
    }

  private:
    std::mutex m_mutex;

    std::condition_variable m_condition;

    bool m_open{};
};

class gated_frame_source final : public IFrameSource {
  public:
    explicit gated_frame_source(acquisition_gate& gate) : m_gate{gate} {
    }

    [[nodiscard]] std::optional<Frame> read() override {
        if (m_delivered) {
            return std::nullopt;
        }

        if (!m_gate.wait()) {
            throw std::runtime_error{"Acquisition gate timed out"};
        }

        m_delivered = true;

        return makeFrame(42);
    }

    [[nodiscard]] bool is_open() const override {
        return true;
    }

  private:
    acquisition_gate& m_gate;

    bool m_delivered{};
};

class synthetic_frame_source final : public IFrameSource {
  public:
    explicit synthetic_frame_source(std::uint64_t frameCount,
                                    std::optional<std::uint64_t> failAt = std::nullopt)
        : m_frameCount{frameCount}, m_failAt{failAt} {
    }

    [[nodiscard]] std::optional<Frame> read() override {
        if (m_failAt && m_nextSequence == *m_failAt) {
            throw std::runtime_error{"Simulated timed acquisition failure"};
        }

        if (m_nextSequence >= m_frameCount) {
            return std::nullopt;
        }

        auto frame{makeFrame(m_nextSequence)};

        ++m_nextSequence;

        return frame;
    }

    [[nodiscard]] bool is_open() const override {
        return true;
    }

  private:
    const std::uint64_t m_frameCount;

    const std::optional<std::uint64_t> m_failAt;

    std::uint64_t m_nextSequence{};
};

bool testEmptyQueueTimeout() {
    bounded_frame_queue queue{2};

    auto result{queue.popFor(10ms)};

    bool success{true};

    success &=
        expect(result.status == frame_pop_status::timeout, "Empty open queue reports timeout");

    success &= expect(!result.frame.has_value(), "Timeout contains no frame");

    success &= expect(!queue.is_closed(), "Timeout does not close the queue");

    queue.close();

    return success;
}

bool testAvailableFrame() {
    bounded_frame_queue queue{2};

    bool success{true};

    auto frame{makeFrame(17)};

    const auto* buffer{frame.image().data};

    success &= expect(queue.push(std::move(frame)), "Frame is accepted before timed retrieval");

    auto result{queue.popFor(0ms)};

    success &= expect(result.status == frame_pop_status::frame,
                      "Available frame is returned with zero timeout");

    success &= expect(result.frame && result.frame->sequence_number() == 17,
                      "Timed retrieval preserves sequence number");

    success &= expect(result.frame && result.frame->image().data == buffer,
                      "Timed retrieval transfers original image buffer");

    success &= expect(queue.size() == 0, "Timed retrieval removes frame from queue");

    queue.close();

    return success;
}

bool testClosedEmptyQueue() {
    bounded_frame_queue queue{2};

    queue.close();

    auto result{queue.popFor(0ms)};

    bool success{true};

    success &=
        expect(result.status == frame_pop_status::closed, "Closed empty queue reports closure");

    success &= expect(!result.frame.has_value(), "Closed result contains no frame");

    return success;
}

bool testClosedQueueDrain() {
    bounded_frame_queue queue{2};

    bool success{true};

    success &= expect(queue.push(makeFrame(10)), "First pending frame is accepted");

    success &= expect(queue.push(makeFrame(11)), "Second pending frame is accepted");

    queue.close();

    auto first{queue.popFor(0ms)};
    auto second{queue.popFor(0ms)};
    auto third{queue.popFor(0ms)};

    success &= expect(first.status == frame_pop_status::frame && first.frame &&
                          first.frame->sequence_number() == 10,
                      "Closed queue preserves first buffered frame");

    success &= expect(second.status == frame_pop_status::frame && second.frame &&
                          second.frame->sequence_number() == 11,
                      "Closed queue preserves FIFO ordering");

    success &= expect(third.status == frame_pop_status::closed && !third.frame,
                      "Closure is reported after all frames are drained");

    return success;
}

bool testConsumerClosure() {
    bounded_frame_queue queue{1};

    auto consumer{std::async(std::launch::async, [&queue]() { return queue.popFor(5s); })};

    queue.close();

    auto result{consumer.get()};

    return expect(result.status == frame_pop_status::closed && !result.frame,
                  "Timed consumer observes queue closure");
}

bool testConsumerReceivesFrame() {
    bounded_frame_queue queue{1};

    auto consumer{std::async(std::launch::async, [&queue]() { return queue.popFor(5s); })};

    bool success{true};

    try {
        success &= expect(queue.push(makeFrame(99)), "Producer inserts frame for timed consumer");
    } catch (...) {
        queue.close();

        throw;
    }

    auto result{consumer.get()};

    success &= expect(result.status == frame_pop_status::frame && result.frame &&
                          result.frame->sequence_number() == 99,
                      "Timed consumer receives published frame");

    queue.close();

    return success;
}

bool testPipelineTemporaryTimeout() {
    acquisition_gate gate;

    frame_pipeline pipeline{std::make_unique<gated_frame_source>(gate), 2};

    auto unavailable{pipeline.nextFrameFor(10ms)};

    // Release acquisition before making assertions.
    gate.open();

    bool success{true};

    success &= expect(unavailable.status == frame_pop_status::timeout && !unavailable.frame,
                      "Delayed acquisition reports timeout instead of EOF");

    auto available{pipeline.nextFrameFor(5s)};

    success &= expect(available.status == frame_pop_status::frame && available.frame &&
                          available.frame->sequence_number() == 42,
                      "Pipeline delivers frame after temporary timeout");

    auto ended{pipeline.nextFrameFor(5s)};

    success &= expect(ended.status == frame_pop_status::closed && !ended.frame,
                      "Pipeline reports EOF after source completes");

    auto repeated{pipeline.nextFrameFor(0ms)};

    success &= expect(repeated.status == frame_pop_status::closed && !repeated.frame,
                      "Repeated timed reads preserve EOF");

    return success;
}

bool testPipelineOrdering() {
    constexpr std::uint64_t FrameCount{1000};

    frame_pipeline pipeline{std::make_unique<synthetic_frame_source>(FrameCount), 4};

    std::uint64_t received{};

    bool ordered{true};
    bool validImages{true};
    bool withinCapacity{true};
    bool ended{false};
    bool invalidResult{false};

    const auto deadline{Frame::Clock::now() + 5s};

    while (Frame::Clock::now() < deadline) {
        auto result{pipeline.nextFrameFor(10ms)};

        if (result.status == frame_pop_status::timeout) {
            if (result.frame) {
                invalidResult = true;
                break;
            }

            continue;
        }

        if (result.status == frame_pop_status::closed) {
            ended = !result.frame.has_value();
            break;
        }

        if (!result.frame) {
            invalidResult = true;
            break;
        }

        ordered &= result.frame->sequence_number() == received;

        validImages &= !result.frame->empty() && result.frame->width() == 4 &&
                       result.frame->height() == 3 && result.frame->channels() == 3;

        withinCapacity &= pipeline.queuedFrames() <= pipeline.capacity();

        ++received;
    }

    pipeline.stop();

    bool success{true};

    success &= expect(ended, "Timed pipeline reaches end of stream");

    success &= expect(!invalidResult, "Timed pipeline returns consistent result states");

    success &= expect(received == FrameCount, "Timed pipeline transfers all 1000 frames");

    success &= expect(ordered, "Timed pipeline preserves FIFO ordering");

    success &= expect(validImages, "Timed pipeline preserves valid image data");

    success &= expect(withinCapacity, "Timed pipeline respects queue capacity");

    success &= expect(pipeline.queuedFrames() == 0, "Timed pipeline drains completely");

    return success;
}

bool testPipelineExceptionPropagation() {
    frame_pipeline pipeline{std::make_unique<synthetic_frame_source>(10, 2), 4};

    auto first{pipeline.nextFrameFor(5s)};
    auto second{pipeline.nextFrameFor(5s)};

    bool success{true};

    success &= expect(first.status == frame_pop_status::frame && first.frame &&
                          first.frame->sequence_number() == 0,
                      "Timed pipeline preserves first frame before failure");

    success &= expect(second.status == frame_pop_status::frame && second.frame &&
                          second.frame->sequence_number() == 1,
                      "Timed pipeline preserves second frame before failure");

    bool propagated{false};

    try {
        [[maybe_unused]] auto result{pipeline.nextFrameFor(5s)};
    } catch (const std::runtime_error& error) {
        propagated = std::string_view{error.what()} == "Simulated timed acquisition failure";
    }

    success &= expect(propagated, "Timed retrieval propagates background exception");

    success &=
        expect(pipeline.queuedFrames() == 0, "Timed pipeline drains before propagating failure");

    return success;
}

} // namespace

int main() {
    bool success{true};

    try {
        success &= testEmptyQueueTimeout();
        success &= testAvailableFrame();
        success &= testClosedEmptyQueue();
        success &= testClosedQueueDrain();
        success &= testConsumerClosure();
        success &= testConsumerReceivesFrame();
        success &= testPipelineTemporaryTimeout();
        success &= testPipelineOrdering();
        success &= testPipelineExceptionPropagation();

    } catch (const std::exception& error) {
        std::cerr << "[ERROR] " << error.what() << '\n';

        return 1;
    }

    return success ? 0 : 1;
}
