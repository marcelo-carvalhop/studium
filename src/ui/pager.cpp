#include "ui/pager.hpp"

#include <algorithm>

#include "base/text.hpp"

namespace studium::ui {

std::vector<Line> wrap_spans(const Line& paragraph, int width, int indent) {
    struct Word { std::string text; Style style; bool space; };  // space: there was one before it
    std::vector<Word> words;
    bool space = false;
    for (const Span& s : paragraph) {
        size_t i = 0;
        while (i < s.text.size()) {
            if (s.text[i] == ' ') { space = true; ++i; continue; }
            size_t end = i;
            while (end < s.text.size() && s.text[end] != ' ') ++end;
            words.push_back({s.text.substr(i, end - i), s.style, space});
            space = false;
            i = end;
        }
    }
    std::vector<Line> out(1);
    int used = 0;
    for (size_t i = 0; i < words.size(); ++i) {
        // Pieces glued together ("[" + "key" + "]") move to the next line as one.
        int piece = text::width(words[i].text);
        for (size_t k = i + 1; k < words.size() && !words[k].space; ++k) piece += text::width(words[k].text);
        const bool fresh = used == 0 || used == indent;
        if (words[i].space && !fresh && used + 1 + piece > width) {
            out.push_back({{std::string(static_cast<size_t>(indent), ' '), {}}});
            used = indent;
        } else if (words[i].space && !fresh) {
            const bool same = !out.back().empty() && out.back().back().style == words[i].style;
            if (same) out.back().back().text += ' ';
            else out.back().push_back({" ", {}});
            ++used;
        }
        std::string rest = words[i].text;
        while (used + text::width(rest) > width && width > indent + 4) {  // longer than the line
            size_t k = 0;
            int part = 0;
            while (k < rest.size()) {
                size_t next = k;
                const int w = text::char_width(text::decode(rest, next));
                if (used + part + w > width) break;
                part += w;
                k = next;
            }
            if (k == 0) break;
            out.back().push_back({rest.substr(0, k), words[i].style});
            rest = rest.substr(k);
            out.push_back({{std::string(static_cast<size_t>(indent), ' '), {}}});
            used = indent;
        }
        if (!out.back().empty() && out.back().back().style == words[i].style && !rest.empty()) out.back().back().text += rest;
        else out.back().push_back({rest, words[i].style});
        used += text::width(rest);
    }
    return out;
}

std::vector<Line> field_lines(std::string_view label, std::string_view value, int width, int label_width) {
    auto lines = wrap_spans({{std::string(value), {Ink::Text}}}, std::max(8, width - label_width - 2));
    std::string shown = text::clip(label, label_width);
    int end = text::width(shown);
    std::string lead(static_cast<size_t>(std::max(0,label_width-end)), ' ');
    for(int c=label_width-2;c>end;c-=2)lead[static_cast<size_t>(c-end)]='.';
    lines.front().insert(lines.front().begin(), {{shown,{Ink::Label}},{lead,{Ink::Faint}},{": ",{Ink::Muted}}});
    for(size_t i=1;i<lines.size();++i)lines[i].insert(lines[i].begin(),{std::string(static_cast<size_t>(label_width+2),' '),{}});
    return lines;
}

bool Pager::handle(const Key& key) {
    const int limit = std::max(0, static_cast<int>(lines.size()) - page_);
    const auto go = [&](int to) { offset = std::clamp(to, 0, limit); return true; };
    if (key.is(Key::Down) || key.is(U'j') || key.with_ctrl('n')) return go(offset + 1);
    if (key.is(Key::Up) || key.is(U'k') || key.with_ctrl('p')) return go(offset - 1);
    if (key.is(Key::PageDown) || key.is(Key::F8) || key.is(U' ') || key.with_ctrl('v') || key.with_ctrl('f')) return go(offset + page_ - 2);
    if (key.is(Key::PageUp) || key.is(Key::F7) || key.with_alt('v') || key.with_ctrl('b')) return go(offset - page_ + 2);
    if (key.with_ctrl('d')) return go(offset + page_ / 2);
    if (key.with_ctrl('u')) return go(offset - page_ / 2);
    if (key.is(Key::Home) || key.is(U'g')) return go(0);
    if (key.is(Key::End) || key.is(U'G')) return go(limit);
    if (key.is(Key::WheelDown)) return go(offset + 3);
    if (key.is(Key::WheelUp)) return go(offset - 3);
    return false;
}

void Pager::show(int line) { offset = std::max(0, line - 2); }

void Pager::draw(Area a) {
    page_ = std::max(1, a.h());
    offset = std::clamp(offset, 0, std::max(0, static_cast<int>(lines.size()) - page_));
    for (int y = 0; y < a.h() && offset + y < static_cast<int>(lines.size()); ++y) {
        int x = 0;
        for (const Span& s : lines[static_cast<size_t>(offset + y)]) x = a.put(x, y, s.text, s.style);
    }
}

std::string Pager::position() const {
    const int limit = static_cast<int>(lines.size()) - page_;
    if (limit <= 0) return "tudo";
    if (offset == 0) return "início";
    if (offset >= limit) return "fim";
    return std::to_string(offset * 100 / limit) + " %";
}

}  // namespace studium::ui
