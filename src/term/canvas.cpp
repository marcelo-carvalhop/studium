#include "term/canvas.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "base/text.hpp"

namespace studium {

bool Cell::operator==(const Cell& o) const {
    return size == o.size && width == o.width && style == o.style && std::memcmp(bytes, o.bytes, size) == 0;
}

void Canvas::resize(int width, int height) {
    width_ = std::clamp(width, 1, max_width);
    height_ = std::clamp(height, 1, max_height);
    cells_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), Cell{});
    hits.clear();
    cursor.reset();
}

void Canvas::clear() {
    std::fill(cells_.begin(), cells_.end(), Cell{});
    hits.clear();
    cursor.reset();
}

int Canvas::put(int x, int y, std::string_view s, Style style, const Rect& clip) {
    const bool row = y >= std::max(0, clip.y) && y < std::min(height_, clip.y + clip.h);
    const int left = std::max(0, clip.x), right = std::min(width_, clip.x + clip.w);
    for (size_t i = 0; i < s.size();) {
        const size_t start = i;
        char32_t c = text::decode(s, i);
        std::string_view glyph = s.substr(start, i - start);
        if (c == '\t' || c == '\n') {
            c = ' ';
            glyph = " ";
        }
        if (c == 0xFFFD) glyph = "\xEF\xBF\xBD";
        // One-column substitutes for punctuation and navigation in legacy consoles.
        // Mathematical symbols and the scientific text are not transliterated wholesale.
        if (ascii_glyphs()) {
            switch (c) {
                case U'…': glyph = "~"; break;
                case U'–':
                case U'—': glyph = "-"; break;
                case U'→': glyph = ">"; break;
                case U'←': glyph = "<"; break;
                case U'↑': glyph = "^"; break;
                case U'↓': glyph = "v"; break;
                case U'‘':
                case U'’': glyph = "'"; break;
                case U'“':
                case U'”': glyph = "\""; break;
                default: break;
            }
            if (glyph.size() == 1) c = static_cast<unsigned char>(glyph[0]);
        }
        // Formatting controls are not printable grid cells and must never reach the terminal.
        if ((c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF)
            continue;
        const int w = text::char_width(c);
        if (w == 0) {  // combining mark: joins the previous cell
            if (row && x - 1 >= left && x - 1 < right && c >= 0x300) {
                int lead = x - 1;
                if (at(lead, y).width == 0) --lead;
                if (lead < left) continue;
                Cell& previous = at(lead, y);
                if (previous.size + glyph.size() <= sizeof previous.bytes) {
                    std::memcpy(previous.bytes + previous.size, glyph.data(), glyph.size());
                    previous.size = static_cast<uint8_t>(previous.size + glyph.size());
                }
            }
            continue;
        }
        if (row && x >= left && x + w <= right) {
            // Overwriting half of a wide character blanks the other half.
            if (at(x, y).width == 0 && x > 0) at(x - 1, y) = Cell{{' '}, 1, 1, at(x - 1, y).style};
            if (x + w < width_ && at(x + w, y).width == 0) at(x + w, y) = Cell{{' '}, 1, 1, at(x + w, y).style};
            Cell cell;
            std::memcpy(cell.bytes, glyph.data(), std::min(glyph.size(), sizeof cell.bytes));
            cell.size = static_cast<uint8_t>(std::min(glyph.size(), sizeof cell.bytes));
            cell.width = static_cast<uint8_t>(w);
            cell.style = style;
            at(x, y) = cell;
            if (w == 2) at(x + 1, y) = Cell{{' '}, 1, 0, style};
        }
        x += w;
    }
    return x;
}

void Canvas::tint(const Rect& area, Ink background) {
    for (int y = std::max(0, area.y); y < std::min(height_, area.y + area.h); ++y) {
        for (int x = std::max(0, area.x); x < std::min(width_, area.x + area.w); ++x) at(x, y).style.bg = background;
    }
}

std::string Canvas::text() const {
    std::string out;
    for (int y = 0; y < height_; ++y) {
        std::string line;
        for (int x = 0; x < width_; ++x)
            if (at(x, y).width) line += at(x, y).text();
        while (!line.empty() && line.back() == ' ') line.pop_back();
        out += line + "\n";
    }
    return out;
}

namespace {

void sgr_color(Ink ink, bool background, ColorMode mode, std::string& out) {
    const Swatch& s = swatch(ink);
    char buffer[64];
    if (mode == ColorMode::TrueColor) {
        std::snprintf(buffer, sizeof buffer, ";%d;2;%d;%d;%d", background ? 48 : 38, s.rgb.r, s.rgb.g, s.rgb.b);
    } else if (mode == ColorMode::Indexed) {
        std::snprintf(buffer, sizeof buffer, ";%d;5;%d", background ? 48 : 38, s.index);
    } else {
        const int base = background ? (s.ansi >= 8 ? 100 - 8 : 40) : (s.ansi >= 8 ? 90 - 8 : 30);
        std::snprintf(buffer, sizeof buffer, ";%d", base + s.ansi);
    }
    out += buffer;
}

void sgr(Style style, ColorMode mode, bool inherit_background, std::string& out) {
    out += "\x1b[0";
    if (style.attr & kBold) out += ";1";
    if (style.attr & kItalic) out += ";3";
    if (style.attr & kUnderline) out += ";4";
    if (style.attr & kStrike) out += ";9";
    // Without shades of grey, solid surfaces become reverse video.
    const bool solid = style.bg != Ink::Canvas && style.bg != Ink::Band && style.bg != Ink::Field;
    if (mode == ColorMode::Mono) {
        if (solid) out += ";7";
    } else if (mode == ColorMode::Ansi) {
        if (solid && style.bg == Ink::Selected)
            out += ";7";
        else {
            sgr_color(style.fg, false, mode, out);
            if (solid) sgr_color(style.bg, true, mode, out);
        }
    } else {
        sgr_color(style.fg, false, mode, out);
        if (!(inherit_background && style.bg == Ink::Canvas)) sgr_color(style.bg, true, mode, out);
    }
    out += 'm';
}

std::string xml(std::string_view s) {
    std::string out;
    for (const char c : s) {
        if (c == '&')
            out += "&amp;";
        else if (c == '<')
            out += "&lt;";
        else if (c == '>')
            out += "&gt;";
        else
            out += c;
    }
    return out;
}

}  // namespace

std::string Canvas::ansi(ColorMode mode) const {
    std::string out;
    for (int y = 0; y < height_; ++y) {
        Style current;
        bool first = true;
        for (int x = 0; x < width_; ++x) {
            const Cell& c = at(x, y);
            if (!c.width) continue;
            if (first || !(c.style == current)) sgr(c.style, mode, false, out);
            current = c.style;
            first = false;
            out += c.text();
        }
        out += "\x1b[0m\n";
    }
    return out;
}

void Canvas::diff(const Canvas& previous, ColorMode mode, bool inherit_background, std::string& out) const {
    const bool full = previous.width_ != width_ || previous.height_ != height_;
    if (full) out += "\x1b[0m\x1b[2J";
    Style current;
    bool styled = false;
    int cx = -1, cy = -1;
    char move[40];
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const Cell& c = at(x, y);
            if (!c.width) continue;
            if (!full && c == previous.at(x, y)) continue;
            if (cy != y || cx != x) {
                std::snprintf(move, sizeof move, "\x1b[%d;%dH", y + 1, x + 1);
                out += move;
            }
            if (!styled || !(c.style == current)) sgr(c.style, mode, inherit_background, out);
            current = c.style;
            styled = true;
            out += c.text();
            cx = x + c.width;
            cy = y;
        }
    }
    if (styled) out += "\x1b[0m";
}

