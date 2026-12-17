
#include "retrace/concurrency/bounded_frame_queue.hxx"

#include <cstdint>
#include <future>
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {

using retrace::bounded_frame_queue;
using retrace::Frame;

bool expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        return false;
    }

    std::cout << "[PASS] " << message << '\n';

    return true;
}

Frame makeFrame(std::uint64_t sequence_number) {
    const cv::Mat image(3, 4, CV_8UC3, cv::Scalar(255, 0, 0));

    return Frame(image, sequence_number, Frame::Clock::now());
}

bool testInvalidCapacity() {
    bool rejected{false};

    try {
        const bounded_frame_queue queue{0};
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    return expect(rejected, "Zero capacity is rejected");
}

bool testBasicOperations() {
    bounded_frame_queue queue(2);

    bool success{true};

    success &= expect(queue.capacity() == 2, "Queue capacity is correct");

    success &= expect(queue.size() == 0, "New queue is empty");

    success &= expect(!queue.is_closed(), "New queue is open");

    auto frame = makeFrame(42);

    const auto* buffer = frame.image().data;

    success &= expect(queue.push(std::move(frame)), "Frame is inserted successfully");

    success &= expect(queue.push(makeFrame(43)), "Second frame is inserted successfully");

    success &= expect(queue.size() == 2, "Queue contains two frames");

    auto first = queue.pop();
    auto second = queue.pop();

    success &= expect(first && first->sequence_number() == 42, "First frame is removed first");

    success &= expect(second && second->sequence_number() == 43, "Second frame is removed second");

    success &=
        expect(first && first->image().data == buffer, "Queue transfers the original image buffer");

    success &= expect(queue.size() == 0, "Queue is empty after removing frames");

    queue.close();

    return success;
}

bool testCloseAndDrain() {
    bounded_frame_queue queue(2);

    bool success{true};

    success &= expect(queue.push(makeFrame(10)), "First pending frame is accepted");

    success &= expect(queue.push(makeFrame(11)), "Second pending frame is accepted");

    queue.close();
    queue.close();

    success &= expect(queue.is_closed(), "Queue closes safely");

    auto rejectedFrame = makeFrame(12);

    const auto* rejectedBuffer = rejectedFrame.image().data;

    success &= expect(!queue.push(std::move(rejectedFrame)), "Closed queue rejects new frames");

    success &= expect(rejectedFrame.image().data == rejectedBuffer,
                      "Rejected push preserves caller's frame");

    auto first = queue.pop();
    auto second = queue.pop();

    success &= expect(first && first->sequence_number() == 10,
                      "Closed queue preserves the first pending frame");

    success &= expect(second && second->sequence_number() == 11,
                      "Closed queue preserves the second pending frame");

    success &= expect(!queue.pop().has_value(), "Drained closed queue returns no frame");

    return success;
}

bool testConcurrentTransfer() {
    constexpr std::uint64_t FrameCount{1000};

    bounded_frame_queue queue(4);

    auto producer = std::async(std::launch::async, [&queue]() {
        try {
            for (std::uint64_t i = 0; i < FrameCount; ++i) {
                if (!queue.push(makeFrame(i))) {
                    return false;
                }
            }
        } catch (...) {
            queue.close();
            throw;
        }

        queue.close();

        return true;
    });

    std::uint64_t received{0};

    bool ordered{true};
    bool withinCapacity{true};

    try {
        while (auto frame = queue.pop()) {
            ordered &= frame->sequence_number() == received;

            withinCapacity &= queue.size() <= queue.capacity();

            ++received;
        }
    } catch (...) {
        queue.close();
        throw;
    }

    bool success{true};

    success &= expect(producer.get(), "Concurrent producer completes successfully");

    success &= expect(received == FrameCount, "All 1000 frames are transferred");

    success &= expect(ordered, "Concurrent transfer preserves FIFO ordering");

    success &= expect(withinCapacity, "Observed queue size remains within capacity");

    success &= expect(queue.is_closed() && queue.size() == 0, "Concurrent queue closes and drains");

    return success;
}

bool testConsumerShutdown() {
    bounded_frame_queue queue(1);

    auto consumer = std::async(std::launch::async, [&queue]() { return !queue.pop().has_value(); });

    queue.close();

    return expect(consumer.get(), "Consumer finishes when empty queue closes");
}

bool testProducerShutdown() {
    bounded_frame_queue queue(1);

    bool success = expect(queue.push(makeFrame(0)), "Queue is filled before producer shutdown");

    auto producer =
        std::async(std::launch::async, [&queue]() { return !queue.push(makeFrame(1)); });

    queue.close();

    success &= expect(producer.get(), "Producer finishes when full queue closes");

    auto remaining = queue.pop();

    success &= expect(remaining && remaining->sequence_number() == 0,
                      "Original queued frame remains available");

    success &=
        expect(!queue.pop().has_value(), "Queue drains successfully after producer shutdown");

    return success;
}

} // namespace

int main() {
    static_assert(!std::is_copy_constructible_v<bounded_frame_queue>);

    static_assert(!std::is_copy_assignable_v<bounded_frame_queue>);

    static_assert(!std::is_move_constructible_v<bounded_frame_queue>);

    static_assert(!std::is_move_assignable_v<bounded_frame_queue>);

    bool success{true};

    try {
        success &= testInvalidCapacity();
        success &= testBasicOperations();
        success &= testCloseAndDrain();
        success &= testConcurrentTransfer();
        success &= testConsumerShutdown();
        success &= testProducerShutdown();

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';

        return 1;
    }

    return success ? 0 : 1;
}
