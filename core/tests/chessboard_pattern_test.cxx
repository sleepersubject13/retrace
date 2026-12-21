#include "retrace/calibration/chessboard_pattern.hxx"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

#include <opencv2/imgproc.hpp>

namespace {

using retrace::chessboard_pattern;
using retrace::detect_chessboard_corners;

constexpr int square_pixels{40};
constexpr int border_pixels{40};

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

cv::Mat make_chessboard(cv::Size pattern_size) {
    const int columns = pattern_size.width + 1;

    const int rows = pattern_size.height + 1;

    const int width = columns * square_pixels + 2 * border_pixels;

    const int height = rows * square_pixels + 2 * border_pixels;

    cv::Mat image{height, width, CV_8UC1, cv::Scalar{255}};

    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) {

            if ((row + col) % 2 != 0) {
                continue;
            }

            const cv::Rect square{border_pixels + col * square_pixels,
                                  border_pixels + row * square_pixels, square_pixels,
                                  square_pixels};

            cv::rectangle(image, square, cv::Scalar{0}, cv::FILLED);
        }
    }

    return image;
}

void test_pattern_properties() {
    const chessboard_pattern pattern{cv::Size{9, 6}, 25.0F};

    expect(pattern.pattern_size() == cv::Size{9, 6}, "Pattern dimensions are preserved");

    expect(pattern.square_size() == 25.0F, "Physical square size is preserved");

    expect(pattern.corner_count() == 54, "Chessboard contains 54 inner corners");
}

void test_object_points() {
    const chessboard_pattern pattern{cv::Size{9, 6}, 25.0F};

    const auto points = pattern.object_points();

    expect(points.size() == 54, "Correct number of object points is generated");

    if (points.size() != 54) {
        return;
    }

    expect(points.front() == cv::Point3f{0.0F, 0.0F, 0.0F}, "First object point is at the origin");

    expect(points[1] == cv::Point3f{25.0F, 0.0F, 0.0F}, "Horizontal spacing is correct");

    expect(points[9] == cv::Point3f{0.0F, 25.0F, 0.0F}, "Vertical spacing is correct");

    expect(points.back() == cv::Point3f{200.0F, 125.0F, 0.0F}, "Final object point is correct");

    const bool all_planar = std::all_of(points.begin(), points.end(),
                                        [](const cv::Point3f& point) { return point.z == 0.0F; });

    expect(all_planar, "All object points lie on the reference plane");
}

void test_invalid_patterns() {
    expect_invalid_argument([] { const chessboard_pattern pattern{cv::Size{0, 6}, 25.0F}; },
                            "Zero pattern width is rejected");

    expect_invalid_argument([] { const chessboard_pattern pattern{cv::Size{9, 2}, 25.0F}; },
                            "Insufficient inner corners are rejected");

    expect_invalid_argument([] { const chessboard_pattern pattern{cv::Size{9, 6}, 0.0F}; },
                            "Zero square size is rejected");

    expect_invalid_argument([] { const chessboard_pattern pattern{cv::Size{9, 6}, -25.0F}; },
                            "Negative square size is rejected");

    expect_invalid_argument(
        [] {
            const chessboard_pattern pattern{cv::Size{9, 6},
                                             std::numeric_limits<float>::quiet_NaN()};
        },
        "NaN square size is rejected");

    expect_invalid_argument(
        [] {
            const chessboard_pattern pattern{cv::Size{9, 6},
                                             std::numeric_limits<float>::infinity()};
        },
        "Infinite square size is rejected");

    expect_invalid_argument(
        [] {
            const chessboard_pattern pattern{cv::Size{std::numeric_limits<int>::max(), 6}, 25.0F};
        },
        "Excessive corner count is rejected");

    expect_invalid_argument(
        [] { const chessboard_pattern pattern{cv::Size{9, 6}, std::numeric_limits<float>::max()}; },
        "Unrepresentable object coordinates are rejected");
}

void test_grayscale_detection() {
    const chessboard_pattern pattern{cv::Size{9, 6}, 25.0F};

    const cv::Mat image = make_chessboard(pattern.pattern_size());

    const cv::Mat original = image.clone();

    const auto corners = detect_chessboard_corners(image, pattern);

    expect(corners.has_value(), "Chessboard is detected in a grayscale image");

    expect(cv::norm(image, original, cv::NORM_INF) == 0.0,
           "Detection does not modify the source image");

    if (!corners) {
        return;
    }

    expect(corners->size() == pattern.corner_count(), "All expected inner corners are detected");

    bool coordinates_correct{true};

    for (int row = 0; row < pattern.pattern_size().height; ++row) {

        for (int col = 0; col < pattern.pattern_size().width; ++col) {

            const float expected_x =
                static_cast<float>(border_pixels + (col + 1) * square_pixels) - 0.5F;

            const float expected_y =
                static_cast<float>(border_pixels + (row + 1) * square_pixels) - 0.5F;

            const bool matching_corner =
                std::any_of(corners->begin(), corners->end(),
                            [expected_x, expected_y](const cv::Point2f& corner) {
                                return std::abs(corner.x - expected_x) < 1.0F &&
                                       std::abs(corner.y - expected_y) < 1.0F;
                            });

            if (!matching_corner) {
                coordinates_correct = false;
            }
        }
    }

    expect(coordinates_correct, "Detected corners match the expected pixel coordinates");
}

