#include "ui/table.hpp"

#include <algorithm>

#include "base/text.hpp"
#include "ui/widgets.hpp"

namespace studium::ui {

namespace {
constexpr int kGap = 2;
constexpr int kOperation = 2;
}  // namespace

std::string Table::key_at(int row) const {
    return row >= 0 && row < static_cast<int>(rows.size()) ? rows[static_cast<size_t>(row)].key : std::string();
}

int Table::index_of(const std::string& key) const {
    if (key.empty()) return -1;
    int found = -1;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].key != key) continue;
        if (found >= 0) return -1;  // an ambiguous identity cannot select a target
        found = static_cast<int>(i);
    }
    return found;
}

void Table::capture() {
    held_ = key_at(cursor);
    held_cursor_ = cursor;
    pending_keys_.clear();
    for (const auto& [row, op] : pending_)
        if (const std::string k = key_at(row); !k.empty()) pending_keys_[k] = op;
    mark_keys_.clear();
    for (const int row : marks_)
        if (const std::string k = key_at(row); !k.empty()) mark_keys_.insert(k);
}

void Table::clamp() {
    const bool keyed = std::any_of(rows.begin(), rows.end(), [](const Row& r) { return !r.key.empty(); });
    if (keyed && !held_.empty() && cursor == held_cursor_ && key_at(cursor) != held_) {
        if (const int at = index_of(held_); at >= 0)
            cursor = at;
        else
            notice_ = "A linha escolhida saiu da lista; o cursor está na mais próxima.";
    }
    if (!pending_keys_.empty() || !mark_keys_.empty()) {
        std::map<int, char> pending;
        bool gone = false;
        for (const auto& [k, op] : pending_keys_) {
            const int at = index_of(k);
            if (at >= 0)
                pending[at] = op;
            else
                gone = true;
        }
        std::set<int> marks;
        for (const std::string& k : mark_keys_)
            if (const int at = index_of(k); at >= 0) marks.insert(at);
        pending_ = std::move(pending);
        marks_ = std::move(marks);
        if (gone) notice_ = "Uma operação pendente era de uma linha que saiu da lista ou ficou ambígua: foi desfeita.";
    }
    if (!rows.empty()) {
        const auto count = static_cast<int>(rows.size());
        for (auto it = pending_.begin(); it != pending_.end();) {
            if (it->first < 0 || it->first >= count) {
                it = pending_.erase(it);
                notice_ = "Uma operação pendente era de uma linha que saiu da lista: foi desfeita.";
            } else
                ++it;
        }
        for (auto it = marks_.begin(); it != marks_.end();)
            if (*it < 0 || *it >= count)
                it = marks_.erase(it);
            else
                ++it;
    }
    if (rows.empty() && (!pending_.empty() || !marks_.empty())) {
        clear_pending();
        notice_ = "A lista ficou vazia; operações e marcas foram desfeitas.";
    }
    const int last = static_cast<int>(rows.size()) - 1;
    cursor = std::clamp(cursor, 0, std::max(0, last));
    offset_ = std::clamp(offset_, 0, std::max(0, last));
    capture();
}

std::string Table::selected_key() const { return key_at(cursor); }

bool Table::select(std::string_view key) {
    const int at = index_of(std::string(key));
    if (at < 0) return false;
    cursor = at;
    capture();
    return true;
}

std::string Table::position() const {
    return rows.empty() ? ""
                        : std::to_string(cursor + 1) + "/" + std::to_string(rows.size());  // empty: nothing to point at
}

std::string Table::pending_text() const {
    if (pending_.empty()) return notice_;
    return text::count(static_cast<long>(pending_.size()), "operação pendente", "operações pendentes") +
           ". Enter executa, Esc desfaz.";
}

Table::Outcome Table::handle(const Key& key) {
    notice_.clear();
    Outcome out = handle_key(key);
    capture();
    return out;
}

