
#include <exception>
#include <iostream>
#include <string_view>

#include "playback.hxx"
#include "retrace/version.hxx"

namespace {

void printUsage() {
    std::cout << "Usage:\n"
              << "  retrace <video-file>\n"
              << "  retrace --help\n";
}

} // namespace

int main(int argc, char** argv) {
    std::cout << "RETRACE v" << retrace::version() << '\n';

    std::cout << "Version control for the real world :)\n\n";

    if (argc == 1) {
        return 0;
    }

    if (argc != 2) {
        printUsage();
        return 1;
    }

    if (std::string_view(argv[1]) == "--help") {
        printUsage();
        return 0;
    }

    try {
        return retrace::app::playVideo(argv[1]);
    } catch (const std::exception& error) {
        std::cerr << "RETRACE error: " << error.what() << '\n';

        return EXIT_FAILURE;
    }
}
