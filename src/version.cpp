#include <dataflow/version.hpp>

namespace dataflow
{

std::string_view version() noexcept
{
    return DATAFLOW_VERSION;
}

} // namespace dataflow
