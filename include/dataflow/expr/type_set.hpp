#pragma once

#include <dataflow/core/value.hpp>

#include <cstdint>
#include <string>

namespace dataflow::expr
{

/// The types a value may have, as far as is known before reading data. A column with a forced
/// type holds that type or `null`; a column without one can hold any type.
class TypeSet
{
public:
    /// No type at all: the operation is not valid.
    constexpr TypeSet() noexcept = default;

    [[nodiscard]] static constexpr TypeSet of(ValueType type) noexcept { return TypeSet(bit(type)); }
    [[nodiscard]] static constexpr TypeSet any() noexcept { return TypeSet(all_bits); }

    [[nodiscard]] constexpr bool contains(ValueType type) const noexcept { return (bits_ & bit(type)) != 0; }
    [[nodiscard]] constexpr bool empty() const noexcept { return bits_ == 0; }
    [[nodiscard]] constexpr TypeSet without(ValueType type) const noexcept
    {
        return TypeSet(static_cast<std::uint8_t>(bits_ & ~bit(type)));
    }

    constexpr TypeSet operator|(TypeSet other) const noexcept
    {
        return TypeSet(static_cast<std::uint8_t>(bits_ | other.bits_));
    }
    constexpr TypeSet& operator|=(TypeSet other) noexcept { return *this = *this | other; }
    constexpr bool operator==(const TypeSet&) const noexcept = default;

private:
    static constexpr std::uint8_t all_bits = 0b1'1111;

    static constexpr std::uint8_t bit(ValueType type) noexcept
    {
        return static_cast<std::uint8_t>(1U << static_cast<unsigned>(type));
    }
    constexpr explicit TypeSet(std::uint8_t bits) noexcept : bits_(bits) {}

    std::uint8_t bits_ = 0;
};

/// The types in data-model order, joined with "or": `int or double`; `nothing` when empty.
[[nodiscard]] std::string to_string(TypeSet types);

} // namespace dataflow::expr
