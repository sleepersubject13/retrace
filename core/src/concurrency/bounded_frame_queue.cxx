
#include "retrace/concurrency/bounded_frame_queue.hxx"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace retrace {

bounded_frame_queue::bounded_frame_queue(std::size_t capacity, frame_queue_policy policy)
    : m_capacity{capacity}, m_policy{policy} {
    if (m_capacity == 0) {
        throw std::invalid_argument{"Frame queue capacity must be greater than 0"};
    }

    switch (m_policy) {
    case frame_queue_policy::block:
    case frame_queue_policy::drop_oldest:
    case frame_queue_policy::drop_newest:
        break;

    default:
        throw std::invalid_argument{"Invalid frame queue policy"};
    }

    m_statistics.capacity = m_capacity;

    m_statistics.policy = m_policy;
}

bool bounded_frame_queue::push(Frame&& frame) {
    return pushFrame(std::move(frame)) == frame_push_status::accepted;
}

frame_push_status bounded_frame_queue::pushFrame(Frame&& frame) {
    std::unique_lock<std::mutex> lock{m_mutex};

    if (m_closed) {
        ++m_statistics.rejected_pushes;

        return frame_push_status::closed;
    }

    if (m_policy == frame_queue_policy::block && m_queue.size() >= m_capacity) {
        const auto waitStarted{Frame::Clock::now()};

        ++m_statistics.producer_wait_count;

        m_not_full.wait(lock, [this]() { return m_closed || m_queue.size() < m_capacity; });

        m_statistics.producer_wait_time += Frame::Clock::now() - waitStarted;
    }

    if (m_closed) {
        ++m_statistics.rejected_pushes;

        return frame_push_status::closed;
    }

    const bool queueFull{m_queue.size() >= m_capacity};

    if (queueFull && m_policy == frame_queue_policy::drop_newest) {
        ++m_statistics.incoming_frames_dropped;

        return frame_push_status::dropped;
    }

    const auto frameBytes{frame.size_bytes()};

    const bool evictOldest{queueFull && m_policy == frame_queue_policy::drop_oldest};

    // Insert first so allocation failure cannot cause
    // an existing buffered frame to be discarded.
    m_queue.push_back(std::move(frame));

    ++m_statistics.frames_enqueued;

    m_statistics.queued_bytes += frameBytes;

    if (evictOldest) {
        m_statistics.queued_bytes -= m_queue.front().size_bytes();

        m_queue.pop_front();

        ++m_statistics.frames_dropped;
    }

    m_statistics.current_size = m_queue.size();

    m_statistics.high_water_mark =
        std::max(m_statistics.high_water_mark, m_statistics.current_size);

    m_statistics.peak_queued_bytes =
        std::max(m_statistics.peak_queued_bytes, m_statistics.queued_bytes);

    lock.unlock();

    m_not_empty.notify_one();

    return frame_push_status::accepted;
}

Frame bounded_frame_queue::removeFront() {
    // Precondition:
    // The caller owns m_mutex and the queue is not empty.

    const auto frameBytes{m_queue.front().size_bytes()};

    const frame_queue_statistics::Duration latency{Frame::Clock::now() -
                                                   m_queue.front().timestamp()};

    Frame frame{std::move(m_queue.front())};

    m_queue.pop_front();

    ++m_statistics.frames_dequeued;

    m_statistics.current_size = m_queue.size();

    m_statistics.queued_bytes -= frameBytes;

    m_statistics.total_frame_latency += latency;

    m_statistics.maximum_frame_latency = std::max(m_statistics.maximum_frame_latency, latency);

    return frame;
}

std::optional<Frame> bounded_frame_queue::pop() {
    std::unique_lock<std::mutex> lock{m_mutex};

    m_not_empty.wait(lock, [this]() { return m_closed || !m_queue.empty(); });

    if (m_queue.empty()) {
        return std::nullopt;
    }

    std::optional<Frame> frame{removeFront()};

    lock.unlock();

    m_not_full.notify_one();

    return frame;
}

frame_pop_result bounded_frame_queue::popFor(std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> lock{m_mutex};

    const bool ready{
        m_not_empty.wait_for(lock, timeout, [this]() { return m_closed || !m_queue.empty(); })};

    if (!ready) {
        ++m_statistics.retrieval_timeouts;

        return {frame_pop_status::timeout, std::nullopt};
    }

    if (m_queue.empty()) {
        return {frame_pop_status::closed, std::nullopt};
    }

    std::optional<Frame> frame{removeFront()};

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

frame_queue_policy bounded_frame_queue::policy() const noexcept {
    return m_policy;
}

bool bounded_frame_queue::is_closed() const {
    std::lock_guard<std::mutex> lock{m_mutex};

    return m_closed;
}

frame_queue_statistics bounded_frame_queue::statistics() const {
    std::lock_guard<std::mutex> lock{m_mutex};

    return m_statistics;
}

} // namespace retrace
