#pragma once
#include "app/commands.hpp"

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
Audit audit(const Workspace&, const std::string& project);
// referencias.bib as the records make it (the person's own lines kept), and whether the file on disk is that;
// both throw when a record cannot be read. regenerate writes it, when it differs, and records the version;
// returns the path written, or "".
std::string expected_bibliography(const Workspace&, const std::string& project);
bool bibliography_current(const Workspace&, const std::string& project);
std::string regenerate_bibliography(Context& c);
std::vector<Command> commands();
std::vector<std::pair<std::string, std::string>> styles();
std::vector<std::pair<std::string, std::string>> installed_styles(const std::string& root);
}  // namespace studium::bib
