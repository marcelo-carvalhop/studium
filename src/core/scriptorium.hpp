#pragma once
#include "app/commands.hpp"
#include <set>
#include <map>
namespace studium::scriptorium {
// Verse keeps its line breaks; Quote is prose set apart; Rule separates scenes ("-----").
enum class Kind { Text, Heading, Table, Formula, Code, Figure, Error, Verse, Quote, Rule };
struct Source {
    std::string path;
    int line = 1;
};
struct Figure {
    std::string id, caption, path, source, format;
    int width = 0, height = 0, lines = 10, number = 0;
    uintmax_t bytes = 0;
    bool missing = false, duplicate = false;
};
struct Block {
    Kind kind = Kind::Text;
    Source origin;
    std::string content;
    Figure figure;
    int words = 0, rows = 0, cols = 0, heading_level = 0;
    std::string key;
    bool unnumbered = false;  // editorial heading from the work composition
};
struct Manuscript {
    std::string path, title;
    std::string genre = "texto", state = "rascunho";  // #+STUDIUM_FORMATO and #+STUDIUM_ESTADO (core/genres.hpp)
    int order = 0, words = 0, figures = 0;
    int verses = 0, stanzas = 0, rules = 0;  // what a poem and a short story count
    bool error = false;
    std::vector<std::string> authors;      // ordered publication names, for a whole work
    std::map<std::string, int> footnotes;  // resolved Org labels in first-reference order
    bool repeated_footnotes = false;       // Pandoc duplicates native notes at repeated calls
    bool inline_footnotes = false;         // inline Org syntax is preserved, not numbered by this resolver
    std::vector<Block> blocks;
    std::vector<Reference> citations;
};
struct Piece {
    size_t block = 0;
    int part = 0;
    std::string content, key;
    int weight = 0;
    Source origin;
};
using Page = std::vector<Piece>;
struct Format {
    std::string name = "A4";
    int words = 420, lines = 35;
};
struct Progress {
    std::string format = "A4", anchor;
    int index = 0;
    std::set<std::string> done;
};
struct Section {
    std::string path, title;
    bool included = false, missing = false;
    std::string genre = "texto", state = "rascunho";  // from the header of the text
    int title_line = 0;                               // 1-based line of its #+TITLE; 0 when it has none
    int body_line = 1;                                // where its text starts, after the header
};
// The final composition: one Org file made only of calls to the texts, which stay in their own files.
// Emacs and Pandoc export it as it is; Studium reads and exports it the same way. A project may have several
// works made of the same texts (a book and an article): Scriptorium/Estrutura/<slug>.org, the main one being
// manuscrito.org.
inline constexpr std::string_view kMainWork = "manuscrito";
struct Work {
    std::string slug = std::string(kMainWork);  // the name of its file
    std::string title;                          // of the work; the project's while the file has none
    std::string kind;                           // livro, artigo, or "" for any text (#+STUDIUM_OBRA)
    std::string file;                           // relative to the project
    bool written = false;                       // the file exists
    bool current = false;                       // the file holds exactly the calls Studium would write now
    bool legacy = false;                        // written by version 0.7 or earlier: a list of links
    std::vector<std::string> authors;           // names from the existing origin roster, in publication order
    bool authors_explicit = false;              // legacy works inherit the project roster
    std::string composition_bytes;              // snapshot used to detect concurrent editor saves
    std::vector<Section> sections;              // the included ones first, in order; then the others
};
// The kinds of work: what each expects of its texts.
struct WorkKind {
    std::string_view key, label, part;  // "livro", "Livro", "capitulo"
};
const std::vector<WorkKind>& work_kinds();
const WorkKind* find_work_kind(std::string_view word);
struct Finding {
    bool critical = false;
    std::string path;  // the text concerned, or the composition file
    std::string detail;
};
struct Material {
    std::string id, type, title, path, insertion;
};
std::vector<Section> composition(const Workspace&, const std::string&);  // work(...).sections
Work work(const Workspace&, const std::string&, std::string_view slug = kMainWork);
std::vector<std::string> work_slugs(const Workspace&, const std::string&);  // the main one first
std::string work_address(std::string_view slug);  // "@principal", or "@artigo" for compile() and the reader
std::string work_text(const Work&, std::string_view author, bool cites);  // what the composition file holds
std::vector<Finding> audit(const Workspace&, const std::string&, const Work&);
std::vector<Material> library(const Workspace&, const std::string&);
std::vector<Command> manuscript_commands();
bool manuscript_path(std::string_view path);
std::vector<Manuscript> list(const Workspace&, const std::string&);
Manuscript compile(const Workspace&, const std::string&, const std::string&);
Format format(const Workspace&, const std::string&, std::string name = {});
std::vector<Page> paginate(const Manuscript&, const Format&);
Progress progress(const Workspace&, const std::string&, const std::string&);
int locate(const std::vector<Page>&, const Progress&);
std::string citation(const Manuscript&, std::string_view key);
// Named Org footnotes; source labels remain in the source, compiled labels are scoped per file.
std::string display_footnotes(const Manuscript&, std::string_view content);
// Verifies that a manually selected snippet belongs to public prose, excluding private headings and blocks.
bool public_note_excerpt(const Workspace&, const std::string& project, const std::string& path, std::string_view);
std::string figure_number(int n);
std::string section_path(std::string_view title, std::string_view id);
std::vector<Command> commands();
}  // namespace studium::scriptorium
