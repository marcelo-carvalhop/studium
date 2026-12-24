#include "app/session.hpp"

#include <algorithm>

#include "base/files.hpp"

namespace studium {

Session::Session(Workspace& workspace, std::string_view id)
    : project(workspace.project(id)), root(workspace.project_path(id)), agenda(root), history(root),
      workspace_(workspace) {
    reload();
}

void Session::reload() {
    project = workspace_.project(project.id);
    agenda.load();
    modules = {};
    documents = workspace_.documents(project.id);
    std::stable_sort(documents.begin(), documents.end(),
                     [](const Document& a, const Document& b) { return a.modified > b.modified; });
    for (const Document& d : documents) {
        const int m = module_index(d.path.substr(0, d.path.find('/')));
        if (m < 0) continue;
        ModuleStats& stats = modules[static_cast<size_t>(m)];
        stats.modified = std::max(stats.modified, d.modified);
        if (files::extension(d.path) == ".bib") continue;
        ++stats.documents;
        if (kModules[static_cast<size_t>(m)].name == "Scriptorium")
            stats.words += count_words(files::read(files::join(root, d.path)));
    }
    references = static_cast<int>(workspace_.references(project.id).size());
    reload_memoria();
    index_days();
}

void Session::reload_memoria() {
    deck = memoria::load(root);
    parameters = memoria::parameters_of(root);
    review = memoria::summarize(deck, Moment::now().date);
}

void Session::adopt(History loaded) {
    history = std::move(loaded);
    history_ready = true;
    index_days();
}

std::optional<Date> Session::delivery() const {
    const Entry* e = agenda.delivery();
    return e ? std::optional(e->date) : std::nullopt;
}

void Session::index_days() {
    days_.clear();
    const Date today = Moment::now().date;
    for (const Entry& e : agenda.entries()) {
        ui::DayMark& mark = days_[e.date];
        // Open entries prevail over finished ones; then the order of EntryKind decides.
        const bool better = !mark.kind || (mark.done && !e.done) || (mark.done == e.done && e.kind < *mark.kind);
        if (better) {
            mark.kind = e.kind;
            mark.done = e.done;
        }
        mark.late = mark.late || e.late(today);
    }
    // The dates to come of each series, a year ahead (AGE-001).
    for (const Entry& e : agenda.occurrences(today - 1, today + 366)) {
        ui::DayMark& mark = days_[e.date];
        if (!mark.kind || (mark.done && !e.done) || (mark.done == e.done && e.kind < *mark.kind)) {
            mark.kind = e.kind;
            mark.done = e.done;
        }
    }
    for (const auto& [day, activity] : history.days()) {
        days_[day].lines = activity.lines;
        days_[day].versions = activity.versions;
    }
}

ui::DayMark Session::mark(Date day) const {
    const auto it = days_.find(day);
    return it == days_.end() ? ui::DayMark{} : it->second;
}

ui::RulerModel Session::ruler(Date today) const {
    ui::RulerModel m;
    m.start = start();
    m.end = delivery().value_or(m.start);
    m.today = today;
    for (const Entry& e : agenda.entries()) m.marks.push_back({e.date, e.kind, e.title, e.done});
    return m;
}

}  // namespace studium
