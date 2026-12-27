// File access restricted to the workspace: no traversal, no symbolic links, no partial writes.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"

namespace studium::files {

inline constexpr uintmax_t kMaxText = 2'000'000;

struct Entry {
    std::string name;
    bool directory = false;
    bool link = false;
    bool regular = false;
    uintmax_t size = 0;
    long long modified = 0;     // unix seconds
    long long modified_ns = 0;  // nanoseconds since the epoch: two writes in the same second still differ
    uintmax_t inode = 0;
};

std::string home();
// Where derived data goes, never the person's own: $XDG_CACHE_HOME/studium (or ~/.cache/studium), what can be
// thrown away and made again; $XDG_STATE_HOME/studium (or ~/.local/state/studium), what is kept between sessions
// but is no research (the last screen). Only absolute XDG paths are accepted, as the specification asks.
std::string cache_root();
std::string state_root();
// Where the browser saves: XDG_DOWNLOAD_DIR of user-dirs.dirs, then ~/Downloads and its translations, then ~.
std::string downloads();
std::string expand(std::string_view path);   // ~ and relative paths -> absolute, resolved when it exists
std::string shorten(std::string_view path);  // $HOME -> ~
std::string join(std::string_view base, std::string_view relative);
std::string parent(std::string_view path);  // "" at the top
std::string name(std::string_view path);
// The path with every link resolved, to see where a program really is; "" when it cannot be (missing, a loop).
std::string resolved(const std::string& path);
std::string stem(std::string_view path);
std::string extension(std::string_view path);                          // lower case, with the dot
std::string relative(std::string_view base, std::string_view target);  // like os.path.relpath
// Lexical: removes ".", empty parts and "a/..". Keeps a leading "/" and leading "..". Touches no file.
std::string normalize(std::string_view path);
std::string absolute(std::string_view path);  // relative to the current directory, normalized, links not resolved

bool exists(const std::string& path);
bool is_directory(const std::string& path);  // follows links
bool is_file(const std::string& path);       // regular file, does not follow links
bool is_link(const std::string& path);
std::optional<Entry> stat(const std::string& path);

// Joins and verifies: rejects absolute paths, "..", and any symbolic link along the way.
std::string safe(const std::string& base, std::string_view relative);

std::vector<Entry> list(const std::string& directory);                 // unsorted, without "." and ".."
void make_directories(const std::string& path, unsigned mode = 0700);  // private, as everything Studium makes
bool make_directory(const std::string& path);                          // false when it already exists

// The identity of a file at one moment: when any field changes, the file was written since.
struct Stamp {
    uintmax_t device = 0;
    uintmax_t inode = 0;
    uintmax_t size = 0;
    long long modified = 0;  // nanoseconds since the epoch
    bool operator==(const Stamp&) const = default;
};
std::optional<Stamp> stamp(const std::string& path);  // of the path itself, never of the target of a link

// What reading a file gave. An empty file is `ok` with no bytes and a missing one is `missing`; nothing else is
// ever an empty success, so a failure cannot be taken for an empty file and written back.
struct Loaded {
    enum class Status { ok, missing, denied, not_regular, too_large, incomplete, failed };
    Status status = Status::missing;
    std::string bytes;
    Stamp stamp;          // when it was opened; zeros when it was not
    int error = 0;        // errno, when the system gave one
    uintmax_t limit = 0;  // the limit it was read with
    bool ok() const { return status == Status::ok; }
    bool missing() const { return status == Status::missing; }
    // Why there are no bytes, to finish a sentence: "sem permissão de leitura", "tem 2,1 MB; o limite é 2,0 MB".
    std::string reason() const;
};
[[nodiscard]] Loaded load(const std::string& path, uintmax_t limit = kMaxText);
// For a change: what the file holds, or `missing` when it does not exist yet. Any other reason for not having the
// bytes throws, naming the file and the reason and saying that nothing was changed.
[[nodiscard]] Loaded load_for_change(const std::string& path, uintmax_t limit = kMaxText);
// The SHA-256 of a regular file, read in pieces whatever its size, never through a link; `bytes` receives how many
// were read. Throws, naming the file and the reason, when it cannot be read whole. The one way Studium hashes a
// file: sources, evidence, backups, journals.
std::string sha256_of(const std::string& path, std::uint64_t* bytes = nullptr);
// Opens `relative` inside `base` without passing through any link and without leaving `base`, even when a folder
// on the way is swapped for a link meanwhile (openat2 with RESOLVE_BENEATH; on older kernels, one component at a
// time with O_NOFOLLOW). -1 with errno: ELOOP or EXDEV for a link or a way out.
int open_beneath(const std::string& base, std::string_view relative, int flags);
// load() of a file inside `base`, opened that way: a link anywhere below `base` makes it not_regular.
[[nodiscard]] Loaded load_beneath(const std::string& base, std::string_view relative, uintmax_t limit = kMaxText);
// Writes `content` over a file loaded for change, only if it is still as it was then (or still missing). If it
// changed in between, an editor saving it say, nothing is replaced: the new content is kept beside it, in
// "<stem>.conflito-<data>-<hora><ext>", and the error says where, for the person to compare and decide.
void replace(const std::string& path, std::string_view content, const Loaded& before,
             std::optional<unsigned> mode = {});

// Copies a regular file to a new name, never over an existing one and never through a link: streamed, flushed to
// the disk and read back. Either the copy has the same bytes as the source had (the SHA-256 says which) or nothing
// is left behind and it throws with the reason; a source that changes while being copied is refused too.
struct Copied {
    uintmax_t size = 0;
    std::string sha256;
    Stamp source;  // the source as it was copied: to check later that it is still the same file
};
Copied copy_verified(const std::string& from, const std::string& to);

// For showing only: the bytes, or "" when the file is missing, unreadable or above the limit. Never the basis of a
// write: write_atomic refuses to write over a file that could not be read, until it changes (see load_for_change).
std::string read(const std::string& path, uintmax_t limit = kMaxText);
std::string read_head(const std::string& path, size_t bytes);  // the beginning only: titles
// A new file, whole or not at all: throws when one exists, and leaves nothing behind when the writing fails.
void write_new(const std::string& path, std::string_view content);
// Replaces a file whole: written beside it, flushed to the disk, renamed into place, the folder flushed too. Throws
// with the reason only while the old content is still there; once the new one is in place it never throws, and a
// folder the system did not confirm on disk goes to take_unconfirmed(). Refuses a file that could not be read since
// it last changed.
void write_atomic(const std::string& path, std::string_view content, std::optional<unsigned> mode = {});
// The same, also over a file that could not be read: for a caller that kept what was there first (a restoration).
void write_replacing(const std::string& path, std::string_view content, std::optional<unsigned> mode = {});

// The paths whose new content is in place but whose folder the system did not confirm on disk (fsync), since the
// last call: the caller tells the person, who checks them. Taken and cleared at once; empty almost always.
std::vector<std::string> take_unconfirmed();
// The file changed between being loaded and being replaced: nothing was replaced, and `kept` has the new content.
struct Conflict : Error {
    Conflict(const std::string& message, std::string where) : Error(message), kept(std::move(where)) {}
    std::string kept;
};

// The workspace a path belongs to: the nearest folder above it with .studium/config.json; "" outside any.
std::string workspace_of(const std::string& path);

// The writers' lock of a workspace (.studium/escrita.lock): held by one process at a time while it checks and puts
// files in place, a matter of milliseconds; released by the system when the process ends, even by a crash.
// Readers never take it. Re-entrant within a process. Waits up to `wait_ms` for another process, then throws.
// Outside a workspace it holds nothing.
class WriteLock {
public:
    explicit WriteLock(const std::string& path_inside, int wait_ms = 5000);
    ~WriteLock();
    WriteLock(const WriteLock&) = delete;
    WriteLock& operator=(const WriteLock&) = delete;

private:
    std::string file_;
};

// Test seam: the next system call of a kind fails with `error`, once, to exercise ENOSPC, EIO and the like without
// filling a disk. Production code never arms it.
namespace faults {
enum class Call { open, read, write, chmod, fsync, close, rename, link, directory_sync, unlink };
void arm(Call call, int error, int after = 0);  // fails the (after + 1)-th call of that kind
void disarm();
bool fires(Call call);  // for the other modules of base: true (errno set) when this call must fail now
// Called with the path after each sha256_of, until replaced or disarmed: a test changes a file in that instant.
void on_hashed(std::function<void(const std::string&)> hook);
}  // namespace faults
// Removes a folder and what it holds without ever following a symbolic link: a link inside is removed as a link,
// and a link given as `path` is removed itself. Used only on folders this program created.
void remove_tree(const std::string& path);
bool remove_file(const std::string& path);
// Same file system. Throws with the reason when nothing moved; after the move it never throws, and the folders it
// could not flush go to take_unconfirmed().
void rename(const std::string& from, const std::string& to);
// The same, but never over something at `to`, not even an empty folder made in the meantime (RENAME_NOREPLACE;
// on a file system without it, checked just before).
void rename_new(const std::string& from, const std::string& to);

// A private folder for temporary work (0700), removed with everything in it when it goes out of scope, also by an
// exception. Without `near`, it lives in $XDG_RUNTIME_DIR/studium, memory that is the user's own and is emptied
// at logout, or else in ~/.cache/studium; `near` puts it inside that folder instead, so that what is made there
// can be renamed into place on the same disk. The name carries the process id: whatever a crash leaves behind is
// collected later by sweep().
class Temporary {
public:
    explicit Temporary(std::string_view near = {});
    ~Temporary();
    Temporary(const Temporary&) = delete;
    Temporary& operator=(const Temporary&) = delete;
    const std::string& path() const { return path_; }
    std::string file(std::string_view name) const { return join(path_, name); }

private:
    std::string path_;
};
std::string temporary_root();  // where Temporary goes without `near`
// The prefix of every temporary name this program makes: ".studium-tmp-<pid>-".
std::string temporary_prefix();
// Removes, directly inside `folder`, the temporary files and folders of processes that no longer run.
// Returns how many were removed.
size_t sweep(const std::string& folder);
bool temporary_name(std::string_view name);   // ".studium-tmp-<pid>-…"
bool stale_temporary(std::string_view name);  // a temporary whose process is gone

// A regular file read in pieces, never through a link, never a fifo or a device: fd is -1, with errno, when the file
// cannot be opened as one. read() returns 0 at the end and throws, naming `what`, on an error. Backups and copies
// read their files through it.
struct Input {
    int fd = -1;
    explicit Input(const std::string& path);
    ~Input();
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
    std::size_t read(char* buffer, std::size_t capacity, const std::string& what);
};

// A new file written in pieces: created exclusively, never through a link, and removed unless `kept` is set, so that
// nothing half written stays behind. close() flushes it to the disk; put() and close() throw, naming the file.
struct Output {
    std::string path;
    int fd = -1;
    bool kept = false;
    explicit Output(std::string path, unsigned mode = 0600);
    ~Output();
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;
    void put(std::string_view piece);
    void close();
};

// The space left to the person in the file system of `folder`; UINT64_MAX when it cannot be known.
std::uint64_t free_space(const std::string& folder);

}  // namespace studium::files
