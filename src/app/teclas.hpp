// Keys of one's own (UX-001). Each global action has its function key and its letter (docs/DESIGN.md, 8.1); a
// terminal that keeps F2 or F10 for itself sends nothing for them, so the person can give an action another key:
// a function key, Ctrl or Alt with a letter. That key is turned into the action's function key before any panel
// sees it, and the footer shows it instead. The letters, the keys of moving and of editing, and the global
// combinations (Ctrl+C, Ctrl+G, Ctrl+L, Ctrl+Z, Alt+N, Alt+X...) are never taken. A key already given to another
// action is refused, unless the person says --substitui: then it moves. The keys are kept by terminal, as $TERM
// names it, in <workspace>/.studium/teclas.json; "padrao" holds them for every terminal without a profile of its own.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "term/key.hpp"

namespace studium::teclas {

struct Action {
    std::string_view name;  // "novo"
    Key::Code key;          // Key::F2
    std::string_view letter, meaning;
};
const std::vector<Action>& actions();

std::string label(const Key& key);  // "F12", "Ctrl+O", "Alt+K": as the footer writes it
// The key as typed in teclas define ("ctrl+o", "Ctrl+O", "f12", "alt+k"); nullopt for one that cannot be given,
// with `why` saying the reason.
std::optional<Key> parse(std::string_view typed, std::string* why = nullptr);

class Map {
public:
    Map() = default;
    // The keys of the profile of this terminal, read from the workspace; a file that cannot be read gives none,
    // and `problem` says so.
    static Map load(const std::string& workspace_root, std::string_view term);
    // The key the panels see: the action's function key for a key of one's own; the key itself otherwise.
    Key translate(const Key& key) const;
    // What the footer shows for a function key: the key of one's own, or "".
    std::string shown(Key::Code function) const;
    const std::map<std::string, std::string>& chosen() const { return chosen_; }  // action, typed key
    const std::string& profile() const { return profile_; }
    const std::string& problem() const { return problem_; }

private:
    std::map<std::string, std::string> chosen_;
    std::vector<std::pair<Key, Key::Code>> keys_;
    std::string profile_ = "padrao", problem_;
};

std::string profile_of(std::string_view term);  // "padrao" for none
std::vector<Command> commands();                // teclas lista, teclas define, teclas padrao, teclado testa

}  // namespace studium::teclas
