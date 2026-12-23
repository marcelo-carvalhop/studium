// Several files changed as one operation. Each new content is written beside its file and flushed; a journal in
// .studium/transacoes says what goes where; then the files are put in place, one rename each. A process that dies
// in the middle leaves the journal behind, and the operation is finished (once the renames began) or undone (before
// any of them), never half done: `transactions::resolve` does it, the same way however many times it runs.
// One rename is atomic; a set of them is made consistent by the journal, not by a guarantee the system does not give.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "base/files.hpp"

namespace studium {

class Transaction {
public:
    // `what` names the operation as the person would ("Bibliotheca: davis2007 — criada"); `scope` is the project
    // it belongs to, or "" for the workspace. The journal goes to the workspace of the first file written.
    Transaction(std::string what, std::string scope);
    ~Transaction();  // not committed: whatever was prepared is removed; nothing in place was touched
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    // `path` gets `content`, if at commit it is still as `before` found it (a load_for_change; missing for a new
    // file). Nothing is written yet.
    void write(const std::string& path, std::string content, const files::Loaded& before,
               std::optional<unsigned> mode = {});
    // Puts everything in place, or throws with nothing changed. A file that changed since it was loaded stops the
    // operation before anything moves.
    void commit();
    const std::string& id() const { return id_; }

private:
    struct Change {
        std::string path;
        std::string content;
        files::Loaded before;
        std::optional<unsigned> mode;
        std::string temporary;
    };
    std::string id_, what_, scope_, journals_, lock_;
    std::vector<Change> changes_;
    int lock_fd_ = -1;
    bool done_ = false;
    bool applying_ = false;  // the journal says "aplicando": from here on only resolve() undoes nothing
};

namespace transactions {

struct Target {
    std::string path;
    bool existed = false;   // before the operation
    std::string before;     // SHA-256 of what it had, "" when it did not exist
    std::string after;      // SHA-256 of what it gets
    std::string temporary;  // where the new content waits
};

struct Interrupted {
    std::string id, what, scope, state, started;  // state: "preparando" or "aplicando"
    std::vector<Target> targets;
    bool active = false;  // its process still holds it: an operation in progress, not to be touched
    std::string problem;  // the journal could not be read: it is kept as it is, for a person to look at
};

std::string folder(const std::string& workspace);  // <workspace>/.studium/transacoes
std::vector<Interrupted> interrupted(const std::string& workspace);
// What resolve would do, one sentence per file; nothing is written.
std::vector<std::string> plan(const Interrupted& t);
// Finishes ("aplicando") or undoes ("preparando") an interrupted operation and removes its journal. A file that
// changed meanwhile is never overwritten: the content the operation had for it is kept beside it. Returns what was
// done, one sentence per file; throws when the operation is still in progress or its journal is unreadable.
std::vector<std::string> resolve(const std::string& workspace, const std::string& id);

}  // namespace transactions

}  // namespace studium
