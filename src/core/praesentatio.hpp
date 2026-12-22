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

#include "app/commands.hpp"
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
    std::string category;  // "caminho local", "nota privada", "especulação", "anomalia", ...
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
    int warnings() const;
};

Compiled compile(const Workspace& workspace, const std::string& project, const Package& package);
// Several packages at once, reading Bibliotheca, Investigatio and Notae a single time: STU170.
std::vector<Compiled> compile(const Workspace& workspace, const std::string& project,
                              const std::vector<Package>& packages);

// "md", "tex" (report or slides, by the package layout) and "html". A PDF is the "tex" one compiled.
std::string render(const Workspace& workspace, const std::string& project, const Package& package,
                   const Compiled& compiled, std::string_view format);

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

std::vector<Command> commands();

}  // namespace studium::praesentatio
