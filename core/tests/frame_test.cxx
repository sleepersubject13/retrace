#include "retrace/camera/frame.hxx"

#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {
bool expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << "\n";
        return false;
    }
    std::cout << "[PASS] " << message << "\n";
    return true;
}
} // namespace

int main() {
    static_assert(!std::is_copy_constructible<retrace::Frame>::value);
    static_assert(!std::is_copy_assignable<retrace::Frame>::value);
    static_assert(std::is_move_constructible<retrace::Frame>::value);
    static_assert(std::is_move_assignable<retrace::Frame>::value);

    bool success{true};

    cv::Mat original(3, 4, CV_8UC3, cv::Scalar(255, 0, 0));
    const std::chrono::steady_clock::time_point timestamp{retrace::Frame::Clock::now()};

    retrace::Frame frame(original, 42, timestamp);

    success &= expect(frame.width() == 4, "Correct frame width");
    success &= expect(frame.height() == 3, "Correct frame height");
    success &= expect(frame.channels() == 3, "Correct channel count per pixel in frame");
    success &= expect(frame.size_bytes() == 3 * 4 * 3, "Correct pixel data size");

    // TODO: Add more test cases

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}