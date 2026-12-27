// The results of an experiment's run, as the person's script wrote them, checked before anything is published or
// shown, and the descriptive statistics Studium computes itself. docs/modulos/INVESTIGATIO.md has the format and the
// conventions.
#pragma once
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace studium::resultados {

inline constexpr int kFormat = 1;  // "formato": "studium-resultados", "versao_formato": 1

struct Metric {
    std::string name, unit, method;
    std::optional<long long> n, missing;  // observations used, and left out
    std::optional<double> mean, deviation, median, iqr, pvalue;
    std::vector<double> distribution;                   // the first values, for the screen
    size_t distribution_count = 0;                      // all the values the file has
    double distribution_min = 0, distribution_max = 0;  // of all of them
    // A p-value of the older format, with no test named: kept in the file, never shown as a result.
    bool p_without_method = false;
};

struct Results {
    std::string file;  // resultados.json or estatisticas.csv
    int version = 0;   // 0: without "formato" (versions 0.6 to 0.16); 1: studium-resultados 1
    std::vector<Metric> metrics;
    std::vector<std::string> notes;  // what the older format let through: said, not refused
};

// Reads resultados.json, or estatisticas.csv when there is no JSON, in `folder`; empty when neither is there.
// Throws Error naming the file, the place and the reason: "resultados.json, metricas[2].p_valor: 1,3 está fora de
// 0 a 1."
Results read(const std::string& folder);
Results parse_json(std::string_view bytes, std::string_view file = "resultados.json");
Results parse_csv(std::string_view bytes, std::string_view file = "estatisticas.csv");

// Descriptive statistics with the conventions of docs/modulos/INVESTIGATIO.md: the sample standard deviation (n − 1),
// the median of the sorted values, the quartiles by linear interpolation between order statistics (the "inclusive"
// method, type 7 of R and the default of NumPy), IQR = Q3 − Q1. Missing values are counted, never used.
struct Summary {
    long long n = 0, missing = 0;
    std::optional<double> mean, deviation, median, q1, q3, iqr, min, max;
};
Summary summarize(const std::vector<std::optional<double>>& values);

// A number as a file keeps it: the shortest text that reads back as the same double, with a decimal point.
std::string exact(double value);
// A number as the screen shows it: `digits` significant digits, decimal comma (docs/DESIGN.md, 4).
std::string shown(double value, int digits = 6);

}  // namespace studium::resultados
