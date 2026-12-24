#include "core/resultados.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>

#include "base/csv.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/text.hpp"

namespace studium::resultados {
namespace {

constexpr size_t kMetrics = 500;       // metrics in one file
constexpr size_t kDistribution = 128;  // values of a distribution kept for the screen
constexpr uintmax_t kFileLimit = 16 * 1024 * 1024;

// Where in the file a value is, for the message.
struct Place {
    std::string_view file;
    std::string where;  // "metricas[2]" or "linha 3"
    [[noreturn]] void fail(std::string_view field, const std::string& why) const {
        throw Error(std::string(file) + ", " + where + (field.empty() ? "" : "." + std::string(field)) + ": " + why);
    }
};

std::optional<double> parse_number(std::string_view written) {
    const std::string trimmed = text::trim(written);
    std::string_view s = trimmed;
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    double d = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), d);
    if (s.empty() || r.ec != std::errc{} || r.ptr != s.data() + s.size()) return std::nullopt;
    return d;
}

// A value of the file: nothing (null, absent or an empty cell), a finite number, or a refusal that says why.
std::optional<double> value_of(const Place& at, std::string_view field, std::string_view raw, bool number_kind,
                               bool legacy) {
    if (text::trim(raw).empty()) return std::nullopt;
    const std::optional<double> d = parse_number(raw);
    if (!d) {
        std::string dotted = text::trim(raw);
        std::replace(dotted.begin(), dotted.end(), ',', '.');
        if (dotted != text::trim(raw) && parse_number(dotted))
            at.fail(field, "“" + text::printable(raw) + "” usa vírgula; nos arquivos de resultado o decimal é ponto.");
        at.fail(field, "“" + text::clip(text::printable(raw), 40) + "” não é um número.");
    }
    if (!std::isfinite(*d))
        at.fail(field, "valor não finito (" + text::printable(raw) + "): deixe vazio, ou null, o que não se calculou.");
    if (!number_kind && !legacy) at.fail(field, "escreva o número sem aspas.");
    return d;
}

std::string decimal(double v) { return shown(v, 6); }

// The rules every metric follows, whatever file it came from.
void check(const Place& at, Metric& m, bool legacy, std::vector<std::string>& notes) {
    if (m.name.empty()) at.fail("metrica", "falta o nome da métrica.");
    if (text::width(m.name) > 120) at.fail("metrica", "nome com mais de 120 caracteres.");
    if (text::width(m.unit) > 40) at.fail("unidade", "unidade com mais de 40 caracteres.");
    if (m.n && *m.n < 0) at.fail("n", "o número de observações não pode ser negativo.");
    if (m.missing && *m.missing < 0) at.fail("faltantes", "o número de faltantes não pode ser negativo.");
    if (m.n && *m.n == 0)
        for (auto [field, v] :
             {std::pair{"media", &m.mean}, {"desvio_padrao", &m.deviation}, {"mediana", &m.median}, {"iqr", &m.iqr}})
            if (*v) at.fail(field, "n = 0: sem observações, não há o que resumir; deixe vazio.");
    if (m.n && *m.n == 1 && m.deviation)
        at.fail("desvio_padrao", "com n = 1 o desvio padrão amostral não é definido; deixe vazio.");
    if (m.deviation && *m.deviation < 0) at.fail("desvio_padrao", decimal(*m.deviation) + " é negativo.");
    if (m.iqr && *m.iqr < 0) at.fail("iqr", decimal(*m.iqr) + " é negativo.");
    if (m.pvalue && (*m.pvalue < 0 || *m.pvalue > 1)) at.fail("p_valor", decimal(*m.pvalue) + " está fora de 0 a 1.");
    if (m.pvalue && m.method.empty()) {
        if (!legacy) at.fail("p_valor", "um p-valor precisa do teste que o produziu, em metodo.");
        m.p_without_method = true;
        notes.push_back(m.name + ": p-valor sem o teste que o produziu; não é mostrado.");
    }
    if (text::width(m.method) > 120) at.fail("metodo", "nome do método com mais de 120 caracteres.");
}

