// The Lixeira: a deleted project waits here, whole and with its history, for the time chosen in the general
// configuration (30 days unless changed), and goes back to Proiecta if restored. Only projects are deleted in
// Studium: what is inside a project is retired or archived, and its versions keep it.
//
// ~/Studium/Lixeira/<project>-<date>/ holds the project folder as it was and exclusao.json (who deleted it,
// when, what it was). The origin of the project records the deletion and the restoration as events, so that a
// project that comes back says where it has been.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "base/date.hpp"
#include "core/workspace.hpp"

namespace studium::lixeira {

inline constexpr std::string_view kFolder = "Lixeira";        // in the workspace
inline constexpr std::string_view kRecord = "exclusao.json";  // in each entry, beside the project

struct Entry {
    std::string name;               // the folder of the entry: "tcc-2027-03-22-1342"
    std::string path;               // absolute
    std::string project;            // the identifier it had
    std::string title, authorship;  // as they were
    std::string deleted, by;        // ISO date and time; the name configured where it was deleted
    std::uintmax_t bytes = 0;
    long files = 0;
    std::optional<Date> expires;  // the day it goes for good; none while the Lixeira keeps until emptied
    bool readable = true;         // false: no record, or no project inside (written by hand, or half there)
};

std::string folder(const Workspace& w);
inline constexpr int kUntrusted = -1;            // the setting cannot be read or is not accepted: nothing expires
int retention(const Workspace& w);               // days; 0: until emptied; kUntrusted
std::vector<Entry> entries(const Workspace& w);  // the newest first
// An entry by its folder name or by the project it holds (the newest one); an Error that says which exist.
Entry find(const Workspace& w, std::string_view name);

// Moves the project, with its history, to the Lixeira. `before_move` runs when everything that can fail on the
// side of the Lixeira is ready, the project still untouched: `projeto exclui` records the deletion there. An
// exception leaves the project where it was and nothing in the Lixeira.
Entry remove(const Workspace& w, const std::string& id, const std::function<void()>& before_move = {});
// Puts it back in Proiecta, under the identifier it had or `as`, and returns the identifier.
std::string restore(const Workspace& w, std::string_view name, std::string_view as);
void erase(const Workspace& w, std::string_view name);  // for good
// What passed the time of the Lixeira goes for good. Says what went, in a sentence; "" when nothing did.
std::string expire(const Workspace& w);

std::vector<Command> commands();

}  // namespace studium::lixeira
