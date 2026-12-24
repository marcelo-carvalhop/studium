#include "base/process.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <thread>
#include <vector>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/log.hpp"
#include "base/text.hpp"

extern char** environ;

namespace studium::process {

void restrict_self() {
    ::umask(077);
    const char* debug = std::getenv("STUDIUM_DEPURA");
    if (debug && *debug && std::string_view(debug) != "0") return;
    struct ::rlimit core {};
    if (::getrlimit(RLIMIT_CORE, &core) == 0) {
        core.rlim_cur = 0;
        ::setrlimit(RLIMIT_CORE, &core);
    }
}

namespace {

// True when `name` is one of `list`: a name, or a prefix ending in '*'.
bool listed(std::string_view name, const std::vector<std::string>& list) {
    for (const std::string& entry : list) {
        if (!entry.empty() && entry.back() == '*'
                ? text::starts_with(name, std::string_view(entry).substr(0, entry.size() - 1))
                : name == entry)
            return true;
    }
    return false;
}

// environ + extra, laid out for exec, without what `drop` leaves out (and `keep` does not keep).
struct Block {
    std::vector<std::string> storage;
    std::vector<char*> pointers;

    explicit Block(const Environment& extra, const std::vector<std::string>& drop = {},
                   const std::vector<std::string>& keep = {}) {
        for (char** e = environ; *e; ++e) {
            const std::string_view item = *e;
            const std::string_view name = item.substr(0, item.find('='));
            bool replaced = false;
            for (const auto& [key, value] : extra) {
                if (name == key) replaced = true;
            }
            if (!replaced && !drop.empty() && listed(name, drop) && !listed(name, keep)) replaced = true;
            if (!replaced) storage.emplace_back(item);
        }
        for (const auto& [key, value] : extra) storage.push_back(key + "=" + value);
        for (std::string& s : storage) pointers.push_back(s.data());
        pointers.push_back(nullptr);
    }
};

std::vector<char*> arguments(const std::vector<std::string>& argv) {
    std::vector<char*> out;
    for (const std::string& a : argv) out.push_back(const_cast<char*>(a.c_str()));
    out.push_back(nullptr);
    return out;
}

int exit_code(int status) { return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status); }

// Writes to the input of a program that may have stopped reading, without the SIGPIPE that would end Studium
// itself: the signal is held for this thread while it writes, and the one this write raised is taken back.
ssize_t write_quietly(int fd, const void* data, size_t size) {
    sigset_t only_pipe, previous;
    ::sigemptyset(&only_pipe);
    ::sigaddset(&only_pipe, SIGPIPE);
    ::pthread_sigmask(SIG_BLOCK, &only_pipe, &previous);
    const ssize_t n = ::write(fd, data, size);
    const int error = errno;
    if (n < 0 && error == EPIPE) {
        const timespec now{0, 0};
        ::sigtimedwait(&only_pipe, nullptr, &now);
    }
    ::pthread_sigmask(SIG_SETMASK, &previous, nullptr);
    errno = error;
    return n;
}

}  // namespace

std::string which(std::string_view name) {
    if (name.empty()) return {};
    const auto executable = [](const std::string& p) {
        return ::access(p.c_str(), X_OK) == 0 && !files::is_directory(p);
    };
    if (name.find('/') != std::string_view::npos) {
        const std::string p = files::expand(name);
        return executable(p) ? p : std::string();
    }
    const char* path = std::getenv("PATH");
    for (const std::string& folder : text::split(path ? path : "/usr/local/bin:/usr/bin:/bin", ':')) {
        const std::string candidate = files::join(folder.empty() ? "." : folder, name);
        if (executable(candidate)) return candidate;
    }
    return {};
}

std::vector<std::string> split_command(std::string_view line) {
    std::vector<std::string> out;
    std::string current;
    bool started = false;
    char quote = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == quote)
                quote = 0;
            else if (c == '\\' && quote == '"' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\'))
                current += line[++i];
            else
                current += c;
        } else if (c == '\'' || c == '"') {
            quote = c;
            started = true;
        } else if (c == '\\' && i + 1 < line.size()) {
            current += line[++i];
            started = true;
        } else if (c == ' ' || c == '\t') {
            if (started) out.push_back(current);
            current.clear();
            started = false;
        } else {
            current += c;
            started = true;
        }
    }
    if (quote) throw Error("Aspas sem fechamento no comando.");
    if (started) out.push_back(current);
    return out;
}

