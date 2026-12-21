#include "retrace/calibration/calibration_storage.hxx"
#include "retrace/calibration/image_undistorter.hxx"

#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace {

using retrace::camera_calibration;
using retrace::image_undistorter;
using retrace::load_camera_calibration;
using retrace::save_camera_calibration;

namespace fs = std::filesystem;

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

class temporary_directory final {
  public:
    temporary_directory() {
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();

        for (int attempt = 0; attempt < 100; ++attempt) {
            const auto candidate =
                fs::temp_directory_path() / ("retrace_calibration_" + std::to_string(timestamp) +
                                             "_" + std::to_string(attempt));

            if (fs::create_directory(candidate)) {
                m_path = candidate;

                return;
            }
        }

        throw std::runtime_error{"Unable to create temporary test directory"};
    }

    temporary_directory(const temporary_directory&) = delete;

    temporary_directory& operator=(const temporary_directory&) = delete;

    ~temporary_directory() {
        std::error_code error;

        fs::remove_all(m_path, error);
    }

    [[nodiscard]] const fs::path& path() const noexcept {
        return m_path;
    }

  private:
    fs::path m_path;
};

camera_calibration make_calibration() {
    return camera_calibration{
        cv::Size{1280, 720},
        cv::Matx33d{870.125, 0.0, 634.375, 0.0, 895.25, 354.625, 0.0, 0.0, 1.0},
        camera_calibration::distortion_coefficients_type{-0.08125, 0.02375, 0.00125, -0.00175,
                                                         0.000125}};
}

bool equal_calibrations(const camera_calibration& first, const camera_calibration& second) {

    if (first.image_size() != second.image_size()) {
        return false;
    }

    constexpr double tolerance{1e-10};

    const auto first_matrix = first.camera_matrix();

    const auto second_matrix = second.camera_matrix();

    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {

            if (std::abs(first_matrix(row, col) - second_matrix(row, col)) > tolerance) {

                return false;
            }
        }
    }

    const auto first_coefficients = first.distortion_coefficients();

    const auto second_coefficients = second.distortion_coefficients();

    for (int index = 0; index < 5; ++index) {
        if (std::abs(first_coefficients[index] - second_coefficients[index]) > tolerance) {

            return false;
        }
    }

    return true;
}

std::string valid_profile() {
    return R"(%YAML:1.0
---
schema_version: 1
camera_model: pinhole_5
image_width: 1280
image_height: 720
camera_matrix: [ 870., 0., 634., 0., 895., 354., 0., 0., 1. ]
distortion_coefficients: [ -0.08, 0.02, 0.001, -0.001, 0. ]
)";
}

std::string replace_field(std::string contents, const std::string& original,
                          const std::string& replacement) {

    const auto position = contents.find(original);

    if (position == std::string::npos) {
        throw std::logic_error{"Unable to modify test fixture"};
    }

    contents.replace(position, original.size(), replacement);

    return contents;
}

void write_fixture(const fs::path& path, const std::string& contents) {

    std::ofstream output{path, std::ios::binary | std::ios::trunc};

    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));

    output.close();

    if (!output) {
        throw std::runtime_error{"Unable to create calibration test fixture"};
    }
}

void test_round_trip(const fs::path& directory) {
    const auto original = make_calibration();

    const auto path = directory / "camera.yml";

    save_camera_calibration(path, original);

    expect(fs::exists(path), "Saving creates a calibration profile");

    expect(fs::file_size(path) > 0, "Saved calibration profile is not empty");

    const auto loaded = load_camera_calibration(path);

    expect(loaded.image_size() == original.image_size(),
           "Calibration resolution survives serialization");

    expect(equal_calibrations(original, loaded), "All calibration parameters survive a round trip");
}

void test_overwrite(const fs::path& directory) {
    const auto path = directory / "overwrite.yml";

    save_camera_calibration(path, make_calibration());

    const camera_calibration replacement{
        cv::Size{640, 480}, cv::Matx33d{500.0, 0.0, 320.0, 0.0, 500.0, 240.0, 0.0, 0.0, 1.0},
        camera_calibration::distortion_coefficients_type{0.0, 0.0, 0.0, 0.0, 0.0}};

    save_camera_calibration(path, replacement);

    const auto loaded = load_camera_calibration(path);

    expect(equal_calibrations(replacement, loaded),
           "Saving replaces an existing calibration profile");
}

void test_missing_profile(const fs::path& directory) {

    expect_exception<std::runtime_error>(
        [&directory] { static_cast<void>(load_camera_calibration(directory / "missing.yml")); },
        "Missing calibration files are rejected");
}

