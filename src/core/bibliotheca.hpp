// The Bibliotheca of a project: the records of the references in BibTeX, their fields and types, the sources and
// readings of each, the import and export, the curation and the audit (docs/modulos/BIBLIOTHECA.md). What its files
// share among themselves is in core/bibliotheca_interno.hpp.
#pragma once
#include <map>
#include <set>
#include "core/command.hpp"

namespace studium::bib {
struct Field {
    const char* name;
    const char* label;
    const char* section;
};
const std::vector<Field>& fields();
const std::vector<std::pair<std::string, std::string>>& types();
struct Record {
    std::string key;
    Json data = Json::object();
    bool legacy = false;
    std::string last_consulted;
    int consultations = 0;
    bool missing = false;  // derived, never deletes the catalogue record
    std::string problem;   // why registro.json could not be read; "" when it was. Such a record is shown, never written
    std::string get(std::string_view field) const { return data.str(field); }
    bool retired() const { return data.flag("retired"); }
    std::string reading() const { return data.str("reading", "nao-informado"); }
};
std::vector<Record> list(const Workspace&, const std::string& project);
Record get(const Workspace&, const std::string& project, const std::string& key);
std::string bibtex_entry(const Record&, bool biblatex = false);  // one entry, as Bibliotheca/referencias.bib has it
std::string directory(const std::string& key);
std::string timeline(const std::string& key);
std::vector<std::string> note_created(const std::string& root, const std::string& path, const std::string& title);
std::vector<std::string> note_edited(const std::string& root, const std::string& path);
void record_access(Context&, const std::string& key, const std::string& file);
Arguments parse_filter(std::string_view expression);
bool matches(const Record&, const Arguments&);
const std::vector<std::pair<std::string, std::string>>& reading_states();
std::string reading_label(const Record&);
// The editorial situation of a record (BIB-008), as written in its "editorial": "retratação".
std::string editorial_label(std::string_view situation);
const Json* current_open_access(const Record&);
struct AuditIssue {
    std::string key, category, detail, document;
    bool has_reference = false;
};
struct Audit {
    std::vector<AuditIssue> issues;
    int documents = 0;
    int citations = 0;
    bool complete = true;
};
// A note anchored to a version of a source that is no longer that version. The Notae find them
// (notae::broken_anchors); the audit and the check of the sources show them beside their own findings.
struct BrokenAnchor {
    std::string note, reference, file, why;
};
Audit audit(const Workspace&, const std::string& project, const std::vector<BrokenAnchor>& anchors);
// What the texts of the Scriptorium cite, and what was counted ("12 chaves citadas em 3 documentos"): the options
// --citadas, --documento and --obra choose by it. The Bibliotheca does not know how a work is made; whoever calls
// it says how to find the citations (core/conhecimento, by the Scriptorium), and is asked only when one of those
// options is given.
struct Citations {
    std::set<std::string> keys;
    std::vector<std::string> notes;
};
using Citing = std::function<Citations(const Arguments&)>;
// The Bibliotheca's part of three commands that core/conhecimento declares: referencia auditoria, with the audit
// already made; referencia exporta; referencia fontes confere, with the anchors of the notes.
Result audit_report(Context&, const Arguments&, const Audit&, const Citing&);
Result export_references(Context&, const Arguments&, const Citing&);
Result check_sources(Context&, const Arguments&, const std::vector<BrokenAnchor>& anchors);
// referencias.bib as the records make it (the person's own lines kept), and whether the file on disk is that;
// both throw when a record cannot be read. regenerate writes it, when it differs, and records the version;
// returns the path written, or "".
std::string expected_bibliography(const Workspace&, const std::string& project);
bool bibliography_current(const Workspace&, const std::string& project);
std::string regenerate_bibliography(Context& c);
// Every version of the sources of a record, checked against the SHA-256 it keeps (BIB-006): "íntegra",
// "ausente", "alterada", "ilegível". Nothing is ever updated from what is found.
struct SourceState {
    std::string file, sha256, added, kind, url, original;
    std::string state;
    bool current = false;
};
std::vector<SourceState> source_states(const Workspace&, const std::string& project, const Record&);
// The same for many records, with one cache of the sums: what the audit and the curation use.
std::map<std::string, std::vector<SourceState>> all_source_states(const Workspace&, const std::string& project,
                                                                  const std::vector<Record>&, bool fresh = false);
std::string source_sentence(const SourceState&);  // "Fonte 0002.pdf alterada desde a incorporação: ..."
// Where each field came from and what the person did with it (BIB-003): "manual", "declarado", "extraído, a
// conferir", "conferido", or "divergente", with the other value in `other`.
struct FieldOrigin {
    std::string field, label, value, origin, state, other;  // origin and other as the shell writes them
    std::string source, when;                               // the same in parts, for the screen: when is ISO
    std::string other_value, other_source, other_when;
};
std::vector<FieldOrigin> field_origins(const Record&);
// " em 01/03/2027 (Revista)": the date and the source of an editorial notice, as a sentence says them; "" for none.
std::string editorial_when(const Json& editorial, bool with_source = true);
std::vector<Command> commands();
std::vector<std::pair<std::string, std::string>> styles();
std::vector<std::pair<std::string, std::string>> installed_styles(const std::string& root);
}  // namespace studium::bib
