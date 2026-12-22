// External programs. Arguments go straight to exec: no shell ever interprets them.
#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace studium::process {

struct Output {
    int code = -1;
    std::string out;
    std::string err;
    bool truncated = false;
    bool ok() const { return code == 0; }
};

using Environment = std::vector<std::pair<std::string, std::string>>;

// For the whole life of the process: what it creates, and what its programs create, is its owner's alone
// (umask 077), and a crash writes no image of its memory to disk, where the texts it held would stay
// (core size 0; STUDIUM_DEPURA=1 keeps the system's limit, for debugging).
void restrict_self();

std::string which(std::string_view name);  // absolute path, or ""
std::vector<std::string> split_command(
    std::string_view line);  // 'emacs -nw' -> {"emacs", "-nw"}; throws on open quotes
// The output is kept up to `max_output` bytes (0: kCaptureLimit) and the errors up to kErrorLimit; the rest is
// read and dropped, and `truncated` says so.
inline constexpr size_t kCaptureLimit = 256u << 20;
inline constexpr size_t kErrorLimit = 1u << 20;
Output capture(const std::vector<std::string>& argv, const Environment& extra = {}, std::string_view input = {},
               size_t max_output = 0, const std::string& directory = {});
void background(const std::vector<std::string>& argv, const Environment& extra = {});

// Runs a program as a filter, in bounded memory: `source` fills its standard input (it returns how many bytes it
// wrote into the buffer, 0 at the end) and every piece of its standard output goes to `sink`, which stops the
// program by returning false: it is killed, and `stopped` says so. An exception from either callback kills the
// program too and goes on to the caller. Standard error is kept, up to 64 KiB.
struct Filtered {
    int code = -1;
    std::string err;
    bool stopped = false;
    bool ok() const { return code == 0 && !stopped; }
};
using Source = std::function<size_t(char* buffer, size_t capacity)>;
using Sink = std::function<bool(std::string_view piece)>;
Filtered filter(const std::vector<std::string>& argv, const Source& source, const Sink& sink);
int foreground(const std::vector<std::string>& argv, const std::string& directory = {}, const Environment& extra = {});

// A program that needs the terminal itself, to ask the person something only it may read: the passphrase of a
// key. Studium never sees what is typed. The interface lends the terminal (it leaves the screen, says `why`,
// runs the program and comes back); in the shell the terminal is already the program's. Without a terminal
// (a script, a test) nothing runs and the answer is -1.
using Lender = std::function<int(const std::vector<std::string>& argv, std::string_view why)>;
void lend_terminal(Lender lender);  // set by the interface while it owns the screen; {} gives it back
int with_terminal(const std::vector<std::string>& argv, std::string_view why);

}  // namespace studium::process
