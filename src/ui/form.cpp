#include "ui/form.hpp"

#include <algorithm>

#include "base/text.hpp"

namespace studium::ui {

std::string Form::value(std::string_view key) const {
    for (const FormField& f : fields) {
        if (f.key != key) continue;
        if (f.kind == FormField::Choice) return f.options.empty() ? "" : f.options[static_cast<size_t>(f.option)].first;
        if (f.kind == FormField::Toggle) return f.option ? "sim" : "não";
        return text::trim(f.edit.text);
    }
    return {};
}

void Form::set(std::string_view key, std::string_view value) {
    for (FormField& f : fields) {
        if (f.key != key) continue;
        if (f.kind == FormField::Text || f.kind == FormField::Fixed || f.kind == FormField::Action)
            f.edit.set(std::string(value));
        else if (f.kind == FormField::Toggle)
            f.option = value == "sim";
        else
            for (size_t i = 0; i < f.options.size(); ++i)
                if (f.options[i].first == value) f.option = static_cast<int>(i);
    }
}

void Form::focus(std::string_view key) {
    for (size_t i = 0; i < fields.size(); ++i)
        if (fields[i].key == key) current = static_cast<int>(i);
}

void Form::fail(std::string_view key, std::string message) {
    focus(key);
    error_ = std::move(message);
}

std::vector<std::pair<std::string, std::string>> Form::explained() const {
    std::vector<std::pair<std::string, std::string>> out;
    for (const FormField& f : fields)
        if (f.kind != FormField::Fixed && !f.help.empty()) out.emplace_back(f.label, f.help);
    return out;
}
int Form::height() const {
    int lines = 0;
    for (const FormField& f : fields) lines += f.section.empty() ? 1 : lines ? 3 : 2;
    return lines;
}

namespace {

bool editable(const FormField& f) { return f.kind != FormField::Fixed; }

}  // namespace

// The next field that can take an answer, in direction `step`, wrapping or not.
int Form::move(int from, int step, bool wrap) const {
    const int n = static_cast<int>(fields.size());
    for (int i = 1; i <= n; ++i) {
        int k = from + step * i;
        if (wrap)
            k = ((k % n) + n) % n;
        else if (k < 0 || k >= n)
            return from;
        if (editable(fields[static_cast<size_t>(k)])) return k;
    }
    return from;
}

Form::Event Form::handle(const Key& key) {
    if (fields.empty()) return Event::Ignored;
    if (!editable(fields[static_cast<size_t>(current)])) current = move(current, 1, true);
    const int last = move(static_cast<int>(fields.size()), -1, false);  // the last field that takes an answer
    FormField& f = fields[static_cast<size_t>(current)];
    if (key.is(Key::Escape) || key.is(Key::F3) || key.with_ctrl('g')) return Event::Cancel;
    if (key.with_ctrl('s') || key.is(Key::F10)) return Event::Submit;
    if (key.is(Key::Enter)) {
        if (f.kind == FormField::Action) return Event::Action;
        if (current == last) return Event::Submit;
        current = move(current, 1, true);
        return Event::Handled;
    }
    if (key.is(Key::Tab) || key.is(Key::Down) || key.with_ctrl('n')) {
        current = move(current, 1, true);
        return Event::Handled;
    }
    if (key.code == Key::BackTab || key.is(Key::Up) || key.with_ctrl('p')) {
        current = move(current, -1, true);
        return Event::Handled;
    }
    if (key.is(Key::PageDown) || key.is(Key::F8)) {
        for (int i = 0; i < 8; ++i) current = move(current, 1, false);
        return Event::Handled;
    }
    if (key.is(Key::PageUp) || key.is(Key::F7)) {
        for (int i = 0; i < 8; ++i) current = move(current, -1, false);
        return Event::Handled;
    }
    if (f.kind == FormField::Text) {
        if (f.edit.handle(key)) {
            error_.clear();
            return Event::Handled;
        }
        return Event::Ignored;
    }
    if (f.kind == FormField::Action) return Event::Ignored;
    const int count = f.kind == FormField::Toggle ? 2 : static_cast<int>(f.options.size());
    if (count == 0) return Event::Ignored;
    if (key.is(Key::Right) || key.is(U' ')) {
        f.option = (f.option + 1) % count;
        return Event::Handled;
    }
    if (key.is(Key::Left)) {
        f.option = (f.option + count - 1) % count;
        return Event::Handled;
    }
    if (key.printable()) {  // the first letter chooses
        std::string typed;
        text::encode(key.ch, typed);
        typed = text::plain(typed);
        if (f.kind == FormField::Toggle) {
            if (typed == "s") f.option = 1;
            if (typed == "n") f.option = 0;
            return Event::Handled;
        }
        for (int step = 1; step <= count; ++step) {
            const int i = (f.option + step) % count;
            if (text::starts_with(text::plain(f.options[static_cast<size_t>(i)].second), typed)) {
                f.option = i;
                break;
            }
        }
        return Event::Handled;
    }
    return Event::Ignored;
}

void Form::draw(Area a, const std::function<void(int)>& on_click) {
    // Vertical positions first, so that the current field can be scrolled into view with its heading.
    if (!fields.empty() && !editable(fields[static_cast<size_t>(current)])) current = move(current, 1, true);
    std::vector<int> position;
    int line = 0;
    for (const FormField& f : fields) {
        if (!f.section.empty()) line += line ? 2 : 1;
        position.push_back(line++);
    }
    const int here = position.empty() ? 0 : position[static_cast<size_t>(current)];
    if (here - 1 < offset_) offset_ = std::max(0, here - 1);
    if (here >= offset_ + a.h()) offset_ = here - a.h() + 1;
    offset_ = std::clamp(offset_, 0, std::max(0, line - a.h()));

    for (size_t i = 0; i < fields.size(); ++i) {
        const FormField& f = fields[i];
        const int y = position[i] - offset_;
        const bool active = static_cast<int>(i) == current;
        if (!f.section.empty()) section(a, 0, y - 1, a.w(), f.section);
        if (y < 0 || y >= a.h()) continue;
        leader(a, 0, y, label_width, f.label, active ? Ink::Focus : Ink::Label);
        const int x = label_width + 2;
        const int room = a.w() - x;
        int end = x;
        if (f.kind == FormField::Fixed) {
            const std::string shown = text::clip(f.edit.text, room);
            a.put(x, y, shown, {f.ink});
            end = x + text::width(shown);
        } else if (f.kind == FormField::Action) {
            const std::string verb = active && !f.verb.empty() ? "  Enter " + f.verb : "";
            const std::string shown = text::clip(f.edit.text, std::max(0, room - text::width(verb)));
            a.put(x, y, shown, {active ? Ink::Strong : f.ink, active ? Ink::Field : Ink::Canvas});
            end = x + text::width(shown);
            if (!verb.empty()) {
                a.put(end, y, verb, {Ink::Focus});
                end += text::width(verb);
            }
        } else if (f.kind == FormField::Text) {
            const int width = std::min(f.width, room);
            f.edit.draw(a, x, y, width, active, active ? Ink::Strong : Ink::Text);
            end = x + width;
        } else {
            const std::string shown = f.kind == FormField::Toggle ? (f.option ? "sim" : "não")
                                      : f.options.empty()         ? ""
                                                                  : f.options[static_cast<size_t>(f.option)].second;
            const int width = std::min(f.width, room);
            const Ink background = active ? Ink::Field : Ink::Canvas;
            a.put(x, y, text::pad(shown, width), {active ? Ink::Strong : Ink::Text, background});
            end = x + width;
            if (active) {
                const int count = f.kind == FormField::Toggle ? 2 : static_cast<int>(f.options.size());
                const std::string at = "← → " + std::to_string(f.option + 1) + "/" + std::to_string(count);
                a.put(end + 2, y, at, {Ink::Focus});
                end += text::width(at) + 2;
            }
        }
        if (active && !error_.empty()) {
            if (a.w() - end - 2 >= text::width(error_)) a.put(end + 2, y, error_, {Ink::Alert});
        } else if (f.echo) {
            const auto [echo, ink] = f.echo(*this);
            const std::string shown = text::fit(echo, a.w() - end - 2);
            a.put(end + 2, y, shown.empty() ? text::clip(echo, a.w() - end - 2) : shown, {ink});
        }
        if (on_click && editable(f)) a.hit(0, y, a.w(), 1, [on_click, i] { on_click(static_cast<int>(i)); });
    }
}

}  // namespace studium::ui
