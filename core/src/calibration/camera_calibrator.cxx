#include "retrace/calibration/camera_calibrator.hxx"

#include <cmath>
#include <stdexcept>
#include <utility>

#include <opencv2/calib3d.hpp>

namespace retrace {

camera_calibrator::camera_calibrator(chessboard_pattern pattern, cv::Size image_size)
    : m_pattern{std::move(pattern)}, m_image_size{image_size} {

    if (m_image_size.width <= 0 || m_image_size.height <= 0) {

        throw std::invalid_argument{"Calibration image dimensions must be positive"};
    }
}

bool camera_calibrator::add_image(const cv::Mat& image) {
    if (image.empty()) {
        throw std::invalid_argument{"Cannot add an empty calibration image"};
    }

    if (image.dims != 2) {
        throw std::invalid_argument{"Calibration requires a two-dimensional image"};
    }

    if (image.size() != m_image_size) {
        throw std::invalid_argument{"Image resolution does not match calibration resolution"};
    }

    auto corners = detect_chessboard_corners(image, m_pattern);

    if (!corners) {
        return false;
    }

    add_observation(std::move(*corners));

    return true;
}

void camera_calibrator::add_observation(std::vector<cv::Point2f> corners) {

    if (corners.size() != m_pattern.corner_count()) {
        throw std::invalid_argument{"Observation contains an incorrect number of corners"};
    }

    for (const auto& corner : corners) {
        if (!std::isfinite(corner.x) || !std::isfinite(corner.y)) {

            throw std::invalid_argument{"Observation contains non-finite coordinates"};
        }

        if (corner.x < 0.0F || corner.y < 0.0F ||
            static_cast<double>(corner.x) >= static_cast<double>(m_image_size.width) ||
            static_cast<double>(corner.y) >= static_cast<double>(m_image_size.height)) {

            throw std::invalid_argument{"Observation contains coordinates outside the image"};
        }
    }

    m_observations.push_back(std::move(corners));
}

std::size_t camera_calibrator::observation_count() const noexcept {
    return m_observations.size();
}

bool camera_calibrator::ready() const noexcept {
    return observation_count() >= minimum_observations;
}

cv::Size camera_calibrator::image_size() const noexcept {
    return m_image_size;
}

const chessboard_pattern& camera_calibrator::pattern() const noexcept {
    return m_pattern;
}

void camera_calibrator::clear() noexcept {
    m_observations.clear();
}

camera_calibration_result camera_calibrator::calibrate() const {

    if (!ready()) {
        throw std::logic_error{"Insufficient observations for camera calibration"};
    }

    // Every image contains observations of the same
    // physical chessboard geometry.
    const auto reference_points = m_pattern.object_points();

    const std::vector<std::vector<cv::Point3f>> object_points(m_observations.size(),
                                                              reference_points);

    cv::Mat camera_matrix = cv::Mat::eye(3, 3, CV_64F);

    cv::Mat distortion_coefficients = cv::Mat::zeros(5, 1, CV_64F);

    std::vector<cv::Mat> rotation_vectors;

    std::vector<cv::Mat> translation_vectors;

    std::vector<double> per_view_errors;

    const double rms_error = cv::calibrateCamera(
        object_points, m_observations, m_image_size, camera_matrix, distortion_coefficients,
        rotation_vectors, translation_vectors, cv::noArray(), cv::noArray(), per_view_errors, 0,
        cv::TermCriteria{cv::TermCriteria::EPS | cv::TermCriteria::MAX_ITER, 100, 1e-9});

    if (!std::isfinite(rms_error) || rms_error < 0.0) {
        throw std::runtime_error{"Calibration produced an invalid reprojection error"};
    }

    if (camera_matrix.rows != 3 || camera_matrix.cols != 3 || camera_matrix.type() != CV_64FC1) {

        throw std::runtime_error{"Calibration produced an invalid camera matrix"};
    }

    if (distortion_coefficients.total() != 5 || distortion_coefficients.type() != CV_64FC1) {

        throw std::runtime_error{"Calibration produced unsupported distortion coefficients"};
    }

    if (per_view_errors.size() != m_observations.size()) {
        throw std::runtime_error{"Calibration produced an incorrect number of view errors"};
    }

    for (const double error : per_view_errors) {
        if (!std::isfinite(error) || error < 0.0) {
            throw std::runtime_error{"Calibration produced an invalid per-view error"};
        }
    }

    // Convert OpenCV's dynamically sized camera matrix
    // into our fixed-size representation.
    cv::Matx33d fixed_camera_matrix;

    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {

            fixed_camera_matrix(row, col) = camera_matrix.at<double>(row, col);
        }
    }

    const cv::Mat flattened_coefficients = distortion_coefficients.reshape(1, 1);

    camera_calibration::distortion_coefficients_type fixed_distortion_coefficients;

    for (int index = 0; index < 5; ++index) {
        fixed_distortion_coefficients[index] = flattened_coefficients.at<double>(0, index);
    }

    return camera_calibration_result{
        camera_calibration{m_image_size, fixed_camera_matrix, fixed_distortion_coefficients},
        rms_error, std::move(per_view_errors)};
}

} // namespace retrace