std::string Canvas::svg(std::string_view title) const {
    // Metrics of the figures in docs/telas. Lines and symbols are shapes, so they do not depend on fonts.
    constexpr double cw = 9.0, ch = 20.0, margin = 14.0;
    const double w = width_ * cw + margin * 2, h = height_ * ch + margin * 2;
    char b[512];
    std::string out;
    std::snprintf(
        b, sizeof b,
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %.0f %.0f\" width=\"%.0f\" height=\"%.0f\" role=\"img\">\n",
        w, h, w, h);
    out += b;
    out += "<title>" + xml(title) + "</title>\n";
    out +=
        "<style>text{font-family:'IBM Plex Mono','JetBrains Mono','DejaVu Sans Mono',Menlo,Consolas,monospace;font-size:15px;white-space:pre}</style>\n";
    std::snprintf(b, sizeof b, "<rect width=\"%.0f\" height=\"%.0f\" rx=\"6\" fill=\"%s\"/>\n", w, h,
                  std::string(hex(Ink::Canvas)).c_str());
    out += b;
    const auto rect = [&](double x, double y, double rw, double rh, Ink ink) {
        std::snprintf(b, sizeof b, "<rect x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\" fill=\"%s\"/>\n", x, y,
                      rw, rh, std::string(hex(ink)).c_str());
        out += b;
    };
    for (int y = 0; y < height_; ++y) {
        const double top = margin + y * ch;
        for (int x = 0; x < width_;) {  // backgrounds, in runs
            const Ink bg = at(x, y).style.bg;
            int end = x + 1;
            while (end < width_ && at(end, y).style.bg == bg) ++end;
            if (bg != Ink::Canvas) rect(margin + x * cw, top, (end - x) * cw, ch, bg);
            x = end;
        }
        for (int x = 0; x < width_;) {
            const Cell& c = at(x, y);
            const double left = margin + x * cw, mid = top + ch / 2;
            const std::string_view t = c.text();
            const Ink ink = c.style.fg;
            if (!c.width || t == " ") {
                ++x;
                continue;
            }
            if (t == "─" || t == "━") {
                int end = x + 1;
                while (end < width_ && at(end, y).text() == t && at(end, y).style.fg == ink) ++end;
                const double thick = t == "━" ? 2.6 : 1.0;
                rect(left, mid - thick / 2, (end - x) * cw, thick, ink);
                x = end;
                continue;
            }
            bool shape = true;
            if (t == "┴" || t == "┼" || t == "├") {
                rect(t == "├" ? left + cw / 2 : left, mid - 0.5, t == "├" ? cw / 2 : cw, 1, ink);
                const double up = t == "┴" ? 4.5 : ch / 2 - 3;
                rect(left + cw / 2 - 0.5, mid - up, 1, t == "┴" ? up : up * 2, ink);
            } else if (t == "│") {
                rect(left + cw / 2 - 0.5, top, 1, ch, ink);
            } else if (t.size() == 3 && t[0] == '\xE2' && t[1] == '\x96' && t[2] >= '\x81' && t[2] <= '\x88') {
                const double level = (t[2] - '\x80') / 8.0;
                rect(left + 1, top + ch - 3 - level * (ch - 7), cw - 3, level * (ch - 7), ink);
            } else if (t == "■") {
                rect(left + 0.5, mid - 4, 8, 8, ink);
            } else if (t == "◆" || t == "▲") {
                const double cx = left + cw / 2;
                if (t == "◆")
                    std::snprintf(b, sizeof b, "<path d=\"M%.1f %.1fl4.8 4.8l-4.8 4.8l-4.8-4.8z\" fill=\"%s\"/>\n", cx,
                                  mid - 4.8, std::string(hex(ink)).c_str());
                else
                    std::snprintf(b, sizeof b, "<path d=\"M%.1f %.1fl4.5 8h-9z\" fill=\"%s\"/>\n", cx, mid - 5,
                                  std::string(hex(ink)).c_str());
                out += b;
            } else if (t == "●" || t == "○") {
                std::snprintf(b, sizeof b, "<circle cx=\"%.1f\" cy=\"%.1f\" r=\"3.4\" %s=\"%s\"%s/>\n", left + cw / 2,
                              mid, t == "●" ? "fill" : "stroke", std::string(hex(ink)).c_str(),
                              t == "●" ? "" : " fill=\"none\" stroke-width=\"1.3\"");
                out += b;
            } else {
                shape = false;
            }
            if (shape) {
                ++x;
                continue;
            }
            std::string run;  // text, in runs of the same style
            int end = x;
            while (end < width_) {
                const Cell& n = at(end, y);
                if (!n.width) {
                    ++end;
                    continue;
                }
                const std::string_view nt = n.text();
                const bool drawn = nt.size() == 3 && nt[0] == '\xE2' &&
                                   (nt[1] == '\x94' || nt[1] == '\x95' || nt[1] == '\x96' || nt[1] == '\x97');
                if (drawn || !(n.style.fg == ink && n.style.attr == c.style.attr)) break;
                if (nt == " " && end + 1 < width_ && at(end + 1, y).text() == " ") break;
                run += nt;
                end += n.width;
            }
            while (!run.empty() && run.back() == ' ') {
                run.pop_back();
            }
            if (run.empty()) {
                x = std::max(end, x + 1);
                continue;
            }
            std::snprintf(b, sizeof b, "<text x=\"%.2f\" y=\"%.2f\" textLength=\"%.2f\" fill=\"%s\"%s%s%s>", left,
                          top + 14.6, text::width(run) * cw, std::string(hex(ink)).c_str(),
                          c.style.attr & kBold ? " font-weight=\"600\"" : "",
                          c.style.attr & kItalic ? " font-style=\"italic\"" : "",
                          c.style.attr & kStrike      ? " text-decoration=\"line-through\""
                          : c.style.attr & kUnderline ? " text-decoration=\"underline\""
                                                      : "");
            out += b;
            out += xml(run) + "</text>\n";
            x = std::max(end, x + 1);
        }
    }
    out += "</svg>\n";
    return out;
}