void Table::explain(std::string_view title, std::string help) {
    for (Column& c : columns)
        if (c.title == title) c.help = std::move(help);
}
std::string Table::column_help() const {
    if (column < 0 || column >= static_cast<int>(columns.size())) return {};
    const Column& c = columns[static_cast<size_t>(column)];
    return c.help.empty() ? std::string() : c.title + ": " + c.help;
}
std::vector<std::pair<std::string, std::string>> Table::explained() const {
    std::vector<std::pair<std::string, std::string>> out;
    for (const Column& c : columns)
        if (!c.help.empty() && !c.hidden) out.emplace_back(c.title, c.help);
    return out;
}
Table::Outcome Table::handle_key(const Key& key) {
    Outcome out;
    if (key.is(Key::Right) || key.is(Key::Left)) {
        const int n = static_cast<int>(columns.size()), step = key.is(Key::Right) ? 1 : -1;
        const auto told = [&](int i) {
            const auto at = static_cast<size_t>(i);
            return !columns[at].help.empty() && !columns[at].hidden && (shown_.size() <= at || shown_[at]);
        };
        bool any = false;
        for (int i = 0; i < n; ++i) any = any || told(i);
        if (!any) return out;
        int to = column < 0 ? (step > 0 ? -1 : n) : column;
        do to += step;
        while (to >= 0 && to < n && !told(to));
        column = to < 0 || to >= n ? -1 : to;
        out.handled = true;
        return out;
    }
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
            for (const int row : targets) {
                const std::string id = key_at(row);
                if (!id.empty() && index_of(id) < 0) {
                    notice_ = "Operação recusada: identificador de linha ambíguo.";
                    marks_.clear();
                    return out;
                }
            }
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
    if (a.h() <= 1 || a.w() <= 0) return;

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

    // Essential fixed columns can still exceed the available width. Preserve the
    // operation column and first identifier; shrink the tail before dropping it.
    const auto occupied = [&] {
        int n = left_edge;
        bool any = false;
        for (size_t i = 0; i < columns.size(); ++i)
            if (shown[i]) {
                if (any) n += kGap;
                n += widths[i];
                any = true;
            }
        return n;
    };
    int excess = occupied() - a.w();
    for (size_t i = columns.size(); i > 0 && excess > 0; --i) {
        if (!shown[i - 1]) continue;
        const int delta = std::min(excess, std::max(0, widths[i - 1] - 1));
        widths[i - 1] -= delta;
        excess -= delta;
    }
    for (size_t i = columns.size(); i > 0 && excess > 0; --i) {
        if (!shown[i - 1]) continue;
        shown[i - 1] = false;
        excess = occupied() - a.w();
    }
    const auto line = [&](int y, const auto& cell) {
        int x = left_edge;
        for (size_t i = 0; i < columns.size(); ++i) {
            if (!shown[i]) continue;
            cell(i, x, widths[i], y);
            x += widths[i] + kGap;
        }
    };
    shown_ = shown;
    if (!operations.empty()) a.put(0, 0, "Op", {Ink::Muted});
    line(0, [&](size_t i, int x, int width, int y) {
        const std::string title = text::clip(columns[i].title, width);
        // The column being explained has the yellow of the current form label (DESIGN 6.7).
        const Style style =
            active && static_cast<int>(i) == column ? Style{Ink::Focus, Ink::Canvas, kBold} : Style{Ink::Muted};
        if (columns[i].right)
            a.put_right(x + width, y, title, style);
        else
            a.put(x, y, title, style);
    });
    if (rows.empty()) {
        const auto lines = text::wrap(empty, std::max(1, a.w() - left_edge));
        for (int y = 1; y < a.h() && y <= static_cast<int>(lines.size()); ++y)
            a.put(left_edge, y, text::clip(lines[static_cast<size_t>(y - 1)], a.w() - left_edge),
                  {Ink::Muted, Ink::Canvas, kItalic});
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
                    const int base = columns[i].right ? width - text::width(shown_text) : 0;
                    a.sub(x, at, width, 1)
                        .put(base + text::width(std::string_view(shown_text).substr(0, found)), 0,
                             std::string_view(shown_text).substr(found, v.mark.size()), {style.fg, background, kBold});
                }
            }
        });
        if (on_click) a.hit(0, y, a.w(), 1, [on_click, index] { on_click(index); });
    }
}

}  // namespace studium::ui
