// The Notae of a project: the notes with their records, types, formats and states, their links both ways, tasks,
// versions and mirrors, and the commands that make and change them (docs/modulos/NOTAE.md).
#pragma once
#include "core/agenda.hpp"
#include "core/bibliotheca.hpp"
#include "core/command.hpp"

namespace studium::notae {
struct Note {
    std::string id, path, title, type, format, reference, tags, page, created, diary;
    std::string problem;  // the record could not be read: why, in a few words; listed, and never written over
    std::string epistemic = "nao-classificada";
    bool legacy = false, missing = false, archived = false;
    long long modified = 0;
    Json data = Json::object();
};
struct Event {
    std::string date, id, title, action;
};
struct Task {
    Entry entry;
    std::vector<std::string> notes;
};
const std::vector<std::pair<std::string, std::string>>& types();
const std::vector<std::pair<std::string, std::string>>& states();
std::string state_label(std::string_view);
std::vector<Note> diary_decisions(const Workspace&, const std::string&, const Note&);
std::vector<Note> index_members(const Workspace&, const std::string&, const Note&);
std::string mirror_notice(const Workspace&, const std::string&);
const std::vector<std::pair<std::string, std::string>>& formats();
std::string type_label(std::string_view);
std::string format_label(std::string_view);
std::vector<Note> list(const Workspace&, const std::string&);
// The records that could not be read, each with the reason (Note::problem): never part of list().
std::vector<Note> unreadable(const Workspace& w, const std::string& project);
Note get(const Workspace&, const std::string&, std::string_view);
std::vector<std::string> links(const Note&);
std::vector<Note> backlinks(const Workspace&, const std::string&, std::string_view);
// The relations a person wrote between two notes (NOT-003), seen from one of them: `incoming` when the other one
// wrote it, and then `label` is the reverse reading ("fundamentada por"). `project` is the other note's.
struct Relation {
    std::string kind, label, other, title, project, author, reason, date, anchor;
    bool incoming = false;
};
std::vector<Relation> relations(const Workspace&, const std::string& project, const Note&);
// A kind of the person's own reads as they wrote it (`written`), and the other way with "(recebida)".
std::string relation_label(std::string_view kind, bool incoming, std::string_view written = {});
// Every link of a note, out of it and into it (NOT-001), with the state of the other side. `open` says where it
// leads: "nota:<id>", "arquivo:<caminho>", "referencia:<chave>", "dia:<aaaa-mm-dd>", or "" for nowhere. Other
// projects only when `other_projects`; the Diarium never.
struct Link {
    std::string way, kind, title, project, target, state, open;
    bool broken = false;
};
// What the modules above the Notae know of the notes, and the notes cannot ask them (ARCHITECTURE, Camadas): the
// texts of the Scriptorium promoted from a note, and the links into the notes from the hypotheses of the
// Investigatio and from the cards of the Memoria. core/conhecimento gathers it; the table and the audit of the links
// take it as it comes.
struct Outside {
    std::map<std::string, std::string> promoted;  // a text, by its path in the project → the note it came from
    struct Into {
        std::string note, file;  // the note by its id, or else by its file in the project
        std::string kind, title, target, state;
    };
    std::vector<Into> into;  // in the order they are shown, after the notes' own
};
std::vector<Link> link_table(const Workspace&, const std::string& project, const Note&, const Outside&,
                             bool other_projects = false);
Result links(Context&, const Arguments&, const Outside&);       // notae vinculos
Result link_audit(Context&, const Arguments&, const Outside&);  // notae vinculos confere
// The notes anchored to a version of a source that is no longer that version (BIB-006): what the audit of the
// Bibliotheca, its check of the sources, the links of a note and the review queue say.
std::vector<bib::BrokenAnchor> broken_anchors(const Workspace&, const std::string& project);
// referencia nota and referencia ensaio: a note of a reference, made in its folder, Notae/Referencias/<chave>.
Result linked_note(Context&, const Arguments&, bool essay);
std::vector<Task> tasks(const Workspace&, const std::string&, std::string_view id = {});
std::vector<Event> history(const Workspace&, const std::string&, std::string_view id = {});
bool matches(const Note&, const Arguments&);
Arguments parse_filter(std::string_view);
std::string marker(std::string_view id);
// A version of the note as it is now, for a pin of the Scriptorium (SCR-005): the last one preserved when its text
// is the same, or a new one. Its id ("v0003"), and the files written, for the history (none when it existed).
std::pair<std::string, std::vector<std::string>> version_for_pin(const Workspace&, const std::string& project,
                                                                 const std::string& id, const std::string& label);
std::vector<std::string> agenda_event(const std::string& root, const Entry& e, std::string action);
std::vector<std::string> note_edited(const std::string& root, const std::string& path);
// The text as it may leave the project: without private regions, comments, property drawers, internal keywords,
// heading tags and links to notes. Used by the export of Notae and by Praesentatio. Throws on an unclosed region.
std::string publishable(std::string_view raw, std::string_view format);  // format: org, markdown, latex
std::vector<Command> commands();
}  // namespace studium::notae
