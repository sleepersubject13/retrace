#include "retrace/calibration/camera_calibration.hxx"

#include <cmath>
#include <stdexcept>

namespace retrace {

camera_calibration::camera_calibration(cv::Size image_size, const cv::Matx33d& camera_matrix,
                                       const distortion_coefficients_type& distortion_coefficients)
    : m_image_size{image_size}, m_camera_matrix{camera_matrix},
      m_distortion_coefficients{distortion_coefficients} {

    if (m_image_size.width <= 0 || m_image_size.height <= 0) {
        throw std::invalid_argument{"Calibration image dimensions must be positive"};
    }

    // Reject non-finite camera matrix values.
    for (const double value : m_camera_matrix.val) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument{"Camera matrix must contain finite values"};
        }
    }

    // Both focal lengths must be positive.
    if (fx() <= 0.0 || fy() <= 0.0) {
        throw std::invalid_argument{"Camera focal lengths must be positive"};
    }

    // Validate the standard zero-skew pinhole camera matrix.
    if (m_camera_matrix(0, 1) != 0.0 || m_camera_matrix(1, 0) != 0.0 ||
        m_camera_matrix(2, 0) != 0.0 || m_camera_matrix(2, 1) != 0.0 ||
        m_camera_matrix(2, 2) != 1.0) {

        throw std::invalid_argument{"Invalid pinhole camera matrix structure"};
    }

    // Reject non-finite distortion coefficients.
    for (const double coefficient : m_distortion_coefficients.val) {
        if (!std::isfinite(coefficient)) {
            throw std::invalid_argument{"Distortion coefficients must be finite"};
        }
    }
}

cv::Size camera_calibration::image_size() const noexcept {
    return m_image_size;
}

cv::Matx33d camera_calibration::camera_matrix() const noexcept {
    return m_camera_matrix;
}

camera_calibration::distortion_coefficients_type
camera_calibration::distortion_coefficients() const noexcept {
    return m_distortion_coefficients;
}

double camera_calibration::fx() const noexcept {
    return m_camera_matrix(0, 0);
}

double camera_calibration::fy() const noexcept {
    return m_camera_matrix(1, 1);
}

double camera_calibration::cx() const noexcept {
    return m_camera_matrix(0, 2);
}

double camera_calibration::cy() const noexcept {
    return m_camera_matrix(1, 2);
}

bool camera_calibration::supports_image_size(cv::Size image_size) const noexcept {

    return m_image_size == image_size;
}

} // namespace retrace