// Schedule of a project, read from and written to Org files.
// The calendar, Emacs (org-agenda) and any text editor work on the same lines: there is no second copy.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/date.hpp"
#include "base/files.hpp"
#include "core/catalog.hpp"

namespace studium {

// Declared by precedence: when a day holds several entries, the calendar shows the first kind.
enum class EntryKind { Delivery, Milestone, Meeting, Task, Event, Note };

std::string_view kind_label(EntryKind kind);  // entrega, marco, reunião, tarefa, evento, nota
std::optional<EntryKind> parse_kind(std::string_view word);

struct NewEntry {
    EntryKind kind = EntryKind::Task;
    std::string title;
    Date date;
    std::optional<int> time;
    std::string note;
    bool deadline = false;  // a task may carry a deadline instead of a scheduled date
};

struct Entry {
    // The ":ID:" of the heading's drawer when it has one (Org's own identity: editing the title, the date or the
    // file keeps it); otherwise a short hash, stable while title, date and file do not change.
    std::string id;
    bool written_id = false;
    std::string path;    // relative to the project
    int line = 0;        // heading, zero based
    int stamp_line = 0;  // where the date is
    int level = 1;
    std::string heading;  // raw heading: checked again before any change
    std::string keyword;
    bool done = false;
    std::string title;
    std::vector<std::string> tags;
    EntryKind kind = EntryKind::Task;
    Date date;
    std::optional<int> time;
    std::string note;  // first line of the body
    bool deadline = false;
    std::vector<std::string> note_links;  // Notae IDs from explicit file links

    bool open() const { return !done && kind != EntryKind::Note && kind != EntryKind::Event; }
    bool late(Date today) const { return open() && date < today; }
};

class Agenda {
public:
    static constexpr std::string_view kFile = "Agenda/agenda.org";

    explicit Agenda(std::string project_root) : root_(std::move(project_root)) {}

    void load();  // every .org file of the project with a dated heading
    const std::vector<Entry>& entries() const { return entries_; }  // by date, time and precedence
    std::vector<Entry> on(Date day) const;
    std::vector<Entry> upcoming(Date from) const;  // late entries first, then the future ones
    const Entry* find(std::string_view id) const;  // accepts a unique prefix
    const Entry* delivery() const;
    int open_count() const;
    int late_count(Date today) const;

    // Every change rewrites only the lines involved. The rest of the file is preserved byte by byte.
    void add(const NewEntry& entry);
    void link_note(const Entry& entry, std::string_view note_id, std::string_view note_path);
    void toggle_done(const Entry& entry);
    void move(const Entry& entry, Date date, std::optional<std::optional<int>> time = {});
    void rename(const Entry& entry, std::string_view title, EntryKind kind);
    void remove(const Entry& entry);  // only entries of agenda.org
    void set_delivery(Date date, std::string_view title);

private:
    // Reads the file of `entry` for a change (refusing one that cannot be read whole) and finds its line.
    std::vector<std::string> open_for_edit(const Entry& entry, int& line) const;
    // Writes back the file read by open_for_edit, only if nobody changed it in between.
    void store(const std::string& path, const std::vector<std::string>& lines);

    std::string root_;
    std::vector<Entry> entries_;
    mutable std::string opened_path_;  // the file open_for_edit or add read last, and how it was then
    mutable files::Loaded opened_;
};

// Exposed for the tests and for the reader.
std::vector<Entry> parse_org_entries(std::string_view content, std::string_view path);

// Milestones of the plan, moved to the previous working day when they fall on a weekend.
std::vector<std::pair<std::string_view, Date>> suggested_milestones(const Nature& nature, Date start, Date delivery);

}  // namespace studium
