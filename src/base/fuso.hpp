// Time zones read from the system's own database (TZif files under /usr/share/zoneinfo), for the dates of an
// iCalendar file (AGE-007). No library and no environment change: the file is read, the transitions found, and
// the rule at its end (POSIX TZ, as "BRT3" or "CET-1CEST,M3.5.0,M10.5.0/3") used for later times.
#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace studium::fuso {

// The offset from UTC, in seconds, of the zone at an instant (seconds since 1970, UTC). nullopt when the zone is
// unknown, its name is not a plain zoneinfo name, or its file cannot be read.
std::optional<long> offset(std::string_view zone, long long utc_seconds,
                           std::string_view folder = "/usr/share/zoneinfo");

// The instant of a civil time of the zone: the earlier one when the time happens twice, the moment after the gap
// when it does not happen.
std::optional<long long> to_utc(std::string_view zone, long long local_seconds,
                                std::string_view folder = "/usr/share/zoneinfo");

// The offset at an instant from the bytes of a TZif file (exposed for the fuzzer and the tests).
std::optional<long> tzif_offset(std::string_view bytes, long long utc_seconds);

// The rule at the end of a TZif file, applied (exposed for the tests): "CET-1CEST,M3.5.0,M10.5.0/3".
std::optional<long> posix_offset(std::string_view rule, long long utc_seconds);

}  // namespace studium::fuso
