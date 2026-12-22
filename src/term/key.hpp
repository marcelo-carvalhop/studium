// Keyboard and mouse input, decoded from the terminal byte stream.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace studium {

struct Key {
    enum Code {
        None,
        Char,
        Enter,
        Tab,
        BackTab,
        Escape,
        Backspace,
        Delete,
        Insert,
        Up,
        Down,
        Left,
        Right,
        Home,
        End,
        PageUp,
        PageDown,
        F1,
        F2,
        F3,
        F4,
        F5,
        F6,
        F7,
        F8,
        F9,
        F10,
        F11,
        F12,
        Click,
        DoubleClick,
        WheelUp,
        WheelDown,
        Paste
    };
    Code code = None;
    char32_t ch = 0;
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    int x = 0, y = 0;  // mouse
    std::string text;  // paste

    bool is(char32_t c) const { return code == Char && ch == c && !ctrl && !alt; }
    bool is(Code c) const { return code == c && !ctrl && !alt; }
    bool with_ctrl(char32_t c) const { return code == Char && ch == c && ctrl && !alt; }
    bool with_alt(char32_t c) const { return code == Char && ch == c && alt && !ctrl; }
    bool printable() const { return code == Char && !ctrl && !alt && ch >= 0x20 && ch != 0x7F; }

    static Key of(char32_t c) {
        Key k;
        k.code = Char;
        k.ch = c;
        return k;
    }
    static Key of(Code c) {
        Key k;
        k.code = c;
        return k;
    }
    static Key parse(std::string_view name);  // "n", "F2", "enter", "ctrl+s", "alt+x": tests and scripts
};

class KeyDecoder {
public:
    static constexpr size_t kLongestSequence = 64;     // bytes of an escape sequence, final byte excluded
    static constexpr size_t kLongestPaste = 1u << 20;  // bytes of a paste kept for the field that receives it
    // Appends complete keys to `out`. With `flush`, a pending ESC becomes the Escape key.
    void feed(std::string_view bytes, std::vector<Key>& out, bool flush = false);
    bool pending() const { return !buffer_.empty(); }

private:
    size_t consume(std::string_view s, Key& key, bool flush) const;  // 0: incomplete
    std::string buffer_;
    bool pasting_ = false;
    std::string pasted_;
};

}  // namespace studium
