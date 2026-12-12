#pragma once

#include <optional>

#include "retrace/camera/frame.hxx"

namespace retrace {
class IFrameSource {
  public:
    virtual ~IFrameSource() = default;

    [[nodiscard]] virtual std::optional<Frame> read() = 0;
    [[nodiscard]] virtual bool is_open() const = 0;

  protected:
    IFrameSource() = default;

    IFrameSource(const IFrameSource&) = delete;
    IFrameSource& operator=(const IFrameSource&) = delete;
};
} // namespace retrace