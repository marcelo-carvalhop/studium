// Immutable editorial editions, published only after every retained byte is sealed.
#pragma once
#include "app/commands.hpp"
#include <set>

namespace studium::edicoes {
struct Capture {
    std::string folder;
    Json info = Json::object();
    std::uintmax_t total = 0;
    std::set<std::string> inputs;
    void put(const std::string& name, std::string_view bytes);
    void copy(const std::string& base, const std::string& path, const std::string& name);
    std::string figure(const std::string& base, const std::string& path);
    std::map<std::string, std::string> figures;
};
struct Edition {
    std::string id, date, format, revision, problem;
};
std::vector<Edition> list(const Workspace&, const std::string& project, const std::string& work);
// Reject known external resources and active content in a standalone SVG.
void validate_svg(std::string_view bytes);
std::string bibliography(std::string_view raw, const std::set<std::string>& keys);
std::vector<Command> commands();
}  // namespace studium::edicoes
namespace studium::scriptorium {
Result frozen_export(Context&, const Arguments&, edicoes::Capture&);
}
