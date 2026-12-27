// What the 0.18.0 gives the knowledge of the Notae (NOT-001 to NOT-007): the links of a note in both ways, in one
// table, by permanent identifiers; the audit of the orphans and of what is broken; relations with a kind, a way and
// a reason, written by the person; moving a note without losing a link; the difference between versions; models of
// the person; the queue of claims to look at again; and decisions with alternatives, what they bear on and a date
// to review them. Nothing is inferred: every link, relation and state is what the person wrote. docs/modulos/NOTAE.md
// has the formats.
#include <algorithm>
#include "core/alteracao.hpp"
#include <functional>
#include <map>
#include <set>

#include "base/date.hpp"
#include "base/diff.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/agenda.hpp"
#include "core/bibliotheca.hpp"
#include "core/investigatio.hpp"
#include "core/markup.hpp"
#include "core/memoria.hpp"
#include "core/notae.hpp"
#include "core/promocao.hpp"
#include "core/scriptorium.hpp"
#include "core/notae_interno.hpp"

namespace studium::notae {

namespace {

Result changed(std::string message) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    return r;
}

std::string one_line(std::string_view typed, std::string_view what, size_t limit) {
    const std::string t = text::trim(typed);
    if (t.empty()) throw UsageError(std::string(what) + ": preenchimento obrigatório.");
    if (text::has_control(t)) throw Error(std::string(what) + ": uma linha só.");
    if (t.size() > limit) throw Error(std::string(what) + ": até " + std::to_string(limit) + " caracteres.");
    return t;
}

// A record as it is saved, with one more event: for the operations that change several files at once.
std::string with_event(Json data, std::string action) {
    Json events = Json::array();
    if (const Json* old = data.find("events"); old && old->kind() == Json::Kind::Array) events = *old;
    events.push(Json::object().set("date", iso_now()).set("action", std::move(action)));
    data.set("events", events);
    return data.dump() + "\n";
}

// A folder of the workspace as the person knows it: "~/Studium/Templates/Notae" when it is under the home folder.
std::string shown(const Workspace& w, std::string_view relative) {
    const std::string path = files::join(w.root(), std::string(relative)), home = files::home();
    if (!home.empty() && home != "/" && text::starts_with(path, home + "/")) return "~" + path.substr(home.size());
    return path;
}

bool is_type(std::string_view key) {
    return std::any_of(types().begin(), types().end(), [&](const auto& t) { return t.first == key; });
}

std::vector<Note> managed_notes(const Workspace& w, const std::string& project) {
    std::vector<Note> out;
    for (Note& n : list(w, project))
        if (!n.legacy) out.push_back(std::move(n));
    return out;
}

// ---------------------------------------------------------------- relations (NOT-003)

struct Kind {
    std::string_view key, label, reverse;
};
constexpr Kind kRelations[] = {{"fundamenta", "fundamenta", "fundamentada por"},
                               {"contradiz", "contradiz", "contradita por"},
                               {"complementa", "complementa", "complementada por"},
                               {"deriva-de", "deriva de", "origina"},
                               {"exemplifica", "exemplifica", "exemplificada por"},
                               {"exige-verificacao", "exige verificação de", "verificação pedida por"},
                               {"sintetiza", "sintetiza", "sintetizada por"}};

std::string relation_key(std::string_view typed) {
    const std::string slug = text::slug(typed);
    if (slug.empty()) throw UsageError("Diga o tipo da relação com --tipo: fundamenta, contradiz, complementa…");
    for (const Kind& k : kRelations)
        if (slug == k.key || slug == text::slug(k.label)) return std::string(k.key);
    // A kind of the person's own: a word or two, kept as written.
    if (slug.size() > 30) throw UsageError("Tipo da relação: até 30 caracteres.");
    return slug;
}

// A relation as the record of its note keeps it: "target" is "id", or "projeto/id" in another project.
struct Written {
    std::string target, kind, label, author, reason, date, anchor;  // label: a kind of the person's, as written
};
std::vector<Written> written(const Note& n) {
    std::vector<Written> out;
    if (const Json* list = n.data.find("relations"); list && list->kind() == Json::Kind::Array)
        for (const Json& r : list->items())
            if (r.is_object() && !r.str("target").empty())
                out.push_back({r.str("target"), r.str("type"), r.str("label"), r.str("author"), r.str("reason"),
                               r.str("date"), r.str("anchor")});
    return out;
}

// ---------------------------------------------------------------- what a text points to

// The project files a text points to by an Org or Markdown link ([[file:x]], [[x.org]], [t](x.md)), relative to
// the folder of the text, as the editors read them. Addresses with a scheme, absolute paths and anchors are not
// files of the project.
struct FileLink {
    size_t start = 0, size = 0;  // the target as written: what a correction replaces
    std::string path;            // resolved, relative to the project
};
std::string resolve(const std::string& folder, std::string_view target) {
    std::vector<std::string> clean;
    for (const std::string& p :
         text::split(folder.empty() ? std::string(target) : folder + "/" + std::string(target), '/')) {
        if (p.empty() || p == ".") continue;
        if (p == "..") {
            if (clean.empty()) return {};  // outside the project
            clean.pop_back();
            continue;
        }
        clean.push_back(p);
    }
    return text::join(clean, "/");
}
std::vector<FileLink> file_links(std::string_view body, const std::string& folder) {
    std::vector<FileLink> out;
    const auto add = [&](size_t start, size_t size) {
        std::string_view target = body.substr(start, size);
        if (text::starts_with(target, "file:")) {
            start += 5;
            target.remove_prefix(5);
        }
        if (const size_t cut = target.find("::"); cut != std::string_view::npos) target = target.substr(0, cut);
        if (target.empty() || target.find(':') != std::string_view::npos || target.front() == '/' ||
            target.front() == '#' || target.find_first_of("\n\r") != std::string_view::npos)
            return;
        const std::string path = resolve(folder, target);
        if (!path.empty()) out.push_back({start, target.size(), path});
    };
    for (size_t i = body.find("[["); i != std::string_view::npos; i = body.find("[[", i + 2)) {
        const size_t end = body.find_first_of("]\n", i + 2);
        if (end == std::string_view::npos || body[end] != ']') continue;
        add(i + 2, end - i - 2);
    }
    for (size_t i = body.find("]("); i != std::string_view::npos; i = body.find("](", i + 2)) {
        const size_t end = body.find_first_of(")\n ", i + 2);
        if (end == std::string_view::npos || body[end] != ')') continue;
        add(i + 2, end - i - 2);
    }
    return out;
}

// The text with every link to `from` pointing to `to` instead, written relative to `folder`; "" when none.
std::string relinked(std::string_view body, const std::string& folder, const std::string& from, const std::string& to,
                     int* count = nullptr) {
    std::vector<FileLink> found = file_links(body, folder);
    std::sort(found.begin(), found.end(), [](const FileLink& a, const FileLink& b) { return a.start > b.start; });
    std::string out(body);
    int n = 0;
    for (const FileLink& l : found)
        if (l.path == from) {
            out.replace(l.start, l.size, files::relative(folder, to));
            ++n;
        }
    if (count) *count = n;
    return n ? out : std::string();
}

// The notes a text calls: lines "{{notae:id}}" outside literal blocks are what the composition expands.
std::vector<std::string> calls(std::string_view body) {
    std::vector<std::string> out;
    for (const std::string& line : text::lines(body)) {
        const std::string t = text::trim(line);
        if (text::starts_with(t, "{{notae:") && t.size() > 10 && t.ends_with("}}"))
            out.push_back(t.substr(8, t.size() - 10));
    }
    return out;
}

std::string reference_state(const Workspace& w, const std::string& project, const std::string& key) {
    try {
        const bib::Record r = bib::get(w, project, key);
        if (!r.data.str("fundida_em").empty()) return "incorporada em " + r.data.str("fundida_em");
        if (r.retired()) return "retirada";
        if (r.missing) return "sem fonte";
        return r.legacy ? "legada" : "ativa";
    } catch (const Error&) {
        return "ausente";
    }
}

bool broken_state(std::string_view state) {
    return state == "ausente" || state == "texto ausente" || state == "quebrado" || state == "retirada" ||
           state == "projeto ausente" || text::starts_with(state, "âncora");
}

// ---------------------------------------------------------------- the links of a project (NOT-001, NOT-002)

// Every link among the notes of a project and into them, read once: the table of a note and the audit come from it.
struct Graph {
    std::vector<Note> notes;
    std::map<std::string, size_t> by_id;
    std::map<std::string, std::string> by_path;  // the file of a note, relative to the project → its id
    std::map<std::string, std::vector<Link>> out, in;
    std::map<std::string, std::vector<std::string>> calls;         // note → the notes its text calls
    std::map<std::string, std::vector<std::string>> broken_files;  // note → the files it links to that are not there
    std::vector<std::pair<std::string, std::string>> lost_calls;   // a document, and the note it calls that is not
    std::set<std::string> unreadable;
    std::map<std::string, std::string> anchors;  // note → why its anchor no longer holds

