#include "retrace/calibration/camera_calibration.hxx"

#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

using retrace::camera_calibration;

using distortion_coefficients_type = camera_calibration::distortion_coefficients_type;

int failures{0};

void expect(bool condition, const char* description) {
    if (condition) {
        std::cout << "[PASS] " << description << '\n';
    } else {
        std::cerr << "[FAIL] " << description << '\n';
        ++failures;
    }
}

template <typename Callable>
void expect_invalid_argument(Callable&& callable, const char* description) {

    try {
        callable();

        expect(false, description);
    } catch (const std::invalid_argument&) {
        expect(true, description);
    } catch (const std::exception&) {
        expect(false, description);
    }
}

cv::Matx33d make_camera_matrix() {
    return cv::Matx33d{800.0, 0.0, 640.0, 0.0, 805.0, 360.0, 0.0, 0.0, 1.0};
}

distortion_coefficients_type make_distortion_coefficients() {
    return distortion_coefficients_type{-0.15, 0.03, 0.001, -0.002, 0.005};
}

void test_valid_calibration() {
    const camera_calibration calibration{cv::Size{1280, 720}, make_camera_matrix(),
                                         make_distortion_coefficients()};

    expect(calibration.image_size() == cv::Size{1280, 720},
           "Calibration preserves image dimensions");

    expect(calibration.fx() == 800.0, "Horizontal focal length is correct");

    expect(calibration.fy() == 805.0, "Vertical focal length is correct");

    expect(calibration.cx() == 640.0, "Horizontal principal point is correct");

    expect(calibration.cy() == 360.0, "Vertical principal point is correct");

    const auto coefficients = calibration.distortion_coefficients();

    expect(coefficients[0] == -0.15 && coefficients[1] == 0.03 && coefficients[2] == 0.001 &&
               coefficients[3] == -0.002 && coefficients[4] == 0.005,
           "All distortion coefficients are preserved");

    expect(calibration.supports_image_size(cv::Size{1280, 720}),
           "Matching image dimensions are accepted");

    expect(!calibration.supports_image_size(cv::Size{1920, 1080}),
           "Different image dimensions are rejected");

    expect(!calibration.supports_image_size(cv::Size{720, 1280}),
           "Swapped image dimensions are rejected");
}

void test_invalid_image_dimensions() {
    expect_invalid_argument(
        [] {
            const camera_calibration calibration{cv::Size{0, 720}, make_camera_matrix(),
                                                 make_distortion_coefficients()};
        },
        "Zero image width is rejected");

    expect_invalid_argument(
        [] {
            const camera_calibration calibration{cv::Size{1280, 0}, make_camera_matrix(),
                                                 make_distortion_coefficients()};
        },
        "Zero image height is rejected");

    expect_invalid_argument(
        [] {
            const camera_calibration calibration{cv::Size{-1280, 720}, make_camera_matrix(),
                                                 make_distortion_coefficients()};
        },
        "Negative image dimensions are rejected");
}

void test_invalid_focal_lengths() {
    expect_invalid_argument(
        [] {
            auto matrix = make_camera_matrix();

            matrix(0, 0) = 0.0;

            const camera_calibration calibration{cv::Size{1280, 720}, matrix,
                                                 make_distortion_coefficients()};
        },
        "Zero horizontal focal length is rejected");

    expect_invalid_argument(
        [] {
            auto matrix = make_camera_matrix();

            matrix(1, 1) = -805.0;

            const camera_calibration calibration{cv::Size{1280, 720}, matrix,
                                                 make_distortion_coefficients()};
        },
        "Negative vertical focal length is rejected");
}

void test_invalid_matrix_structure() {
    expect_invalid_argument(
        [] {
            auto matrix = make_camera_matrix();

            matrix(0, 1) = 2.0;

            const camera_calibration calibration{cv::Size{1280, 720}, matrix,
                                                 make_distortion_coefficients()};
        },
        "Non-zero camera matrix skew is rejected");

    expect_invalid_argument(
        [] {
            auto matrix = make_camera_matrix();

            matrix(2, 0) = 1.0;

            const camera_calibration calibration{cv::Size{1280, 720}, matrix,
                                                 make_distortion_coefficients()};
        },
        "Invalid camera matrix bottom row is rejected");

    expect_invalid_argument(
        [] {
            auto matrix = make_camera_matrix();

            matrix(2, 2) = 0.0;

            const camera_calibration calibration{cv::Size{1280, 720}, matrix,
                                                 make_distortion_coefficients()};
        },
        "Invalid homogeneous coordinate is rejected");
}

