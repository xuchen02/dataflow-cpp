# Settings shared by every DataFlow target, collected in one interface target so that
# third-party code fetched later (GoogleTest, nlohmann/json, ...) is not built with them.
add_library(dataflow_options INTERFACE)
add_library(dataflow::options ALIAS dataflow_options)

target_compile_features(dataflow_options INTERFACE cxx_std_20)
set(CMAKE_CXX_EXTENSIONS OFF) # -std=c++20, not -std=gnu++20

if(MSVC)
    target_compile_options(dataflow_options INTERFACE
        /W4             # high warning level
        /permissive-    # standard conformance
        /utf-8          # source and execution character sets are UTF-8
        /Zc:__cplusplus # report the real language version in __cplusplus
        /Zc:preprocessor
    )
else()
    target_compile_options(dataflow_options INTERFACE
        -Wall -Wextra -Wpedantic
        -Wconversion -Wsign-conversion
        -Wshadow
        -Wnon-virtual-dtor
        -Wold-style-cast
        -Woverloaded-virtual
        -Wnull-dereference
        -Wdouble-promotion
        -Wformat=2
        -Wimplicit-fallthrough
    )
endif()

# Warnings are errors on every compiler. CMake's own switch is used so that a local build can
# still opt out with `cmake --compile-no-warning-as-error` while experimenting.
set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
