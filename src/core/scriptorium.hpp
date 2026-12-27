// The Scriptorium of a project: its texts and their compilation, the works composed of them (the Compositio), the
// audit and the export, the transcription and the reading (docs/modulos/SCRIPTORIUM.md). Its files share
// core/scriptorium_interno.hpp; those of the works, core/manuscript_interno.hpp.
#pragma once
#include <map>
#include <set>
#include "core/bibliotheca.hpp"
#include "core/command.hpp"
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
    // A scientific object (SCR-001): a figure, or a table, an equation or a code with #+LABEL or #+CAPTION. The
    // number follows the order of the work: "3", or "2.1" in a book, chapter by chapter.
    std::string label, caption, number;
    std::vector<std::string> index_marks;  // the #+INDEX written just above it
};
// The objects of a compiled work, in order, and every call to them: "[[fig:x]]", "[[tab:x]]", "[[eq:x]]", "[[cod:x]]".
struct Object {
    std::string kind;    // Figura, Tabela, Equação, Código
    std::string label;   // fig:curva
    std::string number;  // as the text says it: "3", "2.1"
    std::string caption;
    Source origin;
    int calls = 0;
};
// A transclusion as the compile met it (SCR-005): live, or pinned to a version of a note or to a copy of a file.
struct Transclusion {
    std::string from;       // the text that calls
    int line = 0;           // of the call
    std::string target;     // the project file included: Notae/x.org, Investigatio/…/tabela.csv, Scriptorium/y.org
    std::string fragment;   // #name, when part of the file
    std::string note;       // the id, when the target is a note
    std::string version;    // pinned: "v0002" for a note, the first 12 hex digits of the SHA-256 for a file
    std::string newer;      // pinned: the version that is current now, or "atual" when only the text moved on
    std::string epistemic;  // of the note
    std::string problem;    // why it could not be included
};
// The calls of a transclusion, as written in a text: "{{notae:id}}", "{{notae:id@v0002}}", "#+TRANSCLUIR: x.csv" and
// "#+TRANSCLUIR: x.csv :fixada 3f2a9c0d1b2e". `pin` is empty for a live one.
struct Call {
    bool note = false;
    std::string target;  // the note id, or the path as written (with #fragment)
    std::string pin;
};
Call parse_call(std::string_view line);  // throws when the line is not a call
std::string call_line(const Call& call);
inline constexpr std::string_view kPinned = "Scriptorium/Fixadas";  // the copies of pinned files, by fingerprint
// A term of the glossary (SCR-002), written by the person in Scriptorium/Glossario/glossario.org: a heading, its
// properties (:ID:, :SIGLA:, :IDIOMA:, :SINONIMOS:, :FONTE:, :INCLUIR:) and the definition below. Called in a text
// as [[gls:id]]: the first call says "Controller Area Network (CAN)", the others "CAN".
struct Term {
    std::string id, term, abbreviation, language, synonyms, source, definition;
    bool include = false;  // in the lists even without a call
    int line = 0;          // of its heading in the glossary
    int uses = 0;          // calls in the compiled text
};
inline constexpr std::string_view kGlossary = "Scriptorium/Glossario/glossario.org";
// A mark of the index, "#+INDEX: termo", where it is: the section it falls in and the line (SCR-002).
struct IndexEntry {
    std::string term, section;
    Source origin;
};
// A claim the person marked as still without its evidence: "#+PENDENTE: fonte da taxa de erro" (SCR-004).
struct Pending {
    std::string path;
    int line = 0;
    std::string text;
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
    std::vector<Transclusion> transclusions;
    std::vector<Pending> pending;
    std::vector<Term> glossary;                 // in the order of the glossary file
    std::string glossary_order = "alfabetica";  // or "uso": #+ORDEM of the glossary
    std::vector<IndexEntry> index;
};
// How a call to a term is written: the first one with the abbreviation in parentheses.
std::string term_call(const Term& term, bool first);
std::vector<Object> objects(const Manuscript& compiled);
// "Figura 3", "Tabela 2.1", "Equação (4)", "Código 1": how a call to the object is written; "" when there is none.
std::string object_call(const Manuscript& compiled, std::string_view label);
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
    // Where the anchor came from (SCR-006): when its text changes, the session goes back to the same place by
    // the start of the text, then by the line in the same file, and only then by the position.
    std::string origin, excerpt;
    int line = 0;
};
// The start of a piece, as the anchor remembers it: the first words, without what moves when it is edited.
std::string excerpt_of(std::string_view text);
struct Section {
    std::string path, title;
    bool included = false, missing = false;
    std::string genre = "texto", state = "rascunho";  // from the header of the text
    int title_line = 0;                               // 1-based line of #+TITLE or anchor heading; 0 when absent
    int level = 1;                                    // editorial call depth, not the source Org heading depth
    std::string role = {}, editorial_title = {};      // optional overrides, local to a work
    const std::string& editorial_role() const { return role.empty() ? genre : role; }
    const std::string& display_title() const { return editorial_title.empty() ? title : editorial_title; }
    int body_line = 1;                    // where its text starts, after the header
    std::string id = {}, parent_id = {};  // stable call ID; former parent for an excluded call
    int fragment_end = 0;                 // exclusive source line; zero for a whole text
    std::string source_problem = {};      // unresolved or unsafe editorial anchor
    int composition_line = 0;             // heading location in the composition, for structural calls
};
// The final composition: one Org file made only of calls to the texts, which stay in their own files.
// The Org file projects the calls; use the Studium compiler for publication and privacy filtering. A project may have
// several works made of the same texts (a book and an article): Scriptorium/Estrutura/<slug>.org, the main one being
// manuscrito.org.
inline constexpr std::string_view kMainWork = "manuscrito";
// A generated element placed in a work, among its texts (SCR-003): "elemento:sumario".
inline constexpr std::string_view kElement = "elemento:";
bool element_path(std::string_view path);
// An editorial group has a heading but no source file.
inline constexpr std::string_view kGroup = "grupo:";
bool group_path(std::string_view path);
// Editorial data belongs to one work, not to the historical project roster.
struct Editorial {
    std::string language, abstract, keywords, objective, profile, deadline_id, exemplar;
    int word_goal = 0;                                // zero: no target
    std::map<std::string, std::string> affiliations;  // publication name -> public affiliation(s)
    bool operator==(const Editorial&) const = default;
};
struct Work {
    std::string slug = std::string(kMainWork);          // the name of its file
    std::string title;                                  // of the work; the project's while the file has none
    std::string kind;                                   // livro, artigo, or "" for any text (#+STUDIUM_OBRA)
    std::string citation;                               // effective CSL style
    bool citation_explicit = false;                     // old works inherit the legacy project field
    std::vector<std::pair<int, std::string>> problems;  // invalid direct calls; never silently rewritten
    std::string file;                                   // relative to the project
    bool written = false;                               // the file exists
    bool current = false;                               // the file holds exactly the calls Studium would write now
    int toc_depth = 2;                                  // maximum heading level included in the sumário
    int schema =
        0;  // 0: legacy; 2: identified calls; 3: structural groups; 4: anchored fragments; 5: editorial metadata
    bool legacy = false;               // written by version 0.7 or earlier: a list of links
    std::vector<std::string> authors;  // names from the existing origin roster, in publication order
    bool authors_explicit = false;     // legacy works inherit the project roster
    Editorial editorial;
    std::string composition_bytes;  // snapshot used to detect concurrent editor saves
    std::vector<Section> sections;  // the included ones first, in order; then the others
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
    int line = 0;           // one based; 0 when it is about the whole file
    std::string category;   // "chave ausente", "pendência de fundamentação", "transclusão fixada", ...
    std::string id;         // stable while the finding is the same: what an acceptance names
    bool accepted = false;  // a warning the person accepted, with the reason (SCR-004)
    std::string reason;
};
// SCR-004: under rigor, a pending mark, a note not classified, an old key, a reference without its source, an
// editorial notice, a result not current and a pinned transclusion with a newer version stop the export too.
std::vector<Finding> audit(const Workspace&, const std::string&, const Work&, bool rigor);
// Accepts a warning of the audit, with the reason: kept in Scriptorium/Estrutura/<obra>.aceites.json.
void accept(const Workspace&, const std::string& project, const Work&, const Finding&, const std::string& reason,
            const std::string& author);
