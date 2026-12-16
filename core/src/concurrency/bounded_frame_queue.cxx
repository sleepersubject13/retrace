
#include "retrace/concurrency/bounded_frame_queue.hxx"

#include <stdexcept>
#include <utility>

namespace retrace {

bounded_frame_queue::bounded_frame_queue(std::size_t capacity) : m_capacity{capacity} {
    if (m_capacity == 0) {
        throw std::invalid_argument{"Frame queue capacity must be greater than 0"};
    }
}

bool bounded_frame_queue::push(Frame&& frame) {
    std::unique_lock<std::mutex> lock{m_mutex};

    m_not_full.wait(lock, [this]() { return m_closed || m_queue.size() < m_capacity; });

    if (m_closed) {
        return false;
    }

    m_queue.push_back(std::move(frame));

    lock.unlock();

    m_not_empty.notify_one();

    return true;
}

std::optional<Frame> bounded_frame_queue::pop() {
    std::unique_lock<std::mutex> lock{m_mutex};

    m_not_empty.wait(lock, [this]() { return m_closed || !m_queue.empty(); });

    if (m_queue.empty()) {
        return std::nullopt;
    }

    std::optional<Frame> frame{std::in_place, std::move(m_queue.front())};

    m_queue.pop_front();

    lock.unlock();

    m_not_full.notify_one();

    return frame;
}

frame_pop_result bounded_frame_queue::popFor(std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> lock{m_mutex};

    const bool ready{
        m_not_empty.wait_for(lock, timeout, [this]() { return m_closed || !m_queue.empty(); })};

    if (!ready) {
        return {frame_pop_status::timeout, std::nullopt};
    }

    if (m_queue.empty()) {
        return {frame_pop_status::closed, std::nullopt};
    }

    std::optional<Frame> frame{std::in_place, std::move(m_queue.front())};

    m_queue.pop_front();

    lock.unlock();

    m_not_full.notify_one();

    return {frame_pop_status::frame, std::move(frame)};
}

void bounded_frame_queue::close() {
    {
        std::lock_guard<std::mutex> lock{m_mutex};

        m_closed = true;
    }

    m_not_empty.notify_all();
    m_not_full.notify_all();
}

std::size_t bounded_frame_queue::size() const {
    std::lock_guard<std::mutex> lock{m_mutex};

    return m_queue.size();
}

std::size_t bounded_frame_queue::capacity() const noexcept {
    return m_capacity;
}

bool bounded_frame_queue::is_closed() const {
    std::lock_guard<std::mutex> lock{m_mutex};

    return m_closed;
}

} // namespace retrace
