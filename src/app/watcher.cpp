#include "app/watcher.hpp"

#include <cerrno>

#include "base/files.hpp"
#include "base/log.hpp"

#ifdef __linux__
#include <sys/inotify.h>
#endif
#include <unistd.h>

namespace studium {

void Watcher::stop() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}

void Watcher::add(const std::string& directory, bool recursive, int depth) {
#ifdef __linux__
    constexpr uint32_t mask = IN_CLOSE_WRITE | IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM | IN_ONLYDIR |
                              IN_DELETE_SELF | IN_MOVE_SELF;
    if (const int id = ::inotify_add_watch(fd_, directory.c_str(), mask); id >= 0) {
        watches_.push_back(id);
    } else if (errno == ENOSPC && degraded_.empty()) {
        degraded_ = "o limite de pastas acompanhadas do sistema foi atingido (fs.inotify.max_user_watches)";
        log::write(log::Level::warn, "monitoramento.limite", "app", "inotify", errno);
    }
    if (!recursive || depth > 16) return;
    for (const files::Entry& e : files::list(directory)) {
        // The history and the temporaries change all the time and say nothing to the screens.
        if (e.directory && !e.link && (e.name.front() != '.' || e.name == ".studium"))
            add(files::join(directory, e.name), true, depth + 1);
    }
#else
    (void)directory;
    (void)recursive;
    (void)depth;
#endif
}

void Watcher::watch(const std::string& root, bool recursive) {
#ifdef __linux__
    if (fd_ < 0) fd_ = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd_ < 0) {
        if (degraded_.empty()) log::write(log::Level::warn, "monitoramento.indisponivel", "app", "inotify", errno);
        degraded_ = "o sistema não oferece o acompanhamento das pastas (inotify)";
        return;
    }
    for (const int id : watches_) ::inotify_rm_watch(fd_, id);
    watches_.clear();
    degraded_.clear();
    drain();
    add(root, recursive, 0);
    // The log of HEAD grows with every commit, including the ones made outside Studium.
    const std::string logs = files::join(root, ".git/logs");
    if (recursive && files::is_directory(logs)) {
        if (const int id = ::inotify_add_watch(fd_, logs.c_str(), IN_MODIFY); id >= 0) watches_.push_back(id);
    }
#else
    (void)root;
    (void)recursive;
    degraded_ = "este sistema não oferece o acompanhamento das pastas";
#endif
}

bool Watcher::drain() {
    bool overflow = false;
#ifdef __linux__
    alignas(inotify_event) char buffer[8192];
    for (;;) {
        const ssize_t n = fd_ >= 0 ? ::read(fd_, buffer, sizeof buffer) : -1;
        if (n <= 0) break;
        for (ssize_t at = 0; at + static_cast<ssize_t>(sizeof(inotify_event)) <= n;) {
            const auto* e = reinterpret_cast<const inotify_event*>(buffer + at);
            if (e->mask & IN_Q_OVERFLOW) overflow = true;
            at += static_cast<ssize_t>(sizeof(inotify_event) + e->len);
        }
    }
    if (overflow) log::write(log::Level::warn, "monitoramento.transbordou", "app", "inotify");
#endif
    return overflow;
}

}  // namespace studium
