// Backup of the whole workspace (TUT-008 to TUT-010): one file, in a folder the person chooses outside the
// workspace, with a manifest that lists every file with its SHA-256. Git is not a backup: the versions go in the
// file too, with the sources kept out of the history, the configuration and the keys known here. A copy of a
// project (copia) is another thing: one project, for another instance; both write through tar::Stream.
//
// The file is a tar compressed by gzip; with age, it is also encrypted, for one or more recipients (an age key or
// an SSH public key) or by a passphrase that age asks for in the terminal. Studium never sees the passphrase nor
// reads a private key: age does both.
#pragma once
#include <functional>
#include <cstdint>
#include <string>
#include <vector>

#include "core/command.hpp"
#include "base/json.hpp"
#include "core/workspace.hpp"

namespace studium::backup {

inline constexpr std::string_view kManifest = "backup.json";
inline constexpr std::string_view kPrefix = "studium-backup-";
inline constexpr std::string_view kInside = "espaco/";  // where the workspace's files are, inside the archive

// What goes in besides the projects, the templates and the configuration.
struct Choice {
    bool diarium = false;   // the personal diary: only when the person says so
    bool trash = false;     // the Lixeira
    bool received = false;  // the copies of projects received (Copias)
    // The diary alone (DIA-004, diario backup): nothing of the projects, the templates nor the configuration. The
    // file is a backup like the others: backup verifica checks it, backup restaura opens it in a new folder.
    bool diarium_only = false;
};

struct Protection {
    enum class Kind { none, recipients, passphrase };
    Kind kind = Kind::none;
    std::vector<std::string> recipients;  // "age1…", "ssh-ed25519 AAAA…", or the path of a file of them
};

struct Item {
    std::string path;  // relative to the workspace
    std::uint64_t bytes = 0;
    std::string sha256;
    long long modified = 0;
};
struct Left {
    std::string path;  // relative to the workspace; a folder for a whole category
    std::string why;
};

struct Manifest {
    std::string studium, created;
    Choice choice;
    std::vector<std::string> folders;
    std::vector<Item> items;
    std::vector<Left> left;  // what was left out, and why
    std::uint64_t total = 0;
    Json json() const;
    static Manifest from(const Json& j);  // throws on anything missing or out of place
};

// What a backup would take, nothing written: sizes from the folder, no SHA-256 yet.
struct Plan {
    std::vector<std::string> folders;
    std::vector<Item> items;
    std::vector<Left> left;
    std::uint64_t total = 0;
};
Plan plan(const Workspace& w, const Choice& c);

struct Made {
    std::string file;
    std::uint64_t bytes = 0;  // of the file written
    std::string sha256;       // of the file written, also in <file>.sha256
    std::size_t files = 0;
    std::uint64_t total = 0;  // of what went in
    std::vector<Left> left;
    bool encrypted = false;
};
// How far a long reading or writing went: the step and how many files of how many. It may throw to stop; a backup
// stopped in the middle leaves nothing in the destination.
using Step = std::function<void(std::string_view step, long done, long total)>;
// Refuses a destination inside the workspace, one without room, and a workspace with an interrupted operation.
Made create(const Workspace& w, const std::string& destination, const Choice& c, const Protection& p,
            const Step& step = {});
// --para and --senha, as the backup commands read them.
Protection protection_of(const Arguments& a);

struct Checked {
    std::string file;
    Manifest manifest;
    bool encrypted = false;
    std::uint64_t bytes = 0;
    std::string sha256;
    bool sidecar = false;  // <file>.sha256 was there, and agreed
};
// Reads the whole backup and checks every file against the manifest. `identity` opens one encrypted for a
// recipient (an age identity or the SSH private key, which only age reads); one encrypted by a passphrase is
// opened by age in the terminal.
Checked verify(const std::string& file, const std::string& identity = {}, const Step& step = {});

struct Restored {
    std::string target;
    std::size_t files = 0;
    std::uint64_t total = 0;
};
// Into a folder that does not exist yet, whole or not at all: every file is checked before the folder appears.
// `only` restores one part ("Proiecta/tcc").
Restored restore(const std::string& file, const std::string& target, const std::string& identity = {},
                 const std::string& only = {}, const Step& step = {});

struct Listed {
    std::string file, created;
    std::uint64_t bytes = 0;
    bool encrypted = false;
    bool intact = false;  // the file still has the SHA-256 recorded beside it when it was made
    std::string why;
};
std::vector<Listed> list(const std::string& destination);  // the newest first

// The backups this Studium made, from .studium/backups.json, the newest first (at most 20): when, where and how
// big, for the diagnosis and STU010. A backup moved or removed since is still listed; `present` says so.
struct Recorded {
    std::string file, created, sha256;
    std::uint64_t bytes = 0;
    bool encrypted = false;
    bool present = false;  // a file of that size is still where it was written (its content is not read)
};
std::vector<Recorded> history(const Workspace& w);

struct Pruned {
    std::vector<std::string> removed, kept, damaged;
};
// Keeps the `keep` newest intact backups of the folder and removes the older intact ones (with `confirm`; without
// it, says what would go). A damaged one is reported, never removed; the last intact one is never removed.
Pruned prune(const std::string& destination, int keep, bool confirm);

std::vector<Command> commands();

}  // namespace studium::backup
