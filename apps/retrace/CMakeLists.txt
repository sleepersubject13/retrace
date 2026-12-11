add_executable(retrace
    main.cxx
)

target_link_libraries(retrace
    PRIVATE
        retrace::core
        retrace::warnings
)
