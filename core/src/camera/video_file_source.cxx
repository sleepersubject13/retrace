#include "retrace/camera/video_file_source.hxx"

#include <stdexcept>

namespace retrace {
VideoFileFrameSource::VideoFileFrameSource(const std::string& path) : m_capture{path} {
    if (!m_capture.isOpened()) {
        throw std::runtime_error{"Unable to open video file: " + path};
    }
}

std::optional<Frame> VideoFileFrameSource::read() {
    if (m_exhausted) {
        return {};
    }

    cv::Mat image;

    if (!m_capture.read(image) || image.empty()) {
        m_exhausted = true;
        return {};
    }

    const auto timestamp{std::chrono::steady_clock::now()};

    std::optional<Frame> frame{
        std::in_place,
        image,
        m_next_sequence_number,
        timestamp,
    };

    ++m_next_sequence_number;

    return frame;
}

bool VideoFileFrameSource::is_open() const {
    return m_capture.isOpened();
}

double VideoFileFrameSource::frames_per_second() const {
    return m_capture.get(cv::CAP_PROP_FPS);
}
} // namespace retrace