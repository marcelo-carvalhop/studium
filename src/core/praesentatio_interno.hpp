// The model of a package that the commands of the Praesentatio (praesentatio_comandos.cpp) share with the
// composition: the vocabulary, the outline in Org, the manifest beside it and where an item goes.
// Not a public interface: core/praesentatio.hpp is what the rest of Studium uses.
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/date.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "core/bibliotheca.hpp"
#include "core/investigatio.hpp"
#include "core/notae.hpp"
#include "core/praesentatio.hpp"

namespace studium::praesentatio {

extern const std::vector<Choice> kDestinations;
extern const std::vector<Choice> kLayouts;
inline constexpr std::uintmax_t kMaxAsset = 64u << 20;  // a figure, a table or an excerpt that enters a package

// The sections a new outline has for a destination; an item goes under the first that names its kind.
const std::vector<std::string_view>& outline_sections(std::string_view destination);
std::string_view purpose(std::string_view destination);                   // what a package for this destination is for
int level_of(std::string_view line);                                      // of an Org heading; 0 for any other line
std::string heading_title(std::string_view line);                         // the title of an Org heading, without tags
std::string keyword(const std::string& content, std::string_view key);    // #+KEY: value
bool project_file(const std::string& root, const std::string& relative);  // a regular file inside the project
inline const std::set<std::string_view> kImage = {".png", ".svg", ".jpg", ".jpeg", ".pdf", ".gif"};
bool has_tag(std::string_view line, std::string_view tag);  // :tag: at the end of a heading
std::string stamp(Date d);                                  // <2027-03-22 seg>
std::string read_project(const std::string& root, const std::string& relative, std::uintmax_t limit = files::kMaxText);
std::string outline_path(std::string_view slug);   // Praesentatio/<slug>.org
std::string manifest_path(std::string_view slug);  // Praesentatio/<slug>.json
Json read_manifest(const std::string& root, const std::string& slug);
Json items_json(const std::vector<Item>& items);
void write_manifest(const std::string& root, const Package& p, Json base, std::string_view change = {});
std::string new_outline(const std::string& title, std::string_view destination, std::optional<Date> due,
                        const std::string& author, const std::string& project);
void place(const std::string& root, const Package& p, const Item& item);             // into the outline
void unplace(const std::string& root, const Package& p, const std::string& target);  // out of it
Item resolve(const std::string& root, std::string_view typed);  // "H01", "exp01/grafico.svg", "@silva2024"
std::string latex_figure(const std::string& asset);             // the PDF a LaTeX publication uses for an SVG
std::vector<Command> meeting_commands();                        // the meetings of orientation (PRE-006)

}  // namespace studium::praesentatio

// What the composition (praesentatio_composicao.cpp), the writing (praesentatio_escrita.cpp) and the rest of the
// package (praesentatio.cpp) share.
namespace studium::praesentatio::composing {

// What the composition reads from the other modules, once for every package.
struct Sources {
    std::map<std::string, bib::Record> references;
    std::vector<investigatio::Hypothesis> hypotheses;
    std::vector<investigatio::Experiment> experiments;
    std::vector<investigatio::Diary> diary;
    std::map<std::string, notae::Note> notes;  // by path
    std::string citation;                      // style of the project
    std::string project_title, author;
    std::string root;  // of the project
    std::string csl;   // Bibliotheca/Estilos/<estilo>.csl, when installed and Pandoc can apply it

    bool numbered = false;                              // the citation style numbers its references
    Sources(const Workspace& w, const std::string& p);  // reads what it can; a module that fails stays empty
    bool numeric() const;                               // a numbered citation style
};

// The CSL file of the style a project names, installed by STU116; empty when there is none. csl_of is the same file
// when Pandoc can apply it: empty without Pandoc or without the bibliography.
std::string style_file(const std::string& root, const std::string& citation);
std::string csl_of(const std::string& root, const std::string& citation);
std::string year_of(const bib::Record& r);

}  // namespace studium::praesentatio::composing
