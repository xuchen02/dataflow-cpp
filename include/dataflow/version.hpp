#pragma once

#include <string_view>

namespace dataflow
{

/// The library version, `MAJOR.MINOR.PATCH`, taken from the CMake project version.
[[nodiscard]] std::string_view version() noexcept;

} // namespace dataflow