    const Note* note(const std::string& id) const {
        const auto it = by_id.find(id);
        return it == by_id.end() ? nullptr : &notes[it->second];
    }
    std::string title(const std::string& id) const {
        const Note* n = note(id);
        return n ? n->title : "";
    }
    std::string state(const std::string& id) const {
        const Note* n = note(id);
        return !n ? "ausente" : n->missing ? "texto ausente" : n->archived ? "arquivada" : "ativa";
    }
};

Graph graph(const Workspace& w, const std::string& project) {
    Graph g;
    const std::string root = w.project_path(project);
    const Date today = Moment::now().date;
    g.notes = list(w, project);
    for (size_t i = 0; i < g.notes.size(); ++i) {
        g.by_id[g.notes[i].id] = i;
        g.by_path[g.notes[i].path] = g.notes[i].id;
    }
    const auto link = [&](std::string way, std::string kind, std::string title, std::string target, std::string state,
                          std::string open) {
        Link l{std::move(way),    std::move(kind),  std::move(title), project,
               std::move(target), std::move(state), std::move(open)};
        l.broken = broken_state(l.state);
        return l;
    };
    const auto to_note = [&](const Note& from, const std::string& kind, const std::string& reverse,
                             const std::string& id) {
        g.out[from.id].push_back(link("saída", kind, g.title(id), id, g.state(id), "nota:" + id));
        if (g.note(id))
            g.in[id].push_back(link("entrada", reverse, from.title, from.id, g.state(from.id), "nota:" + from.id));
    };
    std::map<std::string, std::string> references;
    const auto reference = [&](const std::string& key) -> const std::string& {
        auto [it, fresh] = references.emplace(key, "");
        if (fresh) it->second = reference_state(w, project, key);
        return it->second;
    };
    for (const bib::BrokenAnchor& b : bib::broken_anchors(w, project)) g.anchors[b.note] = b.why;
    for (const Note& n : g.notes) {
        auto& out = g.out[n.id];
        std::string body;
        if (n.missing)
            g.unreadable.insert(n.id);
        else
            try {
                body = read_body(root, n);
            } catch (const Error&) {
                g.unreadable.insert(n.id);
            }
        for (const std::string& id : links(n)) to_note(n, "vínculo", "vínculo", id);
        for (const Written& r : written(n)) {
            const size_t slash = r.target.find('/');
            if (slash == std::string::npos) {
                to_note(n, relation_label(r.kind, false, r.label), relation_label(r.kind, true, r.label), r.target);
                continue;
            }
            // Another project, chosen by the person: shown from this side only.
            const std::string p = r.target.substr(0, slash), id = r.target.substr(slash + 1);
            std::string title, state = "projeto ausente";
            if (w.has_project(p)) try {
                    const Note other = get(w, p, id);
                    title = other.title;
                    state = other.missing ? "texto ausente" : other.archived ? "arquivada" : "ativa";
                } catch (const Error&) {
                    state = "ausente";
                }
            Link l = link("saída", relation_label(r.kind, false, r.label), title, id, state, "");
            l.project = p;
            out.push_back(std::move(l));
        }
        if (!n.reference.empty())
            out.push_back(link("saída", "referência", "", "@" + n.reference, reference(n.reference),
                               "referencia:" + n.reference));
        if (const std::string from = n.data.str("captured_from"); !from.empty()) {
            const bool there = files::exists(files::join(root, from));
            out.push_back(
                link("saída", "captura", "", from, there ? "existe" : "quebrado", there ? "arquivo:" + from : ""));
        }
        if (const auto a = g.anchors.find(n.id); a != g.anchors.end())
            out.push_back(link("saída", "âncora", "", n.data.find("anchor") ? n.data.find("anchor")->str("file") : "",
                               "âncora inválida: " + a->second, ""));
        std::set<std::string> cited = {n.reference};
        for (const std::string& key : markup::cited_keys(body, n.format == "latex"))
            if (cited.insert(key).second)
                out.push_back(link("saída", "citação", "", "@" + key, reference(key), "referencia:" + key));
        for (const std::string& id : calls(body)) {
            g.calls[n.id].push_back(id);
            to_note(n, "chamada", "chamada", id);
        }
        for (const FileLink& f : file_links(body, files::parent(n.path))) {
            if (const auto it = g.by_path.find(f.path); it != g.by_path.end()) {
                to_note(n, "link", "link", it->second);
                continue;
            }
            const bool there = files::exists(files::join(root, f.path));
            out.push_back(
                link("saída", "arquivo", "", f.path, there ? "existe" : "quebrado", there ? "arquivo:" + f.path : ""));
            if (!there) g.broken_files[n.id].push_back(f.path);
        }
    }
    // What an index gathers and what a day of the research diary decided: links the notes have by being so.
    for (const Note& n : g.notes) {
        if (n.legacy) continue;
        if (n.type == "indice")
            for (const Note& m : index_members(w, project, n)) to_note(n, "membro", "no índice", m.id);
        if (n.type == "diario")
            for (const Note& d : diary_decisions(w, project, n)) to_note(n, "decisão do dia", "no diário do dia", d.id);
    }
    for (const Task& t : tasks(w, project))
        for (const std::string& id : t.notes)
            g.out[id].push_back(link("saída", "agenda", t.entry.title, t.entry.date.br(),
                                     t.entry.done          ? "concluída"
                                     : t.entry.late(today) ? "atrasada"
                                                           : "aberta",
                                     "dia:" + t.entry.date.iso()));
    // Into the notes: the texts that call them or link to their files. The agenda is read above, by its entries.
    for (const Document& d : w.documents(project)) {
        if (g.by_path.count(d.path) || text::starts_with(d.path, "Notae/") || text::starts_with(d.path, "Agenda/") ||
            text::starts_with(d.path, "Scriptorium/Exportacoes/"))
            continue;
        const files::Loaded l = files::load(files::join(root, d.path));
        if (!l.ok()) continue;
        if (scriptorium::manuscript_path(d.path)) try {
                if (const auto record = scriptorium::promotion_record(l.bytes); record && g.note(record->note))
                    g.in[record->note].push_back(link("entrada", "promoção editorial", d.title, d.path,
                                                      "cópia independente", "arquivo:" + d.path));
            } catch (const Error&) {
                // The editorial provenance audit reports malformed records.
            }
        for (const std::string& id : calls(l.bytes)) {
            if (g.note(id))
                g.in[id].push_back(link("entrada", "chamada", d.title, d.path, "ativa", "arquivo:" + d.path));
            else
                g.lost_calls.emplace_back(d.path, id);
        }
        for (const FileLink& f : file_links(l.bytes, files::parent(d.path)))
            if (const auto it = g.by_path.find(f.path); it != g.by_path.end())
                g.in[it->second].push_back(link("entrada", "link", d.title, d.path, "ativa", "arquivo:" + d.path));
    }
    try {
        for (const investigatio::Hypothesis& h : investigatio::hypotheses(w, project))
            for (const std::string& e : investigatio::evidences_of(w, project, h.id))
                if (text::starts_with(e, "nota:") && g.note(e.substr(5)))
                    g.in[e.substr(5)].push_back(link("entrada",
                                                     h.objective_record ? "evidência do objetivo" : "evidência",
                                                     h.title, h.id, h.status, ""));
    } catch (const Error&) {
        // an unreadable Investigatio is said by its own screens
    }
    try {
        std::set<std::string> seen;
        for (const memoria::Card& card : memoria::load(root).cards)
            if (const auto it = g.by_path.find(card.origin); it != g.by_path.end()) {
                const std::string id = card.base.empty() ? card.id : card.base;
                if (seen.insert(it->second + "/" + id).second)
                    g.in[it->second].push_back(
                        link("entrada", "cartão",
                             text::clip(text::lines(card.base.empty() ? card.question : card.text).front(), 60), id,
                             "ativo", ""));
            }
    } catch (const Error&) {}
    return g;
}

// ---------------------------------------------------------------- the commands

Result relate(Context& c, const Arguments& a) {
    const std::string root = project(c);
    Note n = get_managed(root, a.word(0));
    if (a.word(1).empty()) throw UsageError("Uso: notae relaciona <nota> <outra> --tipo <tipo> --motivo <texto>");
    std::string other_project = c.project;
    // Another project only when chosen.
    if (a.has("projeto-alvo")) {
        other_project = check_id(a.get("projeto-alvo"));
        if (!c.workspace.has_project(other_project)) throw Error("Projeto não encontrado: " + other_project + ".");
    }
    const std::string kind = relation_key(a.get("tipo"));
    const std::string written_target = other_project == c.project ? a.word(1) : other_project + "/" + a.word(1);
    Json list = Json::array();
    bool found = false;
    if (const Json* old = n.data.find("relations"); old && old->kind() == Json::Kind::Array)
        for (const Json& r : old->items()) {
            if (r.str("target") == written_target && r.str("type") == kind) {
                found = true;
                if (a.has("remove")) continue;
            }
            list.push(r);
        }
    if (a.has("remove")) {
        // Taking a relation away does not need the other note to exist: it may be the reason.
        if (!found) throw Error("Não há essa relação entre as duas.");
        n.data.set("relations", list);
        save(root, n, "Relação retirada: " + relation_label(kind, false) + " " + written_target);
        record_change(c, "Notae: relação de " + n.id, {metadata(n.id)});
        return changed("Relação retirada: " + n.id + " " + relation_label(kind, false) + " " + written_target + ".");
    }
    const Note other = get(c.workspace, other_project, a.word(1));
    if (other_project == c.project && other.id == n.id) throw Error("Uma nota não se relaciona consigo.");
    if (found) throw Error("A relação já existe; para mudar o motivo, retire-a com --remove e registre-a de novo.");
    const std::string reason = one_line(a.get("motivo"), "Motivo", 500);
    Json r = Json::object()
                 .set("target", written_target)
                 .set("type", kind)
                 .set("author", c.workspace.setting("author"))
                 .set("reason", reason)
                 .set("date", iso_now());
    if (a.has("ancora")) r.set("anchor", one_line(a.get("ancora"), "Âncora", 120));
    const bool own =
        std::none_of(std::begin(kRelations), std::end(kRelations), [&](const Kind& k) { return k.key == kind; });
    const std::string label = own ? one_line(a.get("tipo"), "Tipo da relação", 60) : "";
    if (own) r.set("label", label);
    list.push(std::move(r));
    n.data.set("relations", list);
    save(root, n, "Relação: " + relation_label(kind, false, label) + " " + written_target + " — " + reason);
    record_change(c, "Notae: relação de " + n.id, {metadata(n.id)});
    return changed(n.title + " " + relation_label(kind, false, label) + " " + other.title +
                   ". Lida do outro lado: " + relation_label(kind, true, label) + ".");
}

Result relations_command(Context& c, const Arguments& a) {
    project(c);
    const Note n = get(c.workspace, c.project, a.word(0));
    const std::string want = a.has("tipo") ? relation_key(a.get("tipo")) : "";
    Result r;
    r.heads = {"Relação", "Nota", "Título", "Projeto", "Motivo", "Autoria", "Data"};
    r.json = Json::array();
    for (const Relation& x : relations(c.workspace, c.project, n)) {
        if (!want.empty() && x.kind != want) continue;
        const std::optional<Date> d = Date::parse(x.date.substr(0, 10), Moment::now().date);
        r.rows.push_back({x.label, x.other, x.title, x.project, x.reason, x.author, d ? d->br() : ""});
        r.json.push(Json::object()
                        .set("tipo", x.kind)
                        .set("leitura", x.label)
                        .set("sentido", x.incoming ? "entrada" : "saída")
                        .set("nota", x.other)
                        .set("projeto", x.project)
                        .set("motivo", x.reason)
                        .set("autoria", x.author)
                        .set("data", x.date)
                        .set("ancora", x.anchor));
    }
    if (r.rows.empty()) {
        r.heads.clear();  // nothing to show: the sentence says so, also on a pipe
        r.message = "Nenhuma relação. notae relaciona " + n.id + " <outra> --tipo fundamenta --motivo \"…\"";
    }
    return r;
}

Result links_command(Context& c, const Arguments& a) {
    project(c);
    const Note n = get(c.workspace, c.project, a.word(0));
    const std::vector<Link> rows = link_table(c.workspace, c.project, n, a.has("todos"));
    Result r;
    r.heads = {"Sentido", "Tipo", "Título", "Projeto", "Alvo", "Situação"};
    r.json = Json::array();
    int broken = 0;
    for (const Link& x : rows) {
        r.rows.push_back({x.way, x.kind, x.title, x.project, x.target, x.state});
        r.json.push(Json::object()
                        .set("sentido", x.way)
                        .set("tipo", x.kind)
                        .set("titulo", x.title)
                        .set("projeto", x.project)
                        .set("alvo", x.target)
                        .set("situacao", x.state));
        broken += x.broken;
    }
    if (r.rows.empty()) r.heads.clear();  // the sentence alone, also on a pipe
    r.message = rows.empty()
                    ? n.id + " não tem vínculo nenhum; se é assim de propósito: notae independente " + n.id + "."
                : broken ? text::count(broken, "vínculo quebrado", "vínculos quebrados") + ": notae vinculos confere."
                         : text::count(static_cast<long>(rows.size()), "vínculo", "vínculos") + ".";
    return r;
}

Result audit_command(Context& c, const Arguments&) {
    project(c);
    const Graph g = graph(c.workspace, c.project);
    Result r;
    r.heads = {"Nota", "Constatação", "Caminho", "O que fazer"};
    r.json = Json::array();
    int problems = 0, informative = 0;
    const auto add = [&](const std::string& note, std::string what, std::string path, std::string todo, bool problem) {
        r.json.push(Json::object()
                        .set("nota", note)
                        .set("constatacao", what)
                        .set("caminho", path)
                        .set("acao", todo)
                        .set("problema", problem));
        r.rows.push_back({note, std::move(what), std::move(path), std::move(todo)});
        (problem ? problems : informative) += 1;
    };
    std::map<std::string, std::string> spelling;  // a tag in its plain form → the first way it was written
    std::set<std::string> told_tags;
    for (const Note& n : g.notes) {
        if (n.legacy) continue;
        if (g.unreadable.count(n.id))
            add(n.id, "texto ausente ou ilegível", n.path, "restaure o arquivo; notae adota, se ele mudou de lugar",
                true);
        for (const Link& l : g.out.count(n.id) ? g.out.at(n.id) : std::vector<Link>{}) {
            if (!l.broken) continue;
            if (l.kind == "referência" || l.kind == "citação")
                add(n.id, l.kind + " " + l.state + ": " + l.target, n.path,
                    "restaure a referência na Bibliotheca, ou mude a da nota", true);
            else if (l.kind == "âncora")
                add(n.id,
                    std::string("âncora alterada: ") + l.state.substr(std::string("âncora inválida: ").size()) +
                        (n.data.str("epistemic") == "confirmado" ? "; a confirmação pede conferência" : ""),
                    n.path, "notae ancora " + n.id + " de novo, na versão certa", true);
            else if (l.kind == "arquivo" || l.kind == "captura")
                add(n.id, "link quebrado: " + l.target, n.path,
                    "notae vinculos corrige " + n.id + " " + l.target + " <novo>", true);
            else if (l.project != c.project)
                add(n.id, l.kind + " " + l.project + "/" + l.target + ": " + l.state, n.path,
                    "notae relaciona " + n.id + " " + l.target + " --projeto-alvo " + l.project + " --remove", true);
            else
                add(n.id, l.kind + " para nota " + l.state + ": " + l.target, n.path,
                    "notae vinculos corrige " + n.id + " " + l.target + " <outra>", true);
        }
        if (g.calls.count(n.id))
            for (const std::string& id : g.calls.at(n.id))
                add(n.id, "chamada dentro de uma nota: {{notae:" + id + "}}", n.path,
                    "a composição não expande chamadas aninhadas; leve o texto para a nota", true);
        for (const std::string& t : text::split(n.tags, ',')) {
            const std::string tag = text::trim(t);
            if (tag.empty()) continue;
            const auto [it, fresh] = spelling.emplace(text::plain(tag), tag);
            if (!fresh && it->second != tag && told_tags.insert(text::plain(tag)).second)
                add(n.id, "etiqueta escrita de dois modos: " + it->second + " e " + tag, n.path,
                    "notae altera " + n.id + " --etiquetas, com uma só grafia", true);
        }
        // An orphan is not an error: said, unless the person said the note stands alone.
        const bool alone =
            (!g.out.count(n.id) || g.out.at(n.id).empty()) && (!g.in.count(n.id) || g.in.at(n.id).empty());
        if (alone && !n.archived)
            add(n.id, n.data.flag("independent") ? "independente: sem vínculos, de propósito" : "órfã: sem vínculos",
                n.path, n.data.flag("independent") ? "" : "relacione-a, ou notae independente " + n.id, false);
    }
    for (const auto& [document, id] : g.lost_calls)
        add("", "chamada para nota ausente: {{notae:" + id + "}}", document, "corrija a chamada no texto", true);
    // Cycles of calls: a note that, through others, calls itself; the composition refuses them.
    std::set<std::string> told;
    for (const auto& [start, next] : g.calls) {
        std::vector<std::string> path = {start};
        std::set<std::string> seen;
        const std::function<bool(const std::string&)> walk = [&](const std::string& at) -> bool {
            const auto it = g.calls.find(at);
            if (it == g.calls.end()) return false;
            for (const std::string& n : it->second) {
                if (n == start) return true;
                if (!seen.insert(n).second) continue;
                path.push_back(n);
                if (walk(n)) return true;
                path.pop_back();
            }
            return false;
        };
        if (!walk(start)) continue;
        std::vector<std::string> members = path;
        std::sort(members.begin(), members.end());
        if (told.insert(text::join(members, ",")).second)
            add(start, "ciclo de chamadas: " + text::join(path, " → ") + " → " + start, "",
                "desfaça uma das chamadas; a composição recusa o ciclo", true);
    }
    if (r.rows.empty()) r.heads.clear();  // the sentence alone, also on a pipe
    r.status = problems ? 1 : 0;
    r.findings = problems || informative;
    r.message = r.rows.empty() ? "Vínculos conferidos: nada a dizer."
                : problems     ? text::count(problems, "problema", "problemas") + " e " +
                                 text::count(informative, "aviso", "avisos") + "; uma órfã é dita, não é erro."
                           : text::count(informative, "aviso", "avisos") + "; uma órfã é dita, não é erro.";
    return r;
}

Result independent_command(Context& c, const Arguments& a) {
    const std::string root = project(c);
    Note n = get_managed(root, a.word(0));
    const bool off = a.has("remove");
    if (n.data.flag("independent") != off)
        throw Error(off ? n.id + " não estava marcada como independente." : n.id + " já é independente.");
    if (off)
        n.data.erase("independent");
    else
        n.data.set("independent", true);
    save(root, n, off ? "Deixa de ser independente" : "Independente: sem vínculos de propósito");
    record_change(c, "Notae: " + n.id + (off ? " deixa de ser independente" : " independente"), {metadata(n.id)});
    return changed(off ? n.id + " volta a ser dita órfã quando não tiver vínculos."
                       : n.id + " fica de pé sozinha: a auditoria não a diz órfã.");
}

Result fix_command(Context& c, const Arguments& a) {
    const std::string root = project(c);
    Note n = get_managed(root, a.word(0));
    const std::string from = a.word(1), to = a.word(2);
    if (from.empty() || to.empty())
        throw UsageError("Uso: notae vinculos corrige <nota> <destino antigo> <destino novo>");
    Result r;
    r.heads = {"Onde", "Antes", "Depois"};
    // A link of the record: an identifier, replaced by another note's.
    std::vector<std::string> ids = links(n);
    bool in_record = std::find(ids.begin(), ids.end(), from) != ids.end();
    for (const Written& w : written(n)) in_record = in_record || w.target == from;
    if (in_record) {
        const Note other = get_managed(root, to);
        if (other.id == n.id) throw Error("Uma nota não se vincula consigo.");
        r.rows.push_back({metadata(n.id), from, other.id});
        if (!a.has("confirmar")) {
            r.message = "O vínculo do registro passaria de " + from + " para " + other.id + ". Repita com --confirmar.";
            return r;
        }
        Json kept = Json::array();
        for (const std::string& id : ids)
            if (id != other.id) kept.push(id == from ? other.id : id);
        n.data.set("links", kept);
        Json relations = Json::array();
        if (const Json* old = n.data.find("relations"); old && old->kind() == Json::Kind::Array)
            for (Json x : old->items()) {
                if (x.str("target") == from) x.set("target", other.id);
                relations.push(std::move(x));
            }
        if (n.data.find("relations")) n.data.set("relations", relations);
        save(root, n, "Vínculo corrigido: " + from + " → " + other.id);
        record_change(c, "Notae: vínculo corrigido em " + n.id, {metadata(n.id)});
        r.changed = true;
        r.message = "Vínculo corrigido: " + from + " → " + other.id + ".";
        return r;
    }
    // A link in the text: the file it points to.
    if (!files::exists(files::join(root, to)) || resolve("", to) != to)
        throw Error("O destino novo não existe: " + to + ".");
    const std::string path = safe(root, n.path);
    const files::Loaded before = files::load_for_change(path);
    if (!before.ok()) throw Error(n.path + " não pôde ser lido: " + before.reason() + ".");
    int count = 0;
    const std::string after = relinked(before.bytes, files::parent(n.path), from, to, &count);
    if (!count) throw Error(n.path + " não tem link para " + from + ".");
    const std::vector<std::string> old_lines = text::split(before.bytes, '\n'), new_lines = text::split(after, '\n');
    for (size_t i = 0; i < old_lines.size() && i < new_lines.size(); ++i)
        if (old_lines[i] != new_lines[i])
            r.rows.push_back({"linha " + std::to_string(i + 1), text::clip(text::trim(old_lines[i]), 70),
                              text::clip(text::trim(new_lines[i]), 70)});
    if (!a.has("confirmar")) {
        r.message =
            text::count(count, "link mudaria", "links mudariam") + " em " + n.path + ". Repita com --confirmar.";
        return r;
    }
    files::replace(path, after, before);
    record_change(c, "Notae: link corrigido em " + n.id, {n.path});
    r.changed = true;
    r.message = text::count(count, "link corrigido", "links corrigidos") + " em " + n.path + ".";
    return r;
}

// Moving a note (NOT-001): its identifier stays, and every link to its file is written again, in one operation.
Result move_command(Context& c, const Arguments& a) {
    const std::string root = project(c);
    const Note n = get_managed(root, a.word(0));
    if (n.missing) throw Error("O texto de " + n.id + " não está no lugar; restaure-o antes de movê-lo.");
    const std::string to = a.word(1);
    if (to.empty()) throw UsageError("Uso: notae move <nota> <novo caminho>");
    if (resolve("", to) != to || !text::starts_with(to, "Notae/") || text::starts_with(to, "Notae/Registros/") ||
        text::starts_with(to, "Notae/Versoes/") || text::starts_with(to, "Notae/Resultados/") ||
        text::starts_with(to, "Notae/Diario/"))
        throw Error("O novo caminho fica em Notae, fora de Registros, Versoes, Resultados e Diario.");
    if (files::extension(to) != files::extension(n.path))
        throw Error("O formato não muda: mantenha " + files::extension(n.path) + ".");
    if (to == n.path) throw Error("A nota já está em " + to + ".");
    if (!n.reference.empty() && !text::starts_with(to, "Notae/Referencias/" + n.reference + "/"))
        throw Error("Uma nota de @" + n.reference + " fica em Notae/Referencias/" + n.reference + "/.");
    const std::string target = safe(root, to);
    if (files::exists(target) || files::is_link(target)) throw Error("Já existe " + to + ".");
    // What changes: the text in its new place (its own relative links written again), the record, and every text
    // of the project that links to the old place.
    const files::Loaded body = files::load_for_change(safe(root, n.path));
    if (!body.ok()) throw Error(n.path + " não pôde ser lido: " + body.reason() + ".");
    // Its own relative links: each one resolved from the old folder, written again from the new one.
    std::string moved = body.bytes;
    std::vector<FileLink> own = file_links(body.bytes, files::parent(n.path));
    std::sort(own.begin(), own.end(), [](const FileLink& x, const FileLink& y) { return x.start > y.start; });
    for (const FileLink& l : own)
        if (files::exists(files::join(root, l.path)))
            moved.replace(l.start, l.size, files::relative(files::parent(to), l.path));
    struct Change {
        std::string path, content;
        files::Loaded before;
        int links = 0;
    };
    std::vector<Change> changes;
    std::set<std::string> texts;
    for (const Document& d : c.workspace.documents(c.project)) texts.insert(d.path);
    for (const Note& other : list(c.workspace, c.project)) texts.insert(other.path);
    Agenda agenda(root);
    agenda.load();
    for (const Entry& e : agenda.entries()) texts.insert(e.path);
    texts.erase(n.path);
    for (const std::string& p : texts) {
        if (text::starts_with(p, "Scriptorium/Exportacoes/") || text::starts_with(p, "Notae/Versoes/")) continue;
        const std::string full = files::join(root, p);
        files::Loaded before = files::load_for_change(full);
        if (!before.ok()) continue;
        int count = 0;
        std::string after = relinked(before.bytes, files::parent(p), n.path, to, &count);
        // A card learned from the note names it by its path.
        if (text::starts_with(p, "Memoria/"))
            for (const std::string& line : text::split(after.empty() ? before.bytes : after, '\n'))
                if (text::starts_with(text::trim(line), ":ORIGEM:") &&
                    text::trim(text::trim(line).substr(8)) == n.path) {
                    if (after.empty()) after = before.bytes;
                    const size_t at = after.find(line);
                    after.replace(at, line.size(), line.substr(0, line.size() - n.path.size()) + to);
                    ++count;
                }
        if (count) changes.push_back({p, std::move(after), std::move(before), count});
    }
    Result r;
    r.heads = {"Arquivo", "Links"};
    r.rows.push_back({n.path + " → " + to, "o texto da nota"});
    for (const Change& ch : changes) r.rows.push_back({ch.path, std::to_string(ch.links)});
    if (!a.has("confirmar")) {
        r.message = n.id + " passaria a " + to + "; " +
                    (changes.empty() ? std::string("nenhum outro texto tem link para ela")
                                     : text::count(static_cast<long>(changes.size()), "texto tem", "textos têm") +
                                           " link para ela e seria corrigido") +
                    ". O identificador não muda. Repita com --confirmar.";
        return r;
    }
    Json data = n.data;
    data.set("path", to);
    Transaction t("Notae: " + n.id + " movida para " + to, c.project);
    files::make_directories(files::parent(target));
    t.write(target, moved, files::load_for_change(target));
    const std::string record = safe(root, metadata(n.id));
    t.write(record, with_event(data, "Movida de " + n.path + " para " + to), files::load_for_change(record, 16u << 20));
    std::vector<std::string> touched = {n.path, to, metadata(n.id)};
    for (Change& ch : changes) {
        t.write(files::join(root, ch.path), std::move(ch.content), ch.before);
        touched.push_back(ch.path);
    }
    t.commit();
    std::string left;
    try {
        files::remove_file(safe(root, n.path));
    } catch (const Error& e) {
        left = " O arquivo antigo ficou em " + n.path + ": " + e.what();
    }
    record_change(c, "Notae: " + n.id + " movida para " + to, touched);
    r.changed = true;
    r.message =
        n.id + " está em " + to +
        (changes.empty()
             ? "."
             : "; " + text::count(static_cast<long>(changes.size()), "texto corrigido", "textos corrigidos") + ".") +
        left;
    return r;
}

Result compare_command(Context& c, const Arguments& a) {
    const std::string root = project(c);
    const Note n = get_managed(root, a.word(0));
    if (a.word(1).empty()) throw UsageError("Uso: notae versao compara <nota> <versão> [outra versão|atual]");
    const auto text_of = [&](const std::string& which, std::string& label) -> std::string {
        if (which == "atual") {
            label = "atual";
            return read_body(root, n);
        }
        if (const Json* list = n.data.find("snapshots"))
            for (const Json& v : list->items())
                if (v.str("id") == which) {
                    const std::string path = v.str("path");
                    if (path != "Notae/Versoes/" + n.id + "/" + check_id(which) + files::extension(n.path))
                        throw Error("Caminho de versão inválido.");
                    const std::string body = files::read(safe(root, path), 2u << 20);
                    if (digest(body) != v.str("sha256"))
                        throw Error("A versão " + which +
                                    " não confere com o SHA-256 registrado; comparação recusada.");
                    const std::optional<Date> d = Date::parse(v.str("date").substr(0, 10), Moment::now().date);
                    label = which + " (" + (d ? d->br() : v.str("date")) + ", " + v.str("label") + ")";
                    return body;
                }
        throw Error("Versão não encontrada: " + which + ". notae versao lista " + n.id + ".");
    };
    std::string from_label, to_label;
    const std::string first = text_of(a.word(1), from_label), second = text_of(a.word(2, "atual"), to_label);
    const std::vector<diff::Line> lines = diff::lines(first, second);
    int added = 0, removed = 0;
    for (const diff::Line& l : lines) {
        added += l.op == '+';
        removed += l.op == '-';
    }
    Result r;
    r.text = "--- " + from_label + "  SHA-256 " + digest(first).substr(0, 16) + "\n+++ " + to_label + "  SHA-256 " +
             digest(second).substr(0, 16) + "\n" + diff::unified(lines, 3);
    const auto said = [](int n, const char* one, const char* many) {
        return n == 0 ? std::string("nenhuma ") + one
                      : text::count(n, std::string("linha ") + one, std::string("linhas ") + many);
    };
    r.message = !added && !removed ? "Os dois textos são iguais."
                : !removed         ? said(added, "entrou", "entraram") + " e nenhuma saiu."
                : !added           ? said(removed, "saiu", "saíram") + " e nenhuma entrou."
                                   : said(removed, "saiu", "saíram") + " e " + said(added, "entrou", "entraram") + ".";
    r.json = Json::object()
                 .set("de", from_label)
                 .set("para", to_label)
                 .set("sha256_de", digest(first))
                 .set("sha256_para", digest(second))
                 .set("entraram", added)
                 .set("sairam", removed)
                 .set("diferenca", diff::unified(lines, 3));
    return r;
}

Result queue_command(Context& c, const Arguments& a) {
    const std::string root = project(c);
    const Date today = Moment::now().date;
    std::set<std::string> wanted;
    for (const std::string& s : text::split(a.get("estado", "hipotese,em-verificacao,especulacao"), ','))
        if (!text::trim(s).empty()) wanted.insert(text::slug(text::trim(s)));
    int days = 30;
    if (a.has("dias")) {
        const std::string typed = a.get("dias");
        if (typed.empty() || typed.size() > 5 || typed.find_first_not_of("0123456789") != std::string::npos)
            throw UsageError("Dias: um número de 0 a 36500.");
        days = std::stoi(typed);
        if (days > 36500) throw UsageError("Dias: um número de 0 a 36500.");
    }
    std::set<std::string> in_chapter;
    if (a.has("capitulo")) {
        const files::Loaded l = files::load(safe(root, a.get("capitulo")));
        if (!l.ok()) throw Error("Texto não encontrado: " + a.get("capitulo") + ".");
        for (const std::string& id : calls(l.bytes)) in_chapter.insert(id);
    }
    std::set<std::string> anchors;
    for (const bib::BrokenAnchor& b : bib::broken_anchors(c.workspace, c.project)) anchors.insert(b.note);
    Result r;
    r.heads = {"Nota", "Título", "Estado", "Desde", "Dias", "Por quê"};
    r.json = Json::array();
    struct Row {
        int age;
        std::vector<std::string> cells;
    };
    std::vector<Row> rows;
    for (const Note& n : managed_notes(c.workspace, c.project)) {
        if (n.archived) continue;
        if (a.has("etiqueta") && text::plain(n.tags).find(text::plain(a.get("etiqueta"))) == std::string::npos)
            continue;
        if (a.has("capitulo") && !in_chapter.count(n.id)) continue;
        // Since when: the last change of state in the history of the note, or its creation.
        std::string since = n.created;
        if (const Json* events = n.data.find("events"); events && events->kind() == Json::Kind::Array)
            for (const Json& e : events->items())
                if (text::starts_with(e.str("action"), "Estado epistêmico:")) since = e.str("date");
        const std::optional<Date> d = since.size() >= 10 ? Date::parse(since.substr(0, 10), today) : std::nullopt;
        const int age = d ? today - *d : 0;
        std::string why;
        const bool confirmed = n.data.str("epistemic") == "confirmado";
        if (confirmed && n.epistemic != "confirmado")
            why = "confirmada, e o texto mudou desde então";
        else if (confirmed && anchors.count(n.id))
            why = "confirmada, e a evidência ancorada mudou";
        else if (wanted.count(n.epistemic) && age >= days)
            why = state_label(n.epistemic) + " há " + text::count(age, "dia", "dias");
        if (why.empty()) continue;
        rows.push_back({age, {n.id, n.title, state_label(n.epistemic), d ? d->br() : "", std::to_string(age), why}});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) { return x.age > y.age; });
    for (Row& x : rows) {
        r.json.push(Json::object()
                        .set("nota", x.cells[0])
                        .set("estado", x.cells[2])
                        .set("dias", x.age)
                        .set("motivo", x.cells[5]));
        r.rows.push_back(std::move(x.cells));
    }
    if (r.rows.empty()) r.heads.clear();  // the sentence alone, also on a pipe
    r.message = r.rows.empty()
                    ? "Nada a rever com esses critérios."
                    : text::count(static_cast<long>(r.rows.size()), "afirmação a rever", "afirmações a rever") +
                          ". A classificação é sua: notae estado <nota> <estado> --motivo \"…\".";
    return r;
}

