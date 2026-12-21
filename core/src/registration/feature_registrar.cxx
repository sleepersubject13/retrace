#include "retrace/registration/feature_registrar.hxx"

#include <cmath>
#include <stdexcept>
#include <utility>

#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>

namespace retrace {

namespace {

void validate_options(const feature_registration_options& options) {

    if (options.maximum_features < 4 || options.maximum_features > 10000) {

        throw std::invalid_argument{"Maximum feature count is outside supported limits"};
    }

    if (!std::isfinite(options.match_ratio) || options.match_ratio <= 0.0 ||
        options.match_ratio >= 1.0) {

        throw std::invalid_argument{"Feature match ratio must be between zero and one"};
    }

    if (options.minimum_matches < 4 ||
        options.minimum_matches > static_cast<std::size_t>(options.maximum_features)) {

        throw std::invalid_argument{"Invalid minimum feature match count"};
    }

    if (!std::isfinite(options.minimum_overlap_ratio) || options.minimum_overlap_ratio <= 0.0 ||
        options.minimum_overlap_ratio > 1.0) {

        throw std::invalid_argument{"Invalid minimum workspace overlap ratio"};
    }

    if (!std::isfinite(options.geometric_options.reprojection_threshold) ||
        options.geometric_options.reprojection_threshold <= 0.0) {

        throw std::invalid_argument{"Invalid geometric reprojection threshold"};
    }

    if (!std::isfinite(options.geometric_options.minimum_inlier_ratio) ||
        options.geometric_options.minimum_inlier_ratio <= 0.0 ||
        options.geometric_options.minimum_inlier_ratio > 1.0) {

        throw std::invalid_argument{"Invalid geometric minimum inlier ratio"};
    }
}

void validate_image(const cv::Mat& image) {
    if (image.empty()) {
        throw std::invalid_argument{"Feature registration requires a non-empty image"};
    }

    if (image.dims != 2) {
        throw std::invalid_argument{"Feature registration requires a two-dimensional image"};
    }

    constexpr int maximum_dimension{32767};

    if (image.cols >= maximum_dimension || image.rows >= maximum_dimension) {

        throw std::invalid_argument{"Image dimensions exceed supported registration limits"};
    }

    if (image.depth() != CV_8U) {
        throw std::invalid_argument{"Feature registration requires an 8-bit image"};
    }

    if (image.channels() != 1 && image.channels() != 3 && image.channels() != 4) {

        throw std::invalid_argument{"Unsupported feature registration image type"};
    }
}

cv::Mat to_grayscale(const cv::Mat& image) {
    if (image.channels() == 1) {
        return image;
    }

    cv::Mat grayscale;

    const int conversion = image.channels() == 3 ? cv::COLOR_BGR2GRAY : cv::COLOR_BGRA2GRAY;

    cv::cvtColor(image, grayscale, conversion);

    return grayscale;
}

void detect_features(const cv::Mat& image, int maximum_features,
                     std::vector<cv::KeyPoint>& keypoints, cv::Mat& descriptors) {

    // Very small images cannot provide useful ORB
    // features with its default patch configuration.
    if (image.cols < 64 || image.rows < 64) {
        return;
    }

    const cv::Mat grayscale = to_grayscale(image);

    const auto detector = cv::ORB::create(maximum_features);

    detector->detectAndCompute(grayscale, cv::noArray(), keypoints, descriptors);
}

std::vector<int> ratio_matches(const cv::Mat& query_descriptors, const cv::Mat& train_descriptors,
                               double ratio) {

    std::vector<int> accepted(static_cast<std::size_t>(query_descriptors.rows), -1);

    if (query_descriptors.empty() || train_descriptors.rows < 2) {

        return accepted;
    }

    cv::BFMatcher matcher{cv::NORM_HAMMING, false};

    std::vector<std::vector<cv::DMatch>> matches;

    matcher.knnMatch(query_descriptors, train_descriptors, matches, 2);

    for (const auto& candidates : matches) {
        if (candidates.size() < 2) {
            continue;
        }

        const auto& best = candidates[0];

        const auto& second = candidates[1];

        if (static_cast<double>(best.distance) < ratio * static_cast<double>(second.distance)) {

            accepted[static_cast<std::size_t>(best.queryIdx)] = best.trainIdx;
        }
    }

    return accepted;
}

} // namespace

feature_registrar::feature_registrar(const cv::Mat& reference, feature_registration_options options)
    : m_options{options}, m_reference_size{reference.size()} {

    validate_options(m_options);

    validate_image(reference);

    detect_features(reference, m_options.maximum_features, m_reference_keypoints,
                    m_reference_descriptors);
}

std::size_t feature_registrar::reference_feature_count() const noexcept {
    return m_reference_keypoints.size();
}

cv::Size feature_registrar::reference_size() const noexcept {
    return m_reference_size;
}

std::optional<feature_registration_result>
feature_registrar::register_image(const cv::Mat& image) const {

    validate_image(image);

    if (reference_feature_count() < m_options.minimum_matches) {

        return std::nullopt;
    }

    std::vector<cv::KeyPoint> source_keypoints;

    cv::Mat source_descriptors;

    detect_features(image, m_options.maximum_features, source_keypoints, source_descriptors);

    if (source_keypoints.size() < m_options.minimum_matches) {

        return std::nullopt;
    }

    const auto forward_matches =
        ratio_matches(source_descriptors, m_reference_descriptors, m_options.match_ratio);

    const auto reverse_matches =
        ratio_matches(m_reference_descriptors, source_descriptors, m_options.match_ratio);

    std::vector<cv::Point2f> source_points;

    std::vector<cv::Point2f> reference_points;

    source_points.reserve(forward_matches.size());

    reference_points.reserve(forward_matches.size());

    for (std::size_t source_index = 0; source_index < forward_matches.size(); ++source_index) {

        const int match = forward_matches[source_index];

        if (match < 0) {
            continue;
        }

        const auto reference_index = static_cast<std::size_t>(match);

        // Require agreement in both matching directions.
        if (reverse_matches[reference_index] != static_cast<int>(source_index)) {

            continue;
        }

        source_points.push_back(source_keypoints[source_index].pt);

        reference_points.push_back(m_reference_keypoints[reference_index].pt);
    }

    if (source_points.size() < m_options.minimum_matches) {

        return std::nullopt;
    }

    const auto registration =
        estimate_workspace_registration(source_points, reference_points, image.size(),
                                        m_reference_size, m_options.geometric_options);

    if (!registration || registration->inlier_count < m_options.minimum_matches) {

        return std::nullopt;
    }

    registered_image aligned = warp_workspace(image, *registration);

    const double overlap_ratio = static_cast<double>(cv::countNonZero(aligned.valid_mask)) /
                                 static_cast<double>(aligned.valid_mask.total());

    if (overlap_ratio < m_options.minimum_overlap_ratio) {

        return std::nullopt;
    }

    return feature_registration_result{*registration, std::move(aligned), source_keypoints.size(),
                                       overlap_ratio};
}

} // namespace retrace