#include "retrace/registration/workspace_registration.hxx"

#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

using retrace::estimate_workspace_registration;
using retrace::registration_options;
using retrace::warp_workspace;

const cv::Size image_size{200, 160};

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

std::vector<cv::Point2f> make_points() {
    std::vector<cv::Point2f> points;

    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {

            points.emplace_back(static_cast<float>(20 + col * 40),
                                static_cast<float>(20 + row * 40));
        }
    }

    return points;
}

std::vector<cv::Point2f> transform_points(const std::vector<cv::Point2f>& points,
                                          const cv::Matx33d& homography) {

    std::vector<cv::Point2f> transformed;

    cv::perspectiveTransform(points, transformed, homography);

    return transformed;
}

void test_identity_registration() {
    const auto points = make_points();

    const auto registration =
        estimate_workspace_registration(points, points, image_size, image_size);

    expect(registration.has_value(), "Identity registration succeeds");

    if (!registration) {
        return;
    }

    expect(registration->inlier_count == points.size(),
           "All identity correspondences are accepted");

    expect(registration->inlier_ratio == 1.0, "Identity registration has full inlier agreement");

    expect(registration->rms_reprojection_error < 1e-4,
           "Identity registration has negligible error");

    const cv::Mat image{image_size, CV_8UC3, cv::Scalar{20, 40, 60}};

    const auto registered = warp_workspace(image, *registration);

    expect(cv::norm(image, registered.image, cv::NORM_INF) == 0.0,
           "Identity warping preserves image pixels");

    expect(cv::countNonZero(registered.valid_mask) == image_size.area(),
           "Identity validity mask accepts all pixels");
}

void test_translation() {
    const auto source = make_points();

    const cv::Matx33d expected{1.0, 0.0, 20.0, 0.0, 1.0, 10.0, 0.0, 0.0, 1.0};

    const auto reference = transform_points(source, expected);

    const auto registration =
        estimate_workspace_registration(source, reference, image_size, image_size);

    expect(registration.has_value(), "Translation registration succeeds");

    if (!registration) {
        return;
    }

    expect(std::abs(registration->homography(0, 2) - 20.0) < 1e-4,
           "Horizontal translation is accurately estimated");

    expect(std::abs(registration->homography(1, 2) - 10.0) < 1e-4,
           "Vertical translation is accurately estimated");

    cv::Mat image{image_size, CV_8UC1, cv::Scalar{0}};

    image.at<std::uint8_t>(30, 40) = 255;

    const auto registered = warp_workspace(image, *registration);

    expect(registered.image.at<std::uint8_t>(40, 60) == 255,
           "Source pixel moves to expected reference position");

    expect(registered.valid_mask.at<std::uint8_t>(0, 0) == 0, "Border pixels are marked invalid");

    expect(registered.valid_mask.at<std::uint8_t>(40, 60) == 255,
           "Mapped interior pixels are marked valid");

    expect(cv::countNonZero(registered.valid_mask) == 180 * 150,
           "Validity mask measures the expected image overlap");

    expect(image.at<std::uint8_t>(30, 40) == 255, "Registration preserves the source image");

    expect(registered.image.data != image.data, "Registered image owns independent pixel storage");
}

void test_perspective_registration() {
    const auto source = make_points();

    const cv::Matx33d expected{1.05, 0.08, 5.0, -0.03, 0.95, 12.0, 0.0005, -0.0004, 1.0};

    const auto reference = transform_points(source, expected);

    const auto registration =
        estimate_workspace_registration(source, reference, image_size, image_size);

    expect(registration.has_value(), "Perspective registration succeeds");

    if (!registration) {
        return;
    }

    expect(registration->rms_reprojection_error < 1e-3,
           "Perspective registration has low reprojection error");

    const std::vector<cv::Point2f> unseen_points{
        cv::Point2f{35.0F, 45.0F}, cv::Point2f{85.0F, 75.0F}, cv::Point2f{150.0F, 110.0F}};

    const auto expected_points = transform_points(unseen_points, expected);

    const auto actual_points = transform_points(unseen_points, registration->homography);

    bool accurate{true};

    for (std::size_t index = 0; index < expected_points.size(); ++index) {

        const double dx = static_cast<double>(expected_points[index].x) -
                          static_cast<double>(actual_points[index].x);

        const double dy = static_cast<double>(expected_points[index].y) -
                          static_cast<double>(actual_points[index].y);

        if (std::hypot(dx, dy) > 1e-3) {
            accurate = false;

            break;
        }
    }

    expect(accurate, "Estimated homography accurately maps unseen points");
}

