#include "retrace/camera/frame.hxx"

#include <stdexcept>

namespace retrace {
Frame::Frame(const cv::Mat& image, std::uint64_t sequence_number, Timestamp timestamp)
    : m_sequence_number{sequence_number}, m_timestamp{timestamp} {

    if (image.empty()) {
        throw std::invalid_argument{"Cannot construct a frame from an empty image"};
    }

    if (image.dims != 2) {
        throw std::invalid_argument{"A frame must contain a 2-dimensional image"};
    }

    m_image = image.clone();
}

const cv::Mat& Frame::image() const noexcept {
    return m_image;
}

std::uint64_t Frame::sequence_number() const noexcept {
    return m_sequence_number;
}

Frame::Timestamp Frame::timestamp() const noexcept {
    return m_timestamp;
}

int Frame::width() const noexcept {
    return m_image.cols;
}

int Frame::height() const noexcept {
    return m_image.rows;
}

int Frame::channels() const noexcept {
    return m_image.channels();
}

std::size_t Frame::size_bytes() const noexcept {
    return m_image.total() * m_image.elemSize();
}

bool Frame::empty() const noexcept {
    return m_image.empty();
}

} // namespace retrace