Metric metric_of(const Json& v, const Place& at, bool legacy, std::vector<std::string>& notes) {
    if (!v.is_object()) at.fail("", "cada métrica é um objeto JSON.");
    Metric m;
    const auto text_field = [&](std::string_view key) -> std::string {
        const Json* x = v.find(key);
        if (!x || x->kind() == Json::Kind::Null) return std::string();
        if (x->kind() == Json::Kind::String) return text::trim(text::printable(x->text()));
        if (legacy && x->kind() == Json::Kind::Number) return x->text();
        at.fail(key, "escreva um texto.");
    };
    const auto number_field = [&](std::string_view key) -> std::optional<double> {
        const Json* x = v.find(key);
        if (!x || x->kind() == Json::Kind::Null) return std::nullopt;
        if (x->kind() != Json::Kind::Number && x->kind() != Json::Kind::String) at.fail(key, "escreva um número.");
        return value_of(at, key, x->text(), x->kind() == Json::Kind::Number, legacy);
    };
    const auto count_field = [&](std::string_view key) -> std::optional<long long> {
        const std::optional<double> d = number_field(key);
        if (!d) return std::nullopt;
        if (*d != std::floor(*d) || std::fabs(*d) > 1e15) at.fail(key, decimal(*d) + " não é um número inteiro.");
        return static_cast<long long>(*d);
    };
    m.name = text_field("metrica");
    m.unit = text_field("unidade");
    m.method = text_field("metodo");
    m.n = count_field("n");
    m.missing = count_field("faltantes");
    m.mean = number_field("media");
    m.deviation = number_field("desvio_padrao");
    m.median = number_field("mediana");
    m.iqr = number_field("iqr");
    m.pvalue = number_field("p_valor");
    if (const Json* d = v.find("distribuicao"); d && d->kind() != Json::Kind::Null) {
        if (d->kind() != Json::Kind::Array) at.fail("distribuicao", "escreva uma lista de números.");
        size_t i = 0;
        for (const Json& x : d->items()) {
            const Place item{at.file, at.where + ".distribuicao[" + std::to_string(i++) + "]"};
            if (x.kind() != Json::Kind::Number) {
                if (legacy) continue;  // older files: what is not a number was always left out
                item.fail("", "escreva um número.");
            }
            const std::optional<double> n = parse_number(x.text());
            if (!n || !std::isfinite(*n)) {
                if (legacy) continue;
                item.fail("", "valor não finito.");
            }
            if (m.distribution.size() < kDistribution) m.distribution.push_back(*n);
            m.distribution_min = m.distribution_count ? std::min(m.distribution_min, *n) : *n;
            m.distribution_max = m.distribution_count ? std::max(m.distribution_max, *n) : *n;
            ++m.distribution_count;
        }
    }
    check(at, m, legacy, notes);
    return m;
}

}  // namespace

Results parse_json(std::string_view bytes, std::string_view file) {
    Results out;
    out.file = std::string(file);
    Json j;
    try {
        j = Json::parse_strict(bytes);
    } catch (const Error& e) {
        throw Error(std::string(file) + ": não é JSON válido (" + e.what() +
                    "). NaN e Infinity não são JSON: escreva null.");
    }
    const Json* list = nullptr;
    if (j.is_object()) {
        const std::string format = j.str("formato");
        if (!format.empty()) {
            if (format != "studium-resultados")
                throw Error(std::string(file) + ": formato “" + text::printable(format) +
                            "” não é studium-resultados.");
            const long long version = j.num("versao_formato", 0);
            if (version < 1) throw Error(std::string(file) + ": versao_formato ausente ou inválida.");
            if (version > kFormat)
                throw Error(std::string(file) + ": versão " + std::to_string(version) +
                            " do formato, de um Studium mais novo; esta versão lê até a " + std::to_string(kFormat) +
                            ".");
            out.version = static_cast<int>(version);
        }
        list = j.find("metricas");
        if (!list && out.version == 0) {  // older files: one metric, as an object
            out.metrics.push_back(metric_of(j, {file, "metrica"}, true, out.notes));
            return out;
        }
        if (!list) throw Error(std::string(file) + ": falta a lista metricas.");
    } else if (j.kind() == Json::Kind::Array && out.version == 0)
        list = &j;
    else
        throw Error(std::string(file) + ": esperava um objeto com a lista metricas.");
    if (list->kind() != Json::Kind::Array) throw Error(std::string(file) + ": metricas deve ser uma lista.");
    const bool legacy = out.version == 0;
    if (list->items().size() > kMetrics) {
        if (!legacy)
            throw Error(std::string(file) + ": " + std::to_string(list->items().size()) + " métricas; o limite é " +
                        std::to_string(kMetrics) + ".");
        out.notes.push_back("Só as primeiras " + std::to_string(kMetrics) + " métricas foram lidas.");
    }
    std::map<std::string, size_t> names;
    for (size_t i = 0; i < list->items().size() && i < kMetrics; ++i) {
        const Place at{file, "metricas[" + std::to_string(i) + "]"};
        Metric m = metric_of(list->items()[i], at, legacy, out.notes);
        if (!legacy && !names.emplace(m.name, i).second)
            at.fail("metrica", "“" + m.name + "” repete metricas[" + std::to_string(names[m.name]) + "].");
        out.metrics.push_back(std::move(m));
    }
    return out;
}

