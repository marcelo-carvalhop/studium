#include "term/terminal.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>

#include "base/text.hpp"

namespace studium {

namespace {

int g_pipe[2] = {-1, -1};
volatile sig_atomic_t g_raw = 0;
termios g_original{};

// Alternate screen, bracketed paste and mouse off; cursor back to the user's shape.
constexpr char kLeave[] = "\x1b[?2026l\x1b[?1006l\x1b[?1000l\x1b[?2004l\x1b[0m\x1b[0 q\x1b[?25h\x1b[?1049l";

void on_signal(int number) {
    const int saved = errno;
    const char byte = static_cast<char>(number);
    (void)!::write(g_pipe[1], &byte, 1);
    errno = saved;
}

// A crash must never leave the terminal unusable.
void on_crash(int number) {
    if (g_raw) {
        (void)!::write(STDOUT_FILENO, kLeave, sizeof kLeave - 1);
        ::tcsetattr(STDIN_FILENO, TCSANOW, &g_original);
    }
    ::signal(number, SIG_DFL);
    ::raise(number);
}

void install_signals() {
    if (g_pipe[0] >= 0) return;
    if (::pipe2(g_pipe, O_CLOEXEC | O_NONBLOCK) != 0) return;
    struct sigaction action {};
    action.sa_handler = on_signal;
    action.sa_flags = SA_RESTART;
    for (const int s : {SIGWINCH, SIGTERM, SIGHUP, SIGINT, SIGCONT}) ::sigaction(s, &action, nullptr);
    action.sa_handler = on_crash;
    action.sa_flags = static_cast<int>(SA_RESETHAND);
    for (const int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) ::sigaction(s, &action, nullptr);
    ::signal(SIGPIPE, SIG_IGN);
}

}  // namespace

ColorMode detect_color(std::string_view preference) {
    if (preference == "24bit") return ColorMode::TrueColor;
    if (preference == "256") return ColorMode::Indexed;
    if (preference == "16") return ColorMode::Ansi;
    if (preference == "mono") return ColorMode::Mono;
    if (const char* none = std::getenv("NO_COLOR"); none && *none) return ColorMode::Mono;
    const std::string_view depth = std::getenv("COLORTERM") ? std::getenv("COLORTERM") : "";
    if (depth == "truecolor" || depth == "24bit") return ColorMode::TrueColor;
    const std::string_view term = std::getenv("TERM") ? std::getenv("TERM") : "";
    if (term.find("direct") != std::string_view::npos || text::starts_with(term, "xterm-kitty") ||
        text::starts_with(term, "alacritty") || text::starts_with(term, "foot") || text::starts_with(term, "wezterm"))
        return ColorMode::TrueColor;
    if (term.find("256color") != std::string_view::npos) return ColorMode::Indexed;
    if (term == "dumb" || term.empty()) return ColorMode::Mono;
    return ColorMode::Ansi;
}

bool terminal_speaks_utf8() {
    for (const char* name : {"LC_ALL", "LC_CTYPE", "LANG"}) {
        const char* value = std::getenv(name);
        if (!value || !*value) continue;
        const std::string lower = text::fold(value);
        return lower.find("utf-8") != std::string::npos || lower.find("utf8") != std::string::npos;
    }
    return false;
}

void Terminal::write(std::string_view s) {
    while (!s.empty()) {
        const ssize_t n = ::write(STDOUT_FILENO, s.data(), s.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN) {
                pollfd p{STDOUT_FILENO, POLLOUT, 0};
                ::poll(&p, 1, 100);
                continue;
            }
            return;
        }
        s.remove_prefix(static_cast<size_t>(n));
    }
}

void Terminal::enter(bool mouse) {
    if (active_) return;
    install_signals();
    ::tcgetattr(STDIN_FILENO, &saved_);
    g_original = saved_;
    termios raw = saved_;
    raw.c_iflag &= ~static_cast<tcflag_t>(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~static_cast<tcflag_t>(OPOST);
    raw.c_cflag |= CS8;
    raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    active_ = true;
    g_raw = 1;
    mouse_ = mouse;
    write("\x1b[?1049h\x1b[?25l\x1b[?2004h\x1b[6 q");
    if (mouse) write("\x1b[?1000h\x1b[?1006h");
    forget();
}

void Terminal::leave() {
    if (!active_) return;
    write({kLeave, sizeof kLeave - 1});
    ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_);
    active_ = false;
    g_raw = 0;
}

