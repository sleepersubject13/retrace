#pragma once

#include <opencv2/core.hpp>

namespace retrace {

class camera_calibration final {
  public:
    using distortion_coefficients_type = cv::Vec<double, 5>;

    camera_calibration(cv::Size image_size, const cv::Matx33d& camera_matrix,
                       const distortion_coefficients_type& distortion_coefficients);

    [[nodiscard]] cv::Size image_size() const noexcept;

    [[nodiscard]] cv::Matx33d camera_matrix() const noexcept;

    [[nodiscard]] distortion_coefficients_type distortion_coefficients() const noexcept;

    [[nodiscard]] double fx() const noexcept;

    [[nodiscard]] double fy() const noexcept;

    [[nodiscard]] double cx() const noexcept;

    [[nodiscard]] double cy() const noexcept;

    [[nodiscard]] bool supports_image_size(cv::Size image_size) const noexcept;

  private:
    cv::Size m_image_size;

    cv::Matx33d m_camera_matrix;

    distortion_coefficients_type m_distortion_coefficients;
};

} // namespace retrace