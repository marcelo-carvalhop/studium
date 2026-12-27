#include "core/lixeira.hpp"
#include "core/alteracao.hpp"

#include "core/settings.hpp"

#include <algorithm>
#include <cstdlib>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/text.hpp"
#include "core/catalog.hpp"
#include "core/history.hpp"
#include "core/origem.hpp"

namespace studium::lixeira {

namespace {

struct Measure {
    std::uintmax_t bytes = 0;
    long files = 0;
};

// What a folder holds, without following links; deep enough for any project, and bounded.
void measure(const std::string& dir, Measure& m, int depth = 0) {
    if (depth > 64) return;
    for (const files::Entry& e : files::list(dir)) {
        if (e.link) continue;
        if (e.directory)
            measure(files::join(dir, e.name), m, depth + 1);
        else if (e.regular) {
            m.bytes += e.size;
            ++m.files;
        }
    }
}

std::string date_text(const std::string& iso) {
    const auto d = Date::parse(iso.substr(0, std::min<size_t>(iso.size(), 10)), Date{0});
    return d ? d->br() : iso;
}

// An entry is a folder directly in the Lixeira: no path, no link, no hidden name.
std::string checked(const Workspace& w, std::string_view name) {
    const std::string n = text::trim(name);
    if (n.empty() || n.find('/') != std::string::npos || n == "." || n == ".." || n.front() == '.')
        throw Error("Entrada da Lixeira inválida: " + n + ".");
    return files::join(folder(w), n);
}

Entry read_entry(const Workspace& w, const std::string& name) {
    Entry e;
    e.name = name;
    e.path = files::join(folder(w), name);
    const std::string raw = files::read(files::join(e.path, std::string(kRecord)), 1u << 16);
    try {
        const Json j = Json::parse(raw);
        e.project = j.str("projeto");
        e.title = j.str("titulo");
        e.authorship = j.str("autoria");
        e.deleted = j.str("excluido_em");
        e.by = j.str("excluido_por");
        e.bytes = static_cast<std::uintmax_t>(std::max<long long>(0, j.num("bytes")));
        e.files = static_cast<long>(j.num("arquivos"));
    } catch (const std::exception&) {
        e.readable = false;
    }
    bool valid_id = !e.project.empty();
    try {
        if (valid_id) check_id(e.project);
    } catch (const Error&) {
        valid_id = false;
    }
    if (!valid_id || !files::is_directory(files::join(e.path, e.project))) e.readable = false;
    if (e.project.empty()) e.project = name;
    if (const int days = retention(w); days > 0) {
        if (const auto d = Date::parse(e.deleted.substr(0, std::min<size_t>(e.deleted.size(), 10)), Date{0}))
            e.expires = *d + days;
    }
    return e;
}

// "tcc-2027-03-22-1342", and "-2" after it when a deletion of the same minute is already there.
std::string entry_name(const Workspace& w, const std::string& id) {
    const Moment now = Moment::now();
    std::string base = id + "-" + now.date.iso() + "-" + now.clock();
    base.erase(std::remove(base.begin(), base.end(), ':'), base.end());
    std::string name = base;
    for (int n = 2; files::exists(files::join(folder(w), name)); ++n) name = base + "-" + std::to_string(n);
    return name;
}

std::string versions_of(const std::string& root) {
    const History h(root);
    if (!h.active() || h.head().empty()) return {};
    bool ok = false;
    const std::string n = text::trim(h.ask({"rev-list", "--count", "HEAD"}, &ok));
    return ok && !n.empty() ? n + (n == "1" ? " versão" : " versões") : std::string();
}

std::string kept_text(const Workspace& w) {
    const int days = retention(w);
    if (days == kUntrusted) return "até que o prazo da configuração seja corrigido (studium config verifica)";
    return days > 0 ? "por " + text::count(days, "dia", "dias") : "até a Lixeira ser esvaziada";
}

Result said(std::string message) {
    Result r;
    r.message = std::move(message);
    return r;
}

Result exclude(Context& c, const Arguments& a) {
    const std::string id = a.words.empty() ? c.need_project() : check_id(a.word(0));
    if (!c.workspace.has_project(id)) throw Error("Projeto não encontrado: " + id + ".");
    const std::string root = c.workspace.project_path(id);
    const Project p = c.workspace.project(id);
    if (!a.has("confirmar")) {
        Measure m;
        measure(root, m);
        const std::string versions = versions_of(root);
        return said("Excluir " + id + " (" + text::clip(p.title, 60) + ") leva o projeto inteiro, com " +
                    (versions.empty() ? std::string() : versions + " e ") +
                    text::count(m.files, "arquivo", "arquivos") + " (" + text::size(m.bytes) +
                    "), para a Lixeira, que o guarda " + kept_text(c.workspace) + ". Para confirmar: projeto exclui " +
                    id + " --confirmar");
    }
    // The origin and the history say it first, so that a project that comes back tells where it has been; and
    // only once the Lixeira is ready, so that a deletion that could not even start leaves no trace.
    const std::vector<std::string> paths = {std::string(origem::kFile), "project.json"};
    bool recorded = false;
    Entry e;
    try {
        e = remove(c.workspace, id, [&] {
            origem::append(
                c.workspace, id,
                origem::Event{
                    "exclusão", {}, {}, "levado à Lixeira deste Studium, que o guarda " + kept_text(c.workspace)});
            record_change(Context{c.workspace, id, c.interactive}, "Projeto excluído: levado à Lixeira", paths);
            recorded = true;
        });
    } catch (const std::exception&) {
        // The move failed after the record: the origin says so too, since it never loses an event.
        if (recorded) try {
                origem::append(c.workspace, id,
                               origem::Event{"restauração", {}, {}, "a exclusão não se completou; ficou em Proiecta"});
                record_change(Context{c.workspace, id, c.interactive}, "Exclusão desfeita: o projeto ficou", paths);
            } catch (const std::exception&) {
                // the error that matters is the first one
            }
        throw;
    }
    Result r = said("Projeto " + id + " na Lixeira" +
                    (e.expires ? ", até " + e.expires->br() + "." : ", até ela ser esvaziada.") +
                    " Para trazê-lo de volta: lixeira restaura " + id);
    r.changed = true;
    r.open = "inicio";
    r.json = Json::object().set("entrada", e.name).set("projeto", id);
    return r;
}

Result list(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Entrada", "Projeto", "Título", "Excluído em", "Por", "Apagado em", "Tamanho"};
    r.json = Json::array();
    for (const Entry& e : entries(c.workspace)) {
        r.rows.push_back({e.name, e.project, e.readable ? e.title : "registro ilegível", date_text(e.deleted), e.by,
                          e.expires ? e.expires->br() : "ao esvaziar", text::size(e.bytes)});
        r.json.push(Json::object()
                        .set("entrada", e.name)
                        .set("projeto", e.project)
                        .set("titulo", e.title)
                        .set("excluido_em", e.deleted)
                        .set("excluido_por", e.by)
                        .set("apagado_em", e.expires ? e.expires->iso() : "")
                        .set("bytes", static_cast<long long>(e.bytes)));
    }
    if (r.rows.empty())
        r.message = "A Lixeira está vazia. Um projeto excluído fica nela " + kept_text(c.workspace) + ".";
    r.open = "=009";
    return r;
}

Result bring_back(Context& c, const Arguments& a) {
    const Entry e = find(c.workspace, a.word(0));
    const std::string id = restore(c.workspace, e.name, a.get("como"));
    origem::append(
        c.workspace, id,
        origem::Event{"restauração",
                      {},
                      {},
                      "de volta da Lixeira" + (id == e.project ? std::string() : ", com o identificador " + id)});
    record_change(Context{c.workspace, id, c.interactive}, "Projeto de volta da Lixeira",
                  {std::string(origem::kFile), "project.json"});
    Result r = said("Projeto " + id + " de volta, em " + files::shorten(c.workspace.project_path(id)) + ".");
    r.changed = true;
    r.open = id;
    r.json = Json::object().set("projeto", id);
    return r;
}

Result erase_one(Context& c, const Arguments& a) {
    const Entry e = find(c.workspace, a.word(0));
    if (!a.has("confirmar"))
        return said("Apagar " + e.name + " (" + text::size(e.bytes) +
                    ") tira o projeto deste computador de vez, com o histórico; nada o traz de volta. Para confirmar: "
                    "lixeira apaga " +
                    e.name + " --confirmar");
    erase(c.workspace, e.name);
    Result r = said("Apagado de vez: " + e.name + ".");
    r.changed = true;
    return r;
}

Result empty_all(Context& c, const Arguments& a) {
    const std::vector<Entry> all = entries(c.workspace);
    if (all.empty()) return said("A Lixeira já está vazia.");
    std::uintmax_t bytes = 0;
    for (const Entry& e : all) bytes += e.bytes;
    if (!a.has("confirmar"))
        return said("Esvaziar apaga de vez " + text::count(static_cast<long>(all.size()), "projeto", "projetos") +
                    " (" + text::size(bytes) +
                    "), com o histórico; nada os traz de volta. Para confirmar: lixeira esvazia "
                    "--confirmar");
    for (const Entry& e : all) erase(c.workspace, e.name);
    Result r = said("Lixeira esvaziada: " +
                    text::count(static_cast<long>(all.size()), "projeto apagado", "projetos apagados") + " de vez.");
    r.changed = true;
    return r;
}

}  // namespace

std::string folder(const Workspace& w) { return files::safe(w.root(), std::string(kFolder)); }

int retention(const Workspace& w) {
    // What deletes for good trusts only a value it can read and accepts: otherwise it deletes nothing.
    const settings::Setting* s = settings::find("lixeira");
    const std::optional<std::string> v = s ? settings::trusted(w, *s) : std::nullopt;
    if (!v) return kUntrusted;
    if (*v == "manual") return 0;
    const int days = std::atoi(v->c_str());
    return days > 0 ? days : kUntrusted;
}

std::vector<Entry> entries(const Workspace& w) {
    std::vector<Entry> out;
    const std::string dir = folder(w);
    if (!files::is_directory(dir)) return out;
    for (const files::Entry& f : files::list(dir)) {
        if (!f.directory || f.link || f.name.front() == '.') continue;
        out.push_back(read_entry(w, f.name));
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        return a.deleted != b.deleted ? a.deleted > b.deleted : a.name > b.name;
    });
    return out;
}

