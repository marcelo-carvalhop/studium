#include "ui/table.hpp"

#include <algorithm>

#include "base/text.hpp"
#include "ui/widgets.hpp"

namespace studium::ui {

namespace {
constexpr int kGap = 2;
constexpr int kOperation = 2;
}  // namespace

void Table::clamp() {
    const int last = static_cast<int>(rows.size()) - 1;
    cursor = std::clamp(cursor, 0, std::max(0, last));
    offset_ = std::clamp(offset_, 0, std::max(0, last));
}

std::string Table::position() const {
    return rows.empty() ? ""
                        : std::to_string(cursor + 1) + "/" + std::to_string(rows.size());  // empty: nothing to point at
}

std::string Table::pending_text() const {
    if (pending_.empty()) return {};
    return text::count(static_cast<long>(pending_.size()), "operação pendente", "operações pendentes") +
           ". Enter executa, Esc desfaz.";
}

Table::Outcome Table::handle(const Key& key) {
    Outcome out;
    const int last = static_cast<int>(rows.size()) - 1;
    const auto go = [&](int to) {
        cursor = std::clamp(to, 0, std::max(0, last));
        out.handled = true;
    };
    if (key.is(Key::Down) || key.is(U'j') || key.with_ctrl('n'))
        go(cursor + 1);
    else if (key.is(Key::Up) || key.is(U'k') || key.with_ctrl('p'))
        go(cursor - 1);
    else if (key.is(Key::PageDown) || key.is(Key::F8) || key.with_ctrl('v') || key.with_ctrl('d'))
        go(cursor + std::max(1, page_ - 1));
    else if (key.is(Key::PageUp) || key.is(Key::F7) || key.with_alt('v') || key.with_ctrl('u'))
        go(cursor - std::max(1, page_ - 1));
    else if (key.is(Key::Home) || key.is(U'g'))
        go(0);
    else if (key.is(Key::End) || key.is(U'G'))
        go(last);
    else if (key.is(Key::WheelDown))
        go(cursor + 1);
    else if (key.is(Key::WheelUp))
        go(cursor - 1);
    if (out.handled || rows.empty()) return out;

    if (key.is(Key::Enter)) {
        out.handled = true;
        if (!pending_.empty()) {
            out.run.assign(pending_.begin(), pending_.end());
            clear_pending();
        } else {
            out.activated = true;
        }
        return out;
    }
    if (key.is(Key::Escape) && !(pending_.empty() && marks_.empty())) {
        clear_pending();
        out.handled = true;
        return out;
    }
    if (key.is(U' ') && !operations.empty()) {
        if (!marks_.erase(cursor)) marks_.insert(cursor);
        go(cursor + 1);
        return out;
    }
    if (key.printable() && key.ch < 128) {
        for (const Operation& op : operations) {
            if (static_cast<char32_t>(op.key) != key.ch) continue;
            out.handled = true;
            std::vector<int> targets(marks_.begin(), marks_.end());
            if (targets.empty()) targets.push_back(cursor);
            if (!op.confirm) {
                for (const int row : targets) out.run.emplace_back(row, op.key);
                marks_.clear();
                return out;
            }
            const auto existing = pending_.find(cursor);
            if (marks_.empty() && existing != pending_.end() && existing->second == op.key) {
                pending_.erase(existing);  // the same letter again undoes it
                return out;
            }
            for (const int row : targets) pending_[row] = op.key;
            if (marks_.empty()) cursor = std::min(cursor + 1, last);
            marks_.clear();
            return out;
        }
    }
    return out;
}

void Table::draw(Area a, bool active, const std::function<void(int)>& on_click) {
    clamp();
    const int body = a.h() - 1;
    page_ = std::max(1, body);
    if (a.h() <= 0) return;

    // Columns: drop by priority until the fixed ones fit, then share what is left.
    std::vector<bool> shown;
    for (const Column& c : columns) shown.push_back(!c.hidden);
    const int left_edge = operations.empty() ? 0 : kOperation + kGap;
    int flexible = 0;
    int used = 0;
    while (true) {
        flexible = 0;
        used = left_edge;
        int worst = -1;
        for (size_t i = 0; i < columns.size(); ++i) {
            if (!shown[i]) continue;
            if (columns[i].width == 0) ++flexible;
            used += (columns[i].width == 0 ? columns[i].minimum : columns[i].width) + kGap;
            if (columns[i].priority > 0 &&
                (worst < 0 || columns[i].priority > columns[static_cast<size_t>(worst)].priority))
                worst = static_cast<int>(i);
        }
        used -= kGap;
        if (used <= a.w() || worst < 0) break;
        shown[static_cast<size_t>(worst)] = false;
    }
    int spare = a.w() - used;  // negative when even the essential columns do not fit
    std::vector<int> widths(columns.size(), 0);
    for (size_t i = 0; i < columns.size(); ++i) {
        if (!shown[i]) continue;
        widths[i] = columns[i].width;
        if (columns[i].width == 0) {
            const int share = flexible > 0 ? spare / flexible : 0;
            widths[i] = std::max(6, columns[i].minimum + share);
            spare -= share;
            --flexible;
        }
    }

    const auto line = [&](int y, const auto& cell) {
        int x = left_edge;
        for (size_t i = 0; i < columns.size(); ++i) {
            if (!shown[i]) continue;
            cell(i, x, widths[i], y);
            x += widths[i] + kGap;
        }
    };
    if (!operations.empty()) a.put(0, 0, "Op", {Ink::Muted});
    line(0, [&](size_t i, int x, int width, int y) {
        const std::string title = text::clip(columns[i].title, width);
        if (columns[i].right)
            a.put_right(x + width, y, title, {Ink::Muted});
        else
            a.put(x, y, title, {Ink::Muted});
    });
    if (rows.empty()) {
        a.put(left_edge, 1, text::clip(empty, a.w() - left_edge), {Ink::Muted, Ink::Canvas, kItalic});
        return;
    }

    if (cursor < offset_) offset_ = cursor;
    if (cursor >= offset_ + body) offset_ = cursor - body + 1;
    offset_ = std::clamp(offset_, 0, std::max(0, static_cast<int>(rows.size()) - body));
    for (int r = 0; r < body && offset_ + r < static_cast<int>(rows.size()); ++r) {
        const int index = offset_ + r;
        const int y = r + 1;
        const bool current = active && index == cursor;
        const Ink background = current ? Ink::Selected : Ink::Canvas;
        if (current) a.fill(0, y, a.w(), 1, Ink::Selected);
        if (!operations.empty()) {
            const auto wanted = pending_.find(index);
            if (wanted != pending_.end()) {
                a.put(0, y, std::string(1, wanted->second) + "_", {Ink::Alert, background, kBold});
            } else if (marks_.count(index)) {
                a.put(0, y, "/_", {Ink::Focus, background, kBold});
            } else {
                a.put(0, y, "__", {current ? Ink::Focus : Ink::Faint, background});
            }
        }
        const Row& row = rows[static_cast<size_t>(index)];
        line(y, [&](size_t i, int x, int width, int at) {
            if (i >= row.values.size()) return;
            const Value& v = row.values[i];
            Style style{v.ink, background, v.attr};
            if (current && v.ink == Ink::Text) style.fg = Ink::Strong;
            if (current && (v.ink == Ink::Muted || v.ink == Ink::Faint)) style.fg = Ink::Label;
            if (v.gauge >= 0) {
                gauge(a, x, at, width, v.gauge, v.ink);
                if (current) a.fill(x, at, width, 1, Ink::Selected);
                return;
            }
            const std::string shown_text =
                columns[i].middle ? text::clip_middle(v.text, width) : text::clip(v.text, width);
            if (columns[i].right)
                a.put_right(x + width, at, shown_text, style);
            else
                a.put(x, at, shown_text, style);
            if (!v.mark.empty()) {
                const size_t found = text::fold(shown_text).find(text::fold(v.mark));
                if (found != std::string::npos && text::fold(shown_text).size() == shown_text.size()) {
                    a.put(x + text::width(std::string_view(shown_text).substr(0, found)), at,
                          std::string_view(shown_text).substr(found, v.mark.size()), {Ink::Focus, background, kBold});
                }
            }
        });
        if (on_click) a.hit(0, y, a.w(), 1, [on_click, index] { on_click(index); });
    }
}

}  // namespace studium::ui