void Terminal::suspend() {
    const bool mouse = mouse_;
    leave();
    ::kill(0, SIGTSTP);
    enter(mouse);
}

std::pair<int, int> Terminal::size() const {
    winsize ws{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) return {ws.ws_col, ws.ws_row};
    return {80, 24};
}

void Terminal::title(std::string_view text) { write("\x1b]2;" + text::printable(text) + "\x07"); }

void Terminal::present(const Canvas& next, ColorMode mode, bool inherit_background) {
    std::string body;
    next.diff(previous_, mode, inherit_background, body);
    std::string out = "\x1b[?2026h\x1b[?25l";  // synchronized update: the terminal shows whole frames
    out += body;
    if (next.cursor) {
        out += "\x1b[" + std::to_string(next.cursor->second + 1) + ";" + std::to_string(next.cursor->first + 1) +
               "H\x1b[?25h";
    }
    out += "\x1b[?2026l";
    if (!body.empty() || next.cursor != previous_.cursor) write(out);
    previous_ = next;
    previous_.hits.clear();
}

Terminal::Wake Terminal::wait(int timeout_ms, const std::vector<int>& watched) {
    Wake wake;
    std::vector<pollfd> fds = {{STDIN_FILENO, POLLIN, 0}, {g_pipe[0], POLLIN, 0}};
    for (const int fd : watched) fds.push_back({fd, POLLIN, 0});
    int ready = ::poll(fds.data(), fds.size(), timeout_ms);
    if (ready <= 0) return wake;
    if (fds[1].revents & POLLIN) {
        char bytes[64];
        const ssize_t n = ::read(g_pipe[0], bytes, sizeof bytes);
        for (ssize_t i = 0; i < n; ++i) {
            if (bytes[i] == SIGWINCH)
                wake.resized = true;
            else if (bytes[i] == SIGCONT)
                wake.resumed = true;
            else
                wake.terminate = true;
        }
    }
    if (fds[0].revents & (POLLIN | POLLHUP | POLLERR)) {
        char bytes[4096];
        const ssize_t n = ::read(STDIN_FILENO, bytes, sizeof bytes);
        if (n > 0) {
            decoder_.feed({bytes, static_cast<size_t>(n)}, wake.keys);
            // A lone ESC is a key; the bytes of an arrow arrive together. 25 ms tells them apart.
            while (decoder_.pending()) {
                pollfd p{STDIN_FILENO, POLLIN, 0};
                if (::poll(&p, 1, 25) > 0) {
                    const ssize_t more = ::read(STDIN_FILENO, bytes, sizeof bytes);
                    if (more <= 0) break;
                    decoder_.feed({bytes, static_cast<size_t>(more)}, wake.keys);
                } else {
                    decoder_.feed({}, wake.keys, true);
                    break;
                }
            }
        } else if (n == 0 || (fds[0].revents & (POLLHUP | POLLERR))) {
            wake.terminate = true;  // the terminal is gone
        }
    }
    for (size_t i = 2; i < fds.size(); ++i)
        if (fds[i].revents) wake.ready.push_back(fds[i].fd);
    return wake;
}

RawKeys::RawKeys() {
    if (!::isatty(STDIN_FILENO) || ::tcgetattr(STDIN_FILENO, &saved_) != 0) return;
    termios raw = saved_;
    raw.c_iflag &= ~static_cast<tcflag_t>(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~static_cast<tcflag_t>(OPOST);
    raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    active_ = ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == 0;
    if (active_) write("\x1b[?2004h");  // bracketed paste
}

RawKeys::~RawKeys() {
    if (!active_) return;
    write("\x1b[?2004l");
    ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_);
}

std::string RawKeys::read(int milliseconds, bool& closed) {
    pollfd p{STDIN_FILENO, POLLIN, 0};
    if (::poll(&p, 1, milliseconds) <= 0) return {};
    char b[256];
    const ssize_t n = ::read(STDIN_FILENO, b, sizeof b);
    if (n <= 0) {
        closed = n == 0 || (errno != EINTR && errno != EAGAIN);
        return {};
    }
    return {b, static_cast<size_t>(n)};
}

void RawKeys::write(std::string_view s) {
    while (!s.empty()) {
        const ssize_t n = ::write(STDOUT_FILENO, s.data(), s.size());
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return;
        }
        s.remove_prefix(static_cast<size_t>(n));
    }
}

}  // namespace studium