Results parse_csv(std::string_view bytes, std::string_view file) {
    Results out;
    out.file = std::string(file);
    csv::Rows rows;
    try {
        rows = csv::parse(bytes);
    } catch (const Error& e) {
        throw Error(std::string(file) + ": " + e.what());
    }
    if (rows.empty()) return out;
    std::map<std::string, size_t> column;
    for (size_t c = 0; c < rows[0].size(); ++c) {
        std::string name = text::plain(text::trim(rows[0][c]));
        if (c == 0 && text::starts_with(name, "\xEF\xBB\xBF")) name = name.substr(3);
        column.emplace(name, c);
    }
    if (!column.count("metrica")) throw Error(std::string(file) + ", linha 1: falta a coluna metrica.");
    if (rows.size() - 1 > kMetrics)
        throw Error(std::string(file) + ": " + std::to_string(rows.size() - 1) + " métricas; o limite é " +
                    std::to_string(kMetrics) + ".");
    // A CSV has no "formato": a column metodo or n says it was written for this version.
    const bool legacy = !column.count("metodo") && !column.count("n");
    out.version = legacy ? 0 : kFormat;
    for (size_t i = 1; i < rows.size(); ++i) {
        const Place at{file, "linha " + std::to_string(i + 1)};
        const auto cell = [&](std::string_view key) -> std::string {
            const auto it = column.find(std::string(key));
            return it == column.end() ? std::string() : rows[i][it->second];
        };
        const auto number_cell = [&](std::string_view key) { return value_of(at, key, cell(key), true, legacy); };
        const auto count_cell = [&](std::string_view key) -> std::optional<long long> {
            const std::optional<double> d = number_cell(key);
            if (!d) return std::nullopt;
            if (*d != std::floor(*d) || std::fabs(*d) > 1e15) at.fail(key, decimal(*d) + " não é um número inteiro.");
            return static_cast<long long>(*d);
        };
        Metric m;
        m.name = text::trim(text::printable(cell("metrica")));
        m.unit = text::trim(text::printable(cell("unidade")));
        m.method = text::trim(text::printable(cell("metodo")));
        m.n = count_cell("n");
        m.missing = count_cell("faltantes");
        m.mean = number_cell("media");
        m.deviation = number_cell("desvio_padrao");
        m.median = number_cell("mediana");
        m.iqr = number_cell("iqr");
        m.pvalue = number_cell("p_valor");
        check(at, m, legacy, out.notes);
        out.metrics.push_back(std::move(m));
    }
    return out;
}

Results read(const std::string& folder) {
    for (const char* name : {"resultados.json", "estatisticas.csv"}) {
        const files::Loaded l = files::load(files::join(folder, name), kFileLimit);
        if (l.missing()) continue;
        if (!l.ok()) throw Error(std::string(name) + ": " + l.reason() + ".");
        return std::string(name) == "resultados.json" ? parse_json(l.bytes, name) : parse_csv(l.bytes, name);
    }
    return {};
}

Summary summarize(const std::vector<std::optional<double>>& values) {
    Summary s;
    std::vector<double> x;
    x.reserve(values.size());
    for (const std::optional<double>& v : values) {
        if (v && std::isfinite(*v))
            x.push_back(*v);
        else
            ++s.missing;
    }
    s.n = static_cast<long long>(x.size());
    if (x.empty()) return s;
    std::sort(x.begin(), x.end());
    // Two passes, each a compensated (Kahan) sum: the mean, then the squared deviations from it.
    const auto kahan = [&](auto term) {
        double sum = 0, carry = 0;
        for (double v : x) {
            const double y = term(v) - carry, t = sum + y;
            carry = (t - sum) - y;
            sum = t;
        }
        return sum;
    };
    const double n = static_cast<double>(x.size());
    const double mean = kahan([](double v) { return v; }) / n;
    s.mean = mean;
    if (x.size() >= 2) s.deviation = std::sqrt(kahan([mean](double v) { return (v - mean) * (v - mean); }) / (n - 1));
    const auto quantile = [&](double p) {
        const double h = (n - 1) * p;
        const size_t lo = static_cast<size_t>(std::floor(h));
        const size_t hi = std::min(lo + 1, x.size() - 1);
        return x[lo] + (h - static_cast<double>(lo)) * (x[hi] - x[lo]);
    };
    s.median = quantile(0.5);
    s.q1 = quantile(0.25);
    s.q3 = quantile(0.75);
    s.iqr = *s.q3 - *s.q1;
    s.min = x.front();
    s.max = x.back();
    return s;
}

std::string exact(double value) {
    char buffer[64];
    const auto r = std::to_chars(buffer, buffer + sizeof buffer, value);
    std::string out(buffer, r.ptr);
    return out;
}

std::string shown(double value, int digits) {
    if (value == 0) return "0";  // also -0
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.*g", std::clamp(digits, 1, 17), value);
    std::string out = buffer;
    for (char& c : out)
        if (c == '.') c = ',';
    return out;
}

}  // namespace studium::resultados
