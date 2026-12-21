#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include <opencv2/core.hpp>

namespace retrace {

struct registration_options {
    double reprojection_threshold{2.0};

    double minimum_inlier_ratio{0.6};
};

struct workspace_registration_result {
    cv::Matx33d homography;

    cv::Size source_size;

    cv::Size reference_size;

    std::size_t correspondence_count;

    std::size_t inlier_count;

    double inlier_ratio;

    double rms_reprojection_error;
};

struct registered_image {
    cv::Mat image;

    cv::Mat valid_mask;
};

[[nodiscard]] std::optional<workspace_registration_result> estimate_workspace_registration(
    const std::vector<cv::Point2f>& source_points, const std::vector<cv::Point2f>& reference_points,
    cv::Size source_size, cv::Size reference_size, registration_options options = {});

[[nodiscard]] registered_image warp_workspace(const cv::Mat& image,
                                              const workspace_registration_result& registration);

} // namespace retrace