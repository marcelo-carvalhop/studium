#include "app/watcher.hpp"

#include "base/files.hpp"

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
    constexpr uint32_t mask = IN_CLOSE_WRITE | IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM | IN_ONLYDIR;
    if (const int id = ::inotify_add_watch(fd_, directory.c_str(), mask); id >= 0) watches_.push_back(id);
    if (!recursive || depth > 16) return;
    for (const files::Entry& e : files::list(directory)) {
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
    if (fd_ < 0) return;
    for (const int id : watches_) ::inotify_rm_watch(fd_, id);
    watches_.clear();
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
#endif
}

void Watcher::drain() {
    char buffer[8192];
    while (fd_ >= 0 && ::read(fd_, buffer, sizeof buffer) > 0) {}
}

}  // namespace studium
