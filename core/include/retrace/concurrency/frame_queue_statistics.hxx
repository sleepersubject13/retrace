
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

#include "retrace/concurrency/frame_queue_policy.hxx"

namespace retrace {

struct frame_queue_statistics {
    using Duration = std::chrono::duration<double>;

    frame_queue_policy policy{frame_queue_policy::block};

    std::uint64_t frames_enqueued{};
    std::uint64_t frames_dequeued{};

    // Previously enqueued frames that were evicted.
    std::uint64_t frames_dropped{};

    // Incoming frames discarded before insertion.
    std::uint64_t incoming_frames_dropped{};

    std::uint64_t rejected_pushes{};
    std::uint64_t retrieval_timeouts{};

    std::uint64_t producer_wait_count{};

    std::size_t current_size{};
    std::size_t capacity{};
    std::size_t high_water_mark{};

    std::size_t queued_bytes{};
    std::size_t peak_queued_bytes{};

    Duration producer_wait_time{};

    Duration total_frame_latency{};
    Duration maximum_frame_latency{};

    [[nodiscard]] std::uint64_t total_dropped_frames() const noexcept {
        return frames_dropped + incoming_frames_dropped;
    }

    [[nodiscard]] std::uint64_t total_push_attempts() const noexcept {
        return frames_enqueued + incoming_frames_dropped + rejected_pushes;
    }

    [[nodiscard]] bool accounting_balanced() const noexcept {
        return frames_enqueued ==
               frames_dequeued + frames_dropped + static_cast<std::uint64_t>(current_size);
    }

    [[nodiscard]] double drop_percentage() const noexcept {
        const auto offeredFrames{frames_enqueued + incoming_frames_dropped};

        if (offeredFrames == 0) {
            return 0.0;
        }

        return static_cast<double>(total_dropped_frames()) / static_cast<double>(offeredFrames) *
               100.0;
    }

    [[nodiscard]] Duration average_frame_latency() const noexcept {
        if (frames_dequeued == 0) {
            return Duration::zero();
        }

        return total_frame_latency / static_cast<double>(frames_dequeued);
    }

    [[nodiscard]] Duration average_producer_wait() const noexcept {
        if (producer_wait_count == 0) {
            return Duration::zero();
        }

        return producer_wait_time / static_cast<double>(producer_wait_count);
    }

    [[nodiscard]] double occupancy_percentage() const noexcept {
        if (capacity == 0) {
            return 0.0;
        }

        return static_cast<double>(current_size) / static_cast<double>(capacity) * 100.0;
    }

    [[nodiscard]] double peak_occupancy_percentage() const noexcept {
        if (capacity == 0) {
            return 0.0;
        }

        return static_cast<double>(high_water_mark) / static_cast<double>(capacity) * 100.0;
    }
};

} // namespace retrace
