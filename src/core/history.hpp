// Versions of a project: a local Git repository, one per project. Nothing is ever sent anywhere.
#pragma once
#include <atomic>
#include <functional>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/date.hpp"
#include "base/files.hpp"

namespace studium {

struct FileChange {
    std::string path;
    int added = 0;
    int removed = 0;
    bool binary = false;
};

struct Version {
    std::string id;  // short hash
    Moment when;
    std::string author;
    std::string summary;
    std::vector<FileChange> files;
    int added = 0;
    int removed = 0;
};

struct Pending {  // work not recorded yet
    std::string path;
    char state = 'M';  // M modified, A new, D removed
};

struct DayActivity {
    int versions = 0;
    int lines = 0;  // added + removed
};

class History {
public:
    static constexpr long long kLargeFile = 20 * 1024 * 1024;  // left out of the automatic record
    // The files the Bibliotheca keeps as sources stay in the folder and travel in the copy; the history keeps their
    // SHA-256 in the ficha of each reference, which proves what was attached without storing it twice.
    static constexpr std::string_view kSources = "/Bibliotheca/Referencias/*/Fontes/";
    static constexpr int kPackAfter = 256;  // loose objects before the history is packed

    explicit History(std::string project_root) : root_(std::move(project_root)) {}

    static bool available();  // Git is installed
    bool active() const;      // this project has its own repository
    void start(std::string_view author);
    void load(int limit = 1000);  // versions and pending changes
    // A history whose reading threw (Git could not even start): no versions, and problem() says why. The interface
    // reads in the background, where an exception has nowhere to go.
    static History unreadable(std::string project_root, std::string why) {
        History h(std::move(project_root));
        h.problem_ = std::move(why);
        return h;
    }

    const std::vector<Version>& versions() const { return versions_; }
    // Why the versions could not be read (Git failed), in Git's words; "" when they were. No versions and a
    // problem is not the same as no versions.
    const std::string& problem() const { return problem_; }
    const std::vector<Pending>& pending() const { return pending_; }
    const std::string& branch() const { return branch_; }
    const std::map<Date, DayActivity>& days() const { return days_; }
    std::vector<Version> on(Date day) const;
    char state(std::string_view path) const;  // 0 when recorded; also answers for directories

    // Records everything that changed, or only the given paths. Returns the new id, or "" when there was
    // nothing to record.
    std::string record(std::string_view message, std::string_view author, const std::vector<std::string>& only = {});
    std::string diff(std::string_view id, std::string_view path = {}) const;  // "" as id: pending changes
    // Puts back a file as it was in version `id`. What the file holds now is kept first, where it can be given back:
    // in a version when it can be recorded, or else in a private copy (.git/studium/preservados), verified byte by
    // byte. When it cannot be kept, nothing is restored. kept() says where it went.
    void restore(std::string_view id, std::string_view path, std::string_view author);
    const std::string& kept() const { return kept_; }

    const std::vector<std::string>& skipped() const { return skipped_; }  // large files left out of the last record

    // From now on `pattern` (a line of .gitignore) stays out of the history: the line is added once, and what was
    // already recorded stops being followed, staying in the folder. Recorded as a version; false when nothing changed.
    bool leave_out(std::string_view pattern, std::string_view why, std::string_view message, std::string_view author);
    // What the history occupies, packed or not, in bytes; 0 without a history.
    unsigned long long size() const;

    // The packing of the history (ORD-011). The small files Git keeps for each version become one pack once there
    // are `pack_threshold` of them (0: only when asked, versao compacta): 83 versions took 2,7 MB loose and 62 kB
    // packed. It is never done in the moment of a key: after a version, `deferred`, when set, takes it to a worker
    // of its own (the interface's); without it the caller packs, as the shell does. Packing never prunes, never
    // expires a reflog, never rewrites: every version stays recoverable, and a pack cut in the middle is only
    // thrown away by the next one.
    static inline std::atomic<int> pack_threshold = kPackAfter;
    static inline std::function<void(const std::string& root)> deferred;
    long loose() const;  // loose objects, as git count-objects says; 0 without a history
    // Packs when the loose objects reach the threshold, or always with `force`; ends early when `cancel` is set.
    // False only when Git failed; true when there was nothing to do.
    bool pack(bool force = false, const std::atomic<bool>* cancel = nullptr) const;

    // Any other question to Git, with the same quiet environment: the output, or "" when it failed.
    std::string ask(const std::vector<std::string>& arguments, bool* ok = nullptr) const;
    std::string head() const;                // full id of the last version, "" without versions
    std::vector<std::string> roots() const;  // full ids of the first versions
    long count() const;                      // versions up to the last one

private:
    void after_change() const;  // deferred, or pack
    std::vector<std::string> command(std::initializer_list<std::string_view> arguments) const;
    std::vector<std::string> command(const std::vector<std::string>& arguments) const;
    bool load_pending();  // false when Git could not say what changed
    // Runs git with `environment` and `input`; throws with Git's own words when it fails.
    std::string run(const std::vector<std::string>& arguments,
                    const std::vector<std::pair<std::string, std::string>>& environment,
                    std::string_view input = {}) const;
    // A version made in an index of Studium's own: the tree of the last version, changed by `stage`. The person's
    // index (what git add prepared) is left as it was; `settle` then brings it to the new version for what was
    // recorded. The version is made only if the last one is still the last when it is done. "" when nothing changed.
    using Stage = std::function<void(const std::vector<std::pair<std::string, std::string>>& environment)>;
    std::string commit_with(std::string_view message, std::string_view author, const Stage& stage, const Stage& settle);
    std::string keep_current(std::string_view path, const std::string& full, std::string_view author);

    std::string root_;
    std::string branch_;
    std::vector<Version> versions_;
    std::vector<Pending> pending_;
    std::map<Date, DayActivity> days_;
    std::vector<std::string> skipped_;
    std::string kept_, problem_;
    std::optional<files::Stamp> verified_;  // the file as keep_current found it
};

}  // namespace studium
