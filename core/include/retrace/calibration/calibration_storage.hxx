#pragma once

#include <filesystem>

#include "retrace/calibration/camera_calibration.hxx"

namespace retrace {

inline constexpr int calibration_schema_version{1};

void save_camera_calibration(const std::filesystem::path& path,
                             const camera_calibration& calibration);

[[nodiscard]] camera_calibration load_camera_calibration(const std::filesystem::path& path);

} // namespace retrace