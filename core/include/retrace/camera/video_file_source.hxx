#include <optional>
#include <string>

#include <opencv2/videoio.hpp>

#include "retrace/camera/iframe_source.hxx"

namespace retrace {
class VideoFileFrameSource final : public IFrameSource {
  public:
    explicit VideoFileFrameSource(const std::string& path);

    ~VideoFileFrameSource() = default;

    [[nodiscard]] std::optional<Frame> read() override;

    [[nodiscard]] bool is_open() const override;

    [[nodiscard]] double frames_per_second() const;

  private:
    cv::VideoCapture m_capture;
    std::uint64_t m_next_sequence_number{};
    bool m_exhausted{};
};
} // namespace retrace
