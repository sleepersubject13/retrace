#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace retrace::app {

struct playback_options {
    bool registration_enabled{false};
    std::optional<std::filesystem::path> calibration_path;
};

int playVideo(const std::string& path, const playback_options& options = {});

} // namespace retrace::app
