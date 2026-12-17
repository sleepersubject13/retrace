add_executable(retrace_benchmark
    main.cxx
)

target_link_libraries(retrace_benchmark
    PRIVATE
        retrace::core
        retrace::warnings
)

