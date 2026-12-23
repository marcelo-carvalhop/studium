// External programs. Arguments go straight to exec: no shell ever interprets them.
#pragma once
#include <atomic>
#include <chrono>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace studium::process {

// How a program ended, said once: a code of its own, a signal, never started, past its time, or cancelled.
enum class Ending { exited, signaled, not_started, timed_out, cancelled };

struct Output {
    int code = -1;  // the exit code; 128 + the signal when killed by one; 127 when it never started
    std::string out;
    std::string err;
    bool truncated = false;
    Ending ending = Ending::not_started;
    int signal = 0;
    bool ok() const { return ending == Ending::exited && code == 0; }
    // In words, for a message: "terminou com o código 2", "foi encerrado pelo sinal 9", "não pôde ser iniciado:
    // …", "passou do limite de 30 s", "foi cancelado".
    std::string reason() const;
};

using Environment = std::vector<std::pair<std::string, std::string>>;

// The longest a program run by capture() may take when the call says nothing: no wait is endless.
inline constexpr std::chrono::milliseconds kDefaultTimeout{10 * 60 * 1000};

struct Options {
    Environment extra;              // added to the inherited environment, replacing what has the same name
    std::vector<std::string> drop;  // inherited variables left out: a name, or a prefix ending in '*'
    std::vector<std::string> keep;  // names kept even when a prefix in `drop` covers them
    std::string_view input;
    size_t max_output = 0;  // 0: kCaptureLimit
    std::string directory;  // "" : the current one
    // Past this the program and every process it started are ended (SIGTERM, then SIGKILL two seconds later).
    // Zero means none: only for what the person waits on and can interrupt.
    std::chrono::milliseconds timeout = kDefaultTimeout;
    const std::atomic<bool>* cancel = nullptr;  // set by another thread: the program is ended the same way
};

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
// The same, with every choice. The program runs in a process group of its own: when it ends, whatever it left
// running in that group is ended too, so no descendant keeps a pipe open and no wait lasts past the deadline.
Output run(const std::vector<std::string>& argv, const Options& options);

// Whether the Pandoc on the PATH has --sandbox (2.15 and later): it then reads only the files on its command line,
// and fetches nothing. Asked once.
bool pandoc_sandbox();

// capture() for Git: no inherited GIT_ variable reaches it (GIT_DIR, GIT_WORK_TREE, GIT_INDEX_FILE,
// GIT_CONFIG_PARAMETERS, GIT_EXTERNAL_DIFF, GIT_SSH_COMMAND…), so the repository, the index and the programs Git
// runs are the ones the call names; the person's own configuration files (GIT_CONFIG_GLOBAL, GIT_CONFIG_SYSTEM,
// GIT_CONFIG_NOSYSTEM) are kept. `extra` comes after, so a call can still set what it needs.
Output git(const std::vector<std::string>& argv, const Environment& extra = {}, std::string_view input = {},
           size_t max_output = 0, const std::string& directory = {});
// The same with every option of run (a time limit, a cancellation); the GIT_ variables are left out the same way.
Output git_with(const std::vector<std::string>& argv, Options options);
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
// The same through several programs, each one's output going straight to the next one's input, as in a shell
// pipeline (gzip, then age): `source` feeds the first, `sink` takes the last one's output. All of them, and what
// they start, end together. The code is that of the first stage that did not end well.
Filtered pipeline(const std::vector<std::vector<std::string>>& stages, const Source& source, const Sink& sink);
int foreground(const std::vector<std::string>& argv, const std::string& directory = {}, const Environment& extra = {});

// A program that needs the terminal itself, to ask the person something only it may read: the passphrase of a
// key. Studium never sees what is typed. The interface lends the terminal (it leaves the screen, says `why`,
// runs the program and comes back); in the shell the terminal is already the program's. Without a terminal
// (a script, a test) nothing runs and the answer is -1.
using Lender = std::function<int(const std::vector<std::string>& argv, std::string_view why)>;
void lend_terminal(Lender lender);  // set by the interface while it owns the screen; {} gives it back
int with_terminal(const std::vector<std::string>& argv, std::string_view why);

}  // namespace studium::process
