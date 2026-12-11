#pragma once

#include <string_view>

namespace retrace {
[[nodiscard]] std::string_view version() noexcept;
}