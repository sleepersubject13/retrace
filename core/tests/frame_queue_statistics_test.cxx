
#include "retrace/concurrency/bounded_frame_queue.hxx"
#include "retrace/concurrency/frame_pipeline.hxx"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <thread>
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

Frame makeFrame(std::uint64_t sequence,
                Frame::Clock::duration age = Frame::Clock::duration::zero()) {
    const cv::Mat image{3, 4, CV_8UC3, cv::Scalar(255, 0, 0)};

    return Frame{image, sequence, Frame::Clock::now() - age};
}

class synthetic_frame_source final : public IFrameSource {
  public:
    explicit synthetic_frame_source(std::uint64_t frameCount) : m_frameCount{frameCount} {
    }

    [[nodiscard]] std::optional<Frame> read() override {
        if (m_sequence >= m_frameCount) {
            return std::nullopt;
        }

        auto frame{makeFrame(m_sequence)};

        ++m_sequence;

        return frame;
    }

    [[nodiscard]] bool is_open() const override {
        return true;
    }

  private:
    const std::uint64_t m_frameCount;

    std::uint64_t m_sequence{};
};

bool testInitialStatistics() {
    bounded_frame_queue queue{4};

    const auto statistics{queue.statistics()};

    bool success{true};

    success &= expect(statistics.capacity == 4, "Statistics report configured capacity");

    success &= expect(statistics.current_size == 0 && statistics.high_water_mark == 0,
                      "Initial queue occupancy is zero");

    success &= expect(statistics.frames_enqueued == 0 && statistics.frames_dequeued == 0 &&
                          statistics.frames_dropped == 0,
                      "Initial frame counters are zero");

    success &= expect(statistics.queued_bytes == 0 && statistics.peak_queued_bytes == 0,
                      "Initial queued memory is zero");

    success &= expect(statistics.average_frame_latency().count() == 0.0 &&
                          statistics.average_producer_wait().count() == 0.0,
                      "Empty statistics produce zero averages");

    return success;
}

bool testQueueOccupancy() {
    bounded_frame_queue queue{4};

    constexpr std::size_t FrameBytes{36};

    bool success{true};

    success &= expect(queue.push(makeFrame(0)), "First frame is accepted");

    success &= expect(queue.push(makeFrame(1)), "Second frame is accepted");

    success &= expect(queue.push(makeFrame(2)), "Third frame is accepted");

    const auto fullStatistics{queue.statistics()};

    success &= expect(fullStatistics.frames_enqueued == 3, "Enqueued frame counter is accurate");

    success &= expect(fullStatistics.current_size == 3 && fullStatistics.high_water_mark == 3,
                      "Queue occupancy and high-water mark are accurate");

    success &= expect(fullStatistics.queued_bytes == FrameBytes * 3 &&
                          fullStatistics.peak_queued_bytes == FrameBytes * 3,
                      "Queued pixel memory is accurate");

    success &= expect(fullStatistics.occupancy_percentage() == 75.0,
                      "Queue occupancy percentage is accurate");

    auto first{queue.pop()};

    auto second{queue.popFor(0ms)};

    success &=
        expect(first && first->sequence_number() == 0, "Blocking retrieval remains functional");

    success &= expect(second.status == frame_pop_status::frame && second.frame &&
                          second.frame->sequence_number() == 1,
                      "Timed retrieval remains functional");

    const auto partialStatistics{queue.statistics()};

    success &= expect(partialStatistics.frames_dequeued == 2 && partialStatistics.current_size == 1,
                      "Both retrieval APIs update statistics");

    success &= expect(partialStatistics.queued_bytes == FrameBytes,
                      "Queued memory decreases after retrieval");

    success &= expect(partialStatistics.high_water_mark == 3 &&
                          partialStatistics.peak_queued_bytes == FrameBytes * 3,
                      "Peak statistics survive decreasing occupancy");

    queue.close();

    auto third{queue.popFor(0ms)};

    success &= expect(third.status == frame_pop_status::frame && third.frame &&
                          third.frame->sequence_number() == 2,
                      "Closed queue delivers remaining frame");

    const auto drainedStatistics{queue.statistics()};

    success &= expect(drainedStatistics.current_size == 0 && drainedStatistics.queued_bytes == 0,
                      "Drained queue reports zero occupancy and memory");

    success &= expect(drainedStatistics.frames_enqueued == drainedStatistics.frames_dequeued,
                      "Frame accounting balances after draining");

    return success;
}

