#include <dataflow/expr/parser.hpp>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dataflow::expr
{

namespace
{

[[nodiscard]] std::optional<BinaryOp> comparison_op(TokenKind kind) noexcept
{
    switch (kind)
    {
    case TokenKind::Equal:
        return BinaryOp::Equal;
    case TokenKind::NotEqual:
        return BinaryOp::NotEqual;
    case TokenKind::Less:
        return BinaryOp::Less;
    case TokenKind::LessEqual:
        return BinaryOp::LessEqual;
    case TokenKind::Greater:
        return BinaryOp::Greater;
    case TokenKind::GreaterEqual:
        return BinaryOp::GreaterEqual;
    case TokenKind::Contains:
        return BinaryOp::Contains;
    case TokenKind::StartsWith:
        return BinaryOp::StartsWith;
    default:
        return std::nullopt;
    }
}

[[nodiscard]] Span join(const Span& first, const Span& last) noexcept
{
    return Span{.offset = first.offset, .length = last.offset + last.length - first.offset};
}

[[nodiscard]] ExpressionPtr make_node(std::variant<Literal, Field, Unary, Binary> node, Span span)
{
    return std::make_unique<Expression>(Expression{.node = std::move(node), .span = span});
}

/// Recursive descent: one member function per grammar rule (docs/EXPRESSIONS.md).
class Parser
{
public:
    explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    Result<Expression> run()
    {
        if (peek().kind == TokenKind::End)
        {
            return error_at(peek(), "expected an expression");
        }
        auto expression = parse_or();
        if (!expression)
        {
            return expression.error();
        }
        if (peek().kind == TokenKind::RightParen)
        {
            return error_at(peek(), "unexpected ')' without a matching '('");
        }
        if (peek().kind != TokenKind::End)
        {
            return error_at(peek(), "expected an operator, found " + std::string(describe(peek().kind)));
        }
        return std::move(*std::move(expression).value());
    }

private:
    using Parsed = Result<ExpressionPtr>;

    [[nodiscard]] const Token& peek() const noexcept { return tokens_[index_]; }

    const Token& advance() noexcept
    {
        const Token& token = tokens_[index_];
        if (token.kind != TokenKind::End)
        {
            ++index_;
        }
        return token;
    }

    [[nodiscard]] static Error error_at(const Token& token, std::string message)
    {
        return Error{.message = std::move(message), .line = 0, .column = token.span.offset + 1};
    }

    // Guards the rules that recurse into themselves (unary operators and parentheses).
    [[nodiscard]] std::optional<Error> enter(const Token& token)
    {
        if (++depth_ > max_nesting_depth)
        {
            return error_at(token, "expression nested too deeply (more than " + std::to_string(max_nesting_depth) +
                                       " levels)");
        }
        return std::nullopt;
    }

    // Left-associative chain: operand { op operand }.
    template <typename Operand, typename MatchOp>
    Parsed parse_chain(Operand operand, MatchOp match)
    {
        auto left = (this->*operand)();
        if (!left)
        {
            return left;
        }
        while (const auto op = match(peek().kind))
        {
            const Span op_span = advance().span;
            auto right = (this->*operand)();
            if (!right)
            {
                return right;
            }
            ExpressionPtr l = std::move(left).value();
            ExpressionPtr r = std::move(right).value();
            const Span span = join(l->span, r->span);
            left = make_node(Binary{.op = *op, .left = std::move(l), .right = std::move(r), .op_span = op_span}, span);
        }
        return left;
    }

    Parsed parse_or()
    {
        return parse_chain(&Parser::parse_and, [](TokenKind kind) -> std::optional<BinaryOp> {
            return kind == TokenKind::Or ? std::optional(BinaryOp::Or) : std::nullopt;
        });
    }

    Parsed parse_and()
    {
        return parse_chain(&Parser::parse_comparison, [](TokenKind kind) -> std::optional<BinaryOp> {
            return kind == TokenKind::And ? std::optional(BinaryOp::And) : std::nullopt;
        });
    }

    Parsed parse_comparison()
    {
        auto left = parse_additive();
        if (!left)
        {
            return left;
        }
        const auto op = comparison_op(peek().kind);
        if (!op)
        {
            return left;
        }
        const Span op_span = advance().span;
        auto right = parse_additive();
        if (!right)
        {
            return right;
        }
        if (comparison_op(peek().kind))
        {
            return error_at(peek(), "comparisons cannot be chained; combine them with &&");
        }
        ExpressionPtr l = std::move(left).value();
        ExpressionPtr r = std::move(right).value();
        const Span span = join(l->span, r->span);
        return make_node(Binary{.op = *op, .left = std::move(l), .right = std::move(r), .op_span = op_span}, span);
    }

    Parsed parse_additive()
    {
        return parse_chain(&Parser::parse_term, [](TokenKind kind) -> std::optional<BinaryOp> {
            if (kind == TokenKind::Plus)
            {
                return BinaryOp::Add;
            }
            if (kind == TokenKind::Minus)
            {
                return BinaryOp::Subtract;
            }
            return std::nullopt;
        });
    }

    Parsed parse_term()
    {
        return parse_chain(&Parser::parse_unary, [](TokenKind kind) -> std::optional<BinaryOp> {
            if (kind == TokenKind::Star)
            {
                return BinaryOp::Multiply;
            }
            if (kind == TokenKind::Slash)
            {
                return BinaryOp::Divide;
            }
            return std::nullopt;
        });
    }

    Parsed parse_unary()
    {
        const TokenKind kind = peek().kind;
        if (kind != TokenKind::Not && kind != TokenKind::Minus)
        {
            return parse_primary();
        }
        const Token& op_token = advance();
        if (auto too_deep = enter(op_token))
        {
            return *too_deep;
        }
        auto operand = parse_unary();
        --depth_;
        if (!operand)
        {
            return operand;
        }
        ExpressionPtr child = std::move(operand).value();
        const Span span = join(op_token.span, child->span);
        const UnaryOp op = kind == TokenKind::Not ? UnaryOp::Not : UnaryOp::Negate;
        return make_node(Unary{.op = op, .operand = std::move(child)}, span);
    }

    Parsed parse_primary()
    {
        const Token& token = peek();
        switch (token.kind)
        {
        case TokenKind::Integer:
        case TokenKind::Double:
        case TokenKind::String:
            advance();
            return make_node(Literal{.value = token.value}, token.span);
        case TokenKind::True:
        case TokenKind::False:
            advance();
            return make_node(Literal{.value = Value::boolean(token.kind == TokenKind::True)}, token.span);
        case TokenKind::Null:
            advance();
            return make_node(Literal{.value = Value::null()}, token.span);
        case TokenKind::Identifier:
            advance();
            // The lexer always gives an identifier its name; std::get throws rather than reading
            // through a null pointer if that ever stops being true.
            return make_node(Field{.name = std::get<std::string>(token.value.storage())}, token.span);
        case TokenKind::LeftParen:
            return parse_parenthesized();
        default:
            return error_at(token, "expected a value, a field name or '(', found " + std::string(describe(token.kind)));
        }
    }

    Parsed parse_parenthesized()
    {
        const Token& open = advance();
        if (auto too_deep = enter(open))
        {
            return *too_deep;
        }
        auto inner = parse_or();
        --depth_;
        if (!inner)
        {
            return inner;
        }
        if (peek().kind != TokenKind::RightParen)
        {
            return error_at(peek(), "expected ')' to close the '(' at column " + std::to_string(open.span.offset + 1) +
                                        ", found " + std::string(describe(peek().kind)));
        }
        const Token& close = advance();
        // The node keeps its own place in the tree; its span grows to include the parentheses.
        ExpressionPtr node = std::move(inner).value();
        node->span = join(open.span, close.span);
        return node;
    }

    std::vector<Token> tokens_;
    std::size_t index_ = 0;
    std::size_t depth_ = 0;
};

} // namespace

Result<Expression> parse_expression(std::string_view text)
{
    auto tokens = tokenize(text);
    if (!tokens)
    {
        return tokens.error();
    }
    if (tokens.value().size() - 1 > max_expression_tokens) // the last token is End
    {
        return Error{.message = "expression too long (more than " + std::to_string(max_expression_tokens) +
                                " tokens)",
                     .line = 0,
                     .column = tokens.value()[max_expression_tokens].span.offset + 1};
    }
    return Parser(std::move(tokens).value()).run();
}

std::string describe_error(std::string_view text, const Error& error)
{
    if (error.column == 0)
    {
        return error.message;
    }
    // One line of text: line breaks and tabs become spaces, so the caret stays under its byte.
    std::string line(text);
    std::replace_if(line.begin(), line.end(), [](char c) { return c == '\n' || c == '\r' || c == '\t'; }, ' ');
    const auto caret = std::min<std::size_t>(static_cast<std::size_t>(error.column - 1), line.size());
    return line + "\n" + std::string(caret, ' ') + "^ " + error.message;
}

} // namespace dataflow::expr
