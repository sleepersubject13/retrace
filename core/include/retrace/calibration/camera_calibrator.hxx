#pragma once

#include <cstddef>
#include <vector>

#include <opencv2/core.hpp>

#include "retrace/calibration/camera_calibration.hxx"
#include "retrace/calibration/chessboard_pattern.hxx"

namespace retrace {

struct camera_calibration_result {
    camera_calibration calibration;

    double rms_reprojection_error;

    std::vector<double> per_view_errors;
};

class camera_calibrator final {
  public:
    static constexpr std::size_t minimum_observations{5};

    camera_calibrator(chessboard_pattern pattern, cv::Size image_size);

    [[nodiscard]] bool add_image(const cv::Mat& image);

    void add_observation(std::vector<cv::Point2f> corners);

    [[nodiscard]] std::size_t observation_count() const noexcept;

    [[nodiscard]] bool ready() const noexcept;

    [[nodiscard]] cv::Size image_size() const noexcept;

    [[nodiscard]] const chessboard_pattern& pattern() const noexcept;

    void clear() noexcept;

    [[nodiscard]] camera_calibration_result calibrate() const;

  private:
    chessboard_pattern m_pattern;

    cv::Size m_image_size;

    std::vector<std::vector<cv::Point2f>> m_observations;
};

} // namespace retrace