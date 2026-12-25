#include <dataflow/expr/type_set.hpp>

namespace dataflow::expr
{

std::string to_string(TypeSet types)
{
    std::string text;
    for (const ValueType type :
         {ValueType::Null, ValueType::Bool, ValueType::Int, ValueType::Double, ValueType::String})
    {
        if (types.contains(type))
        {
            if (!text.empty())
            {
                text += " or ";
            }
            text += dataflow::to_string(type);
        }
    }
    return text.empty() ? "nothing" : text;
}

} // namespace dataflow::expr
