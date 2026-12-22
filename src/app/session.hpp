// Everything the panels need to know about the open project, loaded once and shared by all of them.
#pragma once
#include <array>
#include <map>
#include <optional>
#include <string>

#include "core/agenda.hpp"
#include "core/history.hpp"
#include "core/memoria.hpp"
#include "core/workspace.hpp"
#include "ui/widgets.hpp"

namespace studium {

struct ModuleStats {
    int documents = 0;
    long long modified = 0;
    long words = 0;
};

class Session {
public:
    Session(Workspace& workspace, std::string_view id);

    void reload();               // files only: a few milliseconds
    void reload_memoria();       // cards and review state only: after a grade in a review session
    void adopt(History loaded);  // versions, read in the background by the interface

    const std::string& id() const { return project.id; }
    Date start() const { return project.start_date(); }
    std::optional<Date> delivery() const;
    ui::DayMark mark(Date day) const;  // what the calendar shows on a day
    ui::RulerModel ruler(Date today) const;

    Project project;
    std::string root;
    Agenda agenda;
    History history;
    bool history_ready = false;
    std::array<ModuleStats, kModules.size()> modules{};
    int references = 0;
    std::vector<Document> documents;  // the most recently changed first
    memoria::Deck deck;               // cards and their state
    memoria::Summary review;          // of today: what STU100, STU150 and STU160 show
    memoria::Parameters parameters;   // of the person: the defaults until "memoria ajusta"

private:
    void index_days();

    Workspace& workspace_;
    std::map<Date, ui::DayMark> days_;
};

}  // namespace studium
