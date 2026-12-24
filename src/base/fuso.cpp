#include "base/fuso.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "base/files.hpp"

namespace studium::fuso {

namespace {

long long days_from_civil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}
int year_of(long long seconds) {
    long long z = (seconds >= 0 ? seconds : seconds - 86399) / 86400 + 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned m = mp + (mp < 10 ? 3 : -9);
    return static_cast<int>(static_cast<long long>(yoe) + era * 400 + (m <= 2));
}

// ---- the POSIX TZ rule: std offset [dst [offset] [,start[/time],end[/time]]]
struct Cursor {
    std::string_view s;
    size_t i = 0;
    bool done() const { return i >= s.size(); }
    char peek() const { return done() ? '\0' : s[i]; }
};
bool name(Cursor& c) {
    if (c.peek() == '<') {
        while (!c.done() && c.peek() != '>') ++c.i;
        if (c.done()) return false;
        ++c.i;
        return true;
    }
    const size_t from = c.i;
    while (!c.done() && ((c.peek() >= 'A' && c.peek() <= 'Z') || (c.peek() >= 'a' && c.peek() <= 'z'))) ++c.i;
    return c.i - from >= 3;
}
std::optional<long> hms(Cursor& c, bool signed_ok) {
    int sign = 1;
    if (signed_ok && (c.peek() == '+' || c.peek() == '-')) sign = c.s[c.i++] == '-' ? -1 : 1;
    long parts[3] = {0, 0, 0};
    for (int k = 0; k < 3; ++k) {
        if (k && c.peek() != ':') break;
        if (k) ++c.i;
        if (c.peek() < '0' || c.peek() > '9') return std::nullopt;
        long n = 0;
        while (c.peek() >= '0' && c.peek() <= '9') {
            n = n * 10 + (c.s[c.i++] - '0');
            if (n > 999) return std::nullopt;  // RFC 8536 goes up to 167 hours
        }
        parts[k] = n;
    }
    return sign * (parts[0] * 3600 + parts[1] * 60 + parts[2]);
}
// A date of the rule in a year: "Mm.w.d" (the w-th weekday d of month m, 5 = last), "Jn" or "n".
std::optional<long long> rule_day(Cursor& c, int year) {
    if (c.peek() == 'M') {
        ++c.i;
        int v[3] = {0, 0, 0};
        for (int k = 0; k < 3; ++k) {
            if (k) {
                if (c.peek() != '.') return std::nullopt;
                ++c.i;
            }
            while (c.peek() >= '0' && c.peek() <= '9') {
                v[k] = v[k] * 10 + (c.s[c.i++] - '0');
                if (v[k] > 99) return std::nullopt;
            }
        }
        const int m = v[0], w = v[1], d = v[2];
        if (m < 1 || m > 12 || w < 1 || w > 5 || d < 0 || d > 6) return std::nullopt;
        const long long first = days_from_civil(year, static_cast<unsigned>(m), 1);
        const int first_dow = static_cast<int>(((first % 7) + 11) % 7);  // 1970-01-01 was a Thursday (4)
        long long day = first + (d - first_dow + 7) % 7 + 7LL * (w - 1);
        const int length = m == 2 ? ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0 ? 29 : 28)
                           : m == 4 || m == 6 || m == 9 || m == 11 ? 30
                                                                   : 31;
        while (day >= first + length) day -= 7;
        return day;
    }
    const bool julian = c.peek() == 'J';
    if (julian) ++c.i;
    int n = 0;
    if (c.peek() < '0' || c.peek() > '9') return std::nullopt;
    while (c.peek() >= '0' && c.peek() <= '9') {
        n = n * 10 + (c.s[c.i++] - '0');
        if (n > 365) return std::nullopt;
    }
    const long long jan1 = days_from_civil(year, 1, 1);
    if (!julian) return jan1 + n;
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return jan1 + n - 1 + (leap && n >= 60 ? 1 : 0);
}