Entry find(const Workspace& w, std::string_view raw) {
    const std::string name = text::trim(raw);
    const std::vector<Entry> all = entries(w);
    for (const Entry& e : all)
        if (e.name == name) return e;
    for (const Entry& e : all)  // the newest of that project: entries() comes newest first
        if (e.project == name) return e;
    if (all.empty()) throw Error("A Lixeira está vazia.");
    std::vector<std::string> names;
    for (const Entry& e : all) names.push_back(e.name);
    throw Error("Nada com esse nome na Lixeira: " + name + ". Estão lá: " + text::join(names, ", ") + ".");
}

Entry remove(const Workspace& w, const std::string& raw, const std::function<void()>& before_move) {
    const std::string id = check_id(raw);
    if (!w.has_project(id)) throw Error("Projeto não encontrado: " + id + ".");
    const std::string root = w.project_path(id);
    const Project p = w.project(id);
    Measure m;
    measure(root, m);
    std::string authorship;
    try {
        authorship = origem::authorship(origem::read(w, id));
    } catch (const Error&) {
        authorship = text::join(p.authors, ", ");
    }
    files::make_directories(folder(w));
    const std::string name = entry_name(w, id);
    const std::string entry = files::join(folder(w), name);
    const Json record = Json::object()
                            .set("formato", 1)
                            .set("projeto", id)
                            .set("titulo", p.title)
                            .set("autoria", authorship)
                            .set("excluido_em", iso_now())
                            .set("excluido_por", w.setting("author"))
                            .set("arquivos", static_cast<long long>(m.files))
                            .set("bytes", static_cast<long long>(m.bytes))
                            .set("studium", std::string(kVersion));
    files::make_directories(entry);
    try {
        files::write_atomic(files::join(entry, std::string(kRecord)), record.dump() + "\n", 0600);
        if (before_move) before_move();
        // One rename on the same disk: the project is either still in Proiecta or whole in the Lixeira.
        files::rename_new(root, files::join(entry, id));
    } catch (...) {
        files::remove_tree(entry);
        throw;
    }
    return read_entry(w, name);
}

