#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include <opencv2/core.hpp>

namespace retrace {

class chessboard_pattern final {
  public:
    chessboard_pattern(cv::Size pattern_size, float square_size);

    [[nodiscard]] cv::Size pattern_size() const noexcept;

    [[nodiscard]] float square_size() const noexcept;

    [[nodiscard]] std::size_t corner_count() const noexcept;

    [[nodiscard]] std::vector<cv::Point3f> object_points() const;

  private:
    cv::Size m_pattern_size;

    float m_square_size;
};

[[nodiscard]] std::optional<std::vector<cv::Point2f>>
detect_chessboard_corners(const cv::Mat& image, const chessboard_pattern& pattern);

} // namespace retrace