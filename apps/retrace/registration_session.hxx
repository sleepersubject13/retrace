#pragma once

#include <cstdint>
#include <iosfwd>
#include <optional>

#include <opencv2/core.hpp>

#include "retrace/calibration/image_undistorter.hxx"
#include "retrace/registration/feature_registrar.hxx"

namespace retrace::app {

enum class registration_view { original, registered, comparison };
enum class tracking_state { waiting_for_reference, reference, registered, lost };

struct registration_statistics {
    std::uint64_t reference_captures{};
    std::uint64_t waiting_frames{};
    std::uint64_t attempts{};
    std::uint64_t successes{};
    std::uint64_t failures{};
    double total_inliers{};
    double total_inlier_ratio{};
    double total_reprojection_error{};
    double total_overlap_ratio{};
    double total_processing_ms{};
    double maximum_processing_ms{};
};

class registration_session final {
  public:
    explicit registration_session(
        std::optional<camera_calibration> calibration = std::nullopt);

    void process(const cv::Mat& image);

    [[nodiscard]] bool capture_reference();
    [[nodiscard]] bool has_frame() const noexcept;
    [[nodiscard]] tracking_state state() const noexcept;
    [[nodiscard]] const std::optional<registered_image>& aligned() const noexcept;
    [[nodiscard]] const registration_statistics& statistics() const noexcept;

    void set_view(registration_view view) noexcept;
    void toggle_mask() noexcept;
    [[nodiscard]] cv::Mat render() const;
    void print_report(std::ostream& output) const;

  private:
    std::optional<image_undistorter> m_undistorter;
    std::optional<feature_registrar> m_registrar;
    feature_registration_options m_options{};

    cv::Mat m_original;
    cv::Mat m_corrected;
    cv::Mat m_current_mask;
    cv::Mat m_reference_mask;

    std::optional<registered_image> m_aligned;
    tracking_state m_state{tracking_state::waiting_for_reference};
    registration_view m_view{registration_view::comparison};
    bool m_show_mask{false};

    registration_statistics m_statistics{};
};

} // namespace retrace::app
