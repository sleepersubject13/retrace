#include <iostream>
#include <string_view>

#include "retrace/version.hxx"

int main() {
    constexpr std::string_view expected{RETRACE_EXPECTED_VERSION};

    if (retrace::version() != expected) {
        std::cerr << "Version test failed.\n"
                  << "Expected: " << expected << '\n'
                  << "Actual: " << retrace::version() << '\n';

        return 1;
    }

    return 0;
}
