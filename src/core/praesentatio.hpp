// Praesentatio: scientific communication. A package is what leaves the project for someone else to read:
// a progress report for the supervisor, the material of a meeting, a technical report, a portfolio.
//
//   Praesentatio/<pacote>.org    the outline ("pauta"), Org text the person writes; its heading tagged
//                                :praesentatio: carries the expected date, so the agenda shows it
//   Praesentatio/<pacote>.json   the manifest: destination, format, stage, the items chosen one by one
//   Praesentatio/publicados/<AAAA-MM-DD>-<pacote>/   each publication, frozen: read-only files and a manifest
//
// Nothing is exported by folder. Only what the outline writes and the items it includes with "#+INCLUIR:" are
// published, after an audit that blocks local paths, private notes, speculation, anomalies and missing sources.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/command.hpp"
#include "base/date.hpp"

namespace studium::praesentatio {

enum class Stage { Private, Review, Published };
std::string_view stage_label(Stage stage);  // privado, revisão, publicado
std::string_view stage_key(Stage stage);    // privado, revisao, publicado

struct Choice {
    std::string_view key, label;
};
const std::vector<Choice>& destinations();  // orientador, reuniao, relatorio, portfolio
const std::vector<Choice>& layouts();       // markdown, latex-relatorio, slides-beamer, html-estatico
std::string choice_label(const std::vector<Choice>& choices, std::string_view key);

enum class ItemKind { Hypothesis, Objective, Figure, Table, Excerpt, Reference, Note };
std::string_view item_label(ItemKind kind);  // hipótese, objetivo, figura, tabela, trecho, referência, nota
std::string_view item_key(ItemKind kind);    // hipotese, objetivo, figura, tabela, trecho, referencia, nota

struct Item {
    ItemKind kind = ItemKind::Excerpt;
    std::string target;   // "Investigatio/hipoteses.org::H01", "@davis2007", "Scriptorium/x.org::Método"
    std::string caption;  // figures and tables: the caption; empty uses the name of the file
    std::string added;    // ISO date
};

struct Publication {
    std::string date, folder, format, file;
};

struct Package {
    std::string slug;  // the file name, without extension
    std::string path;  // Praesentatio/<slug>.org
    std::string title;
    std::string destination = "orientador";
    std::string layout = "markdown";
    bool anonymous = false;  // for blind review: every preview without authorship (PRE-002)
    std::string recipient;   // a recipient profile (PRE-001): what kinds of item it takes, and how much of each
    Stage stage = Stage::Private;
    std::optional<Date> due;  // the outline's heading tagged :praesentatio:
    bool due_done = false;
    std::vector<Item> items;
    std::vector<Publication> publications;
    long long modified = 0;
    std::string problem;  // why the manifest could not be read; nothing is written over it
};

inline constexpr std::string_view kFolder = "Praesentatio";
inline constexpr std::string_view kPublished = "Praesentatio/publicados";

std::vector<Package> list(const std::string& project_root);           // the most recently changed first
Package get(const std::string& project_root, std::string_view name);  // slug, unique prefix or title

// What can be chosen: objectives and hypotheses, figures and tables of executed experiments, texts and sections
// of Scriptorium, references of Bibliotheca. Never a folder.
struct Candidate {
    ItemKind kind;
    std::string target, title, source;
};
std::vector<Candidate> candidates(const Workspace& workspace, const std::string& project);

// ---- Compilation and audit
struct Finding {
    bool critical = false;
    bool decision = false;  // not critical, but nothing goes out until the person decides (PRE-003)
    std::string category;   // "caminho local", "nota privada", "especulação", "anomalia", ...
    std::string detail;
    std::string path;  // file of the project where it is, when there is one
    int line = 0;      // one based; 0 when unknown
};

struct Node {
    enum Kind { Heading, Paragraph, Item, Code, Quote, Table, Figure, References };
    Kind kind = Paragraph;
    int level = 0;                               // heading level; list depth
    bool ordered = false;                        // numbered list item
    std::string text;                            // inline Org: headings, paragraphs, list items, captions
    std::vector<std::string> lines;              // code and quotations
    std::vector<std::vector<std::string>> rows;  // tables, the first row is the header
    std::string asset;                           // figures: name inside the publication, "figuras/exp01-desvio.svg"
    std::string origin;                          // project file the node comes from
};

struct Asset {
    std::string source;  // project path
    std::string name;    // path inside the publication
};

struct Compiled {
    std::string title;
    std::vector<Node> nodes;
    std::vector<std::string> references;  // keys: the authorized ones, then the ones cited, in order of appearance
    std::vector<Asset> assets;
    std::vector<Finding> findings;  // critical first
    int critical() const;
    int decisions() const;  // findings that wait for a decision of the person
    int warnings() const;
};

Compiled compile(const Workspace& workspace, const std::string& project, const Package& package);
// Several packages at once, reading Bibliotheca, Investigatio and Notae a single time: STU170.
std::vector<Compiled> compile(const Workspace& workspace, const std::string& project,
                              const std::vector<Package>& packages);

// "md", "tex" (report or slides, by the package layout) and "html". A PDF is the "tex" one compiled. Anonymous
// (PRE-002): no authorship in the header nor in the fields of the PDF.
std::string render(const Workspace& workspace, const std::string& project, const Package& package,
                   const Compiled& compiled, std::string_view format, bool anonymous = false);

// Recipient profiles (PRE-001): who a package is for, the kinds of item that person receives, the format and how much
// of each text. A convenience: the items are still chosen one by one, and a profile never adds one by itself.
// Built in (templates/destinatarios/) and the person's own, in Templates/Destinatarios/<id>.json.
struct Recipient {
    std::string id, name, destination, layout, model, detail = "completo", note;
    std::vector<std::string> kinds;  // item keys: hipotese, objetivo, figura, tabela, trecho, referencia, nota
    bool anonymous = false;
    std::string file;  // the person's, or "" when built in
};
std::vector<Recipient> recipients(const Workspace& workspace);
// Throws when there is none, and when the person's file of that name cannot be used: the built-in one never takes
// its place in silence.
Recipient recipient(const Workspace& workspace, std::string_view id);
// What keeps a recipient profile from being used, by its strict form: a key it does not know, a value of the wrong
// kind, a destination, a format, a detail or a kind of item that does not exist. Empty when it can be used.
std::vector<std::string> recipient_problems(const Json& profile);
// The person's files in Templates/Destinatarios that cannot be used, each with its first problem.
struct RefusedRecipient {
    std::string file, id, problem;
};
std::vector<RefusedRecipient> refused_recipients(const Workspace& workspace);

// For blind review (PRE-002): the figures take neutral names, figuras/figura-1.png, and the text follows them.
Compiled anonymized(Compiled compiled);

// What may identify the authorship in the files of an anonymous edition (PRE-002), category "identificador": in
// text, a warning to look at, with the line; inside a file the Studium cannot clean, critical.
std::vector<Finding> identifiers(const Workspace& workspace, const std::string& project, const Compiled& anonymized,
                                 const std::vector<std::pair<std::string, std::string>>& files);
// The same, for the audit (STU175): the text in Markdown and the figures as cleaned, made in memory.
std::vector<Finding> identifiers(const Workspace& workspace, const std::string& project, const Package& package,
                                 const Compiled& compiled);

// The nodes as reading text, for STU175: markup dropped, citations written out, one References node per entry.
std::vector<Node> readable(const Workspace& workspace, const std::string& project, const Compiled& compiled);

// Models of an outline: the sections an institution asks for. Built in (templates/praesentatio/) and the
// person's own, in ~/Studium/Templates/Praesentatio/<nome>.org, which replace a built-in one of the same name.
struct Model {
    std::string slug, name, institution, destination, layout;
    std::string file;  // relative to the workspace, or "" when built in
    std::string text;
};
std::vector<Model> models(const Workspace& workspace);
// The model whose institution is the project's, if one is: STU171 starts from it.
std::string model_for(const std::vector<Model>& models, std::string_view institution);

// How citations and references will be written: "ABNT, pelo estilo CSL do projeto", or the internal form and why.
std::string citation_style(const Workspace& workspace, const std::string& project);

// "2 críticos, 1 aviso"; empty when the audit is clean.
std::string findings_count(const Compiled& compiled);

// The preview of a package, prepared and not yet published (PRE-004): "" when there is none, else its format.
std::string preview_format(const std::string& project_root, std::string_view slug);

std::vector<Command> commands();

}  // namespace studium::praesentatio