void test_colour_detection() {
    const chessboard_pattern pattern{cv::Size{9, 6}, 25.0F};

    const cv::Mat grayscale = make_chessboard(pattern.pattern_size());

    cv::Mat bgr;
    cv::Mat bgra;

    cv::cvtColor(grayscale, bgr, cv::COLOR_GRAY2BGR);

    cv::cvtColor(grayscale, bgra, cv::COLOR_GRAY2BGRA);

    const auto bgr_corners = detect_chessboard_corners(bgr, pattern);

    const auto bgra_corners = detect_chessboard_corners(bgra, pattern);

    expect(bgr_corners.has_value() && bgr_corners->size() == pattern.corner_count(),
           "Chessboard detection supports BGR images");

    expect(bgra_corners.has_value() && bgra_corners->size() == pattern.corner_count(),
           "Chessboard detection supports BGRA images");
}

void test_rotated_and_blurred_chessboard() {
    const chessboard_pattern pattern{cv::Size{9, 6}, 25.0F};

    const cv::Mat image = make_chessboard(pattern.pattern_size());

    const cv::Point2f centre{static_cast<float>(image.cols) / 2.0F,
                             static_cast<float>(image.rows) / 2.0F};

    const cv::Mat transformation = cv::getRotationMatrix2D(centre, 8.0, 0.85);

    cv::Mat transformed;

    cv::warpAffine(image, transformed, transformation, image.size(), cv::INTER_LINEAR,
                   cv::BORDER_CONSTANT, cv::Scalar{255});

    cv::GaussianBlur(transformed, transformed, cv::Size{5, 5}, 0.8);

    const auto corners = detect_chessboard_corners(transformed, pattern);

    expect(corners.has_value() && corners->size() == pattern.corner_count(),
           "Chessboard is detected after rotation and mild blur");
}

void test_missing_chessboard() {
    const chessboard_pattern pattern{cv::Size{9, 6}, 25.0F};

    const cv::Mat blank{480, 640, CV_8UC1, cv::Scalar{128}};

    expect(!detect_chessboard_corners(blank, pattern).has_value(),
           "An image without a chessboard returns nullopt");

    const cv::Mat tiny{8, 8, CV_8UC1, cv::Scalar{128}};

    expect(!detect_chessboard_corners(tiny, pattern).has_value(),
           "An image that is too small returns nullopt");
}

void test_invalid_images() {
    const chessboard_pattern pattern{cv::Size{9, 6}, 25.0F};

    expect_invalid_argument(
        [&pattern] { static_cast<void>(detect_chessboard_corners(cv::Mat{}, pattern)); },
        "Empty images are rejected");

    expect_invalid_argument(
        [&pattern] {
            const cv::Mat image{480, 640, CV_32FC1, cv::Scalar{0}};

            static_cast<void>(detect_chessboard_corners(image, pattern));
        },
        "Unsupported image depths are rejected");

    expect_invalid_argument(
        [&pattern] {
            const cv::Mat image{480, 640, CV_8UC2, cv::Scalar{0}};

            static_cast<void>(detect_chessboard_corners(image, pattern));
        },
        "Unsupported channel counts are rejected");

    expect_invalid_argument(
        [&pattern] {
            const int dimensions[]{3, 4, 5};

            const cv::Mat image{3, dimensions, CV_8UC1, cv::Scalar{0}};

            static_cast<void>(detect_chessboard_corners(image, pattern));
        },
        "Non-two-dimensional images are rejected");
}

} // namespace

int main() {
    test_pattern_properties();
    test_object_points();
    test_invalid_patterns();
    test_grayscale_detection();
    test_colour_detection();
    test_rotated_and_blurred_chessboard();
    test_missing_chessboard();
    test_invalid_images();

    if (failures != 0) {
        std::cerr << '\n' << failures << " assertion(s) failed\n";

        return 1;
    }

    std::cout << "\nAll chessboard pattern tests passed.\n";

    return 0;
}