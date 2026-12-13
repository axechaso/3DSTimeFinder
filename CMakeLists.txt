cmake_minimum_required(VERSION 3.16.0)

project(3DSTimeFinder)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

add_subdirectory(Source)

option(BUILD_TESTING "Build and register the core tests" OFF)
if (BUILD_TESTING)
    enable_testing()
    add_subdirectory(Tests)
endif ()
