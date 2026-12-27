// What the files of the manuscript share (core/manuscript*.cpp): the work as it is read and saved, its sections and
// its editorial ficha, and the options the commands have in common. Not for other modules: they see
// core/scriptorium.hpp.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/agenda.hpp"
#include "core/command.hpp"
#include "core/edicoes.hpp"
#include "core/genres.hpp"
#include "core/scriptorium.hpp"

namespace studium::scriptorium::works {

struct PreparedWork {
    std::string path, bytes;
    files::Loaded before;
};

// Text of the final composition, for the person and for Emacs: only calls. Each text keeps its title as the
// heading of its part; ":lines" leaves its header out (an exporter would join every title and author into one).
// Pre-textual and post-textual elements carry no number (NBR 14724): Emacs and Pandoc read the property.
inline constexpr std::string_view kUnnumbered = ":PROPERTIES:\n:UNNUMBERED: t\n:END:\n";

inline const Option kWorkOption = {"obra", "", "<obra>", "outra obra do projeto; a principal por padrão"};

// The section of a generated element: always ready, with a title, never a file.
Section element_section(const genres::Genre& g, bool included);

bool valid_group_path(std::string_view path);

bool group_role(std::string_view role);

Section group_section(std::string path, std::string title, std::string role, bool included);

// The form of a section: a generated element has its own, with its place in the work.
const genres::Genre* form_of(const Section& s);

bool editorial_role_allowed(const genres::Genre* g);

// Where a section goes when it enters a work: its place, and inside the place the order of NBR 14724 for the
// elements before and after the body. The body keeps the order the person gave it.
int rank_of(const Section& s);

std::string work_file(std::string_view slug);

std::string safe(const Workspace& w, const std::string& p, std::string_view path);

std::string metadata(const std::string& raw, std::string_view key);

int integer(std::string_view s, int def = 0);

// A ficha carries plain text, never executable Org/LaTeX markup. Longer or richly
// formatted abstracts belong to an ordinary manuscript text.
std::string editorial_text(std::string_view value, std::string_view label, size_t limit);

bool abstract_collision(const Work& w);

void validate_editorial(const Editorial& e);

Json editorial_json(const Editorial& e);

// Resolve an exact, persistent, unambiguous Agenda ID. It is deliberately not a copy of a date.
std::optional<Entry> editorial_deadline(const Workspace& w, const std::string& p, std::string_view id);

Result changed(std::string s);

std::string call(const Section& s, int toc_depth);

// "../x.org", as the composition file writes it, is Scriptorium/x.org; any other target is not a text.
std::string called(std::string_view target);

// The ID is minted once and stored; later path/title/position changes do not enter its identity.
void identify(Work& work);

Section anchored(const Workspace& w, const std::string& p, const std::string& address);

PreparedWork prepare_work(Context& c, Work& work, bool retiring = false);

void save_work(Context& c, Work& work, std::string_view why = "Scriptorium: composição final", bool retiring = false);

void adopt_legacy(Work& work, const Project& project);

bool matches(const Section& s, std::string_view key);

// The work named by --obra; the main one without it.
std::string chosen(const Context& c, const Arguments& a);

size_t insertion_point(std::string_view raw, const Arguments& a);

std::string author_problem(const Workspace& w, const std::string& p, const Work& work);

// What the person accepted of the audit of a work (SCR-004), beside its composition file:
// {"formato": "studium-aceites", "versao_formato": 1, "aceites": [{id, categoria, arquivo, detalhe, motivo, por, em}]}.
std::string acceptances_file(const Work& work);

std::vector<Finding> audit_compiled(const Workspace& w, const std::string& p, const Work& work,
                                    const Manuscript& compiled, bool rigor, std::set<std::string>* used_keys = nullptr,
                                    std::string* selected_bibliography = nullptr);

Result export_main(Context& c, const Arguments& a, bool preview = false, edicoes::Capture* frozen = nullptr);

}  // namespace studium::scriptorium::works