void test_ransac_outlier_rejection() {
    const auto source = make_points();

    const cv::Matx33d translation{1.0, 0.0, 20.0, 0.0, 1.0, 10.0, 0.0, 0.0, 1.0};

    auto reference = transform_points(source, translation);

    // Introduce one deliberately incorrect correspondence.
    reference[0] = cv::Point2f{180.0F, 140.0F};

    const auto registration =
        estimate_workspace_registration(source, reference, image_size, image_size);

    expect(registration.has_value(), "Registration succeeds despite an incorrect match");

    if (!registration) {
        return;
    }

    expect(registration->correspondence_count == 12,
           "All original correspondences are accounted for");

    expect(registration->inlier_count == 11, "RANSAC rejects the incorrect correspondence");

    expect(registration->rms_reprojection_error < 1e-3,
           "Outlier rejection preserves alignment accuracy");

    const registration_options strict_options{2.0, 1.0};

    expect(
        !estimate_workspace_registration(source, reference, image_size, image_size, strict_options)
             .has_value(),
        "Registration rejects insufficient inlier agreement");
}

void test_insufficient_points() {
    const std::vector<cv::Point2f> points{{10.0F, 10.0F}, {20.0F, 30.0F}, {40.0F, 50.0F}};

    expect(!estimate_workspace_registration(points, points, image_size, image_size).has_value(),
           "Fewer than four correspondences cannot register a workspace");
}

void test_degenerate_geometry() {
    const std::vector<cv::Point2f> collinear{
        {10.0F, 10.0F}, {20.0F, 20.0F}, {30.0F, 30.0F}, {40.0F, 40.0F}};

    expect(
        !estimate_workspace_registration(collinear, collinear, image_size, image_size).has_value(),
        "Collinear correspondences are rejected");
}

void test_invalid_inputs() {
    const auto points = make_points();

    expect_exception<std::invalid_argument>(
        [&points] {
            auto reference = points;

            reference.pop_back();

            static_cast<void>(
                estimate_workspace_registration(points, reference, image_size, image_size));
        },
        "Mismatched correspondence counts are rejected");

    expect_exception<std::invalid_argument>(
        [&points] {
            auto invalid = points;

            invalid[0].x = std::numeric_limits<float>::quiet_NaN();

            static_cast<void>(
                estimate_workspace_registration(invalid, points, image_size, image_size));
        },
        "Non-finite correspondence coordinates are rejected");

    expect_exception<std::invalid_argument>(
        [&points] {
            auto invalid = points;

            invalid[0].x = -1.0F;

            static_cast<void>(
                estimate_workspace_registration(invalid, points, image_size, image_size));
        },
        "Out-of-bounds coordinates are rejected");

    expect_exception<std::invalid_argument>(
        [&points] {
            static_cast<void>(
                estimate_workspace_registration(points, points, cv::Size{0, 160}, image_size));
        },
        "Invalid workspace dimensions are rejected");

    expect_exception<std::invalid_argument>(
        [&points] {
            static_cast<void>(estimate_workspace_registration(
                points, points, image_size, image_size, registration_options{0.0, 0.6}));
        },
        "Invalid reprojection thresholds are rejected");

    expect_exception<std::invalid_argument>(
        [&points] {
            static_cast<void>(estimate_workspace_registration(
                points, points, image_size, image_size, registration_options{2.0, 1.5}));
        },
        "Invalid minimum inlier ratios are rejected");
}

void test_invalid_warp_inputs() {
    const auto points = make_points();

    const auto registration =
        estimate_workspace_registration(points, points, image_size, image_size);

    if (!registration) {
        expect(false, "Unable to construct warp test registration");

        return;
    }

    expect_exception<std::invalid_argument>(
        [&registration] { static_cast<void>(warp_workspace(cv::Mat{}, *registration)); },
        "Empty warp images are rejected");

    expect_exception<std::invalid_argument>(
        [&registration] {
            const cv::Mat image{80, 100, CV_8UC1};

            static_cast<void>(warp_workspace(image, *registration));
        },
        "Mismatched warp dimensions are rejected");

    expect_exception<std::invalid_argument>(
        [&registration] {
            const cv::Mat image{image_size, CV_32FC1};

            static_cast<void>(warp_workspace(image, *registration));
        },
        "Unsupported warp image types are rejected");

    expect_exception<std::invalid_argument>(
        [&registration] {
            auto invalid = *registration;

            invalid.homography = cv::Matx33d::zeros();

            const cv::Mat image{image_size, CV_8UC1, cv::Scalar{0}};

            static_cast<void>(warp_workspace(image, invalid));
        },
        "Singular homographies are rejected");
}

} // namespace

int main() {
    test_identity_registration();
    test_translation();
    test_perspective_registration();
    test_ransac_outlier_rejection();
    test_insufficient_points();
    test_degenerate_geometry();
    test_invalid_inputs();
    test_invalid_warp_inputs();

    if (failures != 0) {
        std::cerr << '\n' << failures << " assertion(s) failed\n";

        return 1;
    }

    std::cout << "\nAll workspace registration tests passed.\n";

    return 0;
}