#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>

#include "playback.hxx"
#include "retrace/version.hxx"

namespace {

void printUsage() {
    std::cout << "Usage:\n"
              << "  retrace <video-file> [--register] [--calibration <profile.yml>]\n"
              << "  retrace --help\n"
              << "\n"
              << "  --register     Enable automatic workspace registration.\n"
              << "  --calibration  Load a camera profile and enable registration.\n";
}

} // namespace

int main(int argc, char** argv) {
    std::cout << "RETRACE v" << retrace::version() << '\n';
    std::cout << "Version control for the real world :)\n\n";

    if (argc == 1) {
        return EXIT_SUCCESS;
    }

    const std::string_view first{argv[1]};

    if (first == "--help" && argc == 2) {
        printUsage();
        return EXIT_SUCCESS;
    }

    try {
        if (first.empty() || first.starts_with('-')) {
            throw std::invalid_argument{"Expected a video file"};
        }

        retrace::app::playback_options options;

        for (int index = 2; index < argc; ++index) {
            const std::string_view argument{argv[index]};

            if (argument == "--register") {
                options.registration_enabled = true;
            } else if (argument == "--calibration") {
                if (options.calibration_path || index + 1 >= argc) {
                    throw std::invalid_argument{"Expected one calibration profile path"};
                }

                const std::string_view profile{argv[++index]};

                if (profile.empty() || profile.starts_with('-')) {
                    throw std::invalid_argument{"Expected a calibration profile path"};
                }

                options.calibration_path = std::filesystem::path{argv[index]};
                options.registration_enabled = true;
            } else {
                throw std::invalid_argument{"Unknown playback argument"};
            }
        }

        return retrace::app::playVideo(argv[1], options);
    } catch (const std::exception& error) {
        std::cerr << "RETRACE error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