std::string Output::reason() const {
    switch (ending) {
        case Ending::exited: return "terminou com o código " + std::to_string(code);
        case Ending::signaled: return "foi encerrado pelo sinal " + std::to_string(signal);
        case Ending::not_started: return "não pôde ser iniciado" + (err.empty() ? std::string() : ": " + err);
        case Ending::timed_out: return "passou do tempo-limite e foi encerrado";
        case Ending::cancelled: return "foi cancelado";
    }
    return {};
}

Output capture(const std::vector<std::string>& argv, const Environment& extra, std::string_view input,
               size_t max_output, const std::string& directory) {
    Options o;
    o.extra = extra;
    o.input = input;
    o.max_output = max_output;
    o.directory = directory;
    return run(argv, o);
}

Output git_with(const std::vector<std::string>& argv, Options options) {
    options.drop.push_back("GIT_*");
    for (const char* kept : {"GIT_CONFIG_GLOBAL", "GIT_CONFIG_SYSTEM", "GIT_CONFIG_NOSYSTEM"})
        options.keep.emplace_back(kept);
    return run(argv, options);
}

bool pandoc_sandbox() {
    static const bool supported = [] {
        const std::string pandoc = which("pandoc");
        if (pandoc.empty()) return false;
        Options o;
        o.timeout = std::chrono::seconds(5);
        o.max_output = 4096;
        const Output v = run({pandoc, "--version"}, o);
        // "pandoc 3.1.3", "pandoc.exe 2.9.2.1"
        const size_t space = v.out.find(' ');
        if (!v.ok() || space == std::string::npos) return false;
        int major = 0, minor = 0;
        if (std::sscanf(v.out.c_str() + space + 1, "%d.%d", &major, &minor) != 2) return false;
        return major > 2 || (major == 2 && minor >= 15);
    }();
    return supported;
}

Output git(const std::vector<std::string>& argv, const Environment& extra, std::string_view input, size_t max_output,
           const std::string& directory) {
    Options o;
    o.extra = extra;
    o.drop = {"GIT_*"};
    o.keep = {"GIT_CONFIG_GLOBAL", "GIT_CONFIG_SYSTEM", "GIT_CONFIG_NOSYSTEM"};
    o.input = input;
    o.max_output = max_output;
    o.directory = directory;
    return run(argv, o);
}

