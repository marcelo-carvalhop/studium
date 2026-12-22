// The readers of texts: Org headers, forms, the agenda in Org, citations, the parts of a diary entry.
#include <string>

#include "base/text.hpp"
#include "core/agenda.hpp"
#include "core/diarium.hpp"
#include "core/genres.hpp"
#include "core/markup.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    const std::string content(fuzz::bytes(data, size));
    try {
        const genres::Header h = genres::read_header(content);
        fuzz::require(h.body_line >= 1, "linha do corpo");
        (void)genres::genre_of(h);
        (void)genres::state_of(h);
        (void)genres::measure(content);
        const std::string titled = genres::set_keyword(content, "TITLE", "Um título");
        fuzz::require(genres::read_header(titled).title == "Um título", "título gravado e lido");
        (void)genres::abstract_findings(content, "artigo");
        (void)parse_org_entries(content, "agenda.org");
        (void)markup::cited_keys(content, false);
        (void)markup::cited_keys(content, true);
        (void)markup::manuscript_tokens(content);
        (void)markup::citation_groups(content);
        (void)markup::figure_references(content);
        (void)markup::dois_in(content);
        const int lines = static_cast<int>(text::lines(content).size());
        for (const diarium::Part& p : diarium::parts(content, "Entrada"))
            fuzz::require(p.from >= 1 && p.from <= p.to && p.to <= lines, "trecho dentro da entrada");
        (void)diarium::taken(content);
    } catch (const Error&) {}
    return 0;
}
