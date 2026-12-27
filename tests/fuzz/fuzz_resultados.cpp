// The results of an experiment (INV-008): whatever a script writes, the reader either refuses it with an Error that
// names the file, or every metric it gives keeps the rules of docs/requisitos/SCIENTIA.md. Both resultados.json and
// estatisticas.csv come from the same bytes.
#include <cmath>
#include <string>

#include "core/resultados.hpp"
#include "fuzz.hpp"

namespace {

void keeps_the_rules(const studium::resultados::Results& r) {
    for (const auto& m : r.metrics) {
        fuzz::require(!m.name.empty(), "métrica com nome");
        for (const auto& v : {m.mean, m.deviation, m.median, m.iqr, m.pvalue})
            fuzz::require(!v || std::isfinite(*v), "só números finitos");
        fuzz::require(!m.pvalue || (*m.pvalue >= 0 && *m.pvalue <= 1), "p-valor entre 0 e 1");
        fuzz::require(!m.pvalue || !m.method.empty() || m.p_without_method, "p-valor sem método é marcado");
        fuzz::require(!m.p_without_method || r.version == 0, "p-valor sem método só no formato antigo");
        fuzz::require(!m.deviation || *m.deviation >= 0, "desvio padrão não negativo");
        fuzz::require(!m.iqr || *m.iqr >= 0, "IQR não negativo");
        fuzz::require(!m.n || *m.n >= 0, "n não negativo");
        fuzz::require(!m.n || *m.n != 1 || !m.deviation, "sem desvio padrão com n = 1");
        for (const double d : m.distribution) {
            fuzz::require(std::isfinite(d), "distribuição finita");
            fuzz::require(d >= m.distribution_min && d <= m.distribution_max, "mínimo e máximo de todos os valores");
        }
        fuzz::require(m.distribution.size() <= m.distribution_count, "a contagem inclui os valores não guardados");
    }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    const std::string_view in = fuzz::bytes(data, size);
    try {
        keeps_the_rules(resultados::parse_json(in));
    } catch (const Error& e) {
        fuzz::require(std::string(e.what()).starts_with("resultados.json"), "o erro diz o arquivo");
    }
    try {
        keeps_the_rules(resultados::parse_csv(in));
    } catch (const Error& e) {
        fuzz::require(std::string(e.what()).starts_with("estatisticas.csv"), "o erro diz o arquivo");
    }
    // The shown form of any finite number is printable and has no decimal point.
    if (size >= sizeof(double)) {
        double d;
        __builtin_memcpy(&d, data, sizeof d);
        if (std::isfinite(d)) fuzz::require(resultados::shown(d).find('.') == std::string::npos, "vírgula decimal");
    }
    return 0;
}
