add_executable(retrace
    main.cxx
    playback.cxx
    registration_session.cxx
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
        opencv_imgproc
)

if(BUILD_TESTING)
    add_executable(retrace_registration_session_test
        registration_session_test.cxx
        registration_session.cxx
    )

    target_link_libraries(retrace_registration_session_test
        PRIVATE
            retrace::core
            retrace::warnings
            opencv_imgproc
    )

    add_test(
        NAME retrace.app.registration_session
        COMMAND retrace_registration_session_test
    )

    set_tests_properties(
        retrace.app.registration_session
        PROPERTIES
            TIMEOUT 60
    )

    add_test(
        NAME retrace.app.missing_calibration_argument
        COMMAND retrace example.mp4 --calibration
    )

    add_test(
        NAME retrace.app.unknown_flag
        COMMAND retrace example.mp4 --unknown
    )

    set_tests_properties(
        retrace.app.missing_calibration_argument
        retrace.app.unknown_flag
        PROPERTIES
            WILL_FAIL TRUE
    )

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