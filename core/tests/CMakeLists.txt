add_executable(retrace_version_test
    version_test.cxx
)

target_link_libraries(retrace_version_test
    PRIVATE
        retrace::core
        retrace::warnings
)

target_compile_definitions(retrace_version_test
    PRIVATE
        RETRACE_EXPECTED_VERSION="${PROJECT_VERSION}"
)

add_test(
    NAME retrace.version
    COMMAND retrace_version_test
)