bool testTimeoutAndRejectionStatistics() {
    bounded_frame_queue queue{2};

    const auto first{queue.popFor(0ms)};
    const auto second{queue.popFor(5ms)};

    bool success{true};

    success &= expect(first.status == frame_pop_status::timeout &&
                          second.status == frame_pop_status::timeout,
                      "Empty open queue returns timed-out results");

    success &= expect(queue.statistics().retrieval_timeouts == 2,
                      "Timeout counter records both expired retrievals");

    queue.close();

    const auto closed{queue.popFor(0ms)};

    success &= expect(closed.status == frame_pop_status::closed, "Closed queue reports closure");

    success &= expect(queue.statistics().retrieval_timeouts == 2,
                      "Closure does not increase timeout counter");

    auto frame{makeFrame(7)};

    const auto* originalBuffer{frame.image().data};

    success &= expect(!queue.push(std::move(frame)), "Closed queue rejects new frames");

    const auto statistics{queue.statistics()};

    success &= expect(statistics.rejected_pushes == 1, "Rejected insertion is counted");

    success &= expect(statistics.frames_enqueued == 0 && statistics.frames_dropped == 0,
                      "Rejected insertion is not counted as accepted or dropped");

    success &= expect(frame.image().data == originalBuffer,
                      "Rejected insertion preserves caller ownership");

    return success;
}

bool testLatencyStatistics() {
    bounded_frame_queue queue{2};

    bool success{true};

    success &= expect(queue.push(makeFrame(0, 10ms)), "First timestamped frame is accepted");

    success &= expect(queue.push(makeFrame(1, 20ms)), "Second timestamped frame is accepted");

    auto first{queue.pop()};
    auto second{queue.popFor(0ms)};

    success &= expect(first.has_value() && second.frame.has_value(),
                      "Both timestamped frames are retrieved");

    const auto statistics{queue.statistics()};

    success &=
        expect(statistics.total_frame_latency >= 30ms, "Total latency includes both frame ages");

    success &= expect(statistics.maximum_frame_latency >= 20ms,
                      "Maximum latency includes the older frame");

    success &= expect(statistics.average_frame_latency() >= 15ms,
                      "Average frame latency is calculated correctly");

    success &= expect(statistics.maximum_frame_latency >= statistics.average_frame_latency(),
                      "Maximum latency is not below average latency");

    queue.close();

    return success;
}

