#include "registration_session.hxx"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>

#include <opencv2/imgproc.hpp>

namespace retrace::app {

namespace {

using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;

cv::Mat display_image(const cv::Mat& image) {
    cv::Mat result;

    switch (image.channels()) {
        case 1:
            cv::cvtColor(image, result, cv::COLOR_GRAY2BGR);
            break;
        case 3:
            result = image.clone();
            break;
        case 4:
            cv::cvtColor(image, result, cv::COLOR_BGRA2BGR);
            break;
        default:
            throw std::invalid_argument{"Unsupported display image channels"};
    }

    return result;
}

void annotate(cv::Mat& canvas, const std::string& label,
              const cv::Scalar& colour) {
    // Labels are drawn only on display copies.
    const int height = std::min(canvas.rows, 32);

    cv::rectangle(canvas, cv::Rect{0, 0, canvas.cols, height},
                  cv::Scalar::all(0), cv::FILLED);

    cv::putText(canvas, label, cv::Point{8, 22},
                cv::FONT_HERSHEY_SIMPLEX, 0.55, colour, 1, cv::LINE_AA);
}

const char* state_label(tracking_state state) {
    switch (state) {
        case tracking_state::waiting_for_reference:
            return "Waiting for a textured reference";
        case tracking_state::reference:
            return "Reference captured";
        case tracking_state::registered:
            return "Tracking";
        case tracking_state::lost:
            return "TRACKING LOST";
    }

    return "Unknown";
}

cv::Mat combined_validity_mask(const cv::Mat& source_mask,
                               const cv::Mat& reference_mask,
                               const workspace_registration_result& registration,
                               const cv::Mat& geometry_mask) {
    cv::Mat source_coverage;
    source_mask.convertTo(source_coverage, CV_32FC1, 1.0 / 255.0);

    cv::Mat warped_coverage;
    cv::warpPerspective(source_coverage, warped_coverage,
                        registration.homography, registration.reference_size,
                        cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar{0});

    cv::Mat valid;
    cv::compare(warped_coverage, cv::Scalar{1.0}, valid, cv::CMP_GE);

    cv::bitwise_and(valid, reference_mask, valid);
    cv::bitwise_and(valid, geometry_mask, valid);

    return valid;
}

double average(double total, std::uint64_t count) {
    return count == 0 ? 0.0 : total / static_cast<double>(count);
}

} // namespace

registration_session::registration_session(
    std::optional<camera_calibration> calibration) {
    if (calibration) {
        m_undistorter.emplace(std::move(*calibration));
    }
}

void registration_session::process(const cv::Mat& image) {
    if (image.empty() || image.dims != 2 || image.depth() != CV_8U ||
        (image.channels() != 1 && image.channels() != 3 &&
         image.channels() != 4)) {
        throw std::invalid_argument{"Unsupported registration session image"};
    }

    if (m_undistorter && image.size() != m_undistorter->image_size()) {
        throw std::invalid_argument{"Image resolution does not match camera calibration"};
    }

    // Keep the current frame available for keyboard events while paused.
    m_original = image.clone();

    m_corrected = m_undistorter
                      ? m_undistorter->undistort(m_original)
                      : m_original;

    // The correction maps and camera resolution are fixed. Cache the mask.
    if (m_current_mask.empty() || m_current_mask.size() != image.size()) {
        const cv::Mat white{image.size(), CV_8UC1, cv::Scalar{255}};

        if (m_undistorter) {
            const cv::Mat corrected_white = m_undistorter->undistort(white);
            cv::compare(corrected_white, cv::Scalar{255},
                        m_current_mask, cv::CMP_EQ);

            // Conservatively discard an extra boundary pixel after 8-bit
            // interpolation, where rounded values may conceal partial coverage.
            cv::erode(m_current_mask, m_current_mask, cv::Mat{},
                      cv::Point{-1, -1}, 1, cv::BORDER_CONSTANT,
                      cv::Scalar{0});
        } else {
            m_current_mask = white;
        }
    }

    // Never display an aligned result belonging to an earlier frame.
    m_aligned.reset();

    if (!m_registrar) {
        m_state = tracking_state::waiting_for_reference;

        if (!capture_reference()) {
            ++m_statistics.waiting_frames;
        }

        return;
    }

    m_state = tracking_state::lost;

    const auto started = Clock::now();
    ++m_statistics.attempts;

    auto result = m_registrar->register_image(m_corrected);

    if (result) {
        result->aligned.valid_mask = combined_validity_mask(
            m_current_mask, m_reference_mask, result->registration,
            result->aligned.valid_mask);

        result->overlap_ratio =
            static_cast<double>(cv::countNonZero(result->aligned.valid_mask)) /
            static_cast<double>(result->aligned.valid_mask.total());

        if (result->overlap_ratio < m_options.minimum_overlap_ratio) {
            result.reset();
        }
    }

    const double elapsed = Milliseconds{Clock::now() - started}.count();
    m_statistics.total_processing_ms += elapsed;
    m_statistics.maximum_processing_ms =
        std::max(m_statistics.maximum_processing_ms, elapsed);

    if (!result) {
        ++m_statistics.failures;
        return;
    }

    ++m_statistics.successes;
    m_statistics.total_inliers +=
        static_cast<double>(result->registration.inlier_count);
    m_statistics.total_inlier_ratio += result->registration.inlier_ratio;
    m_statistics.total_reprojection_error +=
        result->registration.rms_reprojection_error;
    m_statistics.total_overlap_ratio += result->overlap_ratio;

    m_aligned.emplace(std::move(result->aligned));
    m_state = tracking_state::registered;
}

bool registration_session::capture_reference() {
    if (m_corrected.empty()) {
        return false;
    }

    feature_registrar candidate{m_corrected, m_options};

    const double valid_overlap =
        static_cast<double>(cv::countNonZero(m_current_mask)) /
        static_cast<double>(m_current_mask.total());

    if (candidate.reference_feature_count() < m_options.minimum_matches ||
        valid_overlap < m_options.minimum_overlap_ratio) {
        return false;
    }

    // Commit the reference only after it passes validation.
    cv::Mat mask = m_current_mask.clone();
    m_registrar.emplace(std::move(candidate));
    m_reference_mask = std::move(mask);

    m_aligned.emplace(registered_image{m_corrected, m_current_mask});
    m_state = tracking_state::reference;
    ++m_statistics.reference_captures;

    return true;
}

bool registration_session::has_frame() const noexcept {
    return !m_original.empty();
}

tracking_state registration_session::state() const noexcept {
    return m_state;
}

const std::optional<registered_image>&
registration_session::aligned() const noexcept {
    return m_aligned;
}

const registration_statistics&
registration_session::statistics() const noexcept {
    return m_statistics;
}

void registration_session::set_view(registration_view view) noexcept {
    m_view = view;
}

void registration_session::toggle_mask() noexcept {
    m_show_mask = !m_show_mask;

    if (m_show_mask && m_view == registration_view::original) {
        m_view = registration_view::registered;
    }
}

cv::Mat registration_session::render() const {
    if (!has_frame()) {
        return {};
    }

    const bool tracked = m_state == tracking_state::registered ||
                         m_state == tracking_state::reference;

    const cv::Scalar status_colour =
        tracked ? cv::Scalar{100, 230, 100} : cv::Scalar{80, 80, 255};

    const std::string status{state_label(m_state)};

    cv::Mat original = display_image(m_original);
    annotate(original, "Original | " + status, status_colour);

    if (m_view == registration_view::original) {
        return original;
    }

    cv::Mat aligned_display;

    if (m_aligned) {
        const cv::Mat& selected =
            m_show_mask ? m_aligned->valid_mask : m_aligned->image;

        aligned_display = display_image(selected);
        annotate(aligned_display,
                 std::string{m_show_mask ? "Validity mask | " : "Registered | "} +
                     status,
                 status_colour);
    } else {
        const cv::Size size =
            m_registrar ? m_registrar->reference_size() : m_original.size();

        aligned_display = cv::Mat::zeros(size, CV_8UC3);
        annotate(aligned_display, status, status_colour);
    }

    if (m_view == registration_view::registered) {
        return aligned_display;
    }

    // Pad each panel to the same height without changing its aspect ratio.
    cv::Mat comparison{
        std::max(original.rows, aligned_display.rows),
        original.cols + aligned_display.cols,
        CV_8UC3,
        cv::Scalar::all(0)
    };

    original.copyTo(comparison(cv::Rect{0, 0, original.cols, original.rows}));
    aligned_display.copyTo(comparison(cv::Rect{
        original.cols, 0, aligned_display.cols, aligned_display.rows}));

    return comparison;
}

void registration_session::print_report(std::ostream& output) const {
    const auto& stats = m_statistics;
    const auto old_flags = output.flags();
    const auto old_precision = output.precision();

    output << std::fixed << std::setprecision(2)
           << "\n[Workspace registration]\n"
           << "Camera correction: " << (m_undistorter ? "enabled" : "disabled") << '\n'
           << "Reference captures: " << stats.reference_captures << '\n'
           << "Current reference features: "
           << (m_registrar ? m_registrar->reference_feature_count() : 0) << '\n'
           << "Frames waiting for reference: " << stats.waiting_frames << '\n'
           << "Registration attempts: " << stats.attempts << '\n'
           << "Successful registrations: " << stats.successes << '\n'
           << "Failed registrations: " << stats.failures << '\n'
           << "Registration success rate: "
           << 100.0 * average(static_cast<double>(stats.successes), stats.attempts)
           << "%\n"
           << "Average inliers: " << average(stats.total_inliers, stats.successes) << '\n'
           << "Average inlier ratio: "
           << 100.0 * average(stats.total_inlier_ratio, stats.successes) << "%\n"
           << "Average RMS reprojection error: "
           << average(stats.total_reprojection_error, stats.successes) << " px\n"
           << "Average valid overlap: "
           << 100.0 * average(stats.total_overlap_ratio, stats.successes) << "%\n"
           << "Average registration processing time: "
           << average(stats.total_processing_ms, stats.attempts) << " ms\n"
           << "Maximum registration processing time: "
           << stats.maximum_processing_ms << " ms\n"
           << "Registration accounting: "
           << (stats.attempts == stats.successes + stats.failures ? "PASS" : "FAIL")
           << '\n';

    output.flags(old_flags);
    output.precision(old_precision);
}

} // namespace retrace::app
