# DataFlow — Input and Output Formats

## CSV

DataFlow reads and writes CSV as defined by [RFC 4180](https://www.rfc-editor.org/rfc/rfc4180),
and is strict about it: a malformed record is reported with its line and column instead of being
guessed at. With `--on-error skip` (FR-8) reading continues at the next line.

### Reading

| Input | Result |
|-------|--------|
| First record | The header: column names, which must be unique. An empty input is an error. |
| `a,b,c` | Three fields |
| `"a,b",c` | Two fields: `a,b` and `c` (a quoted field may contain the delimiter) |
| `"say ""hi"""` | One field: `say "hi"` (a quote inside a quoted field is doubled) |
| `"line 1`↵`line 2"` | One field containing a line break; the record spans two lines |
| `a,b,` | Three fields, the last one empty |
| `\n` or `\r\n` | Both end a record, and may be mixed in one file |
| A last record without a line break | Accepted |
| A blank line | Skipped |
| A UTF-8 byte order mark at the very start | Removed |
| `ab"c` | **Error:** a quote inside an unquoted field (quote the field and double the quote) |
| `"ab"c` | **Error:** something other than a delimiter or line break after a closing quote |
| `"abc` (to the end of the input) | **Error:** unterminated quoted field, reported where it started |
| `a\rb` | **Error:** a carriage return that is not followed by a line feed, outside quotes |
| A record with more or fewer fields than the header | **Error** for that record |

Field text is never trimmed. Each field then becomes a value by the rules in
[DATA_MODEL.md](DATA_MODEL.md), with one addition that only CSV needs: an **unquoted** empty field
is `null`, while a **quoted** empty field `""` is an empty string (or `null` if the column is forced
to a non-string type). Quoting does not otherwise change inference: `"42"` is the integer 42.

The delimiter is `,` by default and can be any single character except `"`, `\r` and `\n`
(for example `;` or a tab).

### Writing

- Fields are quoted only when they need it: when they contain the delimiter, a quote, `\r` or `\n`.
  Quotes inside are doubled.
- `null` is written as an empty field, and an empty string as `""`, so the difference survives a
  round trip.
- Records end with `\n` by default, or `\r\n` if chosen.
- One known limit of CSV: in a file with a **single column**, a `null` is an empty line, and
  blank lines are skipped when reading, so that record does not come back. Use JSON Lines for
  single-column data with nulls.
- Values are written with `to_text` (DATA_MODEL.md). CSV has no types, so a string that looks like
  a number (`"42"`) is read back as a number; use a forced `string` column to keep it text.
