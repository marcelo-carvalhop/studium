// The tar format (POSIX ustar, with pax records for long or non-ASCII names), for the copy of a project and the
// backup of the workspace.
// Only regular files and folders: a link, a device, a damaged header, a repeated name or a size beyond the limits
// stops the reader before anything of that entry reaches the caller.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/files.hpp"
#include "base/sha256.hpp"

namespace studium::tar {

// Writing. Everything goes in blocks of 512 bytes: a header, the content of a file, then padding() for it.
std::string header(std::string_view path, std::uint64_t size, bool folder, long long modified);
std::string padding(std::uint64_t size);
std::string end();  // two empty blocks

// A tar stream made on demand, in pieces, for a pipeline (gzip, age): each entry's header and then its bytes, a file
// read again as it goes out and checked against the size and the SHA-256 taken before. A file that changed in the
// meantime, or cannot be opened any more, stops everything through `changed`, which throws the module's sentence.
// `progress` hears how many files of how many went out, after each one and every 4 MiB inside a large one: a
// cancellation is heard there. The one stream for the copy of a project and the backup of the workspace.
class Stream {
public:
    struct Entry {
        std::string name;    // in the archive
        std::string source;  // absolute path of the file; "" for a folder or for inline bytes
        std::string bytes;   // inline content: a manifest
        std::uint64_t size = 0;
        std::string sha256;
        long long modified = 0;
        bool folder = false;
    };
    Stream(std::vector<Entry> entries, std::function<void(const Entry&)> changed,
           std::function<void(long done, long files)> progress = {});
    std::size_t operator()(char* buffer, std::size_t capacity);  // 0 at the end

private:
    bool next();
    std::vector<Entry> entries_;
    std::function<void(const Entry&)> changed_;
    std::function<void(long, long)> progress_;
    std::string pending_;
    std::size_t offset_ = 0, index_ = 0;
    long files_ = 0, done_ = 0;
    std::optional<files::Input> input_;
    Sha256 hash_;
    std::uint64_t read_ = 0;
    bool ended_ = false;
};

struct Limits {
    std::uint64_t total = 1ull << 40;  // all files together
    std::uint64_t file = 1ull << 38;   // one file
    std::size_t entries = 250'000;
    std::size_t name = 1024;  // bytes of a path
    std::size_t depth = 48;   // parts of a path
};

// A name an entry may have: relative, in UTF-8, without control characters, without empty, "." or ".." parts.
// Returns it without a final "/"; throws Error otherwise.
std::string checked_name(std::string_view name, const Limits& limits);

// Reading, as a machine fed with pieces of any size.
class Reader {
public:
    struct Events {
        std::function<void(const std::string& path)> folder;
        std::function<void(const std::string& path, std::uint64_t size, long long modified)> file;  // it begins
        std::function<void(std::string_view piece)> data;  // of the file that began
        std::function<void()> done;                        // that file ended
    };
    explicit Reader(Events events, Limits limits = {});
    void feed(std::string_view piece);  // throws Error at the first byte out of the format or of the limits
    void finish();                      // throws when the stream ends before the end marker
    bool ended() const { return ended_; }
    std::uint64_t total() const { return total_; }

private:
    enum class State { Header, Data, Pax, Skip, Padding };
    void header();
    void pax_records();
    void check_place(const std::string& path, bool folder);

    Events events_;
    Limits limits_;
    State state_ = State::Header;
    std::string block_;  // the header being assembled
    std::string pax_;    // the pax records being assembled
    std::uint64_t remaining_ = 0, padding_ = 0, total_ = 0;
    std::size_t entries_ = 0, zero_blocks_ = 0, names_ = 0;
    bool ended_ = false, global_ = false;
    std::string pax_path_;
    std::int64_t pax_size_ = -1;
    long long pax_mtime_ = -1;
    std::set<std::string> files_, folders_;
};

}  // namespace studium::tar
