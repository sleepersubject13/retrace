
#include "retrace/concurrency/frame_producer.hxx"

#include <stdexcept>
#include <utility>

namespace retrace {

frame_producer::frame_producer(std::unique_ptr<IFrameSource> source, bounded_frame_queue& queue)
    : m_source{std::move(source)}, m_queue{queue} {
    if (!m_source) {
        throw std::invalid_argument{"Frame producer requires a valid source"};
    }

    m_worker = std::jthread([this](std::stop_token token) { run(token); });
}

frame_producer::~frame_producer() {
    requestStop();

    if (m_worker.joinable()) {
        m_worker.join();
    }
}

void frame_producer::requestStop() {
    m_worker.request_stop();

    m_queue.close();
}

void frame_producer::wait() {
    if (m_worker.joinable()) {
        m_worker.join();
    }

    if (m_failure) {
        std::rethrow_exception(m_failure);
    }
}

void frame_producer::run(std::stop_token token) {
    try {
        while (!token.stop_requested()) {
            auto frame{m_source->read()};

            if (!frame || token.stop_requested()) {
                break;
            }

            const auto status{m_queue.pushFrame(std::move(*frame))};

            if (status == frame_push_status::closed) {
                break;
            }

            // Accepted frames belong to the queue.
            //
            // Dropped incoming frames remain owned by
            // this iteration and are destroyed normally.
            //
            // Acquisition continues in either case.
        }
    } catch (...) {
        m_failure = std::current_exception();
    }

    m_queue.close();
}

} // namespace retrace
