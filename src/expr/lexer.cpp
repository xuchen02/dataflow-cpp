#include <dataflow/expr/lexer.hpp>

#include <charconv>
#include <cstdint>
#include <string>
#include <system_error>
#include <utility>

namespace dataflow::expr
{

std::string_view describe(TokenKind kind) noexcept
{
    switch (kind)
    {
    case TokenKind::Identifier:
        return "a field name";
    case TokenKind::String:
        return "a string";
    case TokenKind::Integer:
    case TokenKind::Double:
        return "a number";
    case TokenKind::True:
        return "'true'";
    case TokenKind::False:
        return "'false'";
    case TokenKind::Null:
        return "'null'";
    case TokenKind::Contains:
        return "'contains'";
    case TokenKind::StartsWith:
        return "'starts_with'";
    case TokenKind::Or:
        return "'||'";
    case TokenKind::And:
        return "'&&'";
    case TokenKind::Not:
        return "'!'";
    case TokenKind::Equal:
        return "'=='";
    case TokenKind::NotEqual:
        return "'!='";
    case TokenKind::Less:
        return "'<'";
    case TokenKind::LessEqual:
        return "'<='";
    case TokenKind::Greater:
        return "'>'";
    case TokenKind::GreaterEqual:
        return "'>='";
    case TokenKind::Plus:
        return "'+'";
    case TokenKind::Minus:
        return "'-'";
    case TokenKind::Star:
        return "'*'";
    case TokenKind::Slash:
        return "'/'";
    case TokenKind::LeftParen:
        return "'('";
    case TokenKind::RightParen:
        return "')'";
    case TokenKind::End:
        return "the end of the expression";
    }
    return "an unknown token";
}

namespace
{

[[nodiscard]] bool is_digit(char c) noexcept
{
    return c >= '0' && c <= '9';
}

[[nodiscard]] bool is_identifier_start(char c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

[[nodiscard]] bool is_identifier_char(char c) noexcept
{
    return is_identifier_start(c) || is_digit(c) || c == '.';
}

[[nodiscard]] bool is_space(char c) noexcept
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

class Lexer
{
public:
    explicit Lexer(std::string_view text) : text_(text) {}

    Result<std::vector<Token>> run()
    {
        std::vector<Token> tokens;
        for (;;)
        {
            while (pos_ < text_.size() && is_space(text_[pos_]))
            {
                ++pos_;
            }
            if (pos_ >= text_.size())
            {
                tokens.push_back(Token{.kind = TokenKind::End, .span = {.offset = pos_, .length = 0}, .value = {}});
                return tokens;
            }
            auto token = next_token();
            if (!token)
            {
                return token.error();
            }
            tokens.push_back(std::move(token).value());
        }
    }

private:
    [[nodiscard]] static Error error_at(std::size_t offset, std::string message)
    {
        return Error{.message = std::move(message), .line = 0, .column = static_cast<std::uint64_t>(offset) + 1};
    }

    [[nodiscard]] Token make(TokenKind kind, std::size_t start, Value value = {}) const
    {
        return Token{.kind = kind, .span = {.offset = start, .length = pos_ - start}, .value = std::move(value)};
    }

    [[nodiscard]] char peek(std::size_t ahead = 0) const noexcept
    {
        return pos_ + ahead < text_.size() ? text_[pos_ + ahead] : '\0';
    }

    Result<Token> next_token()
    {
        const std::size_t start = pos_;
        const char c = text_[pos_];

        if (is_digit(c))
        {
            return number();
        }
        if (is_identifier_start(c))
        {
            return identifier();
        }
        if (c == '`')
        {
            return quoted_identifier();
        }
        if (c == '\'' || c == '"')
        {
            return string();
        }

        // Two-character operators first: "<=" before "<".
        const auto pair = [&](char second) {
            if (peek(1) != second)
            {
                return false;
            }
            pos_ += 2;
            return true;
        };
        const auto single = [&](TokenKind kind) {
            ++pos_;
            return make(kind, start);
        };

        switch (c)
        {
        case '|':
            if (pair('|'))
            {
                return make(TokenKind::Or, start);
            }
            return error_at(start, "unexpected '|'; did you mean '||'?");
        case '&':
            if (pair('&'))
            {
                return make(TokenKind::And, start);
            }
            return error_at(start, "unexpected '&'; did you mean '&&'?");
        case '=':
            if (pair('='))
            {
                return make(TokenKind::Equal, start);
            }
            return error_at(start, "unexpected '='; did you mean '=='?");
        case '!':
            return pair('=') ? make(TokenKind::NotEqual, start) : single(TokenKind::Not);
        case '<':
            return pair('=') ? make(TokenKind::LessEqual, start) : single(TokenKind::Less);
        case '>':
            return pair('=') ? make(TokenKind::GreaterEqual, start) : single(TokenKind::Greater);
        case '+':
            return single(TokenKind::Plus);
        case '-':
            return single(TokenKind::Minus);
        case '*':
            return single(TokenKind::Star);
        case '/':
            return single(TokenKind::Slash);
        case '(':
            return single(TokenKind::LeftParen);
        case ')':
            return single(TokenKind::RightParen);
        default:
            break;
        }

        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte >= 0x7F)
        {
            // Control characters and non-ASCII bytes are not shown raw in a message.
            constexpr std::string_view hex = "0123456789ABCDEF";
            std::string code = "0x";
            code += hex[byte >> 4];
            code += hex[byte & 0x0F];
            return error_at(start, "unexpected byte " + code + " (non-ASCII field names go in backticks)");
        }
        return error_at(start, std::string("unexpected character '") + c + "'");
    }

    Result<Token> number()
    {
        const std::size_t start = pos_;
        bool is_double = false;
        while (is_digit(peek()))
        {
            ++pos_;
        }
        if (peek() == '.')
        {
            is_double = true;
            ++pos_;
            if (!is_digit(peek()))
            {
                return invalid_number(start);
            }
            while (is_digit(peek()))
            {
                ++pos_;
            }
        }
        if (peek() == 'e' || peek() == 'E')
        {
            is_double = true;
            ++pos_;
            if (peek() == '+' || peek() == '-')
            {
                ++pos_;
            }
            if (!is_digit(peek()))
            {
                return invalid_number(start);
            }
            while (is_digit(peek()))
            {
                ++pos_;
            }
        }
        if (is_identifier_char(peek()))
        {
            return invalid_number(start);
        }

        const std::string_view digits = text_.substr(start, pos_ - start);
        const char* const end = digits.data() + digits.size();
        if (is_double)
        {
            double value = 0;
            const auto [ptr, error] = std::from_chars(digits.data(), end, value);
            if (error != std::errc{} || ptr != end)
            {
                return error_at(start, "decimal literal out of range");
            }
            return make(TokenKind::Double, start, Value::floating(value));
        }
        std::int64_t value = 0;
        const auto [ptr, error] = std::from_chars(digits.data(), end, value);
        if (error != std::errc{} || ptr != end)
        {
            return error_at(start, "integer literal out of range");
        }
        return make(TokenKind::Integer, start, Value::integer(value));
    }

    [[nodiscard]] Error invalid_number(std::size_t start)
    {
        while (is_identifier_char(peek()))
        {
            ++pos_;
        }
        return error_at(start, "invalid number '" + std::string(text_.substr(start, pos_ - start)) + "'");
    }

    Result<Token> identifier()
    {
        const std::size_t start = pos_;
        while (is_identifier_char(peek()))
        {
            ++pos_;
        }
        const std::string_view name = text_.substr(start, pos_ - start);

        if (name == "true")
        {
            return make(TokenKind::True, start);
        }
        if (name == "false")
        {
            return make(TokenKind::False, start);
        }
        if (name == "null")
        {
            return make(TokenKind::Null, start);
        }
        if (name == "contains")
        {
            return make(TokenKind::Contains, start);
        }
        if (name == "starts_with")
        {
            return make(TokenKind::StartsWith, start);
        }
        if (name.back() == '.' || name.find("..") != std::string_view::npos)
        {
            return error_at(start, "invalid field name '" + std::string(name) +
                                       "' (dots must separate name parts; quote unusual names in backticks)");
        }
        return make(TokenKind::Identifier, start, Value::string(std::string(name)));
    }

    Result<Token> quoted_identifier()
    {
        const std::size_t start = pos_;
        ++pos_; // opening backtick
        std::string name;
        for (;;)
        {
            if (pos_ >= text_.size())
            {
                return error_at(start, "unterminated quoted field name");
            }
            if (text_[pos_] == '`')
            {
                if (peek(1) == '`')
                {
                    name += '`';
                    pos_ += 2;
                    continue;
                }
                ++pos_;
                break;
            }
            name += text_[pos_++];
        }
        if (name.empty())
        {
            return error_at(start, "empty field name");
        }
        return make(TokenKind::Identifier, start, Value::string(std::move(name)));
    }

    Result<Token> string()
    {
        const std::size_t start = pos_;
        const char quote = text_[pos_++];
        std::string content;
        for (;;)
        {
            if (pos_ >= text_.size())
            {
                return error_at(start, "unterminated string");
            }
            const char c = text_[pos_];
            if (c == quote)
            {
                ++pos_;
                break;
            }
            if (c != '\\')
            {
                content += c;
                ++pos_;
                continue;
            }
            const char escaped = peek(1);
            switch (escaped)
            {
            case '\\':
            case '\'':
            case '"':
                content += escaped;
                break;
            case 'n':
                content += '\n';
                break;
            case 't':
                content += '\t';
                break;
            default:
                if (pos_ + 1 >= text_.size())
                {
                    return error_at(start, "unterminated string");
                }
                return error_at(pos_, std::string("unknown escape sequence '\\") + escaped + "'");
            }
            pos_ += 2;
        }
        return make(TokenKind::String, start, Value::string(std::move(content)));
    }

    std::string_view text_;
    std::size_t pos_ = 0;
};

} // namespace

Result<std::vector<Token>> tokenize(std::string_view text)
{
    return Lexer(text).run();
}

} // namespace dataflow::expr