bool testProducerBackpressure() {
    bounded_frame_queue queue{1};

    bool success{true};

    success &= expect(queue.push(makeFrame(0)), "Initial frame fills the queue");

    bool producerAccepted{false};

    std::exception_ptr workerFailure{};

    std::jthread producer{[&queue, &producerAccepted, &workerFailure]() {
        try {
            producerAccepted = queue.push(makeFrame(1));
        } catch (...) {
            workerFailure = std::current_exception();
        }
    }};

    const auto deadline{Frame::Clock::now() + 5s};

    bool producerWaitObserved{false};

    while (Frame::Clock::now() < deadline) {
        if (queue.statistics().producer_wait_count > 0) {
            producerWaitObserved = true;

            break;
        }

        std::this_thread::sleep_for(1ms);
    }

    success &= expect(producerWaitObserved, "Full queue records producer backpressure");

    if (!producerWaitObserved) {
        queue.close();

        producer.join();

        if (workerFailure) {
            std::rethrow_exception(workerFailure);
        }

        return false;
    }

    // Ensure the completed wait has a measurable duration.
    std::this_thread::sleep_for(5ms);

    auto first{queue.pop()};

    producer.join();

    if (workerFailure) {
        std::rethrow_exception(workerFailure);
    }

    success &= expect(first && first->sequence_number() == 0,
                      "Consumer frees capacity for blocked producer");

    success &= expect(producerAccepted, "Blocked producer resumes successfully");

    auto second{queue.popFor(0ms)};

    success &= expect(second.status == frame_pop_status::frame && second.frame &&
                          second.frame->sequence_number() == 1,
                      "Resumed producer publishes its frame");

    const auto statistics{queue.statistics()};

    success &= expect(statistics.producer_wait_count == 1, "Producer wait count is accurate");

    success &=
        expect(statistics.producer_wait_time > 0ms, "Completed producer wait duration is recorded");

    success &= expect(statistics.average_producer_wait() == statistics.producer_wait_time,
                      "Average wait equals total wait for one wait");

    success &=
        expect(statistics.high_water_mark == 1, "Backpressure does not exceed queue capacity");

    queue.close();

    return success;
}

bool testPipelineStatistics() {
    constexpr std::uint64_t FrameCount{1000};

    frame_pipeline pipeline{std::make_unique<synthetic_frame_source>(FrameCount), 4};

    std::uint64_t received{};

    bool ordered{true};

    bool consistent{true};

    bool ended{false};

    const auto deadline{Frame::Clock::now() + 5s};

    while (Frame::Clock::now() < deadline) {
        auto result{pipeline.nextFrameFor(10ms)};

        const auto statistics{pipeline.statistics()};

        consistent &=
            statistics.frames_enqueued == statistics.frames_dequeued + statistics.frames_dropped +
                                              static_cast<std::uint64_t>(statistics.current_size);

        consistent &= statistics.current_size <= statistics.capacity;

        consistent &= statistics.queued_bytes == statistics.current_size * 36;

        if (result.status == frame_pop_status::timeout) {
            continue;
        }

        if (result.status == frame_pop_status::closed) {
            ended = true;

            break;
        }

        if (!result.frame) {
            consistent = false;

            break;
        }

        ordered &= result.frame->sequence_number() == received;

        ++received;
    }

    pipeline.stop();

    const auto statistics{pipeline.statistics()};

    bool success{true};

    success &= expect(ended, "Instrumented pipeline reaches end of stream");

    success &= expect(received == FrameCount, "Instrumented pipeline delivers all frames");

    success &= expect(ordered, "Instrumentation preserves FIFO ordering");

    success &= expect(consistent, "Concurrent statistics snapshots remain consistent");

    success &=
        expect(statistics.frames_enqueued == FrameCount && statistics.frames_dequeued == FrameCount,
               "Final pipeline frame counters are accurate");

    success &= expect(statistics.frames_dropped == 0, "Blocking queue does not drop frames");

    success &= expect(statistics.current_size == 0 && statistics.queued_bytes == 0,
                      "Completed pipeline releases queued pixel memory");

    success &=
        expect(statistics.high_water_mark <= statistics.capacity && statistics.high_water_mark > 0,
               "Pipeline high-water mark stays within capacity");

    success &= expect(statistics.peak_queued_bytes == statistics.high_water_mark * 36,
                      "Peak pixel memory matches peak occupancy");

    success &= expect(statistics.maximum_frame_latency >= statistics.average_frame_latency(),
                      "Pipeline latency statistics are consistent");

    return success;
}

} // namespace

int main() {
    bool success{true};

    try {
        success &= testInitialStatistics();
        success &= testQueueOccupancy();
        success &= testTimeoutAndRejectionStatistics();
        success &= testLatencyStatistics();
        success &= testProducerBackpressure();
        success &= testPipelineStatistics();

    } catch (const std::exception& error) {
        std::cerr << "[ERROR] " << error.what() << '\n';

        return 1;
    }

    return success ? 0 : 1;
}
