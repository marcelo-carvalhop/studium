#include "base/csv.hpp"

#include "base/error.hpp"
#include "base/text.hpp"

namespace studium::csv {

namespace {

constexpr std::string_view kBom = "\xef\xbb\xbf";

std::string at(size_t line) { return "CSV, linha " + std::to_string(line) + ": "; }

bool digit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

char separator_of(std::string_view raw) {
    if (raw.starts_with(kBom)) raw.remove_prefix(kBom.size());
    bool quoted = false;
    int comma = 0, semicolon = 0, tab = 0;
    for (const char c : raw) {
        if (c == '"') quoted = !quoted;
        if (quoted) continue;
        if (c == '\n' || c == '\r') break;
        comma += c == ',';
        semicolon += c == ';';
        tab += c == '\t';
    }
    if (semicolon > comma && semicolon >= tab) return ';';
    if (tab > comma) return '\t';
    return ',';
}

Rows parse(std::string_view raw, const Reading& how) {
    if (raw.starts_with(kBom)) raw.remove_prefix(kBom.size());
    const char separator = how.separator ? how.separator : separator_of(raw);
    Rows rows;
    std::vector<std::string> row;
    std::string field;
    bool quoted = false, closed = false;
    size_t line = 1, record = 1, opened = 1;  // the line now, where the record began, where the quote opened
    const auto end_field = [&] {
        if (row.size() >= how.max_columns)
            throw Error(at(record) + "mais de " + std::to_string(how.max_columns) + " colunas.");
        row.push_back(std::move(field));
        field.clear();
        closed = false;
    };
    const auto end_record = [&] {
        // A line with nothing on it is no record: the blank line at the end of a file, or between records.
        if (row.empty() && field.empty() && !closed) return;
        end_field();
        if (!rows.empty() && row.size() != rows.front().size())
            throw Error(at(record) + std::to_string(row.size()) + (row.size() == 1 ? " coluna" : " colunas") +
                        ", e a primeira linha tem " + std::to_string(rows.front().size()) + ".");
        if (rows.size() >= how.max_rows)
            throw Error("CSV: mais de " + std::to_string(how.max_rows) + " registros; o arquivo não foi lido.");
        rows.push_back(std::move(row));
        row.clear();
    };
    for (size_t i = 0; i < raw.size(); ++i) {
        const char c = raw[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < raw.size() && raw[i + 1] == '"') {
                    field += '"';
                    ++i;
                } else {
                    quoted = false;
                    closed = true;
                }
            } else {
                line += c == '\n';
                field += c;
            }
            continue;
        }
        if (c == separator) {
            end_field();
            continue;
        }
        if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < raw.size() && raw[i + 1] == '\n') ++i;
            end_record();
            record = ++line;
            continue;
        }
        if (closed) throw Error(at(line) + "texto depois das aspas que fecham um campo.");
        if (c == '"') {
            if (!field.empty()) throw Error(at(line) + "aspas no meio de um campo que não começa com elas.");
            quoted = true;
            opened = line;
        } else {
            field += c;
        }
    }
    if (quoted) throw Error(at(opened) + "aspas abertas e nunca fechadas.");
    end_record();
    return rows;
}

bool number(std::string_view f) {
    size_t i = 0, digits = 0;
    if (i < f.size() && (f[i] == '+' || f[i] == '-')) ++i;
    bool point = false;
    for (; i < f.size(); ++i) {
        if (digit(f[i]))
            ++digits;
        else if ((f[i] == '.' || f[i] == ',') && !point)
            point = true;
        else
            break;
    }
    if (!digits) return false;
    if (i < f.size() && (f[i] == 'e' || f[i] == 'E')) {
        ++i;
        if (i < f.size() && (f[i] == '+' || f[i] == '-')) ++i;
        size_t exponent = 0;
        for (; i < f.size() && digit(f[i]); ++i) ++exponent;
        if (!exponent) return false;
    }
    return i == f.size();
}

bool formula_like(std::string_view f) {
    if (f.empty()) return false;
    const char c = f.front();
    return (c == '=' || c == '+' || c == '-' || c == '@' || c == '\t' || c == '\r') && !number(f);
}

Written write(const Rows& rows, const Writing& how) {
    Written out;
    if (how.spreadsheet) out.text += kBom;
    const std::string end = how.crlf ? "\r\n" : "\n";
    for (const auto& row : rows) {
        for (size_t k = 0; k < row.size(); ++k) {
            std::string field = row[k];
            if (formula_like(field)) {
                if (how.spreadsheet) {
                    field.insert(field.begin(), '\'');
                    ++out.neutralized;
                }
                ++out.risky;
            }
            // Quoted when it must be, and when it holds any separator a reader could guess (so that the header shows
            // only the one in use); and the empty field of a one-column record, which would be a blank line.
            // A field that starts with a BOM is quoted too, or the reader would take it for the file's own.
            const bool quote = field.find_first_of(",;\t\"\r\n") != std::string::npos ||
                               (field.empty() && row.size() == 1) || field.find(how.separator) != std::string::npos ||
                               text::starts_with(field, kBom);
            if (k) out.text += how.separator;
            if (!quote) {
                out.text += field;
                continue;
            }
            out.text += '"';
            for (const char c : field) out.text += c == '"' ? std::string("\"\"") : std::string(1, c);
            out.text += '"';
        }
        out.text += end;
    }
    return out;
}

std::string org(const Rows& rows) {
    std::string out;
    for (size_t i = 0; i < rows.size(); ++i) {
        out += "|";
        for (auto& x : rows[i]) {
            std::string s;
            for (char c : x) {
                if (c == '|')
                    s += "\\vert{}";
                else if (c == '\n' || c == '\r' || c == '\t')
                    s += ' ';
                else
                    s += c;
            }
            out += " " + text::printable(s) + " |";
        }
        out += '\n';
        if (i == 0 && rows.size() > 1) {
            out += "|";
            for (size_t j = 0; j < rows[0].size(); ++j) out += (j ? "+---" : "---");
            out += "|\n";
        }
    }
    return out;
}

}  // namespace studium::csv
