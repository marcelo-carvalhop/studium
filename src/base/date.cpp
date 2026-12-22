#include "base/date.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#include "base/text.hpp"

namespace studium {

namespace {

constexpr std::array<std::string_view, 12> kMonths = {"janeiro",  "fevereiro", "março",    "abril",
                                                      "maio",     "junho",     "julho",    "agosto",
                                                      "setembro", "outubro",   "novembro", "dezembro"};
constexpr std::array<std::string_view, 12> kMonthsShort = {"jan", "fev", "mar", "abr", "mai", "jun",
                                                           "jul", "ago", "set", "out", "nov", "dez"};
constexpr std::array<std::string_view, 7> kWeekdays = {"segunda-feira", "terça-feira", "quarta-feira", "quinta-feira",
                                                       "sexta-feira",   "sábado",      "domingo"};
constexpr std::array<std::string_view, 7> kWeekdaysShort = {"seg", "ter", "qua", "qui", "sex", "sáb", "dom"};

struct Civil {
    int y, m, d;
};

// Howard Hinnant's civil calendar algorithms.
int days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u + static_cast<unsigned>(d) - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

Civil civil_from_days(int z) {
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    const int d = static_cast<int>(doy - (153u * mp + 2u) / 5u + 1u);
    const int m = static_cast<int>(mp < 10u ? mp + 3u : mp - 9u);
    return {static_cast<int>(yoe) + era * 400 + (m <= 2), m, d};
}

bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

std::optional<int> number(std::string_view s) {
    if (s.empty() || s.size() > 6) return std::nullopt;
    int value = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + (c - '0');
    }
    return value;
}

std::optional<int> month_from_name(std::string_view word) {
    const std::string w = text::plain(word);
    if (w.size() < 3) return std::nullopt;
    for (int i = 0; i < 12; ++i) {
        if (text::starts_with(text::plain(kMonths[static_cast<size_t>(i)]), w)) return i + 1;
    }
    return std::nullopt;
}

int full_year(int y) { return y < 100 ? 2000 + y : y; }

}  // namespace

