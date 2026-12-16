
#include "playback.hxx"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <utility>

#include <opencv2/highgui.hpp>

#include "retrace/camera/video_file_source.hxx"
#include "retrace/concurrency/frame_pipeline.hxx"

namespace retrace::app {

namespace {

using Clock = std::chrono::steady_clock;

constexpr char WindowName[]{"RETRACE - Video Playback"};

constexpr double DefaultFrameRate{30.0};

constexpr int EventPollInterval{30};

constexpr std::size_t FrameQueueCapacity{4};

class window_cleanup final {
  public:
    window_cleanup() = default;

    ~window_cleanup() noexcept {
        try {
            cv::destroyAllWindows();
        } catch (...) {
            // Prevent exceptions from escaping the destructor.
        }
    }

    window_cleanup(const window_cleanup&) = delete;
    window_cleanup& operator=(const window_cleanup&) = delete;

    window_cleanup(window_cleanup&&) = delete;
    window_cleanup& operator=(window_cleanup&&) = delete;
};

double resolveFrameRate(double fps) {
    if (!std::isfinite(fps) || fps < 1.0 || fps > 240.0) {
        return DefaultFrameRate;
    }

    return fps;
}

bool waitForNextFrame(Clock::time_point deadline) {
    using namespace std::chrono;

    bool paused{};

    do {
        const auto remaining{ceil<milliseconds>(deadline - Clock::now()).count()};

        const int delay{paused ? EventPollInterval
                               : static_cast<int>(std::clamp<milliseconds::rep>(
                                     remaining, 1, EventPollInterval))};

        const int key{cv::waitKey(delay)};

        if (key == 27 || key == 'q' || key == 'Q') {
            return false;
        }

        if (cv::getWindowProperty(WindowName, cv::WND_PROP_VISIBLE) < 1.0) {
            return false;
        }

        if (key == ' ') {
            paused = !paused;

            std::cout << (paused ? "Paused\n" : "Resumed\n");

            if (!paused) {
                deadline = Clock::now();
            }
        }

    } while (paused || Clock::now() < deadline);

    return true;
}

} // namespace

int playVideo(const std::string& path) {
    auto source{std::make_unique<VideoFileFrameSource>(path)};

    const double reportedFps{source->frames_per_second()};

    const double fps{resolveFrameRate(reportedFps)};

    const auto frameDuration{
        std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / fps))};

    std::cout << "Opening: " << path << '\n';
    std::cout << "Reported frame rate: " << reportedFps << '\n';
    std::cout << "Playback frame rate: " << fps << '\n';
    std::cout << "Frame queue capacity: " << FrameQueueCapacity << '\n';

    std::cout << "\nControls:\n";
    std::cout << "Space: Pause / Resume\n";
    std::cout << "Q or Escape: Quit\n\n";

    const window_cleanup cleanup{};

    cv::namedWindow(WindowName, cv::WINDOW_NORMAL);

    frame_pipeline pipeline{std::move(source), FrameQueueCapacity};

    std::uint64_t displayedFrames{};

    bool stoppedByUser{};

    while (true) {
        const auto frameStart{Clock::now()};

        auto frame{pipeline.nextFrame()};

        if (!frame) {
            break;
        }

        if (displayedFrames == 0) {
            std::cout << "Resolution: " << frame->width() << " x " << frame->height() << '\n';

            std::cout << "Channels: " << frame->channels() << '\n';

            std::cout << "Bytes per frame: " << frame->size_bytes() << '\n';
        }

        cv::imshow(WindowName, frame->image());

        ++displayedFrames;

        if (!waitForNextFrame(frameStart + frameDuration)) {
            stoppedByUser = true;
            break;
        }
    }

    pipeline.stop();

    std::cout << '\n' << (stoppedByUser ? "Playback stopped.\n" : "Video acquisition ended.\n");

    std::cout << "Frames displayed: " << displayedFrames << '\n';

    if (displayedFrames == 0) {
        std::cerr << "No frames could be acquired.\n";

        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

} // namespace retrace::app
