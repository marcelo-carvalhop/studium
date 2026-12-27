#include "base/text.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace studium::text {

char32_t decode(std::string_view s, size_t& i) {
    const auto byte = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned char b = byte(i);
    if (b < 0x80) return s[i++];
    int extra = 0;
    char32_t c = 0;
    char32_t minimum = 0;
    if ((b & 0xE0) == 0xC0) {
        extra = 1;
        c = b & 0x1F;
        minimum = 0x80;
    } else if ((b & 0xF0) == 0xE0) {
        extra = 2;
        c = b & 0x0F;
        minimum = 0x800;
    } else if ((b & 0xF8) == 0xF0) {
        extra = 3;
        c = b & 0x07;
        minimum = 0x10000;
    } else {
        ++i;
        return 0xFFFD;
    }
    if (i + static_cast<size_t>(extra) >= s.size()) {
        ++i;
        return 0xFFFD;
    }
    for (int k = 1; k <= extra; ++k) {
        if ((byte(i + static_cast<size_t>(k)) & 0xC0) != 0x80) {
            ++i;
            return 0xFFFD;
        }
        c = (c << 6) | (byte(i + static_cast<size_t>(k)) & 0x3F);
    }
    if (c < minimum || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) {
        ++i;
        return 0xFFFD;
    }
    i += static_cast<size_t>(extra) + 1;
    return c;
}

void encode(char32_t c, std::string& out) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

int char_width(char32_t c) {
    if (c == 0) return 0;
    if (c < 0x20 || (c >= 0x7F && c < 0xA0)) return 0;
    if (c < 0x300) return c == 0xAD ? 0 : 1;
    struct Range {
        char32_t from, to;
    };
    static constexpr Range zero[] = {
        {0x0300, 0x036F}, {0x0483, 0x0489}, {0x0591, 0x05BD},   {0x0610, 0x061A}, {0x064B, 0x065F}, {0x06D6, 0x06DC},
        {0x0900, 0x0902}, {0x093C, 0x093C}, {0x0941, 0x0948},   {0x0E31, 0x0E31}, {0x0E34, 0x0E3A}, {0x1AB0, 0x1AFF},
        {0x1DC0, 0x1DFF}, {0x200B, 0x200F}, {0x202A, 0x202E},   {0x2060, 0x2064}, {0x20D0, 0x20FF}, {0xFE00, 0xFE0F},
        {0xFE20, 0xFE2F}, {0xFEFF, 0xFEFF}, {0xE0100, 0xE01EF},
    };
    static constexpr Range wide[] = {
        {0x1100, 0x115F},   {0x231A, 0x231B},   {0x2329, 0x232A},   {0x23E9, 0x23EC},   {0x25FD, 0x25FE},
        {0x2614, 0x2615},   {0x2648, 0x2653},   {0x26AA, 0x26AB},   {0x26BD, 0x26BE},   {0x26C4, 0x26C5},
        {0x2705, 0x2705},   {0x270A, 0x270B},   {0x2728, 0x2728},   {0x274C, 0x274C},   {0x2753, 0x2755},
        {0x2795, 0x2797},   {0x2B1B, 0x2B1C},   {0x2B50, 0x2B50},   {0x2E80, 0x303E},   {0x3041, 0x33FF},
        {0x3400, 0x4DBF},   {0x4E00, 0x9FFF},   {0xA000, 0xA4CF},   {0xA960, 0xA97F},   {0xAC00, 0xD7A3},
        {0xF900, 0xFAFF},   {0xFE30, 0xFE6F},   {0xFF00, 0xFF60},   {0xFFE0, 0xFFE6},   {0x1F300, 0x1F64F},
        {0x1F680, 0x1F6FF}, {0x1F900, 0x1F9FF}, {0x1FA70, 0x1FAFF}, {0x20000, 0x3FFFD},
    };
    const auto inside = [c](const Range* first, const Range* last) {
        const Range* r = std::lower_bound(first, last, c, [](const Range& a, char32_t v) { return a.to < v; });
        return r != last && c >= r->from;
    };
    if (inside(std::begin(zero), std::end(zero))) return 0;
    if (inside(std::begin(wide), std::end(wide))) return 2;
    return 1;
}

