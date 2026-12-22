#include "term/key.hpp"

#include <array>
#include <cstdlib>

#include "base/text.hpp"

namespace studium {

namespace {

void modifiers(Key& key, int code) {  // xterm: 1 + shift(1) + alt(2) + ctrl(4)
    const int bits = code - 1;
    if (bits <= 0) return;
    key.shift = bits & 1;
    key.alt = bits & 2;
    key.ctrl = bits & 4;
}

Key::Code final_letter(char c) {
    switch (c) {
        case 'A': return Key::Up;
        case 'B': return Key::Down;
        case 'C': return Key::Right;
        case 'D': return Key::Left;
        case 'H': return Key::Home;
        case 'F': return Key::End;
        case 'P': return Key::F1;
        case 'Q': return Key::F2;
        case 'R': return Key::F3;
        case 'S': return Key::F4;
        case 'Z': return Key::BackTab;
        default: return Key::None;
    }
}

Key::Code tilde_number(int n) {
    switch (n) {
        case 1:
        case 7: return Key::Home;
        case 2: return Key::Insert;
        case 3: return Key::Delete;
        case 4:
        case 8: return Key::End;
        case 5: return Key::PageUp;
        case 6: return Key::PageDown;
        case 11: return Key::F1;
        case 12: return Key::F2;
        case 13: return Key::F3;
        case 14: return Key::F4;
        case 15: return Key::F5;
        case 17: return Key::F6;
        case 18: return Key::F7;
        case 19: return Key::F8;
        case 20: return Key::F9;
        case 21: return Key::F10;
        case 23: return Key::F11;
        case 24: return Key::F12;
        default: return Key::None;
    }
}

}  // namespace

Key Key::parse(std::string_view name) {
    Key key;
    std::string rest(name);
    while (true) {
        if (text::starts_with(rest, "ctrl+")) {
            key.ctrl = true;
            rest = rest.substr(5);
        } else if (text::starts_with(rest, "alt+")) {
            key.alt = true;
            rest = rest.substr(4);
        } else if (text::starts_with(rest, "shift+")) {
            key.shift = true;
            rest = rest.substr(6);
        } else
            break;
    }
    static const std::array<std::pair<std::string_view, Code>, 18> names = {{{"enter", Enter},
                                                                             {"tab", Tab},
                                                                             {"backtab", BackTab},
                                                                             {"esc", Escape},
                                                                             {"backspace", Backspace},
                                                                             {"delete", Delete},
                                                                             {"insert", Insert},
                                                                             {"up", Up},
                                                                             {"down", Down},
                                                                             {"left", Left},
                                                                             {"right", Right},
                                                                             {"home", Home},
                                                                             {"end", End},
                                                                             {"pageup", PageUp},
                                                                             {"pagedown", PageDown},
                                                                             {"wheelup", WheelUp},
                                                                             {"wheeldown", WheelDown},
                                                                             {"space", Char}}};
    for (const auto& [label, code] : names) {
        if (rest == label) {
            key.code = code;
            if (code == Char) key.ch = ' ';
            return key;
        }
    }
    if (rest.size() >= 2 && rest[0] == 'F' && rest[1] >= '1' && rest[1] <= '9') {
        const int n = std::atoi(rest.c_str() + 1);
        if (n >= 1 && n <= 12) {
            key.code = static_cast<Code>(F1 + n - 1);
            return key;
        }
    }
    if (!rest.empty()) {
        size_t i = 0;
        key.code = Char;
        key.ch = text::decode(rest, i);
    }
    return key;
}

size_t KeyDecoder::consume(std::string_view s, Key& key, bool flush) const {
    const unsigned char b = static_cast<unsigned char>(s[0]);
    if (b == 0x1B) {
        if (s.size() == 1) {
            if (!flush) return 0;
            key.code = Key::Escape;
            return 1;
        }
        const char second = s[1];
        if (second == 'O') {
            if (s.size() < 3) {
                if (!flush) return 0;
                key.code = Key::Escape;
                return 1;
            }
            key.code = s[2] == 'M' ? Key::Enter : final_letter(s[2]);
            return 3;
        }
        if (second == '[') {
            if (s.size() > 2 && s[2] == '[') {  // Linux console function keys
                if (s.size() < 4) return flush ? 3 : 0;
                if (s[3] >= 'A' && s[3] <= 'E') key.code = static_cast<Key::Code>(Key::F1 + (s[3] - 'A'));
                return 4;
            }
            // Parameters and intermediates (0x20 to 0x3F), then the final byte (0x40 to 0x7E). Anything else, or
            // a sequence longer than any terminal sends, is dropped: a stray byte cannot hold the input back.
            size_t end = 2;
            while (end < s.size() && s[end] >= 0x20 && s[end] <= 0x3F && end < kLongestSequence) ++end;
            if (end >= kLongestSequence) return end;
            if (end >= s.size()) return flush ? s.size() : 0;
            if (!(s[end] >= 0x40 && s[end] <= 0x7E)) return end;
            const std::string_view body = s.substr(2, end - 2);
            const char final = s[end];
            if (!body.empty() && body[0] == '<' && (final == 'M' || final == 'm')) {  // SGR mouse
                const auto parts = text::split(body.substr(1), ';');
                if (parts.size() == 3) {
                    const int button = std::atoi(parts[0].c_str());
                    key.x = std::atoi(parts[1].c_str()) - 1;
                    key.y = std::atoi(parts[2].c_str()) - 1;
                    key.shift = button & 4;
                    key.ctrl = false;
                    if ((button & 64) && final == 'M')
                        key.code = (button & 3) == 0 ? Key::WheelUp : (button & 3) == 1 ? Key::WheelDown : Key::None;
                    else if (final == 'M' && (button & 0x23) == 0)
                        key.code = Key::Click;
                }
                return end + 1;
            }
            const auto parts = text::split(body, ';');
            const int first = parts.empty() ? 0 : std::atoi(parts[0].c_str());
            if (parts.size() > 1) modifiers(key, std::atoi(parts[1].c_str()));
            if (final == '~') {
                if (first == 200)
                    key.code = Key::Paste;
                else
                    key.code = tilde_number(first);
            } else if (final == 'u' && first > 0) {  // CSI u
                key.code = first == 13 ? Key::Enter : first == 9 ? Key::Tab : first == 27 ? Key::Escape : Key::Char;
                key.ch = static_cast<char32_t>(first);
            } else {
                key.code = final_letter(final);
                if (key.code == Key::BackTab) key.shift = true;
            }
            return end + 1;
        }
        if (second == 0x1B) {
            key.code = Key::Escape;
            return 1;
        }
        Key inner;  // Alt + key arrives as ESC key
        const size_t used = consume(s.substr(1), inner, flush);
        if (used == 0) return 0;
        key = inner;
        key.alt = true;
        return used + 1;
    }
    if (b == '\r' || b == '\n') {
        key.code = Key::Enter;
        return 1;
    }
    if (b == '\t') {
        key.code = Key::Tab;
        return 1;
    }
    if (b == 0x7F || b == 0x08) {
        key.code = Key::Backspace;
        return 1;
    }
    if (b < 0x20) {
        key.code = Key::Char;
        key.ctrl = true;
        key.ch = b == 0 ? U' ' : b <= 26 ? static_cast<char32_t>('a' + b - 1) : static_cast<char32_t>("[\\]^_"[b - 27]);
        return 1;
    }
    const size_t need = b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
    if (s.size() < need && !flush) return 0;
    size_t i = 0;
    key.code = Key::Char;
    key.ch = text::decode(s, i);
    return i;
}

void KeyDecoder::feed(std::string_view bytes, std::vector<Key>& out, bool flush) {
    buffer_ += bytes;
    const auto keep = [this](std::string_view piece) {  // a paste is text for a field: bounded, the rest dropped
        if (pasted_.size() < kLongestPaste) pasted_ += piece.substr(0, kLongestPaste - pasted_.size());
    };
    size_t used = 0;
    while (used < buffer_.size()) {
        const std::string_view rest = std::string_view(buffer_).substr(used);
        if (pasting_) {
            const size_t end = rest.find("\x1b[201~");
            if (end == std::string_view::npos) {
                if (rest.size() > 6) {  // keep a possible partial terminator
                    keep(rest.substr(0, rest.size() - 6));
                    used += rest.size() - 6;
                }
                break;
            }
            keep(rest.substr(0, end));
            used += end + 6;
            pasting_ = false;
            Key key = Key::of(Key::Paste);
            key.text = std::move(pasted_);
            pasted_.clear();
            out.push_back(std::move(key));
            continue;
        }
        Key key;
        const size_t n = consume(rest, key, flush);
        if (n == 0) break;
        used += n;
        if (key.code == Key::Paste) {
            pasting_ = true;
            continue;
        }
        if (key.code != Key::None) out.push_back(std::move(key));
    }
    buffer_.erase(0, used);
}

}  // namespace studium
