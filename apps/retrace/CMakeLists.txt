add_executable(retrace
    main.cxx
    playback.cxx
)

target_link_libraries(retrace
    PRIVATE
        retrace::core
        retrace::warnings
        # Our core library should not depend on graphical windows.
        # We want the core to remain usable by future desktop applications, command-line utilities, automated tests and headless processing environments.
        # Ergo, HighGUI will be a dependency of our executable rather than our core library.
        # This separation will make replacing HighGUI with Qt6 much easier in the future...
        opencv_highgui
)

if(BUILD_TESTING)
    add_test(
        NAME retrace.app.version
        COMMAND retrace
    )

    set_tests_properties(
        retrace.app.version
        PROPERTIES
            PASS_REGULAR_EXPRESSION "RETRACE v"
    )

    add_test(
        NAME retrace.app.help
        COMMAND retrace --help
    )

    set_tests_properties(
        retrace.app.help
        PROPERTIES
            PASS_REGULAR_EXPRESSION "Usage:"
    )

    add_test(
        NAME retrace.app.invalid_arguments
        COMMAND retrace --help unexpected
    )

    set_tests_properties(
        retrace.app.invalid_arguments
        PROPERTIES
            WILL_FAIL TRUE
    )
endif()