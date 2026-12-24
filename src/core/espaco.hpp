// The protection of the workspace. Studium has no login: each person of the system has a ~/Studium of their own,
// and what keeps it theirs is the system itself, by the permissions of the files. This module checks them and what
// is left over after the work: temporary files of a process that ended badly, copies that editors keep beside a
// file (file~, #file#), Vim swap files, Emacs locks and links. A copy left by an editor holds the whole text, and
// it stays when the document is retired or removed: that is the garbage that weakens the privacy of a diary.
//
// Nothing here follows a link, and nothing is removed without being listed first.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "app/commands.hpp"
#include "core/workspace.hpp"

namespace studium::espaco {

enum class Kind { Temporary, Backup, AutoSave, Swap, Lock, Link, Conflict };
std::string_view label(Kind k);  // "temporário", "cópia de editor", ...

struct Leftover {
    Kind kind = Kind::Temporary;
    std::string path;  // relative to the workspace
    std::uintmax_t bytes = 0;
    long long modified = 0;  // seconds since the epoch
    bool removable = false;  // nothing of the person is lost if it goes
    std::string note;        // why it stays, or where a link points
};

struct Report {
    std::string root;
    unsigned mode = 0;  // of the workspace folder
    bool owner = true;  // the folder belongs to whoever runs Studium
    std::size_t files = 0, folders = 0;
    std::uintmax_t bytes = 0;
    std::size_t open = 0;                    // files and folders that others could read if they reached them
    std::vector<std::string> open_examples;  // a few of them, outside the histories
    std::vector<Leftover> leftovers;
    bool cores = false;  // a crash would write the memory of the process to disk
    unsigned mask = 0;   // the umask of the process

    bool exposed() const { return !owner || (mode & 077) != 0; }  // others reach the workspace
    std::size_t removable() const;
};

Report survey(const Workspace& w);
std::size_t protect(const Workspace& w);  // takes from others every permission in the workspace; returns the changes
// Removes what is removable; returns what went. `only` limits it to one kind (integridade repara removes only the
// temporaries of processes that ended: the copies an editor keeps are the person's to decide, in STU025).
std::vector<Leftover> clean(const Workspace& w, std::optional<Kind> only = {});

// The copies an editor keeps beside a document (file~, #file#): they go with it when it is retired.
std::size_t drop_companions(const std::string& path);

std::vector<Command> commands();

}  // namespace studium::espaco