namespace {

using Clock = std::chrono::steady_clock;

// The pipes of a run, closed whatever happens.
struct Pipes {
    int in[2] = {-1, -1}, out[2] = {-1, -1}, err[2] = {-1, -1};
    bool open() { return ::pipe2(in, O_CLOEXEC) == 0 && ::pipe2(out, O_CLOEXEC) == 0 && ::pipe2(err, O_CLOEXEC) == 0; }
    static void shut(int& fd) {
        if (fd >= 0) ::close(fd);
        fd = -1;
    }
    ~Pipes() {
        for (int* fd : {&in[0], &in[1], &out[0], &out[1], &err[0], &err[1]}) shut(*fd);
    }
};

// What /proc says of a process: its state, parent and group; nothing when it is gone or cannot be read.
struct Seen {
    char state = 0;
    pid_t parent = 0, group = 0;
};
std::optional<Seen> seen(pid_t pid) {
    char path[32];
    std::snprintf(path, sizeof path, "/proc/%d/stat", static_cast<int>(pid));
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return std::nullopt;
    char buffer[512];
    const ssize_t n = ::read(fd, buffer, sizeof buffer - 1);
    ::close(fd);
    if (n <= 0) return std::nullopt;
    buffer[n] = 0;
    // "pid (name) state parent group ...": the name may hold spaces and parentheses, so it ends at the last ')'.
    const char* after = std::strrchr(buffer, ')');
    Seen out;
    int parent = 0, group = 0;
    if (!after || std::sscanf(after + 1, " %c %d %d", &out.state, &parent, &group) != 3) return std::nullopt;
    out.parent = parent;
    out.group = group;
    return out;
}

// Whether the process is the first of a PID namespace of its own (Bubblewrap's sandbox): /proc says its number
// there is 1. Such a process ignores every signal from outside but SIGKILL and SIGSTOP.
bool namespace_init(pid_t pid) {
    char path[32];
    std::snprintf(path, sizeof path, "/proc/%d/status", static_cast<int>(pid));
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char buffer[4096];
    const ssize_t n = ::read(fd, buffer, sizeof buffer - 1);
    ::close(fd);
    if (n <= 0) return false;
    buffer[n] = 0;
    const char* line = std::strstr(buffer, "\nNSpid:");
    if (!line) return false;
    const char* end = std::strchr(line + 1, '\n');
    std::string_view numbers(line + 7, end ? static_cast<size_t>(end - line - 7) : std::strlen(line + 7));
    const auto words = text::split(text::trim(numbers), '\t');
    return words.size() > 1 && text::trim(words.back()) == "1";
}

// The processes below `leader` that a signal to its group would not end: those that left the group with a session
// of its own (a daemon, the program Bubblewrap starts) and the first process of a PID namespace (Bubblewrap's
// sandbox, which ignores SIGTERM from outside, even while still in the group). Found by the parent each one
// names, so only while the processes between them and the leader live.
std::vector<pid_t> outside_group(pid_t leader) {
    std::vector<std::array<pid_t, 3>> all;  // pid, parent, group
    if (DIR* proc = ::opendir("/proc")) {
        while (const dirent* e = ::readdir(proc)) {
            char* end = nullptr;
            const long number = std::strtol(e->d_name, &end, 10);
            if (number <= 0 || !end || *end) continue;
            if (const auto s = seen(static_cast<pid_t>(number)))
                all.push_back({static_cast<pid_t>(number), s->parent, s->group});
        }
        ::closedir(proc);
    }
    std::vector<pid_t> below = {leader}, out;
    for (size_t k = 0; k < below.size(); ++k)
        for (const auto& [child, parent, group] : all)
            if (parent == below[k]) {
                below.push_back(child);
                if (group != leader || namespace_init(child)) out.push_back(child);
            }
    return out;
}

// The program, its process group, and the end of both. The leader is waited for without being reaped
// (WNOWAIT): while it is a zombie its number cannot be given to another process, so signalling the group never
// reaches anyone else. It is reaped last, after the group was emptied.
struct Group {
    pid_t pid = -1;
    bool exited = false, reaped = false;
    bool stopped = false;  // stopped by the terminal (SIGTTIN, SIGTTOU): it wants a terminal it was not lent
    int status = 0;
    bool done() {  // the leader ended (it stays a zombie until reap)
        if (exited || pid < 0) return true;
        siginfo_t info{};
        while (::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WSTOPPED | WNOHANG | WNOWAIT) < 0)
            if (errno != EINTR) return exited = true;
        if (info.si_pid == pid) {
            if (info.si_code == CLD_STOPPED)
                stopped = stopped || info.si_status == SIGTTIN || info.si_status == SIGTTOU;
            else
                exited = true;
        }
        return exited;
    }
    void signal_all(int sig) const {
        if (pid > 0 && !reaped) ::kill(-pid, sig);
    }
    // Ends a program still running: what a signal to its group would not end (outside_group) at once, with SIGKILL,
    // then `sig` to the group. The group is stopped while the processes below the leader are looked for, so none is
    // born there, nor left orphaned by the leader's end, in between: Bubblewrap ended while it prepares the sandbox
    // would leave the sandbox running, unseen, with the program (TUT-001, UX-009).
    void end(int sig) {
        if (pid <= 0 || reaped || exited) return signal_all(sig);
        ::kill(-pid, SIGSTOP);
        for (int i = 0; i < 400; ++i) {  // up to 200 ms: a call in course ends before the stop
            const auto s = seen(pid);
            if (!s || s->state == 'T' || s->state == 't' || s->state == 'Z' || s->state == 'X') break;
            ::usleep(500);
        }
        for (const pid_t escaped : outside_group(pid)) ::kill(escaped, SIGKILL);
        ::kill(-pid, sig);
        ::kill(-pid, SIGCONT);
    }
    void reap() {
        if (reaped || pid < 0) return;
        while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        reaped = true;
    }
    ~Group() {
        if (pid > 0 && !reaped) {
            end(SIGKILL);
            reap();
        }
    }
};

}  // namespace

