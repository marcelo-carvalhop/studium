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
std::string expand(std::string_view path);        // ~ and relative paths -> absolute, resolved when it exists
std::string shorten(std::string_view path);       // $HOME -> ~
std::string join(std::string_view base, std::string_view relative);
std::string parent(std::string_view path);        // "" at the top
std::string name(std::string_view path);
std::string stem(std::string_view path);
std::string extension(std::string_view path);     // lower case, with the dot
std::string relative(std::string_view base, std::string_view target);  // like os.path.relpath

bool exists(const std::string& path);
bool is_directory(const std::string& path);       // follows links
bool is_file(const std::string& path);            // regular file, does not follow links
bool is_link(const std::string& path);
std::optional<Entry> stat(const std::string& path);

// Joins and verifies: rejects absolute paths, "..", and any symbolic link along the way.
std::string safe(const std::string& base, std::string_view relative);

std::vector<Entry> list(const std::string& directory);  // unsorted, without "." and ".."
void make_directories(const std::string& path, unsigned mode = 0755);
bool make_directory(const std::string& path);           // false when it already exists

std::string read(const std::string& path, uintmax_t limit = kMaxText);  // "" when unavailable or too large
std::string read_head(const std::string& path, size_t bytes);           // the beginning only: titles
void write_new(const std::string& path, std::string_view content);      // throws when the file exists
void write_atomic(const std::string& path, std::string_view content, std::optional<unsigned> mode = {});
void remove_tree(const std::string& path);              // used only to undo an incomplete creation
bool remove_file(const std::string& path);

}  // namespace studium::files
