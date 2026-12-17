
#include "retrace/concurrency/frame_pipeline.hxx"

#include <utility>

namespace retrace {

frame_pipeline::frame_pipeline(std::unique_ptr<IFrameSource> source, std::size_t capacity,
                               frame_queue_policy policy)
    : queue_{capacity, policy}, producer_{std::move(source), queue_} {
}

std::optional<Frame> frame_pipeline::nextFrame() {
    auto frame{queue_.pop()};

    if (!frame) {
        producer_.wait();
    }

    return frame;
}

frame_pop_result frame_pipeline::nextFrameFor(std::chrono::milliseconds timeout) {
    auto result{queue_.popFor(timeout)};

    if (result.status == frame_pop_status::closed) {
        producer_.wait();
    }

    return result;
}

void frame_pipeline::stop() {
    producer_.requestStop();

    producer_.wait();
}

std::size_t frame_pipeline::queuedFrames() const {
    return queue_.size();
}

std::size_t frame_pipeline::capacity() const noexcept {
    return queue_.capacity();
}

frame_queue_policy frame_pipeline::policy() const noexcept {
    return queue_.policy();
}

frame_queue_statistics frame_pipeline::statistics() const {
    return queue_.statistics();
}

} // namespace retrace
