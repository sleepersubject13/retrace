#pragma once

#include <opencv2/core.hpp>

#include "retrace/calibration/camera_calibration.hxx"

namespace retrace {

class image_undistorter final {
  public:
    explicit image_undistorter(camera_calibration calibration);

    [[nodiscard]] cv::Mat undistort(const cv::Mat& image) const;

    [[nodiscard]] cv::Size image_size() const noexcept;

    [[nodiscard]] const camera_calibration& calibration() const noexcept;

  private:
    camera_calibration m_calibration;

    cv::Mat m_map_x;

    cv::Mat m_map_y;
};

} // namespace retrace