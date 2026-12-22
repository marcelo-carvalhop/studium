#include "base/files.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>

#include "base/error.hpp"
#include "base/text.hpp"

namespace studium::files {

namespace {

[[noreturn]] void fail(const std::string& action, const std::string& path) {
    throw Error(action + " " + shorten(path) + ": " + std::strerror(errno) + ".");
}

void write_all(int fd, std::string_view content, const std::string& path) {
    while (!content.empty()) {
        const ssize_t n = ::write(fd, content.data(), content.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            const int saved = errno;
            ::close(fd);
            errno = saved;
            fail("Não foi possível gravar", path);
        }
        content.remove_prefix(static_cast<size_t>(n));
    }
}

}  // namespace

std::string home() {
    const char* h = std::getenv("HOME");
    return h && *h ? h : "/";
}

std::string join(std::string_view base, std::string_view relative) {
    if (relative.empty()) return std::string(base);
    if (base.empty()) return std::string(relative);
    std::string out(base);
    if (out.back() != '/') out += '/';
    out += relative;
    return out;
}

std::string expand(std::string_view path) {
    std::string p(path);
    if (p == "~") p = home();
    else if (text::starts_with(p, "~/")) p = join(home(), p.substr(2));
    if (p.empty() || p[0] != '/') {
        char cwd[PATH_MAX];
        p = join(::getcwd(cwd, sizeof cwd) ? cwd : "/", p);
    }
    char resolved[PATH_MAX];
    if (::realpath(p.c_str(), resolved)) return resolved;
    // The last components may not exist yet: resolve the existing part.
    std::string head = p;
    std::string tail;
    while (head.size() > 1) {
        const size_t slash = head.find_last_of('/');
        tail = tail.empty() ? head.substr(slash + 1) : join(head.substr(slash + 1), tail);
        head = slash == 0 ? "/" : head.substr(0, slash);
        if (::realpath(head.c_str(), resolved)) return join(resolved, tail);
    }
    return p;
}

std::string shorten(std::string_view path) {
    const std::string h = home();
    if (h.size() > 1 && text::starts_with(path, h) && (path.size() == h.size() || path[h.size()] == '/')) {
        return "~" + std::string(path.substr(h.size()));
    }
    return std::string(path);
}

std::string parent(std::string_view path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string_view::npos ? std::string() : std::string(path.substr(0, slash));
}

std::string name(std::string_view path) {
    const size_t slash = path.find_last_of('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

std::string stem(std::string_view path) {
    const std::string n = name(path);
    const size_t dot = n.find_last_of('.');
    return dot == std::string::npos || dot == 0 ? n : n.substr(0, dot);
}

std::string extension(std::string_view path) {
    const std::string n = name(path);
    const size_t dot = n.find_last_of('.');
    return dot == std::string::npos || dot == 0 ? std::string() : text::fold(n.substr(dot));
}

std::string relative(std::string_view base, std::string_view target) {
    const auto parts = [](std::string_view p) {
        std::vector<std::string> out;
        for (auto& part : text::split(p, '/')) if (!part.empty()) out.push_back(std::move(part));
        return out;
    };
    const auto from = parts(base), to = parts(target);
    size_t same = 0;
    while (same < from.size() && same < to.size() && from[same] == to[same]) ++same;
    std::vector<std::string> out(from.size() - same, "..");
    out.insert(out.end(), to.begin() + static_cast<long>(same), to.end());
    return out.empty() ? "." : text::join(out, "/");
}

bool exists(const std::string& path) {
    struct ::stat st{};
    return ::lstat(path.c_str(), &st) == 0;
}

bool is_directory(const std::string& path) {
    struct ::stat st{};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool is_file(const std::string& path) {
    struct ::stat st{};
    return ::lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool is_link(const std::string& path) {
    struct ::stat st{};
    return ::lstat(path.c_str(), &st) == 0 && S_ISLNK(st.st_mode);
}

std::optional<Entry> stat(const std::string& path) {
    struct ::stat st{};
    if (::lstat(path.c_str(), &st) != 0) return std::nullopt;
    Entry e;
    e.name = name(path);
    e.directory = S_ISDIR(st.st_mode);
    e.link = S_ISLNK(st.st_mode);
    e.regular = S_ISREG(st.st_mode);
    e.size = static_cast<uintmax_t>(st.st_size);
    e.modified = static_cast<long long>(st.st_mtime);
    return e;
}

std::string safe(const std::string& base, std::string_view relative) {
    if (!relative.empty() && relative.front() == '/') throw Error("Caminho fora do espaço de trabalho.");
    std::string current = base;
    for (const std::string& part : text::split(relative, '/')) {
        if (part.empty() || part == ".") continue;
        if (part == ".." || part.find('\0') != std::string::npos) throw Error("Caminho fora do espaço de trabalho.");
        current = join(current, part);
        if (is_link(current)) throw Error("Link simbólico recusado: " + text::printable(part) + ".");
    }
    return current;
}

std::vector<Entry> list(const std::string& directory) {
    std::vector<Entry> out;
    DIR* dir = ::opendir(directory.c_str());
    if (!dir) return out;
    const int fd = ::dirfd(dir);
    while (const dirent* item = ::readdir(dir)) {
        const std::string_view n = item->d_name;
        if (n == "." || n == "..") continue;
        struct ::stat st{};
        if (::fstatat(fd, item->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        out.push_back({std::string(n), S_ISDIR(st.st_mode) != 0, S_ISLNK(st.st_mode) != 0, S_ISREG(st.st_mode) != 0,
                       static_cast<uintmax_t>(st.st_size), static_cast<long long>(st.st_mtime)});
    }
    ::closedir(dir);
    return out;
}

bool make_directory(const std::string& path) {
    if (::mkdir(path.c_str(), 0755) == 0) return true;
    if (errno == EEXIST) return false;
    fail("Não foi possível criar", path);
}

void make_directories(const std::string& path, unsigned mode) {
    if (path.empty() || is_directory(path)) return;
    const std::string up = parent(path);
    if (!up.empty()) make_directories(up, 0755);
    if (::mkdir(path.c_str(), static_cast<mode_t>(mode)) != 0 && errno != EEXIST) fail("Não foi possível criar", path);
}

namespace {

// O_NONBLOCK keeps a named pipe from hanging the interface; the type is checked right after.
std::string read_file(const std::string& path, uintmax_t limit, uintmax_t maximum) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return {};
    struct ::stat st{};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || static_cast<uintmax_t>(st.st_size) > limit) {
        ::close(fd);
        return {};
    }
    std::string out(static_cast<size_t>(std::min(static_cast<uintmax_t>(st.st_size), maximum)), '\0');
    size_t used = 0;
    while (used < out.size()) {
        const ssize_t n = ::read(fd, out.data() + used, out.size() - used);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        used += static_cast<size_t>(n);
    }
    ::close(fd);
    out.resize(used);
    return out;
}

}  // namespace

std::string read(const std::string& path, uintmax_t limit) { return read_file(path, limit, limit); }
std::string read_head(const std::string& path, size_t bytes) { return read_file(path, UINTMAX_MAX, bytes); }

void write_new(const std::string& path, std::string_view content) {
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0) {
        if (errno == EEXIST) throw Error("Já existe um arquivo em " + shorten(path) + ". Nada foi substituído.");
        fail("Não foi possível criar", path);
    }
    write_all(fd, content, path);
    if (::close(fd) != 0) fail("Não foi possível gravar", path);
}

void write_atomic(const std::string& path, std::string_view content, std::optional<unsigned> mode) {
    struct ::stat st{};
    const bool had = ::stat(path.c_str(), &st) == 0;
    std::string temporary = join(parent(path), ".studium-XXXXXX");
    const int fd = ::mkostemp(temporary.data(), O_CLOEXEC);
    if (fd < 0) fail("Não foi possível gravar em", parent(path));
    try {
        write_all(fd, content, path);
    } catch (...) {
        ::unlink(temporary.c_str());
        throw;
    }
    const mode_t final_mode = mode ? static_cast<mode_t>(*mode) : had ? (st.st_mode & 0777) : 0644;
    const bool ok = ::fchmod(fd, final_mode) == 0 && ::fsync(fd) == 0;
    if (::close(fd) != 0 || !ok || ::rename(temporary.c_str(), path.c_str()) != 0) {
        const int saved = errno;
        ::unlink(temporary.c_str());
        errno = saved;
        fail("Não foi possível gravar", path);
    }
}

void remove_tree(const std::string& path) {
    for (const Entry& e : list(path)) {
        const std::string child = join(path, e.name);
        if (e.directory) remove_tree(child);
        else ::unlink(child.c_str());
    }
    ::rmdir(path.c_str());
}

bool remove_file(const std::string& path) { return ::unlink(path.c_str()) == 0; }

}  // namespace studium::files