Result index_groups(Context& c, const Arguments& a) {
    const std::string root = project(c);
    const Note index = get_managed(root, a.word(0));
    if (index.type != "indice") throw Error(index.id + " não é um índice vivo.");
    const std::string by = text::plain(a.get("agrupar", "etiqueta"));
    if (by != "etiqueta" && by != "periodo" && by != "relacao")
        throw UsageError("Agrupar: etiqueta, periodo ou relacao.");
    const std::vector<Note> members = index_members(c.workspace, c.project, index);
    std::map<std::string, std::vector<const Note*>> groups;
    for (const Note& m : members) {
        if (by == "etiqueta") {
            bool any = false;
            for (const std::string& t : text::split(m.tags, ','))
                if (!text::trim(t).empty()) {
                    groups[text::trim(t)].push_back(&m);
                    any = true;
                }
            if (!any) groups["sem etiqueta"].push_back(&m);
        } else if (by == "periodo") {
            const std::string date = !m.diary.empty() ? m.diary : m.created;
            groups[date.size() >= 7 ? date.substr(0, 7) : "sem data"].push_back(&m);
        } else {
            bool any = false;
            for (const Relation& x : relations(c.workspace, c.project, m)) {
                groups[x.label + " " + x.other].push_back(&m);
                any = true;
            }
            if (!any) groups["sem relação"].push_back(&m);
        }
    }
    Result r;
    r.heads = {"Grupo", "Nota", "Título", "Estado"};
    for (const auto& [name, list] : groups)
        for (const Note* m : list) r.rows.push_back({name, m->id, m->title, state_label(m->epistemic)});
    r.message = text::count(static_cast<long>(members.size()), "nota", "notas") + " em " +
                text::count(static_cast<long>(groups.size()), "grupo", "grupos") + ".";
    return r;
}

