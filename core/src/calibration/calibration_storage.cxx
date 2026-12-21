#include "retrace/calibration/calibration_storage.hxx"

#include <cmath>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>

#include <opencv2/core/persistence.hpp>

namespace retrace {

namespace {

constexpr std::size_t maximum_profile_size{64 * 1024};

constexpr const char* supported_camera_model{"pinhole_5"};

int read_integer(const cv::FileNode& node, const char* field_name) {

    if (node.empty() || !node.isInt()) {
        throw std::runtime_error{std::string{"Missing or invalid integer field: "} + field_name};
    }

    return static_cast<int>(node);
}

template <std::size_t Size>
void read_numeric_sequence(const cv::FileNode& node, double (&destination)[Size],
                           const char* field_name) {

    if (node.empty() || !node.isSeq() || node.size() != Size) {

        throw std::runtime_error{std::string{"Invalid numeric sequence: "} + field_name};
    }

    std::size_t index{0};

    for (const auto& element : node) {
        if (!element.isInt() && !element.isReal()) {
            throw std::runtime_error{std::string{"Non-numeric value in field: "} + field_name};
        }

        const double value = static_cast<double>(element);

        if (!std::isfinite(value)) {
            throw std::runtime_error{std::string{"Non-finite value in field: "} + field_name};
        }

        destination[index] = value;

        ++index;
    }
}

std::string read_profile(const std::filesystem::path& path) {

    std::ifstream input{path, std::ios::binary};

    if (!input.is_open()) {
        throw std::runtime_error{"Unable to open camera calibration profile"};
    }

    // Limit the amount of data loaded from disk.
    std::string contents(maximum_profile_size + 1, '\0');

    input.read(contents.data(), static_cast<std::streamsize>(contents.size()));

    if (input.bad() || (input.fail() && !input.eof())) {

        throw std::runtime_error{"Unable to read camera calibration profile"};
    }

    const auto bytes_read = static_cast<std::size_t>(input.gcount());

    if (bytes_read > maximum_profile_size) {
        throw std::runtime_error{"Camera calibration profile exceeds maximum size"};
    }

    if (bytes_read == 0) {
        throw std::runtime_error{"Camera calibration profile is empty"};
    }

    contents.resize(bytes_read);

    return contents;
}

} // namespace

void save_camera_calibration(const std::filesystem::path& path,
                             const camera_calibration& calibration) {

    cv::FileStorage storage{"calibration.yml", cv::FileStorage::WRITE | cv::FileStorage::MEMORY |
                                                   cv::FileStorage::FORMAT_YAML};

    if (!storage.isOpened()) {
        throw std::runtime_error{"Unable to initialize calibration serialization"};
    }

    storage << "schema_version" << calibration_schema_version;

    storage << "camera_model" << supported_camera_model;

    storage << "image_width" << calibration.image_size().width;

    storage << "image_height" << calibration.image_size().height;

    const auto matrix = calibration.camera_matrix();

    storage << "camera_matrix" << "[";

    for (const double value : matrix.val) {
        storage << value;
    }

    storage << "]";

    const auto coefficients = calibration.distortion_coefficients();

    storage << "distortion_coefficients" << "[";

    for (const double coefficient : coefficients.val) {
        storage << coefficient;
    }

    storage << "]";

    const std::string serialized = storage.releaseAndGetString();

    if (serialized.empty()) {
        throw std::runtime_error{"Camera calibration serialization produced no data"};
    }

    std::ofstream output{path, std::ios::binary | std::ios::trunc};

    if (!output.is_open()) {
        throw std::runtime_error{"Unable to create camera calibration profile"};
    }

    output.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));

    output.close();

    if (!output) {
        throw std::runtime_error{"Unable to write camera calibration profile"};
    }
}

camera_calibration load_camera_calibration(const std::filesystem::path& path) {

    const std::string contents = read_profile(path);

    try {
        cv::FileStorage storage{contents, cv::FileStorage::READ | cv::FileStorage::MEMORY};

        if (!storage.isOpened()) {
            throw std::runtime_error{"Unable to parse camera calibration profile"};
        }

        const int schema_version = read_integer(storage["schema_version"], "schema_version");

        if (schema_version != calibration_schema_version) {
            throw std::runtime_error{"Unsupported calibration schema version"};
        }

        const cv::FileNode model = storage["camera_model"];

        if (model.empty() || !model.isString() ||
            static_cast<std::string>(model) != supported_camera_model) {

            throw std::runtime_error{"Unsupported or missing camera model"};
        }

        const int width = read_integer(storage["image_width"], "image_width");

        const int height = read_integer(storage["image_height"], "image_height");

        cv::Matx33d matrix;

        read_numeric_sequence(storage["camera_matrix"], matrix.val, "camera_matrix");

        camera_calibration::distortion_coefficients_type coefficients;

        read_numeric_sequence(storage["distortion_coefficients"], coefficients.val,
                              "distortion_coefficients");

        return camera_calibration{cv::Size{width, height}, matrix, coefficients};

    } catch (const cv::Exception& error) {
        throw std::runtime_error{std::string{"Unable to parse camera calibration profile: "} +
                                 error.what()};

    } catch (const std::invalid_argument& error) {
        throw std::runtime_error{
            std::string{"Camera calibration profile contains invalid parameters: "} + error.what()};
    }
}

} // namespace retrace