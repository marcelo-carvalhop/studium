// Planning the agenda of a project (AGE-001 to AGE-008), on the same Org lines the calendar and Emacs read: series
// with exceptions, dependencies between activities (":BLOCKER:", as org-depend writes it), sessions of work (CLOCK
// lines of the :LOGBOOK:), the baseline kept apart from the current dates, the week, the schedule and the critical
// path. Nothing here moves an activity of the person by itself: what would change is shown first.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "core/command.hpp"
#include "core/agenda.hpp"

namespace studium::planejamento {

// ---- dependencies (AGE-002). Finish to start: an activity begins after the ones it depends on end.
std::vector<std::string> depends_on(const Entry& e);  // the ids of :BLOCKER:
// "livre", "bloqueada por X", "dependência ausente: X"; "" for what does not wait on anything.
std::string blocking(const Agenda& agenda, const Entry& e);
// The ids from `from` back to itself when `from` would come to depend on `on`; empty when there is no cycle.
std::vector<std::string> cycle_if(const Agenda& agenda, const std::string& from, const std::string& on);

// ---- dates of an activity (AGE-003, AGE-006, AGE-008).
struct Span {
    std::optional<Date> start, end;
    int days = 0;  // inclusive: an activity of one day has 1; 0 when unknown
};
Span planned(const Entry& e);             // :INICIO: and :DURACAO: before the date of the entry
Span baseline(const Entry& e);            // :BASE_INICIO:, :BASE_DATA:, as first planned; empty without
Span actual(const Entry& e, Date today);  // :INICIO_REAL: or the first session; CLOSED or :FIM_REAL:
std::optional<int> duration_days(std::string_view typed);  // "5", "5d", "2s" (semanas), "1m" (30 dias)

// ---- sessions of work (AGE-004).
struct Session {
    std::string entry;   // id of the activity, or "" for the project
    std::string title;   // of the activity, or the module
    std::string module;  // Agenda, Notae, Scriptorium... from the file or :MODULO:
    Moment start;
    std::optional<Moment> end;
    int minutes() const;  // 0 while open
};
std::vector<Session> sessions(const Workspace& w, const std::string& project);

// ---- the schedule (AGE-003) and the week (AGE-005), for the screens.
struct Row {
    const Entry* entry = nullptr;
    Span plan, base, done;
    std::string state;  // planejada, em curso, atrasada, concluída, sem data de início, marco
    std::string blocked;
    bool milestone = false, critical = false;
};
std::vector<Row> schedule(const Agenda& agenda, Date today);
struct WeekItem {
    std::string group, when, title, id, state;
    bool done = false, late = false;
};
std::vector<WeekItem> week(const Workspace& w, const std::string& project, const Agenda& agenda, Date monday);

// ---- the critical path (AGE-008), by days of the calendar or working days (Monday to Friday).
struct Path {
    struct Node {
        const Entry* entry = nullptr;
        int duration = 0;
        Date es, ef, ls, lf;
        int slack = 0;
        bool critical = false;
    };
    std::vector<Node> nodes;
    std::vector<std::string> incomplete;           // what was left out, and why
    std::vector<std::vector<std::string>> routes;  // the critical routes, by id
    std::vector<std::string> cycle;                // not empty: no path, the network has this cycle
};
Path critical_path(const Agenda& agenda, bool working_days);

std::vector<Command> commands();
std::vector<Command> ical_commands();    // agenda exporta ics, agenda importa ics (AGE-007), in core/planejamento_ical
size_t ics_read(std::string_view data);  // reads a calendar as the import does; throws Error on what is not one

}  // namespace studium::planejamento
