// CSV (ORD-012): what parses is written and read back the same, with every separator and both line ends; the
// spreadsheet mode changes only the fields that look like formulas, each by one "'" in front.
#include <string>

#include "base/csv.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    const std::string_view in = fuzz::bytes(data, size);
    csv::Rows rows;
    try {
        rows = csv::parse(in);
    } catch (const Error&) {
        return 0;
    }
    for (const char separator : {',', ';', '\t'})
        for (const bool crlf : {true, false}) {
            csv::Writing how;
            how.separator = separator;
            how.crlf = crlf;
            csv::Reading back;
            back.separator = separator;
            fuzz::require(csv::parse(csv::write(rows, how).text, back) == rows, "CSV lido de volta igual");
        }
    csv::Writing sheet;
    sheet.spreadsheet = true;
    const csv::Written s = csv::write(rows, sheet);
    const csv::Rows seen = csv::parse(s.text);
    fuzz::require(seen.size() == rows.size(), "planilha com os mesmos registros");
    int changed = 0;
    for (size_t i = 0; i < rows.size(); ++i)
        for (size_t k = 0; k < rows[i].size(); ++k) {
            const bool formula = csv::formula_like(rows[i][k]);
            fuzz::require(seen[i][k] == (formula ? "'" + rows[i][k] : rows[i][k]), "só fórmulas recebem '");
            changed += formula;
        }
    fuzz::require(changed == s.neutralized, "contagem das neutralizadas");
    return 0;
}
