// Scrollable styled text: reader, help and differences between versions.
#pragma once
#include <string>
#include <vector>

#include "term/canvas.hpp"
#include "term/key.hpp"

namespace studium::ui {

struct Span {
    std::string text;
    Style style;
};
using Line = std::vector<Span>;

// Wraps a styled paragraph at `width`, repeating `indent` blanks on the following lines.
std::vector<Line> wrap_spans(const Line& paragraph, int width, int indent = 0);

// A labelled, wrapping field with the same leaders used by ui::field.
std::vector<Line> field_lines(std::string_view label, std::string_view value, int width, int label_width = 18);

// ui::section as a line of scrolling text: the same title, rule and neutral count.
Line section_line(std::string_view title, std::string_view count, int width);

class Pager {
public:
    std::vector<Line> lines;
    int offset = 0;

    bool handle(const Key& key);
    void draw(Area a);
    std::string position() const;  // "tudo", "início", "42 %", "fim"
    void show(int line);           // scrolls so that `line` is visible near the top

private:
    int page_ = 10;
};

}  // namespace studium::ui