std::string restore(const Workspace& w, std::string_view name, std::string_view as) {
    const Entry e = find(w, name);
    if (!e.readable) throw Error("Esta entrada da Lixeira não tem um projeto inteiro: " + e.name + ".");
    const std::string id = check_id(as.empty() ? e.project : std::string(as));
    // Where it goes: Proiecta/<id>, which must not exist yet (project_path() only names a project that does).
    const std::string target = files::safe(w.root(), "Proiecta/" + id);
    if (files::exists(target))
        throw Error("Já existe o projeto " + id + ". Para trazer este com outro identificador: lixeira restaura " +
                    e.name + " --como " + id + "-2");
    const std::string inside = files::join(e.path, e.project);
    files::make_directories(files::safe(w.root(), "Proiecta"));
    files::rename_new(inside, target);  // never over a project made there in the meantime
    if (id != e.project) {              // the ficha says its new identifier; the origin keeps the original one
        const std::string ficha = files::join(target, "project.json");
        Json j = Json::parse(files::read(ficha));
        j.set("id", id);
        files::write_atomic(ficha, j.dump() + "\n", 0600);
    }
    files::remove_tree(e.path);
    return id;
}

void erase(const Workspace& w, std::string_view name) {
    const std::string path = checked(w, name);
    if (!files::is_directory(path)) throw Error("Nada com esse nome na Lixeira: " + std::string(name) + ".");
    files::remove_tree(path);
}

