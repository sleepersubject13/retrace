#include "playback.hxx"
#include "registration_session.hxx"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <utility>

#include <opencv2/highgui.hpp>

#include "retrace/calibration/calibration_storage.hxx"
#include "retrace/camera/video_file_source.hxx"
#include "retrace/concurrency/frame_pipeline.hxx"

namespace retrace::app {

namespace {

using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;
using Milliseconds = std::chrono::duration<double, std::milli>;

using namespace std::chrono_literals;

constexpr char WindowName[]{"RETRACE - Video Playback"};

constexpr double DefaultFrameRate{30.0};

constexpr int EventPollInterval{30};

constexpr std::size_t FrameQueueCapacity{4};

constexpr auto FrameRetrievalTimeout{10ms};

constexpr double BytesPerMiB{1024.0 * 1024.0};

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

class playback_statistics final {
  public:
    explicit playback_statistics(Clock::time_point startedAt) : m_startedAt{startedAt} {
    }

    void togglePause() {
        const auto now{Clock::now()};

        if (m_pauseStartedAt) {
            m_totalPausedTime += now - *m_pauseStartedAt;

            m_pauseStartedAt.reset();
        } else {
            m_pauseStartedAt = now;
        }
    }

    [[nodiscard]] bool isPaused() const noexcept {
        return m_pauseStartedAt.has_value();
    }

    void recordFrame(std::uint64_t sequenceNumber) {
        if (m_previousSequence) {
            const auto previous{*m_previousSequence};

            if (sequenceNumber <= previous) {
                ++m_sequenceDiscontinuities;
                ++m_nonIncreasingSequences;
            } else if (sequenceNumber - previous > 1) {
                ++m_sequenceDiscontinuities;

                m_missingFrames += sequenceNumber - previous - 1;
            }
        }

        m_previousSequence = sequenceNumber;

        ++m_displayedFrames;
    }

    void finish(Clock::time_point finishedAt) {
        if (m_pauseStartedAt) {
            m_totalPausedTime += finishedAt - *m_pauseStartedAt;

            m_pauseStartedAt.reset();
        }

        m_finishedAt = finishedAt;
    }

    [[nodiscard]] std::uint64_t displayedFrames() const noexcept {
        return m_displayedFrames;
    }

    [[nodiscard]] std::uint64_t sequenceDiscontinuities() const noexcept {
        return m_sequenceDiscontinuities;
    }

    [[nodiscard]] std::uint64_t missingFrames() const noexcept {
        return m_missingFrames;
    }

    [[nodiscard]] std::uint64_t nonIncreasingSequences() const noexcept {
        return m_nonIncreasingSequences;
    }

    [[nodiscard]] Seconds sessionDuration() const {
        const auto finishedAt{m_finishedAt.value_or(Clock::now())};

        return finishedAt - m_startedAt;
    }

    [[nodiscard]] Seconds pausedDuration() const {
        if (m_pauseStartedAt) {
            return m_totalPausedTime + (Clock::now() - *m_pauseStartedAt);
        }

        return m_totalPausedTime;
    }

    [[nodiscard]] Seconds activeDuration() const {
        return std::max(Seconds::zero(), sessionDuration() - pausedDuration());
    }

    [[nodiscard]] double wallClockFps() const {
        const double elapsed{sessionDuration().count()};

        if (elapsed <= 0.0) {
            return 0.0;
        }

        return static_cast<double>(m_displayedFrames) / elapsed;
    }

    [[nodiscard]] double activeFps() const {
        const double elapsed{activeDuration().count()};

        if (elapsed <= 0.0) {
            return 0.0;
        }

        return static_cast<double>(m_displayedFrames) / elapsed;
    }

  private:
    const Clock::time_point m_startedAt;

    std::optional<Clock::time_point> m_finishedAt;

    std::optional<Clock::time_point> m_pauseStartedAt;

    Seconds m_totalPausedTime{};

    std::optional<std::uint64_t> m_previousSequence;

    std::uint64_t m_displayedFrames{};

    std::uint64_t m_sequenceDiscontinuities{};

    std::uint64_t m_missingFrames{};