Output run(const std::vector<std::string>& argv, const Options& options) {
    Output result;
    if (argv.empty()) return result;
    Pipes p;
    if (!p.open()) {
        result.code = 127;
        result.err = std::strerror(errno);
        return result;
    }
    if (!options.directory.empty() && !files::is_directory(options.directory)) {
        result.code = 127;
        result.err = "a pasta " + files::shorten(options.directory) + " não existe";
        return result;
    }
    posix_spawn_file_actions_t actions;
    ::posix_spawn_file_actions_init(&actions);
    ::posix_spawn_file_actions_adddup2(&actions, p.in[0], 0);
    ::posix_spawn_file_actions_adddup2(&actions, p.out[1], 1);
    ::posix_spawn_file_actions_adddup2(&actions, p.err[1], 2);
    if (!options.directory.empty()) ::posix_spawn_file_actions_addchdir_np(&actions, options.directory.c_str());
    posix_spawnattr_t attributes;
    ::posix_spawnattr_init(&attributes);
    sigset_t none;
    ::sigemptyset(&none);
    ::posix_spawnattr_setsigmask(&attributes, &none);
    sigset_t defaults;  // what the interface ignores or handles comes back to its default in the program
    ::sigemptyset(&defaults);
    for (int s : {SIGPIPE, SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGCHLD}) ::sigaddset(&defaults, s);
    ::posix_spawnattr_setsigdefault(&attributes, &defaults);
    ::posix_spawnattr_setpgroup(&attributes, 0);  // a group of its own, led by the program
    ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);

    Block block(options.extra, options.drop, options.keep);
    auto args = arguments(argv);
    Group group;
    const int failed = ::posix_spawnp(&group.pid, args[0], &actions, &attributes, args.data(), block.pointers.data());
    ::posix_spawn_file_actions_destroy(&actions);
    ::posix_spawnattr_destroy(&attributes);
    Pipes::shut(p.in[0]);
    Pipes::shut(p.out[1]);
    Pipes::shut(p.err[1]);
    if (failed) {
        group.pid = -1;
        result.code = 127;
        result.err = std::strerror(failed);
        return result;
    }

    // Feeding and draining in the same loop, so neither side can block the other; the loop wakes at least every
    // 100 ms to look at the clock, the cancellation and the program.
    std::string_view input = options.input;
    ::fcntl(p.in[1], F_SETFL, O_NONBLOCK);
    if (input.empty()) Pipes::shut(p.in[1]);
    const auto started = Clock::now();
    const bool limited = options.timeout.count() > 0;
    const auto deadline = started + options.timeout;
    Clock::time_point ending_at{};     // when the group was asked to end; SIGKILL two seconds later
    Clock::time_point linger_until{};  // after the program ended, for what it left holding the pipes
    char buffer[65536];
    while (p.out[0] >= 0 || p.err[0] >= 0) {
        const auto now = Clock::now();
        if (result.ending == Ending::not_started) {
            if (options.cancel && options.cancel->load())
                result.ending = Ending::cancelled;
            else if (limited && now >= deadline)
                result.ending = Ending::timed_out;
            if (result.ending != Ending::not_started) {
                group.end(SIGTERM);
                ending_at = now;
            }
        } else if (ending_at != Clock::time_point{} && now - ending_at >= std::chrono::seconds(2)) {
            group.end(SIGKILL);
        }
        if (group.done() && linger_until == Clock::time_point{}) linger_until = now + std::chrono::seconds(1);
        if (group.stopped && result.ending == Ending::not_started) {
            // Waiting for a terminal no one will lend: it ends here instead of at the deadline.
            result.ending = Ending::signaled;
            result.signal = SIGTTIN;
            result.err += result.err.empty() ? "" : "\n";
            result.err += "o programa pediu o terminal";
            group.end(SIGKILL);
            ending_at = now;
        }
        if (linger_until != Clock::time_point{} && now >= linger_until) {
            // The program is gone and something it started still holds the pipes: the group ends now.
            group.signal_all(SIGKILL);
            if (now >= linger_until + std::chrono::seconds(1)) break;
        }
        pollfd fds[3] = {{p.out[0], POLLIN, 0}, {p.err[0], POLLIN, 0}, {p.in[1], POLLOUT, 0}};
        const int ready = ::poll(fds, 3, 100);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int k = 0; k < 2; ++k) {
            int& fd = k == 0 ? p.out[0] : p.err[0];
            if (fd < 0 || !(fds[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            const ssize_t n = ::read(fd, buffer, sizeof buffer);
            if (n > 0) {
                // Nothing a program writes grows the memory without bound: what passes the limit is read and
                // dropped, so the program is never blocked on a full pipe.
                auto& dst = k == 0 ? result.out : result.err;
                const size_t limit = k == 0 ? (options.max_output ? options.max_output : kCaptureLimit) : kErrorLimit;
                auto count = static_cast<size_t>(n);
                if (count > limit - std::min(limit, dst.size())) {
                    count = limit - std::min(limit, dst.size());
                    result.truncated = true;
                }
                dst.append(buffer, count);
            } else if (n == 0 || (errno != EINTR && errno != EAGAIN)) {
                Pipes::shut(fd);
            }
        }
        if (p.in[1] >= 0 && (fds[2].revents & (POLLOUT | POLLERR | POLLHUP))) {
            const ssize_t n = write_quietly(p.in[1], input.data(), input.size());
            if (n > 0) input.remove_prefix(static_cast<size_t>(n));
            if (input.empty() || (n < 0 && errno != EINTR && errno != EAGAIN)) Pipes::shut(p.in[1]);
        }
    }
    Pipes::shut(p.in[1]);
    // The leader may still run (its pipes closed early, or it is between closing them and ending): it has until
    // the deadline, then the group ends. The pauses start at a tenth of a millisecond, the usual case.
    for (useconds_t pause = 100; !group.done(); pause = std::min<useconds_t>(pause * 2, 20000)) {
        const auto now = Clock::now();
        if (group.stopped && result.ending == Ending::not_started) {
            result.ending = Ending::signaled;
            result.signal = SIGTTIN;
            result.err += result.err.empty() ? "o programa pediu o terminal" : "\no programa pediu o terminal";
            group.end(SIGKILL);
            ending_at = now;
        }
        if (result.ending == Ending::not_started) {
            if (options.cancel && options.cancel->load())
                result.ending = Ending::cancelled;
            else if (limited && now >= deadline)
                result.ending = Ending::timed_out;
            if (result.ending != Ending::not_started) {
                group.end(SIGTERM);
                ending_at = now;
            }
        } else if (now - ending_at >= std::chrono::seconds(2)) {
            group.end(SIGKILL);
        }
        ::usleep(pause);
    }
    group.signal_all(SIGKILL);  // whatever the program left running in its group
    group.reap();
    if (result.ending == Ending::timed_out)
        log::write(log::Level::warn, "processo.tempo_limite", "processo", files::name(argv[0]));
    const int status = group.status;
    if (result.ending == Ending::not_started) {
        if (WIFEXITED(status)) {
            result.ending = Ending::exited;
        } else {
            result.ending = Ending::signaled;
            result.signal = WTERMSIG(status);
        }
    }
    result.code = exit_code(status);
    return result;
}

Filtered filter(const std::vector<std::string>& argv, const Source& source, const Sink& sink) {
    return pipeline({argv}, source, sink);
}

Filtered pipeline(const std::vector<std::vector<std::string>>& stages, const Source& source, const Sink& sink) {
    Filtered result;
    if (stages.empty() || std::any_of(stages.begin(), stages.end(), [](const auto& a) { return a.empty(); }))
        return result;
    const size_t n = stages.size();
    // in: Studium -> first stage; links[i]: stage i -> stage i+1; out: last stage -> Studium; err: all stages.
    std::vector<int> fds;
    const auto make_pipe = [&](int(&p)[2]) {
        if (::pipe2(p, O_CLOEXEC) != 0) return false;
        fds.push_back(p[0]);
        fds.push_back(p[1]);
        return true;
    };
    struct Closer {
        std::vector<int>& fds;
        ~Closer() {
            for (int fd : fds)
                if (fd >= 0) ::close(fd);
        }
    } closer{fds};
    const auto shut = [&](int fd) {
        for (int& f : fds)
            if (f == fd && f >= 0) {
                ::close(f);
                f = -1;
            }
    };
    int in[2], out[2], err[2];
    std::vector<std::array<int, 2>> links(n > 1 ? n - 1 : 0);
    bool piped = make_pipe(in) && make_pipe(out) && make_pipe(err);
    for (auto& l : links) {
        int p[2];
        piped = piped && make_pipe(p);
        l = {p[0], p[1]};
    }
    if (!piped) {
        result.err = std::strerror(errno);
        return result;
    }
    // Every stage in one process group, led by the first: ended together, with whatever they started.
    struct Reaper {
        std::vector<pid_t> pids;
        std::vector<int> statuses;
        bool waited = false;
        void wait() {
            if (waited || pids.empty()) return;
            // The leader is waited for without being reaped, so that its number (the group's) stays reserved
            // while the others and their leftovers are ended; for up to two minutes.
            const auto limit = std::chrono::steady_clock::now() + std::chrono::minutes(2);
            for (size_t k = 0; k < pids.size(); ++k) {
                for (useconds_t pause = 100;; pause = std::min<useconds_t>(pause * 2, 20000)) {
                    siginfo_t info{};
                    const int options = WEXITED | WNOHANG | (k == 0 ? WNOWAIT : 0);
                    const int r = ::waitid(P_PID, static_cast<id_t>(pids[k]), &info, options);
                    if (r < 0 && errno == EINTR) continue;
                    if (r < 0 || info.si_pid == pids[k]) {
                        if (k > 0 && r == 0)
                            statuses[k] = info.si_code == CLD_EXITED ? info.si_status << 8 : info.si_status;
                        if (k > 0) pids[k] = -1;  // reaped by waitid
                        break;
                    }
                    if (std::chrono::steady_clock::now() > limit) {
                        ::kill(-pids[0], SIGKILL);
                        continue;
                    }
                    ::usleep(pause);
                }
            }
            ::kill(-pids[0], SIGKILL);  // leftovers of the group
            while (::waitpid(pids[0], &statuses[0], 0) < 0 && errno == EINTR) {}
            waited = true;
        }
        ~Reaper() {
            if (!waited && !pids.empty()) {
                ::kill(-pids[0], SIGKILL);
                wait();
            }
        }
    } reaper;
    Block block({});
    for (size_t k = 0; k < n; ++k) {
        posix_spawn_file_actions_t actions;
        ::posix_spawn_file_actions_init(&actions);
        ::posix_spawn_file_actions_adddup2(&actions, k == 0 ? in[0] : links[k - 1][0], 0);
        ::posix_spawn_file_actions_adddup2(&actions, k + 1 == n ? out[1] : links[k][1], 1);
        ::posix_spawn_file_actions_adddup2(&actions, err[1], 2);
        posix_spawnattr_t attributes;
        ::posix_spawnattr_init(&attributes);
        sigset_t none;
        ::sigemptyset(&none);
        ::posix_spawnattr_setsigmask(&attributes, &none);
        sigset_t defaults;  // a closed output must end a stage, as in a shell pipeline
        ::sigemptyset(&defaults);
        for (int sig : {SIGPIPE, SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGCHLD}) ::sigaddset(&defaults, sig);
        ::posix_spawnattr_setsigdefault(&attributes, &defaults);
        ::posix_spawnattr_setpgroup(&attributes, k == 0 ? 0 : reaper.pids[0]);
        ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
        auto args = arguments(stages[k]);
        pid_t pid = 0;
        const int failed = ::posix_spawnp(&pid, args[0], &actions, &attributes, args.data(), block.pointers.data());
        ::posix_spawn_file_actions_destroy(&actions);
        ::posix_spawnattr_destroy(&attributes);
        if (failed) {
            result.code = 127;
            result.err = stages[k][0] + ": " + std::strerror(failed);
            return result;  // the reaper ends the stages already started
        }
        reaper.pids.push_back(pid);
        reaper.statuses.push_back(0);
    }
    // Only Studium's ends stay open here: the stages hold the rest.
    shut(in[0]);
    shut(out[1]);
    shut(err[1]);
    for (const auto& l : links) {
        shut(l[0]);
        shut(l[1]);
    }
    int feed = in[1], drain = out[0], errors = err[0];
    ::fcntl(feed, F_SETFL, O_NONBLOCK);
    std::string pending;  // read from the source, not yet taken by the first stage
    std::vector<char> chunk(1 << 16);
    bool feeding = true;
    char buffer[65536];
    // A pipeline that neither takes nor gives anything for two minutes is stuck: it is ended, never waited on.
    auto active = std::chrono::steady_clock::now();
    while (drain >= 0 || errors >= 0) {
        if (std::chrono::steady_clock::now() - active > std::chrono::minutes(2)) {
            result.stopped = true;
            result.err += "sem progresso por dois minutos";
            return result;
        }
        if (feeding && pending.empty()) {
            const size_t got = source(chunk.data(), chunk.size());
            if (got == 0) {
                feeding = false;
                shut(feed);
                feed = -1;
            } else {
                pending.assign(chunk.data(), std::min(got, chunk.size()));
            }
        }
        pollfd p[3] = {{drain, POLLIN, 0}, {errors, POLLIN, 0}, {feeding ? feed : -1, POLLOUT, 0}};
        const int ready = ::poll(p, 3, 100);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ready > 0) active = std::chrono::steady_clock::now();
        for (int k = 0; k < 2; ++k) {
            int& fd = k == 0 ? drain : errors;
            if (fd < 0 || !(p[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            const ssize_t got = ::read(fd, buffer, sizeof buffer);
            if (got > 0) {
                if (k == 1) {
                    if (result.err.size() < 65536) result.err.append(buffer, static_cast<size_t>(got));
                } else if (!sink(std::string_view(buffer, static_cast<size_t>(got)))) {
                    result.stopped = true;
                    return result;  // the reaper ends the stages, the closer closes the pipes
                }
            } else if (got == 0 || (errno != EINTR && errno != EAGAIN)) {
                shut(fd);
                fd = -1;
            }
        }
        if (feeding && feed >= 0 && (p[2].revents & (POLLOUT | POLLERR | POLLHUP))) {
            const ssize_t put = write_quietly(feed, pending.data(), pending.size());
            if (put > 0)
                pending.erase(0, static_cast<size_t>(put));
            else if (put < 0 && errno != EINTR && errno != EAGAIN) {  // the first stage stopped reading
                feeding = false;
                shut(feed);
                feed = -1;
            }
        }
    }
    reaper.wait();
    // The first stage that did not end well says it; otherwise the last one's code.
    result.code = 0;
    for (const int status : reaper.statuses)
        if (exit_code(status) != 0) {
            result.code = exit_code(status);
            break;
        }
    return result;
}

int foreground(const std::vector<std::string>& argv, const std::string& directory, const Environment& extra) {
    Block block(extra);
    auto args = arguments(argv);
    const std::string program = which(argv[0]);
    if (program.empty()) return 127;
    const pid_t pid = ::fork();
    if (pid < 0) return 127;
    if (pid == 0) {
        for (int s : {SIGINT, SIGQUIT, SIGTSTP, SIGTERM, SIGHUP, SIGWINCH, SIGPIPE, SIGCONT}) ::signal(s, SIG_DFL);
        if (!directory.empty() && ::chdir(directory.c_str()) != 0) ::_exit(126);
        ::execve(program.c_str(), args.data(), block.pointers.data());
        ::_exit(127);
    }
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return exit_code(status);
}

namespace {

Lender& lender() {
    static Lender current;
    return current;
}

}  // namespace

void lend_terminal(Lender l) { lender() = std::move(l); }

int with_terminal(const std::vector<std::string>& argv, std::string_view why) {
    if (lender()) return lender()(argv, why);
    if (!::isatty(STDIN_FILENO) || !::isatty(STDERR_FILENO)) return -1;
    const std::string line = "studium: " + std::string(why) + "\n";
    ssize_t ignored = ::write(STDERR_FILENO, line.data(), line.size());
    (void)ignored;
    return foreground(argv);
}

void background(const std::vector<std::string>& argv, const Environment& extra) {
    if (argv.empty()) throw Error("Visualizador não especificado.");
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    for (int fd = 0; fd < 3; ++fd)
        posix_spawn_file_actions_addopen(&actions, fd, "/dev/null", fd == 0 ? O_RDONLY : O_WRONLY, 0);
    Block block(extra);
    auto args = arguments(argv);
    pid_t pid = 0;
    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
#ifdef POSIX_SPAWN_SETSID
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID);
#endif
    int err = posix_spawnp(&pid, argv[0].c_str(), &actions, &attr, args.data(), block.pointers.data());
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&actions);
    if (err) throw Error("Não foi possível iniciar o programa: " + std::string(std::strerror(err)));
    std::thread([pid] {
        int status;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    }).detach();
}
}  // namespace studium::process
