#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

#include <opencv2/core.hpp>

namespace retrace {
class Frame final {

  public:
    using Clock = std::chrono::steady_clock;
    using Timestamp = Clock::time_point;

    Frame(const cv::Mat& image, std::uint64_t sequence_number, Timestamp timestamp);
    // Copy constructor and copy asssignment constructor
    // --> [Delete them to make this class `move-only`]
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;
    // Move constructor and move assignment operator
    // --> [Implicitly deleted by deleting the above copy constructor and copy assignment operator]
    // Generate default versions of the two
    Frame(Frame&&) = default;
    Frame& operator=(Frame&&) = default;

    [[nodiscard]] const cv::Mat& image() const noexcept;
    [[nodiscard]] std::uint64_t sequence_number() const noexcept;
    [[nodiscard]] Timestamp timestamp() const noexcept;

    [[nodiscard]] int width() const noexcept;
    [[nodiscard]] int height() const noexcept;
    [[nodiscard]] int channels() const noexcept;

    [[nodiscard]] std::size_t size_bytes() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    ~Frame() = default;

  private:
    cv::Mat m_image;
    std::uint64_t m_sequence_number;
    Timestamp m_timestamp;
};
} // namespace retrace