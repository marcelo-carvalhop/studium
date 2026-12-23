// Where the person stopped (ORD-007): the project, the screen and the row chosen there, kept between sessions in
// $XDG_STATE_HOME/studium/sessao.json, for the twenty workspaces opened last. Nothing of the research goes there:
// a workspace by a hash of its folder, a row by its identifier, never a title, a text or a search. Not a version
// either: it is the state of one person's screen, thrown away when it cannot be read.
#pragma once
#include <optional>
#include <string>

#include "core/workspace.hpp"

namespace studium::sessao {

struct State {
    std::string project;  // "" for a screen of the workspace
    int code = 0;         // the screen: one that opens by its code alone
    std::string place;    // Panel::place(), "" for none
};

std::string file();
bool resumable(int code);  // the screens a session goes back to: the lists of each module, the start, the Diarium
// The state of this workspace; nullopt when there is none, with `problem` saying why when the file was unusable.
std::optional<State> load(const Workspace& w, std::string* problem = nullptr);
void save(const Workspace& w, const State& s);  // never throws: a session not kept only starts from the beginning

}  // namespace studium::sessao
