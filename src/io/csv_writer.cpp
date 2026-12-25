#include <dataflow/io/csv.hpp>

namespace dataflow
{

CsvWriter::CsvWriter(CsvOptions options) : options_(options)
{
    validate(options_);
}

void CsvWriter::write_field(std::string& out, std::string_view text, bool always_quote) const
{
    const char special[] = {options_.delimiter, '"', '\r', '\n'};
    const bool needs_quotes = always_quote || text.find_first_of(std::string_view(special, sizeof special)) !=
                                                  std::string_view::npos;
    if (!needs_quotes)
    {
        out += text;
        return;
    }

    out += '"';
    for (const char c : text)
    {
        if (c == '"')
        {
            out += '"';
        }
        out += c;
    }
    out += '"';
}

void CsvWriter::end_record(std::string& out) const
{
    out += options_.line_ending == LineEnding::CrLf ? "\r\n" : "\n";
}

void CsvWriter::write_header(std::string& out, const Schema& schema) const
{
    const auto& columns = schema.columns();
    for (std::size_t i = 0; i < columns.size(); ++i)
    {
        if (i > 0)
        {
            out += options_.delimiter;
        }
        // An empty name is quoted, so that a one-column header is not a blank line.
        write_field(out, columns[i].name, columns[i].name.empty());
    }
    end_record(out);
}

void CsvWriter::write_record(std::string& out, std::span<const Value> values) const
{
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        if (i > 0)
        {
            out += options_.delimiter;
        }
        const Value& value = values[i];
        if (const auto* text = value.get_if<std::string>())
        {
            // An empty string is written as "" so it does not read back as null.
            write_field(out, *text, text->empty());
        }
        else
        {
            write_field(out, to_text(value), false);
        }
    }
    end_record(out);
}

} // namespace dataflow
