#include "base/process.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "base/error.hpp"
#include "base/files.hpp"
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

// environ + extra, laid out for exec.
struct Block {
    std::vector<std::string> storage;
    std::vector<char*> pointers;

    explicit Block(const Environment& extra) {
        for (char** e = environ; *e; ++e) {
            const std::string_view item = *e;
            bool replaced = false;
            for (const auto& [key, value] : extra) {
                if (item.size() > key.size() && item[key.size()] == '=' && text::starts_with(item, key))
                    replaced = true;
            }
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

Output capture(const std::vector<std::string>& argv, const Environment& extra, std::string_view input,
               size_t max_output, const std::string& directory) {
    Output result;
    if (argv.empty()) return result;
    int in[2], out[2], err[2];
    if (::pipe2(in, O_CLOEXEC) != 0) return result;
    if (::pipe2(out, O_CLOEXEC) != 0) {
        ::close(in[0]);
        ::close(in[1]);
        return result;
    }
    if (::pipe2(err, O_CLOEXEC) != 0) {
        for (int fd : {in[0], in[1], out[0], out[1]}) ::close(fd);
        return result;
    }

    posix_spawn_file_actions_t actions;
    ::posix_spawn_file_actions_init(&actions);
    ::posix_spawn_file_actions_adddup2(&actions, in[0], 0);
    ::posix_spawn_file_actions_adddup2(&actions, out[1], 1);
    ::posix_spawn_file_actions_adddup2(&actions, err[1], 2);
    if (!directory.empty()) ::posix_spawn_file_actions_addchdir_np(&actions, directory.c_str());
    posix_spawnattr_t attributes;
    ::posix_spawnattr_init(&attributes);
    sigset_t none;
    ::sigemptyset(&none);
    ::posix_spawnattr_setsigmask(&attributes, &none);
    ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK);

    Block block(extra);
    auto args = arguments(argv);
    pid_t pid = 0;
    const int failed = ::posix_spawnp(&pid, args[0], &actions, &attributes, args.data(), block.pointers.data());
    ::posix_spawn_file_actions_destroy(&actions);
    ::posix_spawnattr_destroy(&attributes);
    ::close(in[0]);
    ::close(out[1]);
    ::close(err[1]);
    if (failed) {
        for (int fd : {in[1], out[0], err[0]}) ::close(fd);
        result.code = 127;
        result.err = std::strerror(failed);
        return result;
    }

    // Feeding and draining in the same loop, so neither side can block the other.
    ::fcntl(in[1], F_SETFL, O_NONBLOCK);
    bool writing = !input.empty();
    if (!writing) ::close(in[1]);
    pollfd fds[3] = {{out[0], POLLIN, 0}, {err[0], POLLIN, 0}, {writing ? in[1] : -1, POLLOUT, 0}};
    int open_ends = 2;
    char buffer[65536];
    while (open_ends > 0) {
        if (::poll(fds, 3, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int k = 0; k < 2; ++k) {
            if (fds[k].fd < 0 || !(fds[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            const ssize_t n = ::read(fds[k].fd, buffer, sizeof buffer);
            if (n > 0) {
                // Nothing a program writes grows the memory without bound: what passes the limit is read and
                // dropped, so the program is never blocked on a full pipe.
                auto& dst = k == 0 ? result.out : result.err;
                const size_t limit = k == 0 ? (max_output ? max_output : kCaptureLimit) : kErrorLimit;
                auto count = static_cast<size_t>(n);
                if (count > limit - std::min(limit, dst.size())) {
                    count = limit - std::min(limit, dst.size());
                    result.truncated = true;
                }
                dst.append(buffer, count);
            } else if (n == 0 || errno != EINTR) {
                ::close(fds[k].fd);
                fds[k].fd = -1;
                --open_ends;
            }
        }
        if (fds[2].fd >= 0 && (fds[2].revents & (POLLOUT | POLLERR | POLLHUP))) {
            const ssize_t n = ::write(fds[2].fd, input.data(), input.size());
            if (n > 0) input.remove_prefix(static_cast<size_t>(n));
            if (input.empty() || (n < 0 && errno != EINTR && errno != EAGAIN)) {
                ::close(fds[2].fd);
                fds[2].fd = -1;
            }
        }
    }
    if (fds[2].fd >= 0) ::close(fds[2].fd);
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    result.code = exit_code(status);
    return result;
}

Filtered filter(const std::vector<std::string>& argv, const Source& source, const Sink& sink) {
    Filtered result;
    if (argv.empty()) return result;
    int in[2] = {-1, -1}, out[2] = {-1, -1}, err[2] = {-1, -1};
    const auto close_all = [&] {
        for (int* fd : {&in[0], &in[1], &out[0], &out[1], &err[0], &err[1]})
            if (*fd >= 0) {
                ::close(*fd);
                *fd = -1;
            }
    };
    if (::pipe2(in, O_CLOEXEC) != 0 || ::pipe2(out, O_CLOEXEC) != 0 || ::pipe2(err, O_CLOEXEC) != 0) {
        close_all();
        result.err = std::strerror(errno);
        return result;
    }
    posix_spawn_file_actions_t actions;
    ::posix_spawn_file_actions_init(&actions);
    ::posix_spawn_file_actions_adddup2(&actions, in[0], 0);
    ::posix_spawn_file_actions_adddup2(&actions, out[1], 1);
    ::posix_spawn_file_actions_adddup2(&actions, err[1], 2);
    posix_spawnattr_t attributes;
    ::posix_spawnattr_init(&attributes);
    sigset_t none;
    ::sigemptyset(&none);
    ::posix_spawnattr_setsigmask(&attributes, &none);
    sigset_t defaults;  // the program gets SIGPIPE back: a closed output must end it, as in a shell pipeline
    ::sigemptyset(&defaults);
    ::sigaddset(&defaults, SIGPIPE);
    ::posix_spawnattr_setsigdefault(&attributes, &defaults);
    ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    Block block({});
    auto args = arguments(argv);
    pid_t pid = 0;
    const int failed = ::posix_spawnp(&pid, args[0], &actions, &attributes, args.data(), block.pointers.data());
    ::posix_spawn_file_actions_destroy(&actions);
    ::posix_spawnattr_destroy(&attributes);
    ::close(in[0]);
    ::close(out[1]);
    ::close(err[1]);
    in[0] = out[1] = err[1] = -1;
    if (failed) {
        close_all();
        result.code = 127;
        result.err = std::strerror(failed);
        return result;
    }
    // Whatever happens from here on, the program does not outlive this call.
    struct Reaper {
        pid_t pid;
        bool waited = false;
        int status = 0;
        int wait() {
            while (!waited && ::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            waited = true;
            return status;
        }
        ~Reaper() {
            if (!waited) {
                ::kill(pid, SIGKILL);
                wait();
            }
        }
    } reaper{pid};
    struct Closer {
        std::function<void()> run;
        ~Closer() { run(); }
    } closer{close_all};

    ::fcntl(in[1], F_SETFL, O_NONBLOCK);
    std::string pending;  // read from the source, not yet taken by the program
    std::vector<char> chunk(1 << 16);
    bool feeding = true;
    char buffer[65536];
    while (out[0] >= 0 || err[0] >= 0) {
        if (feeding && pending.empty()) {
            const size_t n = source(chunk.data(), chunk.size());
            if (n == 0) {
                feeding = false;
                ::close(in[1]);
                in[1] = -1;
            } else {
                pending.assign(chunk.data(), std::min(n, chunk.size()));
            }
        }
        pollfd fds[3] = {{out[0], POLLIN, 0}, {err[0], POLLIN, 0}, {feeding ? in[1] : -1, POLLOUT, 0}};
        if (::poll(fds, 3, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int k = 0; k < 2; ++k) {
            int& fd = k == 0 ? out[0] : err[0];
            if (fd < 0 || !(fds[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            const ssize_t n = ::read(fd, buffer, sizeof buffer);
            if (n > 0) {
                if (k == 1) {
                    if (result.err.size() < 65536) result.err.append(buffer, static_cast<size_t>(n));
                } else if (!sink(std::string_view(buffer, static_cast<size_t>(n)))) {
                    result.stopped = true;
                    return result;  // the reaper kills the program, the closer closes the pipes
                }
            } else if (n == 0 || (errno != EINTR && errno != EAGAIN)) {
                ::close(fd);
                fd = -1;
            }
        }
        if (feeding && in[1] >= 0 && (fds[2].revents & (POLLOUT | POLLERR | POLLHUP))) {
            const ssize_t n = ::write(in[1], pending.data(), pending.size());
            if (n > 0)
                pending.erase(0, static_cast<size_t>(n));
            else if (n < 0 && errno != EINTR && errno != EAGAIN) {  // the program stopped reading
                feeding = false;
                ::close(in[1]);
                in[1] = -1;
            }
        }
    }
    result.code = exit_code(reaper.wait());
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