// ---------------------------------------------------------------- models (NOT-005)

constexpr std::string_view kFields[] = {"titulo",     "data",      "data_iso", "autoria", "tipo",
                                        "referencia", "etiquetas", "pagina",   "projeto"};
constexpr std::string_view kModels = "Templates/Notae";
constexpr uintmax_t kModelLimit = 256 * 1024;

std::string format_of(std::string_view extension) {
    return extension == ".org" ? "org" : extension == ".md" ? "markdown" : extension == ".tex" ? "latex" : "";
}
std::string extension_of(std::string_view format) {
    return format == "org" ? ".org" : format == "markdown" ? ".md" : ".tex";
}
std::string type_line(std::string_view format, std::string_view type) {
    const std::string t(type);
    return format == "org"        ? "#+STUDIUM_MODELO_TIPO: " + t
           : format == "markdown" ? "<!-- STUDIUM_MODELO_TIPO: " + t + " -->"
                                  : "% STUDIUM_MODELO_TIPO: " + t;
}

// The fields a text names between {{ and }}, in order, as written.
std::vector<std::string> named_fields(std::string_view body) {
    std::vector<std::string> out;
    for (size_t i = body.find("{{"); i != std::string_view::npos; i = body.find("{{", i + 2)) {
        const size_t end = body.find("}}", i + 2);
        if (end == std::string_view::npos) break;
        const std::string_view inside = body.substr(i + 2, end - i - 2);
        if (inside.find('\n') == std::string_view::npos) out.push_back(text::trim(inside));
    }
    return out;
}

