#include "base/log.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <ctime>
#include <mutex>

namespace studium::log {

namespace {

constexpr off_t kTurnOver = 256 * 1024;

std::mutex& lock() {
    static std::mutex m;
    return m;
}
std::string& where() {
    static std::string path;
    return path;
}

// A field of the line: printable ASCII and UTF-8 only, no spaces, never longer than 120 bytes.
std::string field(std::string_view s) {
    std::string out;
    for (const char c : s) {
        if (out.size() >= 120) break;
        const auto u = static_cast<unsigned char>(c);
        out += u < 0x21 || u == 0x7f ? '_' : c;
    }
    return out.empty() ? "-" : out;
}

std::string_view name(Level l) {
    switch (l) {
        case Level::info: return "info";
        case Level::warn: return "aviso";
        case Level::error: return "erro";
    }
    return "info";
}

}  // namespace

void start(const std::string& workspace_root) {
    const std::lock_guard<std::mutex> guard(lock());
    where() = workspace_root.empty() ? std::string() : workspace_root + "/.studium/registro.log";
}

std::string file() {
    const std::lock_guard<std::mutex> guard(lock());
    return where();
}

void write(Level level, std::string_view code, std::string_view module, std::string_view operation, int error,
           std::string_view detail) {
    const std::lock_guard<std::mutex> guard(lock());
    const std::string& path = where();
    if (path.empty()) return;
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&t, &local);
    char moment[40];
    std::strftime(moment, sizeof moment, "%Y-%m-%dT%H:%M:%S%z", &local);
    std::string line = std::string(moment) + " " + std::string(name(level)) + " " + field(code) +
                       " modulo=" + field(module) + " operacao=" + field(operation);
    if (error) line += " erro=" + field(std::strerror(error));
    if (!detail.empty()) line += " " + field(detail);
    line += "\n";
    // Turned over before it passes the limit; whatever fails here is dropped, and nothing else is touched.
    struct ::stat st {};
    if (::lstat(path.c_str(), &st) == 0) {
        if (!S_ISREG(st.st_mode)) return;  // a link or anything else in its place: not followed, not written
        if (st.st_size > kTurnOver) ::rename(path.c_str(), (path + ".1").c_str());
    }
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return;
    const ssize_t ignored = ::write(fd, line.data(), line.size());
    (void)ignored;
    ::close(fd);
}

}  // namespace studium::log
