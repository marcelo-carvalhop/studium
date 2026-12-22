// Civil dates in Brazilian Portuguese. A date is a day count, so arithmetic is integer arithmetic.
#pragma once
#include <compare>
#include <optional>
#include <string>
#include <string_view>

namespace studium {

struct Date {
    int days = 0;  // since 1970-01-01

    static Date from(int year, int month, int day);
    static bool valid(int year, int month, int day);
    static int month_length(int year, int month);

    // Accepts what a researcher types: 30/06/2027, 30/06, 2027-06-30, 30 jun, 30 de junho de 2027,
    // hoje, amanhã, sexta, +10d, +3s (semanas), +2m, +1a.
    static std::optional<Date> parse(std::string_view input, Date today);

    int year() const;
    int month() const;
    int day() const;
    int weekday() const;   // 0 = Monday ... 6 = Sunday
    int iso_week() const;
    Date add_months(int n) const;
    Date first_of_month() const;

    std::string iso() const;         // 2026-12-21
    std::string br() const;          // 21/12/2026
    std::string br_short() const;    // 21/12
    std::string text() const;        // 21 dez 2026

    auto operator<=>(const Date&) const = default;
    Date operator+(int n) const { return {days + n}; }
    Date operator-(int n) const { return {days - n}; }
    int operator-(Date other) const { return days - other.days; }
};

struct Moment {
    Date date;
    int minutes = 0;  // since midnight, local time

    static Moment now();  // honours STUDIUM_AGORA=2026-12-21T13:42 (tests and documentation)
    static Moment from_unix(long long seconds);
    std::string clock() const;  // 13:42
};

std::string iso_now();  // 2026-12-21T13:42:07-03:00

// "14:00", "14h", "14h30", "9:05" -> minutes since midnight.
std::optional<int> parse_time(std::string_view input);
std::string format_time(int minutes);

std::string_view month_name(int month);        // dezembro
std::string_view month_short(int month);       // dez
std::string_view weekday_name(int weekday);    // segunda-feira
std::string_view weekday_short(int weekday);   // seg

// "hoje", "amanhã", "em 12 dias", "há 3 dias".
std::string relative(Date date, Date today);
// "191 dias, 27 semanas"; "1 dia"; "vencido há 3 dias".
std::string remaining(Date deadline, Date today);

}  // namespace studium
