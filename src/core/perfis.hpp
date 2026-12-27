// Formatting profiles of an institution or a journal (SCR-009) and the check of a work against one before it is
// submitted (SCR-011). A profile keeps apart the bibliographic style (a CSL) and the editorial form of the whole
// document (paper, margins, type, language, the parts it must have, the limits it sets), says which norm and which
// version it follows and where that was read, and lists its rules. The check answers each rule as what it is: a
// count the Studium can make, a form the export applies, or something only a person can look at. It never certifies
// that a work conforms.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "core/command.hpp"
#include "base/json.hpp"

namespace studium::perfis {

struct Profile {
    std::string id, name, version, norm, source, consulted, csl, paper, size, spacing, language, indent, font_latex;
    std::string top, bottom, left, right;  // margins, as LaTeX reads them: "3cm"
    std::string file;                      // the person's own, in Templates/Perfis; "" when built in
    Json rules = Json::array();
};

std::vector<Profile> profiles(const Workspace& workspace);  // built in, then the person's, which replace them
// Throws when there is none, and when the person's file of that name cannot be used: the built-in one never takes
// its place in silence.
Profile profile(const Workspace& workspace, std::string_view id);

// What keeps a profile from being used, by its strict form: a key it does not know, a value of the wrong kind, a
// paper, a length or a type size LaTeX would not read as written, a rule of an unknown type or without what its
// type needs. Empty when it can be used. Every built-in profile passes (perfis_embutidos_validos).
std::vector<std::string> problems(const Json& profile);
// The person's profile files in Templates/Perfis that cannot be used, each with its first problem: said by
// `scriptorium perfis`, `scriptorium perfil mostra` and `studium diagnostico`, never skipped in silence.
struct Refused {
    std::string file, id, problem;
};
std::vector<Refused> refused(const Workspace& workspace);

struct Check {
    std::string rule, text;
    std::string kind;    // automática, aplicada na exportação, manual
    std::string result;  // cumpre, viola, conferir à mão, não se aplica, aplicada
    std::string detail;  // the exact place and number of a violation, or how to look
};
std::vector<Check> check(const Workspace& workspace, const std::string& project, const Profile& profile,
                         std::string_view work_slug);

// The variables of Pandoc for LaTeX and PDF: paper, margins, type and spacing, language.
std::vector<std::string> latex_variables(const Profile& profile);
// The same for a work that names a norm and no profile, as the export set it before there were profiles: A4, and
// for ABNT and APA their margins, type and spacing. Kept apart from the profiles of the same norms, which differ
// (APA's is on letter paper, in English), so that such a work keeps its pages.
std::vector<std::string> legacy_variables(std::string_view norm);

std::vector<Command> commands();

}  // namespace studium::perfis
