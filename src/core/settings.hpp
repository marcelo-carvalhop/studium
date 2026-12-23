// The settings of this Studium, all in one place: the general configuration screen (STU020) shows them, config
// define accepts them and config mostra lists them, from this one table. Each says what it is for in a line.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/workspace.hpp"

namespace studium::settings {

enum class Kind { Text, Choice, Toggle };

struct Option {
    std::string_view value, label;
};

struct Setting {
    std::string_view name;     // as typed in config define: "autor"
    std::string_view key;      // as stored in .studium/config.json: "author"
    std::string_view label;    // on the screen: "Autoria"
    std::string_view section;  // the heading it goes under
    Kind kind = Kind::Text;
    std::vector<Option> options;  // a choice: the first is the default
    std::string_view help;        // one line of at most 76 characters
    int width = 16;
};

const std::vector<Setting>& all();
const Setting* find(std::string_view name);  // by name or key, accents and case ignored
// The value as stored, or an Error that lists what is accepted.
std::string check(const Setting& s, std::string_view value);
std::string value(const Workspace& w, const Setting& s);       // stored, or the default
std::string shown(const Setting& s, std::string_view stored);  // the label of a choice; the text otherwise

// What is wrong with .studium/config.json, one sentence each; empty when it is sound. Reads only: the file is never
// rewritten because of what is found. `critical`: an operation that deletes or cleans stays off because of it.
struct Issue {
    std::string key;  // "" for the file as a whole
    std::string text;
    bool critical = false;
    bool info = false;  // only worth knowing (a key this version does not know): not counted as a problem
};
std::vector<Issue> review(const Workspace& w);
// The value of a setting only when it can be trusted: nullopt when the file cannot be read, is of a format this
// version does not know, or holds a value that is not accepted. What deletes or cleans asks this, and stops.
std::optional<std::string> trusted(const Workspace& w, const Setting& s);
// "A configuração tem 2 problemas: studium config verifica", or "".
std::string notice(const Workspace& w);

}  // namespace studium::settings
