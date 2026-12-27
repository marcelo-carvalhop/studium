// The care of the catalogue: where each field came from and whether the person checked it (BIB-003), duplicates
// and their assisted fusion, which can be undone (BIB-002), corrections and retractions (BIB-008), the queue of
// what needs a look (BIB-009) and the choice of what an export takes (BIB-007). Nothing here changes a record
// without the person asking for that change; a lookup only fills what is empty, and keeps what differs beside it.
#include <algorithm>
#include "core/alteracao.hpp"
#include <map>
#include <set>

#include "base/date.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/bibliotheca_interno.hpp"
#include "core/markup.hpp"
#include "core/scriptorium.hpp"

namespace studium::bib {

namespace {

std::string label_of(std::string_view field) {
    for (const Field& f : fields())
        if (f.name == field) return f.label;
    return std::string(field);
}
std::string field_of(std::string_view written) {
    const std::string w = text::plain(text::trim(written));
    for (const Field& f : fields())
        if (w == f.name || w == text::plain(f.label) || w == detail::column(f.label)) return f.name;
    return {};
}
const Json* object_at(const Record& r, std::string_view key) {
    const Json* j = r.data.find(key);
    return j && j->is_object() ? j : nullptr;
}

// --- Provenance by field (BIB-003) ---

using FieldState = FieldOrigin;

}  // namespace

std::vector<FieldOrigin> field_origins(const Record& rec) {
    std::vector<FieldOrigin> out;
    const Json* provenance = object_at(rec, "provenance");
    const Json* divergent = object_at(rec, "divergencias");
    for (const Field& f : fields()) {
        FieldState s;
        s.field = f.name;
        s.label = f.label;
        s.value = rec.get(f.name);
        const Json* p = provenance ? provenance->find(f.name) : nullptr;
        const Json* d = divergent ? divergent->find(f.name) : nullptr;
        if (s.value.empty() && !d) continue;
        if (p && p->is_object()) {
            s.source = p->str("source");
            if (!p->str("identificador").empty()) s.source += " (" + p->str("identificador") + ")";
            s.when = p->str("retrieved").substr(0, 10);
            s.origin = s.source + (s.when.empty() ? "" : ", " + s.when);
        }
        const bool manual = p && p->is_object() && p->str("source") == "manual";
        const bool confirmed = p && p->is_object() && !p->str("confirmado").empty();
        s.state = s.value.empty() ? "ausente"
                  : !p            ? "declarado"  // typed in the form, imported from a file, or older than 0.17
                  : manual        ? "manual"
                  : confirmed     ? "conferido"
                                  : "extraído, a conferir";
        if (d && d->is_object()) {
            s.state = "divergente";
            s.other_value = d->str("valor");
            s.other_source = d->str("fonte");
            s.other_when = d->str("consultado").substr(0, 10);
            s.other = s.other_value + " (" + s.other_source + ", " + s.other_when + ")";
        }
        out.push_back(std::move(s));
    }
    return out;
}

namespace {

std::vector<FieldOrigin> field_states(const Record& rec) { return field_origins(rec); }

Result provenance(Context& c, const Arguments& a) {
    const Record rec = detail::managed(c, a);
    Result x;
    x.heads = {"Campo", "Valor", "Origem", "Situação"};
    x.json = Json::array();
    int open = 0;
    for (const FieldState& s : field_states(rec)) {
        x.rows.push_back({s.label, s.value, s.origin, s.state + (s.other.empty() ? "" : ": " + s.other)});
        x.json.push(Json::object()
                        .set("campo", s.field)
                        .set("valor", s.value)
                        .set("origem", s.origin)
                        .set("situacao", s.state)
                        .set("outro_valor", s.other));
        open += s.state == "divergente" || s.state == "extraído, a conferir";
    }
    x.message = open ? text::count(open, "campo a conferir", "campos a conferir") +
                           ": referencia confirma, aceita ou recusa, campo a campo."
                     : "Os campos estão conferidos, ou foram escritos pela pessoa.";
    return x;
}

std::vector<std::string> fields_named(const Arguments& a, size_t from) {
    std::vector<std::string> out;
    for (size_t i = from; i < a.words.size(); ++i) {
        const std::string f = field_of(a.words[i]);
        if (f.empty()) throw UsageError("Campo desconhecido: " + a.words[i] + ".");
        out.push_back(f);
    }
    if (out.empty()) throw UsageError("Diga o campo, por exemplo: título.");
    return out;
}

// confirma: the value stays and is marked as checked; aceita: the value of the service replaces it; recusa: the
// value of the service is let go. Each says who and when.
Result decide(Context& c, const Arguments& a, const std::string& how) {
    Record rec = detail::managed(c, a);
    Json provenance = object_at(rec, "provenance") ? *object_at(rec, "provenance") : Json::object();
    Json divergent = object_at(rec, "divergencias") ? *object_at(rec, "divergencias") : Json::object();
    const std::string now = iso_now(), who = c.workspace.setting("author");
    std::vector<std::string> done;
    for (const std::string& f : fields_named(a, 1)) {
        const Json* d = divergent.find(f);
        if ((how == "aceita" || how == "recusa") && !d)
            throw Error(label_of(f) + " de " + rec.key + " não tem valor divergente a decidir.");
        if (how == "confirma" && rec.get(f).empty()) throw Error(label_of(f) + " de " + rec.key + " está vazio.");
        Json origin = provenance.find(f) && provenance.find(f)->is_object() ? *provenance.find(f) : Json::object();
        if (how == "aceita") {
            rec.data.set(f, d->str("valor"));
            origin = Json::object()
                         .set("source", d->str("fonte"))
                         .set("retrieved", d->str("consultado"))
                         .set("original", d->str("valor"));
            if (!d->str("identificador").empty()) origin.set("identificador", d->str("identificador"));
        }
        if (origin.members().empty()) origin.set("source", "declarado").set("retrieved", now);
        origin.set("confirmado", now).set("confirmado_por", who);
        provenance.set(f, origin);
        divergent.erase(f);
        done.push_back(label_of(f));
    }
    rec.data.set("provenance", provenance);
    if (divergent.members().empty())
        rec.data.erase("divergencias");
    else
        rec.data.set("divergencias", divergent);
    detail::validate(rec);
    const std::string verb = how == "confirma" ? "conferido"
                             : how == "aceita" ? "valor da consulta aceito"
                                               : "valor da consulta recusado";
    detail::save(c, rec, verb + ": " + text::join(done, ", "));
    return detail::result(c, rec, text::join(done, ", ") + ": " + verb + ".");
}

// --- Duplicates and the fusion (BIB-002) ---

std::string duplicate_reason(const Record& a, const Record& b) {
    for (auto k : {"doi", "isbn", "pmid", "pmcid", "arxiv", "url", "sha256"})
        if (!lower_id(k, a.get(k)).empty() && lower_id(k, a.get(k)) == lower_id(k, b.get(k))) return k;
    if (!a.get("author").empty() && !a.get("date").empty() &&
        text::plain(a.get("title")) == text::plain(b.get("title")) &&
        text::plain(a.get("author")) == text::plain(b.get("author")) &&
        a.get("date").substr(0, 4) == b.get("date").substr(0, 4))
        return "título, autoria e ano";
    return {};
}
std::string merged_into(const Record& r) { return r.data.str("fundida_em"); }

Result duplicates_list(Context& c, const Arguments&) {
    detail::root(c);
    const std::vector<Record> all = list(c.workspace, c.project);
    Result x;
    x.heads = {"Chave", "Outra", "Coincide em"};
    x.json = Json::array();
    for (const detail::DuplicatePair& d : detail::duplicate_pairs(all)) {
        x.rows.push_back({d.first, d.second, d.reason});
        x.json.push(Json::object().set("chave", d.first).set("outra", d.second).set("motivo", d.reason));
    }
    x.message = x.rows.empty() ? "Nenhuma duplicata provável."
                               : text::count(x.rows.size(), "par provável", "pares prováveis") +
                                     ". Para ver a fusão campo a campo: referencia funde <principal> <outra>";
    return x;
}

// The records, their timelines and referencias.bib, together, or none of them.
void save_many(Context& c, const std::vector<Record>& changed, const std::string& event) {
    const std::string r = detail::root(c);
    std::map<std::string, Record> now;
    for (Record& rec : list(c.workspace, c.project)) {
        if (!rec.problem.empty())
            throw Error("A Bibliotheca não grava enquanto houver um registro ilegível. " + detail::unreadable(rec));
        now[rec.key] = std::move(rec);
    }
    for (const Record& rec : changed) now[rec.key] = rec;
    std::vector<Record> all;
    for (auto& [k, rec] : now) all.push_back(rec);
    const std::string bib = detail::path(r, detail::bibliography);
    const files::Loaded old_bib = files::load_for_change(bib, detail::kRecordLimit);
    Transaction tx("Bibliotheca: " + event, c.project);
    std::vector<std::string> paths;
    for (const Record& rec : changed) {
        const std::string m = detail::path(r, detail::meta(rec.key)), h = detail::path(r, timeline(rec.key));
        const files::Loaded old_meta = files::load_for_change(m, detail::kRecordLimit);
        const files::Loaded old_hist = files::load_for_change(h, detail::kRecordLimit);
        tx.write(m, rec.data.dump() + "\n", old_meta);
        tx.write(h, detail::timeline_with(old_hist, rec.key, event), old_hist);
        paths.insert(paths.end(), {detail::meta(rec.key), timeline(rec.key)});
    }
    tx.write(bib, detail::bibliography_text(detail::legacy_part(old_bib.bytes), all), old_bib);
    tx.commit();
    paths.push_back(detail::bibliography);
    record_change(c, "Bibliotheca: " + event, paths);
}

Result merge(Context& c, const Arguments& a) {
    detail::root(c);
    Record main = get(c.workspace, c.project, a.word(0));
    Record other = get(c.workspace, c.project, a.word(1));
    if (main.legacy || other.legacy) throw Error("Registros legados não se fundem: adote-os antes (referencia adota).");
    if (main.key == other.key) throw UsageError("Diga duas referências diferentes.");
    if (!merged_into(main).empty()) throw Error(main.key + " já foi incorporada em " + merged_into(main) + ".");
    if (!merged_into(other).empty()) throw Error(other.key + " já foi incorporada em " + merged_into(other) + ".");
    // What comes from the other one: the fields the main one does not have, and those the person names.
    std::set<std::string> from_other;
    for (const std::string& part : text::split(a.get("campos"), ','))
        if (!text::trim(part).empty()) {
            const std::string f = field_of(part);
            if (f.empty()) throw UsageError("Campo desconhecido: " + text::trim(part) + ".");
            from_other.insert(f);
        }
    Result x;
    x.heads = {"Campo", main.key, other.key, "Fica"};
    std::vector<std::pair<std::string, std::string>> changes;  // field, the value it gets
    for (const Field& f : fields()) {
        const std::string mv = main.get(f.name), ov = other.get(f.name);
        if (mv.empty() && ov.empty()) continue;
        const bool take = (mv.empty() && !ov.empty()) || (from_other.count(f.name) && !ov.empty());
        if (take && mv != ov) changes.emplace_back(f.name, ov);
        if (mv != ov || a.has("todos")) x.rows.push_back({f.label, mv, ov, take ? other.key : main.key});
    }
    const std::string why = duplicate_reason(main, other);
    if (!a.has("confirmar")) {
        x.message = (why.empty() ? std::string("As duas não parecem duplicatas pelo identificador; ")
                                 : "Coincidem em " + why + "; ") +
                    "a fusão incorpora " + other.key + " em " + main.key + ": as notas, as fontes e as citações de " +
                    other.key +
                    " continuam, e a fusão se desfaz com "
                    "referencia separa " +
                    other.key +
                    ". Para escolher um campo da outra: --campos \"título,data\". "
                    "Repita com --confirmar.";
        return x;
    }
    // The main one records what it had, so that the fusion can be undone; the other one says where it went.
    Json before = Json::object();
    for (const auto& [f, v] : changes) {
        before.set(f, main.get(f));
        main.data.set(f, v);
        Json origin =
            Json::object().set("source", "fusão de " + other.key).set("retrieved", iso_now()).set("original", v);
        Json provenance = object_at(main, "provenance") ? *object_at(main, "provenance") : Json::object();
        provenance.set(f, origin);
        main.data.set("provenance", provenance);
    }
    Json merges = main.data.find("fusoes") && main.data.find("fusoes")->kind() == Json::Kind::Array
                      ? *main.data.find("fusoes")
                      : Json::array();
    merges.push(Json::object()
                    .set("secundaria", other.key)
                    .set("em", iso_now())
                    .set("autor", c.workspace.setting("author"))
                    .set("anteriores", before));
    main.data.set("fusoes", merges);
    other.data.set("fundida_em", main.key).set("fundida_quando", iso_now());
    detail::validate(main);
    save_many(c, {main, other}, other.key + " incorporada em " + main.key);
    Result done;
    done.changed = true;
    done.message = other.key + " incorporada em " + main.key + ": " +
                   text::count(changes.size(), "campo veio", "campos vieram") + " de " + other.key +
                   ". As citações de @" + other.key + " continuam valendo.";
    return done;
}

Result split(Context& c, const Arguments& a) {
    detail::root(c);
    Record other = get(c.workspace, c.project, a.word(0));
    const std::string into = merged_into(other);
    if (into.empty()) throw Error(other.key + " não foi incorporada em outra referência.");
    Record main = get(c.workspace, c.project, into);
    Json merges = main.data.find("fusoes") && main.data.find("fusoes")->kind() == Json::Kind::Array
                      ? *main.data.find("fusoes")
                      : Json::array();
    Json kept = Json::array();
    const Json* undo = nullptr;
    for (const Json& m : merges.items())
        if (m.str("secundaria") == other.key && !undo)
            undo = &m;
        else
            kept.push(m);
    if (!a.has("confirmar")) {
        Result x;
        x.message = "Separar " + other.key + " de " + main.key + "? Os campos que vieram dela voltam ao que " +
                    main.key + " tinha. Repita com --confirmar.";
        return x;
    }
    if (undo)
        if (const Json* before = undo->find("anteriores"); before && before->is_object()) {
            Json provenance = object_at(main, "provenance") ? *object_at(main, "provenance") : Json::object();
            for (const auto& [f, v] : before->members()) {
                // A field changed by the person after the fusion stays as the person left it.
                const Json* p = provenance.find(f);
                if (p && p->is_object() && p->str("source") != "fusão de " + other.key) continue;
                if (v.text().empty())
                    main.data.erase(f);
                else
                    main.data.set(f, v.text());
                provenance.erase(f);
            }
            main.data.set("provenance", provenance);
        }
    if (kept.items().empty())
        main.data.erase("fusoes");
    else
        main.data.set("fusoes", kept);
    other.data.erase("fundida_em");
    other.data.erase("fundida_quando");
    save_many(c, {main, other}, other.key + " separada de " + main.key);
    Result x;
    x.changed = true;
    x.message = other.key + " separada de " + main.key + ".";
    return x;
}

// --- Corrections, retractions, expressions of concern (BIB-008) ---

const std::vector<std::pair<std::string, std::string>>& editorial_states() {
    static const std::vector<std::pair<std::string, std::string>> states = {
        {"sem-informacao", "sem informação"},
        {"correcao", "correção"},
        {"errata", "errata"},
        {"retratacao", "retratação"},
        {"preocupacao", "expressão de preocupação"},
        {"substituida", "substituída por outra versão"},
    };
    return states;
}

Result editorial_set(Context& c, const Arguments& a) {
    Record rec = detail::managed(c, a);
    const std::string written = text::plain(a.word(1));
    std::string state;
    for (const auto& [k, label] : editorial_states())
        if (written == k || written == text::plain(label) || text::starts_with(text::plain(label), written)) state = k;
    if (state.empty())
        throw UsageError(
            "Situação editorial: sem-informacao, correcao, errata, retratacao, preocupacao ou substituida.");
    if (state == "sem-informacao") {
        rec.data.erase("editorial");
        detail::save(c, rec, "situação editorial: sem informação");
        return detail::result(c, rec, "Situação editorial retirada de " + rec.key + ".");
    }
    if (!a.has("fonte") && !a.has("identificador"))
        throw UsageError("Diga de onde vem a informação: --fonte <url> ou --identificador <doi do aviso>.");
    Json e = Json::object().set("situacao", state).set("registrado", iso_now()).set("origem", "manual");
    for (const char* k : {"fonte", "identificador", "data", "nota"})
        if (a.has(k)) e.set(k, text::clip(text::printable(a.get(k)), 1000));
    if (a.has("data") && !Date::parse(a.get("data"), Moment::now().date))
        throw UsageError("Data do aviso: AAAA-MM-DD.");
    rec.data.set("editorial", e);
    detail::save(c, rec, "situação editorial: " + state);
    return detail::result(
        c, rec, rec.key + ": " + label_of_state(state) + " registrada. As citações dela passam a ser avisadas.");
}

}  // namespace

std::string label_of_state(std::string_view state) {
    for (const auto& [k, label] : editorial_states())
        if (k == state) return label;
    return std::string(state);
}
std::string editorial_label(std::string_view situation) { return label_of_state(situation); }
std::string editorial_when(const Json& e, bool with_source) {
    const std::string iso = e.str("data");
    std::string out;
    if (!iso.empty()) {
        const std::optional<Date> d = iso.size() == 10 && iso[4] == '-' ? Date::parse(iso, Date{}) : std::nullopt;
        out = " em " + (d ? d->br() : text::printable(iso));
    }
    if (with_source && !e.str("fonte").empty()) out += " (" + text::printable(e.str("fonte")) + ")";
    return out;
}

namespace {

// Crossref lists the notices that update a work ("updated-by"): asked for only on request, never by itself.
Result editorial_lookup(Context& c, const Arguments& a) {
    Record rec = detail::managed(c, a);
    if (rec.get("doi").empty()) throw Error(rec.key + " não tem DOI: registre a situação à mão, com a fonte.");
    std::string note;
    const Lookup hit = lookup_kept(c.workspace, "doi", rec.get("doi"), a.has("atualiza"), a.has("sem-rede"), &note);
    Result x;
    x.heads = {"Tipo", "Aviso", "Data", "Fonte"};
    std::string strongest;
    Json found;
    if (const Json* updates = hit.data.find("atualizacoes"); updates && updates->kind() == Json::Kind::Array)
        for (const Json& u : updates->items()) {
            const std::string type = text::plain(u.str("type"));
            std::string date;
            if (const Json* d = u.find("updated"); d && d->is_object()) date = d->str("date-time").substr(0, 10);
            x.rows.push_back({type, u.str("DOI"), date, u.str("source")});
            const std::string mapped = type == "retraction" ? "retratacao"
                                       : type == "expression_of_concern" || type == "expression-of-concern"
                                           ? "preocupacao"
                                       : type == "erratum"                             ? "errata"
                                       : type == "correction" || type == "corrigendum" ? "correcao"
                                       : type == "withdrawal" || type == "removal"     ? "retratacao"
                                                                                       : "";
            const auto rank = [](const std::string& s) {
                return s == "retratacao" ? 4 : s == "preocupacao" ? 3 : s == "errata" ? 2 : s == "correcao" ? 1 : 0;
            };
            if (rank(mapped) > rank(strongest)) {
                strongest = mapped;
                found =
                    Json::object()
                        .set("situacao", mapped)
                        .set("identificador", u.str("DOI"))
                        .set("data", date)
                        .set("fonte", "Crossref" + (u.str("source").empty() ? std::string() : ", " + u.str("source")))
                        .set("registrado", iso_now())
                        .set("origem", "Crossref");
            }
        }
    if (strongest.empty()) {
        x.message = "Nenhum aviso de correção ou retratação listado para o DOI de " + rec.key + "." +
                    (note.empty() ? "" : " " + note) + " A ausência na consulta não prova que não haja.";
        return x;
    }
    if (!a.has("registra")) {
        x.message = label_of_state(strongest) + " listada para " + rec.key + ". Para registrar: --registra." +
                    (note.empty() ? "" : " " + note);
        return x;
    }
    rec.data.set("editorial", found);
    detail::save(c, rec, "situação editorial: " + strongest + " (Crossref)");
    Result done =
        detail::result(c, rec, rec.key + ": " + label_of_state(strongest) + " registrada, pela consulta ao Crossref.");
    done.rows = x.rows;
    done.heads = x.heads;
    return done;
}

// --- The queue of what needs a look (BIB-009) ---

Result curation(Context& c, const Arguments& a) {
    detail::root(c);
    const std::string only = text::plain(a.get("tipo"));
    Result x;
    x.heads = {"Chave", "Pendência", "Detalhe"};
    x.json = Json::array();
    std::map<std::string, int> count;
    const auto add = [&](const std::string& key, const std::string& kind, const std::string& detail) {
        if (!only.empty() && text::plain(kind).find(only) == std::string::npos) return;
        x.rows.push_back({key, kind, detail});
        x.json.push(Json::object().set("chave", key).set("pendencia", kind).set("detalhe", detail));
        ++count[kind];
    };
    const std::vector<Record> all = list(c.workspace, c.project);
    std::map<std::string, std::vector<SourceState>> states = all_source_states(c.workspace, c.project, all);
    for (const Record& rec : all) {
        if (rec.legacy || !rec.problem.empty() || rec.retired() || !merged_into(rec).empty()) continue;
        for (const SourceState& s : states[rec.key])
            if (s.state != "íntegra") add(rec.key, "fonte", source_sentence(s));
        if (rec.missing && rec.get("file").empty())
            add(rec.key, "fonte", "Sem fonte: anexe com referencia atualiza --arquivo.");
        if (const Json* e = object_at(rec, "editorial"))
            add(rec.key, "editorial",
                label_of_state(e->str("situacao")) + (e->str("data").empty() ? "" : " em " + e->str("data")));
        std::vector<std::string> unchecked;
        for (const FieldState& f : field_states(rec)) {
            if (f.state == "divergente") add(rec.key, "divergência", f.label + ": " + f.value + " ou " + f.other);
            if (f.state == "extraído, a conferir") unchecked.push_back(f.label);
        }
        if (!unchecked.empty()) add(rec.key, "a conferir", text::join(unchecked, ", "));
        std::vector<std::string> empty;
        if (rec.get("title").empty()) empty.push_back("título");
        if (rec.get("author").empty() && rec.get("editor").empty() && rec.get("organization").empty() &&
            rec.get("institution").empty())
            empty.push_back("autoria");
        if (rec.get("date").empty()) empty.push_back("data");
        if (!empty.empty()) add(rec.key, "metadados", "Falta: " + text::join(empty, ", ") + ".");
    }
    std::map<std::string, const Record*> by_key;
    for (const Record& r : all) by_key[r.key] = &r;
    for (const detail::DuplicatePair& d : detail::duplicate_pairs(all))
        if (!by_key[d.first]->retired() && !by_key[d.second]->retired())
            add(d.first, "duplicata", d.second + " coincide em " + d.reason + ".");
    std::vector<std::string> summary;
    for (const auto& [kind, n] : count) summary.push_back(std::to_string(n) + " " + kind);
    x.message = x.rows.empty() ? "Nada a conferir na Bibliotheca." : text::join(summary, ", ") + ".";
    return x;
}

}  // namespace

// --- What an export takes (BIB-007) ---

Selection selection(Context& c, const Arguments& a) {
    Selection s;
    std::set<std::string> keys;
    for (const std::string& k : text::split(a.get("chaves"), ','))
        if (!text::trim(k).empty()) keys.insert(text::trim(k));
    std::set<std::string> cited;
    const bool by_citation = a.has("citadas") || a.has("documento") || a.has("obra");
    if (by_citation) {
        const std::string root = c.workspace.project_path(c.project);
        std::vector<std::string> docs;
        if (a.has("documento")) {
            if (!text::starts_with(a.get("documento"), "Scriptorium/"))
                throw UsageError("O documento fica em Scriptorium/.");
            docs.push_back(a.get("documento"));
        } else if (a.has("obra")) {
            const auto wk = scriptorium::work(c.workspace, c.project, a.get("obra"));
            const bool anchored =
                std::any_of(wk.sections.begin(), wk.sections.end(), [](const scriptorium::Section& s) {
                    return s.included && scriptorium::fragment_address(s.path);
                });
            if (anchored) {
                const auto m = scriptorium::compile(c.workspace, c.project, scriptorium::work_address(wk.slug));
                if (m.error) throw Error("Obra com erros de compilação; confira a auditoria.");
                for (const auto& b : m.blocks) {
                    using K = scriptorium::Kind;
                    if (b.kind == K::Text || b.kind == K::Heading || b.kind == K::Verse || b.kind == K::Quote ||
                        b.kind == K::Table)
                        for (const auto& k : markup::cited_keys(b.content, false)) cited.insert(k);
                    if (b.kind == K::Figure)
                        for (const auto& k : markup::cited_keys(b.figure.caption + " " + b.figure.source, false))
                            cited.insert(k);
                }
                s.notes.push_back(text::count(cited.size(), "chave citada", "chaves citadas") + " na obra compilada.");
            } else
                for (const auto& sec : wk.sections)
                    if (sec.included && scriptorium::manuscript_path(sec.path)) docs.push_back(sec.path);
        } else
            for (const auto& d : c.workspace.documents(c.project, "Scriptorium")) docs.push_back(d.path);
        for (const std::string& d : docs) {
            const std::string ext = files::extension(d);
            const files::Loaded l = files::load(files::safe(root, d), 2u << 20);
            if (!l.ok()) {
                if (a.has("documento")) throw Error("Documento não encontrado: " + d + ".");
                continue;
            }
            for (const std::string& k : markup::cited_keys(l.bytes, ext == ".tex")) cited.insert(k);
        }
        if (!a.has("obra") || !docs.empty() || s.notes.empty())
            s.notes.push_back(text::count(cited.size(), "chave citada", "chaves citadas") + " em " +
                              text::count(docs.size(), "documento", "documentos"));
    }
    const std::string tag = text::plain(a.get("etiqueta"));
    std::map<std::string, Record> by_key;
    for (Record& r : list(c.workspace, c.project)) by_key[r.key] = std::move(r);
    int retired = 0, missing = 0, merged = 0, unknown = 0;
    std::set<std::string> taken;
    const auto take = [&](const Record& r) {
        if (!taken.insert(r.key).second) return;
        s.records.push_back(r);
    };
    // A cited key that was merged is exported as the main one, which has it among its aliases.
    for (const std::string& k : cited)
        if (by_key.find(k) == by_key.end()) ++unknown;
    for (auto& [key, r] : by_key) {
        if (r.legacy || !r.problem.empty()) continue;
        if (!keys.empty() && !keys.count(key)) continue;
        if (!tag.empty() && text::plain(r.get("tags")).find(tag) == std::string::npos) continue;
        if (by_citation && !cited.count(key)) continue;
        if (!merged_into(r).empty()) {
            ++merged;
            const auto main = by_key.find(merged_into(r));
            if (main != by_key.end() && (by_citation || !keys.empty())) take(main->second);
            continue;
        }
        if (r.retired() && !a.has("retiradas")) {
            ++retired;
            continue;
        }
        if (r.missing && !a.has("sem-fonte")) {
            ++missing;
            continue;
        }
        take(r);
    }
    for (const std::string& k : keys)
        if (!by_key.count(k)) throw Error("Referência não encontrada: " + k + ".");
    if (retired)
        s.notes.push_back(text::count(retired, "retirada omitida", "retiradas omitidas") + " (--retiradas inclui)");
    if (missing)
        s.notes.push_back(text::count(missing, "sem fonte omitida", "sem fonte omitidas") + " (--sem-fonte inclui)");
    if (merged)
        s.notes.push_back(
            text::count(merged, "incorporada exportada pela principal", "incorporadas exportadas pelas principais"));
    if (unknown)
        s.notes.push_back(
            text::count(unknown, "chave citada não está no catálogo", "chaves citadas não estão no catálogo"));
    std::sort(s.records.begin(), s.records.end(), [](const Record& x, const Record& y) { return x.key < y.key; });
    return s;
}

std::vector<std::string> losses(const std::vector<Record>& records, std::string_view format) {
    static const std::set<std::string> ris_out = {"series",     "howpublished", "version",  "organization", "chapter",
                                                  "school",     "patentnumber", "lccn",     "oclc",         "isrn",
                                                  "eventtitle", "eventdate",    "location", "copyright"};
    static const std::set<std::string> csl_out = {"howpublished", "organization", "school",   "lccn",
                                                  "oclc",         "isrn",         "eventdate"};
    const std::set<std::string>* out = format == "ris" ? &ris_out : format == "csl-json" ? &csl_out : nullptr;
    std::map<std::string, int> lost;
    if (out)
        for (const Record& r : records)
            for (const std::string& f : *out)
                if (!r.get(f).empty()) ++lost[f];
    std::vector<std::string> said;
    for (const auto& [f, n] : lost) said.push_back(label_of(f) + " (" + std::to_string(n) + ")");
    return said;
}

std::vector<Command> curation_commands() {
    return {
        {"referencia proveniencia",
         "",
         "<chave>",
         "Diz de onde veio cada campo e se foi conferido",
         {},
         Scope::Everywhere,
         provenance},
        {"referencia confirma",
         "",
         "<chave> <campo>...",
         "Marca campos como conferidos pela pessoa",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return decide(c, a, "confirma"); }},
        {"referencia aceita",
         "",
         "<chave> <campo>...",
         "Troca o valor pelo da consulta, que difere",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return decide(c, a, "aceita"); }},
        {"referencia recusa",
         "",
         "<chave> <campo>...",
         "Mantém o valor e deixa de lado o da consulta",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return decide(c, a, "recusa"); }},
        {"referencia duplicatas",
         "",
         "",
         "Lista os pares de referências que parecem a mesma obra",
         {},
         Scope::Everywhere,
         duplicates_list},
        {"referencia funde",
         "",
         "<principal> <outra>",
         "Incorpora uma referência em outra, campo a campo; sem --confirmar, só mostra",
         {{"campos", "", "<campo,...>", "campos que vêm da outra"},
          {"todos", "", "", "mostra também os campos iguais"},
          {"confirmar", "", "", "funde de fato"}},
         Scope::Everywhere,
         merge},
        {"referencia separa",
         "",
         "<chave>",
         "Desfaz a fusão de uma referência incorporada",
         {{"confirmar", "", "", "separa de fato"}},
         Scope::Everywhere,
         split},
        {"referencia editorial",
         "",
         "<chave> <situação>",
         "Registra correção, errata, retratação ou expressão de preocupação, com a fonte",
         {{"fonte", "", "<url>", "onde o aviso está"},
          {"identificador", "", "<doi>", "o DOI do aviso"},
          {"data", "", "<AAAA-MM-DD>", "a data do aviso"},
          {"nota", "", "<texto>", "o que muda"}},
         Scope::Everywhere,
         editorial_set},
        {"referencia editorial consulta",
         "",
         "<chave>",
         "Consulta no Crossref os avisos que atualizam a obra; só registra com --registra",
         {{"registra", "", "", "registra o aviso mais forte encontrado"},
          {"atualiza", "", "", "consulta de novo, mesmo com uma consulta guardada válida"},
          {"sem-rede", "", "", "só a consulta guardada no cache"}},
         Scope::Everywhere,
         editorial_lookup},
        {"referencia curadoria",
         "",
         "",
         "Lista o que precisa de conferência: fontes, divergências, campos extraídos, metadados, duplicatas",
         {{"tipo", "", "<tipo>", "fonte, divergência, a conferir, metadados, editorial ou duplicata"}},
         Scope::Everywhere,
         curation},
    };
}

}  // namespace studium::bib
