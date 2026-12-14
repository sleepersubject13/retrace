#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>

#include "retrace/camera/frame.hxx"

namespace retrace {
class bounded_frame_queue {

  public:
    bounded_frame_queue(std::size_t capacity);

    bounded_frame_queue(const bounded_frame_queue&) = delete;
    bounded_frame_queue& operator=(const bounded_frame_queue&) = delete;

    bounded_frame_queue(bounded_frame_queue&&) = delete;
    bounded_frame_queue& operator=(bounded_frame_queue&&) = delete;

    ~bounded_frame_queue() = default;

    [[nodiscard]] bool push(Frame&& frame);

    [[nodiscard]] std::optional<Frame> pop();

    void close();

    [[nodiscard]] std::size_t size() const;

    [[nodiscard]] std::size_t capacity() const noexcept;

    [[nodiscard]] bool is_closed() const;

  private:
    const std::size_t m_capacity;

    std::deque<Frame> m_queue;

    mutable std::mutex m_mutex;

    std::condition_variable m_not_empty;
    std::condition_variable m_not_full;

    bool m_closed{};
};
} // namespace retrace