int width(std::string_view s) {
    int total = 0;
    for (size_t i = 0; i < s.size();) total += char_width(decode(s, i));
    return total;
}

std::string clip(std::string_view s, int columns) {
    if (columns <= 0) return {};
    if (width(s) <= columns) return std::string(s);
    std::string out;
    int used = 0;
    for (size_t i = 0; i < s.size();) {
        const size_t start = i;
        const int w = char_width(decode(s, i));
        if (used + w > columns - 1) break;
        out.append(s.substr(start, i - start));
        used += w;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    out += "…";
    return out;
}

std::string clip_middle(std::string_view s, int columns) {
    if (columns <= 0) return {};
    if (width(s) <= columns) return std::string(s);
    if (columns < 8) return clip(s, columns);
    // About two thirds of the room for the beginning, which names the thing; the rest for the end.
    const int tail_room = (columns - 1) / 3, head_room = columns - 1 - tail_room;
    std::string head;
    int used = 0;
    for (size_t i = 0; i < s.size();) {
        const size_t start = i;
        const int w = char_width(decode(s, i));
        if (used + w > head_room) break;
        head.append(s.substr(start, i - start));
        used += w;
    }
    std::vector<std::string_view> pieces;  // the end, read backwards one character at a time
    int tail_used = 0;
    size_t end = s.size();
    while (end > 0) {
        size_t start = end - 1;
        while (start > 0 && (static_cast<unsigned char>(s[start]) & 0xC0) == 0x80) --start;
        size_t at = start;
        const int w = char_width(decode(s, at));
        if (tail_used + w > tail_room) break;
        pieces.push_back(s.substr(start, end - start));
        tail_used += w;
        end = start;
    }
    std::string tail;
    for (auto it = pieces.rbegin(); it != pieces.rend(); ++it) {
        size_t at = 0;
        if (tail.empty() && char_width(decode(*it, at)) == 0) continue;
        tail.append(*it);
    }
    return head + "…" + tail;
}

std::string fit(std::string_view parts, int columns, bool keep_last) {
    while (width(parts) > columns) {
        const size_t comma = keep_last ? parts.find(", ") : parts.rfind(", ");
        if (comma == std::string_view::npos) return {};
        parts = keep_last ? parts.substr(comma + 2) : parts.substr(0, comma);
    }
    return std::string(parts);
}

std::string pad(std::string_view s, int columns) {
    std::string out = clip(s, columns);
    const int missing = columns - width(out);
    if (missing > 0) out.append(static_cast<size_t>(missing), ' ');
    return out;
}

std::string pad_left(std::string_view s, int columns) {
    std::string out = clip(s, columns);
    const int missing = columns - width(out);
    return missing > 0 ? std::string(static_cast<size_t>(missing), ' ') + out : out;
}

std::vector<std::string> split(std::string_view s, char separator) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        const size_t end = s.find(separator, start);
        out.emplace_back(s.substr(start, end == std::string_view::npos ? end : end - start));
        if (end == std::string_view::npos) return out;
        start = end + 1;
    }
}

std::vector<std::string> lines(std::string_view s) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start < s.size()) {
        size_t end = s.find('\n', start);
        if (end == std::string_view::npos) end = s.size();
        std::string_view line = s.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        out.emplace_back(line);
        start = end + 1;
    }
    return out;
}

