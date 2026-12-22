// What people type: dates ("21/03", "amanhã", "+7d"), times ("15h"), filters of the diary and of the Bibliotheca.
#include <string>

#include "base/date.hpp"
#include "core/bibliotheca.hpp"
#include "core/diarium.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    if (size > 4096) return 0;  // a line that someone types
    const std::string_view in = fuzz::bytes(data, size);
    const Date today = Date::from(2027, 3, 22);
    try {
        if (const auto d = Date::parse(in, today))
            fuzz::require(Date::valid(d->year(), d->month(), d->day()), "data válida");
        if (const auto t = parse_time(in)) fuzz::require(*t >= 0 && *t < 24 * 60, "hora do dia");
    } catch (const Error&) {}
    try {
        (void)diarium::parse_filter(in, today);
    } catch (const Error&) {}
    try {
        (void)bib::parse_filter(in);
    } catch (const Error&) {}
    return 0;
}
