# DataFlow — Data Model

How DataFlow represents data in memory, and which type a piece of input text becomes.

## Values

A `Value` holds exactly one of five types:

| Type | C++ storage | Example |
|------|-------------|---------|
| `null` | `std::monostate` | an empty CSV field |
| `bool` | `bool` | `true` |
| `int` | `std::int64_t` | `-42` |
| `double` | `double` | `3.5`, `1e-3` |
| `string` | `std::string` | `GET /api/orders` |

Values are created with named factories (`Value::integer(42)`, `Value::string("abc")`), never by
implicit conversion: in C++ a string literal converts to `bool`, so an implicit constructor would
quietly turn `"abc"` into `true`.

Equality is strict about types: `int 1` and `double 1.0` are different values. Numeric comparison
across `int` and `double` belongs to the expression language (#9), where it is explicit.

## Schema, records and chunks

- A `Schema` is the ordered list of columns of an input: a name and, optionally, a **forced type**.
  Column names are unique (a duplicate is an error that stops the run) and are looked up by name in
  constant time.
- A `Record` is one row: its values in schema order and the line it started on, for error messages.
- A `Chunk` is a batch of records with a sequence number (used to restore input order after
  parallel processing, ADR-002). All chunks of one input share the same immutable schema through a
  `std::shared_ptr<const Schema>`: it is created once and read by every worker thread.

## Type inference (column without a forced type)

Every field is inferred on its own (FR-3). The rules are deliberately strict, so that text is never
silently changed:

| Input text | Becomes | Why |
|------------|---------|-----|
| *(empty)* | `null` | A missing value |
| `true`, `false` (any letter case) | `bool` | |
| `42`, `-7`, `+3`, `0` | `int` | Optional sign, digits only |
| `007`, `-01` | `string` | A leading zero usually marks a code (zip code, id): converting would lose it |
| `9223372036854775808` (beyond 64 bits) | `double` | Still a number; precision beyond about 15 digits is lost |
| `3.5`, `-0.25`, `.5`, `5.`, `1e-3`, `2E+10` | `double` | Decimal or scientific notation |
| `00.5` | `string` | Same leading-zero rule as for integers |
| `1e999` (beyond `double`) | `string` | Not representable |
| `inf`, `nan`, `0x1F`, `1_000`, `1,5` | `string` | Not plain decimal numbers |
| ` 42`, `42 ` | `string` | Spaces are part of the field (RFC 4180); nothing is trimmed |
| `null`, `NULL`, `N/A` | `string` | Only an empty field is missing; words are data |
| anything else | `string` | |

## Forced types (column with a forced type)

When a column's type is forced, every field must convert to it, or the field is an error for that
record (handled by the error policy, FR-8):

| Forced type | Accepts | Rejects |
|-------------|---------|---------|
| `int` | integers, leading zeros allowed (`007` becomes 7) | decimals, beyond 64 bits, words |
| `double` | integers and decimals, leading zeros allowed | `inf`, `nan`, beyond `double`, words |
| `bool` | `true`, `false` in any letter case | everything else, including `0`, `1`, `yes` |
| `string` | everything, unchanged | nothing |

An empty field is `null` whatever the forced type.

## Writing values back as text

`to_text` produces text that infers back to the same value: `null` becomes an empty field, and a
`double` with no fractional part keeps a `.0` (`3.0`, not `3`, which would come back as an `int`).
Doubles use the shortest form that reads back exactly (`std::to_chars`).

The one exception is a non-finite double, which input never produces but arithmetic could:
it is written as `nan`, `inf` or `-inf`, which reads back as a string.
