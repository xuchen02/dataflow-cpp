cmake_minimum_required(VERSION 3.28)

project(dataflow
    VERSION 0.1.0
    DESCRIPTION "Modern C++20 data processing engine"
    HOMEPAGE_URL "https://github.com/xuchen02/dataflow-cpp"
    LANGUAGES CXX)

# Settings that only make sense when DataFlow is the project being built, not a subproject.
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # used by clang-tidy (#19)
    # Executables in one predictable place: build/<preset>/bin/dataflow[.exe]
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    option(DATAFLOW_BUILD_TESTS "Build the DataFlow tests" ON)
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(ProjectOptions)

add_subdirectory(src)
add_subdirectory(apps/dataflow)

if(PROJECT_IS_TOP_LEVEL AND DATAFLOW_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
