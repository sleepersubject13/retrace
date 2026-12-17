
#include "retrace/concurrency/bounded_frame_queue.hxx"
#include "retrace/concurrency/frame_pipeline.hxx"
#include "retrace/concurrency/frame_producer.hxx"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include <opencv2/core.hpp>

namespace {

using namespace std::chrono_literals;

using retrace::bounded_frame_queue;
using retrace::Frame;
using retrace::frame_pipeline;
using retrace::frame_pop_status;
using retrace::frame_producer;
using retrace::frame_push_status;
using retrace::frame_queue_policy;
using retrace::IFrameSource;

bool expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';

        return false;
    }

    std::cout << "[PASS] " << message << '\n';

    return true;
}

Frame makeFrame(std::uint64_t sequence, int width = 4, int height = 3) {
    const cv::Mat image(height, width, CV_8UC3, cv::Scalar(255, 0, 0));

    return Frame{image, sequence, Frame::Clock::now()};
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

std::vector<std::uint64_t> drainQueue(bounded_frame_queue& queue) {
    std::vector<std::uint64_t> sequences;

    while (true) {
        auto result{queue.popFor(0ms)};

        if (result.status != frame_pop_status::frame) {
            break;
        }

        sequences.push_back(result.frame.value().sequence_number());
    }

    return sequences;
}

bool testDefaultPolicy() {
    bounded_frame_queue queue{4};

    bool success{true};

    success &=
        expect(queue.policy() == frame_queue_policy::block, "Default queue policy is blocking");

    success &= expect(queue.statistics().policy == frame_queue_policy::block,
                      "Statistics expose the configured policy");

    success &= expect(queue.pushFrame(makeFrame(0)) == frame_push_status::accepted,
                      "Blocking queue accepts available capacity");

    queue.close();

    success &= expect(queue.pushFrame(makeFrame(1)) == frame_push_status::closed,
                      "Closed queue reports closed insertion status");

    return success;
}

bool testInvalidPolicy() {
    bool rejected{false};

    try {
        bounded_frame_queue queue{4, static_cast<frame_queue_policy>(999)};
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    return expect(rejected, "Invalid policy is rejected");
}

bool testDropOldest() {
    bounded_frame_queue queue{2, frame_queue_policy::drop_oldest};

    bool success{true};

    for (std::uint64_t sequence = 0; sequence < 5; ++sequence) {
        success &= queue.pushFrame(makeFrame(sequence)) == frame_push_status::accepted;
    }

    success &= expect(success, "Drop-oldest accepts all incoming frames");

    const auto statistics{queue.statistics()};

    success &= expect(statistics.current_size == 2, "Drop-oldest respects committed capacity");

    success &=
        expect(statistics.frames_enqueued == 5, "All incoming frames are counted as enqueued");

    success &=
        expect(statistics.frames_dropped == 3, "Three previously enqueued frames are evicted");

    success &= expect(statistics.incoming_frames_dropped == 0,
                      "Drop-oldest does not discard incoming frames");

    success &=
        expect(statistics.total_dropped_frames() == 3, "Total dropped-frame count is accurate");

    success &=
        expect(statistics.producer_wait_count == 0, "Drop-oldest does not wait for capacity");

    success &= expect(statistics.accounting_balanced(), "Drop-oldest accounting balances");

    queue.close();

    const std::vector<std::uint64_t> expected{3, 4};

    const auto sequences{drainQueue(queue)};

    success &= expect(sequences == expected, "Drop-oldest retains newest frames in FIFO order");

    const auto drained{queue.statistics()};

    success &= expect(drained.frames_dequeued == 2 && drained.current_size == 0 &&
                          drained.queued_bytes == 0,
                      "Drop-oldest drains and releases queued memory");

    success &=
        expect(drained.accounting_balanced(), "Drop-oldest accounting balances after draining");

    return success;
}

bool testDropNewest() {
    bounded_frame_queue queue{2, frame_queue_policy::drop_newest};

    bool success{true};

    success &= expect(queue.pushFrame(makeFrame(0)) == frame_push_status::accepted,
                      "Drop-newest accepts first frame");

    success &= expect(queue.pushFrame(makeFrame(1)) == frame_push_status::accepted,
                      "Drop-newest accepts second frame");

    auto incoming{makeFrame(2)};

    const auto* originalBuffer{incoming.image().data};

    success &= expect(queue.pushFrame(std::move(incoming)) == frame_push_status::dropped,
                      "Full drop-newest queue discards incoming frame");

    success &= expect(incoming.image().data == originalBuffer,
                      "Discarded incoming frame retains caller ownership");

    success &= expect(queue.pushFrame(makeFrame(3)) == frame_push_status::dropped,
                      "Subsequent incoming frame is discarded");

    success &= expect(queue.pushFrame(makeFrame(4)) == frame_push_status::dropped,
                      "Drop-newest continues rejecting overflow");

    const auto statistics{queue.statistics()};

    success &=
        expect(statistics.frames_enqueued == 2, "Only accepted frames are counted as enqueued");

    success &= expect(statistics.frames_dropped == 0, "Drop-newest does not evict buffered frames");

    success &= expect(statistics.incoming_frames_dropped == 3, "Incoming drop counter is accurate");

    success &= expect(statistics.total_push_attempts() == 5,
                      "Total completed insertion accounting is accurate");

    success &= expect(std::abs(statistics.drop_percentage() - 60.0) < 0.000001,
                      "Drop percentage is calculated correctly");

    success &=
        expect(statistics.producer_wait_count == 0, "Drop-newest does not wait for capacity");

    success &= expect(statistics.accounting_balanced(), "Drop-newest accounting balances");

    queue.close();

    const std::vector<std::uint64_t> expected{0, 1};

    success &=
        expect(drainQueue(queue) == expected, "Drop-newest preserves original buffered frames");

    success &= expect(queue.statistics().accounting_balanced(),
                      "Drop-newest accounting balances after draining");

    return success;
}

bool testMixedFrameMemory() {
    bounded_frame_queue queue{2, frame_queue_policy::drop_oldest};

    bool success{true};

    success &= queue.pushFrame(makeFrame(0, 4, 3)) == frame_push_status::accepted;

    success &= queue.pushFrame(makeFrame(1, 8, 3)) == frame_push_status::accepted;

    success &= expect(queue.statistics().queued_bytes == 108,
                      "Mixed-resolution memory accounting is accurate");

    success &= queue.pushFrame(makeFrame(2, 2, 3)) == frame_push_status::accepted;

    const auto statistics{queue.statistics()};

    success &= expect(statistics.queued_bytes == 90, "Eviction subtracts correct frame memory");

    success &= expect(statistics.peak_queued_bytes == 108, "Historical peak memory is preserved");

    success &= expect(statistics.high_water_mark == 2, "Committed occupancy remains bounded");

    queue.close();

    const auto sequences{drainQueue(queue)};

    success &= expect(sequences.size() == 2, "Mixed-resolution queue drains correctly");

    success &= expect(queue.statistics().queued_bytes == 0,
                      "Mixed-resolution memory accounting returns to zero");

    return success;
}

bool testCapacityOne() {
    bounded_frame_queue oldest{1, frame_queue_policy::drop_oldest};

    bounded_frame_queue newest{1, frame_queue_policy::drop_newest};

    bool success{true};

    success &= oldest.pushFrame(makeFrame(0)) == frame_push_status::accepted;

    success &= oldest.pushFrame(makeFrame(1)) == frame_push_status::accepted;

    success &= newest.pushFrame(makeFrame(0)) == frame_push_status::accepted;

    success &= newest.pushFrame(makeFrame(1)) == frame_push_status::dropped;

    oldest.close();

    newest.close();

    success &= expect(drainQueue(oldest) == std::vector<std::uint64_t>{1},
                      "Capacity-one drop-oldest retains newest frame");

    success &= expect(drainQueue(newest) == std::vector<std::uint64_t>{0},
                      "Capacity-one drop-newest retains original frame");

    return success;
}

bool testClosedQueuePrecedence() {
    bool success{true};

    for (const auto policy : {frame_queue_policy::block, frame_queue_policy::drop_oldest,
                              frame_queue_policy::drop_newest}) {
        bounded_frame_queue queue{1, policy};

        success &= queue.pushFrame(makeFrame(0)) == frame_push_status::accepted;

        queue.close();

        auto incoming{makeFrame(1)};

        const auto* buffer{incoming.image().data};

        success &= expect(queue.pushFrame(std::move(incoming)) == frame_push_status::closed,
                          "Closure takes precedence over overflow policy");

        success &=
            expect(incoming.image().data == buffer, "Closed insertion preserves caller ownership");

        const auto statistics{queue.statistics()};

        success &= expect(statistics.rejected_pushes == 1 && statistics.total_dropped_frames() == 0,
                          "Closed insertion is not counted as frame dropping");

        success &= expect(drainQueue(queue) == std::vector<std::uint64_t>{0},
                          "Closure preserves buffered frames");
    }

    return success;
}

bool testProducerContinuesAfterDrops(frame_queue_policy policy) {
    constexpr std::uint64_t FrameCount{1000};

    constexpr std::size_t QueueCapacity{4};

    bounded_frame_queue queue{QueueCapacity, policy};

    frame_producer producer{std::make_unique<synthetic_frame_source>(FrameCount), queue};

    // No consumer is running.
    //
    // The producer must finish because the selected
    // policy does not block when the queue is full.

    producer.wait();

    const auto statistics{queue.statistics()};

    bool success{true};

    success &= expect(queue.is_closed(), "Producer reaches EOF and closes queue");

    success &= expect(statistics.total_push_attempts() == FrameCount,
                      "Producer continues acquisition after frame drops");

    success &= expect(statistics.total_dropped_frames() == 996,
                      "Non-blocking policy drops expected frame count");

    success &= expect(statistics.current_size == QueueCapacity,
                      "Producer retains exactly configured capacity");

    success &= expect(statistics.producer_wait_count == 0,
                      "Non-blocking producer never waits for capacity");

    success &=
        expect(statistics.accounting_balanced(), "Producer accounting balances before draining");

    const auto sequences{drainQueue(queue)};

    if (policy == frame_queue_policy::drop_oldest) {
        success &= expect(sequences == std::vector<std::uint64_t>{996, 997, 998, 999},
                          "Drop-oldest producer retains final four frames");
    } else {
        success &= expect(sequences == std::vector<std::uint64_t>{0, 1, 2, 3},
                          "Drop-newest producer retains first four frames");
    }

    success &= expect(queue.statistics().accounting_balanced(),
                      "Producer accounting balances after draining");

    return success;
}

bool testConcurrentPipeline(frame_queue_policy policy) {
    constexpr std::uint64_t FrameCount{1000};

    frame_pipeline pipeline{std::make_unique<synthetic_frame_source>(FrameCount), 4, policy};

    std::uint64_t received{};

    std::optional<std::uint64_t> previousSequence;

    bool ordered{true};

    bool consistent{true};

    bool ended{false};

    const auto deadline{Frame::Clock::now() + 5s};

    while (Frame::Clock::now() < deadline) {
        auto result{pipeline.nextFrameFor(10ms)};

        const auto statistics{pipeline.statistics()};

        consistent &= statistics.accounting_balanced();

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

        const auto sequence{result.frame->sequence_number()};

        if (previousSequence) {
            ordered &= sequence > *previousSequence;
        }

        previousSequence = sequence;

        ++received;
    }

    pipeline.stop();

    const auto statistics{pipeline.statistics()};

    bool success{true};

    success &= expect(pipeline.policy() == policy, "Pipeline exposes configured policy");

    success &= expect(ended, "Policy-aware pipeline reaches EOF");

    success &= expect(received > 0, "Policy-aware pipeline delivers frames");

    success &= expect(ordered, "Delivered sequence numbers remain increasing");

    success &= expect(consistent, "Concurrent statistics remain consistent");

    success &= expect(statistics.total_push_attempts() == FrameCount,
                      "Pipeline processes every source insertion");

    success &= expect(statistics.frames_dequeued == received,
                      "Dequeue counter matches consumer frame count");

    success &= expect(statistics.current_size == 0 && statistics.queued_bytes == 0,
                      "Policy-aware pipeline drains completely");

    success &= expect(received + statistics.total_dropped_frames() == FrameCount,
                      "Consumed and dropped frames account for source");

    success &= expect(statistics.accounting_balanced(), "Final pipeline accounting balances");

    if (policy == frame_queue_policy::block) {
        success &= expect(received == FrameCount && statistics.total_dropped_frames() == 0,
                          "Blocking pipeline preserves every frame");
    } else {
        success &=
            expect(statistics.producer_wait_count == 0, "Dropping policies avoid capacity waits");
    }

    return success;
}

} // namespace

int main() {
    bool success{true};

    try {
        success &= testDefaultPolicy();

        success &= testInvalidPolicy();

        success &= testDropOldest();

        success &= testDropNewest();

        success &= testMixedFrameMemory();

        success &= testCapacityOne();

        success &= testClosedQueuePrecedence();

        success &= testProducerContinuesAfterDrops(frame_queue_policy::drop_oldest);

        success &= testProducerContinuesAfterDrops(frame_queue_policy::drop_newest);

        success &= testConcurrentPipeline(frame_queue_policy::block);

        success &= testConcurrentPipeline(frame_queue_policy::drop_oldest);

        success &= testConcurrentPipeline(frame_queue_policy::drop_newest);

    } catch (const std::exception& error) {
        std::cerr << "[ERROR] " << error.what() << '\n';

        return 1;
    }

    return success ? 0 : 1;
}
