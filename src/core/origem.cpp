#include "core/origem.hpp"

#include <algorithm>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/assinatura.hpp"
#include "core/catalog.hpp"
#include "core/history.hpp"

namespace studium::origem {

namespace {

std::string file_of(const Workspace& w, const std::string& id) {
    return files::safe(w.project_path(id), std::string(kFile));
}

void write_in(const std::string& root, const Origin& o) {
    files::make_directories(files::safe(root, ".studium"));
    // Read-only for people: an editor warns before anyone types into it. Studium replaces it whole.
    files::write_atomic(files::safe(root, std::string(kFile)), to_json(o).dump() + "\n", 0400);
}

void write(const Workspace& w, const std::string& id, const Origin& o) { write_in(w.project_path(id), o); }

// project.json says the same authorship as the record, for readers that know only the ficha.
void mirror(const Workspace& w, const std::string& id, const Origin& o) {
    Project p = w.project(id);
    const std::vector<std::string> all = names(o);
    if (p.authors == all) return;
    p.authors = all;
    w.save(p);
}

std::string text_of(const Json& j, std::string_view key) {
    const Json* v = j.find(key);
    if (!v) return {};
    if (v->kind() != Json::Kind::String) throw Error("Origem do projeto ilegível: " + std::string(key) + ".");
    return v->text();
}

// "Marina Duarte assina com a chave SHA256:… (Ed25519)": the event says the key in words a person reads, and in a
// form read back here.
constexpr std::string_view kSigns = " assina com a chave ";

std::string key_detail(const KeyRecord& k) {
    return k.name + std::string(kSigns) + k.fingerprint + (k.kind.empty() ? "" : " (" + k.kind + ")");
}

std::optional<KeyRecord> key_of_event(const Event& e) {
    if (e.kind != "chave") return std::nullopt;
    const size_t at = e.detail.rfind(kSigns);
    if (at == std::string::npos || at == 0) return std::nullopt;
    KeyRecord k;
    k.name = e.detail.substr(0, at);
    std::string rest = e.detail.substr(at + kSigns.size());
    const size_t space = rest.find(' ');
    k.fingerprint = rest.substr(0, space);
    if (!text::starts_with(k.fingerprint, "SHA256:") || k.fingerprint.size() < 8) return std::nullopt;
    if (space != std::string::npos) {
        rest = rest.substr(space + 1);
        if (rest.size() < 3 || rest.front() != '(' || rest.back() != ')') return std::nullopt;
        k.kind = rest.substr(1, rest.size() - 2);
    }
    k.when = e.when;
    k.by = e.who;
    return k;
}

}  // namespace

Json to_json(const Origin& o) {
    Json j = Json::object();
    j.set("formato", 1).set("projeto", o.project).set("titulo", o.title);
    Json authors = Json::array();
    for (const std::string& a : o.authors) authors.push(a);
    j.set("autoria", std::move(authors)).set("criacao", o.created);
    Json coauthors = Json::array();
    for (const Coauthor& c : o.coauthors)
        coauthors.push(Json::object().set("nome", c.name).set("data", c.when).set("por", c.by));
    j.set("coautoria", std::move(coauthors));
    // Only the keys themselves: one that only its event says (left out by an older Studium) stays in the event.
    // Absent in the records of 0.9.0, which had no keys.
    if (std::any_of(o.keys.begin(), o.keys.end(), [](const KeyRecord& k) { return !k.key.empty(); })) {
        Json keys = Json::array();
        for (const KeyRecord& k : o.keys)
            if (!k.key.empty())
                keys.push(Json::object()
                              .set("nome", k.name)
                              .set("chave", k.key)
                              .set("impressao", k.fingerprint)
                              .set("data", k.when)
                              .set("por", k.by));
        j.set("chaves", std::move(keys));
    }
    Json events = Json::array();
    for (const Event& e : o.events)
        events.push(Json::object().set("tipo", e.kind).set("data", e.when).set("por", e.who).set("detalhe", e.detail));
    j.set("eventos", std::move(events));
    return j;
}

Origin from_json(const Json& j) {
    if (!j.is_object() || j.num("formato") != 1) throw Error("Origem do projeto em formato desconhecido.");
    Origin o;
    o.project = text_of(j, "projeto");
    o.title = text_of(j, "titulo");
    o.created = text_of(j, "criacao");
    if (const Json* a = j.find("autoria"); a && a->kind() == Json::Kind::Array)
        for (const Json& name : a->items()) {
            if (name.kind() != Json::Kind::String) throw Error("Origem do projeto: autoria ilegível.");
            o.authors.push_back(name.text());
        }
    if (const Json* c = j.find("coautoria"); c && c->kind() == Json::Kind::Array)
        for (const Json& item : c->items())
            o.coauthors.push_back({text_of(item, "nome"), text_of(item, "data"), text_of(item, "por")});
    std::vector<KeyRecord> listed;
    if (const Json* k = j.find("chaves"); k && k->kind() == Json::Kind::Array)
        for (const Json& item : k->items()) {
            KeyRecord r{text_of(item, "nome"), text_of(item, "chave"), text_of(item, "impressao"), {},
                        text_of(item, "data"), text_of(item, "por")};
            const auto pub = assinatura::parse_public(r.key);
            if (!pub || pub->line() != r.key || pub->fingerprint() != r.fingerprint)
                throw Error("Origem do projeto: chave ilegível.");
            r.kind = pub->kind();
            listed.push_back(std::move(r));
        }
    if (const Json* e = j.find("eventos"); e && e->kind() == Json::Kind::Array)
        for (const Json& item : e->items())
            o.events.push_back(
                {text_of(item, "tipo"), text_of(item, "data"), text_of(item, "por"), text_of(item, "detalhe")});
    // The keys, in the order of their events, with the key itself where the list still has it.
    for (const Event& e : o.events) {
        std::optional<KeyRecord> k = key_of_event(e);
        if (!k) continue;
        const auto same = std::find_if(listed.begin(), listed.end(), [&](const KeyRecord& l) {
            return l.fingerprint == k->fingerprint && l.name == k->name;
        });
        if (same != listed.end()) {
            k->key = same->key;
            k->kind = same->kind;
            listed.erase(same);
        }
        o.keys.push_back(std::move(*k));
    }
    // A key in the list without its event (written by hand) stays, as it was written: it is in the history too.
    for (KeyRecord& rest : listed) o.keys.push_back(std::move(rest));
    o.recorded = true;
    return o;
}

Origin read(const Workspace& w, const std::string& id) {
    const std::string path = file_of(w, id);
    if (files::exists(path)) {
        const std::string raw = files::read(path, 4u << 20);
        if (raw.empty()) throw Error("Origem do projeto ilegível: " + std::string(kFile) + ".");
        try {
            return from_json(Json::parse_strict(raw));
        } catch (const std::runtime_error& e) {
            throw Error("Origem do projeto ilegível: " + std::string(e.what()) + ".");
        }
    }
    const Project p = w.project(id);
    Origin o;
    o.project = p.id;
    o.title = p.title;
    o.created = p.created;
    o.authors = p.authors;
    if (o.authors.empty())
        if (const std::string me = w.setting("author"); !me.empty()) o.authors.push_back(me);
    return o;
}

void begin(const Workspace& w, const Project& p, const std::string& folder) {
    Origin o;
    o.project = p.id;
    o.title = p.title;
    o.created = p.created;
    o.authors = p.authors;
    o.events.push_back({"criação", p.created, w.setting("author"), "Studium " + std::string(kVersion)});
    o.recorded = true;
    write_in(folder.empty() ? w.project_path(p.id) : folder, o);
}

bool ensure(const Workspace& w, const std::string& id) {
    if (files::exists(file_of(w, id))) return false;
    // Removed by hand: the history still has it, and it comes back as it was recorded, never from the ficha.
    if (const Chain c = chain_at(w.project_path(id)); c.valid) {
        write(w, id, *c.valid);
        return true;
    }
    Origin o = read(w, id);
    o.events.push_back({"adoção", iso_now(), w.setting("author"),
                        "Studium " + std::string(kVersion) + ": origem registrada a partir da ficha do projeto"});
    o.recorded = true;
    write(w, id, o);
    mirror(w, id, o);
    return true;
}

void append(const Workspace& w, const std::string& id, Event event) {
    std::vector<Event> one;
    one.push_back(std::move(event));
    append(w, id, std::move(one));
}

void append(const Workspace& w, const std::string& id, std::vector<Event> events) {
    if (events.empty()) return;
    ensure(w, id);
    Origin o = read(w, id);
    const std::string now = iso_now(), me = w.setting("author");
    for (Event& e : events) {
        if (e.when.empty()) e.when = now;
        if (e.who.empty()) e.who = me;
        o.events.push_back(std::move(e));
    }
    write(w, id, o);
}

void add_coauthor(const Workspace& w, const std::string& id, const std::string& raw) {
    const std::string name = single_line(raw, "Coautoria", 160);
    ensure(w, id);
    Origin o = read(w, id);
    for (const std::string& n : names(o))
        if (text::plain(n) == text::plain(name)) throw Error(name + " já está na autoria do projeto.");
    const std::string when = iso_now(), by = w.setting("author");
    o.coauthors.push_back({name, when, by});
    o.events.push_back({"coautoria", when, by, name});
    write(w, id, o);
    mirror(w, id, o);
}

Added add_key(const Workspace& w, const std::string& id, const std::string& raw_name, const std::string& key) {
    const std::string name = single_line(raw_name, "Nome", 160);
    const auto pub = assinatura::parse_public(key);
    if (!pub) throw Error("Não é uma chave SSH pública.");
    ensure(w, id);
    Origin o = read(w, id);
    for (KeyRecord& k : o.keys)
        if (k.fingerprint == pub->fingerprint() && text::plain(k.name) == text::plain(name)) {
            if (!k.key.empty()) return Added::Already;
            k.key = pub->line();  // the same record, with the key an older Studium had left out
            k.kind = pub->kind();
            write(w, id, o);
            return Added::Restored;
        }
    KeyRecord k{name, pub->line(), pub->fingerprint(), pub->kind(), iso_now(), w.setting("author")};
    o.events.push_back({"chave", k.when, k.by, key_detail(k)});
    o.keys.push_back(std::move(k));
    write(w, id, o);
    return Added::New;
}

const KeyRecord* key_of(const Origin& o, std::string_view fingerprint) {
    for (const KeyRecord& k : o.keys)
        if (k.fingerprint == fingerprint) return &k;
    return nullptr;
}

std::vector<std::string> names(const Origin& o) {
    std::vector<std::string> out = o.authors;
    for (const Coauthor& c : o.coauthors) out.push_back(c.name);
    return out;
}

std::string authorship(const Origin& o) {
    const std::vector<std::string> all = names(o);
    std::string out;
    for (size_t i = 0; i < all.size(); ++i) out += (i == 0 ? "" : i + 1 == all.size() ? " e " : ", ") + all[i];
    return out;
}

std::string authorship_of(const Workspace& w, const std::string& id) {
    try {
        return authorship(read(w, id));
    } catch (const Error&) {
        return w.setting("author");
    }
}

std::string compare(const Origin& first, const Origin& later) {
    if (later.authors != first.authors) return "a autoria original mudou";
    if (later.created != first.created) return "a data de criação mudou";
    if (later.project != first.project) return "o identificador original mudou";
    if (later.coauthors.size() < first.coauthors.size()) return "uma coautoria foi retirada";
    for (size_t i = 0; i < first.coauthors.size(); ++i)
        if (later.coauthors[i].name != first.coauthors[i].name || later.coauthors[i].when != first.coauthors[i].when)
            return "uma coautoria foi trocada";
    // A key is its fingerprint under a name. The key itself may be missing on either side (an older Studium left
    // the list out, a later copy put it back); where both have it, it is the same, since it has that fingerprint.
    // Imported records may repeat a key under the same name in distinct events. Match occurrences, not just
    // the first record with that identity. Prefer the complete key, reserving missing material for legacy records.
    const size_t end = later.keys.size();
    std::vector<bool> matched(end, false);
    for (const bool complete : {true, false})
        for (const KeyRecord& k : first.keys) {
            if (complete != !k.key.empty()) continue;
            size_t same = end, legacy = end;
            bool identity = false;
            for (size_t i = 0; i < end; ++i) {
                const KeyRecord& l = later.keys[i];
                if (l.fingerprint != k.fingerprint || l.name != k.name) continue;
                identity = true;
                if (matched[i] || l.when != k.when) continue;
                if (l.key == k.key) {
                    same = i;
                    break;
                }
                if ((l.key.empty() || k.key.empty()) && legacy == end) legacy = i;
            }
            if (same == end) same = legacy;
            if (same == end) return identity ? "uma chave foi trocada" : "uma chave foi retirada";
            matched[same] = true;
        }
    if (later.events.size() < first.events.size()) return "um evento foi apagado";
    for (size_t i = 0; i < first.events.size(); ++i) {
        const Event &a = first.events[i], &b = later.events[i];
        if (a.kind != b.kind || a.when != b.when || a.who != b.who || a.detail != b.detail)
            return "um evento foi reescrito";
    }
    return {};
}

Chain chain_at(const std::string& root) {
    Chain out;
    const History h(root);
    if (!h.active() || h.head().empty()) return out;
    bool ok = false;
    const std::string log = h.ask({"log", "--format=%H", "--reverse", "--", std::string(kFile)}, &ok);
    if (!ok) return out;
    for (const std::string& line : text::lines(log)) {
        const std::string commit = text::trim(line);
        if (commit.empty()) continue;
        bool shown = false;
        const std::string raw = h.ask({"show", commit + ":" + std::string(kFile)}, &shown);
        if (!shown) continue;  // the version that removed it
        Origin recorded;
        try {
            recorded = from_json(Json::parse_strict(raw));
        } catch (const std::exception&) {
            out.ignored.push_back(commit.substr(0, 7) + ": origem ilegível");
            continue;
        }
        if (!out.valid) {
            out.valid = recorded;  // the first recorded version is the measure of all the others
            continue;
        }
        // A version that took something away is left out of the chain: the history keeps it as evidence, and
        // the record goes on from the last version that only added.
        if (const std::string why = compare(*out.valid, recorded); why.empty())
            out.valid = recorded;
        else
            out.ignored.push_back(commit.substr(0, 7) + ": " + why);
    }
    return out;
}

std::string divergence(const Workspace& w, const std::string& id) {
    if (!files::exists(file_of(w, id))) return {};
    return divergence_at(w.project_path(id), read(w, id));
}

std::string divergence_at(const std::string& root, const Origin& now) {
    const Chain c = chain_at(root);
    if (!c.valid) return {};  // never recorded: nothing to compare with yet
    if (const std::string why = compare(*c.valid, now); !why.empty()) return why + " em relação às versões registradas";
    return {};
}

}  // namespace studium::origem
