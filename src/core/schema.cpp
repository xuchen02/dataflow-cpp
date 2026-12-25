#include <dataflow/core/schema.hpp>

#include <utility>

namespace dataflow
{

Schema::Schema(std::vector<Column> columns) : columns_(std::move(columns))
{
    index_.reserve(columns_.size());
    for (std::size_t i = 0; i < columns_.size(); ++i)
    {
        const auto [position, inserted] = index_.try_emplace(columns_[i].name, i);
        if (!inserted)
        {
            throw SchemaError("duplicate column name '" + columns_[i].name + "' (columns " +
                              std::to_string(position->second + 1) + " and " + std::to_string(i + 1) + ")");
        }
    }
}

Schema Schema::from_names(const std::vector<std::string>& names)
{
    std::vector<Column> columns;
    columns.reserve(names.size());
    for (const auto& name : names)
    {
        columns.push_back(Column{.name = name, .type = std::nullopt});
    }
    return Schema(std::move(columns));
}

std::optional<std::size_t> Schema::find(std::string_view name) const
{
    if (const auto it = index_.find(name); it != index_.end())
    {
        return it->second;
    }
    return std::nullopt;
}

} // namespace dataflow
