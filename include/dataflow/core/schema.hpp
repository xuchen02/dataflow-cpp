#pragma once

#include <dataflow/core/value.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace dataflow
{

/// A column of an input: its name and, optionally, a type every field must convert to.
struct Column
{
    std::string name;
    std::optional<ValueType> type; ///< empty: infer each field's type

    bool operator==(const Column&) const = default;
};

/// The schema cannot be built (for example, two columns share a name). It stops the run: the
/// input as a whole is unusable, so it is an exception, not a per-record error (ADR-004).
class SchemaError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// The ordered columns of an input, with constant-time lookup by name. Immutable once built, so
/// one instance can be shared by every worker thread without locking.
class Schema
{
public:
    /// Throws `SchemaError` if two columns have the same name.
    explicit Schema(std::vector<Column> columns);

    /// All columns inferred, as read from a header row.
    [[nodiscard]] static Schema from_names(const std::vector<std::string>& names);

    [[nodiscard]] std::size_t size() const noexcept { return columns_.size(); }
    // The accessors return references into the schema, so they are not callable on a temporary:
    // in C++20, `for (auto& c : Schema::from_names(names).columns())` destroys the schema before
    // the loop body runs. Deleting the rvalue overloads turns that bug into a compile error.
    [[nodiscard]] const std::vector<Column>& columns() const& noexcept { return columns_; }
    [[nodiscard]] const Column& column(std::size_t index) const& { return columns_.at(index); }
    const std::vector<Column>& columns() const&& = delete;
    const Column& column(std::size_t index) const&& = delete;

    /// The index of the column called `name`, if there is one.
    [[nodiscard]] std::optional<std::size_t> find(std::string_view name) const;

    bool operator==(const Schema& other) const { return columns_ == other.columns_; }

private:
    // Transparent hashing lets `find` look up a std::string_view without building a std::string.
    struct NameHash
    {
        using is_transparent = void;
        std::size_t operator()(std::string_view name) const noexcept { return std::hash<std::string_view>{}(name); }
    };

    std::vector<Column> columns_;
    std::unordered_map<std::string, std::size_t, NameHash, std::equal_to<>> index_;
};

} // namespace dataflow
