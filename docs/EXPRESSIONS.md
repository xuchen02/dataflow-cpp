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

The syntax comes first, then what each operator does with each type (including `null`), then the
errors.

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

## Types and values

Values have the five types of the data model (docs/DATA_MODEL.md): `null`, `bool`, `int`
(64-bit), `double` and `string`.

| Operator | Accepts | Gives |
|----------|---------|-------|
| `+ - *` | two numbers | `int` if both are `int`, otherwise `double` |
| `/` | two numbers | always `double`: `7 / 2` is `3.5`, because integer division would silently drop the remainder |
| unary `-` | a number | the same type |
| `< <= > >=` | two numbers, or two strings | `bool` |
| `== !=` | two numbers, two strings, or two booleans; `null` with anything | `bool` |
| `contains`, `starts_with` | two strings | `bool` |
| `&& \|\|`, `!` | booleans (and `null`, see below) | `bool` |

- **Numbers compare by value:** `1 == 1.0` is true, and so is `-0.0 == 0`. The comparison is
  exact. `9007199254740993 == 9007199254740992.0` is false, although converting the integer to a
  double would make them look equal.
- **Strings compare byte by byte**, which for UTF-8 is the order of the code points: `'B' < 'a'`
  and `'z' < 'é'`. There is no locale-dependent ordering and no case folding.
- **Mixing types is an error, not `false`:** `'200' == 200` does not quietly give false. A string
  is never converted to a number, or the other way round. Arithmetic is on numbers only (no string
  concatenation, no arithmetic on booleans).
- In mixed arithmetic the `int` is converted to `double`, which is exact up to 2^53.

### `null`

`null` is a missing value (an empty CSV field).

- `== null` and `!= null` test for it. `null == null` is true, and `x == null` is false for any
  other value.
- Every other operator gives `null` when an operand is `null`. So `latency_ms > 200` is `null` for a
  record without a latency, and `latency_ms * 2` is `null` too.
- `&&`, `||` and `!` use three-valued logic: `null` means "unknown". `false && null` is false
  and `true || null` is true, because the unknown side cannot change the answer. `true && null`,
  `false || null` and `!null` are `null`.
- **A filter keeps a record only when the condition is `true`.** `null` drops it, as in SQL's
  `WHERE`. To keep records without a latency, say so: `latency_ms == null || latency_ms > 200`.

### Short-circuit evaluation

`&&` and `||` evaluate the right side only when the left side does not decide the result, as in
C++. So `count != 0 && total / count > 2` never divides by zero.

## Checking before reading data

An expression is checked against the input's schema before the first record is read:

- **An unknown field is an error**, with a suggestion when a column has a similar name:
  `unknown field 'latncy_ms' (did you mean 'latency_ms'?)`.
- **Operator types are checked as far as the schema knows them.** A column with a forced type
  holds that type or `null`, so with `name` forced to `string`, `name > 5` is rejected before
  reading: `cannot apply '>' to string and int`. A column without a forced type can hold any type,
  so its operations can only be checked per record.
- **A filter must be able to give true or false.** `latency_ms * 2` as a filter is rejected:
  `a condition must give true or false, but this expression gives null or int or double`.

## Errors while evaluating

These depend on the values of one record. That record is reported and skipped, or the run stops,
depending on the error policy (FR-8). Each message ends with the part of the expression that
failed.

| Example | Error |
|---------|-------|
| `total / count` with `count` = 0 | division by zero in 'total / count' |
| `a * b` beyond 64 bits | integer overflow in 'a * b' |
| `x * 1e300` beyond `double` | result out of range in 'x * 1e300' |
| `code == 200` with `code` = `abc` | cannot apply '==' to string and int in 'code == 200' |
| `active && x` with `active` = 5 | '&&' needs true, false or null, but got int in 'active && x' |
| `flag` as a filter with `flag` = `yes` | a condition must give true or false, but gave string |

A result is never infinite or NaN, so derived values can always be written back as text.

## Syntax errors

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
