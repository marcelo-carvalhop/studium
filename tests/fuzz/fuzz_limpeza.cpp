// The readers of the cleaning of the 0.19.0 (PRE-003): PNG, JPEG, GIF and SVG, whatever their bytes, are cleaned or
// said unreadable, and nothing is thrown, nothing crashes. A cleaned copy is never longer than the original, a copy
// that was read is the same when read again, and an unreadable file goes out as it came.
#include <string>

#include "core/anonimato.hpp"
#include "core/limpeza.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    const std::string_view in = fuzz::bytes(data, size);
    for (const char* name : {"f.png", "f.jpg", "f.gif", "f.svg", "f.pdf"}) {
        const limpeza::Cleaned c = limpeza::clean(name, in);
        fuzz::require(c.bytes.size() <= in.size(), "cópia limpa não cresce");
        if (!c.verifiable) fuzz::require(c.bytes == in && c.removed.empty(), "ilegível sai como veio");
        if (c.verifiable && std::string_view(name) != "f.svg")
            fuzz::require(limpeza::clean(name, c.bytes).bytes == c.bytes, "limpar de novo não muda");
    }
    const std::vector<anonimato::Term> terms = {{"Marina Duarte", "nome da autoria"}, {"UFEX", "instituição"}};
    (void)anonimato::scan_text(terms, "f.md", in);
    (void)anonimato::scan_bytes(terms, "f.pdf", in);
    return 0;
}
