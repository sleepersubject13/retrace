#include "retrace/calibration/image_undistorter.hxx"

#include <stdexcept>
#include <utility>

#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace retrace {

image_undistorter::image_undistorter(camera_calibration calibration)
    : m_calibration{std::move(calibration)} {

    const cv::Size size = m_calibration.image_size();

    // OpenCV's remap implementation imposes an image
    // dimension limit of less than 32767 pixels.
    constexpr int maximum_dimension{32767};

    if (size.width >= maximum_dimension || size.height >= maximum_dimension) {

        throw std::invalid_argument{"Calibration dimensions exceed supported remap limits"};
    }

    const auto camera_matrix = m_calibration.camera_matrix();

    const auto distortion_coefficients = m_calibration.distortion_coefficients();

    cv::initUndistortRectifyMap(camera_matrix, distortion_coefficients, cv::Matx33d::eye(),
                                camera_matrix, size, CV_32FC1, m_map_x, m_map_y);

    if (m_map_x.empty() || m_map_y.empty()) {
        throw std::runtime_error{"Failed to generate image correction maps"};
    }

    if (!cv::checkRange(m_map_x) || !cv::checkRange(m_map_y)) {

        throw std::runtime_error{"Correction maps contain invalid coordinates"};
    }
}

cv::Mat image_undistorter::undistort(const cv::Mat& image) const {

    if (image.empty()) {
        throw std::invalid_argument{"Cannot undistort an empty image"};
    }

    if (image.dims != 2) {
        throw std::invalid_argument{"Undistortion requires a two-dimensional image"};
    }

    if (!m_calibration.supports_image_size(image.size())) {
        throw std::invalid_argument{"Image resolution does not match calibration resolution"};
    }

    if (image.depth() != CV_8U) {
        throw std::invalid_argument{"Undistortion requires an 8-bit image"};
    }

    if (image.channels() != 1 && image.channels() != 3 && image.channels() != 4) {

        throw std::invalid_argument{"Unsupported image channel count"};
    }

    cv::Mat corrected_image;

    cv::remap(image, corrected_image, m_map_x, m_map_y, cv::INTER_LINEAR, cv::BORDER_CONSTANT,
              cv::Scalar::all(0));

    return corrected_image;
}

cv::Size image_undistorter::image_size() const noexcept {
    return m_calibration.image_size();
}

const camera_calibration& image_undistorter::calibration() const noexcept {
    return m_calibration;
}

} // namespace retrace