int Date::month_length(int year, int month) {
    static constexpr int length[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && leap(year) ? 29 : length[month - 1];
}

bool Date::valid(int year, int month, int day) {
    return year >= 1900 && year <= 2999 && month >= 1 && month <= 12 && day >= 1 && day <= month_length(year, month);
}

Date Date::from(int year, int month, int day) { return {days_from_civil(year, month, day)}; }
int Date::year() const { return civil_from_days(days).y; }
int Date::month() const { return civil_from_days(days).m; }
int Date::day() const { return civil_from_days(days).d; }
int Date::weekday() const { return ((days % 7) + 7 + 3) % 7; }  // 1970-01-01 was a Thursday

int Date::iso_week() const {
    const Date thursday = *this + (3 - weekday());
    return (thursday - from(thursday.year(), 1, 1)) / 7 + 1;
}

Date Date::add_months(int n) const {
    const Civil c = civil_from_days(days);
    const int total = c.y * 12 + (c.m - 1) + n;
    const int y = total >= 0 ? total / 12 : (total - 11) / 12;
    const int m = total - y * 12 + 1;
    return from(y, m, std::min(c.d, month_length(y, m)));
}

Date Date::first_of_month() const { return *this - (day() - 1); }

std::string Date::iso() const {
    const Civil c = civil_from_days(days);
    char out[16];
    std::snprintf(out, sizeof out, "%04d-%02d-%02d", c.y % 10000, c.m, c.d);
    return out;
}

std::string Date::br() const {
    const Civil c = civil_from_days(days);
    char out[16];
    std::snprintf(out, sizeof out, "%02d/%02d/%04d", c.d, c.m, c.y % 10000);
    return out;
}

std::string Date::br_short() const {
    const Civil c = civil_from_days(days);
    char out[16];
    std::snprintf(out, sizeof out, "%02d/%02d", c.d, c.m);
    return out;
}

std::string Date::text() const {
    const Civil c = civil_from_days(days);
    return std::to_string(c.d) + " " + std::string(month_short(c.m)) + " " + std::to_string(c.y);
}

std::optional<Date> Date::parse(std::string_view input, Date today) {
    std::string s = text::plain(text::trim(input));
    if (s.empty()) return std::nullopt;
    if (s == "hoje") return today;
    if (s == "amanha") return today + 1;
    if (s == "ontem") return today - 1;

    if (s[0] == '+' || s[0] == '-') {
        const int sign = s[0] == '+' ? 1 : -1;
        size_t end = 1;
        while (end < s.size() && s[end] >= '0' && s[end] <= '9') ++end;
        const auto amount = number(std::string_view(s).substr(1, end - 1));
        if (!amount || *amount > 36500) return std::nullopt;
        const std::string unit = text::trim(std::string_view(s).substr(end));
        if (unit.empty() || unit == "d" || unit == "dia" || unit == "dias") return today + sign * *amount;
        if (unit == "s" || unit == "sem" || unit == "semana" || unit == "semanas") {
            if (*amount > 5000) return std::nullopt;
            return today + sign * *amount * 7;
        }
        if (*amount > 1200) return std::nullopt;
        if (unit == "m" || unit == "mes" || unit == "meses") return today.add_months(sign * *amount);
        if (unit == "a" || unit == "ano" || unit == "anos") {
            return *amount > 100 ? std::nullopt : std::optional(today.add_months(sign * *amount * 12));
        }
        return std::nullopt;
    }

    for (int w = 0; w < 7; ++w) {
        const std::string full = text::plain(kWeekdays[static_cast<size_t>(w)]);
        const std::string head = full.substr(0, full.find('-'));
        if (s == full || s == head || s == text::plain(kWeekdaysShort[static_cast<size_t>(w)])) {
            const int ahead = ((w - today.weekday()) % 7 + 7) % 7;
            return today + (ahead == 0 ? 7 : ahead);
        }
    }

    // Tokens separated by "/", "-", "." or spaces ("de" is ignored).
    std::vector<std::string> parts;
    std::string current;
    for (const char c : s + " ") {
        if (c == '/' || c == '-' || c == '.' || c == ' ') {
            if (!current.empty() && current != "de") parts.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    if (parts.size() < 2 || parts.size() > 3) return std::nullopt;

    if (parts.size() == 3 && parts[0].size() == 4) {  // ISO
        const auto y = number(parts[0]), m = number(parts[1]), d = number(parts[2]);
        if (y && m && d && valid(*y, *m, *d)) return from(*y, *m, *d);
        return std::nullopt;
    }
    const auto d = number(parts[0]);
    const auto m = number(parts[1]) ? number(parts[1]) : month_from_name(parts[1]);
    if (!d || !m) return std::nullopt;
    if (parts.size() == 3) {
        const auto y = number(parts[2]);
        if (!y || !valid(full_year(*y), *m, *d)) return std::nullopt;
        return from(full_year(*y), *m, *d);
    }
    // Day and month only: the next occurrence.
    for (int y = today.year(); y <= today.year() + 8; ++y) {
        if (valid(y, *m, *d) && from(y, *m, *d) >= today) return from(y, *m, *d);
    }
    return std::nullopt;
}

Moment Moment::from_unix(long long seconds) {
    const std::time_t t = static_cast<std::time_t>(seconds);
    std::tm local{};
    localtime_r(&t, &local);
    return {Date::from(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday), local.tm_hour * 60 + local.tm_min};
}

Moment Moment::now() {
    if (const char* fixed = std::getenv("STUDIUM_AGORA"); fixed && *fixed) {
        const std::string_view v = fixed;
        if (const auto date = Date::parse(v.substr(0, 10), Date{0})) {
            const auto time = v.size() > 11 ? parse_time(v.substr(11, 5)) : std::nullopt;
            return {*date, time.value_or(0)};
        }
    }
    return from_unix(static_cast<long long>(std::time(nullptr)));
}

std::string Moment::clock() const { return format_time(minutes); }

std::string iso_now() {
    if (std::getenv("STUDIUM_AGORA")) {
        const Moment m = Moment::now();
        return m.date.iso() + "T" + m.clock() + ":00-03:00";
    }
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    localtime_r(&t, &local);
    char stamp[32];
    char zone[8];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%S", &local);
    std::strftime(zone, sizeof zone, "%z", &local);
    std::string z = zone;  // -0300 -> -03:00, as written by v0.1.1
    if (z.size() == 5) z.insert(3, ":");
    return std::string(stamp) + z;
}

std::optional<int> parse_time(std::string_view input) {
    std::string s = text::trim(input);
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    int h = 0;
    int digits = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9' && digits < 2) {
        h = h * 10 + (s[i++] - '0');
        ++digits;
    }
    if (digits == 0 || h > 23) return std::nullopt;
    int m = 0;
    if (i < s.size()) {
        if (s[i] != ':' && s[i] != 'h' && s[i] != 'H') return std::nullopt;
        const bool colon = s[i] == ':';
        ++i;
        int minute_digits = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && minute_digits < 2) {
            m = m * 10 + (s[i++] - '0');
            ++minute_digits;
        }
        if ((colon && minute_digits != 2) || minute_digits == 1 || m > 59 || i != s.size()) return std::nullopt;
    } else {
        return std::nullopt;  // a bare number is not a time
    }
    return h * 60 + m;
}

std::string format_time(int minutes) {
    char out[16];
    std::snprintf(out, sizeof out, "%02d:%02d", (minutes / 60) % 24, minutes % 60);
    return out;
}

std::string_view month_name(int month) { return kMonths[static_cast<size_t>((month - 1) % 12)]; }
std::string_view month_short(int month) { return kMonthsShort[static_cast<size_t>((month - 1) % 12)]; }
std::string_view weekday_name(int weekday) { return kWeekdays[static_cast<size_t>(weekday % 7)]; }
std::string_view weekday_short(int weekday) { return kWeekdaysShort[static_cast<size_t>(weekday % 7)]; }

std::string relative(Date date, Date today) {
    const int d = date - today;
    if (d == 0) return "hoje";
    if (d == 1) return "amanhã";
    if (d == -1) return "ontem";
    return d > 0 ? "em " + std::to_string(d) + " dias" : "há " + std::to_string(-d) + " dias";
}

std::string remaining(Date deadline, Date today) {
    const int d = deadline - today;
    if (d == 0) return "é hoje";
    if (d < 0) return "vencido há " + text::count(-d, "dia", "dias");
    std::string out = text::count(d, "dia", "dias");
    if (d >= 14) out += ", " + text::count(d / 7, "semana", "semanas");
    return out;
}

}  // namespace studium
