// CSV as RFC 4180 has it, read and written in one place for every module (ORD-012).
//
// Reading: fields separated by a comma (or by the semicolon or the tab the header uses, when no separator is
// given), quoted with '"' and the quote doubled inside; a quoted field may hold the separator, CR, LF and any
// UTF-8. LF and CRLF both end a record. The bytes of a field are kept as they are: nothing is trimmed, converted
// or normalized. Every record has the columns of the first, or the whole file is refused; an error names the line.
//
// Writing quotes a field that holds a quote, a line break or any of the three separators, so that a reader that
// guesses the separator from the header always finds the one in use. It has two modes, and only the second changes
// values:
//   - raw (the default): the exact values, quoted when they must be. A field that a spreadsheet would take for a
//     formula (it starts with =, +, -, @, a tab or a CR, and is not a number) is counted in `risky`, never changed;
//   - spreadsheet: each such field gets a "'" in front, so that the spreadsheet shows it as text; numbers, also
//     negative ones, are never touched. The fields changed are counted in `neutralized`, for the person to be told.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace studium::csv {

using Rows = std::vector<std::vector<std::string>>;

struct Reading {
    char separator = 0;  // 0: the comma, unless the header uses more semicolons or tabs
    size_t max_rows = 20000;
    size_t max_columns = 128;
};
Rows parse(std::string_view raw, const Reading& how = {});
char separator_of(std::string_view raw);  // what parse uses when none is given

struct Writing {
    char separator = ',';
    bool crlf = true;          // RFC 4180 ends records with CRLF; false for LF
    bool spreadsheet = false;  // neutralizes the fields a spreadsheet would run as formulas, with a UTF-8 BOM
};
struct Written {
    std::string text;
    int risky = 0;        // raw mode: fields a spreadsheet would take for a formula, written as they are
    int neutralized = 0;  // spreadsheet mode: fields that got a "'" in front
};
Written write(const Rows& rows, const Writing& how = {});

bool number(std::string_view field);        // "-3", "+2,5", "1.5e-3": a number, never neutralized
bool formula_like(std::string_view field);  // starts with = + - @ tab or CR, and is not a number

std::string org(const Rows& rows);  // an Org table, for the Scriptorium

}  // namespace studium::csv