void test_empty_profile(const fs::path& directory) {

    const auto path = directory / "empty.yml";

    write_fixture(path, "");

    expect_exception<std::runtime_error>(
        [&path] { static_cast<void>(load_camera_calibration(path)); },
        "Empty calibration files are rejected");
}

void test_oversized_profile(const fs::path& directory) {

    const auto path = directory / "oversized.yml";

    write_fixture(path, std::string(70 * 1024, 'x'));

    expect_exception<std::runtime_error>(
        [&path] { static_cast<void>(load_camera_calibration(path)); },
        "Oversized calibration profiles are rejected");
}

void test_malformed_profile(const fs::path& directory) {

    const auto path = directory / "malformed.yml";

    write_fixture(path, "This is not a calibration profile.");

    expect_exception<std::runtime_error>(
        [&path] { static_cast<void>(load_camera_calibration(path)); },
        "Malformed documents are rejected");
}

void test_invalid_fields(const fs::path& directory) {

    const auto path = directory / "invalid.yml";

    const auto reject = [&path](const std::string& original, const std::string& replacement,
                                const char* description) {
        write_fixture(path, replace_field(valid_profile(), original, replacement));

        expect_exception<std::runtime_error>(
            [&path] { static_cast<void>(load_camera_calibration(path)); }, description);
    };

    reject("schema_version: 1", "schema_version: 99", "Unsupported schema versions are rejected");

    reject("schema_version: 1", "schema_version: \"1\"",
           "Invalid schema version types are rejected");

    reject("schema_version: 1", "", "Missing schema versions are rejected");

    reject("camera_model: pinhole_5", "camera_model: fisheye",
           "Unsupported camera models are rejected");

    reject("image_width: 1280", "image_width: 0", "Invalid image dimensions are rejected");

    reject("image_height: 720", "image_height: \"720\"",
           "Invalid image dimension types are rejected");

    reject("image_height: 720", "", "Missing image dimensions are rejected");

    reject("870., 0., 634.", "-870., 0., 634.", "Negative focal lengths are rejected");

    reject("870., 0., 634.", "870., 2., 634.", "Invalid camera matrix structures are rejected");

    reject("0., 0., 1. ]", "0., 0. ]", "Incorrect camera matrix length is rejected");

    reject("-0.08, 0.02, 0.001, -0.001, 0.", "-0.08, 0.02",
           "Incorrect distortion coefficient count is rejected");

    reject("-0.08, 0.02", "\"invalid\", 0.02", "Non-numeric distortion coefficients are rejected");

    reject("-0.08, 0.02", ".Nan, 0.02", "NaN distortion coefficients are rejected");

    reject("camera_matrix:", "unknown_matrix:", "Missing camera matrices are rejected");

    reject("distortion_coefficients:", "unknown_coefficients:",
           "Missing distortion coefficients are rejected");
}

void test_invalid_destination(const fs::path& directory) {

    expect_exception<std::runtime_error>(
        [&directory] {
            save_camera_calibration(directory / "nonexistent" / "camera.yml", make_calibration());
        },
        "Saving to a nonexistent parent directory is rejected");
}

void test_undistortion_integration(const fs::path& directory) {

    const auto calibration = make_calibration();

    const auto path = directory / "integration.yml";

    save_camera_calibration(path, calibration);

    const auto loaded = load_camera_calibration(path);

    const image_undistorter original_undistorter{calibration};

    const image_undistorter loaded_undistorter{loaded};

    cv::Mat image{calibration.image_size(), CV_8UC3};

    cv::RNG generator{12345};

    generator.fill(image, cv::RNG::UNIFORM, 0, 256);

    const cv::Mat original_result = original_undistorter.undistort(image);

    const cv::Mat loaded_result = loaded_undistorter.undistort(image);

    expect(!loaded_result.empty(), "Loaded calibration supports image correction");

    expect(cv::norm(original_result, loaded_result, cv::NORM_INF) == 0.0,
           "Saved and loaded calibrations produce identical correction");
}

} // namespace

int main() {
    try {
        const temporary_directory directory;

        test_round_trip(directory.path());
        test_overwrite(directory.path());
        test_missing_profile(directory.path());
        test_empty_profile(directory.path());
        test_oversized_profile(directory.path());
        test_malformed_profile(directory.path());
        test_invalid_fields(directory.path());
        test_invalid_destination(directory.path());
        test_undistortion_integration(directory.path());

    } catch (const std::exception& error) {
        std::cerr << "Unexpected test error: " << error.what() << '\n';

        return 1;
    }

    if (failures != 0) {
        std::cerr << '\n' << failures << " assertion(s) failed\n";

        return 1;
    }

    std::cout << "\nAll calibration storage tests passed.\n";

    return 0;
}