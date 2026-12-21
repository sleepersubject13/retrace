cmake_minimum_required(VERSION 3.25)

project(
    RETRACE
    VERSION 0.1.0
    DESCRIPTION "Version control for the physical world"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(CTest)
include(cmake/CompilerWarnings.cmake)

set(THREADS_PREFER_PTHREAD_FLAG TRUE)

find_package(Threads REQUIRED)
find_package(OpenCV 4 REQUIRED COMPONENTS
    core
    videoio
    highgui
    imgproc
    calib3d
    features2d
)

add_subdirectory(core)
add_subdirectory(apps/retrace)
add_subdirectory(apps/benchmark)