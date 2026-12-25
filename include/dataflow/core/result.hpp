#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace dataflow
{

/// Why a value could not be produced. `line` and `column` are 1-based; 0 means "not known here",
/// and is filled in by the caller that knows the position (the parser, the pipeline).
struct Error
{
    std::string message;
    std::uint64_t line = 0;
    std::uint64_t column = 0;

    bool operator==(const Error&) const = default;
};

/// Thrown when a `Result` is read as the wrong alternative: a programming error, not a data error.
class BadResultAccess : public std::logic_error
{
public:
    using std::logic_error::logic_error;
};

/// Either a value or an `Error`: the C++20 stand-in for C++23 `std::expected` (ADR-001, ADR-004).
/// Per-record problems are returned this way because they are frequent and expected, so they must
/// be cheap; exceptions are kept for configuration and I/O problems.
template <typename T>
class [[nodiscard]] Result
{
    static_assert(!std::is_same_v<std::remove_cv_t<T>, Error>, "Result<Error> would be ambiguous");
    static_assert(!std::is_reference_v<T>, "Result holds values, not references");

public:
    // Implicit on purpose, like std::expected: `return value;` and `return Error{...};` both work.
    Result(T value) : data_(std::in_place_index<0>, std::move(value)) {}  // NOLINT(google-explicit-constructor)
    Result(Error error) : data_(std::in_place_index<1>, std::move(error)) {} // NOLINT(google-explicit-constructor)

    [[nodiscard]] bool has_value() const noexcept { return data_.index() == 0; }
    explicit operator bool() const noexcept { return has_value(); }

    [[nodiscard]] T& value() &
    {
        check_has_value();
        return std::get<0>(data_);
    }
    [[nodiscard]] const T& value() const&
    {
        check_has_value();
        return std::get<0>(data_);
    }
    [[nodiscard]] T&& value() &&
    {
        check_has_value();
        return std::get<0>(std::move(data_));
    }

    [[nodiscard]] const Error& error() const&
    {
        if (has_value())
        {
            throw BadResultAccess("Result::error() called on a result that holds a value");
        }
        return std::get<1>(data_);
    }

private:
    void check_has_value() const
    {
        if (!has_value())
        {
            throw BadResultAccess("Result::value() called on an error: " + std::get<1>(data_).message);
        }
    }

    std::variant<T, Error> data_;
};

} // namespace dataflow
