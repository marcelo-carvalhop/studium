// D13: local writing dictionary. One derived snapshot per explicit consultation.
// No workspace mutations; no content from private notes in the catalogue.
#pragma once
#include "core/scriptorium.hpp"

namespace studium::dicionario {
inline constexpr int api_version = 1;
struct Item {
    std::string id, type, title, path, insertion, key, author, year, tags, origin, state;
    int line = 0;
    bool usable = true;
    std::vector<std::string> works;
};
struct Catalogue {
    std::vector<Item> items;
    bool complete = true;
};
Catalogue catalogue(const Workspace&, const std::string& project, std::string_view kind = {});
bool matches(const Item&, std::string_view query, std::string_view kind = {}, std::string_view work = {});
struct Location {
    std::string id, path, state;
    int line = 0, column = 0;  // one-based UTF-8 byte column
    std::vector<std::string> works;
};
std::vector<Location> inspect(const Catalogue&, std::string_view path, std::string_view buffer);
std::vector<Location> usages(const Workspace&, const std::string&, const Catalogue&, std::string_view id);
Json item_json(const Item&);
std::vector<Command> commands();
}  // namespace studium::dicionario
