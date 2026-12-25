# DataFlow — Expression Language

Expressions filter records (`--filter`, FR-4) and compute derived fields (`--derive`, FR-5):

```text
status == 'error' && latency_ms > 200
message contains 'timeout' || !(retries < 3)
latency_ms / 1000
`latency, ms` >= 1.5e3
```

An expression is parsed and checked once, before any data is read. A mistake is reported with its
position, so it can be fixed without running anything:

```text
status == 'error' && && latency_ms > 200
                     ^ expected a value, a field name or '(', found '&&'
```

This page covers the syntax (#8). What each operator does with each type, including `null`, is
added with type checking and evaluation (#9).

## Syntax

| Element | Examples | Notes |
|---------|----------|-------|
| Field name | `status`, `http.status`, `_id2` | Letters, digits, `_` and `.` (for flattened JSON names), not starting with a digit or `.` |
| Quoted field name | `` `latency, ms` `` | Any name; a backtick inside is doubled: ``` `` ``` |
| String | `'error'`, `"it's"` | Single or double quotes. Escapes: `\\` `\'` `\"` `\n` `\t` |
| Integer | `200`, `0` | 64-bit; a larger literal is an error. No sign: `-5` is minus applied to 5 |
| Decimal | `1.5`, `2e3`, `1.5E-3` | A digit is needed on both sides of `.` |
| Boolean, null | `true`, `false`, `null` | Lowercase |
| Grouping | `( ... )` | |

Whitespace (spaces, tabs, line breaks) between elements is ignored. Keywords (`true`, `false`,
`null`, `contains`, `starts_with`) are reserved: a field with such a name is written in backticks.

## Operators, from lowest to highest precedence

| Precedence | Operators | Associativity |
|------------|-----------|---------------|
| 1 | `\|\|` | left |
| 2 | `&&` | left |
| 3 | `==` `!=` `<` `<=` `>` `>=` `contains` `starts_with` | none: `a < b < c` is an error |
| 4 | `+` `-` | left |
| 5 | `*` `/` | left |
| 6 | `!` `-` (unary) | right |

So `a + b * c > 10 && !done` means `((a + (b * c)) > 10) && (!done)`.

Comparisons do not chain. In many languages `1 < x < 5` parses, then quietly means `(1 < x) < 5`,
so here it is an error that suggests `&&`.

## Grammar

```text
expression  = or
or          = and { "||" and }
and         = comparison { "&&" comparison }
comparison  = additive [ compare_op additive ]
compare_op  = "==" | "!=" | "<" | "<=" | ">" | ">=" | "contains" | "starts_with"
additive    = term { ("+" | "-") term }
term        = unary { ("*" | "/") unary }
unary       = ("!" | "-") unary | primary
primary     = literal | field | "(" expression ")"
```

The parser is recursive descent: one function per rule above. Two limits turn hostile input into
an error instead of a stack overflow: parentheses and unary operators nest at most 64 levels
(ten thousand `(` would otherwise recurse ten thousand times), and an expression has at most 1000
tokens (`1+1+1+…` without parentheses still builds a tree as deep as it is long, and freeing or
printing the tree recurses once per level).

The nesting limit comes from a measurement, not a guess. A first version allowed 200 levels, and
its own test overflowed the stack in an MSVC Debug build. Measured on the 1 MiB main-thread stack
of Windows, Debug survives 159 levels and Release 296, so 64 leaves nearly 2.5 times headroom (159 / 64).

## Errors

Each error has the column where the problem starts (1-based, counted in bytes) and a message:

| Input | Message |
|-------|---------|
| *(empty)* | expected an expression |
| `a == ` | expected a value, a field name or '(', found the end of the expression |
| `a = 1` | unexpected '='; did you mean '=='? |
| `a & b` | unexpected '&'; did you mean '&&'? |
| `(a > 1` | expected ')' to close the '(' at column 1, found the end of the expression |
| `a > 1)` | unexpected ')' without a matching '(' |
| `a b` | expected an operator, found a field name |
| `1 < x < 5` | comparisons cannot be chained; combine them with && |
| `'abc` | unterminated string |
| `'a\q'` | unknown escape sequence '\q' |
| `99999999999999999999` | integer literal out of range |
| `12ab`, `1.`, `1e` | invalid number '12ab' (and so on) |
| `a..b`, `a.` | invalid field name 'a..b' (dots must separate name parts; …) |
| `` `abc ``, ` `` ` | unterminated quoted field name; empty field name |
| `a @ b` | unexpected character '@' |
| `é` | unexpected byte 0xC3 (non-ASCII field names go in backticks) |
| `((((…` (65 levels) | expression nested too deeply (more than 64 levels) |
| 1001 tokens | expression too long (more than 1000 tokens) |
