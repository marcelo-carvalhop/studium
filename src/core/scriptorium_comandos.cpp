// The commands of the texts of the Scriptorium: scriptorium texto, chamada, fragmento, leitura, transcricao, objetos.
#include "core/scriptorium.hpp"
#include "core/scriptorium_interno.hpp"
#include "core/alteracao.hpp"

#include "core/espaco.hpp"
#include "base/diff.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/notae.hpp"
#include "core/genres.hpp"
#include "core/history.hpp"
#include <algorithm>
#include <cstdio>
#include <charconv>
#include <limits>
#include <climits>
#include <map>
#include <sys/stat.h>

namespace studium::scriptorium {

using namespace texts;

namespace {

// The text and the line of a transclusion call (SCR-005): what the commands below change, and only that line.
struct CallAt {
    std::string path, file, indent;
    std::vector<std::string> lines;
    size_t index = 0;
    Call call;
    files::Loaded before;
};
CallAt call_at(const Workspace& w, const std::string& p, const Arguments& a) {
    CallAt at;
    at.path = path_arg(a);
    at.file = files::safe(root(w, p), at.path);
    at.before = files::load_for_change(at.file);
    if (!at.before.ok()) throw Error("Texto não encontrado: " + at.path + ".");
    at.lines = text::split(at.before.bytes, '\n');
    const int n = integer(a.word(1));
    if (n < 1 || size_t(n) > at.lines.size()) throw Error("Linha fora do texto: " + a.word(1) + ".");
    at.index = size_t(n - 1);
    const std::string& line = at.lines[at.index];
    at.indent = line.substr(0, line.find_first_not_of(" \t") == std::string::npos ? 0 : line.find_first_not_of(" \t"));
    at.call = parse_call(line);
    return at;
}
// Pins the call to what its target is now: a version of the note, or a copy of the file in Scriptorium/Fixadas.
std::vector<std::string> pin_now(Context& c, const std::string& p, CallAt& at) {
    if (at.call.note) {
        auto [version, written] = notae::version_for_pin(c.workspace, p, at.call.target,
                                                         "Fixada em " + at.path + ":" + std::to_string(at.index + 1));
        at.call.pin = version;
        return written;
    }
    const std::string base = root(c.workspace, p);
    const std::string target = resolve(base, at.path, at.call.target.substr(0, at.call.target.find('#')));
    const files::Loaded bytes = files::load(files::safe(base, target), files::kMaxText);
    if (!bytes.ok()) throw Error("Arquivo da transclusão ausente: " + target + ".");
    at.call.pin = sha256(bytes.bytes).substr(0, 12);
    const std::string copy = std::string(kPinned) + "/" + at.call.pin + files::extension(target);
    const std::string full = files::safe(base, copy);
    if (const files::Loaded kept = files::load(full, files::kMaxText); kept.ok()) {
        if (sha256(kept.bytes) != sha256(bytes.bytes)) throw Error("A cópia fixada " + copy + " foi alterada.");
        return {};
    }
    files::make_directories(files::parent(full));
    files::write_new(full, bytes.bytes);
    ::chmod(full.c_str(), 0400);
    return {copy};
}
Result rewrite_call(Context& c, const std::string& p, CallAt& at, std::vector<std::string> paths,
                    const std::string& said) {
    const bool crlf = !at.lines[at.index].empty() && at.lines[at.index].back() == '\r';
    at.lines[at.index] = at.indent + call_line(at.call) + (crlf ? "\r" : "");
    files::replace(at.file, text::join(at.lines, "\n"), at.before);
    paths.insert(paths.begin(), at.path);
    record_change(c, "Scriptorium: " + said + " em " + files::name(at.path), paths);
    (void)p;
    return changed(said + ": " + at.path + ":" + std::to_string(at.index + 1) + ", " + call_line(at.call) +
                   ". Só essa linha mudou; o original incluído continua como está.");
}
}  // namespace
   // namespace
std::vector<Command> commands() {
    const std::vector<Option> config = {
        {"caderno", "", "<A4|B5>", "formato de caderno"},
        {"origem", "", "<arquivo>", "arquivo de origem"},
        {"linha", "", "<n>", "linha de origem"},
        {"bloco", "", "<n>", "bloco compilado"},
        {"acao", "", "<ação>", "avancar, recuar, concluir, anterior, seguinte ou alternar"}};
    return {
        {"scriptorium compara",
         "",
         "<texto|@obra> [versão] [outra]",
         "Compara duas versões de um texto, ou dos textos de uma obra; a última versão gravada e o atual por padrão",
         {{"conteudo", "", "", "separa o que mudou no conteúdo do que é só formatação"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string base = root(c.workspace, p);
             History h(base);
             if (!h.active()) throw Error("O projeto não tem versões para comparar.");
             h.load(200);
             std::vector<std::string> paths;
             const std::string what = a.word(0);
             if (!what.empty() && what.front() == '@') {
                 for (const Section& sec :
                      work(c.workspace, p, what == "@principal" ? kMainWork : what.substr(1)).sections)
                     if (sec.included && (manuscript_path(sec.path) || fragment_address(sec.path))) {
                         const auto source = source_path(sec.path);
                         if (std::find(paths.begin(), paths.end(), source) == paths.end()) paths.push_back(source);
                     }
             } else {
                 paths.push_back(path_arg(a));
             }
             // A version by its id, as `versoes` lists it; "atual" is the file as it is now.
             const auto label = [&](const std::string& id) {
                 if (id == "atual") return std::string("atual");
                 for (const Version& v : h.versions())
                     if (text::starts_with(v.id, id) || text::starts_with(id, v.id))
                         return v.id + " (" + v.when.date.br() + ", " + v.summary + ")";
                 return id;
             };
             const std::string first =
                 a.word(1).empty() ? (h.versions().empty() ? "" : h.versions().front().id) : a.word(1);
             const std::string second = a.word(2).empty() ? "atual" : a.word(2);
             if (first.empty()) throw Error("Nenhuma versão gravada ainda.");
             const auto at = [&](const std::string& id, const std::string& path) -> std::string {
                 if (id == "atual") {
                     const files::Loaded l = files::load(files::safe(base, path), files::kMaxText);
                     return l.ok() ? l.bytes : std::string();
                 }
                 if (id.find_first_not_of("0123456789abcdef") != std::string::npos)
                     throw Error("Versão inválida: " + id + ".");
                 bool ok = false;
                 const std::string out = h.ask({"show", id + ":" + path}, &ok);
                 return ok ? out : std::string();  // the text did not exist in that version
             };
             // The content alone: Org's marks of emphasis out, one sentence per line, the spaces of no account.
             const auto content = [](const std::string& raw) {
                 std::string flat;
                 for (const std::string& line : text::lines(raw)) {
                     const std::string t = text::trim(line);
                     if (t.empty() || text::starts_with(t, "#+")) {
                         flat += "\n";
                         continue;
                     }
                     for (char ch : t)
                         if (ch != '*' && ch != '/' && ch != '=' && ch != '~' && ch != '_') flat += ch;
                     flat += ' ';
                 }
                 std::string out, sentence;
                 for (size_t i = 0; i < flat.size(); ++i) {
                     const char ch = flat[i];
                     if (ch == '\n') {
                         if (!text::trim(sentence).empty()) out += text::trim(sentence) + "\n";
                         sentence.clear();
                         continue;
                     }
                     if (ch == ' ' && !sentence.empty() && sentence.back() == ' ') continue;
                     sentence += ch;
                     if ((ch == '.' || ch == '?' || ch == '!') && i + 1 < flat.size() && flat[i + 1] == ' ') {
                         out += text::trim(sentence) + "\n";
                         sentence.clear();
                     }
                 }
                 if (!text::trim(sentence).empty()) out += text::trim(sentence) + "\n";
                 return out;
             };
             Result r;
             r.heads = {"Texto", "Acrescentado", "Removido", "Mudou"};
             r.json = Json::array();
             int changed_texts = 0;
             for (const std::string& path : paths) {
                 const std::string before = at(first, path), after = at(second, path);
                 const bool only_content = a.has("conteudo");
                 const auto lines =
                     only_content ? diff::lines(content(before), content(after)) : diff::lines(before, after);
                 int plus = 0, minus = 0;
                 for (const diff::Line& l : lines) (l.op == '+' ? plus : l.op == '-' ? minus : plus) += l.op != ' ';
                 const bool format_only = before != after && content(before) == content(after);
                 const std::string kind = before == after ? "nada"
                                          : format_only   ? "só a formatação"
                                          : only_content  ? "o conteúdo"
                                                          : "o texto";
                 changed_texts += before != after;
                 r.rows.push_back({path, std::to_string(plus), std::to_string(minus), kind});
                 r.json.push(Json::object()
                                 .set("arquivo", path)
                                 .set("acrescentado", plus)
                                 .set("removido", minus)
                                 .set("mudou", kind));
                 if (before != after && !(only_content && format_only))
                     r.text += "--- " + path + " em " + label(first) + "\n+++ " + path + " em " + label(second) + "\n" +
                               diff::unified(lines, 2) + "\n";
             }
             r.message = changed_texts ? text::count(changed_texts, "texto mudou", "textos mudaram") + " entre " +
                                             label(first) + " e " + label(second) + "."
                                       : "Nada mudou entre " + label(first) + " e " + label(second) + ".";
             return r;
         }},
        {"scriptorium objetos",
         "",
         "[texto]",
         "Lista figuras, tabelas, equações e códigos da obra, com número, rótulo, legenda e chamadas",
         {{"obra", "", "<obra>", "os de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string address =
                 !a.word(0).empty() ? path_arg(a, true) : work_address(a.get("obra", std::string(kMainWork)));
             const Manuscript m = compile(c.workspace, p, address);
             Result r;
             r.heads = {"Objeto", "Rótulo", "Legenda", "Origem", "Chamadas"};
             r.json = Json::array();
             for (const Object& o : objects(m)) {
                 const std::string call = o.label.empty() ? o.kind + " " + o.number : object_call(m, o.label);
                 r.rows.push_back({call, o.label, o.caption, o.origin.path + ":" + std::to_string(o.origin.line),
                                   std::to_string(o.calls)});
                 r.json.push(Json::object()
                                 .set("tipo", o.kind)
                                 .set("numero", o.number)
                                 .set("rotulo", o.label)
                                 .set("legenda", o.caption)
                                 .set("arquivo", o.origin.path)
                                 .set("linha", o.origin.line)
                                 .set("chamadas", o.calls));
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhum objeto numerado.";
             }
             return r;
         }},
        {"scriptorium glossario",
         "",
         "",
         "Lista os termos do glossário, com sigla e chamadas na obra; o glossário é Scriptorium/Glossario/glossario.org",
         {{"obra", "", "<obra>", "as chamadas de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const Manuscript m = compile(c.workspace, p, work_address(a.get("obra", std::string(kMainWork))));
             Result r;
             r.heads = {"Id", "Termo", "Sigla", "Chamadas", "Linha"};
             r.json = Json::array();
             for (const Term& t : m.glossary) {
                 r.rows.push_back({t.id, t.term, t.abbreviation,
                                   std::to_string(t.uses) + (t.include ? ", incluído" : ""),
                                   std::string(kGlossary) + ":" + std::to_string(t.line)});
                 r.json.push(Json::object()
                                 .set("id", t.id)
                                 .set("termo", t.term)
                                 .set("sigla", t.abbreviation)
                                 .set("idioma", t.language)
                                 .set("sinonimos", t.synonyms)
                                 .set("fonte", t.source)
                                 .set("definicao", t.definition)
                                 .set("chamadas", t.uses)
                                 .set("incluir", t.include));
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhum termo. O glossário é " + std::string(kGlossary) +
                             ": um título por termo, com :ID: e :SIGLA: nas propriedades e a definição abaixo.";
             }
             return r;
         }},
        {"scriptorium indice",
         "",
         "",
         "Lista as marcas do índice remissivo (#+INDEX) da obra, com as seções onde caem",
         {{"obra", "", "<obra>", "as de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const Manuscript m = compile(c.workspace, p, work_address(a.get("obra", std::string(kMainWork))));
             std::map<std::string, std::vector<const IndexEntry*>> by;
             for (const IndexEntry& e : m.index) by[text::plain(e.term)].push_back(&e);
             Result r;
             r.heads = {"Termo", "Seções", "Locais"};
             for (const auto& [key, list] : by) {
                 std::vector<std::string> sections, places;
                 for (const IndexEntry* e : list) {
                     if (std::find(sections.begin(), sections.end(), e->section) == sections.end())
                         sections.push_back(e->section);
                     places.push_back(e->origin.path + ":" + std::to_string(e->origin.line));
                 }
                 r.rows.push_back({list.front()->term, text::join(sections, "; "), text::join(places, ", ")});
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhuma marca de índice. Escreva #+INDEX: termo acima do parágrafo.";
             } else {
                 r.message = "As páginas só existem no LaTeX e no PDF; nos outros formatos o índice diz as seções.";
             }
             return r;
         }},
        {"scriptorium transclusoes",
         "",
         "[texto]",
         "Lista as transclusões de um texto, ou da obra principal: vivas, fixadas e o que há de mais novo",
         {{"obra", "", "<obra>", "as de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string address =
                 !a.word(0).empty() ? path_arg(a, true) : work_address(a.get("obra", std::string(kMainWork)));
             const Manuscript m = compile(c.workspace, p, address);
             Result r;
             r.heads = {"Chamada", "Inclui", "Estado", "Situação"};
             r.json = Json::array();
             for (const Transclusion& x : m.transclusions) {
                 const std::string what =
                     x.note.empty() ? x.target + (x.fragment.empty() ? "" : "#" + x.fragment) : "nota " + x.note;
                 const std::string state = x.version.empty() ? "viva" : "fixada " + x.version;
                 const std::string situation = !x.problem.empty()     ? x.problem
                                               : x.newer.empty()      ? "atual"
                                               : x.newer == "atual"   ? "o texto mudou depois"
                                               : x.newer == "ausente" ? "o original não existe mais"
                                                                      : "há " + x.newer;
                 r.rows.push_back({x.from + ":" + std::to_string(x.line), what, state, situation});
                 r.json.push(Json::object()
                                 .set("arquivo", x.from)
                                 .set("linha", x.line)
                                 .set("alvo", x.target)
                                 .set("nota", x.note)
                                 .set("fixada", x.version)
                                 .set("mais_nova", x.newer)
                                 .set("problema", x.problem));
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhuma transclusão.";
             }
             return r;
         }},
        {"scriptorium transclusao fixa",
         "",
         "<texto> <linha>",
         "Fixa a transclusão da linha no que ela é agora: uma versão da nota, ou uma cópia do arquivo",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             CallAt at = call_at(c.workspace, p, a);
             if (!at.call.pin.empty())
                 throw Error("Já está fixada em " + at.call.pin +
                             ". Para trazer o atual: scriptorium transclusao atualiza.");
             auto written = pin_now(c, p, at);
             return rewrite_call(c, p, at, written, "Transclusão fixada");
         }},
        {"scriptorium transclusao atualiza",
         "",
         "<texto> <linha>",
         "Leva a transclusão fixada da linha à versão atual do que ela inclui",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             CallAt at = call_at(c.workspace, p, a);
             if (at.call.pin.empty()) throw Error("A transclusão é viva: já mostra o atual.");
             const std::string old = at.call.pin;
             auto written = pin_now(c, p, at);
             if (at.call.pin == old) return said_result("Já está na versão atual: " + old + ".");
             return rewrite_call(c, p, at, written, "Transclusão atualizada de " + old);
         }},
        {"scriptorium transclusao viva",
         "",
         "<texto> <linha>",
         "Solta a transclusão fixada da linha: volta a mostrar sempre o atual",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             CallAt at = call_at(c.workspace, p, a);
             if (at.call.pin.empty()) return said_result("A transclusão já é viva.");
             at.call.pin.clear();
             return rewrite_call(c, p, at, {}, "Transclusão viva");
         }},
        {"scriptorium listar",
         "",
         "",
         "Lista seções do manuscrito",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             Result r;
             r.heads = {"Arquivo", "Título", "Palavras", "Figuras", "A4", "B5"};
             auto p = c.need_project();
             for (auto& m : list(c.workspace, p))
                 r.rows.push_back({m.path, m.title, std::to_string(m.words), std::to_string(m.figures),
                                   std::to_string(paginate(m, format(c.workspace, p, "A4")).size()),
                                   std::to_string(paginate(m, format(c.workspace, p, "B5")).size())});
             return r;
         }},
        {"scriptorium nova",
         "",
         "<título>",
         "Cria um texto Org; com --obra, já dentro da obra",
         {{"id", "", "<id>", "identificador"},
          {"posicao", "", "<n>", "ordem da seção"},
          {"formato", "", "<formato>", "texto, capitulo, secao, diario, ensaio, conto, poema, resumo, conclusao"},
          {"obra", "", "<obra>", "põe o texto nesta obra (manuscrito, a principal), onde a sua forma pede"},
          {"depois", "", "<chamada>", "com --obra: logo depois desta chamada, no mesmo nível"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), title = single_line(a.word(0), "Título"),
                  path = section_path(title, a.get("id"));
             const genres::Genre* genre = genres::find(a.get("formato", "texto"));
             if (!genre) throw Error("Formato desconhecido: " + a.get("formato") + ". Consulte: scriptorium formatos");
             if (files::stem(path).empty() || path == "Scriptorium/.org") throw Error("Identificador inválido.");
             if (a.has("depois") && !a.has("obra")) throw UsageError("--depois é um lugar numa obra: diga --obra.");
             if (a.has("obra")) {
                 // In a work, the order is the work's: no other text is renumbered, and the new one has no
                 // #+ORDEM of its own.
                 if (a.has("posicao"))
                     throw UsageError("--posicao é a ordem dos textos fora das obras; numa obra, use --depois.");
                 c.project = p;
                 const auto target = files::safe(root(c.workspace, p), path);
                 if (files::exists(target)) throw Error("Já existe uma seção com esse identificador.");
                 files::make_directories(files::safe(root(c.workspace, p), "Scriptorium"));
                 std::string head = "#+TITLE: " + title + "\n";
                 if (genre->key != "texto") head += "#+STUDIUM_FORMATO: " + std::string(genre->key) + "\n";
                 files::write_new(target, head + "\n" + genres::skeleton(*genre, c.workspace.project(p).nature));
                 std::string composition;
                 try {
                     composition = compose_new(c, a.get("obra"), path, a.get("depois"));
                 } catch (...) {
                     files::remove_file(target);
                     throw;
                 }
                 record_change(c, "Scriptorium: nova seção, " + title + ", na obra", {path, composition});
                 auto r = changed("Na obra: " + path + ". F4 o edita; > o põe dentro do de cima.");
                 r.open = p + "/composicao/" + a.get("obra") + "/" + path;
                 return r;
             }
             auto order = integer(a.get("posicao", "0"), -1);
             if (order < 0) throw Error("Posição: informe um inteiro não negativo.");
             auto dir = files::safe(root(c.workspace, p), "Scriptorium");
             files::make_directories(dir);
             auto docs = list(c.workspace, p);
             if (order > int(docs.size()) + 1) throw Error("Posição fora da estrutura.");
             if (!order) order = position_by_form(docs, *genre);
             auto target = files::safe(root(c.workspace, p), path);
             if (files::exists(target)) throw Error("Já existe uma seção com esse identificador.");
             std::vector<std::pair<std::string, std::string>> updates;
             for (size_t i = 0; i < docs.size(); ++i) {
                 int rank = int(i) + 1 + (int(i) + 1 >= order ? 1 : 0);
                 if (docs[i].order == rank) continue;
                 auto full = files::safe(root(c.workspace, p), docs[i].path);
                 auto st = files::stat(full);
                 if (!st || st->size > files::kMaxText)
                     throw Error("Seção existente não pode ser reordenada: " + docs[i].path);
                 auto raw = files::read(full);
                 auto ls = text::lines(raw);
                 bool found = false;
                 std::string out;
                 for (auto& l : ls) {
                     if (!found && begins(text::fold(text::trim(l)), "#+ordem:")) {
                         l = "#+ORDEM: " + std::to_string(rank);
                         found = true;
                     }
                     out += l + "\n";
                 }
                 if (!found) out = "#+ORDEM: " + std::to_string(rank) + "\n" + raw;
                 updates.emplace_back(docs[i].path, std::move(out));
             }
             std::string head = "#+TITLE: " + title + "\n#+ORDEM: " + std::to_string(order) + "\n";
             if (genre->key != "texto") head += "#+STUDIUM_FORMATO: " + std::string(genre->key) + "\n";
             files::write_new(target, head + "\n" + genres::skeleton(*genre, c.workspace.project(p).nature));
             std::vector<std::string> paths{path};
             for (auto& [file, content] : updates) {
                 files::write_atomic(files::safe(root(c.workspace, p), file), content);
                 paths.push_back(file);
             }
             record_change(c, "Scriptorium: nova seção, " + title, paths);
             auto r = changed("Seção criada: " + path);
             r.open = p + "/manuscrito/" + path;
             return r;
         }},
        {"scriptorium formatos",
         "",
         "",
         "Lista os formatos de texto e como cada um se escreve",
         {},
         Scope::Everywhere,
         [](Context&, const Arguments&) {
             Result r;
             r.heads = {"Formato", "Nome", "Convenção"};
             r.json = Json::array();
             for (const genres::Genre& g : genres::all()) {
                 r.rows.push_back({std::string(g.key), std::string(g.label), std::string(g.help)});
                 r.json.push(Json::object()
                                 .set("formato", std::string(g.key))
                                 .set("nome", std::string(g.label))
                                 .set("convencao", std::string(g.help)));
             }
             return r;
         }},
        {"scriptorium formato",
         "",
         "<arquivo> <formato>",
         "Declara o formato de um texto: capítulo, poema, resumo",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a);
             const genres::Genre* g = genres::find(a.rest(1));
             if (!g) throw Error("Formato desconhecido: " + a.rest(1) + ". Consulte: scriptorium formatos");
             auto full = files::safe(root(c.workspace, p), path);
             const files::Loaded before = files::load_for_change(full);
             if (before.missing()) throw Error("Arquivo ausente: " + path);
             const std::string& raw = before.bytes;
             const std::string next =
                 genres::set_keyword(raw, "STUDIUM_FORMATO", g->key == "texto" ? "" : std::string(g->key));
             if (next == raw) return changed(files::name(path) + " já é " + text::fold(g->label) + ".");
             files::replace(full, next, before);
             record_change(c, "Scriptorium: formato de " + files::name(path), {path});
             return changed(files::name(path) + ": " + text::fold(g->label) + ".");
         }},
        {"scriptorium estado",
         "",
         "<arquivo> <estado>",
         "Marca um texto como em redação, em revisão ou pronto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a);
             const auto state = genres::parse_state(a.rest(1));
             if (!state) throw Error("Estado: rascunho, revisao ou pronto.");
             auto full = files::safe(root(c.workspace, p), path);
             const files::Loaded before = files::load_for_change(full);
             if (before.missing()) throw Error("Arquivo ausente: " + path);
             const std::string& raw = before.bytes;
             const std::string next = genres::set_keyword(
                 raw, "STUDIUM_ESTADO", *state == genres::State::Draft ? "" : std::string(genres::state_key(*state)));
             const std::string label(genres::state_label(*state));
             if (next == raw) return changed(files::name(path) + " já está " + label + ".");
             files::replace(full, next, before);
             record_change(c, "Scriptorium: " + files::name(path) + " " + label, {path});
             return changed(files::name(path) + ": " + label + ".");
         }},
        {"scriptorium remover",
         "",
         "<arquivo>",
         "Retira uma seção sem excluir seu conteúdo",
         {{"confirmar", "", "", "confirma retirada"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             if (!a.has("confirmar")) throw Error("Confirme com --confirmar.");
             auto p = c.need_project(), path = path_arg(a), base = root(c.workspace, p);
             auto from = files::safe(base, path), dest = "Scriptorium/Retiradas/" + files::name(path),
                  to = files::safe(base, dest);
             if (!files::is_file(from) || files::exists(to)) throw Error("Seção ausente ou retirada já existente.");
             files::make_directories(files::parent(to));
             files::rename(from, to);
             espaco::drop_companions(from);  // the editor's copies of the section go with it
             record_change(c, "Scriptorium: retirar " + files::name(path), {path, dest});
             return changed("Seção retirada. Use scriptorium restaurar para recuperar.");
         }},
        {"scriptorium restaurar",
         "",
         "<arquivo>",
         "Recupera seção retirada",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a), base = root(c.workspace, p),
                  src = "Scriptorium/Retiradas/" + files::name(path);
             auto from = files::safe(base, src), to = files::safe(base, path);
             if (!files::is_file(from) || files::exists(to))
                 throw Error("Seção retirada ausente ou nome já existente.");
             files::rename(from, to);
             record_change(c, "Scriptorium: restaurar " + files::name(path), {src, path});
             return changed("Seção restaurada.");
         }},
        {"scriptorium versao",
         "",
         "<arquivo>",
         "Registra versão da seção",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a);
             c.workspace.document_path(p, path);
             History h(root(c.workspace, p));
             if (!h.active()) throw Error("Projeto sem histórico. Execute versao inicia.");
             auto id = h.record("Scriptorium: versão de " + files::name(path), c.workspace.setting("author"), {path});
             return changed(id.empty() ? "Nenhuma alteração a registrar." : "Versão registrada: " + id);
         }},
        {"scriptorium ler",
         "",
         "<arquivo>",
         "Abre o leitor compilado",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.open = c.need_project() + "/manuscrito/" + path_arg(a, true);
             return r;
         }},
        {"scriptorium transcricao", "", "<arquivo>", "Abre ou posiciona uma sessão de transcrição", config,
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a, true);
             if (path.front() != '@') c.workspace.document_path(p, source_path(path));
             auto m = compile(c.workspace, p, path);
             auto pr = progress(c.workspace, p, path);
             auto old = paginate(m, format(c.workspace, p, pr.format));
             auto oldflat = flat(old);
             int idx = locate(old, pr);
             size_t block = oldflat.empty() ? 0 : oldflat[idx]->block;
             int line = oldflat.empty() ? 1 : oldflat[idx]->origin.line;
             if (a.has("caderno")) pr.format = format(c.workspace, p, a.get("caderno")).name;
             auto action = a.get("acao");
             if (action == "alternar") pr.format = pr.format == "A4" ? "B5" : "A4";
             auto pages = paginate(m, format(c.workspace, p, pr.format));
             auto v = flat(pages);
             idx = locate(pages, pr);
             if (action == "alternar" || a.has("caderno")) {
                 for (size_t i = 0; i < v.size(); ++i)
                     if (v[i]->block == block && v[i]->origin.line <= line) {
                         idx = int(i);
                         if (v[i]->origin.line == line) break;
                     }
             }
             if (a.has("bloco")) {
                 auto requested = integer(a.get("bloco"), -1);
                 for (size_t i = 0; i < v.size(); ++i)
                     if (int(v[i]->block) == requested) {
                         idx = int(i);
                         break;
                     }
             }
             if (a.has("linha")) {
                 int target = integer(a.get("linha"), 1);
                 auto origin = a.get("origem", path);
                 for (size_t i = 0; i < v.size(); ++i)
                     if (v[i]->origin.path == origin && v[i]->origin.line <= target) idx = int(i);
             }
             if (!v.empty()) {
                 int page = 0, begin = 0;
                 while (page + 1 < int(pages.size()) && idx >= begin + int(pages[page].size()))
                     begin += int(pages[page++].size());
                 if (action == "avancar") {
                     pr.done.insert(v[idx]->key);
                     idx = std::min(idx + 1, int(v.size()) - 1);
                 } else if (action == "recuar")
                     idx = std::max(0, idx - 1);
                 else if (action == "concluir") {
                     for (auto& b : pages[page]) pr.done.insert(b.key);
                     idx = std::min(begin + int(pages[page].size()), int(v.size()) - 1);
                 } else if (action == "anterior") {
                     if (page > 0) idx = begin - int(pages[page - 1].size());
                 } else if (action == "seguinte") {
                     if (page + 1 < int(pages.size())) idx = begin + int(pages[page].size());
                 } else if (!action.empty() && action != "alternar" && action != "posicionar")
                     throw Error("Ação de transcrição inválida.");
                 pr.anchor = v[idx]->key;
                 pr.index = idx;
                 pr.origin = v[idx]->origin.path;
                 pr.line = v[idx]->origin.line;
                 pr.excerpt = excerpt_of(v[idx]->content);
             }
             if (!action.empty() || a.has("caderno") || a.has("bloco") || a.has("linha")) {
                 save(c.workspace, p, path, pr);
                 if (action == "concluir")
                     record_change(c, "Scriptorium: folha concluída", {".studium/transcricao.json"});
             }
             Result r;
             r.changed = !action.empty() || a.has("caderno") || a.has("bloco") || a.has("linha");
             if (action.empty()) r.open = p + "/transcricao/" + path;
             return r;
         }},
        {"scriptorium figura",
         "",
         "<arquivo> <número>",
         "Abre figura no visualizador externo",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             auto m = compile(c.workspace, p, path_arg(a, true));
             int n = integer(a.word(1));
             for (auto& b : m.blocks)
                 if (b.kind == Kind::Figure && b.figure.number == n) {
                     if (b.figure.missing) throw Error("Arquivo ausente: " + b.figure.path);
                     Result r;
                     r.view = files::safe(root(c.workspace, p), b.figure.path);
                     r.view_background = true;
                     return r;
                 }
             throw Error("Figura não encontrada.");
         }},
        {"scriptorium exportar",
         "",
         "<arquivo>",
         "Exporta compilação Org sem metadados internos",
         {{"confirmar", "", "", "confirma sobrescrita"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a, true);
             if (path.starts_with("@")) throw Error("Use scriptorium exportar-manuscrito para a obra.");
             auto m = compile(c.workspace, p, path);
             if (m.error) throw Error("Resolva os erros de compilação antes de exportar.");
             auto dest =
                 "Scriptorium/Exportacoes/" +
                 (fragment_address(path) ? "fragmento-" + sha256(path).substr(0, 24) + ".org" : files::name(path));
             auto base = root(c.workspace, p);
             std::string out = "#+TITLE: " + m.title + "\n\n";
             for (auto& b : m.blocks) {
                 if (b.kind == Kind::Figure) {
                     auto& f = b.figure;
                     out += "#+CAPTION: " + f.caption + "\n#+LABEL: " + f.id + "\n#+ATTR_STUDIUM: :caderno-linhas " +
                            std::to_string(f.lines) + " :fonte " + f.source + "\n[[file:" +
                            files::relative(files::safe(base, "Scriptorium/Exportacoes"), files::safe(base, f.path)) +
                            "]]\n\n";
                 } else
                     out += (b.kind == Kind::Heading ? text::repeat("*", std::max(1, b.heading_level)) + " " : "") +
                            b.content + "\n\n";
             }
             auto target = files::safe(base, dest);
             if (files::exists(target) && !a.has("confirmar"))
                 throw Error("Exportação já existe. Use --confirmar para sobrescrever.");
             files::make_directories(files::parent(target));
             files::write_atomic(target, out);
             record_change(c, "Scriptorium: exportar " + files::name(path), {dest});
             return changed("Exportação: " + dest);
         }}};
}

}  // namespace studium::scriptorium