Model read_model(const std::string& name, const std::string& file, const std::string& format, const std::string& raw) {
    Model m{name, "", format, file, "", ""};
    if (!text::valid_utf8(raw) || raw.find('\0') != std::string::npos) {
        m.problem = "não é texto UTF-8";
        return m;
    }
    // The type the model declares in one of its first lines; the line itself is not part of the notes.
    std::string declared;
    std::vector<std::string> lines = text::split(raw, '\n');
    for (size_t i = 0; i < lines.size() && i < 5; ++i) {
        const std::string t = text::trim(lines[i]);
        const size_t at = t.find("STUDIUM_MODELO_TIPO:");
        if (at == std::string::npos || at > 5) continue;
        std::string value = text::trim(t.substr(at + 20));
        if (value.ends_with("-->")) value = text::trim(value.substr(0, value.size() - 3));
        declared = value;
        lines.erase(lines.begin() + static_cast<long>(i));
        break;
    }
    m.text = text::join(lines, "\n");
    if (is_type(name)) {
        m.type = name;
        if (!declared.empty() && declared != name)
            m.problem = "o modelo de " + name + " declara outro tipo, " + declared;
    } else {
        m.type = declared.empty() ? "nota" : declared;
        if (!is_type(m.type))
            m.problem = "tipo desconhecido: " + m.type + " (notae tipos)";
        else if (m.type == "diario" || m.type == "indice" || m.type == "decisao")
            m.problem = "diário, índice e decisão têm comandos próprios";
    }
    if (m.problem.empty())
        for (const std::string& f : named_fields(m.text))
            if (std::find(std::begin(kFields), std::end(kFields), f) == std::end(kFields)) {
                m.problem = text::starts_with(f, "notae:") ? "uma chamada {{" + f + "}} não cabe num modelo"
                                                           : "campo desconhecido: {{" + f + "}}";
                break;
            }
    return m;
}

