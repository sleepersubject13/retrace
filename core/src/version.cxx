#include "retrace/version.hxx"
#include "version_config.hxx"

namespace retrace {
std::string_view version() noexcept {
    return RETRACE_VERSION;
}
} // namespace retrace