std::vector<unsigned char> read_file(std::string_view zone, std::string_view folder) {
    // A plain zone name only: letters, digits, _ + - and / between parts; never "..".
    if (zone.empty() || zone.size() > 64 || zone.front() == '/' || zone.find("..") != std::string_view::npos ||
        zone.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_+-/") !=
            std::string_view::npos)
        return {};
    const files::Loaded l = files::load(std::string(folder) + "/" + std::string(zone), 512 * 1024);
    if (!l.ok()) return {};
    return {l.bytes.begin(), l.bytes.end()};
}

long long be(const unsigned char* p, int n) {
    unsigned long long v = 0;
    for (int i = 0; i < n; ++i) v = (v << 8) | p[i];
    if (n == 4) return static_cast<int32_t>(static_cast<uint32_t>(v));
    return static_cast<long long>(v);
}

std::optional<long> posix_rule(std::string_view rule, long long utc);

}  // namespace

std::optional<long> posix_offset(std::string_view rule, long long utc) {
    const auto plausible = [](std::optional<long> off) -> std::optional<long> {
        return off && *off >= -89999 && *off <= 93599 ? off : std::nullopt;
    };
    return plausible(posix_rule(rule, utc));
}

namespace {
std::optional<long> posix_rule(std::string_view rule, long long utc) {
    Cursor c{rule};
    if (!name(c)) return std::nullopt;
    const auto std_off = hms(c, true);
    if (!std_off) return std::nullopt;
    const long standard = -*std_off;  // POSIX counts west as positive
    if (c.done()) return standard;
    if (!name(c)) return std::nullopt;
    long daylight = standard + 3600;
    if (c.peek() != ',' && !c.done()) {
        const auto d = hms(c, true);
        if (!d) return std::nullopt;
        daylight = -*d;
    }
    if (c.done()) return standard;  // no dates: the zone keeps standard time
    if (c.peek() != ',') return std::nullopt;
    ++c.i;
    const int year = year_of(utc + standard);
    Cursor start = c;
    const auto start_day = rule_day(start, year);
    if (!start_day) return std::nullopt;
    long start_time = 7200;
    if (start.peek() == '/') {
        ++start.i;
        const auto t = hms(start, true);
        if (!t) return std::nullopt;
        start_time = *t;
    }
    if (start.peek() != ',') return std::nullopt;
    ++start.i;
    const auto end_day = rule_day(start, year);
    if (!end_day) return std::nullopt;
    long end_time = 7200;
    if (start.peek() == '/') {
        ++start.i;
        const auto t = hms(start, true);
        if (!t) return std::nullopt;
        end_time = *t;
    }
    // The change to daylight time happens at a local standard time; the change back, at a local daylight time.
    const long long begins = *start_day * 86400 + start_time - standard;
    const long long ends = *end_day * 86400 + end_time - daylight;
    const bool dst = begins < ends ? (utc >= begins && utc < ends) : !(utc >= ends && utc < begins);
    return dst ? daylight : standard;
}
}  // namespace

std::optional<long> offset(std::string_view zone, long long utc, std::string_view folder) {
    if (zone == "UTC" || zone == "Etc/UTC" || zone == "Z") return 0;
    const std::vector<unsigned char> f = read_file(zone, folder);
    return tzif_offset(std::string_view(reinterpret_cast<const char*>(f.data()), f.size()), utc);
}

