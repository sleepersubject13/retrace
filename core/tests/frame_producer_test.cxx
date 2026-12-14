
#include "retrace/concurrency/frame_producer.hxx"

#include <chrono>
#include <cstdint>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <type_traits>

#include <opencv2/core.hpp>

namespace {

using retrace::bounded_frame_queue;
using retrace::Frame;
using retrace::frame_producer;
using retrace::IFrameSource;

bool expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        return false;
    }

    std::cout << "[PASS] " << message << '\n';

    return true;
}

class SyntheticFrameSource final : public IFrameSource {
  public:
    explicit SyntheticFrameSource(std::uint64_t frameCount,
                                  std::optional<std::uint64_t> failAt = std::nullopt,
                                  std::promise<void>* secondRead = nullptr)
        : frameCount_(frameCount), failAt_(failAt), secondRead_(secondRead) {
    }

    ~SyntheticFrameSource() override = default;

    [[nodiscard]] std::optional<Frame> read() override {
        if (failAt_ && nextSequenceNumber_ == *failAt_) {
            throw std::runtime_error("Simulated acquisition failure");
        }

        if (nextSequenceNumber_ >= frameCount_) {
            return std::nullopt;
        }

        if (nextSequenceNumber_ == 1 && secondRead_) {
            secondRead_->set_value();
        }

        const cv::Mat image(3, 4, CV_8UC3, cv::Scalar(255, 0, 0));

        std::optional<Frame> frame(std::in_place, image, nextSequenceNumber_, Frame::Clock::now());

        ++nextSequenceNumber_;

        return frame;
    }

    [[nodiscard]] bool is_open() const override {
        return true;
    }

  private:
    const std::uint64_t frameCount_;

    const std::optional<std::uint64_t> failAt_;

    std::promise<void>* secondRead_;

    std::uint64_t nextSequenceNumber_{0};
};

bool testInvalidSource() {
    bounded_frame_queue queue(2);

    bool rejected{false};

    try {
        frame_producer producer(nullptr, queue);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    return expect(rejected, "Null frame source is rejected");
}

bool testNormalAcquisition() {
    constexpr std::uint64_t FrameCount{1000};

    bounded_frame_queue queue(4);

    frame_producer producer(std::make_unique<SyntheticFrameSource>(FrameCount), queue);

    std::uint64_t received{0};

    bool ordered{true};
    bool validImages{true};
    bool withinCapacity{true};

    while (auto frame = queue.pop()) {
        ordered &= frame->sequence_number() == received;

        validImages &= !frame->empty() && frame->width() == 4 && frame->height() == 3 &&
                       frame->channels() == 3;

        withinCapacity &= queue.size() <= queue.capacity();

        ++received;
    }

    producer.wait();

    bool success{true};

    success &= expect(received == FrameCount, "Producer transfers all 1000 frames");

    success &= expect(ordered, "Producer preserves frame sequence");

    success &= expect(validImages, "All acquired images are valid");

    success &= expect(withinCapacity, "Observed queue size remains within capacity");

    success &= expect(queue.is_closed(), "Producer closes queue at end-of-stream");

    success &= expect(queue.size() == 0, "Queue is empty after acquisition");

    return success;
}

bool testEmptySource() {
    bounded_frame_queue queue(2);

    frame_producer producer(std::make_unique<SyntheticFrameSource>(0), queue);

    auto frame = queue.pop();

    producer.wait();

    bool success{true};

    success &= expect(!frame.has_value(), "Empty source produces no frames");

    success &= expect(queue.is_closed(), "Empty source closes the queue");

    return success;
}

bool testCancellationWithFullQueue() {
    bounded_frame_queue queue(1);

    std::promise<void> secondRead;
    auto secondReadStarted = secondRead.get_future();

    frame_producer producer(std::make_unique<SyntheticFrameSource>(100, std::nullopt, &secondRead),
                            queue);

    if (secondReadStarted.wait_for(std::chrono::seconds(10)) != std::future_status::ready) {
        producer.requestStop();
        producer.wait();

        return expect(false, "Producer failed to begin second acquisition");
    }

    secondReadStarted.get();

    bool success{true};

    success &= expect(queue.size() == queue.capacity(), "Queue is full before cancellation");

    producer.requestStop();
    producer.wait();

    success &= expect(queue.is_closed(), "Cancellation closes the queue");

    auto pendingFrame = queue.pop();

    success &= expect(pendingFrame && pendingFrame->sequence_number() == 0,
                      "Cancellation preserves the pending frame");

    success &= expect(!queue.pop().has_value(), "Cancelled queue drains successfully");

    return success;
}

bool testExceptionPropagation() {
    bounded_frame_queue queue(2);

    frame_producer producer(std::make_unique<SyntheticFrameSource>(10, 1), queue);

    auto first = queue.pop();
    auto second = queue.pop();

    bool success{true};

    success &= expect(first && first->sequence_number() == 0,
                      "Frame acquired before failure remains available");

    success &= expect(!second.has_value(), "Acquisition stops after source failure");

    success &= expect(queue.is_closed(), "Worker exception closes the queue");

    bool propagated{false};

    try {
        producer.wait();
    } catch (const std::runtime_error& error) {
        propagated = std::string_view(error.what()) == "Simulated acquisition failure";
    }

    success &= expect(propagated, "Worker exception propagates to controlling thread");

    return success;
}

bool testDestructorShutdown() {
    bounded_frame_queue queue(1);

    std::promise<void> secondRead;
    auto secondReadStarted = secondRead.get_future();

    {
        frame_producer producer(
            std::make_unique<SyntheticFrameSource>(100, std::nullopt, &secondRead), queue);

        if (secondReadStarted.wait_for(std::chrono::seconds(10)) != std::future_status::ready) {
            return expect(false, "Producer failed to reach second acquisition");
        }

        secondReadStarted.get();

        // No explicit cancellation or joining.
        // The destructor must handle shutdown.
    }

    bool success{true};

    success &= expect(queue.is_closed(), "Producer destructor closes the queue");

    auto remaining = queue.pop();

    success &= expect(remaining && remaining->sequence_number() == 0,
                      "Destructor preserves the pending frame");

    success &= expect(!queue.pop().has_value(), "Queue drains after producer destruction");

    return success;
}

} // namespace

int main() {
    static_assert(!std::is_copy_constructible_v<frame_producer>);

    static_assert(!std::is_copy_assignable_v<frame_producer>);

    static_assert(!std::is_move_constructible_v<frame_producer>);

    static_assert(!std::is_move_assignable_v<frame_producer>);

    bool success{true};

    try {
        success &= testInvalidSource();
        success &= testNormalAcquisition();
        success &= testEmptySource();
        success &= testCancellationWithFullQueue();
        success &= testExceptionPropagation();
        success &= testDestructorShutdown();

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';

        return 1;
    }

    return success ? 0 : 1;
}