void test_non_finite_values() {
    expect_invalid_argument(
        [] {
            auto matrix = make_camera_matrix();

            matrix(0, 2) = std::numeric_limits<double>::quiet_NaN();

            const camera_calibration calibration{cv::Size{1280, 720}, matrix,
                                                 make_distortion_coefficients()};
        },
        "NaN camera matrix values are rejected");

    expect_invalid_argument(
        [] {
            auto matrix = make_camera_matrix();

            matrix(0, 0) = std::numeric_limits<double>::infinity();

            const camera_calibration calibration{cv::Size{1280, 720}, matrix,
                                                 make_distortion_coefficients()};
        },
        "Infinite camera matrix values are rejected");

    expect_invalid_argument(
        [] {
            auto coefficients = make_distortion_coefficients();

            coefficients[0] = std::numeric_limits<double>::quiet_NaN();

            const camera_calibration calibration{cv::Size{1280, 720}, make_camera_matrix(),
                                                 coefficients};
        },
        "NaN distortion coefficients are rejected");

    expect_invalid_argument(
        [] {
            auto coefficients = make_distortion_coefficients();

            coefficients[4] = std::numeric_limits<double>::infinity();

            const camera_calibration calibration{cv::Size{1280, 720}, make_camera_matrix(),
                                                 coefficients};
        },
        "Infinite distortion coefficients are rejected");
}

void test_zero_distortion() {
    const camera_calibration calibration{cv::Size{1280, 720}, make_camera_matrix(),
                                         distortion_coefficients_type{0.0, 0.0, 0.0, 0.0, 0.0}};

    const auto coefficients = calibration.distortion_coefficients();

    bool all_zero{true};

    for (const double coefficient : coefficients.val) {
        if (coefficient != 0.0) {
            all_zero = false;
        }
    }

    expect(all_zero, "A camera model with zero lens distortion is accepted");
}

void test_value_semantics() {
    auto matrix = make_camera_matrix();

    auto coefficients = make_distortion_coefficients();

    const camera_calibration calibration{cv::Size{1280, 720}, matrix, coefficients};

    matrix(0, 0) = 100.0;

    coefficients[0] = 10.0;

    expect(calibration.fx() == 800.0, "Calibration owns its camera matrix values");

    expect(calibration.distortion_coefficients()[0] == -0.15,
           "Calibration owns its distortion coefficients");

    auto returned_matrix = calibration.camera_matrix();

    returned_matrix(0, 0) = 500.0;

    expect(returned_matrix(0, 0) == 500.0 && calibration.fx() == 800.0,
           "Modifying a returned matrix does not change calibration");

    auto returned_coefficients = calibration.distortion_coefficients();

    returned_coefficients[0] = 20.0;

    expect(returned_coefficients[0] == 20.0 && calibration.distortion_coefficients()[0] == -0.15,
           "Modifying returned coefficients does not change calibration");

    const auto copied_calibration = calibration;

    expect(copied_calibration.fx() == calibration.fx() &&
               copied_calibration.fy() == calibration.fy() &&
               copied_calibration.cx() == calibration.cx() &&
               copied_calibration.cy() == calibration.cy() &&
               copied_calibration.image_size() == calibration.image_size(),
           "Calibration objects support value copying");
}

} // namespace

int main() {
    test_valid_calibration();
    test_invalid_image_dimensions();
    test_invalid_focal_lengths();
    test_invalid_matrix_structure();
    test_non_finite_values();
    test_zero_distortion();
    test_value_semantics();

    if (failures != 0) {
        std::cerr << '\n' << failures << " assertion(s) failed\n";

        return 1;
    }

    std::cout << "\nAll camera calibration tests passed.\n";

    return 0;
}