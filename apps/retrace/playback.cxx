
#include "playback.hxx"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>

#include <opencv2/highgui.hpp>

#include "retrace/camera/video_file_source.hxx"

namespace retrace::app {

namespace {

using Clock = std::chrono::steady_clock;

constexpr char WindowName[]{"RETRACE - Video Playback"};

constexpr double DefaultFrameRate{30.0};

constexpr int EventPollInterval{30};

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
    VideoFileFrameSource source(path);

    const double reportedFps{source.frames_per_second()};
    const double fps{resolveFrameRate(reportedFps)};

    const auto frameDuration{
        std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / fps))};

    std::cout << "Opening: " << path << '\n';
    std::cout << "Reported frame rate: " << reportedFps << '\n';
    std::cout << "Playback frame rate: " << fps << '\n';

    std::cout << "\nControls:\n";
    std::cout << "Space: Pause / Resume\n";
    std::cout << "Q or Escape: Quit\n\n";

    cv::namedWindow(WindowName, cv::WINDOW_NORMAL);

    std::uint64_t displayedFrames{};

    bool stoppedByUser{};

    while (true) {
        const auto frameStart = Clock::now();

        auto frame = source.read();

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

    cv::destroyAllWindows();

    std::cout << '\n' << (stoppedByUser ? "Playback stopped.\n" : "Video acquisition ended.\n");

    std::cout << "Frames displayed: " << displayedFrames << '\n';

    if (displayedFrames == 0) {
        std::cerr << "No frames could be acquired.\n";
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

} // namespace retrace::app
