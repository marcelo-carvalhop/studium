#include "ui/theme.hpp"

#include <array>
#include <cstdio>

namespace studium {

namespace {

// Gruvbox dark, hard contrast. Contrast ratios over the canvas are in docs/DESIGN.md, section 3.
constexpr std::array<Swatch, static_cast<size_t>(Ink::Count_)> kPalette = {{
    {"tela", {0x1d, 0x20, 0x21}, 234, 0},
    {"faixa", {0x28, 0x28, 0x28}, 235, 0},
    {"campo", {0x32, 0x30, 0x2f}, 236, 0},
    {"selecao", {0x3c, 0x38, 0x36}, 237, 0},
    {"fio", {0x50, 0x49, 0x45}, 239, 8},
    {"tenue", {0x66, 0x5c, 0x54}, 241, 8},
    {"discreto", {0x92, 0x83, 0x74}, 245, 7},
    {"rotulo", {0xa8, 0x99, 0x84}, 246, 7},
    {"texto", {0xeb, 0xdb, 0xb2}, 223, 7},
    {"forte", {0xfb, 0xf1, 0xc7}, 229, 15},
    {"foco", {0xfa, 0xbd, 0x2f}, 214, 11},
    {"vinculo", {0x83, 0xa5, 0x98}, 109, 14},
    {"registro", {0x8e, 0xc0, 0x7c}, 108, 6},
    {"concluido", {0xb8, 0xbb, 0x26}, 142, 10},
    {"atencao", {0xfe, 0x80, 0x19}, 208, 3},
    {"prazo", {0xfb, 0x49, 0x34}, 167, 9},
    {"citacao", {0xd3, 0x86, 0x9b}, 175, 13},
}};

// High contrast (UX-008): the same tokens, each with the same meaning, every text lighter over a black canvas.
// Each ink stands out more than in the palette above, over the canvas and over the selected row; test_design
// checks it, and docs/DESIGN.md, section 3, lists the ratios.
constexpr std::array<Swatch, static_cast<size_t>(Ink::Count_)> kHighContrast = {{
    {"tela", {0x00, 0x00, 0x00}, 16, 0},
    {"faixa", {0x1d, 0x20, 0x21}, 234, 0},
    {"campo", {0x28, 0x28, 0x28}, 235, 0},
    {"selecao", {0x3c, 0x38, 0x36}, 237, 0},
    {"fio", {0x7c, 0x6f, 0x64}, 242, 8},
    {"tenue", {0x92, 0x83, 0x74}, 244, 7},
    {"discreto", {0xbd, 0xae, 0x93}, 144, 7},
    {"rotulo", {0xd5, 0xc4, 0xa1}, 187, 7},
    {"texto", {0xfb, 0xf1, 0xc7}, 230, 15},
    {"forte", {0xff, 0xff, 0xff}, 231, 15},
    {"foco", {0xff, 0xd7, 0x5f}, 221, 11},
    {"vinculo", {0x9f, 0xc5, 0xb8}, 151, 14},
    {"registro", {0xa9, 0xd8, 0x8e}, 150, 6},
    {"concluido", {0xd0, 0xd3, 0x3a}, 185, 10},
    {"atencao", {0xff, 0x9a, 0x3c}, 209, 3},
    {"prazo", {0xff, 0x6b, 0x5a}, 203, 9},
    {"citacao", {0xe8, 0xa2, 0xb5}, 181, 13},
}};
bool g_high = false;

constexpr Glyphs kUnicode = {
    "─", "━", "┴", "┼", "├", "■", "◆", "●", "○", "▲", "·", "—", "−", "│", {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"},
    "–"};
constexpr Glyphs kAscii = {
    "-", "=", "'", "+", "|", "#", "*", "o", ".", "^", "-", "-", "-", "|", {".", ".", ":", ":", "=", "=", "%", "%"},
    "-"};
bool g_ascii = false;

}  // namespace

const Swatch& swatch(Ink ink) { return (g_high ? kHighContrast : kPalette)[static_cast<size_t>(ink)]; }
const Swatch& standard_swatch(Ink ink) { return kPalette[static_cast<size_t>(ink)]; }
void use_high_contrast(bool high) { g_high = high; }
bool high_contrast() { return g_high; }

std::string_view hex(Ink ink) {
    using Table = std::array<std::array<char, 8>, static_cast<size_t>(Ink::Count_)>;
    const auto make = [](const auto& palette) {
        Table out{};
        for (size_t i = 0; i < out.size(); ++i) {
            const Rgb c = palette[i].rgb;
            std::snprintf(out[i].data(), 8, "#%02x%02x%02x", c.r, c.g, c.b);
        }
        return out;
    };
    static const Table normal = make(kPalette), high = make(kHighContrast);
    return (g_high ? high : normal)[static_cast<size_t>(ink)].data();
}

const Glyphs& glyphs() { return g_ascii ? kAscii : kUnicode; }
void use_ascii_glyphs(bool ascii) { g_ascii = ascii; }
bool ascii_glyphs() { return g_ascii; }

}  // namespace studium