std::vector<std::string> wrap(std::string_view s, int columns) {
    std::vector<std::string> out;
    if (columns <= 0) return out;
    std::string line;
    int used = 0;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ') ++i;
        size_t end = i;
        while (end < s.size() && s[end] != ' ') ++end;
        if (end == i) break;
        std::string_view word = s.substr(i, end - i);
        i = end;
        int w = width(word);
        if (used > 0 && used + 1 + w > columns) {
            out.push_back(std::move(line));
            line.clear();
            used = 0;
        }
        while (w > columns) {  // a single word longer than the line
            size_t k = 0;
            int part = 0;
            while (k < word.size()) {
                size_t next = k;
                const int cw = char_width(decode(word, next));
                // The first character always goes: one wider than the whole line (a CJK character in one
                // column) has a line of its own, instead of taking the rest of the word along with it.
                if (part + cw > columns && k > 0) break;
                part += cw;
                k = next;
            }
            out.emplace_back(word.substr(0, k));
            word.remove_prefix(k);
            w = width(word);
        }
        if (used > 0) {
            line += ' ';
            ++used;
        }
        line.append(word);
        used += w;
    }
    if (!line.empty() || out.empty()) out.push_back(std::move(line));
    return out;
}

std::vector<std::string> words(std::string_view line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (true) {
        while (i < line.size() && line[i] == ' ') ++i;
        if (i >= line.size()) return out;
        const char quote = line[i];
        if (quote == '"' || quote == '\'') {
            std::string word;
            size_t k = i + 1;
            while (k < line.size() && line[k] != quote) {
                if (line[k] == '\\' && quote == '"' && k + 1 < line.size() &&
                    (line[k + 1] == '"' || line[k + 1] == '\\'))
                    ++k;
                word += line[k++];
            }
            if (k < line.size() && (k + 1 == line.size() || line[k + 1] == ' ')) {
                out.push_back(std::move(word));
                i = k + 1;
                continue;
            }
        }
        const size_t end = std::min(line.find(' ', i), line.size());
        out.emplace_back(line.substr(i, end - i));
        i = end;
    }
}

std::string trim(std::string_view s) {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    while (!s.empty() && space(s.front())) s.remove_prefix(1);
    while (!s.empty() && space(s.back())) s.remove_suffix(1);
    return std::string(s);
}

namespace {

char32_t lower_char(char32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c < 0xC0) return c;
    if (c <= 0xDE) return c == 0xD7 ? c : c + 32;
    if (c >= 0x100 && c <= 0x17F) {
        if (c == 0x130 || c == 0x131 || c == 0x138 || c == 0x149 || c == 0x17F) return c;
        if (c == 0x178) return 0xFF;
        const bool odd_upper = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);
        return (c & 1) == (odd_upper ? 1u : 0u) ? c + 1 : c;
    }
    if (c >= 0x391 && c <= 0x3A9) return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    return c;
}

char32_t upper_char(char32_t c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c < 0xE0) return c;
    if (c <= 0xFE) return c == 0xF7 || c == 0xDF ? c : c - 32;
    if (c == 0xFF) return 0x178;
    if (c >= 0x100 && c <= 0x17F && lower_char(c) == c && lower_char(c - 1) == c) return c - 1;
    if (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) return c - 32;
    if (c >= 0x430 && c <= 0x44F) return c - 32;
    return c;
}