    std::uint64_t m_nonIncreasingSequences{};
};

double resolveFrameRate(double fps) {
    if (!std::isfinite(fps) || fps < 1.0 || fps > 240.0) {
        return DefaultFrameRate;
    }

    return fps;
}

double toMiB(std::size_t bytes) {
    return static_cast<double>(bytes) / BytesPerMiB;
}

double toMilliseconds(Seconds duration) {
    return Milliseconds{duration}.count();
}

bool processEvents(int delay, playback_statistics& statistics,
                   registration_session* session) {
    const int key{cv::waitKey(delay)};

    if (key == 27 || key == 'q' || key == 'Q') {
        return false;
    }

    if (cv::getWindowProperty(WindowName, cv::WND_PROP_VISIBLE) < 1.0) {
        return false;
    }

    if (key == ' ') {
        statistics.togglePause();

        std::cout << (statistics.isPaused() ? "Paused\n" : "Resumed\n");
    }

    if (session && session->has_frame()) {
        bool redraw{true};

        switch (key) {
            case '1':
                session->set_view(registration_view::original);
                break;
            case '2':
                session->set_view(registration_view::registered);
                break;
            case '3':
                session->set_view(registration_view::comparison);
                break;
            case 'r':
            case 'R':
                std::cout << (session->capture_reference()
                                  ? "Reference captured\n"
                                  : "Reference rejected: insufficient usable features\n");
                break;
            case 'm':
            case 'M':
                session->toggle_mask();
                break;
            default:
                redraw = false;
                break;
        }

        if (redraw) {
            cv::imshow(WindowName, session->render());
        }
    }

    return true;
}

bool waitForNextFrame(Clock::time_point deadline, playback_statistics& statistics,
                      registration_session* session) {
    using namespace std::chrono;

    do {
        const auto remaining{ceil<milliseconds>(deadline - Clock::now()).count()};

        const int delay{statistics.isPaused() ? EventPollInterval
                                              : static_cast<int>(std::clamp<milliseconds::rep>(
                                                    remaining, 1, EventPollInterval))};

        const bool previouslyPaused{statistics.isPaused()};

        if (!processEvents(delay, statistics, session)) {
            return false;
        }

        if (previouslyPaused && !statistics.isPaused()) {
            deadline = Clock::now();
        }

    } while (statistics.isPaused() || Clock::now() < deadline);

    return true;
}

void printPerformanceReport(const playback_statistics& playback,
                            const frame_queue_statistics& queue, double targetFps,
                            Seconds shutdownDuration, bool stoppedByUser) {
    const double activeSeconds{playback.activeDuration().count()};

    const double sessionSeconds{playback.sessionDuration().count()};

    const double enqueueThroughput{
        sessionSeconds > 0.0 ? static_cast<double>(queue.frames_enqueued) / sessionSeconds : 0.0};

    const double playbackEfficiency{
        targetFps > 0.0 && activeSeconds > 0.0 ? playback.activeFps() / targetFps * 100.0 : 0.0};

    const bool frameAccountingBalanced{queue.frames_enqueued ==
                                       queue.frames_dequeued + queue.frames_dropped +
                                           static_cast<std::uint64_t>(queue.current_size)};

    std::cout << std::fixed << std::setprecision(2);

    std::cout << "\n";
    std::cout << "========================================\n";
    std::cout << "       RETRACE PERFORMANCE REPORT\n";
    std::cout << "========================================\n";

    std::cout << "\n[Session]\n";

    std::cout << "Termination: " << (stoppedByUser ? "User requested stop" : "End of stream")
              << '\n';

    std::cout << "Session duration: " << sessionSeconds << " s\n";

    std::cout << "Paused duration: " << playback.pausedDuration().count() << " s\n";

    std::cout << "Active duration: " << activeSeconds << " s\n";

    std::cout << "Shutdown duration: " << toMilliseconds(shutdownDuration) << " ms\n";

    std::cout << "\n[Throughput]\n";

    std::cout << "Target FPS: " << targetFps << '\n';

    std::cout << "Wall-clock playback FPS: " << playback.wallClockFps() << '\n';

    std::cout << "Active playback FPS: " << playback.activeFps() << '\n';

    std::cout << "Playback rate / target: " << playbackEfficiency << "%\n";

    std::cout << "Average enqueue throughput: " << enqueueThroughput << " frames/s\n";

    std::cout << "\n[Frame accounting]\n";

    std::cout << "Frames enqueued: " << queue.frames_enqueued << '\n';

    std::cout << "Frames dequeued: " << queue.frames_dequeued << '\n';

    std::cout << "Frames displayed: " << playback.displayedFrames() << '\n';

    std::cout << "Frames dropped: " << queue.frames_dropped << '\n';

    std::cout << "Rejected pushes: " << queue.rejected_pushes << '\n';

    std::cout << "Frames remaining in queue: " << queue.current_size << '\n';

    std::cout << "Sequence discontinuities: " << playback.sequenceDiscontinuities() << '\n';

    std::cout << "Missing intermediate sequence IDs: " << playback.missingFrames() << '\n';

    std::cout << "Non-increasing sequence IDs: " << playback.nonIncreasingSequences() << '\n';

    std::cout << "Queue accounting: " << (frameAccountingBalanced ? "PASS" : "FAIL") << '\n';

    std::cout << "\n[Queue occupancy and memory]\n";

    std::cout << "Queue capacity: " << queue.capacity << '\n';

    std::cout << "High-water mark: " << queue.high_water_mark << " / " << queue.capacity << '\n';

    std::cout << "Peak occupancy: " << queue.peak_occupancy_percentage() << "%\n";

    std::cout << "Current queued pixel memory: " << toMiB(queue.queued_bytes) << " MiB\n";

    std::cout << "Peak queued pixel memory: " << toMiB(queue.peak_queued_bytes) << " MiB\n";

    std::cout << "\n[Producer backpressure]\n";

    std::cout << "Producer wait count: " << queue.producer_wait_count << '\n';

    std::cout << "Total producer wait time: " << queue.producer_wait_time.count() << " s\n";

    std::cout << "Average producer wait: " << toMilliseconds(queue.average_producer_wait())
              << " ms\n";

    std::cout << "\n[Frame retrieval latency]\n";

    std::cout << "Retrieval timeouts: " << queue.retrieval_timeouts << '\n';

    std::cout << "Average frame latency: " << toMilliseconds(queue.average_frame_latency())
              << " ms\n";

    std::cout << "Maximum frame latency: " << toMilliseconds(queue.maximum_frame_latency)
              << " ms\n";

    std::cout << "\n========================================\n";
}

} // namespace

int playVideo(const std::string& path, const playback_options& options) {
    std::optional<registration_session> registration;

    if (options.registration_enabled || options.calibration_path) {
        std::optional<camera_calibration> calibration;

        if (options.calibration_path) {
            calibration.emplace(load_camera_calibration(*options.calibration_path));
        }

        registration.emplace(std::move(calibration));
    }

    auto* session = registration ? &*registration : nullptr;

    auto source{std::make_unique<VideoFileFrameSource>(path)};

    const double reportedFps{source->frames_per_second()};

    const double fps{resolveFrameRate(reportedFps)};

    const auto frameDuration{
        std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / fps))};

    std::cout << "Opening: " << path << '\n';

    std::cout << "Reported frame rate: " << reportedFps << '\n';

    std::cout << "Playback frame rate: " << fps << '\n';

    std::cout << "Frame queue capacity: " << FrameQueueCapacity << '\n';

    std::cout << "Frame retrieval timeout: " << FrameRetrievalTimeout.count() << " ms\n";

    std::cout << "\nControls:\n";
    std::cout << "Space: Pause / Resume\n";
    std::cout << "Q or Escape: Quit\n";

    if (session) {
        std::cout << "1: Original view\n"
                  << "2: Registered view\n"
                  << "3: Side-by-side comparison\n"
                  << "R: Capture current frame as reference\n"
                  << "M: Toggle validity mask\n";
    }

    std::cout << '\n';

    const window_cleanup cleanup{};

    cv::namedWindow(WindowName, cv::WINDOW_NORMAL);

    playback_statistics playback{Clock::now()};

    frame_pipeline pipeline{std::move(source), FrameQueueCapacity};

    bool stoppedByUser{};

    while (true) {
        if (playback.isPaused()) {
            if (!processEvents(EventPollInterval, playback, session)) {
                stoppedByUser = true;

                break;
            }

            continue;
        }

        const auto frameStart{Clock::now()};

        auto result{pipeline.nextFrameFor(FrameRetrievalTimeout)};

        if (result.status == frame_pop_status::timeout) {
            if (!processEvents(1, playback, session)) {
                stoppedByUser = true;

                break;
            }

            continue;
        }

        if (result.status == frame_pop_status::closed) {
            break;
        }

        const auto& frame{result.frame.value()};

        if (playback.displayedFrames() == 0) {
            std::cout << "Resolution: " << frame.width() << " x " << frame.height() << '\n';

            std::cout << "Channels: " << frame.channels() << '\n';

            std::cout << "Bytes per frame: " << frame.size_bytes() << '\n';
        }

        if (session) {
            session->process(frame.image());
            cv::imshow(WindowName, session->render());
        } else {
            cv::imshow(WindowName, frame.image());
        }

        playback.recordFrame(frame.sequence_number());

        if (!waitForNextFrame(frameStart + frameDuration, playback, session)) {
            stoppedByUser = true;

            break;
        }
    }

    const auto playbackFinishedAt{Clock::now()};

    playback.finish(playbackFinishedAt);

    pipeline.stop();

    const Seconds shutdownDuration{Clock::now() - playbackFinishedAt};

    const auto queueStatistics{pipeline.statistics()};

    printPerformanceReport(playback, queueStatistics, fps, shutdownDuration, stoppedByUser);

    if (session) {
        session->print_report(std::cout);
    }

    if (playback.displayedFrames() == 0 && !stoppedByUser) {
        std::cerr << "No frames could be acquired.\n";

        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

} // namespace retrace::app
