
#include "retrace/concurrency/frame_pipeline.hxx"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <type_traits>

#include <opencv2/core.hpp>

namespace {

using retrace::Frame;
using retrace::frame_pipeline;
using retrace::IFrameSource;

bool expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        return false;
    }

    std::cout << "[PASS] " << message << '\n';

    return true;
}

class ReadSignal final {
  public:
    void signal() {
        std::lock_guard lock(mutex_);

        ready_ = true;

        condition_.notify_one();
    }

    [[nodiscard]] bool wait() {
        std::unique_lock lock(mutex_);

        return condition_.wait_for(lock, std::chrono::seconds(10), [this] { return ready_; });
    }

  private:
    std::mutex mutex_;

    std::condition_variable condition_;

    bool ready_{false};
};

class SyntheticFrameSource final : public IFrameSource {
  public:
    explicit SyntheticFrameSource(std::uint64_t frameCount,
                                  std::optional<std::uint64_t> failAt = std::nullopt,
                                  ReadSignal* secondRead = nullptr)
        : frameCount_(frameCount), failAt_(failAt), secondRead_(secondRead) {
    }

    ~SyntheticFrameSource() override = default;

    [[nodiscard]] std::optional<Frame> read() override {
        if (failAt_ && nextSequenceNumber_ == *failAt_) {
            throw std::runtime_error("Simulated pipeline acquisition failure");
        }

        if (nextSequenceNumber_ >= frameCount_) {
            return std::nullopt;
        }

        if (nextSequenceNumber_ == 1 && secondRead_) {
            secondRead_->signal();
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

    ReadSignal* secondRead_;

    std::uint64_t nextSequenceNumber_{0};
};

bool testInvalidConstruction() {
    bool invalidCapacityRejected{false};
    bool invalidSourceRejected{false};

    try {
        frame_pipeline pipeline(std::make_unique<SyntheticFrameSource>(10), 0);
    } catch (const std::invalid_argument&) {
        invalidCapacityRejected = true;
    }

    try {
        frame_pipeline pipeline(nullptr, 4);
    } catch (const std::invalid_argument&) {
        invalidSourceRejected = true;
    }

    bool success{true};

    success &= expect(invalidCapacityRejected, "Pipeline rejects zero capacity");

    success &= expect(invalidSourceRejected, "Pipeline rejects null source");

    return success;
}

bool testNormalAcquisition() {
    constexpr std::uint64_t FrameCount{1000};

    frame_pipeline pipeline(std::make_unique<SyntheticFrameSource>(FrameCount), 4);

    std::uint64_t received{0};

    bool ordered{true};
    bool validImages{true};
    bool withinCapacity{true};

    while (auto frame = pipeline.nextFrame()) {
        ordered &= frame->sequence_number() == received;

        validImages &= !frame->empty() && frame->width() == 4 && frame->height() == 3 &&
                       frame->channels() == 3;

        withinCapacity &= pipeline.queuedFrames() <= pipeline.capacity();

        ++received;
    }

    bool success{true};

    success &= expect(pipeline.capacity() == 4, "Pipeline exposes correct capacity");

    success &= expect(received == FrameCount, "Pipeline delivers all 1000 frames");

    success &= expect(ordered, "Pipeline preserves frame ordering");

    success &= expect(validImages, "Pipeline delivers valid images");

    success &= expect(withinCapacity, "Observed occupancy respects capacity");

    success &= expect(pipeline.queuedFrames() == 0, "Pipeline drains completely");

    success &=
        expect(!pipeline.nextFrame().has_value(), "Repeated reads after EOF return no frame");

    return success;
}

bool testEmptySource() {
    frame_pipeline pipeline(std::make_unique<SyntheticFrameSource>(0), 2);

    bool success{true};

    success &= expect(!pipeline.nextFrame().has_value(), "Empty pipeline returns no frame");

    success &= expect(pipeline.queuedFrames() == 0, "Empty pipeline contains no queued frames");

    return success;
}

bool testExceptionPropagation() {
    frame_pipeline pipeline(std::make_unique<SyntheticFrameSource>(10, 2), 4);

    auto first = pipeline.nextFrame();
    auto second = pipeline.nextFrame();

    bool success{true};

    success &= expect(first && first->sequence_number() == 0,
                      "Pipeline preserves first frame before failure");

    success &= expect(second && second->sequence_number() == 1,
                      "Pipeline preserves second frame before failure");

    bool propagated{false};

    try {
        [[maybe_unused]] auto frame = pipeline.nextFrame();

    } catch (const std::runtime_error& error) {
        propagated = std::string_view(error.what()) == "Simulated pipeline acquisition failure";
    }

    success &= expect(propagated, "Pipeline propagates acquisition exception");

    success &= expect(pipeline.queuedFrames() == 0, "Pipeline drains before propagating failure");

    return success;
}

bool testExplicitStop() {
    ReadSignal secondRead;

    frame_pipeline pipeline(std::make_unique<SyntheticFrameSource>(100, std::nullopt, &secondRead),
                            1);

    if (!secondRead.wait()) {
        pipeline.stop();

        return expect(false, "Pipeline failed to begin second acquisition");
    }

    bool success{true};

    success &= expect(pipeline.queuedFrames() == pipeline.capacity(),
                      "Pipeline queue is full before stop");

    pipeline.stop();
    pipeline.stop();

    auto remaining = pipeline.nextFrame();

    success &= expect(remaining && remaining->sequence_number() == 0,
                      "Pipeline stop preserves pending frame");

    success &=
        expect(!pipeline.nextFrame().has_value(), "Stopped pipeline returns EOF after draining");

    success &= expect(pipeline.queuedFrames() == 0, "Stopped pipeline drains completely");

    return success;
}

bool testDestructorShutdown() {
    ReadSignal secondRead;

    {
        frame_pipeline pipeline(
            std::make_unique<SyntheticFrameSource>(100, std::nullopt, &secondRead), 1);

        if (!secondRead.wait()) {
            return expect(false, "Pipeline did not reach second acquisition");
        }

        // Leave scope without calling stop().
        // Member destruction must handle shutdown.
    }

    return expect(true, "Pipeline destructor completes under backpressure");
}

} // namespace

int main() {
    static_assert(!std::is_copy_constructible_v<frame_pipeline>);

    static_assert(!std::is_copy_assignable_v<frame_pipeline>);

    static_assert(!std::is_move_constructible_v<frame_pipeline>);

    static_assert(!std::is_move_assignable_v<frame_pipeline>);

    bool success{true};

    try {
        success &= testInvalidConstruction();
        success &= testNormalAcquisition();
        success &= testEmptySource();
        success &= testExceptionPropagation();
        success &= testExplicitStop();
        success &= testDestructorShutdown();

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';

        return 1;
    }

    return success ? 0 : 1;
}
