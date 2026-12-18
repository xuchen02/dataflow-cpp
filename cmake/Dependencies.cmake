# Third-party code, fetched at a pinned version and checked against a SHA-256 hash, so a
# changed or tampered archive fails the configure step instead of being built.
# Every dependency and its license is listed in docs/ARCHITECTURE.md.
include(FetchContent)

function(dataflow_fetch_googletest)
    # GoogleTest 1.18.0, BSD-3-Clause.
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
        URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
        DOWNLOAD_EXTRACT_TIMESTAMP ON
        SYSTEM # its headers are system headers: our warning flags do not apply to them
    )
    # Use the same C runtime as the rest of the project on MSVC (/MD, /MDd).
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endfunction()