// Base letters for lower case Latin characters; empty when there is no ASCII base.
std::string_view base_letter(char32_t c) {
    static constexpr std::array<std::string_view, 32> latin1 = {"a", "a", "a", "a", "a", "a", "ae", "c", "e",  "e", "e",
                                                                "e", "i", "i", "i", "i", "d", "n",  "o", "o",  "o", "o",
                                                                "o", "",  "o", "u", "u", "u", "u",  "y", "th", "y"};
    if (c >= 0xE0 && c <= 0xFF) return latin1[c - 0xE0];
    switch (c) {
        case 0xAA: return "a";
        case 0xBA: return "o";
        case 0xB9: return "1";
        case 0xB2: return "2";
        case 0xB3: return "3";
        case 0xDF: return "ss";
        case 0x101:
        case 0x103:
        case 0x105: return "a";
        case 0x107:
        case 0x109:
        case 0x10B:
        case 0x10D: return "c";
        case 0x10F:
        case 0x111: return "d";
        case 0x113:
        case 0x115:
        case 0x117:
        case 0x119:
        case 0x11B: return "e";
        case 0x11D:
        case 0x11F:
        case 0x121:
        case 0x123: return "g";
        case 0x125:
        case 0x127: return "h";
        case 0x129:
        case 0x12B:
        case 0x12D:
        case 0x12F:
        case 0x131: return "i";
        case 0x135: return "j";
        case 0x137: return "k";
        case 0x13A:
        case 0x13C:
        case 0x13E:
        case 0x140:
        case 0x142: return "l";
        case 0x144:
        case 0x146:
        case 0x148: return "n";
        case 0x14D:
        case 0x14F:
        case 0x151: return "o";
        case 0x153: return "oe";
        case 0x155:
        case 0x157:
        case 0x159: return "r";
        case 0x15B:
        case 0x15D:
        case 0x15F:
        case 0x161: return "s";
        case 0x163:
        case 0x165:
        case 0x167: return "t";
        case 0x169:
        case 0x16B:
        case 0x16D:
        case 0x16F:
        case 0x171:
        case 0x173: return "u";
        case 0x175: return "w";
        case 0x177: return "y";
        case 0x17A:
        case 0x17C:
        case 0x17E: return "z";
        default: return {};
    }
}

template <class Map> std::string map_chars(std::string_view s, Map map) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) map(decode(s, i), out);
    return out;
}

}  // namespace

std::string fold(std::string_view s) {
    return map_chars(s, [](char32_t c, std::string& out) { encode(lower_char(c), out); });
}

std::string upper(std::string_view s) {
    return map_chars(s, [](char32_t c, std::string& out) { encode(upper_char(c), out); });
}

std::string plain(std::string_view s) {
    return map_chars(s, [](char32_t c, std::string& out) {
        c = lower_char(c);
        if (c < 0x80)
            out += static_cast<char>(c);
        else if (c >= 0x300 && c <= 0x36F)
            return;  // combining accent of a decomposed letter
        else if (const std::string_view base = base_letter(c); !base.empty())
            out += base;
        else
            encode(c, out);
    });
}

std::string slug(std::string_view s) {
    std::string out;
    for (const char c : plain(s)) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (ok)
            out += c;
        else if (!out.empty() && out.back() != '-')
            out += '-';
    }
    if (out.size() > 64) out.resize(64);
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}

bool has_control(std::string_view s) {
    for (size_t i = 0; i < s.size();) {
        const char32_t c = decode(s, i);
        if (c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0xFFFD || c == 0x2028 || c == 0x2029 ||
            (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069))
            return true;
    }
    return false;
}

// A terminal sequence written in a file (ORD-009) goes whole, never only its ESC: ESC [ 31 m leaves nothing, not
// "[31m"; a title set by OSC, a DCS, an APC, up to their end (BEL or ST). What is left of the control characters
// becomes a space; the text itself, its accents and its marks, stays as it is. Only the presentation is cleaned:
// the file is not touched.
std::string printable(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const char32_t c = decode(s, i);
        if (c == 0x1B || c == 0x9B || c == 0x9D || c == 0x90 || c == 0x9F || c == 0x9E) {
            char32_t kind = c == 0x9B ? '[' : c == 0x9D ? ']' : c == 0x90 ? 'P' : c == 0x9F ? '_' : c == 0x9E ? '^' : 0;
            if (c == 0x1B && i < s.size()) {
                kind = static_cast<unsigned char>(s[i]);
                ++i;  // the character after ESC belongs to the sequence
            }
            if (kind == '[') {  // CSI: parameters and intermediates, then one final byte
                while (i < s.size() && static_cast<unsigned char>(s[i]) >= 0x20 &&
                       static_cast<unsigned char>(s[i]) < 0x40)
                    ++i;
                if (i < s.size() && static_cast<unsigned char>(s[i]) >= 0x40 && static_cast<unsigned char>(s[i]) < 0x7F)
                    ++i;
            } else if (kind == ']' || kind == 'P' || kind == '_' || kind == '^' || kind == 'X') {  // up to BEL or ST
                while (i < s.size()) {
                    const unsigned char b = static_cast<unsigned char>(s[i]);
                    if (b == 0x07) {
                        ++i;
                        break;
                    }
                    if (b == 0x1B && i + 1 < s.size() && s[i + 1] == '\\') {
                        i += 2;
                        break;
                    }
                    if (b == 0xC2 && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0x9C) {
                        i += 2;
                        break;
                    }
                    ++i;
                }
            }
            continue;
        }
        const bool control = (c < 0x20 && c != '\n' && c != '\t') || (c >= 0x7F && c < 0xA0) ||
                             (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069);
        if (control)
            out += ' ';
        else
            encode(c, out);  // decoded and written again: what is not UTF-8 never reaches the terminal
    }
    return out;
}