struct Material {
    std::string id, type, title, path, insertion;
};
std::vector<Section> composition(const Workspace&, const std::string&);  // work(...).sections
Work work(const Workspace&, const std::string&, std::string_view slug = kMainWork);
std::vector<std::string> work_slugs(const Workspace&, const std::string&);  // the main one first
// The number of each call included in a work, as its tree gives it: "2", "2.1", by path.
std::map<std::string, std::string> call_numbers(const Work&);
// What a level is in a work of a kind: in a book, a thesis or a monograph, capítulo, seção, subseção; in an
// article or a report, seção, subseção; deeper, "nível 4". What a text with no role of its own is at that level.
std::string structural_name(std::string_view kind, int level);
std::string work_address(std::string_view slug);  // "@principal", or "@artigo" for compile() and the reader
std::string work_text(const Work&, std::string_view author, bool cites);  // what the composition file holds
std::vector<Finding> audit(const Workspace&, const std::string&, const Work&);
std::vector<Material> library(const Workspace&, const std::string&);
std::vector<Command> manuscript_commands();
// A text just written, put into a work: right after the call `after` and at its level, or, without it, where its
// form belongs. Writes the composition file and returns its path; the caller records both (scriptorium nova).
std::string compose_new(Context&, std::string_view work, const std::string& path, std::string_view after);
bool manuscript_path(std::string_view path);
// Editorial addresses are separate from physical paths. Only Org CUSTOM_ID anchors are accepted.
struct Fragment {
    std::string id, title, problem;
    int line = 0, body = 0, end = 0;
};
std::string source_path(std::string_view address);
std::string anchor_id(std::string_view address);
bool fragment_address(std::string_view address);
std::vector<Fragment> fragments(std::string_view raw);
Fragment find_fragment(std::string_view raw, std::string_view id);
std::string section_bytes(const Workspace&, const std::string&, const Section&);
std::string overlap_problem(const Work&);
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
// Non-evaluating source map for the writing dictionary. Private subtrees, drawers,
// comments and literal block contents are excluded; public block starts and directives remain.
std::vector<bool> editorial_lines(std::string_view raw);
bool public_note_excerpt(const Workspace&, const std::string& project, const std::string& path, std::string_view);
std::string figure_number(int n);
std::string section_path(std::string_view title, std::string_view id);
// What the texts cite, for the Bibliotheca's choice by citation (BIB-007): every text of the Scriptorium
// (--citadas), one of them (--documento) or the texts of a work (--obra), the work compiled when it takes parts of
// texts. Throws when the document or the work is not there, or the work does not compile.
bib::Citations citations(const Workspace&, const std::string& project, const Arguments&);
std::vector<Command> commands();
}  // namespace studium::scriptorium
