// The origin of a project: who created it and when, the coauthors added later, and what happened to it as a whole
// (creation, adoption by this version, coauthorship, keys, the roles of each person, export, import). Studium only adds
// to it: the original authorship and the date of creation never change. It lives in .studium/origem.json, inside the
// history of versions, so that a change made to it by hand shows against its first recorded version.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/json.hpp"
#include "core/workspace.hpp"

namespace studium::origem {

inline constexpr std::string_view kFile = ".studium/origem.json";

struct Event {
    std::string kind;    // criação, adoção, coautoria, chave, papel, papel retirado, exportação, importação
    std::string when;    // ISO date and time
    std::string who;     // the name configured where it happened
    std::string detail;  // the file, its fingerprint, where it came from
};

struct Coauthor {
    std::string name, when, by;
};

// A key that signed copies of the project, and whose name it signed as. Recorded at the first copy it signs, never
// removed: the keys that vouched for the project stay readable in its history, also after a person changes keys.
// Two places say it. The event "chave" (name, fingerprint and kind) is the record: every version of Studium keeps
// the events as they are. The list "chaves" adds the public key itself, and a Studium older than 0.10.0 that
// rewrites the record leaves the list out; the key then reads from the event alone, without `key`, until a copy
// signed with it puts the key back.
struct KeyRecord {
    std::string name;         // who signed with it, as configured where it signed
    std::string key;          // "ssh-ed25519 AAAA…", without the comment; "" when only the event says it
    std::string fingerprint;  // "SHA256:…"
    std::string kind;         // "Ed25519", "RSA"…
    std::string when, by;
};

struct Origin {
    std::string project;               // the identifier at creation
    std::string title;                 // the title at creation
    std::vector<std::string> authors;  // the original authorship, in order
    std::string created;               // ISO date and time of creation
    std::vector<Coauthor> coauthors;
    std::vector<KeyRecord> keys;
    std::vector<Event> events;
    bool recorded = false;  // read from the file; false: reconstructed from the ficha, not written yet
};

Json to_json(const Origin& o);
Origin from_json(const Json& j);  // throws Error when the record is not one

// The record of the project, or, before it exists, what it would be: the authorship of project.json or the name
// configured here, and the date of creation of project.json.
Origin read(const Workspace& w, const std::string& id);
// Writes the record of a project just created.
// `folder` is where the project is being made, when it is not yet in its place ("": its place).
void begin(const Workspace& w, const Project& p, const std::string& folder = {});
// Writes the record when the project has none yet (an older project): the adoption. Returns true when it wrote.
bool ensure(const Workspace& w, const std::string& id);
// Appends an event, or a coauthor with its event, and keeps project.json saying the same authorship.
void append(const Workspace& w, const std::string& id, Event event);
// Several events in one write: the roles of a person given and taken in one change (core/credito).
void append(const Workspace& w, const std::string& id, std::vector<Event> events);
void add_coauthor(const Workspace& w, const std::string& id, const std::string& name);
// Records that `name` signs with this key. Restored: the record had the event and not the key itself, which an
// older Studium had left out, and the key is back.
enum class Added { Already, New, Restored };
Added add_key(const Workspace& w, const std::string& id, const std::string& name, const std::string& key);
const KeyRecord* key_of(const Origin& o, std::string_view fingerprint);

std::vector<std::string> names(const Origin& o);  // authors, then coauthors
std::string authorship(const Origin& o);          // "Marina Duarte e Joana Lima"; "" without anyone
std::string authorship_of(const Workspace& w, const std::string& id);

// What differs from the first recorded version of the record, in the history: "" when it is intact or when there
// is no history to compare with. Authorship, date of creation and the events already recorded must be the same.
std::string divergence(const Workspace& w, const std::string& id);
// The same, for a project folder that is not in the workspace yet (a copy being imported) and its record.
std::string divergence_at(const std::string& root, const Origin& now);
// The same check between two records: `later` may only add to `first`.
std::string compare(const Origin& first, const Origin& later);

// The recorded versions of the record, in the history: the last one that only added to the first, and the versions
// that took something away and were left out (short id and why).
struct Chain {
    std::optional<Origin> valid;
    std::vector<std::string> ignored;
};
Chain chain_at(const std::string& root);

}  // namespace studium::origem
