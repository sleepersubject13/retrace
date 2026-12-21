configure_file(
    src/version_config.hxx.in
    generated/version_config.hxx
    @ONLY
)

add_library(retrace_core STATIC
    src/version.cxx
    src/camera/frame.cxx
    src/camera/video_file_source.cxx
    src/concurrency/bounded_frame_queue.cxx
    src/concurrency/frame_producer.cxx
    src/concurrency/frame_pipeline.cxx
    src/calibration/camera_calibration.cxx
    src/calibration/chessboard_pattern.cxx
    src/calibration/camera_calibrator.cxx
    src/calibration/image_undistorter.cxx
    src/calibration/calibration_storage.cxx
    src/registration/workspace_registration.cxx
    src/registration/feature_registrar.cxx
)

add_library(retrace::core ALIAS retrace_core)

target_include_directories(retrace_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_compile_features(retrace_core PUBLIC cxx_std_20)

target_link_libraries(retrace_core
    PUBLIC
        opencv_core
        opencv_videoio
        Threads::Threads
    PRIVATE
        opencv_imgproc
        opencv_calib3d
        opencv_features2d
        retrace::warnings
)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()