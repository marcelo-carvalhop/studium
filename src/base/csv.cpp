#include "base/csv.hpp"
#include "base/error.hpp"
#include "base/text.hpp"
namespace studium::csv {
Rows parse(std::string_view raw) {
    Rows rows;
    std::vector<std::string> row;
    std::string field;
    bool quote = false, closed = false;
    if (raw.starts_with("\xef\xbb\xbf")) raw.remove_prefix(3);
    char delim = ',';  // Detect semicolon or tab only in the header (outside quotes).
    {
        bool q = false;
        int comma = 0, semi = 0, tab = 0;
        for (char c : raw) {
            if (c == '"') q = !q;
            if (!q) {
                if (c == '\n' || c == '\r') break;
                if (c == ',') ++comma;
                if (c == ';') ++semi;
                if (c == '\t') ++tab;
            }
        }
        if (semi > comma && semi >= tab)
            delim = ';';
        else if (tab > comma)
            delim = '\t';
    }
    auto push_field = [&] {
        if (row.size() >= 128) throw Error("CSV: limite de colunas excedido.");
        row.push_back(std::move(field));
        field.clear();
        closed = false;
    };
    auto push_row = [&] {
        push_field();
        if (rows.size() >= 20000) throw Error("CSV: limite de linhas excedido.");
        rows.push_back(std::move(row));
        row.clear();
    };
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (quote) {
            if (c == '"') {
                if (i + 1 < raw.size() && raw[i + 1] == '"') {
                    field += '"';
                    ++i;
                } else {
                    quote = false;
                    closed = true;
                }
            } else
                field += c;
            continue;
        }
        if (c == delim) {
            push_field();
            continue;
        }
        if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < raw.size() && raw[i + 1] == '\n') ++i;
            push_row();
            continue;
        }
        if (closed) throw Error("CSV: caracteres após campo entre aspas.");
        if (c == '"') {
            if (!field.empty()) throw Error("CSV: aspas inesperadas.");
            quote = true;
        } else
            field += c;
    }
    if (quote) throw Error("CSV: aspas sem fechamento.");
    if (!row.empty() || !field.empty() || closed) push_row();
    if (!rows.empty())
        for (auto& r : rows)
            if (r.size() != rows.front().size()) throw Error("CSV: quantidade de colunas inconsistente.");
    return rows;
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
