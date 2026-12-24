// Diarium: personal writing, outside the projects. One Org file per entry, in a folder for each year:
//   Diarium/2026/2026-12-22.org          the page of the day
//   Diarium/2026/2026-12-22-titulo.org   another entry of the same day: a poem, an essay
//   Diarium/Agenda/agenda.org            notes for a date: the personal agenda holds only these and the entries
// An entry calls references and notes of any project by plain Org (#+BIBLIOGRAPHY lines, [cite:@key] and
// file links), so Emacs reads it as it is. Nothing of the Diarium enters a project, its history or its exports.
#pragma once
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "core/agenda.hpp"
#include "core/genres.hpp"

namespace studium::diarium {

inline constexpr std::string_view kFolder = "Diarium";
inline constexpr std::string_view kRetired = "Diarium/Retiradas";

struct Entry {
    std::string path;  // relative to the workspace: "Diarium/2026/2026-12-22.org"
    Date date;
    std::string title;  // #+TITLE, or the date written out
    std::string genre = "diario";
    std::vector<std::string> tags;  // of #+FILETAGS, as written
    long words = 0;
    int citations = 0;  // [cite:…] groups
    int links = 0;      // links into the projects
    long long modified = 0;
    bool day_page = false;  // the file named by the date alone
};

std::string folder(const Workspace& w);  // absolute path of Diarium/
// A date typed for the diary. A day and a month alone ("21/03", "21 mar") are the latest past one: a diary
// looks back. Everything else as Date::parse reads it ("ontem", "sexta", "22/03/2027").
std::optional<Date> day(std::string_view typed, Date today);
std::string day_title(Date day);         // "Terça-feira, 22 de dezembro de 2026"
bool entry_path(std::string_view path);  // "Diarium/AAAA/AAAA-MM-DD[-nome].org"

std::vector<Entry> entries(const Workspace& w);  // the newest first
// By path ("Diarium/2026/x.org", "2026/x.org", "x.org") or by date (the page of the day, else the first entry).
std::optional<Entry> find(const Workspace& w, std::string_view what);

struct Created {
    std::string path;
    bool existed = false;
};
// Without a title, the page of the day: created once, then opened. With a title, a new entry of that day.
Created create(const Workspace& w, Date day, std::string_view title, const genres::Genre& genre,
               std::string_view tags = {});

// What every project offers to an entry: its references and its notes.
struct Material {
    std::string id;       // "tcc/@lamport1978", "tcc/nota/n-2026-001"
    std::string project;  // the project id
    std::string kind;     // referência, citação, or the type of the note
    std::string form;     // what it is, for a column: artigo, livro, tese; citação; the type of the note
    std::string title, detail;
    std::string target;  // relative to the workspace: the .bib file, or the note
    std::string key;     // citation key of a reference or a quotation
    std::string page;
    bool quotation = false;  // a note of type citacao: its text comes into the entry
};
std::vector<Material> materials(const Workspace& w);
std::optional<Material> material(const Workspace& w, std::string_view id);

// The text an entry receives for a material, and the line its header needs ("" when none).
struct Insertion {
    std::string text, bibliography;
};
Insertion insertion(const Workspace& w, const Material& m, std::string_view entry);
// Into the saved file, at a line (0: the end); the bibliography line goes after the header when missing.
void insert(const Workspace& w, std::string_view entry, const Material& m, int line = 0);

// Adds to the header the bibliography of each project whose keys the entry cites and the header lacks.
// Returns the lines added.
int complete(const Workspace& w, std::string_view entry);

// Citations of an entry, read in the bibliographies its header names: "(LAMPORT, 1978, p. 3)". A key that none
// of them has is looked for in every project, so that the reading is right, and counted: the header still lacks
// the line Emacs needs.
class Citations {
public:
    Citations(const Workspace& w, std::string_view entry);
    std::string operator()(std::string_view group) const;  // the inside of [cite:…]
    size_t borrowed() const { return borrowed_.size(); }   // keys found outside the bibliographies of the header

private:
    const Workspace& workspace_;
    std::map<std::string, Reference> references_;
    mutable std::map<std::string, Reference> everywhere_;
    mutable bool scanned_ = false;
    mutable std::set<std::string> borrowed_;
};

// The notes of the personal agenda, from every Org file of the Diarium.
Agenda agenda(const Workspace& w);

// Searching the diary: words of the title or of the text, all of them, accents and case ignored; and fields, as in
// the Notae: "lamport tempo; etiqueta=leitura; formato=ensaio; ano=2027; de=01/03; ate=31/03".
struct Filter {
    std::string typed;
    std::vector<std::string> words;  // folded
    std::string tag, genre;
    std::string collection;  // colecao=poemas: the entries of a collection (0.18.0)
    int year = 0;
    std::optional<Date> from, to;
    bool empty() const {
        return words.empty() && tag.empty() && genre.empty() && collection.empty() && !year && !from && !to;
    }
};
Filter parse_filter(std::string_view typed, Date today);  // throws Error on a field it does not know
struct Hit {
    Entry entry;
    std::string line;  // the first line of the text where the first word appears; "" for fields alone
};
std::vector<Hit> search(const Workspace& w, const Filter& f);

// Parts of an entry that can be taken to a project: the whole text, then each section (a heading and what is
// under it). Lines are 1-based, inclusive.
struct Part {
    std::string title;
    int from = 0, to = 0;
};
std::vector<Part> parts(const std::string& content, const std::string& title);
// The notes made from an entry ("tcc/relogio-logico"), as #+STUDIUM_LEVADO lines of its header say.
std::vector<std::string> taken(const std::string& content);

// The titles of the collections that hold an entry (DIA-003), in Diarium/Colecoes.
std::vector<std::string> collections_of(const Workspace& w, std::string_view entry);
// The entries of a collection, by its identifier; throws Error when there is none.
std::vector<std::string> collection_members(const Workspace& w, std::string_view id);
// The relations of an entry (DIA-002), both ways: "para"/"de", the other entry, and what the relation is.
struct Relation {
    std::string way, entry, how;
};
std::vector<Relation> relations(const Workspace& w, std::string_view entry);
// The first and the last day of the week, the month or the year of a day (DIA-001); throws on another word.
std::pair<Date, Date> period(std::string_view kind, Date day);

std::vector<Command> commands();
std::vector<Command> personal_commands();  // reviews, index, relations, collections, export, backup (0.18.0)

}  // namespace studium::diarium
