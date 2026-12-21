# Version memory test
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

# Image memory tests

add_executable(retrace_image_memory_test
    image_memory_test.cxx
)

target_link_libraries(retrace_image_memory_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.image_memory
    COMMAND retrace_image_memory_test
)

# Camera frame tests
add_executable(retrace_camera_frame_test
    frame_test.cxx
)

target_link_libraries(retrace_camera_frame_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.frame
    COMMAND retrace_camera_frame_test
)

# Video file source test
add_executable(retrace_video_file_source_test
    video_file_source_test.cxx
)

target_link_libraries(retrace_video_file_source_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.video_file_source
    COMMAND retrace_video_file_source_test
)

set_tests_properties(
    retrace.video_file_source
    PROPERTIES
        TIMEOUT 30
)

# Bounded Frame queue test
add_executable(retrace_bounded_frame_queue_test
    bounded_frame_queue_test.cxx
)

target_link_libraries(retrace_bounded_frame_queue_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.bounded_frame_queue
    COMMAND retrace_bounded_frame_queue_test
)

set_tests_properties(
    retrace.bounded_frame_queue
    PROPERTIES
        TIMEOUT 30
)

# Frame producer tests
add_executable(retrace_frame_producer_test
    frame_producer_test.cxx
)

target_link_libraries(retrace_frame_producer_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.frame_producer
    COMMAND retrace_frame_producer_test
)

set_tests_properties(
    retrace.frame_producer
    PROPERTIES
        TIMEOUT 30
)

# Frame pipeline tests
add_executable(retrace_frame_pipeline_test
    frame_pipeline_test.cxx
)

target_link_libraries(retrace_frame_pipeline_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.frame_pipeline
    COMMAND retrace_frame_pipeline_test
)

set_tests_properties(
    retrace.frame_pipeline
    PROPERTIES
        TIMEOUT 30
)

# Timed frame retrieval tests
add_executable(retrace_timed_frame_retrieval_test
    timed_frame_retrieval_test.cxx
)

target_link_libraries(retrace_timed_frame_retrieval_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.timed_frame_retrieval
    COMMAND retrace_timed_frame_retrieval_test
)

set_tests_properties(
    retrace.timed_frame_retrieval
    PROPERTIES
        TIMEOUT 30
)

# Frame queue performance statistics tests
add_executable(retrace_frame_queue_statistics_test
    frame_queue_statistics_test.cxx
)

target_link_libraries(retrace_frame_queue_statistics_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.frame_queue_statistics
    COMMAND retrace_frame_queue_statistics_test
)

set_tests_properties(
    retrace.frame_queue_statistics
    PROPERTIES
        TIMEOUT 30
)

# Frame queue overflow policy tests
add_executable(retrace_frame_queue_policy_test
    frame_queue_policy_test.cxx
)

target_link_libraries(retrace_frame_queue_policy_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.frame_queue_policy
    COMMAND retrace_frame_queue_policy_test
)

set_tests_properties(
    retrace.frame_queue_policy
    PROPERTIES
        TIMEOUT 30
)


# Camera calibration tests
add_executable(retrace_camera_calibration_test
    camera_calibration_test.cxx
)

target_link_libraries(retrace_camera_calibration_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.camera_calibration
    COMMAND retrace_camera_calibration_test
)

set_tests_properties(
    retrace.camera_calibration
    PROPERTIES
        TIMEOUT 30
)


# Chessboard pattern detection tests
add_executable(retrace_chessboard_pattern_test
    chessboard_pattern_test.cxx
)

target_link_libraries(retrace_chessboard_pattern_test
    PRIVATE
        retrace::core
        opencv_imgproc
        retrace::warnings
)

add_test(
    NAME retrace.chessboard_pattern
    COMMAND retrace_chessboard_pattern_test
)

set_tests_properties(
    retrace.chessboard_pattern
    PROPERTIES
        TIMEOUT 30
)


# Camera calibrator tests
add_executable(retrace_camera_calibrator_test
    camera_calibrator_test.cxx
)

target_link_libraries(retrace_camera_calibrator_test
    PRIVATE
        retrace::core
        opencv_imgproc
        opencv_calib3d
        retrace::warnings
)

add_test(
    NAME retrace.camera_calibrator
    COMMAND retrace_camera_calibrator_test
)

set_tests_properties(
    retrace.camera_calibrator
    PROPERTIES
        TIMEOUT 60
)


# Image undistortion tests
add_executable(retrace_image_undistorter_test
    image_undistorter_test.cxx
)

target_link_libraries(retrace_image_undistorter_test
    PRIVATE
        retrace::core
        opencv_calib3d
        retrace::warnings
)

add_test(
    NAME retrace.image_undistorter
    COMMAND retrace_image_undistorter_test
)

set_tests_properties(
    retrace.image_undistorter
    PROPERTIES
        TIMEOUT 30
)


# Camera calibration persistence tests
add_executable(retrace_calibration_storage_test
    calibration_storage_test.cxx
)

target_link_libraries(retrace_calibration_storage_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.calibration_storage
    COMMAND retrace_calibration_storage_test
)

set_tests_properties(
    retrace.calibration_storage
    PROPERTIES
        TIMEOUT 30
)


# Workspace registration tests
add_executable(retrace_workspace_registration_test
    workspace_registration_test.cxx
)

target_link_libraries(retrace_workspace_registration_test
    PRIVATE
        retrace::core
        retrace::warnings
)

add_test(
    NAME retrace.workspace_registration
    COMMAND retrace_workspace_registration_test
)

set_tests_properties(
    retrace.workspace_registration
    PROPERTIES
        TIMEOUT 30
)


# Automatic feature registration tests
add_executable(retrace_feature_registrar_test
    feature_registrar_test.cxx
)

target_link_libraries(retrace_feature_registrar_test
    PRIVATE
        retrace::core
        opencv_imgproc
        retrace::warnings
)

add_test(
    NAME retrace.feature_registrar
    COMMAND retrace_feature_registrar_test
)

set_tests_properties(
    retrace.feature_registrar
    PROPERTIES
        TIMEOUT 60
)