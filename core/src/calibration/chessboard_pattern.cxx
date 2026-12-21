#include "retrace/calibration/chessboard_pattern.hxx"

#include <cmath>
#include <limits>
#include <stdexcept>

#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace retrace {

chessboard_pattern::chessboard_pattern(cv::Size pattern_size, float square_size)
    : m_pattern_size{pattern_size}, m_square_size{square_size} {

    if (m_pattern_size.width < 3 || m_pattern_size.height < 3) {

        throw std::invalid_argument{"Chessboard must contain at least 3 x 3 inner corners"};
    }

    if (!std::isfinite(m_square_size) || m_square_size <= 0.0F) {

        throw std::invalid_argument{"Chessboard square size must be finite and positive"};
    }

    if (m_pattern_size.width > std::numeric_limits<int>::max() / m_pattern_size.height) {

        throw std::invalid_argument{"Chessboard corner count is too large"};
    }

    const double board_width =
        static_cast<double>(m_pattern_size.width - 1) * static_cast<double>(m_square_size);

    const double board_height =
        static_cast<double>(m_pattern_size.height - 1) * static_cast<double>(m_square_size);

    if (board_width > std::numeric_limits<float>::max() ||
        board_height > std::numeric_limits<float>::max()) {

        throw std::invalid_argument{"Chessboard coordinates exceed representable range"};
    }
}

cv::Size chessboard_pattern::pattern_size() const noexcept {
    return m_pattern_size;
}

float chessboard_pattern::square_size() const noexcept {
    return m_square_size;
}

std::size_t chessboard_pattern::corner_count() const noexcept {
    return static_cast<std::size_t>(m_pattern_size.width) *
           static_cast<std::size_t>(m_pattern_size.height);
}

std::vector<cv::Point3f> chessboard_pattern::object_points() const {

    std::vector<cv::Point3f> points;

    points.reserve(corner_count());

    for (int row = 0; row < m_pattern_size.height; ++row) {
        for (int col = 0; col < m_pattern_size.width; ++col) {

            points.emplace_back(static_cast<float>(col) * m_square_size,
                                static_cast<float>(row) * m_square_size, 0.0F);
        }
    }

    return points;
}

std::optional<std::vector<cv::Point2f>>
detect_chessboard_corners(const cv::Mat& image, const chessboard_pattern& pattern) {

    if (image.empty()) {
        throw std::invalid_argument{"Cannot detect chessboard corners in an empty image"};
    }

    if (image.dims != 2) {
        throw std::invalid_argument{"Chessboard detection requires a two-dimensional image"};
    }

    if (image.depth() != CV_8U) {
        throw std::invalid_argument{"Chessboard detection requires an 8-bit image"};
    }

    cv::Mat grayscale;

    switch (image.channels()) {
    case 1:
        grayscale = image;
        break;

    case 3:
        cv::cvtColor(image, grayscale, cv::COLOR_BGR2GRAY);
        break;

    case 4:
        cv::cvtColor(image, grayscale, cv::COLOR_BGRA2GRAY);
        break;

    default:
        throw std::invalid_argument{"Unsupported image channel count"};
    }

    // Images this small are unsuitable for corner refinement.
    if (grayscale.cols < 16 || grayscale.rows < 16) {
        return std::nullopt;
    }

    std::vector<cv::Point2f> corners;

    const bool found =
        cv::findChessboardCorners(grayscale, pattern.pattern_size(), corners,
                                  cv::CALIB_CB_ADAPTIVE_THRESH | cv::CALIB_CB_NORMALIZE_IMAGE);

    if (!found || corners.size() != pattern.corner_count()) {
        return std::nullopt;
    }

    // Refine the detected corner locations to subpixel precision.
    cv::cornerSubPix(
        grayscale, corners, cv::Size{5, 5}, cv::Size{-1, -1},
        cv::TermCriteria{cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, 30, 0.001});

    return corners;
}

} // namespace retrace