
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <ratio>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

#include <opencv2/core.hpp>

#include "retrace/camera/frame.hxx"

#include "retrace/camera/iframe_source.hxx"
#include "retrace/concurrency/frame_pipeline.hxx"
#include "retrace/concurrency/frame_queue_policy.hxx"
#include "retrace/concurrency/frame_queue_statistics.hxx"

namespace {

using Clock = retrace::Frame::Clock;

using Seconds = std::chrono::duration<double>;

using Milliseconds = std::chrono::duration<double, std::milli>;

using retrace::Frame;
using retrace::frame_pipeline;
using retrace::frame_queue_policy;
using retrace::frame_queue_statistics;
using retrace::IFrameSource;

using namespace std::chrono_literals;

constexpr double BytesPerMiB{1024.0 * 1024.0};

constexpr std::uint64_t BenchmarkFrameCount{300};

constexpr int FrameWidth{1280};

constexpr int FrameHeight{720};

constexpr std::size_t QueueCapacity{4};

struct benchmark_configuration {
    std::string_view name;

    std::uint64_t frame_count;

    int width;
    int height;

    std::size_t queue_capacity;

    frame_queue_policy policy;

    Seconds producer_interval;

    Seconds consumer_interval;
};

struct benchmark_result {
    benchmark_configuration configuration;

    frame_queue_statistics queue_statistics;

    Seconds elapsed{};

    std::uint64_t consumed_frames{};

    std::uint64_t missing_sequence_ids{};

    std::uint64_t non_increasing_sequences{};

    std::optional<std::uint64_t> first_sequence{};

    std::optional<std::uint64_t> last_sequence{};

    [[nodiscard]] double consumed_fps() const noexcept {
        if (elapsed.count() <= 0.0) {
            return 0.0;
        }

        return static_cast<double>(consumed_frames) / elapsed.count();
    }

    [[nodiscard]] double offered_fps() const noexcept {
        if (elapsed.count() <= 0.0) {
            return 0.0;
        }

        return static_cast<double>(queue_statistics.total_push_attempts()) / elapsed.count();
    }

    [[nodiscard]] bool valid() const noexcept {
        const auto& statistics{queue_statistics};

        if (statistics.policy != configuration.policy ||
            statistics.capacity != configuration.queue_capacity) {
            return false;
        }

        if (!statistics.accounting_balanced()) {
            return false;
        }

        if (statistics.total_push_attempts() != configuration.frame_count) {
            return false;
        }

        if (statistics.frames_dequeued != consumed_frames) {
            return false;
        }

        if (consumed_frames + statistics.total_dropped_frames() != configuration.frame_count) {
            return false;
        }

        if (statistics.current_size != 0 || statistics.queued_bytes != 0 ||
            statistics.rejected_pushes != 0) {
            return false;
        }

        if (statistics.high_water_mark > configuration.queue_capacity || consumed_frames == 0 ||
            non_increasing_sequences != 0 || !first_sequence || !last_sequence) {
            return false;
        }

        if (*first_sequence >= configuration.frame_count ||
            *last_sequence >= configuration.frame_count) {
            return false;
        }

        const auto leadingMissing{*first_sequence};

        const auto trailingMissing{configuration.frame_count - 1 - *last_sequence};

        if (leadingMissing + missing_sequence_ids + trailingMissing !=
            statistics.total_dropped_frames()) {
            return false;
        }

        if (configuration.policy == frame_queue_policy::block &&
            statistics.total_dropped_frames() != 0) {
            return false;
        }

        if (configuration.policy != frame_queue_policy::block &&
            statistics.producer_wait_count != 0) {
            return false;
        }

        return true;
    }
};

[[nodiscard]] std::string_view policyName(frame_queue_policy policy) {
    switch (policy) {
    case frame_queue_policy::block:
        return "block";

    case frame_queue_policy::drop_oldest:
        return "drop_oldest";

    case frame_queue_policy::drop_newest:
        return "drop_newest";
    }

    throw std::invalid_argument{"Unknown benchmark queue policy"};
}

[[nodiscard]] double toMilliseconds(Seconds duration) noexcept {
    return Milliseconds{duration}.count();
}

[[nodiscard]] double toMiB(std::size_t bytes) noexcept {
    return static_cast<double>(bytes) / BytesPerMiB;
}

[[nodiscard]] double nominalRate(Seconds interval) noexcept {
    if (interval.count() <= 0.0) {
        return 0.0;
    }

    return 1.0 / interval.count();
}

class synthetic_frame_source final : public IFrameSource {
  public:
    explicit synthetic_frame_source(const benchmark_configuration& configuration)
        : m_frameCount{configuration.frame_count}, m_interval{configuration.producer_interval},
          m_image{configuration.height, configuration.width, CV_8UC3, cv::Scalar(32, 64, 128)} {
    }

