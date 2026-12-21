#include "retrace/calibration/camera_calibrator.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace {

using retrace::camera_calibrator;
using retrace::chessboard_pattern;

const cv::Size image_size{1280, 720};

int failures{0};

void expect(bool condition, const char* description) {
    if (condition) {
        std::cout << "[PASS] " << description << '\n';
    } else {
        std::cerr << "[FAIL] " << description << '\n';

        ++failures;
    }
}

template <typename Exception, typename Callable>
void expect_exception(Callable&& callable, const char* description) {

    try {
        callable();

        expect(false, description);
    } catch (const Exception&) {
        expect(true, description);
    } catch (const std::exception&) {
        expect(false, description);
    }
}

chessboard_pattern make_pattern() {
    return chessboard_pattern{cv::Size{9, 6}, 25.0F};
}

cv::Matx33d make_camera_matrix() {
    return cv::Matx33d{870.0, 0.0, 634.0, 0.0, 895.0, 354.0, 0.0, 0.0, 1.0};
}

cv::Vec<double, 5> make_distortion_coefficients() {
    return cv::Vec<double, 5>{-0.08, 0.02, 0.001, -0.001, 0.0};
}

std::vector<cv::Point2f> make_observation(int index) {

    const double col = static_cast<double>(index % 4);

    const double row = static_cast<double>(index / 4);

    const cv::Vec3d rotation{(row - 1.0) * 0.24, (col - 1.5) * 0.21, (col - row) * 0.07};

    const cv::Vec3d translation{-155.0 + col * 35.0, -95.0 + row * 35.0,
                                480.0 + 45.0 * static_cast<double>((index * 5) % 7)};

    std::vector<cv::Point2f> image_points;

    cv::projectPoints(make_pattern().object_points(), rotation, translation, make_camera_matrix(),
                      make_distortion_coefficients(), image_points);

    return image_points;
}

cv::Mat make_chessboard_image() {
    constexpr int square_size{40};

    constexpr int offset_x{300};

    constexpr int offset_y{150};

    cv::Mat image{image_size, CV_8UC1, cv::Scalar{255}};

    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 10; ++col) {

            if ((row + col) % 2 != 0) {
                continue;
            }

            cv::rectangle(image,
                          cv::Rect{offset_x + col * square_size, offset_y + row * square_size,
                                   square_size, square_size},
                          cv::Scalar{0}, cv::FILLED);
        }
    }

    return image;
}

void test_initial_state() {
    const camera_calibrator calibrator{make_pattern(), image_size};

    expect(calibrator.observation_count() == 0, "Calibrator initially contains no observations");

    expect(!calibrator.ready(), "Empty calibrator is not ready");

    expect(calibrator.image_size() == image_size, "Calibration image resolution is preserved");

    expect(calibrator.pattern().corner_count() == 54, "Chessboard pattern is preserved");
}

void test_invalid_resolution() {
    expect_exception<std::invalid_argument>(
        [] { const camera_calibrator calibrator{make_pattern(), cv::Size{0, 720}}; },
        "Invalid calibration resolution is rejected");
}

void test_observation_collection() {
    camera_calibrator calibrator{make_pattern(), image_size};

    for (std::size_t index = 0; index < camera_calibrator::minimum_observations - 1; ++index) {

        calibrator.add_observation(make_observation(static_cast<int>(index)));
    }

    expect(calibrator.observation_count() == camera_calibrator::minimum_observations - 1,
           "Observations are collected correctly");

    expect(!calibrator.ready(), "Calibrator requires sufficient observations");

    calibrator.add_observation(
        make_observation(static_cast<int>(camera_calibrator::minimum_observations - 1)));

    expect(calibrator.ready(), "Calibrator becomes ready at minimum observation count");

    calibrator.clear();

    expect(calibrator.observation_count() == 0, "Clearing removes all observations");

    expect(!calibrator.ready(), "Cleared calibrator is no longer ready");
}

void test_invalid_observations() {
    camera_calibrator calibrator{make_pattern(), image_size};

    expect_exception<std::invalid_argument>([&calibrator] { calibrator.add_observation({}); },
                                            "Empty observations are rejected");

    expect_exception<std::invalid_argument>(
        [&calibrator] {
            auto points = make_observation(0);

            points.pop_back();

            calibrator.add_observation(points);
        },
        "Incorrect corner count is rejected");

    expect_exception<std::invalid_argument>(
        [&calibrator] {
            auto points = make_observation(0);

            points[0].x = std::numeric_limits<float>::quiet_NaN();

            calibrator.add_observation(points);
        },
        "NaN coordinates are rejected");

    expect_exception<std::invalid_argument>(
        [&calibrator] {
            auto points = make_observation(0);

            points[0].y = std::numeric_limits<float>::infinity();

            calibrator.add_observation(points);
        },
        "Infinite coordinates are rejected");

    expect_exception<std::invalid_argument>(
        [&calibrator] {
            auto points = make_observation(0);

            points[0].x = -1.0F;

            calibrator.add_observation(points);
        },
        "Negative image coordinates are rejected");

    expect_exception<std::invalid_argument>(
        [&calibrator] {
            auto points = make_observation(0);

            points[0].x = static_cast<float>(image_size.width);

            calibrator.add_observation(points);
        },
        "Out-of-bounds image coordinates are rejected");

    expect(calibrator.observation_count() == 0,
           "Rejected observations do not modify calibrator state");
}

