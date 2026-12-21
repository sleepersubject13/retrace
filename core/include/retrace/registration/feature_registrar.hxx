#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include <opencv2/core.hpp>

#include "retrace/registration/workspace_registration.hxx"

namespace retrace {

struct feature_registration_options {
    int maximum_features{1500};

    double match_ratio{0.75};

    std::size_t minimum_matches{12};

    double minimum_overlap_ratio{0.5};

    registration_options geometric_options{};
};

struct feature_registration_result {
    workspace_registration_result registration;

    registered_image aligned;

    std::size_t source_feature_count;

    double overlap_ratio;
};

class feature_registrar final {
  public:
    explicit feature_registrar(const cv::Mat& reference, feature_registration_options options = {});

    [[nodiscard]] std::size_t reference_feature_count() const noexcept;

    [[nodiscard]] cv::Size reference_size() const noexcept;

    [[nodiscard]] std::optional<feature_registration_result>
    register_image(const cv::Mat& image) const;

  private:
    feature_registration_options m_options;

    cv::Size m_reference_size;

    std::vector<cv::KeyPoint> m_reference_keypoints;

    cv::Mat m_reference_descriptors;
};

} // namespace retrace