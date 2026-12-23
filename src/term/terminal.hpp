// The real terminal: raw mode, alternate screen, signals and output. One instance at a time.
#pragma once
#include <termios.h>

#include <string>
#include <string_view>
#include <vector>

#include "term/canvas.hpp"
#include "term/key.hpp"

namespace studium {

ColorMode detect_color(std::string_view preference);  // auto, 24bit, 256, 16, mono
bool terminal_speaks_utf8();

class Terminal {
public:
    ~Terminal() { leave(); }

    void enter(bool mouse);
    void leave();
    bool active() const { return active_; }

    std::pair<int, int> size() const;
    void present(const Canvas& next, ColorMode mode, bool inherit_background);  // writes only what changed
    void forget() { previous_ = Canvas(); }                                     // the next frame is complete
    void title(std::string_view text);

    struct Wake {
        std::vector<Key> keys;
        bool resized = false;
        bool resumed = false;
        bool terminate = false;
        std::vector<int> ready;  // watched descriptors with data
    };
    Wake wait(int timeout_ms, const std::vector<int>& watched);

    void suspend();  // Ctrl+Z

private:
    void write(std::string_view s);

    termios saved_{};
    bool active_ = false;
    bool mouse_ = false;
    Canvas previous_;
    KeyDecoder decoder_;
};

// The keys alone, for a moment, outside the interface (teclado testa): no echo, no lines, no signals from the
// keyboard, and pasted text marked as such; no screen is drawn. The terminal goes back as it was when this goes
// out of scope, whatever ends it.
class RawKeys {
public:
    RawKeys();
    ~RawKeys();
    RawKeys(const RawKeys&) = delete;
    RawKeys& operator=(const RawKeys&) = delete;
    bool active() const { return active_; }
    // What arrived within `milliseconds`; "" when nothing did. `closed` becomes true when the terminal went away.
    std::string read(int milliseconds, bool& closed);
    void write(std::string_view s);  // a line ends in "\r\n": the terminal does not turn "\n" into it now

private:
    termios saved_{};
    bool active_ = false;
};

}  // namespace studium
