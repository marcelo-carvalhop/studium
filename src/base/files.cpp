#include "base/files.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/syscall.h>
#if __has_include(<linux/openat2.h>)
#include <linux/openat2.h>
#endif
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <memory>
#include <cstring>
#include <ctime>
#include <thread>
#include <map>
#include <mutex>

#include "base/error.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"

namespace studium::files {

namespace faults {
namespace {
std::atomic<int> armed{-1}, armed_error{0}, countdown{0};
}  // namespace

void arm(Call call, int error, int after) {
    armed_error = error;
    countdown = after;
    armed = static_cast<int>(call);
}
std::function<void(const std::string&)>& hashed() {
    static std::function<void(const std::string&)> hook;
    return hook;
}
void on_hashed(std::function<void(const std::string&)> hook) { hashed() = std::move(hook); }
void disarm() {
    armed = -1;
    hashed() = {};
}

}  // namespace faults

namespace {

using faults::Call;

// True when the test seam says this call fails now; errno is then the error it was armed with.
bool injected(Call call) {
    if (faults::armed.load() != static_cast<int>(call)) return false;
    if (faults::countdown.fetch_sub(1) > 0) return false;
    faults::armed = -1;
    errno = faults::armed_error.load();
    return true;
}

[[noreturn]] void fail(const std::string& action, const std::string& path) {
    throw Error(action + " " + shorten(path) + ": " + std::strerror(errno) + ".");
}

// Every byte or an error: interrupted and short writes go on, and a write that makes no progress is a full disk.
// The descriptor stays open; the caller closes it.
bool write_all(int fd, std::string_view content) {
    while (!content.empty()) {
        if (injected(Call::write)) return false;
        const ssize_t n = ::write(fd, content.data(), content.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return false;
        if (n == 0) {
            errno = ENOSPC;
            return false;
        }
        content.remove_prefix(static_cast<size_t>(n));
    }
    return true;
}

bool flush(int fd) { return !injected(Call::fsync) && ::fsync(fd) == 0; }
bool change_mode(int fd, mode_t mode) { return !injected(Call::chmod) && ::fchmod(fd, mode) == 0; }
// close() releases the descriptor even when interrupted; after a successful fsync that is not a failure.
bool close_file(int fd) { return !injected(Call::close) && (::close(fd) == 0 || errno == EINTR); }

std::mutex unconfirmed_mutex;
std::vector<std::string> unconfirmed_paths;

// The folder's own entry for the new name reaches the disk too: after a power failure the file is the old one or
// the new one. A file system that cannot flush folders says EINVAL: nothing to confirm there.
void flush_folder(const std::string& folder, const std::string& written) {
    const int dir = ::open(folder.empty() ? "." : folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    bool ok = dir >= 0;
    if (ok) {
        ok = !injected(Call::directory_sync) && (::fsync(dir) == 0 || errno == EINVAL || errno == EROFS);
        ::close(dir);
    }
    if (ok) return;
    const std::lock_guard<std::mutex> lock(unconfirmed_mutex);
    if (unconfirmed_paths.size() < 64) unconfirmed_paths.push_back(written);
}

Stamp stamp_of(const struct ::stat& st) {
    return {static_cast<uintmax_t>(st.st_dev), static_cast<uintmax_t>(st.st_ino), static_cast<uintmax_t>(st.st_size),
            static_cast<long long>(st.st_mtim.tv_sec) * 1'000'000'000LL + st.st_mtim.tv_nsec};
}

// Files that could not be read, by identity: a write over one of them, until it changes, would put a failure in
// place of what it holds. Kept small; a file that changes, or is read well, leaves it.
struct Unreadable {
    Stamp stamp;
    std::string reason;
};
std::mutex unreadable_mutex;
std::map<std::pair<uintmax_t, uintmax_t>, Unreadable> unreadable;

void remember_unreadable(const std::string& path, const Loaded& l) {
    const auto now = stamp(path);
    if (!now) return;
    const std::lock_guard<std::mutex> lock(unreadable_mutex);
    if (unreadable.size() >= 1024) unreadable.erase(unreadable.begin());
    unreadable[{now->device, now->inode}] = {*now, l.reason()};
}

void forget_unreadable(const Stamp& s) {
    const std::lock_guard<std::mutex> lock(unreadable_mutex);
    unreadable.erase({s.device, s.inode});
}

// The reason a file could not be read, when it has not changed since; nullopt otherwise.
std::optional<std::string> still_unreadable(const std::string& path) {
    const auto now = stamp(path);
    if (!now) return std::nullopt;
    const std::lock_guard<std::mutex> lock(unreadable_mutex);
    const auto found = unreadable.find({now->device, now->inode});
    if (found == unreadable.end()) return std::nullopt;
    if (found->second.stamp == *now) return found->second.reason;
    unreadable.erase(found);
    return std::nullopt;
}

}  // namespace

std::string home() {
    const char* h = std::getenv("HOME");
    return h && *h ? h : "/";
}

std::string downloads() {
    const std::string house = home();
    const char* config = std::getenv("XDG_CONFIG_HOME");
    const std::string dirs = join(config && *config == '/' ? config : join(house, ".config"), "user-dirs.dirs");
    for (const std::string& raw : text::lines(read(dirs, 64 * 1024))) {
        const std::string line = text::trim(raw);
        if (!text::starts_with(line, "XDG_DOWNLOAD_DIR=")) continue;
        std::string value = line.substr(17);
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (text::starts_with(value, "$HOME")) value = house + value.substr(5);
        if (!value.empty() && value.front() == '/' && value.find("/../") == std::string::npos && is_directory(value))
            return value;
    }
    for (const char* folder : {"Downloads", "Transferências", "Descargas"})
        if (const std::string d = join(house, folder); is_directory(d)) return d;
    return house;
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
    if (p == "~")
        p = home();
    else if (text::starts_with(p, "~/"))
        p = join(home(), p.substr(2));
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

std::string resolved(const std::string& path) {
    const std::unique_ptr<char, decltype(&std::free)> real(::realpath(path.c_str(), nullptr), &std::free);
    return real ? std::string(real.get()) : std::string();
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
        for (auto& part : text::split(p, '/'))
            if (!part.empty()) out.push_back(std::move(part));
        return out;
    };
    const auto from = parts(base), to = parts(target);
    size_t same = 0;
    while (same < from.size() && same < to.size() && from[same] == to[same]) ++same;
    std::vector<std::string> out(from.size() - same, "..");
    out.insert(out.end(), to.begin() + static_cast<long>(same), to.end());
    return out.empty() ? "." : text::join(out, "/");
}

std::string normalize(std::string_view path) {
    const bool rooted = !path.empty() && path.front() == '/';
    std::vector<std::string> out;
    for (std::string& part : text::split(path, '/')) {
        if (part.empty() || part == ".") continue;
        if (part == ".." && !out.empty() && out.back() != "..") {
            out.pop_back();
            continue;
        }
        if (part == ".." && rooted) continue;  // "/.." is "/"
        out.push_back(std::move(part));
    }
    const std::string joined = text::join(out, "/");
    return rooted ? "/" + joined : joined.empty() ? "." : joined;
}

std::string absolute(std::string_view path) {
    if (!path.empty() && path.front() == '/') return normalize(path);
    char cwd[PATH_MAX];
    return normalize(join(::getcwd(cwd, sizeof cwd) ? cwd : "/", path));
}

bool exists(const std::string& path) {
    struct ::stat st {};
    return ::lstat(path.c_str(), &st) == 0;
}

bool is_directory(const std::string& path) {
    struct ::stat st {};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool is_file(const std::string& path) {
    struct ::stat st {};
    return ::lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool is_link(const std::string& path) {
    struct ::stat st {};
    return ::lstat(path.c_str(), &st) == 0 && S_ISLNK(st.st_mode);
}

std::optional<Entry> stat(const std::string& path) {
    struct ::stat st {};
    if (::lstat(path.c_str(), &st) != 0) return std::nullopt;
    Entry e;
    e.name = name(path);
    e.directory = S_ISDIR(st.st_mode);
    e.link = S_ISLNK(st.st_mode);
    e.regular = S_ISREG(st.st_mode);
    e.size = static_cast<uintmax_t>(st.st_size);
    e.modified = static_cast<long long>(st.st_mtime);
    e.modified_ns = static_cast<long long>(st.st_mtim.tv_sec) * 1'000'000'000LL + st.st_mtim.tv_nsec;
    e.inode = static_cast<uintmax_t>(st.st_ino);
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
        struct ::stat st {};
        if (::fstatat(fd, item->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        out.push_back({std::string(n), S_ISDIR(st.st_mode) != 0, S_ISLNK(st.st_mode) != 0, S_ISREG(st.st_mode) != 0,
                       static_cast<uintmax_t>(st.st_size), static_cast<long long>(st.st_mtime),
                       static_cast<long long>(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec,
                       static_cast<uintmax_t>(st.st_ino)});
    }
    ::closedir(dir);
    return out;
}

bool make_directory(const std::string& path) {
    if (::mkdir(path.c_str(), 0700) == 0) return true;
    if (errno == EEXIST) return false;
    fail("Não foi possível criar", path);
}

void make_directories(const std::string& path, unsigned mode) {
    if (path.empty() || is_directory(path)) return;
    const std::string up = parent(path);
    if (!up.empty()) make_directories(up, 0700);
    if (::mkdir(path.c_str(), static_cast<mode_t>(mode)) != 0 && errno != EEXIST) fail("Não foi possível criar", path);
}

std::optional<Stamp> stamp(const std::string& path) {
    struct ::stat st {};
    if (::lstat(path.c_str(), &st) != 0) return std::nullopt;
    return stamp_of(st);
}

std::string Loaded::reason() const {
    switch (status) {
        case Status::ok: return "lido";
        case Status::missing: return "não existe";
        case Status::denied: return "sem permissão de leitura";
        case Status::not_regular:
            return error == ELOOP   ? "é um link simbólico"
                   : error == EXDEV ? "sai da pasta em que deveria estar"
                                    : "não é um arquivo comum";
        case Status::too_large: return "tem " + text::size(stamp.size) + "; o limite é " + text::size(limit);
        case Status::incomplete: return "mudou durante a leitura";
        case Status::failed: break;
    }
    return std::string("erro de leitura: ") + std::strerror(error);
}

namespace {

// O_NONBLOCK keeps a named pipe from hanging the interface; the type is checked right after. `maximum` bytes are
// kept (all of them when it is the limit): a shorter read than fstat promised, a longer one, or a file that changed
// while being read, is incomplete, never a success.
Loaded load_file(const std::string& path, uintmax_t limit, uintmax_t maximum, int opened = -2) {
    Loaded out;
    out.limit = limit;
    const auto give = [&](Loaded::Status status, int error) {
        out.status = status;
        out.error = error;
        out.bytes.clear();
        // A file that changed while being read is read again by whoever retries; the others stay unreadable.
        if (status != Loaded::Status::missing && status != Loaded::Status::incomplete) remember_unreadable(path, out);
        return out;
    };
    const int fd = opened != -2           ? opened
                   : injected(Call::open) ? -1
                                          : ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        const int e = errno;
        if (e == ENOENT || e == ENOTDIR) return give(Loaded::Status::missing, e);
        if (e == EACCES || e == EPERM) return give(Loaded::Status::denied, e);
        if (e == ELOOP || e == EXDEV) return give(Loaded::Status::not_regular, e);
        return give(Loaded::Status::failed, e);
    }
    struct ::stat st {};
    if (::fstat(fd, &st) != 0) {
        const int e = errno;
        ::close(fd);
        return give(Loaded::Status::failed, e);
    }
    out.stamp = stamp_of(st);
    if (!S_ISREG(st.st_mode)) {
        ::close(fd);
        return give(Loaded::Status::not_regular, 0);
    }
    if (static_cast<uintmax_t>(st.st_size) > limit) {
        ::close(fd);
        return give(Loaded::Status::too_large, 0);
    }
    const bool whole = maximum >= limit;
    const size_t wanted = static_cast<size_t>(std::min(static_cast<uintmax_t>(st.st_size), maximum));
    out.bytes.assign(wanted, '\0');
    size_t used = 0;
    while (used < wanted) {
        const ssize_t n = injected(Call::read) ? -1 : ::read(fd, out.bytes.data() + used, wanted - used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) {
            const int e = errno;
            ::close(fd);
            return give(Loaded::Status::failed, e);
        }
        if (n == 0) break;
        used += static_cast<size_t>(n);
    }
    if (whole) {
        char extra = 0;
        ssize_t n;
        do n = ::read(fd, &extra, 1);
        while (n < 0 && errno == EINTR);
        struct ::stat after {};
        const bool changed = n != 0 || used != wanted || ::fstat(fd, &after) != 0 || !(stamp_of(after) == out.stamp);
        ::close(fd);
        if (changed) return give(Loaded::Status::incomplete, 0);
    } else {
        ::close(fd);
        out.bytes.resize(used);
    }
    out.status = Loaded::Status::ok;
    forget_unreadable(out.stamp);
    return out;
}

// Where a content that could not replace a changed file is kept: beside it, under a name that says so.
std::string conflict_name(const std::string& path) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&now, &local);
    char moment[32];
    std::strftime(moment, sizeof moment, "%Y%m%d-%H%M%S", &local);
    std::string ext = extension(path);
    const std::string dir = parent(path);
    const long limit = ::pathconf(dir.c_str(), _PC_NAME_MAX);
    const size_t maximum = limit > 0 ? static_cast<size_t>(limit) : 255;
    // Reserve room for the suffix, including its collision counter. Never cut a UTF-8 sequence.
    if (ext.size() > 32) ext.clear();
    const std::string original = ext.empty() ? name(path) : stem(path);
    for (unsigned n = 1;; ++n) {
        const std::string suffix = std::string(".conflito-") + moment + (n == 1 ? "" : "-" + std::to_string(n)) + ext;
        size_t keep = std::min(original.size(), maximum > suffix.size() ? maximum - suffix.size() : size_t{0});
        while (keep > 0 && keep < original.size() && (static_cast<unsigned char>(original[keep]) & 0xC0) == 0x80)
            --keep;
        const std::string candidate = join(dir, original.substr(0, keep) + suffix);
        if (!exists(candidate) && !is_link(candidate)) return candidate;
    }
}

// Publish a flushed temporary without replacing any destination. On filesystems
// without RENAME_NOREPLACE (including older removable-media drivers), exclusive creation is the
// portable fallback. The last path is not atomic to readers; it never overwrites.
int publish_conflict(const std::string& temporary, const std::string& kept, std::string_view content) {
    if (!injected(Call::rename) &&
        ::renameat2(AT_FDCWD, temporary.c_str(), AT_FDCWD, kept.c_str(), RENAME_NOREPLACE) == 0)
        return 0;
    if (errno != EINVAL && errno != ENOSYS && errno != EOPNOTSUPP && errno != ENOTSUP) return -1;
    const int fd =
        injected(Call::open) ? -1 : ::open(kept.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return -1;
    const bool written = write_all(fd, content) && flush(fd);
    int reason = errno;
    const bool closed = close_file(fd);
    if (written && !closed) reason = errno;
    if (!written || !closed) {
        ::unlink(kept.c_str());
        errno = reason;
        return -1;
    }
    ::unlink(temporary.c_str());
    return 0;
}

enum class Check { unread, none, same_as };

// The whole of write_atomic: a temporary beside the file, flushed, renamed into place, the folder flushed.
void write_whole(const std::string& path, std::string_view content, std::optional<unsigned> mode, Check check,
                 const Loaded* before) {
    if (check == Check::unread) {
        if (const auto why = still_unreadable(path))
            throw Error("Nada foi gravado em " + shorten(path) + ": o arquivo não pôde ser lido (" + *why +
                        "), e gravar por cima perderia o que ele tem.");
    }
    struct ::stat st {};
    const bool had = ::lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
    std::string temporary = join(parent(path), temporary_prefix() + "XXXXXX");
    const int fd = injected(Call::open) ? -1 : ::mkostemp(temporary.data(), O_CLOEXEC);
    if (fd < 0) fail("Não foi possível gravar em", parent(path));
    // A new file is its owner's alone; one that existed keeps the permissions it had.
    const mode_t final_mode = mode ? static_cast<mode_t>(*mode) : had ? (st.st_mode & 0777) : 0600;
    const bool written = write_all(fd, content) && change_mode(fd, final_mode) && flush(fd);
    int reason = errno;
    const bool closed = close_file(fd);
    if (written && !closed) reason = errno;
    if (!written || !closed) {
        ::unlink(temporary.c_str());
        errno = reason;
        fail("Não foi possível gravar", path);
    }
    if (check == Check::same_as && before) {
        const auto now = stamp(path);
        const bool same = before->missing() ? !now : now && *now == before->stamp;
        if (!same) {
            // It may only have been touched: then the bytes say it is the same file.
            const Loaded again =
                now && !before->missing() ? load_file(path, std::max(before->limit, kMaxText), UINTMAX_MAX) : Loaded{};
            if (!(again.ok() && again.bytes == before->bytes)) {
                std::string kept;
                // Retry only a name collision. Never overwrite another conflict copy.
                for (;;) {
                    kept = conflict_name(path);
                    if (publish_conflict(temporary, kept, content) == 0) break;
                    if (errno == EEXIST || errno == ENOTEMPTY) continue;
                    const int reason = errno;
                    ::unlink(temporary.c_str());
                    errno = reason;
                    fail("Não foi possível guardar a nova versão ao lado de", path);
                }
                flush_folder(parent(path), kept);
                throw Conflict(shorten(path) +
                                   " mudou por fora enquanto o Studium o alterava: nada foi substituído. "
                                   "A versão do Studium ficou em " +
                                   shorten(kept) + "; compare as duas e fique com a que quiser.",
                               kept);
            }
        }
    }
    if (injected(Call::rename) || ::rename(temporary.c_str(), path.c_str()) != 0) {
        const int reason = errno;
        ::unlink(temporary.c_str());
        errno = reason;
        fail("Não foi possível gravar", path);
    }
    flush_folder(parent(path), path);
}

}  // namespace

Loaded load(const std::string& path, uintmax_t limit) { return load_file(path, limit, limit); }

int open_beneath(const std::string& base, std::string_view relative, int flags) {
    if (relative.empty() || relative.front() == '/' || relative.find('\0') != std::string_view::npos) {
        errno = EXDEV;
        return -1;
    }
    for (const std::string& part : text::split(relative, '/'))
        if (part == "..") {
            errno = EXDEV;
            return -1;
        }
    const int dir = ::open(base.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
    if (dir < 0) return -1;
    const std::string rel(relative);
#if defined(SYS_openat2) && __has_include(<linux/openat2.h>)
    // The kernel resolves the whole path at once, refusing any link and anything outside `base` (Linux 5.6).
    open_how how{};
    how.flags = static_cast<std::uint64_t>(flags | O_CLOEXEC | O_NOFOLLOW);
    how.resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS;
    const int fd = static_cast<int>(::syscall(SYS_openat2, dir, rel.c_str(), &how, sizeof how));
    if (fd >= 0 || (errno != ENOSYS && errno != EPERM)) {
        const int e = errno;
        ::close(dir);
        errno = e;
        return fd;
    }
#endif
    // Older kernels: one component at a time, each opened without following a link.
    int at = dir;
    const std::vector<std::string> parts = text::split(rel, '/');
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        if (parts[i].empty() || parts[i] == ".") continue;
        const int next = ::openat(at, parts[i].c_str(), O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        const int e = errno;
        ::close(at);
        if (next < 0) {
            errno = e == ENOTDIR ? ELOOP : e;
            return -1;
        }
        at = next;
    }
    const int last = ::openat(at, parts.back().c_str(), flags | O_NOFOLLOW | O_CLOEXEC);
    const int e = errno;
    ::close(at);
    errno = e;
    return last;
}

Loaded load_beneath(const std::string& base, std::string_view relative, uintmax_t limit) {
    const std::string path = join(base, std::string(relative));
    const int fd = open_beneath(base, relative, O_RDONLY | O_NONBLOCK);  // errno stays for load_file to read
    return load_file(path, limit, limit, fd);
}

std::string sha256_of(const std::string& path, std::uint64_t* bytes) {
    const auto fail = [&](Loaded::Status status, int error) {
        Loaded why;
        why.status = status;
        why.error = error;
        throw Error("Não foi possível ler " + shorten(path) + " (" + why.reason() + ").");
    };
    const int fd = injected(Call::open) ? -1 : ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        const int e = errno;
        if (e == ENOENT || e == ENOTDIR) fail(Loaded::Status::missing, e);
        if (e == EACCES || e == EPERM) fail(Loaded::Status::denied, e);
        if (e == ELOOP) fail(Loaded::Status::not_regular, e);
        fail(Loaded::Status::failed, e);
    }
    struct Closer {
        int fd;
        ~Closer() { ::close(fd); }
    } closer{fd};
    struct ::stat st {};
    if (::fstat(fd, &st) != 0) fail(Loaded::Status::failed, errno);
    if (!S_ISREG(st.st_mode)) fail(Loaded::Status::not_regular, 0);
    Sha256 digest;
    std::string chunk(1u << 20, '\0');
    for (;;) {
        const ssize_t n = injected(Call::read) ? -1 : ::read(fd, chunk.data(), chunk.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) fail(Loaded::Status::failed, errno);
        if (n == 0) break;
        digest.update(std::string_view(chunk.data(), static_cast<size_t>(n)));
    }
    if (bytes) *bytes = digest.bytes();
    std::string hex = digest.hex();
    // A copy: the hook may replace itself while it runs.
    if (const std::function<void(const std::string&)> hook = faults::hashed()) hook(path);
    return hex;
}

Loaded load_for_change(const std::string& path, uintmax_t limit) {
    Loaded l = load(path, limit);
    if (l.ok() || l.missing()) return l;
    throw Error("Não foi possível ler " + shorten(path) + " (" + l.reason() + "). Nada foi alterado.");
}

std::string read(const std::string& path, uintmax_t limit) {
    Loaded l = load_file(path, limit, limit);
    return l.ok() ? std::move(l.bytes) : std::string();
}

std::string read_head(const std::string& path, size_t bytes) {
    Loaded l = load_file(path, UINTMAX_MAX, bytes);
    return l.ok() ? std::move(l.bytes) : std::string();
}

void write_new(const std::string& path, std::string_view content) {
    // Written aside and linked into place: the name appears with the whole content or not at all, and link() never
    // replaces a file that is there. A file system without hard links gets the plain exclusive creation.
    std::string temporary = join(parent(path), temporary_prefix() + "XXXXXX");
    int fd = injected(Call::open) ? -1 : ::mkostemp(temporary.data(), O_CLOEXEC);
    if (fd < 0) {
        if (exists(path) || is_link(path))
            throw Error("Já existe um arquivo em " + shorten(path) + ". Nada foi substituído.");
        fail("Não foi possível criar", path);
    }
    const bool written = write_all(fd, content) && change_mode(fd, 0600) && flush(fd);
    int reason = errno;
    const bool closed = close_file(fd);
    if (written && !closed) reason = errno;
    if (!written || !closed) {
        ::unlink(temporary.c_str());
        errno = reason;
        fail("Não foi possível criar", path);
    }
    const bool linked = !injected(Call::link) && ::link(temporary.c_str(), path.c_str()) == 0;
    const int link_error = errno;
    ::unlink(temporary.c_str());
    if (linked) {
        flush_folder(parent(path), path);
        return;
    }
    if (link_error == EEXIST) throw Error("Já existe um arquivo em " + shorten(path) + ". Nada foi substituído.");
    if (link_error != EPERM && link_error != ENOTSUP && link_error != EOPNOTSUPP && link_error != EMLINK &&
        link_error != EXDEV) {
        errno = link_error;
        fail("Não foi possível criar", path);
    }
    fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) {
        if (errno == EEXIST) throw Error("Já existe um arquivo em " + shorten(path) + ". Nada foi substituído.");
        fail("Não foi possível criar", path);
    }
    const bool ok = write_all(fd, content) && flush(fd);
    int failure = errno;
    const bool shut = close_file(fd);
    if (ok && !shut) failure = errno;
    if (!ok || !shut) {
        ::unlink(path.c_str());  // made just now, by this exclusive open: nothing of anyone else's
        errno = failure;
        fail("Não foi possível criar", path);
    }
    flush_folder(parent(path), path);
}

void write_atomic(const std::string& path, std::string_view content, std::optional<unsigned> mode) {
    write_whole(path, content, mode, Check::unread, nullptr);
}

void write_replacing(const std::string& path, std::string_view content, std::optional<unsigned> mode) {
    write_whole(path, content, mode, Check::none, nullptr);
}

void replace(const std::string& path, std::string_view content, const Loaded& before, std::optional<unsigned> mode) {
    const WriteLock lock(path);  // between the check and the rename, no other Studium writes
    write_whole(path, content, mode, Check::same_as, &before);
}

std::string workspace_of(const std::string& path) {
    static std::mutex m;
    static std::map<std::string, std::string> known;  // folder -> workspace
    std::string folder = parent(absolute(path));
    {
        const std::lock_guard<std::mutex> lock(m);
        if (const auto found = known.find(folder); found != known.end()) return found->second;
    }
    std::string found;
    for (std::string up = folder; !up.empty(); up = parent(up)) {
        if (is_file(join(up, ".studium/config.json"))) {
            found = up;
            break;
        }
        if (up == "/") break;
    }
    const std::lock_guard<std::mutex> lock(m);
    if (known.size() > 512) known.clear();
    known[folder] = found;
    return found;
}

namespace {

struct Held {
    int fd = -1;
    int depth = 0;
    std::thread::id owner;
};
std::mutex held_mutex;
std::map<std::string, Held> held;  // lock file -> descriptor, per process

}  // namespace

WriteLock::WriteLock(const std::string& path_inside, int wait_ms) {
    const std::string space = workspace_of(path_inside);
    if (space.empty()) return;
    const std::string file = join(space, ".studium/escrita.lock");
    {
        const std::lock_guard<std::mutex> lock(held_mutex);
        if (auto it = held.find(file); it != held.end() && it->second.owner == std::this_thread::get_id()) {
            ++it->second.depth;
            file_ = file;
            return;
        }
    }
    const int fd = ::open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) fail("Não foi possível abrir o bloqueio de escrita", file);
    for (int waited = 0;; waited += 20) {
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0) break;
        if (errno != EWOULDBLOCK && errno != EINTR) {
            const int e = errno;
            ::close(fd);
            errno = e;
            fail("Não foi possível tomar o bloqueio de escrita", file);
        }
        if (waited >= wait_ms) {
            ::close(fd);
            throw Error("Outro processo do Studium está gravando neste espaço de trabalho. Nada foi alterado; "
                        "tente de novo em instantes.");
        }
        ::usleep(20000);
    }
    const std::lock_guard<std::mutex> lock(held_mutex);
    held[file] = {fd, 1, std::this_thread::get_id()};
    file_ = file;
}

WriteLock::~WriteLock() {
    if (file_.empty()) return;
    const std::lock_guard<std::mutex> lock(held_mutex);
    auto it = held.find(file_);
    if (it == held.end() || --it->second.depth > 0) return;
    ::flock(it->second.fd, LOCK_UN);
    ::close(it->second.fd);
    held.erase(it);
}

namespace {

// The SHA-256 of what a descriptor gives from its current position to the end, and how many bytes that was.
bool digest(int fd, Sha256& hash, uintmax_t& size) {
    std::string buffer(1 << 16, '\0');
    for (;;) {
        const ssize_t n = injected(Call::read) ? -1 : ::read(fd, buffer.data(), buffer.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return false;
        if (n == 0) return true;
        hash.update(std::string_view(buffer.data(), static_cast<size_t>(n)));
        size += static_cast<uintmax_t>(n);
    }
}

}  // namespace

Copied copy_verified(const std::string& from, const std::string& to) {
    const int in = injected(Call::open) ? -1 : ::open(from.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (in < 0) fail("Não foi possível ler", from);
    struct ::stat st {};
    if (::fstat(in, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(in);
        throw Error("Não foi possível copiar " + shorten(from) + ": não é um arquivo comum.");
    }
    Copied out;
    out.source = stamp_of(st);
    const int fd = ::open(to.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) {
        const int e = errno;
        ::close(in);
        errno = e;
        if (e == EEXIST) throw Error("Já existe um arquivo em " + shorten(to) + ". Nada foi substituído.");
        fail("Não foi possível criar", to);
    }
    // From here on, anything that goes wrong removes the copy: it was made by this exclusive open.
    const auto abandon = [&](const std::string& why) {
        ::close(fd);
        ::close(in);
        ::unlink(to.c_str());
        throw Error("Não foi possível copiar " + shorten(from) + " para " + shorten(to) + ": " + why + ".");
    };
    Sha256 hash;
    std::string buffer(1 << 16, '\0');
    for (;;) {
        const ssize_t n = injected(Call::read) ? -1 : ::read(in, buffer.data(), buffer.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) abandon(std::strerror(errno));
        if (n == 0) break;
        const std::string_view piece(buffer.data(), static_cast<size_t>(n));
        if (!write_all(fd, piece)) abandon(std::strerror(errno));
        hash.update(piece);
        out.size += static_cast<uintmax_t>(n);
    }
    struct ::stat after {};
    if (::fstat(in, &after) != 0 || !(stamp_of(after) == out.source) || out.size != static_cast<uintmax_t>(st.st_size))
        abandon("o arquivo mudou durante a cópia");
    if (!flush(fd)) abandon(std::strerror(errno));
    ::close(in);
    if (!close_file(fd)) {
        const int e = errno;
        ::unlink(to.c_str());
        errno = e;
        fail("Não foi possível gravar", to);
    }
    out.sha256 = hash.hex();
    // Read back: what is on the disk is what was read.
    const int back = ::open(to.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    Sha256 check;
    uintmax_t size = 0;
    const bool read_back = back >= 0 && digest(back, check, size);
    if (back >= 0) ::close(back);
    if (!read_back || size != out.size || check.hex() != out.sha256) {
        ::unlink(to.c_str());
        throw Error("Não foi possível copiar " + shorten(from) + ": a cópia gravada não confere com o original.");
    }
    flush_folder(parent(to), to);
    return out;
}

std::vector<std::string> take_unconfirmed() {
    const std::lock_guard<std::mutex> lock(unconfirmed_mutex);
    std::vector<std::string> out;
    out.swap(unconfirmed_paths);
    return out;
}

namespace {

// Empties the folder open at `fd`, by descriptors: no path is resolved twice, and no link is followed.
void empty_folder(int fd, int depth) {
    DIR* dir = ::fdopendir(fd);
    if (!dir) {
        ::close(fd);
        return;
    }
    std::vector<std::string> names;
    while (const dirent* item = ::readdir(dir)) {
        const std::string_view n = item->d_name;
        if (n != "." && n != "..") names.emplace_back(n);
    }
    const int self = ::dirfd(dir);
    for (const std::string& n : names) {
        struct ::stat st {};
        if (::fstatat(self, n.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        if (S_ISDIR(st.st_mode) && depth < 256) {
            const int child = ::openat(self, n.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (child >= 0) empty_folder(child, depth + 1);
            ::unlinkat(self, n.c_str(), AT_REMOVEDIR);
        } else {
            ::unlinkat(self, n.c_str(), 0);
        }
    }
    ::closedir(dir);  // closes fd too
}

bool alive(long pid) { return pid > 0 && (::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM); }

}  // namespace

void remove_tree(const std::string& path) {
    struct ::stat st {};
    if (::lstat(path.c_str(), &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {  // a link, or a file, goes as itself
        ::unlink(path.c_str());
        return;
    }
    const int fd = ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0) empty_folder(fd, 0);
    ::rmdir(path.c_str());
}

std::string temporary_prefix() { return ".studium-tmp-" + std::to_string(static_cast<long>(::getpid())) + "-"; }

namespace {
std::string xdg(const char* variable, std::string_view fallback) {
    if (const char* v = std::getenv(variable); v && *v == '/') return join(v, "studium");
    return join(home(), std::string(fallback) + "/studium");
}
}  // namespace

std::string cache_root() { return xdg("XDG_CACHE_HOME", ".cache"); }
std::string state_root() { return xdg("XDG_STATE_HOME", ".local/state"); }

std::string temporary_root() {
    // $XDG_RUNTIME_DIR is memory that belongs to the user alone; it is accepted only when it says so.
    if (const char* run = std::getenv("XDG_RUNTIME_DIR"); run && *run == '/') {
        struct ::stat st {};
        if (::lstat(run, &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == ::getuid() && (st.st_mode & 077) == 0)
            return join(run, "studium");
    }
    return join(home(), ".cache/studium");
}

Temporary::Temporary(std::string_view near) {
    std::string base = near.empty() ? temporary_root() : std::string(near);
    if (near.empty()) {
        make_directories(base, 0700);
        ::chmod(base.c_str(), 0700);  // a folder made by an older version may be open to others
    }
    std::string pattern = join(base, temporary_prefix() + "XXXXXX");
    if (!::mkdtemp(pattern.data())) fail("Não foi possível criar área temporária em", base);
    path_ = pattern;
}

Temporary::~Temporary() {
    try {
        remove_tree(path_);
    } catch (...) {}
}

bool temporary_name(std::string_view name) { return text::starts_with(name, ".studium-tmp-"); }

bool stale_temporary(std::string_view name) {
    if (!temporary_name(name)) return false;
    const std::string_view rest = name.substr(13);
    const size_t dash = rest.find('-');
    if (dash == std::string_view::npos || dash == 0 || dash > 9) return false;
    long pid = 0;
    for (size_t i = 0; i < dash; ++i) {
        if (rest[i] < '0' || rest[i] > '9') return false;
        pid = pid * 10 + (rest[i] - '0');
    }
    return !alive(pid);
}

size_t sweep(const std::string& folder) {
    size_t removed = 0;
    for (const Entry& e : list(folder)) {
        if (!stale_temporary(e.name)) continue;
        remove_tree(join(folder, e.name));
        ++removed;
    }
    return removed;
}

bool remove_file(const std::string& path) { return !injected(Call::unlink) && ::unlink(path.c_str()) == 0; }

void rename(const std::string& from, const std::string& to) {
    if (injected(Call::rename) || ::rename(from.c_str(), to.c_str()) != 0)
        throw Error("Não foi possível mover " + shorten(from) + " para " + shorten(to) + ": " + std::strerror(errno) +
                    ".");
    flush_folder(parent(to), to);
    if (parent(from) != parent(to)) flush_folder(parent(from), from);
}

void rename_new(const std::string& from, const std::string& to) {
    int done =
        injected(Call::rename) ? -1 : ::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE);
    if (done != 0 && (errno == EINVAL || errno == ENOSYS || errno == ENOTSUP)) {
        if (exists(to) || is_link(to))
            errno = EEXIST;
        else
            done = ::rename(from.c_str(), to.c_str());
    }
    if (done != 0) {
        if (errno == EEXIST || errno == ENOTEMPTY) throw Error("Já existe " + shorten(to) + ". Nada foi movido.");
        throw Error("Não foi possível mover " + shorten(from) + " para " + shorten(to) + ": " + std::strerror(errno) +
                    ".");
    }
    flush_folder(parent(to), to);
    if (parent(from) != parent(to)) flush_folder(parent(from), from);
}

namespace faults {
bool fires(Call call) { return injected(call); }
}  // namespace faults

Input::Input(const std::string& path) : fd(::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK)) {
    struct ::stat st {};
    if (fd >= 0 && (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode))) {
        ::close(fd);
        fd = -1;
        errno = EINVAL;
    }
}

Input::~Input() {
    if (fd >= 0) ::close(fd);
}

std::size_t Input::read(char* buffer, std::size_t capacity, const std::string& what) {
    for (;;) {
        const ssize_t n = ::read(fd, buffer, capacity);
        if (n >= 0) return static_cast<std::size_t>(n);
        if (errno == EINTR || errno == EAGAIN) continue;
        throw Error("Não foi possível ler " + what + ": " + std::strerror(errno) + ".");
    }
}

Output::Output(std::string p, unsigned mode) : path(std::move(p)) {
    fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, static_cast<mode_t>(mode));
    if (fd < 0) throw Error("Não foi possível criar " + shorten(path) + ": " + std::strerror(errno) + ".");
}

void Output::put(std::string_view piece) {
    while (!piece.empty()) {
        const ssize_t n = ::write(fd, piece.data(), piece.size());
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0)
            throw Error("Não foi possível gravar " + shorten(path) + ": " + std::strerror(n == 0 ? ENOSPC : errno) +
                        ".");
        piece.remove_prefix(static_cast<std::size_t>(n));
    }
}

void Output::close() {
    if (fd < 0) return;
    const bool synced = ::fsync(fd) == 0;
    const bool closed = ::close(fd) == 0;
    fd = -1;
    if (!synced || !closed)
        throw Error("Não foi possível concluir " + shorten(path) + ": " + std::strerror(errno) + ".");
}

Output::~Output() {
    if (fd >= 0) ::close(fd);
    if (!kept) ::unlink(path.c_str());
}

std::uint64_t free_space(const std::string& folder) {
    struct ::statvfs s {};
    if (::statvfs(folder.c_str(), &s) != 0) return UINT64_MAX;
    return static_cast<std::uint64_t>(s.f_bavail) * s.f_frsize;
}

}  // namespace studium::files
