// The readers of the 0.18.0 agenda (AGE-007): an iCalendar file, a TZif zone file and a POSIX TZ rule, whatever
// their bytes, are read or refused with studium::Error; nothing else is thrown, nothing crashes.
#include <string>

#include "base/fuso.hpp"
#include "core/planejamento.hpp"
#include "fuzz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using namespace studium;
    const std::string_view in = fuzz::bytes(data, size);
    try {
        (void)planejamento::ics_read(in);
    } catch (const Error&) {}
    for (const long long at : {0LL, 1814515200LL, -2000000000LL, 4000000000LL}) {
        if (const auto off = fuso::tzif_offset(in, at))
            fuzz::require(*off > -200000 && *off < 200000, "deslocamento plausível");
        (void)fuso::posix_offset(in.substr(0, 200), at);
    }
    return 0;
}