    [[nodiscard]] std::optional<Frame> read() override {
        if (m_nextSequence >= m_frameCount) {
            return std::nullopt;
        }

        // Pace acquisition relative to the previous
        // frame's acquisition timestamp.
        //
        // If the producer was blocked by the queue,
        // an expired deadline does not cause a burst
        // of catch-up frames.

        if (m_nextAcquisition) {
            std::this_thread::sleep_until(*m_nextAcquisition);
        }

        const auto acquiredAt{Clock::now()};

        m_nextAcquisition = acquiredAt + std::chrono::duration_cast<Clock::duration>(m_interval);

        // Change one pixel so successive synthetic
        // images do not have identical contents.

        auto& pixel{m_image.at<cv::Vec3b>(0, 0)};

        pixel[0] = static_cast<unsigned char>(m_nextSequence % 256);

        Frame frame{m_image, m_nextSequence, acquiredAt};

        ++m_nextSequence;

        return frame;
    }

    [[nodiscard]] bool is_open() const override {
        return true;
    }

  private:
    const std::uint64_t m_frameCount;

    const Seconds m_interval;

    cv::Mat m_image;

    std::uint64_t m_nextSequence{};

    std::optional<Clock::time_point> m_nextAcquisition;
};

[[nodiscard]] benchmark_result runBenchmark(const benchmark_configuration& configuration) {
    if (configuration.frame_count == 0 || configuration.width <= 0 || configuration.height <= 0 ||
        configuration.queue_capacity == 0 || configuration.producer_interval.count() < 0.0 ||
        configuration.consumer_interval.count() < 0.0) {
        throw std::invalid_argument{"Invalid benchmark configuration"};
    }

    benchmark_result result{configuration, {}};

    auto source{std::make_unique<synthetic_frame_source>(configuration)};

    const auto startedAt{Clock::now()};

    frame_pipeline pipeline{std::move(source), configuration.queue_capacity, configuration.policy};

    while (true) {
        auto frame{pipeline.nextFrame()};

        if (!frame) {
            break;
        }

        const auto sequence{frame->sequence_number()};

        if (!result.first_sequence) {
            result.first_sequence = sequence;
        }

        if (result.last_sequence) {
            const auto previous{*result.last_sequence};

            if (sequence <= previous) {
                ++result.non_increasing_sequences;
            } else if (sequence - previous > 1) {
                result.missing_sequence_ids += sequence - previous - 1;
            }
        }

        result.last_sequence = sequence;

        ++result.consumed_frames;

        // Simulate processing work without performing
        // actual computer vision or GUI rendering.
        //
        // The frame remains alive during this interval.

        if (configuration.consumer_interval > Seconds::zero()) {
            std::this_thread::sleep_for(configuration.consumer_interval);
        }
    }

    pipeline.stop();

    const auto finishedAt{Clock::now()};

    result.elapsed = finishedAt - startedAt;

    result.queue_statistics = pipeline.statistics();

    return result;
}

void printBenchmarkResult(const benchmark_result& result) {
    const auto& configuration{result.configuration};

    const auto& statistics{result.queue_statistics};

    std::cout << std::fixed << std::setprecision(2);

    std::cout << "\n========================================\n";

    std::cout << "Scenario: " << configuration.name << '\n';

    std::cout << "Queue policy: " << policyName(configuration.policy) << '\n';

    std::cout << "========================================\n";

    std::cout << "\n[Workload]\n";

    std::cout << "Resolution: " << configuration.width << " x " << configuration.height << '\n';

    std::cout << "Source frames: " << configuration.frame_count << '\n';

    std::cout << "Queue capacity: " << configuration.queue_capacity << '\n';

    std::cout << "Nominal producer rate: ";

    if (configuration.producer_interval == Seconds::zero()) {
        std::cout << "Unpaced\n";
    } else {
        std::cout << nominalRate(configuration.producer_interval) << " FPS\n";
    }

    std::cout << "Consumer service interval: " << toMilliseconds(configuration.consumer_interval)
              << " ms\n";

    std::cout << "\n[Throughput]\n";

    std::cout << "Elapsed time: " << result.elapsed.count() << " s\n";

    std::cout << "Offered throughput: " << result.offered_fps() << " frames/s\n";

    std::cout << "Consumed throughput: " << result.consumed_fps() << " frames/s\n";

    std::cout << "\n[Frame accounting]\n";

    std::cout << "Completed push attempts: " << statistics.total_push_attempts() << '\n';

    std::cout << "Frames enqueued: " << statistics.frames_enqueued << '\n';

    std::cout << "Frames consumed: " << result.consumed_frames << '\n';

    std::cout << "Buffered frames evicted: " << statistics.frames_dropped << '\n';

    std::cout << "Incoming frames discarded: " << statistics.incoming_frames_dropped << '\n';

    std::cout << "Total dropped frames: " << statistics.total_dropped_frames() << '\n';

    std::cout << "Drop percentage: " << statistics.drop_percentage() << "%\n";

    std::cout << "Rejected pushes: " << statistics.rejected_pushes << '\n';

    std::cout << "Frames remaining: " << statistics.current_size << '\n';

    std::cout << "\n[Sequence integrity]\n";

    std::cout << "First consumed sequence: ";

    if (result.first_sequence) {
        std::cout << *result.first_sequence;
    } else {
        std::cout << "N/A";
    }

    std::cout << '\n';

    std::cout << "Last consumed sequence: ";

    if (result.last_sequence) {
        std::cout << *result.last_sequence;
    } else {
        std::cout << "N/A";
    }

    std::cout << '\n';

    std::cout << "Missing intermediate IDs: " << result.missing_sequence_ids << '\n';

    std::cout << "Non-increasing sequence IDs: " << result.non_increasing_sequences << '\n';

    std::cout << "\n[Queue and memory]\n";

    std::cout << "High-water mark: " << statistics.high_water_mark << " / " << statistics.capacity
              << '\n';

    std::cout << "Peak queued pixel memory: " << toMiB(statistics.peak_queued_bytes) << " MiB\n";

    std::cout << "Remaining queued pixel memory: " << toMiB(statistics.queued_bytes) << " MiB\n";

    std::cout << "\n[Backpressure]\n";

    std::cout << "Producer wait count: " << statistics.producer_wait_count << '\n';

    std::cout << "Total producer wait time: " << statistics.producer_wait_time.count() << " s\n";

    std::cout << "Average producer wait: " << toMilliseconds(statistics.average_producer_wait())
              << " ms\n";

    std::cout << "\n[Latency]\n";

    std::cout << "Average retrieval latency: " << toMilliseconds(statistics.average_frame_latency())
              << " ms\n";

    std::cout << "Maximum retrieval latency: " << toMilliseconds(statistics.maximum_frame_latency)
              << " ms\n";

    std::cout << "\nBenchmark validation: " << (result.valid() ? "PASS" : "FAIL") << '\n';
}

void printSummary(const std::array<benchmark_result, 9>& results) {
    std::cout << std::fixed << std::setprecision(2);

    std::cout << "\n========================================"
              << "========================================\n";

    std::cout << "                     RETRACE BENCHMARK SUMMARY\n";

    std::cout << "========================================"
              << "========================================\n\n";

    std::cout << std::left << std::setw(15) << "Scenario" << std::setw(15) << "Policy" << std::right
              << std::setw(10) << "FPS" << std::setw(10) << "Consumed" << std::setw(10) << "Dropped"
              << std::setw(12) << "Avg ms" << std::setw(12) << "Max ms" << std::setw(8) << "Result"
              << '\n';

    for (const auto& result : results) {
        const auto& statistics{result.queue_statistics};

        std::cout << std::left << std::setw(15) << result.configuration.name

                  << std::setw(15) << policyName(result.configuration.policy)

                  << std::right << std::setw(10) << result.consumed_fps()

                  << std::setw(10) << result.consumed_frames

                  << std::setw(10) << statistics.total_dropped_frames()

                  << std::setw(12) << toMilliseconds(statistics.average_frame_latency())

                  << std::setw(12) << toMilliseconds(statistics.maximum_frame_latency)

                  << std::setw(8) << (result.valid() ? "PASS" : "FAIL")

                  << '\n';
    }

    std::cout << '\n';
}

} // namespace