std::string expire(const Workspace& w) {
    const int days = retention(w);
    if (days == 0 || !files::is_directory(folder(w))) return {};
    if (days == kUntrusted)
        return entries(w).empty() ? std::string()
                                  : "A Lixeira não apagou nada: o prazo da configuração não pôde ser conferido. "
                                    "Para ver o problema: studium config verifica";
    const Date today = Moment::now().date;
    std::vector<std::string> gone;
    for (const Entry& e : entries(w))
        if (e.readable && e.expires && *e.expires <= today) {
            try {
                erase(w, e.name);
                gone.push_back(e.project + " (excluído em " + date_text(e.deleted) + ")");
            } catch (const std::exception&) {
                // left for the next time, or for lixeira apaga, which says why
            }
        }
    if (gone.empty()) return {};
    return "A Lixeira apagou de vez, passado o prazo de " + text::count(retention(w), "dia", "dias") + ": " +
           text::join(gone, ", ") + ".";
}

std::vector<Command> commands() {
    return {
        {"projeto exclui",
         "projeto excluir;projeto apaga",
         "[projeto]",
         "Leva o projeto inteiro, com o histórico, para a Lixeira",
         {{"confirmar", "", "", "exclui; sem ela, diz o que seria levado"}},
         Scope::Everywhere,
         exclude},
        {"lixeira lista",
         "lixeira",
         "",
         "Os projetos excluídos, e quando cada um será apagado de vez",
         {},
         Scope::Everywhere,
         list},
        {"lixeira restaura",
         "lixeira restaurar",
         "<entrada>",
         "Traz um projeto da Lixeira de volta a Proiecta",
         {{"como", "", "<id>", "outro identificador, quando o original já existe"}},
         Scope::Everywhere,
         bring_back},
        {"lixeira apaga",
         "lixeira apagar",
         "<entrada>",
         "Apaga de vez um projeto da Lixeira",
         {{"confirmar", "", "", "apaga; sem ela, diz o que seria apagado"}},
         Scope::Everywhere,
         erase_one},
        {"lixeira esvazia",
         "lixeira esvaziar",
         "",
         "Apaga de vez todos os projetos da Lixeira",
         {{"confirmar", "", "", "esvazia; sem ela, diz o que seria apagado"}},
         Scope::Everywhere,
         empty_all},
    };
}

}  // namespace studium::lixeira
