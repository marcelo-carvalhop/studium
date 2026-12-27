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

// A session of work on an entry (AGE-004): an Org CLOCK line of the :LOGBOOK: drawer. Open while it has no end.
struct Clock {
    Moment start;
    std::optional<Moment> end;
    int line = 0;  // in the file, zero based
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
    // 0.18.0 (AGE-001 to AGE-008): what Org keeps beside the date.
    std::string repeat;                        // "+1w", ".+1d", "++1m": the entry is a series
    std::map<std::string, std::string> props;  // the :PROPERTIES: drawer, keys in capitals
    std::vector<Clock> clocks;                 // the CLOCK lines of the :LOGBOOK: drawer
    std::optional<Date> closed;                // CLOSED: on the planning line
    std::string occurrence_of;                 // a later occurrence of a series: the id of the series
    int priority = 0;                          // [#A] 1, [#B] 2, [#C] 3; 0 without
    int replans = 0;                           // lines "- Replanejado" of the :LOGBOOK: (AGE-006)

    bool open() const { return !done && kind != EntryKind::Note && kind != EntryKind::Event; }
    bool late(Date today) const { return open() && date < today; }
    std::string prop(std::string_view key) const {
        const auto it = props.find(std::string(key));
        return it == props.end() ? std::string() : it->second;
    }
};

// The dates of a series from its rule, in order (AGE-001): `+1w`, `++2m`, `.+1y`, after `from` and up to `until`,
// at most `limit`; a monthly series on the 31st falls on the last day of shorter months, a yearly one on 29/02 on
// 28/02. The exceptions (":EXCECOES:") are left out. Empty when the rule is not understood.
std::vector<Date> series_dates(const Entry& series, Date from, Date until, int limit = 500);
// The next date of a series after `after`, by its rule and exceptions; nullopt at the end of the series.
std::optional<Date> next_of_series(const Entry& series, Date after);
// The Org repeater for a rule typed in Portuguese: diaria, semanal, mensal, anual, with an interval.
std::string repeater_for(std::string_view rule, int interval);
std::string rule_label(std::string_view repeater);  // "toda semana", "a cada 2 meses"

class Agenda {
public:
    static constexpr std::string_view kFile = "Agenda/agenda.org";

    explicit Agenda(std::string project_root) : root_(std::move(project_root)) {}

    void load();  // every .org file of the project with a dated heading
    const std::vector<Entry>& entries() const { return entries_; }  // by date, time and precedence
    std::vector<Entry> on(Date day) const;  // with the occurrences of series that fall on the day
    // The later occurrences of the open series between the two dates (AGE-001), at most 800 days: copies with
    // `occurrence_of` and the id "série@aaaa-mm-dd". entries() has only the entries as written.
    std::vector<Entry> occurrences(Date from, Date until) const;
    std::vector<Entry> upcoming(Date from) const;                // late entries first, then the future ones
    const Entry* find(std::string_view id) const;                // accepts a unique prefix
    std::optional<Entry> occurrence(std::string_view id) const;  // "série@aaaa-mm-dd": a later date of a series
    const Entry* delivery() const;
    int open_count() const;
    int late_count(Date today) const;

    // Every change rewrites only the lines involved. The rest of the file is preserved byte by byte.
    void add(const NewEntry& entry) { add(entry, {}, {}); }
    // With an Org repeater ("+1w": a series, AGE-001) and the lines of a :PROPERTIES: drawer.
    void add(const NewEntry& entry, const std::string& repeat,
             const std::vector<std::pair<std::string, std::string>>& properties);
    void link_note(const Entry& entry, std::string_view note_id, std::string_view note_path);
    void toggle_done(const Entry& entry);
    void move(const Entry& entry, Date date, std::optional<std::optional<int>> time = {});
    // The :PROPERTIES: drawer of an entry: each key set to its value, or taken away when the value is empty. The
    // drawer is made below the planning line when the entry has none; other lines are not touched.
    void set_properties(const Entry& entry, const std::vector<std::pair<std::string, std::string>>& values);
    // Lines appended to the :LOGBOOK: drawer of an entry, made when missing (after :PROPERTIES:).
    void log(const Entry& entry, const std::vector<std::string>& lines);
    // One line of the file of an entry replaced, after checking it is still `before` (a CLOCK line corrected).
    void replace_line(const Entry& entry, int file_line, std::string_view before, std::string_view after);
    // A series (AGE-001): one occurrence concluded, the date going to the next one as Org does (+, ++ and .+),
    // with LAST_REPEAT and a line in the logbook; the series concluded when there is no next date.
    void conclude_occurrence(const Entry& series);
    // The whole series ends: concluded, the repeater taken out of the date, the last date kept in :REPETE_ATE:.
    void end_series(const Entry& series);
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
// The line with the active date of an entry given a new date, the time and the repeater kept; false when the line
// has no date. For changes of several entries at once (agenda replaneja), written by a transaction.
bool restamp(std::string& line, Date date);
// The same changes as Agenda::set_properties and Agenda::log, on the lines of a file read by the caller, for a
// transaction of several entries; `heading` is the line of the heading. org_lines splits a file as the agenda does.
void set_property_lines(std::vector<std::string>& lines, size_t heading,
                        const std::vector<std::pair<std::string, std::string>>& values);
void log_lines(std::vector<std::string>& lines, size_t heading, const std::vector<std::string>& added);
std::vector<std::string> org_lines(std::string_view content);
std::string org_stamp(Date date, std::optional<int> time, char open = '<');  // <2027-03-22 seg 10:00>, [..]
std::optional<Moment> parse_org_moment(std::string_view stamp);              // [2027-03-22 seg 10:00]

// Milestones of the plan, moved to the previous working day when they fall on a weekend.
std::vector<std::pair<std::string_view, Date>> suggested_milestones(const Nature& nature, Date start, Date delivery);

// "Reunião com a orientação 23/12 14h" -> subject, date, time. The date and the time may come unquoted at the end.
struct QuickEntry {
    std::string title;
    std::optional<Date> date;
    std::optional<int> time;
    EntryKind kind = EntryKind::Task;  // "Reunião de orientação" is a meeting without anyone having to say so
};
QuickEntry parse_quick_entry(std::string_view input, Date today);

}  // namespace studium