int main() {
    try {
        constexpr std::array Policies{frame_queue_policy::block, frame_queue_policy::drop_oldest,
                                      frame_queue_policy::drop_newest};

        std::array<benchmark_result, 9> results{};

        std::size_t resultIndex{};

        bool success{true};

        std::cout << "RETRACE Concurrent Pipeline Benchmark\n";
        std::cout << "Synthetic frame acquisition workloads\n";

        std::cout << "\nRunning " << results.size() << " benchmark configurations.\n";

        for (const auto policy : Policies) {
            const std::array configurations{
                benchmark_configuration{"throughput", BenchmarkFrameCount, FrameWidth, FrameHeight,
                                        QueueCapacity, policy, Seconds::zero(), Seconds::zero()},

                benchmark_configuration{"balanced", BenchmarkFrameCount, FrameWidth, FrameHeight,
                                        QueueCapacity, policy, Seconds{1.0 / 30.0},
                                        Seconds{1.0 / 60.0}},

                benchmark_configuration{"overloaded", BenchmarkFrameCount, FrameWidth, FrameHeight,
                                        QueueCapacity, policy, Seconds{1.0 / 60.0},
                                        Seconds{1.0 / 30.0}}};

            for (const auto& configuration : configurations) {
                std::cout << "\nRunning " << configuration.name << " / "
                          << policyName(configuration.policy) << "..." << std::endl;

                auto result{runBenchmark(configuration)};

                printBenchmarkResult(result);

                success &= result.valid();

                results.at(resultIndex) = result;

                ++resultIndex;
            }
        }

        printSummary(results);

        std::cout << "Overall benchmark validation: " << (success ? "PASS" : "FAIL") << '\n';

        return success ? EXIT_SUCCESS : EXIT_FAILURE;

    } catch (const std::exception& error) {
        std::cerr << "Benchmark error: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