std::string latex_escaped(std::string_view value) {
    std::string out;
    for (const char ch : value) switch (ch) {
            case '\\': out += "\\textbackslash{}"; break;
            case '{':
            case '}':
            case '$':
            case '&':
            case '#':
            case '_':
            case '%': out += '\\', out += ch; break;
            case '^': out += "\\textasciicircum{}"; break;
            case '~': out += "\\textasciitilde{}"; break;
            default: out += ch;
        }
    return out;
}

}  // namespace

std::vector<Model> person_models(const Workspace& w) {
    std::vector<Model> out;
    const std::string folder = files::join(w.root(), std::string(kModels));
    if (!files::is_directory(folder)) return out;
    for (const files::Entry& e : files::list(folder)) {
        const std::string format = format_of(files::extension(e.name));
        if (format.empty() || e.directory) continue;
        const std::string name = files::stem(e.name), file = std::string(kModels) + "/" + e.name;
        Model m{name, "", format, file, "", ""};
        if (e.link)
            m.problem = "vínculo simbólico: o Studium não o segue";
        else if (!e.regular)
            m.problem = "não é um arquivo comum";
        else if (text::slug(name) != name)
            m.problem = "nome: letras minúsculas sem acento, números e hífens";
        else if (e.size > kModelLimit)
            m.problem = "acima de 256 KiB";
        else {
            const files::Loaded l = files::load(files::join(folder, e.name), kModelLimit);
            if (!l.ok())
                m.problem = "ilegível: " + l.reason();
            else
                m = read_model(name, file, format, l.bytes);
        }
        out.push_back(std::move(m));
    }
    std::sort(out.begin(), out.end(), [](const Model& a, const Model& b) { return a.file < b.file; });
    return out;
}

std::optional<Model> type_model(const Workspace& w, std::string_view type, std::string_view format) {
    for (Model& m : person_models(w))
        if (m.name == type && m.format == format) {
            if (!m.problem.empty())
                throw Error("O seu modelo " + m.file + " não pode ser usado: " + m.problem +
                            ". Corrija-o, ou use --texto; nenhuma nota foi criada.");
            return std::move(m);
        }
    return std::nullopt;
}

Model named_model(const Workspace& w, std::string_view name, std::string_view format) {
    const std::string wanted = text::trim(name);
    std::vector<Model> found;
    for (Model& m : person_models(w))
        if (m.name == wanted && (format.empty() || m.format == format)) found.push_back(std::move(m));
    if (found.empty()) {
        if (is_type(wanted)) {
            const std::string f = format.empty() ? "org" : std::string(format);
            return {wanted, wanted, f, "", builtin_body(wanted, f), ""};
        }
        throw Error("Modelo não encontrado: " + wanted + (format.empty() ? "" : " em " + format_label(format)) +
                    ". Consulte notae modelos.");
    }
    if (found.size() > 1)
        throw UsageError("O modelo " + wanted + " existe em mais de um formato: escolha com --formato.");
    if (!found.front().problem.empty())
        throw Error("O modelo " + found.front().file + " não pode ser usado: " + found.front().problem +
                    ". Nenhuma nota foi criada.");
    return std::move(found.front());
}

std::string fill(const Model& m, const std::map<std::string, std::string>& fields) {
    std::string out;
    const std::string& t = m.text;
    size_t at = 0;
    for (size_t i = t.find("{{"); i != std::string::npos; i = t.find("{{", i)) {
        const size_t end = t.find("}}", i + 2);
        if (end == std::string::npos) break;
        const std::string inside = text::trim(std::string_view(t).substr(i + 2, end - i - 2));
        const auto it = fields.find(inside);
        if (it == fields.end() || inside.find('\n') != std::string::npos) {
            i += 2;
            continue;
        }
        out += t.substr(at, i - at);
        out += m.format == "latex" ? latex_escaped(it->second) : it->second;
        at = i = end + 2;
    }
    out += t.substr(at);
    if (!out.empty() && out.back() != '\n') out += '\n';
    return out;
}

std::string decision_due(const std::string& root, const Note& n, Date due) {
    Agenda agenda(root);
    agenda.load();
    const std::string title = "Rever a decisão: " + n.title;
    for (const Entry& e : agenda.entries())
        if (!e.done && e.title == title &&
            std::find(e.note_links.begin(), e.note_links.end(), n.id) != e.note_links.end()) {
            if (e.date != due) agenda.move(e, due);
            return e.path;
        }
    NewEntry e;
    e.kind = EntryKind::Task;
    e.title = title;
    e.date = due;
    const std::string relative = files::relative(safe(root, "Agenda"), safe(root, n.path));
    if (relative.find_first_of("[]\r\n") != std::string::npos) throw Error("Caminho incompatível com vínculo Org.");
    e.note = "[[file:" + relative + "][Notae: " + n.id + "]]";
    agenda.add(e);
    return std::string(Agenda::kFile);
}

std::vector<std::pair<std::string, std::string>> mirrors_using(const std::string& root, const std::string& id) {
    std::vector<std::pair<std::string, std::string>> out;
    const std::function<void(const std::string&, int)> walk = [&](const std::string& dir, int depth) {
        if (depth > 16) return;
        for (const files::Entry& e : files::list(files::join(root, dir))) {
            if (e.link) continue;
            const std::string p = dir + "/" + e.name;
            if (e.directory) {
                walk(p, depth + 1);
                continue;
            }
            if (!e.regular || !e.name.ends_with(".notae.json")) continue;
            try {
                const Json j = Json::parse(files::read(files::join(root, p), 1 << 20));
                if (const Json* notes = j.find("notas"))
                    for (const Json& x : notes->items())
                        if (x.str("id") == id) out.emplace_back(j.str("target"), x.str("sha256"));
            } catch (const std::exception&) {
                // an unreadable manifest is said by notae verifica
            }
        }
    };
    if (files::is_directory(files::join(root, "Scriptorium/Exportacoes"))) walk("Scriptorium/Exportacoes", 0);
    return out;
}

std::string relation_label(std::string_view kind, bool incoming, std::string_view written) {
    for (const Kind& k : kRelations)
        if (kind == k.key) return std::string(incoming ? k.reverse : k.label);
    const std::string own = written.empty() ? std::string(kind) : std::string(written);
    return incoming ? own + " (recebida)" : own;
}