std::optional<long> tzif_offset(std::string_view bytes, long long utc) {
    const std::vector<unsigned char> f(bytes.begin(), bytes.end());
    if (f.size() < 44 || f[0] != 'T' || f[1] != 'Z' || f[2] != 'i' || f[3] != 'f') return std::nullopt;
    // Version 1 data first, with 4-byte times; version 2 and later repeat it with 8-byte times, then the rule.
    const auto counts = [&](size_t at, long long out[6]) {
        for (int k = 0; k < 6; ++k) out[k] = be(&f[at + 20 + 4 * static_cast<size_t>(k)], 4);
    };
    long long n[6];
    // Every count is checked before it is used: a damaged file gives no offset, never a read past its end.
    const auto sane = [&] {
        return n[0] >= 0 && n[1] >= 0 && n[2] >= 0 && n[3] >= 0 && n[4] > 0 && n[5] >= 0 && n[0] <= 256 &&
               n[1] <= 256 && n[2] <= 1024 && n[3] <= 4096 && n[4] <= 256 && n[5] <= 4096;
    };
    counts(0, n);  // isutcnt, isstdcnt, leapcnt, timecnt, typecnt, charcnt
    if (!sane()) return std::nullopt;
    size_t at = 44;
    int width = 4;
    if (f[4] >= '2') {
        at += static_cast<size_t>(n[3] * 4 + n[3] + n[4] * 6 + n[5] + n[2] * 8 + n[1] + n[0]);
        if (at + 44 > f.size() || f[at] != 'T' || f[at + 1] != 'Z' || f[at + 2] != 'i' || f[at + 3] != 'f')
            return std::nullopt;
        counts(at, n);
        if (!sane()) return std::nullopt;
        at += 44;
        width = 8;
    }
    const long long timecnt = n[3], typecnt = n[4];
    if (timecnt < 0 || typecnt <= 0 || timecnt > 4096 || typecnt > 256) return std::nullopt;
    const size_t times = at, types = times + static_cast<size_t>(timecnt * width),
                 infos = types + static_cast<size_t>(timecnt);
    const size_t data_end = infos + static_cast<size_t>(typecnt * 6 + n[5] + n[2] * (width + 4) + n[1] + n[0]);
    if (data_end > f.size()) return std::nullopt;
    // RFC 8536: an offset is between -89999 and 93599 seconds; another value is a damaged file, not a zone.
    const auto info = [&](size_t type) -> std::optional<long> {
        const long off = static_cast<long>(be(&f[infos + type * 6], 4));
        if (off < -89999 || off > 93599) return std::nullopt;
        return off;
    };
    if (timecnt == 0 || utc < be(&f[times], width)) {
        // Before the first transition: the first standard type.
        for (long long t = 0; t < typecnt; ++t)
            if (!f[infos + static_cast<size_t>(t) * 6 + 4]) return info(static_cast<size_t>(t));
        return info(0);
    }
    long long last = 0;
    for (long long k = 0; k < timecnt; ++k)
        if (be(&f[times + static_cast<size_t>(k * width)], width) <= utc) last = k;
    const bool beyond = last == timecnt - 1;
    if (beyond && width == 8 && data_end + 2 < f.size() && f[data_end] == '\n') {
        const size_t close =
            std::string_view(reinterpret_cast<const char*>(f.data()), f.size()).find('\n', data_end + 1);
        if (close != std::string_view::npos && close > data_end + 1)
            if (const auto rule = posix_offset(
                    std::string_view(reinterpret_cast<const char*>(&f[data_end + 1]), close - data_end - 1), utc))
                return rule;
    }
    const size_t type = f[types + static_cast<size_t>(last)];
    if (static_cast<long long>(type) >= typecnt) return std::nullopt;
    return info(type);
}

std::optional<long long> to_utc(std::string_view zone, long long local, std::string_view folder) {
    // The offset a day before and a day after bound the answer; the earlier instant that matches wins.
    const auto a = offset(zone, local - 86400, folder), b = offset(zone, local + 86400, folder);
    if (!a || !b) return std::nullopt;
    for (const long off : {*a, *b}) {
        const long long utc = local - off;
        if (const auto check = offset(zone, utc, folder); check && *check == off) return utc;
    }
    return local - std::max(*a, *b);  // in the gap of a change of time: the moment after it
}

}  // namespace studium::fuso
