#include "base/process.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"

extern char** environ;

namespace studium::process {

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
                if (item.size() > key.size() && item[key.size()] == '=' && text::starts_with(item, key)) replaced = true;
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
            if (c == quote) quote = 0;
            else if (c == '\\' && quote == '"' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\')) current += line[++i];
            else current += c;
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

Output capture(const std::vector<std::string>& argv, const Environment& extra, std::string_view input, size_t max_output, const std::string& directory) {
    Output result;
    if (argv.empty()) return result;
    int in[2], out[2], err[2];
    if (::pipe2(in, O_CLOEXEC) != 0) return result;
    if (::pipe2(out, O_CLOEXEC) != 0) { ::close(in[0]); ::close(in[1]); return result; }
    if (::pipe2(err, O_CLOEXEC) != 0) { for (int fd : {in[0], in[1], out[0], out[1]}) ::close(fd); return result; }

    posix_spawn_file_actions_t actions;
    ::posix_spawn_file_actions_init(&actions);
    ::posix_spawn_file_actions_adddup2(&actions, in[0], 0);
    ::posix_spawn_file_actions_adddup2(&actions, out[1], 1);
    ::posix_spawn_file_actions_adddup2(&actions, err[1], 2);
    if(!directory.empty()) ::posix_spawn_file_actions_addchdir_np(&actions,directory.c_str());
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
                auto& dst=k==0?result.out:result.err;auto count=static_cast<size_t>(n);
                if(max_output&&count>max_output-std::min(max_output,dst.size())){count=max_output-std::min(max_output,dst.size());result.truncated=true;}
                dst.append(buffer,count);
            }
            else if (n == 0 || errno != EINTR) { ::close(fds[k].fd); fds[k].fd = -1; --open_ends; }
        }
        if (fds[2].fd >= 0 && (fds[2].revents & (POLLOUT | POLLERR | POLLHUP))) {
            const ssize_t n = ::write(fds[2].fd, input.data(), input.size());
            if (n > 0) input.remove_prefix(static_cast<size_t>(n));
            if (input.empty() || (n < 0 && errno != EINTR && errno != EAGAIN)) { ::close(fds[2].fd); fds[2].fd = -1; }
        }
    }
    if (fds[2].fd >= 0) ::close(fds[2].fd);
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    result.code = exit_code(status);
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

void background(const std::vector<std::string>& argv,const Environment& extra) {
    if(argv.empty())throw Error("Visualizador não especificado.");
    posix_spawn_file_actions_t actions;posix_spawn_file_actions_init(&actions);
    for(int fd=0;fd<3;++fd)posix_spawn_file_actions_addopen(&actions,fd,"/dev/null",fd==0?O_RDONLY:O_WRONLY,0);
    Block block(extra);auto args=arguments(argv);pid_t pid=0;
    posix_spawnattr_t attr;posix_spawnattr_init(&attr);
#ifdef POSIX_SPAWN_SETSID
    posix_spawnattr_setflags(&attr,POSIX_SPAWN_SETSID);
#endif
    int err=posix_spawnp(&pid,argv[0].c_str(),&actions,&attr,args.data(),block.pointers.data());posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&actions);
    if(err)throw Error("Não foi possível iniciar o programa: "+std::string(std::strerror(err)));
    std::thread([pid]{int status;while(waitpid(pid,&status,0)<0&&errno==EINTR){}}).detach();
}
}  // namespace studium::process
