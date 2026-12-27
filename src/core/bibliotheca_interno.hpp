// What the parts of the Bibliotheca share among themselves: the metadata from outside, in
// bibliotheca_metadados.cpp, the normal form of identifiers and the records, in bibliotheca.cpp, the imports and the
// exports, in bibliotheca_importacao.cpp and bibliotheca_exportacao.cpp. Not a public interface:
// core/bibliotheca.hpp is.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files.hpp"
#include "base/json.hpp"
#include "core/bibliotheca.hpp"

namespace studium::bib {

// Identifiers in the form they are compared in: ISBN-13 with its check digit, DOI and arXiv without their prefixes.
std::string compact_isbn(std::string value);
std::string canonical_isbn(std::string value);  // "" when the check digit does not match
std::string lower_id(std::string key, std::string value);

// What a provider answered, already in the fields of a record.
struct Lookup {
    Json data;
    std::string provider;
};
std::string normalize_doi(std::string doi);  // throws when it is not a DOI
std::string pmid_id(std::string value);
std::string encode_url(const std::string& s);
// One request with curl, with the limits of time and size of a lookup, and what came back.
struct Answer {
    std::string body, err;
    long code = 0;  // HTTP status; 200 when the program said nothing else and ended well
    int exit = 0;   // curl's exit code
};
Answer ask(const std::string& url, const std::string& accept, bool follow);
// Why a request failed, in a few words naming the service: not found (404), too many requests (429), another
// status, no answer in time, no network, TLS; "" when it did not.
std::string failure(const Answer& a, const std::string& service);
// curl, with the limits of time and size of a lookup; throws with the service's name and the reason.
Json fetch_json(const std::string& url, const std::string& service);
Lookup lookup(std::string doi);                                     // Crossref, then DataCite
Lookup lookup_identifier(std::string kind, const std::string& id);  // doi, pmid, isbn or arxiv
Json from_csl(const Json& j);                                       // CSL JSON to the fields of a record
std::string val(const Json& j, std::string_view k);
// Fills the empty fields of `rec` (or all of them, with `replace`) and records where each came from, with the value
// as it came and the identifier asked (BIB-003); returns how many. A field that already holds another value is left
// as it is, and the other value is kept beside it as a divergence, named in `divergent`.
int merge_metadata(Record& rec, const Json& data, const std::string& provider, bool replace = false,
                   const std::string& identifier = {}, std::vector<std::string>* divergent = nullptr);

// --- What bibliotheca.cpp shares with the other parts of the Bibliotheca ---
namespace detail {

inline constexpr uintmax_t limit = 64 * 1024 * 1024;  // a source
inline constexpr const char* catalog = "Bibliotheca/Referencias";
inline constexpr const char* bibliography = "Bibliotheca/referencias.bib";
inline constexpr const char* begin_marker = "% BEGIN STUDIUM BIBLIOTHECA\n";
inline constexpr const char* end_marker = "% END STUDIUM BIBLIOTHECA\n";
inline constexpr uintmax_t kRecordLimit = 16 * 1024 * 1024;  // a registro.json or a historico.org

std::string root(Context& c);  // the project's folder; throws without a project
std::string path(const std::string& r, const std::string& rel);
std::string meta(const std::string& key);  // Bibliotheca/Referencias/<key>/registro.json
std::string safe_key(std::string key);
std::string unreadable(const Record& rec);
void validate(Record& rec);
void duplicates_in(const std::vector<Record>& records, const Record& rec, bool allow);
void append_event(const std::string& r, const std::string& key, std::string what);
std::string local(const std::string& typed);  // a path typed by the person, absolute
// The record, its line in the timeline and referencias.bib, in one transaction, and a version.
void save(Context& c, const Record& rec, std::string event, std::vector<std::string> extra = {});
Record managed(Context& c, const Arguments& a);  // the record of a.word(0), refused when legacy
Result result(Context& c, const Record& r, std::string msg);
std::string bibtex(const Record& rec, bool latex);
Json csl(const Record& r);
std::string ris(const Record& r);
std::string column(std::string_view label);  // the CSV column of a field label
std::string style_id(std::string name);
std::string reading_code(std::string state);
std::vector<std::string> tags(const std::string& value);  // the tags of a field, each once
void duplicates(const Workspace& w, const std::string& project, const Record& rec, bool allow);
// What an import read from outside the project, as it was read; with --mover, the file leaves its folder.
void remember_brought(const std::string& from, const files::Loaded& read);
std::string move_away(const Arguments& a, const std::string& typed);
// A source given by file or URL, copied into the record's folder; returns what to say about it.
std::string source(Context& c, Record& rec, const std::string& file, const std::string& url);

// The commands, by the file that holds them: bibliotheca_importacao.cpp and bibliotheca_exportacao.cpp.
Result preview_identifier(Context& c, const Arguments& a);
Result preview_doi(Context& c, const Arguments& a);
Result import_doi(Context& c, const Arguments& a);
Result import_identifier(Context& c, const Arguments& a);
Result complete_doi(Context& c, const Arguments& a);
Result lookup_open_access(Context& c, const Arguments& a);
Result open_access_location(Context& c, const Arguments& a);
Result import_pdf(Context& c, const Arguments& a);
Result extract_pdf(Context& c, const Arguments& a);
Result import_file(Context& c, const Arguments& a);
Result style_list(Context& c, const Arguments& a);
Result style_install(Context& c, const Arguments& a);
Result export_records(Context& c, const Arguments& a);
// Pairs of records that look like one work, by identifier, by a source's SHA-256, or by title, authorship and
// year; records merged into another are left out (BIB-002).
struct DuplicatePair {
    std::string first, second, reason;
};
std::vector<DuplicatePair> duplicate_pairs(const std::vector<Record>& records);
std::string timeline_with(const files::Loaded& before, const std::string& key, std::string_view what);
std::string legacy_part(std::string content);
std::string bibliography_text(std::string content, const std::vector<Record>& records);

// A web page as it came, with what a browser would fetch to show it (BIB-005): `local` is a copy that points to the
// resources brought, under a policy that lets the browser fetch nothing else; scripts are never brought.
struct Captured {
    std::string bytes, type, final_url, extension, local;
    struct Resource {
        std::string url, file, sha256, type, bytes;  // file: its name in the folder of the copy
    };
    std::vector<Resource> resources;
    std::vector<std::pair<std::string, std::string>> missing;  // URL, why it was not brought
    bool partial = false;
};
Captured capture_page(const std::string& url);

}  // namespace detail

// --- Sources checked against their SHA-256 (BIB-006), in bibliotheca_fontes.cpp: see bibliotheca.hpp ---
std::vector<Command> source_commands();

// --- Lookups kept for a while (BIB-010), in bibliotheca_cache.cpp ---
namespace cache {
struct Hit {
    Lookup found;
    std::string at;     // when it was asked
    long long age = 0;  // days
    bool expired = false;
};
// What an earlier lookup of this identifier found, if kept: for any age, `expired` says if it is past its days.
std::optional<Hit> get(std::string_view kind, std::string_view id, int days);
void put(std::string_view kind, std::string_view id, const Lookup& found);
int days_for(const Workspace& w,
             std::string_view kind);  // the configured validity: cache_metadados, cache_acesso_aberto
}  // namespace cache
// The lookup that the commands use: a valid kept answer first; the network when there is none, or with `refresh`;
// a kept answer past its days only when the network fails, and then with its age. `note` says which happened.
Lookup lookup_kept(const Workspace& w, const std::string& kind, const std::string& id, bool refresh, bool offline,
                   std::string* note);
std::vector<Command> cache_commands();

// --- Curation (BIB-002, 003, 007, 008, 009), in bibliotheca_curadoria.cpp, and the matrix (BIB-001) ---
std::string label_of_state(std::string_view editorial);  // "retratação"
// What an export takes: by keys, tag, the filters of the catalogue, the citations of the texts (all, one
// document or one work); with what was left out, and why, in `notes`.
struct Selection {
    std::vector<Record> records;
    std::vector<std::string> notes;
};
Selection selection(Context& c, const Arguments& a);
// The fields of the records that a format does not keep: "Série (2)".
std::vector<std::string> losses(const std::vector<Record>& records, std::string_view format);
std::vector<Command> curation_commands();
std::vector<Command> matrix_commands();

}  // namespace studium::bib
