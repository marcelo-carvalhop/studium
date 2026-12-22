// Tells the interface that something changed on disk, so that editing in another window updates the panel.
#pragma once
#include <string>
#include <vector>

namespace studium {

class Watcher {
public:
    ~Watcher() { stop(); }
    void watch(const std::string& root, bool recursive);  // replaces the previous target
    void stop();
    int descriptor() const { return fd_; }                // -1 when the system does not offer it
    void drain();

private:
    void add(const std::string& directory, bool recursive, int depth);
    int fd_ = -1;             // one for the whole session: closing it costs milliseconds
    std::vector<int> watches_;
};

}  // namespace studium
