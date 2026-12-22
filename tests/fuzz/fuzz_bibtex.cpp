// BibTeX of a project (any text editor writes it) and CSV of experiments.
#include <string>

#include "base/csv.hpp"
#include "core/workspace.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    const std::string_view in = fuzz::bytes(data, size);
    try {
        for (const Reference& r : parse_bibtex(in)) fuzz::require(r.key.size() <= in.size(), "chave dentro do texto");
        (void)csv::parse(in);
    } catch (const Error&) {}
    return 0;
}