std::vector<Relation> relations(const Workspace& w, const std::string& project, const Note& n) {
    std::vector<Relation> out;
    for (const Written& r : written(n)) {
        Relation x;
        x.kind = r.kind;
        x.label = relation_label(r.kind, false, r.label);
        const size_t slash = r.target.find('/');
        x.project = slash == std::string::npos ? project : r.target.substr(0, slash);
        x.other = slash == std::string::npos ? r.target : r.target.substr(slash + 1);
        try {
            x.title = get(w, x.project, x.other).title;
        } catch (const Error&) {
            x.title = "(nota ausente)";
        }
        x.author = r.author;
        x.reason = r.reason;
        x.date = r.date;
        x.anchor = r.anchor;
        out.push_back(std::move(x));
    }
    for (const Note& other : managed_notes(w, project)) {
        if (other.id == n.id) continue;
        for (const Written& r : written(other))
            if (r.target == n.id)
                out.push_back({r.kind, relation_label(r.kind, true, r.label), other.id, other.title, project, r.author,
                               r.reason, r.date, r.anchor, true});
    }
    return out;
}

std::vector<Link> link_table(const Workspace& w, const std::string& project, const Note& n, bool other_projects) {
    Graph g = graph(w, project);
    std::vector<Link> rows = g.out[n.id];
    for (Link& l : g.in[n.id]) rows.push_back(std::move(l));
    if (other_projects)
        for (const Project& p : w.projects()) {
            if (p.id == project) continue;
            for (const Note& other : managed_notes(w, p.id))
                for (const Written& r : written(other))
                    if (r.target == project + "/" + n.id) {
                        Link l{"entrada",   relation_label(r.kind, true, r.label),
                               other.title, p.id,
                               other.id,    other.missing ? "texto ausente" : other.archived ? "arquivada" : "ativa",
                               ""};
                        rows.push_back(std::move(l));
                    }
        }
    return rows;
}

namespace {

Result models_command(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Modelo", "Tipo", "Formato", "Origem", "Situação"};
    r.json = Json::array();
    const std::vector<Model> mine = person_models(c.workspace);
    for (const auto& [key, label] : types()) {
        if (key == "decisao") continue;  // the text of a decision is made from its fields
        std::vector<std::string> own;
        for (const Model& m : mine)
            if (m.name == key) own.push_back(m.format);
        r.rows.push_back({key, label, "Org, Markdown, LaTeX",
                          own.empty() ? "Studium" : "Studium; o seu em " + text::join(own, ", "), ""});
    }
    for (const Model& m : mine) {
        r.rows.push_back({m.name, m.type.empty() ? "" : type_label(m.type), format_label(m.format), m.file,
                          m.problem.empty() ? "pode ser usado" : m.problem});
        r.json.push(Json::object()
                        .set("nome", m.name)
                        .set("tipo", m.type)
                        .set("formato", m.format)
                        .set("arquivo", m.file)
                        .set("problema", m.problem));
    }
    r.message = "Os seus ficam em " + shown(c.workspace, kModels) + "; notae modelo copia <tipo> começa um.";
    return r;
}

Result model_copy(Context& c, const Arguments& a) {
    const std::string source = text::trim(a.word(0));
    if (source.empty()) throw UsageError("Uso: notae modelo copia <tipo ou modelo> [--como <nome>]");
    std::string format = a.has("formato") ? a.get("formato") : "";
    if (!format.empty() && format != "org" && format != "markdown" && format != "latex")
        throw UsageError("Formato: org, markdown ou latex.");
    // The source: a model of the person, as it is (even one that cannot be used), or the Studium's for a type.
    std::optional<Model> from;
    for (Model& m : person_models(c.workspace))
        if (m.name == source && (format.empty() || m.format == format)) {
            if (from) throw UsageError("O modelo " + source + " existe em mais de um formato: escolha com --formato.");
            from = std::move(m);
        }
    if (!from) {
        if (!is_type(source) || source == "decisao")
            throw Error("Modelo não encontrado: " + source + ". Consulte notae modelos.");
        const std::string f = format.empty() ? "org" : format;
        from = Model{source, source, f, "", builtin_body(source, f), ""};
    }
    const std::string name = a.has("como") ? text::slug(a.get("como")) : from->name;
    if (name.empty() || name.size() > 60) throw UsageError("Nome do modelo: letras, números e hífens, até 60.");
    if (!from->file.empty() && name == from->name)
        throw Error("O modelo " + from->file + " já é seu: diga --como <outro nome>.");
    if (is_type(name) && name != from->type)
        throw Error("Um modelo com o nome de um tipo faz notas desse tipo; " + from->name + " faz notas de " +
                    from->type + ". Escolha outro --como.");
    if (name == "decisao") throw Error("O texto de uma decisão é feito dos seus campos.");
    const std::string relative = std::string(kModels) + "/" + name + extension_of(from->format);
    const std::string path = files::safe(c.workspace.root(), relative);
    if (files::exists(path) || files::is_link(path))
        throw Error("Já existe " + relative + ": edite-o, ou escolha outro --como.");
    std::string body = from->text;
    if (!body.empty() && body.back() != '\n') body += '\n';
    if (!is_type(name)) body = type_line(from->format, from->type) + "\n" + body;
    files::make_directories(files::parent(path));
    files::write_new(path, body);
    Result r = changed("Modelo copiado para " + shown(c.workspace, relative) + ". Edite-o: as notas novas de " + name +
                       " o usam, e as que já existem não mudam." +
                       (from->problem.empty() ? "" : " O original não pode ser usado: " + from->problem + "."));
    if (a.has("editar")) r.edit = path;
    return r;
}

Result model_show(Context& c, const Arguments& a) {
    const std::string name = text::trim(a.word(0));
    const std::string format = a.has("formato") ? a.get("formato") : "";
    for (const Model& m : person_models(c.workspace))
        if (m.name == name && (format.empty() || m.format == format)) {
            Result r;
            r.text = m.text;
            r.message = m.file + ", notas de " + (m.type.empty() ? "tipo indefinido" : type_label(m.type)) + ": " +
                        (m.problem.empty() ? "pode ser usado." : "não pode ser usado, " + m.problem + ".");
            r.status = m.problem.empty() ? 0 : 1;
            r.findings = !m.problem.empty();
            return r;
        }
    if (!is_type(name)) throw Error("Modelo não encontrado: " + name + ". Consulte notae modelos.");
    Result r;
    r.text = builtin_body(name, format.empty() ? "org" : format);
    r.message = "O modelo do Studium para " + type_label(name) + "; notae modelo copia " + name + " faz um seu.";
    return r;
}

// One line of the text of a decision, written by notae decisao: changed only while it is still as written there.
bool rewrite_line(std::string& body, const std::string& label, const std::string& was, const std::string& now) {
    std::vector<std::string> lines = text::split(body, '\n');
    for (std::string& line : lines)
        if (line == label + ": " + was) {
            line = label + ": " + now;
            body = text::join(lines, "\n");
            return true;
        }
    return false;
}

Result decision_change(Context& c, const Arguments& a) {
    const std::string root = project(c);
    const Note n = get_managed(root, a.word(0));
    if (n.type != "decisao") throw Error(n.id + " não é uma decisão.");
    Json d = n.data.find("decision") ? *n.data.find("decision") : Json::object();
    struct Field {
        const char *option, *field, *label;
        bool id;
    };
    constexpr Field kChanges[] = {{"motivo", "reason", "Motivo", false},
                                  {"alternativas", "alternatives", "Alternativas", false},
                                  {"hipotese", "hypothesis", "Hipótese", true},
                                  {"objetivo", "objective", "Objetivo", true},
                                  {"experimento", "experiment", "Experimento", true}};
    std::vector<std::string> said;
    std::vector<std::tuple<std::string, std::string, std::string>> lines;  // label, before, after
    for (const Field& f : kChanges) {
        if (!a.has(f.option)) continue;
        std::string value = f.id ? text::upper(text::trim(a.get(f.option))) : one_line(a.get(f.option), f.label, 1000);
        if (f.id && (value.empty() || value.size() > 24 ||
                     value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string::npos))
            throw UsageError("--" + std::string(f.option) + ": um identificador do Investigatio, como H01.");
        if (d.str(f.field) == value) continue;
        lines.emplace_back(f.label, d.str(f.field), value);
        d.set(f.field, value);
        said.push_back(text::fold(f.label));
    }
    std::optional<Date> due;
    if (a.has("prazo")) {
        due = Date::parse(a.get("prazo"), Moment::now().date);
        if (!due) throw UsageError("Prazo não reconhecido: " + a.get("prazo") + ".");
        const std::optional<Date> before = Date::parse(d.str("due"), Moment::now().date);
        if (!before || *before != *due) {
            lines.emplace_back("Rever em", before ? before->br() : "", due->br());
            d.set("due", due->iso());
            said.push_back("prazo");
        }
    }
    if (said.empty())
        throw UsageError(lines.empty() && !a.options.empty() ? "Nada muda: os valores são os que a decisão já tem."
                                                             : "Diga o que muda: --motivo, --alternativas, --hipotese, "
                                                               "--objetivo, --experimento ou --prazo.");
    Json data = n.data;
    data.set("decision", d);
    // The text: the lines notae decisao wrote, while they are as it wrote them; a new field goes at the end only
    // while the text still begins as it did.
    const std::string body_path = safe(root, n.path);
    const files::Loaded body_before = files::load_for_change(body_path);
    std::string body = body_before.ok() ? body_before.bytes : "";
    std::vector<std::string> kept;
    const bool generated = text::starts_with(body, "Decisão: ");
    for (const auto& [label, was, now] : lines) {
        if (!was.empty() && rewrite_line(body, label, was, now)) continue;
        if (was.empty() && generated) {
            while (!body.empty() && body.back() == '\n') body.pop_back();
            body += "\n\n" + label + ": " + now + "\n";
            continue;
        }
        kept.push_back(text::fold(label));
    }
    Transaction t("Notae: decisão " + n.id, c.project);
    const std::string record = safe(root, metadata(n.id));
    t.write(record, with_event(data, "Decisão alterada: " + text::join(said, ", ")),
            files::load_for_change(record, 16u << 20));
    std::vector<std::string> touched = {metadata(n.id)};
    if (body_before.ok() && body != body_before.bytes) {
        t.write(body_path, body, body_before);
        touched.push_back(n.path);
    }
    t.commit();
    std::string agenda_note;
    if (due) {
        try {
            touched.push_back(decision_due(root, get_managed(root, n.id), *due));
        } catch (const Error& e) {
            agenda_note = " A tarefa na agenda não foi mudada: " + std::string(e.what());
        }
    }
    record_change(c, "Notae: decisão " + n.id, touched);
    std::string all = said.back();
    if (said.size() > 1) all = text::join(std::vector<std::string>(said.begin(), said.end() - 1), ", ") + " e " + all;
    std::string message = "Decisão " + n.id + ": " + all + (said.size() > 1 ? " registrados" : " registrado") +
                          "; o que havia fica no histórico.";
    if (!kept.empty())
        message +=
            " No texto, " + text::join(kept, ", ") + " já não estava como notae decisao escreveu: ficou como está.";
    return changed(message + agenda_note);
}

Result decisions_command(Context& c, const Arguments& a) {
    project(c);
    Result r;
    r.heads = {"Data", "Decisão", "Título", "Escolha", "Sobre", "Rever em", "Motivo"};
    r.json = Json::array();
    struct Row {
        std::string date;
        std::vector<std::string> cells;
        Json json;
    };
    std::vector<Row> rows;
    Arguments filter = a;
    filter.options["tipo"] = "decisao";
    for (const Note& n : managed_notes(c.workspace, c.project)) {
        if (!matches(n, filter)) continue;
        const Json* d = n.data.find("decision");
        if (!d) continue;
        const std::string date = !n.diary.empty() ? n.diary : n.created.substr(0, 10);
        std::vector<std::string> about;
        for (const char* f : {"hypothesis", "objective", "experiment"})
            if (!d->str(f).empty()) about.push_back(d->str(f));
        const std::optional<Date> when = Date::parse(date, Moment::now().date);
        const std::optional<Date> due = Date::parse(d->str("due"), Moment::now().date);
        rows.push_back({date,
                        {when ? when->br() : "", n.id, n.title, d->str("choice"), text::join(about, ", "),
                         due ? due->br() : "", text::clip(d->str("reason"), 60)},
                        Json::object()
                            .set("data", date)
                            .set("id", n.id)
                            .set("titulo", n.title)
                            .set("escolha", d->str("choice"))
                            .set("motivo", d->str("reason"))
                            .set("alternativas", d->str("alternatives"))
                            .set("hipotese", d->str("hypothesis"))
                            .set("objetivo", d->str("objective"))
                            .set("experimento", d->str("experiment"))
                            .set("prazo", d->str("due"))});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) { return x.date < y.date; });
    for (Row& x : rows) {
        r.rows.push_back(std::move(x.cells));
        r.json.push(std::move(x.json));
    }
    if (r.rows.empty()) r.heads.clear();  // the sentence alone, also on a pipe
    r.message = rows.empty() ? "Nenhuma decisão com esses critérios."
                             : text::count(static_cast<long>(rows.size()), "decisão", "decisões") +
                                   ", da mais antiga à mais nova.";
    return r;
}

}  // namespace

