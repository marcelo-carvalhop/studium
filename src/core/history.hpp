// Versions of a project: a local Git repository, one per project. Nothing is ever sent anywhere.
#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "base/date.hpp"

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

    explicit History(std::string project_root) : root_(std::move(project_root)) {}

    static bool available();  // Git is installed
    bool active() const;      // this project has its own repository
    void start(std::string_view author);
    void load(int limit = 1000);  // versions and pending changes

    const std::vector<Version>& versions() const { return versions_; }
    const std::vector<Pending>& pending() const { return pending_; }
    const std::string& branch() const { return branch_; }
    const std::map<Date, DayActivity>& days() const { return days_; }
    std::vector<Version> on(Date day) const;
    char state(std::string_view path) const;  // 0 when recorded; also answers for directories

    // Records everything that changed, or only the given paths. Returns the new id, or "" when there was
    // nothing to record.
    std::string record(std::string_view message, std::string_view author, const std::vector<std::string>& only = {});
    std::string diff(std::string_view id, std::string_view path = {}) const;  // "" as id: pending changes
    void restore(std::string_view id, std::string_view path, std::string_view author);

    const std::vector<std::string>& skipped() const { return skipped_; }  // large files left out of the last record

    // Any other question to Git, with the same quiet environment: the output, or "" when it failed.
    std::string ask(const std::vector<std::string>& arguments, bool* ok = nullptr) const;
    std::string head() const;                // full id of the last version, "" without versions
    std::vector<std::string> roots() const;  // full ids of the first versions
    long count() const;                      // versions up to the last one

private:
    std::vector<std::string> command(std::initializer_list<std::string_view> arguments) const;
    void load_pending();
    std::string commit(std::string_view message, std::string_view author);

    std::string root_;
    std::string branch_;
    std::vector<Version> versions_;
    std::vector<Pending> pending_;
    std::map<Date, DayActivity> days_;
    std::vector<std::string> skipped_;
};

}  // namespace studium
