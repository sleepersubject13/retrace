
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>

#include "retrace/camera/frame.hxx"
#include "retrace/concurrency/frame_queue_policy.hxx"
#include "retrace/concurrency/frame_queue_statistics.hxx"

namespace retrace {

enum class frame_pop_status { frame, timeout, closed };

struct frame_pop_result {
    frame_pop_status status;

    std::optional<Frame> frame;
};

class bounded_frame_queue final {
  public:
    explicit bounded_frame_queue(std::size_t capacity,
                                 frame_queue_policy policy = frame_queue_policy::block);

    bounded_frame_queue(const bounded_frame_queue&) = delete;
    bounded_frame_queue& operator=(const bounded_frame_queue&) = delete;

    bounded_frame_queue(bounded_frame_queue&&) = delete;
    bounded_frame_queue& operator=(bounded_frame_queue&&) = delete;

    ~bounded_frame_queue() = default;

    // Compatibility API.
    // Returns true only when the incoming frame is accepted.
    [[nodiscard]] bool push(Frame&& frame);

    // Policy-aware insertion API.
    [[nodiscard]] frame_push_status pushFrame(Frame&& frame);

    [[nodiscard]] std::optional<Frame> pop();

    [[nodiscard]] frame_pop_result popFor(std::chrono::milliseconds timeout);

    void close();

    [[nodiscard]] std::size_t size() const;

    [[nodiscard]] std::size_t capacity() const noexcept;

    [[nodiscard]] frame_queue_policy policy() const noexcept;

    [[nodiscard]] bool is_closed() const;

    [[nodiscard]] frame_queue_statistics statistics() const;

  private:
    [[nodiscard]] Frame removeFront();

    const std::size_t m_capacity;

    const frame_queue_policy m_policy;

    std::deque<Frame> m_queue;

    mutable std::mutex m_mutex;

    std::condition_variable m_not_empty;

    std::condition_variable m_not_full;

    bool m_closed{};

    frame_queue_statistics m_statistics{};
};

} // namespace retrace