std::string repeat(std::string_view s, int times) {
    std::string out;
    if (times <= 0) return out;
    out.reserve(s.size() * static_cast<size_t>(times));
    for (int i = 0; i < times; ++i) out += s;
    return out;
}

bool starts_with(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

bool ends_with(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

std::string join(const std::vector<std::string>& parts, std::string_view separator) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) out += separator;
        out += parts[i];
    }
    return out;
}

std::string base64(std::string_view bytes, bool padding) {
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < bytes.size(); i += 3) {
        const unsigned v = static_cast<unsigned char>(bytes[i]) << 16 | static_cast<unsigned char>(bytes[i + 1]) << 8 |
                           static_cast<unsigned char>(bytes[i + 2]);
        out += kAlphabet[v >> 18 & 63];
        out += kAlphabet[v >> 12 & 63];
        out += kAlphabet[v >> 6 & 63];
        out += kAlphabet[v & 63];
    }
    if (const size_t rest = bytes.size() - i; rest) {
        unsigned v = static_cast<unsigned char>(bytes[i]) << 16;
        if (rest == 2) v |= static_cast<unsigned char>(bytes[i + 1]) << 8;
        out += kAlphabet[v >> 18 & 63];
        out += kAlphabet[v >> 12 & 63];
        if (rest == 2) out += kAlphabet[v >> 6 & 63];
        if (padding) out += rest == 2 ? "=" : "==";
    }
    return out;
}

bool from_base64(std::string_view text, std::string& out) {
    out.clear();
    unsigned v = 0;
    int bits = 0;
    size_t padding = 0;
    for (const char c : text) {
        int d;
        if (c >= 'A' && c <= 'Z')
            d = c - 'A';
        else if (c >= 'a' && c <= 'z')
            d = c - 'a' + 26;
        else if (c >= '0' && c <= '9')
            d = c - '0' + 52;
        else if (c == '+')
            d = 62;
        else if (c == '/')
            d = 63;
        else if (c == '=') {
            ++padding;
            continue;
        } else
            return false;
        if (padding) return false;  // nothing after the padding
        v = (v << 6 | static_cast<unsigned>(d)) & 0xFFFFFF;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>(v >> bits & 0xFF);
        }
    }
    return padding <= 2 && (text.size() % 4 == 0 || padding == 0);
}

std::string size(std::uintmax_t bytes) {
    static constexpr const char* units[] = {"B", "kB", "MB", "GB", "TB"};
    // Tenths of the unit, in integers: no floating point, and no rounding up to "1000 kB".
    std::uintmax_t whole = bytes, tenths = 0;
    int unit = 0;
    while (whole >= 1000 && unit < 4) {
        tenths = (whole % 1000) / 100;
        whole /= 1000;
        ++unit;
    }
    if (unit == 0 || whole >= 100) return std::to_string(whole) + " " + units[unit];
    return std::to_string(whole) + "," + std::to_string(tenths) + " " + units[unit];
}

