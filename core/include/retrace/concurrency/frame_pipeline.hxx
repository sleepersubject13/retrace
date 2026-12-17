
#pragma once

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>

#include "retrace/camera/iframe_source.hxx"
#include "retrace/concurrency/bounded_frame_queue.hxx"
#include "retrace/concurrency/frame_producer.hxx"
#include "retrace/concurrency/frame_queue_policy.hxx"
#include "retrace/concurrency/frame_queue_statistics.hxx"

namespace retrace {

class frame_pipeline final {
  public:
    frame_pipeline(std::unique_ptr<IFrameSource> source, std::size_t capacity,
                   frame_queue_policy policy = frame_queue_policy::block);

    ~frame_pipeline() = default;

    frame_pipeline(const frame_pipeline&) = delete;
    frame_pipeline& operator=(const frame_pipeline&) = delete;

    frame_pipeline(frame_pipeline&&) = delete;
    frame_pipeline& operator=(frame_pipeline&&) = delete;

    [[nodiscard]] std::optional<Frame> nextFrame();

    [[nodiscard]] frame_pop_result nextFrameFor(std::chrono::milliseconds timeout);

    void stop();

    [[nodiscard]] std::size_t queuedFrames() const;

    [[nodiscard]] std::size_t capacity() const noexcept;

    [[nodiscard]] frame_queue_policy policy() const noexcept;

    [[nodiscard]] frame_queue_statistics statistics() const;

  private:
    bounded_frame_queue queue_;

    frame_producer producer_;
};

} // namespace retrace
