#include <dataflow/core/inference.hpp>
#include <dataflow/io/csv.hpp>

#include <string>
#include <utility>

namespace dataflow
{

void validate(const CsvOptions& options)
{
    if (options.delimiter == '"' || options.delimiter == '\r' || options.delimiter == '\n')
    {
        throw std::invalid_argument("the CSV delimiter cannot be a quote, a carriage return or a line feed");
    }
}

CsvField& CsvRow::append()
{
    if (count_ == fields_.size())
    {
        fields_.emplace_back();
    }
    CsvField& field = fields_[count_++];
    field.text.clear(); // keeps the capacity
    field.quoted = false;
    return field;
}

CsvReader::CsvReader(std::string_view text, CsvOptions options, std::uint64_t first_line)
    : text_(text), delimiter_(options.delimiter), line_(first_line)
{
    validate(options);
}

std::uint64_t CsvReader::column() const noexcept
{
    return static_cast<std::uint64_t>(pos_ - line_start_) + 1;
}

bool CsvReader::at_line_end() const noexcept
{
    return text_[pos_] == '\n' || (text_[pos_] == '\r' && pos_ + 1 < text_.size() && text_[pos_ + 1] == '\n');
}

void CsvReader::consume_line_end() noexcept
{
    pos_ += text_[pos_] == '\r' ? std::size_t{2} : std::size_t{1};
    ++line_;
    line_start_ = pos_;
}

Error CsvReader::fail(std::string message)
{
    Error error{.message = std::move(message), .line = line_, .column = column()};

    // Resynchronize at the next line, so that a reader skipping bad records can go on.
    const auto newline = text_.find('\n', pos_);
    if (newline == std::string_view::npos)
    {
        pos_ = text_.size();
    }
    else
    {
        pos_ = newline;
        consume_line_end();
    }
    return error;
}

Result<bool> CsvReader::next(CsvRow& row)
{
    row.count_ = 0;

    // Blank lines carry no record.
    while (pos_ < text_.size() && at_line_end())
    {
        consume_line_end();
    }
    if (pos_ >= text_.size())
    {
        return false;
    }
    row.line_ = line_;

    for (;;)
    {
        CsvField& field = row.append();

        if (pos_ < text_.size() && text_[pos_] == '"')
        {
            // Quoted field: everything up to the closing quote, "" standing for one quote.
            field.quoted = true;
            const std::uint64_t start_line = line_;
            const std::uint64_t start_column = column();
            ++pos_;
            for (;;)
            {
                if (pos_ >= text_.size())
                {
                    pos_ = text_.size();
                    return Error{.message = "unterminated quoted field", .line = start_line, .column = start_column};
                }
                const char c = text_[pos_];
                if (c == '"')
                {
                    if (pos_ + 1 < text_.size() && text_[pos_ + 1] == '"')
                    {
                        field.text += '"';
                        pos_ += 2;
                        continue;
                    }
                    ++pos_;
                    break;
                }
                if (c == '\n')
                {
                    ++line_;
                    line_start_ = pos_ + 1;
                }
                field.text += c;
                ++pos_;
            }

            if (pos_ >= text_.size())
            {
                return true;
            }
            if (text_[pos_] == delimiter_)
            {
                ++pos_;
                continue;
            }
            if (at_line_end())
            {
                consume_line_end();
                return true;
            }
            return fail("expected a delimiter or the end of the line after a closing quote");
        }

        // Unquoted field: up to the next delimiter or line end.
        const std::size_t start = pos_;
        while (pos_ < text_.size() && text_[pos_] != delimiter_ && text_[pos_] != '\n')
        {
            if (text_[pos_] == '"')
            {
                return fail("quote inside an unquoted field (quote the whole field and double the quote)");
            }
            if (text_[pos_] == '\r')
            {
                if (pos_ + 1 < text_.size() && text_[pos_ + 1] == '\n')
                {
                    break;
                }
                return fail("carriage return without a line feed");
            }
            ++pos_;
        }
        field.text.assign(text_.substr(start, pos_ - start));

        if (pos_ >= text_.size())
        {
            return true;
        }
        if (text_[pos_] == delimiter_)
        {
            ++pos_;
            continue;
        }
        consume_line_end();
        return true;
    }
}

std::string_view strip_utf8_bom(std::string_view text) noexcept
{
    constexpr std::string_view bom = "\xEF\xBB\xBF";
    return text.starts_with(bom) ? text.substr(bom.size()) : text;
}

Schema read_csv_header(CsvReader& reader)
{
    CsvRow row;
    const auto result = reader.next(row);
    if (!result)
    {
        const auto& error = result.error();
        throw CsvError("malformed header at line " + std::to_string(error.line) + ", column " +
                       std::to_string(error.column) + ": " + error.message);
    }
    if (!result.value())
    {
        throw CsvError("the input is empty: expected a header row");
    }

    std::vector<std::string> names;
    names.reserve(row.size());
    for (std::size_t i = 0; i < row.size(); ++i)
    {
        names.push_back(row[i].text);
    }
    return Schema::from_names(names);
}

Result<Record> to_record(const CsvRow& row, const Schema& schema)
{
    if (row.size() != schema.size())
    {
        return Error{.message = "expected " + std::to_string(schema.size()) + " fields, found " +
                                std::to_string(row.size()),
                     .line = row.line(),
                     .column = 0};
    }

    Record record;
    record.line = row.line();
    record.values.reserve(row.size());
    for (std::size_t i = 0; i < row.size(); ++i)
    {
        const CsvField& field = row[i];
        const Column& column = schema.column(i);

        // A quoted empty field is an empty string, not a missing value (docs/FORMATS.md).
        if (field.quoted && field.text.empty() && (!column.type || *column.type == ValueType::String))
        {
            record.values.push_back(Value::string({}));
            continue;
        }

        auto value = parse_field(column, field.text);
        if (!value)
        {
            return Error{.message = "field " + std::to_string(i + 1) + " ('" + column.name +
                                    "'): " + value.error().message,
                         .line = row.line(),
                         .column = 0};
        }
        record.values.push_back(std::move(value).value());
    }
    return record;
}

} // namespace dataflow
