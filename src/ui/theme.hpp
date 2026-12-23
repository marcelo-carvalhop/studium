// Design tokens. This is the only place where colours and symbols exist.
// Panels say *what* a text is (Ink::Label, Ink::Alert); the theme says how it looks.
// Full rationale: docs/DESIGN.md, sections 3 and 4.
#pragma once
#include <cstdint>
#include <string_view>

namespace studium {

enum class Ink : uint8_t {
    // Surfaces
    Canvas,    // the screen
    Band,      // status line, launcher list
    Field,     // field being edited
    Selected,  // current row
    // Neutral inks: nine tenths of any panel
    Trace,   // hairlines
    Faint,   // leaders and empty field marks; never carries information
    Muted,   // metadata: sizes, hashes, hints
    Label,   // field labels, column heads
    Text,    // values
    Strong,  // panel title, project title
    // Accents: each one has a single meaning
    Focus,   // here and now: cursor, active zone, today
    Link,    // something that opens: identifiers, modules, paths
    Record,  // what was done: versions, volume of changes
    Good,    // completed, lines added
    Warn,    // milestone, deadline approaching
    Alert,   // final deadline, late, error, lines removed
    Cite,    // references and citation keys
    Count_
};

enum Attribute : uint8_t { kPlain = 0, kBold = 1, kItalic = 2, kUnderline = 4, kStrike = 8 };

struct Style {
    Ink fg = Ink::Text;
    Ink bg = Ink::Canvas;
    uint8_t attr = kPlain;
    bool operator==(const Style&) const = default;
};

struct Rgb {
    uint8_t r, g, b;
};

struct Swatch {
    std::string_view token;  // name used in the guide
    Rgb rgb;                 // 24-bit
    uint8_t index;           // 256 colours (official Gruvbox mapping)
    uint8_t ansi;            // 16 colours
};

const Swatch& swatch(Ink ink);           // of the palette in use
const Swatch& standard_swatch(Ink ink);  // of the Gruvbox palette, whatever is in use: the editors share it
std::string_view hex(Ink ink);           // "#fabd2f", of the palette in use
// High contrast (setting "contraste"): the same inks, the same meanings, lighter texts over a black canvas.
void use_high_contrast(bool high);
bool high_contrast();

// Symbols. Every one has an ASCII equivalent, used when the terminal cannot draw it.
struct Glyphs {
    std::string_view rule;       // hairline
    std::string_view heavy;      // elapsed part of a gauge
    std::string_view tick;       // week mark on the ruler
    std::string_view major;      // month mark on the ruler
    std::string_view start;      // left end of the ruler
    std::string_view delivery;   // final deadline
    std::string_view milestone;  // milestone
    std::string_view entry;      // task, meeting, event
    std::string_view note;       // dated note
    std::string_view today;      // pointer under the ruler
    std::string_view dot;        // separator between metadata
    std::string_view dash;       // absent value
    std::string_view minus;
    std::string_view bar;        // vertical divider
    std::string_view volume[8];  // amount of change in a day, from little to much
    std::string_view item;       // mark of an item in a list of running text
};

const Glyphs& glyphs();
void use_ascii_glyphs(bool ascii);
bool ascii_glyphs();

}  // namespace studium
