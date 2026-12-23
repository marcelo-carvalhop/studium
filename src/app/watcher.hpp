// Tells the interface that something changed on disk, so that editing in another window updates the panel.
// When the system cannot follow every folder (no inotify, the limit of watches reached, its queue overflowed), it
// says so: the screens then update with r, and nothing claims to be up to date.
#pragma once
#include <string>
#include <vector>

namespace studium {

class Watcher {
public:
    ~Watcher() { stop(); }
    void watch(const std::string& root, bool recursive);  // replaces the previous target
    void stop();
    int descriptor() const { return fd_; }  // -1 when the system does not offer it
    // Reads what is waiting; true when the system dropped events (IN_Q_OVERFLOW): what changed is not known, and
    // everything must be read again.
    bool drain();
    // "" while every folder is followed; otherwise why not, in a few words.
    const std::string& degraded() const { return degraded_; }

private:
    void add(const std::string& directory, bool recursive, int depth);
    int fd_ = -1;  // one for the whole session: closing it costs milliseconds
    std::vector<int> watches_;
    std::string degraded_;
};

}  // namespace studium
