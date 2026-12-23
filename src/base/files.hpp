// File access restricted to the workspace: no traversal, no symbolic links, no partial writes.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace studium::files {

inline constexpr uintmax_t kMaxText = 2'000'000;

struct Entry {
    std::string name;
    bool directory = false;
    bool link = false;
    bool regular = false;
    uintmax_t size = 0;
    long long modified = 0;  // unix seconds
};

std::string home();
// Where the browser saves: XDG_DOWNLOAD_DIR of user-dirs.dirs, then ~/Downloads and its translations, then ~.
std::string downloads();
std::string expand(std::string_view path);   // ~ and relative paths -> absolute, resolved when it exists
std::string shorten(std::string_view path);  // $HOME -> ~
std::string join(std::string_view base, std::string_view relative);
std::string parent(std::string_view path);  // "" at the top
std::string name(std::string_view path);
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

std::string read(const std::string& path, uintmax_t limit = kMaxText);  // "" when unavailable or too large
std::string read_head(const std::string& path, size_t bytes);           // the beginning only: titles
void write_new(const std::string& path, std::string_view content);      // throws when the file exists
void write_atomic(const std::string& path, std::string_view content, std::optional<unsigned> mode = {});
// Removes a folder and what it holds without ever following a symbolic link: a link inside is removed as a link,
// and a link given as `path` is removed itself. Used only on folders this program created.
void remove_tree(const std::string& path);
bool remove_file(const std::string& path);
void rename(const std::string& from, const std::string& to);  // same file system; throws with the reason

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

}  // namespace studium::files
