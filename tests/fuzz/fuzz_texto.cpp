// The text functions that every screen uses on whatever a file holds: UTF-8, widths, wrapping, names.
#include <algorithm>
#include <string>

#include "base/text.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    if (size < 1) return 0;
    const int columns = 1 + data[0] % 120;
    const std::string_view s = fuzz::bytes(data + 1, size - 1);
    std::size_t i = 0, steps = 0;
    while (i < s.size()) {
        const std::size_t before = i;
        (void)text::decode(s, i);
        fuzz::require(i > before && i <= s.size(), "decode avança dentro do texto");
        ++steps;
    }
    fuzz::require(steps <= s.size(), "um passo por byte, no máximo");
    fuzz::require(text::width(text::clip(s, columns)) <= columns, "clip cabe");
    fuzz::require(text::width(text::pad(s, columns)) == columns, "pad preenche");
    fuzz::require(text::width(text::pad_left(s, columns)) == columns, "pad_left preenche");
    fuzz::require(text::width(text::fit(s, columns)) <= columns, "fit cabe");
    for (const std::string& line : text::wrap(s, columns))
        fuzz::require(text::width(line) <= std::max(columns, 2), "wrap cabe");
    for (const char c : text::slug(s))
        fuzz::require((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-', "slug só tem a-z, 0-9 e -");
    // What reaches the terminal from outside (the errors of other programs, names of files) carries no escape,
    // no C1 control and no bidirectional override; lines and tabs stay.
    const std::string shown = text::printable(s);
    for (std::size_t k = 0; k < shown.size();) {
        const char32_t c = text::decode(shown, k);
        fuzz::require(!((c < 0x20 && c != '\n' && c != '\t') || (c >= 0x7F && c < 0xA0) ||
                        (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069)),
                      "printable sem controles");
    }
    (void)text::fold(s);
    (void)text::plain(s);
    (void)text::upper(s);
    (void)text::trim(s);
    (void)text::lines(s);
    (void)text::words(s);
    (void)text::split(s, ';');
    const std::string_view a = s.substr(0, std::min<std::size_t>(s.size() / 2, 200));
    const std::string_view b = s.substr(s.size() / 2, 200);
    fuzz::require(text::distance(a, a) == 0, "distância de si mesmo");
    (void)text::distance(a, b);
    (void)text::fuzzy(a, b);
    return 0;
}
