// The manifest of a copy and the origin of a project, read from a file that someone else wrote.
#include "base/json.hpp"
#include "base/text.hpp"
#include "core/assinatura.hpp"
#include "core/copia.hpp"
#include "core/credito.hpp"
#include "core/origem.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    // Public keys and base64, as a manifest, an origin or a .pub file carry them.
    const std::string_view raw = fuzz::bytes(data, size);
    for (const std::string& line : text::lines(raw))
        if (const auto pub = assinatura::parse_public(line)) {
            fuzz::require(assinatura::parse_public(pub->line())->line() == pub->line(), "chave ida e volta");
            fuzz::require(pub->fingerprint().rfind("SHA256:", 0) == 0, "impressão digital");
        }
    std::string decoded;
    if (text::from_base64(raw, decoded))
        fuzz::require(text::base64(decoded).size() <= raw.size() + 4, "base64 do tamanho certo");
    Json j;
    try {
        j = Json::parse(fuzz::bytes(data, size));
    } catch (const Error&) {
        return 0;
    }
    try {
        const copia::Manifest m = copia::Manifest::from(j);
        // A manifest that was accepted is written back the same way, and read again to the same manifest.
        const std::string once = m.json().dump();
        fuzz::require(copia::Manifest::from(Json::parse(once)).json().dump() == once, "manifesto ida e volta");
    } catch (const Error&) {}
    try {
        const origem::Origin o = origem::from_json(j);
        const std::string once = origem::to_json(o).dump();
        const origem::Origin again = origem::from_json(Json::parse(once));
        fuzz::require(origem::to_json(again).dump() == once, "origem ida e volta");
        fuzz::require(origem::compare(o, again).empty(), "a origem não diverge de si mesma");
        // The roles read from the events: each person once, each role once per person, and the statement says
        // the same after the record is written and read again.
        const std::vector<credito::Contribution> people = credito::contributions(o);
        for (size_t i = 0; i < people.size(); ++i) {
            for (size_t k = i + 1; k < people.size(); ++k)
                fuzz::require(text::plain(people[i].person) != text::plain(people[k].person), "pessoa repetida");
            for (size_t r = 1; r < people[i].roles.size(); ++r)
                fuzz::require(people[i].roles[r - 1] < people[i].roles[r], "papéis em ordem, sem repetição");
        }
        fuzz::require(credito::statement(o, false) == credito::statement(again, false), "declaração ida e volta");
        fuzz::require(credito::statement(o, true) == credito::statement(again, true), "declaration ida e volta");
    } catch (const Error&) {}
    return 0;
}