std::vector<Command> knowledge_commands() {
    const std::vector<Option> decided = {
        {"motivo", "", "<texto>", "justificativa"},
        {"alternativas", "", "<texto>", "o que se considerou"},
        {"hipotese", "", "<id>", "H01"},
        {"objetivo", "", "<id>", "O01"},
        {"experimento", "", "<id>", "EXP01"},
        {"prazo", "", "<data>", "quando rever: uma tarefa na agenda, movida se já existe"}};
    return {
        {"notae relaciona",
         "",
         "<nota> <outra>",
         "Registra uma relação com tipo, sentido e motivo entre duas notas",
         {{"tipo", "", "<tipo>",
           "fundamenta, contradiz, complementa, deriva-de, exemplifica, exige-verificacao, sintetiza"},
          {"motivo", "", "<texto>", "por quê; obrigatório"},
          {"ancora", "", "<texto>", "onde, opcional: p. 12, § 3"},
          {"projeto-alvo", "", "<id>", "a outra nota está noutro projeto"},
          {"remove", "", "", "retira a relação"}},
         Scope::Everywhere,
         relate},
        {"notae relacoes",
         "notae relações",
         "<nota>",
         "As relações de uma nota, nos dois sentidos",
         {{"tipo", "", "<tipo>", "só um tipo"}},
         Scope::Everywhere,
         relations_command},
        {"notae vinculos",
         "notae vínculos",
         "<nota>",
         "Os vínculos de uma nota, de entrada e de saída, com a situação de cada um",
         {{"todos", "", "", "também as relações escritas noutros projetos"}},
         Scope::Everywhere,
         links_command},
        {"notae vinculos confere",
         "notae vínculos confere",
         "",
         "Órfãs, vínculos quebrados, âncoras alteradas, chamadas aninhadas e etiquetas",
         {},
         Scope::Everywhere,
         audit_command,
         {.summary = true}},
        {"notae vinculos corrige",
         "notae vínculos corrige",
         "<nota> <antigo> <novo>",
         "Corrige o destino de um vínculo ou de um link da nota; sem --confirmar, mostra",
         {{"confirmar", "", "", "corrige de fato"}},
         Scope::Everywhere,
         fix_command,
         {.summary = true}},
        {"notae independente",
         "",
         "<nota>",
         "Diz que a nota fica de pé sozinha: a auditoria não a chama de órfã",
         {{"remove", "", "", "desfaz"}},
         Scope::Everywhere,
         independent_command},
        {"notae move",
         "",
         "<nota> <novo caminho>",
         "Move o texto de uma nota em Notae e corrige os links para ele; sem --confirmar, mostra",
         {{"confirmar", "", "", "move de fato"}},
         Scope::Everywhere,
         move_command,
         {.summary = true}},
        {"notae versao compara",
         "notae versão compara",
         "<nota> <versão> [outra]",
         "As linhas que mudaram entre duas versões, ou entre uma e o texto atual",
         {},
         Scope::Everywhere,
         compare_command},
        {"notae revisao",
         "notae revisão",
         "",
         "As afirmações a rever: estados antigos, confirmações cujo texto ou evidência mudou",
         {{"estado", "", "<lista>", "hipotese, em-verificacao, especulacao, por padrão"},
          {"dias", "", "<n>", "há quantos dias no estado, no mínimo; 30 por padrão"},
          {"etiqueta", "", "<texto>", "só com esta etiqueta"},
          {"capitulo", "", "<texto>", "só as que este texto do Scriptorium chama"}},
         Scope::Everywhere,
         queue_command},
        {"notae indice grupos",
         "notae índice grupos",
         "<índice>",
         "Os membros de um índice vivo agrupados por etiqueta, período ou relação",
         {{"agrupar", "", "<etiqueta|periodo|relacao>", "etiqueta por padrão"}},
         Scope::Everywhere,
         index_groups},
        {"notae modelos",
         "notae modelo lista",
         "",
         "Os modelos de nota: os do Studium e os seus",
         {},
         Scope::Everywhere,
         models_command},
        {"notae modelo copia",
         "",
         "<tipo ou modelo>",
         "Copia um modelo para Templates/Notae do espaço, para você o editar",
         {{"formato", "", "<formato>", "org, markdown ou latex"},
          {"como", "", "<nome>", "outro nome: um modelo seu, de notas do mesmo tipo"},
          {"editar", "", "", "abre no editor"}},
         Scope::Everywhere,
         model_copy},
        {"notae modelo mostra",
         "",
         "<tipo ou modelo>",
         "O texto de um modelo e se ele pode ser usado",
         {{"formato", "", "<formato>", "org, markdown ou latex"}},
         Scope::Everywhere,
         model_show},
        {"notae decisao altera", "notae decisão altera", "<decisão>",
         "Muda o motivo, as alternativas, o que a decisão afeta ou o prazo para revê-la", decided, Scope::Everywhere,
         decision_change},
        {"notae decisoes",
         "notae decisões",
         "",
         "As decisões metodológicas em linha do tempo",
         {{"hipotese", "", "<id>", "só as sobre a hipótese"},
          {"objetivo", "", "<id>", "só as sobre o objetivo"},
          {"experimento", "", "<id>", "só as sobre o experimento"},
          {"escolha", "", "<escolha>", "adotar, descartar ou revisar"},
          {"de", "", "<data>", "início"},
          {"ate", "", "<data>", "fim"}},
         Scope::Everywhere,
         decisions_command},
    };
}

}  // namespace studium::notae