std::string number(long n) {
    std::string s = std::to_string(n < 0 ? -n : n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ".");
    return (n < 0 ? "-" : "") + s;
}

std::string count(long n, std::string_view singular, std::string_view plural) {
    return std::to_string(n) + " " + std::string(n == 1 || n == -1 ? singular : plural);
}

std::string tally(std::initializer_list<Tally> parts) {
    std::string out;
    for (const Tally& t : parts)
        if (t.n) out += (out.empty() ? "" : ", ") + count(t.n, t.singular, t.plural);
    return out;
}

int distance(std::string_view a, std::string_view b) {
    std::vector<int> row(b.size() + 1), above(b.size() + 1), twice(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) above[j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        row[0] = static_cast<int>(i);
        for (size_t j = 1; j <= b.size(); ++j) {
            row[j] = std::min({above[j] + 1, row[j - 1] + 1, above[j - 1] + (a[i - 1] != b[j - 1])});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
                row[j] = std::min(row[j], twice[j - 2] + 1);
        }
        twice = above;
        above = row;
    }
    return above[b.size()];
}

int fuzzy(std::string_view needle_raw, std::string_view haystack_raw) {
    const std::string needle = plain(needle_raw);
    const std::string hay = plain(haystack_raw);
    if (needle.empty()) return 0;
    if (const size_t at = hay.find(needle); at != std::string::npos) {
        const bool word = at == 0 || !std::isalnum(static_cast<unsigned char>(hay[at - 1]));
        return 1000 - static_cast<int>(std::min<size_t>(at, 200)) + (word ? 300 : 0) + (at == 0 ? 200 : 0) -
               static_cast<int>(std::min<size_t>(hay.size() - needle.size(), 150));
    }
    int score = 0;
    size_t position = 0;
    size_t previous = std::string::npos;
    for (const char c : needle) {
        if (c == ' ') continue;
        const size_t at = hay.find(c, position);
        if (at == std::string::npos) return -1;
        const bool word = at == 0 || !std::isalnum(static_cast<unsigned char>(hay[at - 1]));
        score += word ? 12 : 2;
        if (previous != std::string::npos && at == previous + 1)
            score += 8;
        else if (previous != std::string::npos)
            score -= static_cast<int>(std::min<size_t>(at - previous, 10));
        previous = at;
        position = at + 1;
    }
    return std::max(score, 0);
}

bool valid_utf8(std::string_view s) {
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        std::size_t more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 9;
        if (more == 9 || (more == 1 && c < 0xC2) || i + more >= s.size() + (more ? 0 : 1)) return false;
        std::uint32_t cp = more == 0 ? c : more == 1 ? (c & 0x1F) : more == 2 ? (c & 0x0F) : (c & 0x07);
        for (std::size_t k = 1; k <= more; ++k) {
            const auto d = static_cast<unsigned char>(s[i + k]);
            if ((d & 0xC0) != 0x80) return false;
            cp = cp << 6 | (d & 0x3F);
        }
        if ((more == 2 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) ||
            (more == 3 && (cp < 0x10000 || cp > 0x10FFFF)))
            return false;
        i += more + 1;
    }
    return true;
}

bool language_tag(std::string_view tag) {
    if (tag.empty()) return true;
    if (tag.front() == '-' || tag.back() == '-' || tag.find("--") != std::string_view::npos) return false;
    const auto parts = text::split(tag, '-');
    if (parts.empty() || tag.size() > 35 || parts[0].size() < 2 || parts[0].size() > 3) return false;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].empty() || parts[i].size() > 8) return false;
        for (char ch : parts[i]) {
            const bool letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
            if (!letter && !(i > 0 && ch >= '0' && ch <= '9')) return false;
        }
    }
    return true;
}

}  // namespace studium::text
