#include "retrace/calibration/image_undistorter.hxx"

#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>

#include <opencv2/calib3d.hpp>

namespace {

using retrace::camera_calibration;
using retrace::image_undistorter;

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

camera_calibration make_calibration(double k1 = 0.0) {
    return camera_calibration{
        image_size, cv::Matx33d{100.0, 0.0, 100.0, 0.0, 100.0, 80.0, 0.0, 0.0, 1.0},
        camera_calibration::distortion_coefficients_type{k1, 0.0, 0.0, 0.0, 0.0}};
}

cv::Mat make_gradient_image() {
    cv::Mat image{image_size, CV_8UC1};

    for (int row = 0; row < image.rows; ++row) {
        for (int col = 0; col < image.cols; ++col) {

            image.at<std::uint8_t>(row, col) = static_cast<std::uint8_t>(col);
        }
    }

    return image;
}

void test_initial_state() {
    const image_undistorter undistorter{make_calibration()};

    expect(undistorter.image_size() == image_size, "Undistorter preserves calibration resolution");

    expect(undistorter.calibration().fx() == 100.0,
           "Undistorter preserves horizontal focal length");

    expect(undistorter.calibration().fy() == 100.0, "Undistorter preserves vertical focal length");
}

void test_identity_transform() {
    const image_undistorter undistorter{make_calibration()};

    const cv::Mat original = make_gradient_image();

    const cv::Mat corrected = undistorter.undistort(original);

    expect(!corrected.empty(), "Undistortion produces a valid image");

    expect(corrected.size() == original.size(), "Undistortion preserves image dimensions");

    expect(corrected.type() == original.type(), "Undistortion preserves image type");

    expect(cv::norm(original, corrected, cv::NORM_INF) == 0.0,
           "Zero distortion preserves all pixel values");
}

void test_radial_distortion_mapping() {
    const image_undistorter undistorter{make_calibration(0.2)};

    const cv::Mat original = make_gradient_image();

    const cv::Mat corrected = undistorter.undistort(original);

    // The centre is unaffected by radial distortion.
    expect(corrected.at<std::uint8_t>(80, 100) == 100, "Principal point remains unchanged");

    // At destination pixel (160, 80):
    //
    // Normalized x = (160 - 100) / 100 = 0.6
    // Radius squared = 0.36
    // Radial factor = 1 + 0.2 * 0.36 = 1.072
    // Source x = 100 + 60 * 1.072 = 164.32
    //
    // Since the image stores the horizontal coordinate
    // as intensity, the corrected value should be near 164.

    const int actual = static_cast<int>(corrected.at<std::uint8_t>(80, 160));

    std::cout << "\n[Radial distortion mapping]\n";

    std::cout << "Expected intensity: approximately 164\n";

    std::cout << "Actual intensity: " << actual << "\n\n";

    expect(std::abs(actual - 164) <= 1, "Radial distortion maps pixels to expected coordinates");

    expect(cv::norm(original, corrected, cv::NORM_INF) > 0.0,
           "Non-zero distortion changes image pixels");
}

void test_against_opencv_reference() {
    const auto calibration = make_calibration(-0.15);

    const image_undistorter undistorter{calibration};

    const cv::Mat original = make_gradient_image();

    const cv::Mat corrected = undistorter.undistort(original);

    cv::Mat reference;

    cv::undistort(original, reference, calibration.camera_matrix(),
                  calibration.distortion_coefficients(), calibration.camera_matrix());

    const double maximum_difference = cv::norm(corrected, reference, cv::NORM_INF);

    expect(maximum_difference <= 2.0, "Precomputed maps agree with OpenCV reference undistortion");
}

void test_image_ownership() {
    const image_undistorter undistorter{make_calibration(0.1)};

    const cv::Mat original = make_gradient_image();

    const cv::Mat original_snapshot = original.clone();

    cv::Mat corrected = undistorter.undistort(original);

    expect(corrected.data != original.data, "Corrected image owns independent pixel storage");

    expect(cv::norm(original, original_snapshot, cv::NORM_INF) == 0.0,
           "Undistortion does not modify the source image");

    corrected.setTo(cv::Scalar{255});

    expect(cv::norm(original, original_snapshot, cv::NORM_INF) == 0.0,
           "Modifying corrected pixels does not affect the source");
}

void test_colour_images() {
    const image_undistorter undistorter{make_calibration()};

    const cv::Mat bgr{image_size, CV_8UC3, cv::Scalar{20, 40, 80}};

    const cv::Mat bgra{image_size, CV_8UC4, cv::Scalar{20, 40, 80, 255}};

    const cv::Mat corrected_bgr = undistorter.undistort(bgr);

    const cv::Mat corrected_bgra = undistorter.undistort(bgra);

    expect(corrected_bgr.type() == CV_8UC3, "Undistortion supports BGR images");

    expect(corrected_bgra.type() == CV_8UC4, "Undistortion supports BGRA images");

    expect(cv::norm(bgr, corrected_bgr, cv::NORM_INF) == 0.0,
           "Identity correction preserves BGR values");

    expect(cv::norm(bgra, corrected_bgra, cv::NORM_INF) == 0.0,
           "Identity correction preserves BGRA values");
}

void test_map_reuse() {
    const image_undistorter undistorter{make_calibration(-0.1)};

    const cv::Mat input = make_gradient_image();

    const cv::Mat expected = undistorter.undistort(input);

    bool consistent_results{true};

    constexpr int iterations{100};

    for (int index = 0; index < iterations; ++index) {
        const cv::Mat corrected = undistorter.undistort(input);

        if (cv::norm(corrected, expected, cv::NORM_INF) != 0.0) {

            consistent_results = false;

            break;
        }
    }

    expect(consistent_results, "Repeated correction produces consistent results");
}

void test_invalid_images() {
    const image_undistorter undistorter{make_calibration()};

    expect_exception<std::invalid_argument>(
        [&undistorter] { static_cast<void>(undistorter.undistort(cv::Mat{})); },
        "Empty images are rejected");

    expect_exception<std::invalid_argument>(
        [&undistorter] {
            const cv::Mat image{480, 640, CV_8UC1, cv::Scalar{0}};

            static_cast<void>(undistorter.undistort(image));
        },
        "Mismatched image resolutions are rejected");

    expect_exception<std::invalid_argument>(
        [&undistorter] {
            const cv::Mat image{image_size, CV_32FC1, cv::Scalar{0}};

            static_cast<void>(undistorter.undistort(image));
        },
        "Unsupported image depths are rejected");

    expect_exception<std::invalid_argument>(
        [&undistorter] {
            const cv::Mat image{image_size, CV_8UC2, cv::Scalar{0}};

            static_cast<void>(undistorter.undistort(image));
        },
        "Unsupported channel counts are rejected");

    expect_exception<std::invalid_argument>(
        [&undistorter] {
            const int dimensions[]{3, 4, 5};

            const cv::Mat image{3, dimensions, CV_8UC1, cv::Scalar{0}};

            static_cast<void>(undistorter.undistort(image));
        },
        "Non-two-dimensional images are rejected");
}

void test_unsupported_calibration_dimensions() {
    expect_exception<std::invalid_argument>(
        [] {
            const camera_calibration calibration{
                cv::Size{32767, 160},
                cv::Matx33d{100.0, 0.0, 100.0, 0.0, 100.0, 80.0, 0.0, 0.0, 1.0},
                camera_calibration::distortion_coefficients_type{0.0, 0.0, 0.0, 0.0, 0.0}};

            const image_undistorter undistorter{calibration};
        },
        "Unsupported remap dimensions are rejected");
}

} // namespace

int main() {
    test_initial_state();
    test_identity_transform();
    test_radial_distortion_mapping();
    test_against_opencv_reference();
    test_image_ownership();
    test_colour_images();
    test_map_reuse();
    test_invalid_images();
    test_unsupported_calibration_dimensions();

    if (failures != 0) {
        std::cerr << '\n' << failures << " assertion(s) failed\n";

        return 1;
    }

    std::cout << "\nAll image undistorter tests passed.\n";

    return 0;
}