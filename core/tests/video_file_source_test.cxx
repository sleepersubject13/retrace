
#include "retrace/camera/video_file_source.hxx"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <type_traits>

#include <opencv2/videoio.hpp>

namespace {

constexpr int FrameWidth{64};
constexpr int FrameHeight{48};
constexpr int FrameCount{5};

constexpr double FrameRate{10.0};

bool expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        return false;
    }

    std::cout << "[PASS] " << message << '\n';
    return true;
}

void createTestVideo(const std::filesystem::path& path) {
    const auto codec = cv::VideoWriter::fourcc('M', 'J', 'P', 'G');

    cv::VideoWriter writer(path.string(), codec, FrameRate, cv::Size(FrameWidth, FrameHeight));

    if (!writer.isOpened()) {
        throw std::runtime_error("Unable to create test video");
    }

    for (int index{}; index < FrameCount; ++index) {
        cv::Mat image(FrameHeight, FrameWidth, CV_8UC3,
                      cv::Scalar(200 - index * 40, 60 + index * 20, index * 55));

        writer.write(image);
    }
}

} // namespace

int main() {
    using retrace::IFrameSource;
    using retrace::VideoFileFrameSource;

    static_assert(std::is_abstract<IFrameSource>::value);
    static_assert(std::has_virtual_destructor<IFrameSource>::value);

    static_assert(std::is_base_of<IFrameSource, VideoFileFrameSource>::value);

    static_assert(!std::is_copy_constructible<VideoFileFrameSource>::value);

    const std::filesystem::path videoPath{"retrace_test_video.avi"};

    bool success{true};

    try {
        createTestVideo(videoPath);

        {
            VideoFileFrameSource video{videoPath.string()};

            IFrameSource& source{video};

            success &= expect(source.is_open(), "Video source opens successfully");

            success &= expect(std::abs(video.frames_per_second() - FrameRate) < 0.1,
                              "Video frame rate is correct");

            std::uint64_t count{};

            while (auto frame = source.read()) {
                success &=
                    expect(frame->sequence_number() == count, "Frame sequence number is correct");

                success &= expect(frame->width() == FrameWidth && frame->height() == FrameHeight,
                                  "Frame dimensions are correct");

                success &= expect(!frame->empty(), "Acquired frame is not empty");

                ++count;

                if (count > static_cast<std::uint64_t>(FrameCount)) {
                    throw std::runtime_error("Unexpected additional video frames");
                }
            }

            success &= expect(count == static_cast<std::uint64_t>(FrameCount),
                              "All five frames were acquired");

            success &= expect(!source.read().has_value(),
                              "Repeated read after exhaustion returns no frame");
        }

        bool rejectedInvalidPath{};

        try {
            const VideoFileFrameSource invalidSource{"nonexistent_retrace_video.avi"};
        } catch (const std::runtime_error&) {
            rejectedInvalidPath = true;
        }

        success &= expect(rejectedInvalidPath, "Nonexistent video file is rejected");

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        success = false;
    }

    std::error_code cleanupError;
    std::filesystem::remove(videoPath, cleanupError);

    if (cleanupError) {
        std::cerr << "Unable to remove test video: " << cleanupError.message() << '\n';

        success = false;
    }

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
