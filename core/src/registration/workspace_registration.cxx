#include "retrace/registration/workspace_registration.hxx"

#include <cmath>
#include <stdexcept>
#include <vector>

#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace retrace {

namespace {

void validate_image_size(cv::Size size) {
    constexpr int maximum_dimension{32767};

    if (size.width <= 0 || size.height <= 0 || size.width >= maximum_dimension ||
        size.height >= maximum_dimension) {

        throw std::invalid_argument{"Unsupported workspace image dimensions"};
    }
}

void validate_options(const registration_options& options) {

    if (!std::isfinite(options.reprojection_threshold) || options.reprojection_threshold <= 0.0) {

        throw std::invalid_argument{"Reprojection threshold must be finite and positive"};
    }

    if (!std::isfinite(options.minimum_inlier_ratio) || options.minimum_inlier_ratio <= 0.0 ||
        options.minimum_inlier_ratio > 1.0) {

        throw std::invalid_argument{"Minimum inlier ratio must be between zero and one"};
    }
}

void validate_points(const std::vector<cv::Point2f>& points, cv::Size size) {

    for (const auto& point : points) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y)) {

            throw std::invalid_argument{"Workspace points must be finite"};
        }

        if (point.x < 0.0F || point.y < 0.0F ||
            static_cast<double>(point.x) >= static_cast<double>(size.width) ||
            static_cast<double>(point.y) >= static_cast<double>(size.height)) {

            throw std::invalid_argument{"Workspace point lies outside image boundaries"};
        }
    }
}

bool has_sufficient_geometry(const std::vector<cv::Point2f>& points) {

    if (points.size() < 4) {
        return false;
    }

    std::vector<cv::Point2f> hull;

    cv::convexHull(points, hull);

    return hull.size() >= 3 && cv::contourArea(hull) > 1.0;
}

bool valid_homography(const cv::Matx33d& homography) {

    for (const double value : homography.val) {
        if (!std::isfinite(value)) {
            return false;
        }
    }

    cv::Mat inverse;

    const double status = cv::invert(cv::Mat{homography}, inverse, cv::DECOMP_LU);

    return status != 0.0 && cv::checkRange(inverse);
}

std::optional<cv::Point2d> project_point(const cv::Matx33d& homography, const cv::Point2f& point) {

    const double x = static_cast<double>(point.x);

    const double y = static_cast<double>(point.y);

    const cv::Vec3d projected = homography * cv::Vec3d{x, y, 1.0};

    const double scale = std::abs(homography(2, 0) * x) + std::abs(homography(2, 1) * y) +
                         std::abs(homography(2, 2));

    if (scale == 0.0 || std::abs(projected[2]) <= 1e-12 * scale) {

        return std::nullopt;
    }

    const cv::Point2d result{projected[0] / projected[2], projected[1] / projected[2]};

    if (!std::isfinite(result.x) || !std::isfinite(result.y)) {

        return std::nullopt;
    }

    return result;
}

} // namespace

std::optional<workspace_registration_result> estimate_workspace_registration(
    const std::vector<cv::Point2f>& source_points, const std::vector<cv::Point2f>& reference_points,
    cv::Size source_size, cv::Size reference_size, registration_options options) {

    validate_image_size(source_size);

    validate_image_size(reference_size);

    validate_options(options);

    if (source_points.size() != reference_points.size()) {

        throw std::invalid_argument{"Source and reference point counts must match"};
    }

    validate_points(source_points, source_size);

    validate_points(reference_points, reference_size);

    if (!has_sufficient_geometry(source_points) || !has_sufficient_geometry(reference_points)) {

        return std::nullopt;
    }

    std::vector<unsigned char> inlier_mask;

    const cv::Mat estimated = cv::findHomography(source_points, reference_points, cv::RANSAC,
                                                 options.reprojection_threshold, inlier_mask);

    if (estimated.empty() || estimated.rows != 3 || estimated.cols != 3 ||
        estimated.type() != CV_64FC1) {

        return std::nullopt;
    }

    if (inlier_mask.size() != source_points.size()) {
        return std::nullopt;
    }

    cv::Matx33d homography;

    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {

            homography(row, col) = estimated.at<double>(row, col);
        }
    }

    if (!valid_homography(homography)) {
        return std::nullopt;
    }

    std::size_t inlier_count{0};

    double squared_error{0.0};

    std::vector<cv::Point2f> source_inliers;

    std::vector<cv::Point2f> reference_inliers;

    for (std::size_t index = 0; index < source_points.size(); ++index) {

        if (inlier_mask[index] == 0) {
            continue;
        }

        const auto projected = project_point(homography, source_points[index]);

        if (!projected) {
            return std::nullopt;
        }

        const double dx = projected->x - static_cast<double>(reference_points[index].x);

        const double dy = projected->y - static_cast<double>(reference_points[index].y);

        squared_error += dx * dx + dy * dy;

        source_inliers.push_back(source_points[index]);

        reference_inliers.push_back(reference_points[index]);

        ++inlier_count;
    }

    if (inlier_count < 4) {
        return std::nullopt;
    }

    const double inlier_ratio =
        static_cast<double>(inlier_count) / static_cast<double>(source_points.size());

    if (inlier_ratio < options.minimum_inlier_ratio) {

        return std::nullopt;
    }

    if (!has_sufficient_geometry(source_inliers) || !has_sufficient_geometry(reference_inliers)) {

        return std::nullopt;
    }

    const double rms_error = std::sqrt(squared_error / static_cast<double>(inlier_count));

    if (!std::isfinite(rms_error) || rms_error > options.reprojection_threshold) {

        return std::nullopt;
    }

    return workspace_registration_result{
        homography,   source_size,  reference_size, source_points.size(),
        inlier_count, inlier_ratio, rms_error};
}

registered_image warp_workspace(const cv::Mat& image,
                                const workspace_registration_result& registration) {

    validate_image_size(registration.source_size);

    validate_image_size(registration.reference_size);

    if (image.empty()) {
        throw std::invalid_argument{"Cannot register an empty workspace image"};
    }

    if (image.dims != 2 || image.size() != registration.source_size) {

        throw std::invalid_argument{"Workspace image does not match registration dimensions"};
    }

    if (image.depth() != CV_8U ||
        (image.channels() != 1 && image.channels() != 3 && image.channels() != 4)) {

        throw std::invalid_argument{"Unsupported workspace image type"};
    }

    if (!valid_homography(registration.homography)) {
        throw std::invalid_argument{"Workspace homography is invalid"};
    }

    registered_image result;

    cv::warpPerspective(image, result.image, registration.homography, registration.reference_size,
                        cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar::all(0));

    // Track whether each destination pixel is fully
    // supported by pixels from the original image.
    const cv::Mat source_coverage{image.size(), CV_32FC1, cv::Scalar{1.0}};

    cv::Mat warped_coverage;

    cv::warpPerspective(source_coverage, warped_coverage, registration.homography,
                        registration.reference_size, cv::INTER_LINEAR, cv::BORDER_CONSTANT,
                        cv::Scalar{0.0});

    cv::compare(warped_coverage, cv::Scalar{1.0}, result.valid_mask, cv::CMP_GE);

    return result;
}

} // namespace retrace