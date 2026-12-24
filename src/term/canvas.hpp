// The screen as a grid of cells. Panels draw on an Area: a clipped window over the canvas,
// so a panel can never paint outside the space it was given.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ui/theme.hpp"

namespace studium {

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

struct Cell {
    char bytes[11] = {' '};
    uint8_t size = 1;
    uint8_t width = 1;  // 0: right half of a wide character
    Style style;
    bool operator==(const Cell& other) const;
    std::string_view text() const { return {bytes, size}; }
};

enum class ColorMode { TrueColor, Indexed, Ansi, Mono };

struct Hit {
    Rect area;
    std::function<void()> action;
};

class Canvas {
public:
    // A hostile PTY may advertise 65535 x 65535. Bound both canvases, while
    // accommodating real ultrawide and multi-monitor terminals.
    static constexpr int max_width = 2048;
    static constexpr int max_height = 512;
    void resize(int width, int height);
    void clear();
    int width() const { return width_; }
    int height() const { return height_; }

    int put(int x, int y, std::string_view s, Style style, const Rect& clip);  // column after the text
    void tint(const Rect& area, Ink background);                               // background only
    Cell& at(int x, int y) { return cells_[static_cast<size_t>(y * width_ + x)]; }
    const Cell& at(int x, int y) const { return cells_[static_cast<size_t>(y * width_ + x)]; }

    std::vector<Hit> hits;                      // mouse targets of this frame, last one wins
    std::optional<std::pair<int, int>> cursor;  // text cursor, only while typing

    std::string text() const;                       // plain, for tests and other programs
    std::string ansi(ColorMode mode) const;         // complete frame, for `studium tela`
    std::string svg(std::string_view title) const;  // documentation figures
    void diff(const Canvas& previous, ColorMode mode, bool clear_background, std::string& out) const;

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<Cell> cells_;
};

class Area {
public:
    Area(Canvas& canvas, Rect rect) : canvas_(&canvas), rect_(rect) {}

    int w() const { return rect_.w; }
    int h() const { return rect_.h; }
    const Rect& rect() const { return rect_; }

    int put(int x, int y, std::string_view s, Style style = {});
    void put_right(int right, int y, std::string_view s, Style style = {});  // ends at column right - 1
    void put_center(int y, std::string_view s, Style style = {});
    void rule(int x, int y, int width, Ink ink = Ink::Trace);
    void fill(int x, int y, int width, int height, Ink background);
    void hit(int x, int y, int width, int height, std::function<void()> action);
    void cursor(int x, int y);
    Area sub(int x, int y, int width, int height) const;  // clipped to this area

private:
    Canvas* canvas_;
    Rect rect_;
};

}  // namespace studium