int Area::put(int x, int y, std::string_view s, Style style) {
    return canvas_->put(rect_.x + x, rect_.y + y, s, style, rect_) - rect_.x;
}

void Area::put_right(int right, int y, std::string_view s, Style style) { put(right - text::width(s), y, s, style); }

void Area::put_center(int y, std::string_view s, Style style) { put((rect_.w - text::width(s)) / 2, y, s, style); }

void Area::rule(int x, int y, int width, Ink ink) {
    if (width > 0) put(x, y, text::repeat(glyphs().rule, width), {ink});
}

void Area::fill(int x, int y, int width, int height, Ink background) {
    const Rect r = sub(x, y, width, height).rect();
    canvas_->tint(r, background);
}

void Area::hit(int x, int y, int width, int height, std::function<void()> action) {
    const Rect r = sub(x, y, width, height).rect();
    if (r.w > 0 && r.h > 0) canvas_->hits.push_back({r, std::move(action)});
}

void Area::cursor(int x, int y) {
    const int px = rect_.x + x, py = rect_.y + y;
    if (rect_.contains(px, py)) canvas_->cursor = {px, py};
}

Area Area::sub(int x, int y, int width, int height) const {
    const int left = std::clamp(rect_.x + x, rect_.x, rect_.x + rect_.w);
    const int top = std::clamp(rect_.y + y, rect_.y, rect_.y + rect_.h);
    const int right = std::clamp(rect_.x + x + width, left, rect_.x + rect_.w);
    const int bottom = std::clamp(rect_.y + y + height, top, rect_.y + rect_.h);
    return Area(*canvas_, {left, top, right - left, bottom - top});
}

}  // namespace studium
