// The local record of what went wrong (TUT-014): one line per event, with the moment, the level, a stable code,
// the module and the operation, and the system's error. Never a text, a title, a passphrase, a key or anything
// the research holds: only codes, identifiers and counts. Kept in a private file of the workspace, which turns
// over at 256 kB (the previous one stays as .1). A failure to write it changes nothing else: it is dropped.
#pragma once
#include <string>
#include <string_view>

namespace studium::log {

enum class Level { info, warn, error };

// Where the record goes: <workspace>/.studium/registro.log. "" stops recording (the default).
void start(const std::string& workspace_root);
std::string file();  // the file in use, or ""

// `code` is a short identifier ("comando.falhou"), `module` the part of Studium ("notae"), `operation` the
// command or the identifier of an operation; `error` is an errno value, 0 for none; `detail` only counts and
// identifiers, never what the person wrote.
void write(Level level, std::string_view code, std::string_view module, std::string_view operation = {}, int error = 0,
           std::string_view detail = {});

}  // namespace studium::log
