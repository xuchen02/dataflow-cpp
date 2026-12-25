#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace dataflow
{

/// The five types a field can have (docs/DATA_MODEL.md).
enum class ValueType : std::uint8_t
{
    Null,
    Bool,
    Int,
    Double,
    String,
};

/// `null`, `bool`, `int`, `double` or `string`.
[[nodiscard]] std::string_view to_string(ValueType type) noexcept;

/// One field value. Created only through the named factories: an implicit constructor would let a
/// string literal convert to `bool`.
class Value
{
public:
    using Storage = std::variant<std::monostate, bool, std::int64_t, double, std::string>;

    /// A null value.
    Value() noexcept = default;

    [[nodiscard]] static Value null() noexcept { return Value{}; }
    [[nodiscard]] static Value boolean(bool value) noexcept { return Value(Storage(std::in_place_type<bool>, value)); }
    [[nodiscard]] static Value integer(std::int64_t value) noexcept
    {
        return Value(Storage(std::in_place_type<std::int64_t>, value));
    }
    [[nodiscard]] static Value floating(double value) noexcept
    {
        return Value(Storage(std::in_place_type<double>, value));
    }
    [[nodiscard]] static Value string(std::string value) noexcept
    {
        return Value(Storage(std::in_place_type<std::string>, std::move(value)));
    }

    [[nodiscard]] ValueType type() const noexcept { return static_cast<ValueType>(storage_.index()); }
    [[nodiscard]] bool is_null() const noexcept { return type() == ValueType::Null; }

    /// The stored value if it has type `T` (one of the `Storage` alternatives), otherwise nullptr.
    template <typename T>
    [[nodiscard]] const T* get_if() const noexcept
    {
        return std::get_if<T>(&storage_);
    }

    /// For `std::visit`.
    [[nodiscard]] const Storage& storage() const noexcept { return storage_; }

    /// Strict equality: the types must match, so `int 1` differs from `double 1.0`.
    bool operator==(const Value&) const = default;

private:
    explicit Value(Storage storage) noexcept : storage_(std::move(storage)) {}

    Storage storage_;
};

/// Text that infers back to the same value (docs/DATA_MODEL.md): null is empty, booleans are
/// `true`/`false`, doubles use the shortest exact form and keep a `.0` when they are whole.
[[nodiscard]] std::string to_text(const Value& value);

} // namespace dataflow
