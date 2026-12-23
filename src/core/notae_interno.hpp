// What the parts of the Notae share among themselves: the record of a note, its body, and the isolated execution
// (notae_execucao.cpp) that the commands (notae.cpp) call. Not a public interface: core/notae.hpp is.
#pragma once
#include <string>
#include <string_view>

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

}  // namespace studium::notae
