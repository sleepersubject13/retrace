
add_library(retrace_warnings INTERFACE)

add_library(retrace::warnings ALIAS retrace_warnings)

if(MSVC)
    target_compile_options(retrace_warnings
        INTERFACE
            /W4
            /permissive-
    )
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(retrace_warnings
        INTERFACE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
            -Wshadow
    )
endif()
