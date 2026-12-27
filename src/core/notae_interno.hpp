// What the parts of the Notae share among themselves: the record of a note, its body, and the isolated execution
// (notae_execucao.cpp) that the commands (notae_comandos.cpp) call. Not a public interface: core/notae.hpp is.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/command.hpp"
#include "core/notae.hpp"

namespace studium::notae {

std::string metadata(std::string_view id);                         // Notae/Registros/<id>.json
std::string safe(const std::string& root, std::string_view path);  // files::safe, under the project
std::string project(Context& c);                                   // the project's folder; throws without one
std::string digest(std::string_view body);                         // SHA-256 of a text
Note get_managed(const std::string& root, std::string_view id);    // throws when there is no such note
std::string read_body(const std::string& root, const Note& n);     // the text, up to 2 MiB
void save(const std::string& root, const Note& n, std::string event);
// The record of a note whose file was just written in the folder of a reference (referencia nota, ensaio).
std::string register_linked(const std::string& root, const std::string& path, const std::string& title,
                            const std::string& type, const std::string& reference);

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

// What the records (notae.cpp), the reading (notae_leitura.cpp) and the commands (notae_comandos.cpp) of the notes
// share among themselves.
namespace studium::notae::records {

inline constexpr std::string_view registry = "Notae/Registros";  // the records of the notes, one JSON each

inline constexpr uintmax_t limit = 2 * 1024 * 1024;  // of the text of a note

std::string format_for(std::string_view path);

std::string extension(std::string_view f);

std::string kind(std::string v);

std::string format(std::string v);

std::string normalize_tags(std::string_view raw);

std::string page_value(std::string_view value);

void validate_body_path(const std::string& root, std::string_view path);

void append(Json& data, std::string action);

std::string file_digest(const std::string& path);

std::string epistemic(std::string v);

std::vector<Note> managed(const std::string& root);

std::string choose_id(const std::string& root, std::string requested, std::string title);

Json initial(const std::string& id, const std::string& path, const std::string& title, const std::string& type,
             const std::string& ref, const std::string& tags, const std::string& page, const std::string& diary,
             const std::string& author = {});

std::string inferred_reference(std::string_view path);

std::string inferred_type(std::string_view path);

std::string validate_ref(Context& c, std::string ref);

void validate_citation(const std::string& t, const std::string& ref);

std::string agenda_link(const std::string& root, const Note& n);

Result done(const Note& n, std::string msg, const std::string& project_id, bool open = false);

// An identifier of Investigatio as the person typed it: H01, O02, EXP01 (NOT-007).
std::string investigatio_id(const Arguments& a, std::string_view option);

Result diary(Context& c, const Arguments& a);

// Private markup is recognized only outside literal code/math environments.
std::string clean_body(std::string_view raw, std::string_view f);

std::string snippet(const Workspace& w, const std::string& p, const std::string& root, const Note& n,
                    std::string_view f, const Arguments& policy = {});

Result compile(Context& c, const Arguments& a);

Result set_state(Context& c, const Arguments& a);

int positive(std::string_view s, bool zero = false);

int seconds(std::string s);

struct Paragraph {
    int line;
    std::string text;
};
Paragraph paragraph(const std::string& path, int position);

Result verify_mirrors(Context& c, const Arguments& a);

Result decision(Context& c, const Arguments& a);

struct Render {
    std::string content, format;
    int calls;
    std::vector<std::pair<std::string, std::string>> used;  // each note called, with the SHA-256 of its text then
};

Render render(Context& c, const Arguments& a);

}  // namespace studium::notae::records
