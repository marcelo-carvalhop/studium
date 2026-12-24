// What the parts of the Notae share among themselves: the record of a note, its body, and the isolated execution
// (notae_execucao.cpp) that the commands (notae.cpp) call. Not a public interface: core/notae.hpp is.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/commands.hpp"
#include "core/notae.hpp"

namespace studium::notae {

std::string metadata(std::string_view id);                         // Notae/Registros/<id>.json
std::string safe(const std::string& root, std::string_view path);  // files::safe, under the project
std::string project(Context& c);                                   // the project's folder; throws without one
std::string digest(std::string_view body);                         // SHA-256 of a text
Note get_managed(const std::string& root, std::string_view id);    // throws when there is no such note
std::string read_body(const std::string& root, const Note& n);     // the text, up to 2 MiB
void save(const std::string& root, const Note& n, std::string event);

Result run_note(Context& c, const Arguments& a, bool formula);  // notae executa, notae renderiza
Result open_result(Context& c, const Arguments& a);             // notae resultado

// The text a new note of a type starts with, as the Studium writes it (NOT-005).
std::string builtin_body(std::string_view type, std::string_view format);
// A model of the person (NOT-005), in ~/Studium/Templates/Notae/<nome>.<org|md|tex>: named after a type, it takes
// the place of the Studium's text for that type and format; with another name, it makes notes of the type its
// first lines declare (STUDIUM_MODELO_TIPO). The fields {{titulo}} and the like are replaced as text; nothing in
// a model is run. `problem` says why it cannot be used.
struct Model {
    std::string name, type, format, file, text, problem;
};
std::vector<Model> person_models(const Workspace& w);
// The person's model for a type, if there is one; throws, with nothing written, when it cannot be used.
std::optional<Model> type_model(const Workspace& w, std::string_view type, std::string_view format);
// The model named with --modelo (a type, for the Studium's own, or a model of the person); throws when there is
// none or it cannot be used. `format` "" takes the only one there is.
Model named_model(const Workspace& w, std::string_view name, std::string_view format);
std::string fill(const Model& m, const std::map<std::string, std::string>& fields);
// A task in the agenda to look at a decision again (NOT-007): moved when there is one, made once. Returns the file.
std::string decision_due(const std::string& root, const Note& n, Date due);
// The mirrors of the project that called a note, with the SHA-256 of the text each used (NOT-004).
std::vector<std::pair<std::string, std::string>> mirrors_using(const std::string& root, const std::string& id);
std::vector<Command> knowledge_commands();

}  // namespace studium::notae