void test_image_collection() {
    camera_calibrator calibrator{make_pattern(), image_size};

    const cv::Mat blank{image_size, CV_8UC1, cv::Scalar{128}};

    expect(!calibrator.add_image(blank), "Images without chessboards are not accepted");

    expect(calibrator.observation_count() == 0,
           "Missing chessboard does not create an observation");

    const cv::Mat chessboard = make_chessboard_image();

    expect(calibrator.add_image(chessboard), "Valid chessboard image is accepted");

    expect(calibrator.observation_count() == 1, "Detected chessboard is stored as an observation");

    expect_exception<std::invalid_argument>(
        [&calibrator] { static_cast<void>(calibrator.add_image(cv::Mat{})); },
        "Empty calibration images are rejected");

    expect_exception<std::invalid_argument>(
        [&calibrator] {
            const cv::Mat image{480, 640, CV_8UC1, cv::Scalar{255}};

            static_cast<void>(calibrator.add_image(image));
        },
        "Mismatched image resolution is rejected");
}

void test_insufficient_observations() {
    const camera_calibrator calibrator{make_pattern(), image_size};

    expect_exception<std::logic_error>([&calibrator] { static_cast<void>(calibrator.calibrate()); },
                                       "Calibration fails with insufficient observations");
}

void test_synthetic_camera_calibration() {
    camera_calibrator calibrator{make_pattern(), image_size};

    constexpr int observations{12};

    for (int index = 0; index < observations; ++index) {
        calibrator.add_observation(make_observation(index));
    }

    expect(calibrator.observation_count() == static_cast<std::size_t>(observations),
           "All synthetic observations are collected");

    const auto result = calibrator.calibrate();

    const auto& calibration = result.calibration;

    const auto actual_matrix = make_camera_matrix();

    const auto distortion = calibration.distortion_coefficients();

    std::cout << "\n[Synthetic camera calibration]\n";

    std::cout << "Expected fx: " << actual_matrix(0, 0) << '\n';

    std::cout << "Estimated fx: " << calibration.fx() << '\n';

    std::cout << "Expected fy: " << actual_matrix(1, 1) << '\n';

    std::cout << "Estimated fy: " << calibration.fy() << '\n';

    std::cout << "Expected cx: " << actual_matrix(0, 2) << '\n';

    std::cout << "Estimated cx: " << calibration.cx() << '\n';

    std::cout << "Expected cy: " << actual_matrix(1, 2) << '\n';

    std::cout << "Estimated cy: " << calibration.cy() << '\n';

    std::cout << "RMS reprojection error: " << result.rms_reprojection_error << " pixels\n\n";

    expect(calibration.image_size() == image_size, "Calibration preserves image resolution");

    expect(std::abs(calibration.fx() - actual_matrix(0, 0)) < 5.0,
           "Horizontal focal length is accurately recovered");

    expect(std::abs(calibration.fy() - actual_matrix(1, 1)) < 5.0,
           "Vertical focal length is accurately recovered");

    expect(std::abs(calibration.cx() - actual_matrix(0, 2)) < 5.0,
           "Horizontal principal point is accurately recovered");

    expect(std::abs(calibration.cy() - actual_matrix(1, 2)) < 5.0,
           "Vertical principal point is accurately recovered");

    expect(std::abs(distortion[0] - (-0.08)) < 0.03,
           "Primary radial distortion is accurately recovered");

    expect(std::isfinite(result.rms_reprojection_error) && result.rms_reprojection_error >= 0.0 &&
               result.rms_reprojection_error < 0.05,
           "Synthetic calibration has low reprojection error");

    expect(result.per_view_errors.size() == static_cast<std::size_t>(observations),
           "A reprojection error is returned for every observation");

    const bool valid_view_errors =
        std::all_of(result.per_view_errors.begin(), result.per_view_errors.end(), [](double error) {
            return std::isfinite(error) && error >= 0.0 && error < 0.1;
        });

    expect(valid_view_errors, "Individual observations have low reprojection errors");

    expect(calibrator.observation_count() == static_cast<std::size_t>(observations),
           "Calibration preserves the collected observations");
}

} // namespace

int main() {
    test_initial_state();
    test_invalid_resolution();
    test_observation_collection();
    test_invalid_observations();
    test_image_collection();
    test_insufficient_observations();
    test_synthetic_camera_calibration();

    if (failures != 0) {
        std::cerr << '\n' << failures << " assertion(s) failed\n";

        return 1;
    }

    std::cout << "\nAll camera calibrator tests passed.\n";

    return 0;
}