#include "registration_session.hxx"

#include <exception>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include <opencv2/imgproc.hpp>

namespace {

using retrace::app::registration_session;
using retrace::app::registration_view;
using retrace::app::tracking_state;

const cv::Size image_size{640, 480};

int failures{0};

void expect(bool condition, const char* description) {
    std::cout << (condition ? "[PASS] " : "[FAIL] ") << description << '\n';
    if (!condition) {
        ++failures;
    }
}

cv::Mat textured_image() {
    cv::Mat image{image_size, CV_8UC1};
    cv::RNG generator{2026};

    generator.fill(image, cv::RNG::UNIFORM, 0, 256);
    cv::GaussianBlur(image, image, cv::Size{3, 3}, 0.6);

    for (int index = 0; index < 40; ++index) {
        const cv::Point centre{
            generator.uniform(40, image.cols - 40),
            generator.uniform(40, image.rows - 40)
        };

        cv::circle(image, centre, generator.uniform(3, 15),
                   cv::Scalar{static_cast<double>(generator.uniform(0, 256))},
                   cv::FILLED);
    }

    return image;
}

void test_session() {
    registration_session session;

    const cv::Mat blank{image_size, CV_8UC1, cv::Scalar{128}};
    const cv::Mat reference = textured_image();
    const cv::Mat snapshot = reference.clone();

    expect(!session.has_frame(), "New session has no current frame");
    expect(!session.capture_reference(), "Reference capture requires a frame");

    session.process(blank);

    expect(session.state() == tracking_state::waiting_for_reference,
           "Blank first frame cannot establish a reference");
    expect(!session.aligned(), "No aligned image exists before reference capture");
    expect(session.statistics().waiting_frames == 1,
           "Waiting frame is counted");

    session.process(reference);

    expect(session.state() == tracking_state::reference,
           "Textured frame automatically establishes the reference");
    expect(session.aligned().has_value(), "Reference has a valid image");
    expect(session.statistics().reference_captures == 1,
           "Reference capture is counted separately from registration attempts");
    expect(session.statistics().attempts == 0,
           "Reference capture is not counted as a registration");

    cv::Mat translated;
    const cv::Matx23d shift{1.0, 0.0, 14.0, 0.0, 1.0, 9.0};

    cv::warpAffine(reference, translated, shift, reference.size());

    session.process(translated);

    expect(session.state() == tracking_state::registered,
           "Translated frame is registered");
    expect(session.aligned().has_value(), "Successful registration has an aligned image");

    if (session.aligned()) {
        const auto& mask = session.aligned()->valid_mask;
        expect(mask.type() == CV_8UC1, "Validity mask is an 8-bit binary image");
        expect(cv::countNonZero(mask) > 0 &&
                   cv::countNonZero(mask) < image_size.area(),
               "Translated registration marks unsupported pixels invalid");
    }

    session.set_view(registration_view::original);
    expect(session.render().size() == image_size,
           "Original display preserves source dimensions");

    session.set_view(registration_view::registered);
    expect(session.render().size() == image_size,
           "Registered display preserves reference dimensions");

    session.set_view(registration_view::comparison);
    expect(session.render().size() == cv::Size{1280, 480},
           "Comparison contains two equally sized panels");

    session.toggle_mask();
    expect(!session.render().empty(), "Validity mask can be displayed");

    expect(session.statistics().attempts == 1,
           "Display changes do not advance the registration counters");

    session.process(blank);

    expect(session.state() == tracking_state::lost,
           "Textureless incoming frame reports tracking loss");
    expect(!session.aligned(), "Tracking loss clears the previous aligned result");
    expect(!session.capture_reference(), "Textureless manual reference is rejected");
    expect(session.statistics().reference_captures == 1,
           "Rejected capture preserves the existing reference");

    session.process(reference);

    expect(session.state() == tracking_state::registered,
           "Tracking recovers against the original reference");

    expect(session.capture_reference(),
           "Current frame can be captured as a replacement reference");

    expect(session.state() == tracking_state::reference,
           "Manual capture updates tracking state immediately");

    expect(session.statistics().reference_captures == 2,
           "Manual reference capture is counted");

    const auto& stats = session.statistics();

    expect(stats.attempts == 3 && stats.successes == 2 && stats.failures == 1,
           "Registration counters account for success, loss and recovery");

    expect(stats.attempts == stats.successes + stats.failures,
           "Registration accounting balances");

    expect(cv::norm(reference, snapshot, cv::NORM_INF) == 0.0,
           "Processing and annotation preserve source pixels");

    std::ostringstream report;
    session.print_report(report);

    expect(report.str().find("Registration accounting: PASS") != std::string::npos,
           "Report contains the registration accounting result");
}

void test_calibrated_session() {
    const retrace::camera_calibration calibration{
        image_size,
        cv::Matx33d{500.0, 0.0, 320.0, 0.0, 500.0, 240.0, 0.0, 0.0, 1.0},
        retrace::camera_calibration::distortion_coefficients_type{0., 0., 0., 0., 0.}
    };

    registration_session session{calibration};
    session.process(textured_image());

    expect(session.state() == tracking_state::reference,
           "Calibrated session can establish a reference");

    if (session.aligned()) {
        const auto& mask = session.aligned()->valid_mask;

        expect(mask.at<unsigned char>(0, 0) == 0 &&
                   mask.at<unsigned char>(240, 320) == 255,
               "Calibration mask conservatively excludes the image boundary");
    }

    try {
        const cv::Mat wrong_size{120, 160, CV_8UC1, cv::Scalar{0}};
        session.process(wrong_size);
        expect(false, "Calibration rejects a mismatched image resolution");
    } catch (const std::invalid_argument&) {
        expect(true, "Calibration rejects a mismatched image resolution");
    }

    expect(session.state() == tracking_state::reference &&
               session.aligned().has_value() &&
               session.render().size() == cv::Size{1280, 480},
           "Rejected resolution preserves the previous session state");
}

} // namespace

int main() {
    try {
        test_session();
        test_calibrated_session();
    } catch (const std::exception& error) {
        std::cerr << "Unexpected test error: " << error.what() << '\n';
        return 1;
    }

    if (failures != 0) {
        std::cerr << failures << " assertion(s) failed\n";
        return 1;
    }

    std::cout << "All registration session tests passed.\n";
    return 0;
}
