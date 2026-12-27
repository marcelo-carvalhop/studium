// The catalogue of the notes of a project: each record in Notae/Registros, read and written whole; the bodies stay
// ordinary files of the editor. The public reading of a note: its types, states, links, tasks and history.
#include "core/notae.hpp"
#include "core/alteracao.hpp"
#include "core/notae_interno.hpp"
#include "core/isolamento.hpp"
#include "core/markup.hpp"
#include "core/bibliotheca.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "base/process.hpp"
#include <cstdlib>
#include <charconv>
#include "base/text.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

namespace studium::notae {

using namespace records;
// namespace
std::string metadata(std::string_view id) { return std::string(registry) + "/" + check_id(id) + ".json"; }
std::string safe(const std::string& root, std::string_view path) { return files::safe(root, path); }
std::string project(Context& c) {
    c.project = c.need_project();
    return c.workspace.project_path(c.project);
}
namespace records {

std::string format_for(std::string_view path) {
    auto ext = files::extension(path);
    return ext == ".org"                        ? "org"
           : ext == ".md" || ext == ".markdown" ? "markdown"
           : ext == ".tex"                      ? "latex"
           : ext == ".txt"                      ? "texto"
                                                : "";
}
std::string extension(std::string_view f) {
    if (f == "org") return ".org";
    if (f == "markdown") return ".md";
    if (f == "latex") return ".tex";
    if (f == "texto") return ".txt";
    throw Error("Formato: org, markdown ou latex.");
}
std::string kind(std::string v) {
    v = text::plain(text::trim(v));
    for (const auto& [k, label] : types())
        if (v == k || v == text::plain(label)) return k;
    throw Error("Tipo de nota desconhecido: " + v + ". Consulte notae tipos.");
}
std::string format(std::string v) {
    v = text::plain(text::trim(v));
    if (v == "md") v = "markdown";
    if (v == "tex") v = "latex";
    if (v != "org" && v != "markdown" && v != "latex") throw Error("Formato: org, markdown ou latex.");
    return v;
}
std::string normalize_tags(std::string_view raw) {
    std::set<std::string> seen;
    std::vector<std::string> out;
    for (auto s : text::split(raw, ',')) {
        s = single_line(s, "Etiqueta", 80, true);
        if (!s.empty() && seen.insert(text::plain(s)).second) out.push_back(s);
    }
    if (out.size() > 40) throw Error("Use até 40 etiquetas por nota.");
    return text::join(out, ", ");
}
std::string page_value(std::string_view value) {
    auto p = single_line(value, "Página ou localização", 100, true);
    // Citation locators are inserted into Org/Markdown/TeX citation syntax.
    if (p.find_first_of("[]{}\\%#&$^_~;<>") != std::string::npos)
        throw Error("Localização: use texto simples, sem comandos de marcação.");
    return p;
}
void validate_body_path(const std::string& root, std::string_view path) {
    if (!text::starts_with(path, "Notae/") || format_for(path).empty() ||
        (text::starts_with(path, "Notae/Registros/") || text::starts_with(path, "Notae/Versoes/") ||
         text::starts_with(path, "Notae/Resultados/")))
        throw Error("O arquivo deve estar em Notae e ser Org, Markdown, LaTeX ou texto.");
    (void)safe(root, path);
}
void append(Json& data, std::string action) {
    Json events = Json::array();
    if (auto old = data.find("events")) events = *old;
    if (events.kind() != Json::Kind::Array) throw Error("Histórico da nota inválido.");
    events.push(Json::object().set("date", iso_now()).set("action", std::move(action)));
    data.set("events", events);
}
}  // namespace records
   // namespace
std::string digest(std::string_view body) { return sha256(body); }
namespace records {

std::string file_digest(const std::string& path) {
    try {
        return files::sha256_of(path);
    } catch (const Error&) {
        throw Error("Não foi possível verificar a integridade da fonte.");
    }
}
}  // namespace records
   // namespace
std::string read_body(const std::string&, const Note&);
namespace records {

std::string epistemic(std::string v) {
    v = text::plain(text::trim(v));
    for (auto& [id, label] : states())
        if (v == id || v == text::plain(label)) return id;
    throw Error("Estado epistêmico inválido. Consulte notae estados.");
}
}  // namespace records

namespace {

Note decode(const std::string& root, const std::string& id, Json data) {
    Note n;
    n.id = check_id(id);
    n.data = std::move(data);
    if (!n.data.is_object() || n.data.str("id") != n.id) throw Error("Registro Notae incompatível: " + id + ".");
    if (n.data.num("schema", 1) > 1)
        throw Error("é de uma versão mais nova do Studium (esquema " + std::to_string(n.data.num("schema")) + ")");
    n.path = n.data.str("path");
    validate_body_path(root, n.path);
    n.title = n.data.str("title");
    n.type = kind(n.data.str("type", "nota"));
    n.format = format_for(n.path);
    n.reference = n.data.str("reference");
    n.tags = n.data.str("tags");
    n.page = n.data.str("page");
    n.created = n.data.str("created");
    n.diary = n.data.str("diary");
    n.archived = n.data.flag("archived");
    auto stat = files::stat(safe(root, n.path));
    n.missing = !stat || !stat->regular || stat->link;
    if (!n.missing) n.modified = stat->modified;
    n.epistemic = epistemic(n.data.str("epistemic", "nao-classificada"));
    if (n.epistemic == "confirmado") {
        try {
            if (n.data.str("confirmed_sha256") != digest(read_body(root, n))) n.epistemic = "em-verificacao";
        } catch (...) {
            n.epistemic = "em-verificacao";
        }
    }
    return n;
}
// A record read for use into `out`, or the reason it cannot be: never an empty record in its place.
std::string try_record(const std::string& root, const std::string& id, Note& out) {
    try {
        const files::Loaded raw = files::load(safe(root, metadata(id)), 16 * 1024 * 1024);
        if (!raw.ok()) return raw.reason();
        out = decode(root, id, Json::parse(raw.bytes));
        return {};
    } catch (const std::exception& e) {
        std::string why = e.what();
        if (!why.empty() && why.back() == '.') why.pop_back();
        return why;
    }
}
std::string unreadable_text(const std::string& id, const std::string& relative, const std::string& why) {
    return "O registro da nota " + id + " (" + relative + ") não pôde ser lido: " + why +
           ". Nada foi alterado; o histórico do projeto guarda as versões anteriores dele: versao lista.";
}
Note read_record(const std::string& root, const std::string& id) {
    Note n;
    if (const std::string why = try_record(root, id, n); !why.empty())
        throw Error(unreadable_text(id, metadata(id), why));
    return n;
}
// Every record of the registry: the readable ones in `result`, each one that is not in `broken`, with the reason.
// A malformed record is never silently ignored nor overwritten, and it does not stop the others.
void scan(const std::string& root, std::vector<Note>& result, std::vector<Note>* broken) {
    auto dir = safe(root, registry);
    for (auto& e : files::list(dir)) {
        if (e.link || !e.regular || files::extension(e.name) != ".json") continue;
        auto id = files::stem(e.name);
        Note read;
        const std::string why = try_record(root, id, read);
        if (why.empty()) {
            result.push_back(std::move(read));
        } else {
            if (!broken) continue;
            Note n;
            try {
                n.id = check_id(id);
            } catch (const Error&) {}  // a name that is no identifier: the record is listed by its file alone
            n.path = std::string(registry) + "/" + e.name;
            n.title = "Registro ilegível: " + id;
            n.problem = why;
            n.missing = true;
            broken->push_back(std::move(n));
        }
    }
}
}  // namespace

namespace records {

std::vector<Note> managed(const std::string& root) {
    std::vector<Note> result;
    scan(root, result, nullptr);
    return result;
}
std::string choose_id(const std::string& root, std::string requested, std::string title) {
    if (!requested.empty()) {
        auto id = check_id(requested);
        if (files::exists(safe(root, metadata(id)))) throw Error("Já existe nota com identificador " + id + ".");
        return id;
    }
    auto base = text::slug(title).substr(0, 54);
    if (base.empty() || base.front() == '-') base = "nota";
    for (int i = 1; i < 10000; ++i) {
        auto id = i == 1 ? base : base + "-" + std::to_string(i);
        if (!files::exists(safe(root, metadata(id)))) return id;
    }
    throw Error("Não foi possível gerar identificador de nota.");
}
Json initial(const std::string& id, const std::string& path, const std::string& title, const std::string& type,
             const std::string& ref, const std::string& tags, const std::string& page, const std::string& diary,
             const std::string& author) {
    Json data = Json::object()
                    .set("schema", 1)
                    .set("id", id)
                    .set("path", path)
                    .set("title", title)
                    .set("type", type)
                    .set("reference", ref)
                    .set("tags", tags)
                    .set("page", page)
                    .set("created", iso_now())
                    .set("author", author)  // who created the record: Studium never changes it
                    .set("diary", diary)
                    .set("archived", false)
                    .set("links", Json::array());
    append(data, "Criação do registro");
    return data;
}
}  // namespace records
   // namespace
void save(const std::string& root, const Note& n, std::string event) {
    auto data = n.data;
    append(data, std::move(event));
    files::write_atomic(safe(root, metadata(n.id)), data.dump() + "\n");
}
Note get_managed(const std::string& root, std::string_view id) {
    auto key = check_id(id);
    auto p = safe(root, metadata(key));
    if (!files::exists(p) && !files::is_link(p)) throw Error("Nota não encontrada: " + key + ". Use notae lista.");
    return read_record(root, key);
}
namespace records {

std::string inferred_reference(std::string_view path) {
    auto parts = text::split(path, '/');
    return parts.size() >= 5 && parts[0] == "Notae" && parts[1] == "Referencias" ? parts[2] : "";
}
std::string inferred_type(std::string_view path) {
    auto parts = text::split(path, '/');
    return parts.size() >= 5 && parts[0] == "Notae" && parts[1] == "Referencias" && parts[3] == "Ensaios" ? "ensaio"
                                                                                                          : "nota";
}
}  // namespace records
   // namespace
std::string builtin_body(std::string_view type_view, std::string_view f_view) {
    const std::string type(type_view), f(f_view);
    auto section = [&](std::string s) {
        return f == "org" ? "* " + s + "\n\n" : f == "markdown" ? "## " + s + "\n\n" : "\\subsection{" + s + "}\n\n";
    };
    if (type == "citacao") {
        return f == "org"        ? "#+begin_quote\n\n#+end_quote\n"
               : f == "markdown" ? "> \n"
                                 : "\\begin{quote}\n\n\\end{quote}\n";
    }
    if (type == "tabela") {
        return f == "org"        ? "| Coluna | Coluna |\n|--------+--------|\n|        |        |\n"
               : f == "markdown" ? "| Coluna | Coluna |\n| --- | --- |\n|  |  |\n"
                                 : "\\begin{tabular}{ll}\nColuna & Coluna \\\\ \n & \\\\ \n\\end{tabular}\n";
    }
    if (type == "formula") return f == "markdown" ? "$$\n\n$$\n" : "\\[\n\n\\]\n";
    if (type == "codigo")
        return f == "org"        ? "#+begin_src\n\n#+end_src\n"
               : f == "markdown" ? "```\n\n```\n"
                                 : "\\begin{verbatim}\n\n\\end{verbatim}\n";
    if (type == "ensaio")
        return section("Tese") + section("Argumentação") + section("Evidências e discussão") + section("Conclusão");
    if (type == "tecnica") return section("Contexto") + section("Procedimento") + section("Observações");
    if (type == "traducao") return section("Original") + section("Tradução") + section("Observações");
    if (type == "diario")
        return section("Atividades") + section("Observações") + section("Questões") + section("Próximos passos");
    if (type == "fichamento") return section("Síntese") + section("Evidências") + section("Análise crítica");
    if (type == "tarefa") return section("Contexto") + section("Ações");
    if (type == "metodologia")
        return section("Pergunta") + section("Método") + section("Pressupostos") +
               section("Alternativas consideradas") + section("Limitações");
    if (type == "pensamento") return section("A ideia") + section("De onde veio") + section("O que fazer com ela");
    if (type == "poema")
        return f == "org"        ? "#+begin_verse\n\n#+end_verse\n"
               : f == "markdown" ? "<!-- Um verso por linha; uma linha em branco entre as estrofes. -->\n\n"
                                 : "\\begin{verse}\n\n\\end{verse}\n";
    return "\n";
}
namespace records {

std::string validate_ref(Context& c, std::string ref) {
    if (ref.empty()) return ref;
    auto r = bib::get(c.workspace, c.project, ref);
    // Only IDs safe to use in filenames and citation syntax are supported.
    (void)bib::directory(ref);
    if (r.legacy) throw Error("Incorpore a referência legada na Bibliotheca antes de vinculá-la.");
    return ref;
}
void validate_citation(const std::string& t, const std::string& ref) {
    if (t == "citacao" && ref.empty()) throw Error("Uma citação exige --referencia com a chave bibliográfica.");
}
std::string agenda_link(const std::string& root, const Note& n) {
    const auto relative = files::relative(safe(root, "Agenda"), safe(root, n.path));
    if (relative.find_first_of("[]\r\n") != std::string::npos) throw Error("Caminho incompatível com vínculo Org.");
    return "[[file:" + relative + "][Notae: " + n.id + "]]";
}
Result done(const Note& n, std::string msg, const std::string& project_id, bool open) {
    Result r;
    r.message = std::move(msg);
    r.changed = true;
    r.json = Json::object().set("id", n.id).set("path", n.path).set("type", n.type);
    if (open) r.open = project_id + "/nota-ficha/" + n.id;
    return r;
}
// An identifier of Investigatio as the person typed it: H01, O02, EXP01 (NOT-007).
std::string investigatio_id(const Arguments& a, std::string_view option) {
    const std::string id = text::upper(text::trim(a.get(option)));
    if (id.empty() || id.size() > 24 ||
        id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string::npos)
        throw UsageError("--" + std::string(option) + ": um identificador do Investigatio, como H01, O01 ou EXP01.");
    return id;
}
}  // namespace records
   // namespace

std::string publishable(std::string_view raw, std::string_view format) { return clean_body(raw, format); }

const std::vector<std::pair<std::string, std::string>>& types() {
    static const std::vector<std::pair<std::string, std::string>> t = {{"nota", "Nota"},
                                                                       {"atomica", "Nota atômica"},
                                                                       {"aleatoria", "Nota avulsa"},
                                                                       {"post-it", "Post-it"},
                                                                       {"citacao", "Citação"},
                                                                       {"tabela", "Tabela"},
                                                                       {"formula", "Fórmula"},
                                                                       {"codigo", "Código"},
                                                                       {"ensaio", "Ensaio"},
                                                                       {"tecnica", "Nota técnica"},
                                                                       {"metodologia", "Análise metodológica"},
                                                                       {"informacao", "Informação"},
                                                                       {"pensamento", "Pensamento"},
                                                                       {"traducao", "Tradução"},
                                                                       {"poema", "Poema"},
                                                                       {"fichamento", "Fichamento"},
                                                                       {"tarefa", "Lista de tarefas"},
                                                                       {"diario", "Diário de pesquisa"},
                                                                       {"indice", "Índice vivo"},
                                                                       {"decisao", "Decisão metodológica"}};
    return t;
}
const std::vector<std::pair<std::string, std::string>>& states() {
    // Situations are written in lower case, like every other situation (docs/DESIGN.md, 3.3).
    static const std::vector<std::pair<std::string, std::string>> values = {{"nao-classificada", "não classificada"},
                                                                            {"hipotese", "hipótese"},
                                                                            {"em-verificacao", "em verificação"},
                                                                            {"confirmado", "confirmado"},
                                                                            {"refutado", "refutado"},
                                                                            {"especulacao", "especulação"}};
    return values;
}
std::string state_label(std::string_view code) {
    for (auto& [id, label] : states())
        if (id == code) return label;
    return std::string(code);
}
std::vector<Note> diary_decisions(const Workspace& w, const std::string& p, const Note& n) {
    std::vector<Note> out;
    if (n.type != "diario" || n.diary.empty()) return out;
    for (auto& other : list(w, p))
        if (other.type == "decisao" && other.diary == n.diary && !other.archived) out.push_back(other);
    return out;
}
std::vector<Note> index_members(const Workspace& w, const std::string& p, const Note& n) {
    if (n.type != "indice") return {};
    auto filter = parse_filter(n.data.str("filter"));
    std::vector<Note> out;
    for (auto& other : list(w, p))
        if (!other.legacy && !other.missing && !other.archived && other.type != "indice" && other.id != n.id &&
            matches(other, filter)) {
            if (filter.has("etiqueta")) {
                bool exact = false;
                for (auto& tag : text::split(other.tags, ','))
                    if (text::plain(text::trim(tag)) == text::plain(filter.get("etiqueta"))) exact = true;
                if (!exact) continue;
            }
            out.push_back(other);
        }
    return out;
}
std::string mirror_notice(const Workspace& w, const std::string& p) {
    try {
        Context c{const_cast<Workspace&>(w), p, false};
        auto r = verify_mirrors(c, {});
        int stale = 0;
        for (auto& row : r.rows)
            if (row.size() > 1 && row[1] != "atual") ++stale;
        return stale ? text::count(stale, "espelho", "espelhos") + " Notae " + (stale == 1 ? "requer" : "requerem") +
                           " revisão. notae verifica"
                     : "";
    } catch (const std::exception&) {
        return "Espelhos Notae: verificação indisponível. notae verifica";
    }
}
const std::vector<std::pair<std::string, std::string>>& formats() {
    static const std::vector<std::pair<std::string, std::string>> f = {
        {"org", "Org"}, {"markdown", "Markdown"}, {"latex", "LaTeX"}};
    return f;
}
std::string type_label(std::string_view key) {
    for (auto& [k, label] : types())
        if (k == key) return label;
    return std::string(key);
}
std::string format_label(std::string_view key) {
    for (auto& [k, label] : formats())
        if (k == key) return label;
    return key == "texto" ? "Texto" : std::string(key);
}
std::vector<Note> list(const Workspace& w, const std::string& p) {
    auto root = w.project_path(p);
    auto result = managed(root);
    std::set<std::string> paths;
    for (auto& n : result) paths.insert(n.path);
    for (auto& d : w.documents(p, "Notae")) {
        if (paths.count(d.path) || format_for(d.path).empty() || text::starts_with(d.path, "Notae/Versoes/") ||
            text::starts_with(d.path, "Notae/Resultados/"))
            continue;
        Note n;
        n.legacy = true;
        n.path = d.path;
        n.title = d.title;
        n.type = inferred_type(d.path);
        n.reference = inferred_reference(d.path);
        n.format = format_for(d.path);
        n.modified = d.modified;
        result.push_back(std::move(n));
    }
    std::sort(result.begin(), result.end(), [](auto& a, auto& b) {
        if (a.archived != b.archived) return !a.archived;
        return a.path < b.path;
    });
    return result;
}
std::vector<Note> unreadable(const Workspace& w, const std::string& p) {
    std::vector<Note> valid, broken;
    scan(w.project_path(p), valid, &broken);
    return broken;
}
Note get(const Workspace& w, const std::string& p, std::string_view id) { return get_managed(w.project_path(p), id); }
std::vector<std::string> links(const Note& n) {
    std::vector<std::string> out;
    if (auto j = n.data.find("links"))
        for (auto& x : j->items())
            if (x.kind() == Json::Kind::String) out.push_back(x.text());
    return out;
}
std::vector<Note> backlinks(const Workspace& w, const std::string& p, std::string_view id) {
    std::vector<Note> out;
    for (auto& n : managed(w.project_path(p))) {
        auto all = links(n);
        if (std::find(all.begin(), all.end(), id) != all.end()) out.push_back(n);
    }
    return out;
}
std::vector<Task> tasks(const Workspace& w, const std::string& p, std::string_view id) {
    Agenda agenda(w.project_path(p));
    agenda.load();
    std::vector<Task> out;
    for (auto& e : agenda.entries()) {
        if (e.note_links.empty()) continue;
        if (!id.empty() && std::find(e.note_links.begin(), e.note_links.end(), id) == e.note_links.end()) continue;
        out.push_back({e, e.note_links});
    }
    return out;
}
std::vector<Event> history(const Workspace& w, const std::string& p, std::string_view id) {
    std::vector<Event> out;
    for (auto& n : managed(w.project_path(p))) {
        if (!id.empty() && id != n.id) continue;
        if (auto events = n.data.find("events"))
            for (auto& e : events->items()) out.push_back({e.str("date"), n.id, n.title, e.str("action")});
    }
    // Current dates are derived from the actual Agenda, never copied into metadata.
    for (auto& t : tasks(w, p, id))
        for (auto& n : t.notes)
            if (id.empty() || id == n)
                out.push_back({t.entry.date.iso() + (t.entry.time ? "T" + format_time(*t.entry.time) : ""), n,
                               t.entry.title,
                               std::string(t.entry.done       ? "Agenda concluída: "
                                           : t.entry.deadline ? "Data limite: "
                                                              : "Agenda prevista: ") +
                                   t.entry.title});
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.date > b.date; });
    return out;
}
bool matches(const Note& n, const Arguments& a) {
    auto contains = [&](std::string_view opt, std::string value) {
        return !a.has(opt) || text::plain(value).find(text::plain(a.get(opt))) != std::string::npos;
    };
    if (a.has("tipo") && n.type != kind(a.get("tipo"))) return false;
    if (a.has("formato") && n.format != (a.get("formato") == "texto" ? "texto" : format(a.get("formato"))))
        return false;
    if (a.has("referencia") && n.reference != a.get("referencia")) return false;
    if (a.has("ativas") && n.archived) return false;
    if (a.has("arquivadas") && !n.archived) return false;
    if (a.has("legadas") && !n.legacy) return false;
    if (a.has("estado") && n.epistemic != epistemic(a.get("estado"))) return false;
    const auto date = n.diary.empty() ? n.created.substr(0, 10) : n.diary;
    if (a.has("de")) {
        auto d = Date::parse(a.get("de"), Moment::now().date);
        if (!d) throw Error("Data inicial inválida.");
        if (date.empty() || date < d->iso()) return false;
    }
    if (a.has("ate")) {
        auto d = Date::parse(a.get("ate"), Moment::now().date);
        if (!d) throw Error("Data final inválida.");
        if (date.empty() || date > d->iso()) return false;
    }
    if (a.has("escolha")) {
        auto d = n.data.find("decision");
        if (!d || d->str("choice") != a.get("escolha")) return false;
    }
    // The decisions about a hypothesis, an objective or an experiment (NOT-007).
    for (const auto& [option, field] : {std::pair{"hipotese", "hypothesis"}, std::pair{"objetivo", "objective"},
                                        std::pair{"experimento", "experiment"}})
        if (a.has(option)) {
            auto d = n.data.find("decision");
            if (!d || d->str(field) != text::upper(text::trim(a.get(option)))) return false;
        }
    return contains("etiqueta", n.tags) && contains("busca", n.title + " " + n.id + " " + n.path + " " + n.tags);
}
Arguments parse_filter(std::string_view expr) {
    Arguments a;
    for (auto part : text::split(expr, ';')) {
        part = text::trim(part);
        if (part.empty()) continue;
        auto eq = part.find('=');
        if (eq == std::string::npos) {
            if (part == "ativas" || part == "arquivadas" || part == "legadas")
                a.options[part] = "sim";
            else
                a.options["busca"] = part;
        } else {
            auto key = text::plain(text::trim(part.substr(0, eq))), val = text::trim(part.substr(eq + 1));
            if (key != "tipo" && key != "formato" && key != "referencia" && key != "etiqueta" && key != "busca" &&
                key != "agenda" && key != "estado" && key != "de" && key != "ate" && key != "escolha" &&
                key != "hipotese" && key != "objetivo" && key != "experimento")
                throw Error("Filtro Notae desconhecido: " + key + ".");
            if (val.empty()) throw Error("Informe " + key + ".");
            if (key == "estado") epistemic(val);
            if ((key == "de" || key == "ate") && !Date::parse(val, Moment::now().date)) throw Error("Data inválida.");
            if (key == "tipo") kind(val);
            if (key == "formato" && val != "texto") format(val);
            a.options[key] = val;
        }
    }
    return a;
}
std::string marker(std::string_view id) { return "{{notae:" + check_id(id) + "}}"; }
std::vector<std::string> agenda_event(const std::string& root, const Entry& e, std::string action) {
    std::vector<std::string> changed;
    for (const auto& id : e.note_links) {
        if (!files::is_file(safe(root, metadata(id)))) continue;
        auto n = get_managed(root, id);
        save(root, n, action);
        changed.push_back(metadata(id));
    }
    return changed;
}
std::vector<std::string> note_edited(const std::string& root, const std::string& path) {
    if (!text::starts_with(path, "Notae/")) return {};
    for (auto& n : managed(root))
        if (n.path == path) {
            if (n.data.str("epistemic") == "confirmado" && n.epistemic != "confirmado") {
                n.data.set("epistemic", "em-verificacao");
                n.data.erase("confirmed_sha256");
            }
            save(root, n, "Edição do conteúdo");
            return {metadata(n.id)};
        }
    return {};
}
std::string register_linked(const std::string& root, const std::string& path, const std::string& title,
                            const std::string& type, const std::string& ref) {
    validate_body_path(root, path);
    auto id = choose_id(root, "", title);
    auto data = initial(id, path, title, type, ref, "", "", "");
    files::make_directories(safe(root, registry));
    files::write_new(safe(root, metadata(id)), data.dump() + "\n");
    return metadata(id);
}

}  // namespace studium::notae
