#pragma once

#include <exception>
#include <memory>
#include <stop_token>
#include <thread>

#include "retrace/camera/iframe_source.hxx"
#include "retrace/concurrency/bounded_frame_queue.hxx"

namespace retrace {

class frame_producer final {
  public:
    frame_producer(std::unique_ptr<IFrameSource> source, bounded_frame_queue& queue);

    frame_producer(const frame_producer&) = delete;
    frame_producer& operator=(const frame_producer&) = delete;

    frame_producer(frame_producer&&) = delete;
    frame_producer& operator=(frame_producer&&) = delete;

    ~frame_producer();

    void requestStop();

    void wait();

  private:
    void run(std::stop_token token);

    std::unique_ptr<IFrameSource> m_source;

    bounded_frame_queue& m_queue;

    std::exception_ptr m_failure{nullptr};

    std::jthread m_worker;
};

} // namespace retrace
