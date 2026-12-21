#include "retrace/registration/feature_registrar.hxx"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

#include <opencv2/imgproc.hpp>

namespace {

using retrace::feature_registrar;
using retrace::feature_registration_options;

const cv::Size image_size{640, 480};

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

cv::Mat make_textured_image() {
    cv::Mat image{image_size, CV_8UC1};

    cv::RNG generator{2026};

    generator.fill(image, cv::RNG::UNIFORM, 0, 256);

    cv::GaussianBlur(image, image, cv::Size{3, 3}, 0.6);

    for (int index = 0; index < 40; ++index) {
        const cv::Point centre{generator.uniform(40, image.cols - 40),
                               generator.uniform(40, image.rows - 40)};

        cv::circle(image, centre, generator.uniform(3, 15),
                   cv::Scalar{static_cast<double>(generator.uniform(0, 256))}, cv::FILLED);
    }

    return image;
}

cv::Mat make_translated_image(const cv::Mat& reference) {

    const cv::Matx23d translation{1.0, 0.0, 14.0, 0.0, 1.0, 9.0};

    cv::Mat image;

    cv::warpAffine(reference, image, translation, reference.size(), cv::INTER_LINEAR,
                   cv::BORDER_CONSTANT, cv::Scalar{0});

    return image;
}

void test_reference_initialization() {
    const cv::Mat reference = make_textured_image();

    const feature_registrar registrar{reference};

    expect(registrar.reference_size() == image_size, "Registrar preserves reference dimensions");

    expect(registrar.reference_feature_count() >= 12,
           "Reference image provides sufficient features");

    expect(registrar.reference_feature_count() <= 1500,
           "Reference feature count respects configured limit");
}

void test_identity_registration() {
    const cv::Mat reference = make_textured_image();

    const feature_registrar registrar{reference};

    const auto result = registrar.register_image(reference);

    expect(result.has_value(), "Automatic identity registration succeeds");

    if (!result) {
        return;
    }

    expect(result->registration.inlier_count >= 12,
           "Identity registration finds sufficient inliers");

    expect(result->registration.inlier_ratio > 0.95,
           "Identity registration has strong feature agreement");

    expect(result->registration.rms_reprojection_error < 0.1,
           "Identity registration has negligible alignment error");

    expect(result->overlap_ratio > 0.99, "Identity registration preserves image overlap");

    expect(result->aligned.image.size() == image_size,
           "Registered image preserves reference dimensions");

    expect(result->aligned.valid_mask.type() == CV_8UC1,
           "Registration produces a binary validity mask");
}

void test_automatic_translation() {
    const cv::Mat reference = make_textured_image();

    const feature_registrar registrar{reference};

    const cv::Mat source = make_translated_image(reference);

    const cv::Mat snapshot = source.clone();

    const auto result = registrar.register_image(source);

    expect(result.has_value(), "Automatic translation registration succeeds");

    if (!result) {
        return;
    }

    const std::vector<cv::Point2f> source_points{{214.0F, 159.0F}, {414.0F, 309.0F}};

    const std::vector<cv::Point2f> expected_points{{200.0F, 150.0F}, {400.0F, 300.0F}};

    std::vector<cv::Point2f> projected;

    cv::perspectiveTransform(source_points, projected, result->registration.homography);

    bool accurately_aligned{true};

    for (std::size_t index = 0; index < expected_points.size(); ++index) {

        const double dx =
            static_cast<double>(projected[index].x) - static_cast<double>(expected_points[index].x);

        const double dy =
            static_cast<double>(projected[index].y) - static_cast<double>(expected_points[index].y);

        if (std::hypot(dx, dy) > 2.0) {
            accurately_aligned = false;
        }
    }

    std::cout << "\n[Automatic registration]\n";

    std::cout << "Reference features: " << registrar.reference_feature_count() << '\n';

    std::cout << "Source features: " << result->source_feature_count << '\n';

    std::cout << "Accepted correspondences: " << result->registration.correspondence_count << '\n';

    std::cout << "Inliers: " << result->registration.inlier_count << '\n';

    std::cout << "Inlier ratio: " << result->registration.inlier_ratio << '\n';

    std::cout << "RMS reprojection error: " << result->registration.rms_reprojection_error
              << " pixels\n";

    std::cout << "Overlap ratio: " << result->overlap_ratio << "\n\n";

    expect(accurately_aligned, "Automatic registration recovers translated coordinates");

    expect(result->overlap_ratio > 0.9, "Translated images retain sufficient overlap");

    expect(cv::norm(source, snapshot, cv::NORM_INF) == 0.0,
           "Automatic registration does not modify source pixels");
}

void test_rotated_image() {
    const cv::Mat reference = make_textured_image();

    const feature_registrar registrar{reference};

    const cv::Mat transform = cv::getRotationMatrix2D(cv::Point2f{320.0F, 240.0F}, 8.0, 1.0);

    cv::Mat rotated;

    cv::warpAffine(reference, rotated, transform, reference.size());

    const auto result = registrar.register_image(rotated);

    expect(result.has_value(), "Automatic registration handles moderate camera rotation");

    if (!result) {
        return;
    }

    expect(result->overlap_ratio > 0.8, "Rotated image retains useful reference overlap");

    expect(result->registration.rms_reprojection_error < 2.0,
           "Rotated image has acceptable alignment error");
}

void test_colour_image() {
    const cv::Mat reference = make_textured_image();

    cv::Mat colour;

    cv::cvtColor(reference, colour, cv::COLOR_GRAY2BGR);

    const feature_registrar registrar{colour};

    const auto result = registrar.register_image(colour);

    expect(result.has_value(), "Automatic registration supports colour images");

    if (result) {
        expect(result->aligned.image.type() == CV_8UC3,
               "Registration preserves colour image channels");
    }
}

void test_textureless_images() {
    const cv::Mat reference = make_textured_image();

    const feature_registrar registrar{reference};

    const cv::Mat blank{image_size, CV_8UC1, cv::Scalar{128}};

    expect(!registrar.register_image(blank).has_value(),
           "Textureless source images cannot be registered");

    const feature_registrar blank_registrar{blank};

    expect(blank_registrar.reference_feature_count() == 0,
           "Textureless reference has no useful features");

    expect(!blank_registrar.register_image(reference).has_value(),
           "Textureless references cannot register incoming frames");
}

void test_overlap_validation() {
    const cv::Mat reference = make_textured_image();

    feature_registration_options options;

    options.minimum_overlap_ratio = 1.0;

    const feature_registrar registrar{reference, options};

    const cv::Mat translated = make_translated_image(reference);

    expect(!registrar.register_image(translated).has_value(),
           "Registration rejects insufficient image overlap");
}

void test_reference_reuse() {
    const cv::Mat reference = make_textured_image();

    const feature_registrar registrar{reference};

    const auto feature_count = registrar.reference_feature_count();

    const auto first = registrar.register_image(reference);

    const auto second = registrar.register_image(make_translated_image(reference));

    expect(first.has_value() && second.has_value(),
           "Stored reference features support multiple registrations");

    expect(registrar.reference_feature_count() == feature_count,
           "Reference features remain unchanged during registration");
}

void test_invalid_inputs() {
    const cv::Mat reference = make_textured_image();

    const feature_registrar registrar{reference};

    expect_exception<std::invalid_argument>([] { const feature_registrar invalid{cv::Mat{}}; },
                                            "Empty reference images are rejected");

    expect_exception<std::invalid_argument>(
        [&registrar] { static_cast<void>(registrar.register_image(cv::Mat{})); },
        "Empty source images are rejected");

    expect_exception<std::invalid_argument>(
        [&registrar] {
            const cv::Mat image{image_size, CV_32FC1, cv::Scalar{0}};

            static_cast<void>(registrar.register_image(image));
        },
        "Unsupported image depths are rejected");

    expect_exception<std::invalid_argument>(
        [&reference] {
            feature_registration_options options;

            options.maximum_features = 0;

            const feature_registrar invalid{reference, options};
        },
        "Invalid maximum feature counts are rejected");

    expect_exception<std::invalid_argument>(
        [&reference] {
            feature_registration_options options;

            options.match_ratio = 1.5;

            const feature_registrar invalid{reference, options};
        },
        "Invalid feature match ratios are rejected");

    expect_exception<std::invalid_argument>(
        [&reference] {
            feature_registration_options options;

            options.minimum_matches = 3;

            const feature_registrar invalid{reference, options};
        },
        "Insufficient minimum feature counts are rejected");

    expect_exception<std::invalid_argument>(
        [&reference] {
            feature_registration_options options;

            options.minimum_overlap_ratio = 1.5;

            const feature_registrar invalid{reference, options};
        },
        "Invalid minimum overlap ratios are rejected");
}

} // namespace

int main() {
    test_reference_initialization();
    test_identity_registration();
    test_automatic_translation();
    test_rotated_image();
    test_colour_image();
    test_textureless_images();
    test_overlap_validation();
    test_reference_reuse();
    test_invalid_inputs();

    if (failures != 0) {
        std::cerr << '\n' << failures << " assertion(s) failed\n";

        return 1;
    }

    std::cout << "\nAll feature registrar tests passed.\n";

    return 0;
}