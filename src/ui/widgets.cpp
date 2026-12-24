#include "ui/widgets.hpp"

#include <algorithm>
#include <cmath>

#include "base/text.hpp"

namespace studium::ui {

void section(Area& a, int x, int y, int width, std::string_view title, std::string_view count, bool active) {
    const std::string shown = text::fit(count, width - text::width(title) - 4, true);
    const int at = a.put(x, y, text::clip(title, width), {active ? Ink::Focus : Ink::Label, Ink::Canvas, kBold});
    int end = x + width;
    if (!shown.empty()) {
        a.put_right(end, y, shown, {Ink::Muted});
        end -= text::width(shown) + 1;
    }
    a.rule(at + 1, y, end - at - 1);
}

void leader(Area& a, int x, int y, int label_width, std::string_view label, Ink label_ink) {
    const int end = a.put(x, y, text::clip(label, label_width), {label_ink});
    // Counted from the colon, so that the dots of every row line up vertically.
    for (int c = x + label_width - 2; c > end; c -= 2) a.put(c, y, ".", {Ink::Faint});
    a.put(x + label_width, y, ":", {Ink::Muted});
}

void field(Area& a, int x, int y, int label_width, int width, std::string_view label, std::string_view value, Ink ink,
           uint8_t attr) {
    leader(a, x, y, label_width, label);
    const int room = width - label_width - 2;
    if (value.empty())
        a.put(x + label_width + 2, y, glyphs().dash, {Ink::Faint});
    else
        a.put(x + label_width + 2, y, text::clip(value, room), {ink, Ink::Canvas, attr});
}

void gauge(Area& a, int x, int y, int width, double fraction, Ink ink) {
    if (width <= 0) return;
    const int filled = static_cast<int>(std::lround(std::clamp(fraction, 0.0, 1.0) * width));
    a.put(x, y, text::repeat(glyphs().heavy, filled), {ink});
    a.put(x + filled, y, text::repeat(glyphs().rule, width - filled), {Ink::Trace});
}

std::string_view kind_glyph(EntryKind kind) {
    switch (kind) {
        case EntryKind::Delivery: return glyphs().delivery;
        case EntryKind::Milestone: return glyphs().milestone;
        case EntryKind::Note: return glyphs().note;
        default: return glyphs().entry;
    }
}

Ink kind_ink(EntryKind kind) {
    switch (kind) {
        case EntryKind::Delivery: return Ink::Alert;
        case EntryKind::Milestone: return Ink::Warn;
        case EntryKind::Note: return Ink::Label;
        default: return Ink::Link;
    }
}

Ink entry_ink(const Entry& e, Date today) {
    return e.done ? Ink::Muted : e.late(today) ? Ink::Alert : kind_ink(e.kind);
}

Ink deadline_ink(int days) { return days <= 14 ? Ink::Alert : days <= 45 ? Ink::Warn : Ink::Text; }

Situation situation(const Entry& e, Date today) {
    if (e.done) return {"concluída", Ink::Good};
    const int d = e.date - today;
    if (e.late(today)) return {"atrasada " + text::count(-d, "dia", "dias"), Ink::Alert};
    if (d == 0) return {"hoje", Ink::Focus};
    if (e.kind == EntryKind::Delivery) return {relative(e.date, today), Ink::Alert};
    return {relative(e.date, today), d > 0 && d <= 7 && e.open() ? Ink::Warn : Ink::Label};
}

Situation due(Date date, Date today) {
    const int d = date - today;
    if (d <= 0) return {"hoje", Ink::Focus};  // it never runs late: it happens, at the latest, at the next start
    return {relative(date, today), d <= 7 ? Ink::Warn : Ink::Label};
}

// ---------------------------------------------------------------- ruler

void gantt_ruler(Area a, const GanttModel& m) {
    const int days = std::max(1, m.days);
    // Line 0: the label of each week (zoom semana) or month (zoom mês) where it begins; line 1: the ticks.
    int free_from = 0;
    for (int c = 0; c < a.w(); ++c) {
        const Date first = m.from + c * days, last = first + days - 1;
        const bool month = first.day() == 1 || (days > 1 && last.month() != first.month()) || c == 0;
        const bool week = days == 1 && first.weekday() == 0;
        std::string_view mark = glyphs().rule;
        if (days == 1 ? week : month) mark = glyphs().tick;
        if (days == 1 ? first.day() == 1 : last.month() != first.month() && c > 0) mark = glyphs().major;
        const bool today = m.today >= first && m.today <= last;
        a.put(c, 1, today ? glyphs().today : mark, {today ? Ink::Focus : Ink::Trace});
        if (c >= free_from && (days == 1 ? week || c == 0 : month)) {
            const Date at = days == 1 ? first : (last.month() != first.month() ? last.first_of_month() : first);
            const std::string label = days == 1
                                          ? at.br_short()
                                          : std::string(month_short(at.month())) +
                                                (at.month() == 1 || c == 0 ? " " + std::to_string(at.year()) : "");
            if (c + text::width(label) <= a.w()) {
                a.put(c, 0, label, {Ink::Muted});
                free_from = c + text::width(label) + 1;
            }
        }
    }
}

void gantt_bar(Area a, int y, const GanttModel& m, const GanttBar& b) {
    const int days = std::max(1, m.days);
    for (int c = 0; c < a.w(); ++c) {
        const Date first = m.from + c * days, last = first + days - 1;
        const auto overlaps = [&](const std::optional<Date>& s, const std::optional<Date>& e) {
            return s && e && *s <= last && *e >= first;
        };
        if (b.milestone) {
            if (b.plan_end && *b.plan_end >= first && *b.plan_end <= last) a.put(c, y, glyphs().milestone, {b.ink});
            continue;
        }
        if (overlaps(b.done_start, b.done_end))
            a.put(c, y, glyphs().heavy, {b.ink});
        else if (overlaps(b.plan_start, b.plan_end))
            a.put(c, y, glyphs().rule, {b.ink});
        else if (m.today >= first && m.today <= last)
            a.put(c, y, glyphs().dot, {Ink::Faint});
    }
}

void ruler(Area a, const RulerModel& m, const std::function<void(Date)>& on_click) {
    const int width = a.w();
    const int span = m.end - m.start;
    if (width < 20 || span <= 0) return;
    const auto column = [&](Date d) {
        return static_cast<int>(std::lround(static_cast<double>(d - m.start) * (width - 1) / span));
    };
    const auto elapsed = [&](int c) { return c <= column(m.today) ? Ink::Label : Ink::Trace; };

    // The line: months are full ticks; weeks appear when there is room to tell them apart.
    for (int c = 0; c < width; ++c) a.put(c, 1, glyphs().rule, {elapsed(c)});
    if (width * 7 / span >= 3) {
        for (Date d = m.start + (7 - m.start.weekday()) % 7; d < m.end; d = d + 7)
            a.put(column(d), 1, glyphs().tick, {elapsed(column(d))});
    }
    a.put(0, 1, glyphs().start, {elapsed(0)});
    int free_from = 0;
    const auto month_label = [&](Date d, int c) {
        std::string label(month_short(d.month()));
        if (d.month() == 1 || d == m.start) label += " " + std::to_string(d.year());
        if (c < free_from || c + text::width(label) > width) label = std::string(month_short(d.month()));
        if (c < free_from || c + text::width(label) > width) return;
        a.put(c, 0, label, {Ink::Muted});
        free_from = c + text::width(label) + 1;
    };
    const Date second = m.start.first_of_month().add_months(1);
    if (column(second) >= 10)
        month_label(m.start, 0);
    else if (column(second) >= 4) {
        a.put(0, 0, month_short(m.start.month()), {Ink::Muted});
        free_from = 4;
    }
    for (Date d = second; d <= m.end; d = d.add_months(1)) {
        a.put(column(d), 1, glyphs().major, {elapsed(column(d))});
        month_label(d, column(d));
    }

    // Marks: the most important ones are drawn last, and their labels are placed first.
    std::vector<const RulerMark*> order;
    for (const RulerMark& mark : m.marks)
        if (mark.date >= m.start && mark.date <= m.end && mark.kind != EntryKind::Note) order.push_back(&mark);
    std::stable_sort(order.begin(), order.end(), [](auto* x, auto* y) { return x->kind > y->kind; });
    std::vector<bool> taken(static_cast<size_t>(width), false);
    const auto place = [&](int c, std::string_view label, Style style, bool left_aligned) {
        const int w = text::width(label);
        const int first = std::clamp(left_aligned ? c : c - w + 1, 0, std::max(0, width - w));
        for (int k = std::max(0, first - 2); k < std::min(width, first + w + 2); ++k)
            if (taken[static_cast<size_t>(k)]) return false;
        a.put(first, 2, label, style);
        for (int k = first; k < std::min(width, first + w); ++k) taken[static_cast<size_t>(k)] = true;
        return true;
    };
    if (m.today >= m.start && m.today <= m.end) {
        const std::string label = std::string(glyphs().today) + " hoje";
        const int c = column(m.today);
        if (c + 6 <= width)
            place(c, label, {Ink::Focus}, true);
        else
            place(c, "hoje " + std::string(glyphs().today), {Ink::Focus}, false);
    }
    // Names go to the delivery, then to what comes next, then to what is behind.
    std::vector<const RulerMark*> named(order.begin(), order.end());
    std::erase_if(named,
                  [](const RulerMark* k) { return k->kind != EntryKind::Delivery && k->kind != EntryKind::Milestone; });
    std::stable_sort(named.begin(), named.end(), [&](const RulerMark* p, const RulerMark* q) {
        const auto rank = [&](const RulerMark* k) {
            return k->kind == EntryKind::Delivery ? 0 : k->date >= m.today ? 1 : 2;
        };
        return rank(p) != rank(q) ? rank(p) < rank(q) : p->date < q->date;
    });
    for (const RulerMark* chosen : named) {
        const RulerMark& mark = *chosen;
        const int c = column(mark.date);
        const Style style{mark.kind == EntryKind::Delivery ? Ink::Alert : Ink::Muted};
        const std::string label = text::clip(mark.label, 26);
        if (!place(c, label, style, mark.kind != EntryKind::Delivery && c + text::width(label) <= width)) {
            place(c, mark.date.br_short(), style, mark.kind != EntryKind::Delivery && c + 5 <= width);
        }
    }
    for (const RulerMark* mark : order) {
        a.put(column(mark->date), 1, kind_glyph(mark->kind), {mark->done ? Ink::Muted : kind_ink(mark->kind)});
    }
    if (m.cursor && *m.cursor >= m.start && *m.cursor <= m.end) a.fill(column(*m.cursor), 1, 1, 1, Ink::Selected);
    if (on_click) {
        for (int c = 0; c < width; ++c) {
            const Date d = m.start + static_cast<int>(std::lround(static_cast<double>(c) * span / (width - 1)));
            a.hit(c, 0, 1, 3, [on_click, d] { on_click(d); });
        }
    }
}

// ---------------------------------------------------------------- calendar

std::string calendar_title(int year, int month) { return text::upper(month_name(month)) + " " + std::to_string(year); }

int volume_level(int lines) {
    if (lines <= 0) return 0;
    static constexpr int limits[] = {5, 15, 40, 90, 180, 360, 720};
    int level = 1;
    for (const int limit : limits) level += lines > limit;
    return level;
}

void calendar(Area a, const CalendarModel& m) {
    const Date first = Date::from(m.year, m.month, 1);
    const int offset = m.monday_first ? first.weekday() : (first.weekday() + 1) % 7;
    const Date origin = first - offset;
    for (int c = 0; c < 7; ++c) {
        const int weekday = (origin + c).weekday();
        a.put(4 + c * 5 + 1, 0, weekday_short(weekday), {weekday >= 5 ? Ink::Faint : Ink::Muted});
    }
    for (int row = 0; row < 6; ++row) {
        const Date week = origin + row * 7;
        if (row > 0 && week.month() != m.month) break;
        char label[8];
        std::snprintf(label, sizeof label, "S%02d", (m.monday_first ? week : week + 1).iso_week());
        a.put(0, row + 1, label, {Ink::Faint});
        for (int c = 0; c < 7; ++c) {
            const Date d = week + c;
            const int x = 4 + c * 5;
            const bool outside = d.month() != m.month;
            const bool beyond = (m.start && d < *m.start) || (m.end && d > *m.end);
            const DayMark mark = m.mark ? m.mark(d) : DayMark{};
            Style day{outside || beyond ? Ink::Faint : d.weekday() >= 5 ? Ink::Muted : Ink::Text};
            if (d == m.today) day = {Ink::Focus, Ink::Canvas, kBold};
            const bool deadline = m.end && d == *m.end;
            if (deadline) day = {Ink::Canvas, Ink::Alert, kBold};
            if (d == m.cursor) {
                day.bg = m.active ? Ink::Focus : Ink::Selected;
                if (m.active)
                    day.fg = Ink::Canvas;
                else if (deadline)
                    day.fg = Ink::Alert;
                day.attr = kBold;
            }
            if (mark.kind) {
                const Ink ink = mark.done ? Ink::Muted : mark.late ? Ink::Alert : kind_ink(*mark.kind);
                a.put(x, row + 1, kind_glyph(*mark.kind), {ink});
            }
            a.put(x + 1, row + 1, text::pad_left(std::to_string(d.day()), 2), day);
            if (const int level = volume_level(mark.lines); level > 0)
                a.put(x + 3, row + 1, glyphs().volume[level - 1], {Ink::Record});
            else if (mark.versions > 0)
                a.put(x + 3, row + 1, glyphs().volume[0], {Ink::Record});
            if (m.on_click) a.hit(x, row + 1, 5, 1, [click = m.on_click, d] { click(d); });
        }
    }
}

std::optional<Date> calendar_move(const Key& key, Date from, Date today) {
    if (key.is(Key::Left) || key.is(U'h') || key.with_ctrl('b')) return from - 1;
    if (key.is(Key::Right) || key.is(U'l') || key.with_ctrl('f')) return from + 1;
    if (key.is(Key::Up) || key.is(U'k') || key.with_ctrl('p')) return from - 7;
    if (key.is(Key::Down) || key.is(U'j') || key.with_ctrl('n')) return from + 7;
    if (key.is(U'[')) return from.add_months(-1);
    if (key.is(U']')) return from.add_months(1);
    if (key.is(Key::Home)) return from.first_of_month();
    if (key.is(Key::End)) return from.first_of_month().add_months(1) - 1;
    if (key.is(U't')) return today;
    return std::nullopt;
}

// ---------------------------------------------------------------- line editing

size_t LineEdit::before(size_t i) const {
    if (i == 0) return 0;
    --i;
    while (i > 0 && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80) --i;
    return i;
}

size_t LineEdit::after(size_t i) const {
    if (i >= text.size()) return text.size();
    ++i;
    while (i < text.size() && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80) ++i;
    return i;
}

bool LineEdit::handle(const Key& key) {
    const auto word_left = [&] {
        size_t i = cursor;
        while (i > 0 && text[before(i)] == ' ') i = before(i);
        while (i > 0 && text[before(i)] != ' ') i = before(i);
        return i;
    };
    const auto word_right = [&] {
        size_t i = cursor;
        while (i < text.size() && text[i] == ' ') i = after(i);
        while (i < text.size() && text[i] != ' ') i = after(i);
        return i;
    };
    if (key.printable()) {
        std::string s;
        text::encode(key.ch, s);
        if (text.size() + s.size() > limit) return true;
        text.insert(cursor, s);
        cursor += s.size();
        return true;
    }
    if (key.code == Key::Paste) {
        std::string s = text::printable(key.text);
        for (char& c : s)
            if (c == '\n' || c == '\t') c = ' ';
        s = text::trim(s);
        if (text.size() + s.size() > limit) return true;
        text.insert(cursor, s);
        cursor += s.size();
        return true;
    }
    if (key.is(Key::Backspace) || key.with_ctrl('h')) {
        const size_t i = before(cursor);
        text.erase(i, cursor - i);
        cursor = i;
        return true;
    }
    if (key.is(Key::Delete) || key.with_ctrl('d')) {
        text.erase(cursor, after(cursor) - cursor);
        return true;
    }
    if (key.with_ctrl('b') || key.is(Key::Left)) {
        cursor = before(cursor);
        return true;
    }
    if (key.with_ctrl('f') || key.is(Key::Right)) {
        cursor = after(cursor);
        return true;
    }
    if (key.with_ctrl('a') || key.is(Key::Home)) {
        cursor = 0;
        return true;
    }
    if (key.with_ctrl('e') || key.is(Key::End)) {
        cursor = text.size();
        return true;
    }
    if (key.with_alt('b') || (key.code == Key::Left && key.ctrl)) {
        cursor = word_left();
        return true;
    }
    if (key.with_alt('f') || (key.code == Key::Right && key.ctrl)) {
        cursor = word_right();
        return true;
    }
    if (key.with_ctrl('k')) {
        text.erase(cursor);
        return true;
    }
    if (key.with_ctrl('u')) {
        text.erase(0, cursor);
        cursor = 0;
        return true;
    }
    if (key.with_ctrl('w') || (key.code == Key::Backspace && key.alt)) {
        const size_t i = word_left();
        text.erase(i, cursor - i);
        cursor = i;
        return true;
    }
    if (key.with_alt('d')) {
        const size_t i = word_right();
        text.erase(cursor, i - cursor);
        return true;
    }
    return false;
}

void LineEdit::draw(Area& a, int x, int y, int width, bool active, Ink ink, std::string_view placeholder) const {
    if (width <= 0) return;
    if (!active && !text.empty()) {  // at rest, the beginning of the text; "…" says there is more
        a.put(x, y, text::repeat("_", width), {Ink::Faint});
        a.put(x, y, text::clip(text, width), {ink});
        return;
    }
    // Keeps the cursor visible when the text is longer than the field.
    size_t start = 0;
    while (text::width(std::string_view(text).substr(start, cursor - start)) > width - 1) start = after(start);
    const Ink background = active ? Ink::Field : Ink::Canvas;
    a.put(x, y, text::repeat("_", width), {Ink::Faint, background});
    if (text.empty() && !placeholder.empty()) {
        a.put(x, y, text::clip(placeholder, width), {Ink::Muted, background, kItalic});
    } else {
        std::string shown;
        int used = 0;
        for (size_t i = start; i < text.size();) {
            const size_t next = after(i);
            const int w = text::width(std::string_view(text).substr(i, next - i));
            if (used + w > width) break;
            shown.append(text, i, next - i);
            used += w;
            i = next;
        }
        a.put(x, y, shown, {ink, background});
    }
    if (active) a.cursor(x + text::width(std::string_view(text).substr(start, cursor - start)), y);
}

// ---------------------------------------------------------------- layout

std::vector<int> distribute(int total, const std::vector<Slot>& slots) {
    std::vector<int> out(slots.size(), 0);
    std::vector<bool> kept(slots.size(), true);
    const auto minimum = [&] {
        int sum = 0;
        for (size_t i = 0; i < slots.size(); ++i)
            if (kept[i]) sum += slots[i].minimum;
        return sum;
    };
    while (minimum() > total) {
        int worst = -1;
        for (size_t i = 0; i < slots.size(); ++i) {
            if (kept[i] && slots[i].priority > 0 &&
                (worst < 0 || slots[i].priority > slots[static_cast<size_t>(worst)].priority))
                worst = static_cast<int>(i);
        }
        if (worst < 0) break;
        kept[static_cast<size_t>(worst)] = false;
    }
    int left = total;
    for (size_t i = 0; i < slots.size(); ++i)
        if (kept[i]) {
            out[i] = std::min(slots[i].minimum, left);
            left -= out[i];
        }
    // What remains goes to the most important sections first.
    std::vector<size_t> order(slots.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    const auto rank = [&](size_t i) { return slots[i].grow >= 0 ? slots[i].grow : slots[i].priority; };
    std::stable_sort(order.begin(), order.end(), [&](size_t x, size_t y) { return rank(x) < rank(y); });
    for (const size_t i : order) {
        if (!kept[i]) continue;
        const int extra = std::min(left, slots[i].ideal - out[i]);
        if (extra > 0) {
            out[i] += extra;
            left -= extra;
        }
    }
    return out;
}

}  // namespace studium::ui
