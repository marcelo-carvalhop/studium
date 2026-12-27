// The general commands of projects and documents: ir, projeto, nota (legacy), modelos, referencias, busca.
#include "app/commands_interno.hpp"
#include "core/dicionario.hpp"
#include "core/exemplaria.hpp"
#include "base/sha256.hpp"
#include "app/commands.hpp"
#include "core/bibliotheca.hpp"
#include "core/copia.hpp"
#include "core/assinatura.hpp"
#include "core/credito.hpp"
#include "core/lixeira.hpp"
#include "app/diagnostico.hpp"
#include "app/operacoes.hpp"
#include "app/teclas.hpp"
#include "core/backup.hpp"
#include "core/integridade.hpp"
#include "core/recuperacao.hpp"
#include "core/espaco.hpp"
#include "core/settings.hpp"
#include "core/diarium.hpp"
#include "core/planejamento.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/perfis.hpp"
#include "core/revisao.hpp"
#include "core/scriptorium.hpp"
#include "core/edicoes.hpp"
#include "core/promocao.hpp"
#include "core/submissoes.hpp"
#include "core/investigatio.hpp"
#include "core/memoria.hpp"
#include "core/praesentatio.hpp"
#include "core/indice.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <ctime>
#include <cstdlib>

#include "app/app.hpp"
#include "app/editors.hpp"
#include "app/session.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "embedded.hpp"
#include "core/fundacao.hpp"

namespace studium {

namespace {

using namespace detail;

Result cmd_go(Context& c, const Arguments& a) {
    std::string address = a.rest();
    if (address.empty())
        address = ":";          // no destination: the launcher asks for it
    else if (!c.interactive) {  // from the shell: which project does the address belong to?
        const std::string word = text::plain(address);
        bool known = c.workspace.has_project(address.substr(0, address.find('/')));
        for (const PanelName& p : panel_names()) {
            char code[8];
            std::snprintf(code, sizeof code, "=%03d", p.code);
            known = known || (!p.project && (word == p.word || address == code));
        }
        if (!known) address = c.need_project() + "/" + address;
    }
    Result r;
    r.open = address == ":" && !c.project.empty() && !c.interactive ? c.project + "/:" : address;
    return r;
}

Result cmd_project_new(Context& c, const Arguments& a) {
    Draft d;
    d.title = a.rest();
    d.id = a.get("id");
    d.description = a.get("resumo");
    d.question = a.get("pergunta");
    d.advisor = a.get("orientacao");
    d.area = a.get("area");
    d.keywords = a.get("palavras");
    d.citation = a.get("norma");
    d.institution = a.get("instituicao", c.workspace.setting("institution"));
    d.department = a.get("departamento", c.workspace.setting("department"));
    d.programme = a.get("programa", c.workspace.setting("programme"));
    const Date today = Moment::now().date;
    if (a.has("natureza")) {
        const Nature* n = find_nature(a.get("natureza"));
        if (!n) {
            std::vector<std::string> keys;
            for (const Nature& k : natures()) keys.emplace_back(k.key);
            throw Error("Natureza desconhecida: " + a.get("natureza") + ". Use: " + text::join(keys, ", ") + ".");
        }
        d.nature = n->key;
    }
    if (a.has("inicio")) d.start = need_date(a.get("inicio"), today);
    if (a.has("entrega")) d.delivery = need_date(a.get("entrega"), today);
    d.milestones = a.has("marcos");
    const Project p = fundacao::create(c.workspace, d);
    if (!a.has("sem-versoes") && History::available() && c.workspace.setting("versoes", "automatico") == "automatico") {
        History(c.workspace.project_path(p.id)).start(c.workspace.setting("author"));
    }
    Result r = say("Projeto criado: " + p.id + ".");
    r.text = c.interactive ? "" : c.workspace.project_path(p.id);
    r.open = p.id;
    r.changed = true;
    return r;
}

Result cmd_project_list(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Projeto", "Título", "Estado", "Área", "Entrega"};
    r.json = Json::array();
    for (const Project& p : c.workspace.projects()) {
        const Json j = project_json(c, p);
        const auto delivery = Date::parse(j.str("delivery"), Date{0});
        r.rows.push_back({p.id, text::printable(p.title), p.status, p.area, delivery ? delivery->br() : ""});
        r.json.push(j);
    }
    for (const Project& p : c.workspace.unreadable_projects()) {
        r.rows.push_back({p.id, text::printable(p.problem), "ilegível", "", ""});
        r.json.push(Json::object().set("id", p.id).set("status", "ilegivel").set("problem", p.problem));
    }
    r.open = "=000";
    return r;
}

std::string chosen_project(Context& c, const Arguments& a) {
    return c.project = a.words.empty() ? c.need_project() : c.workspace.project(a.words[0]).id;
}

Result cmd_project_show(Context& c, const Arguments& a) {
    Result r;
    r.json = project_json(c, c.workspace.project(chosen_project(c, a)));
    r.text = r.json.dump();
    r.open = c.project;
    return r;
}

Result cmd_project_open(Context& c, const Arguments& a) {
    Result r;
    r.open = chosen_project(c, a);
    return r;
}

Result cmd_project_edit(Context& c, const Arguments& a) {
    Result r;
    r.edit = c.workspace.document_path(chosen_project(c, a), "projeto.org");
    return r;
}

Result cmd_project_record(Context& c, const Arguments& a) {
    Result r;
    r.open = chosen_project(c, a) + "/ficha";
    return r;
}

// ------------------------------------------------------------------ documents

// v0.1.1 wrote the project before the other arguments: `note new tcc "Título"`.
Arguments legacy_project(Context& c, const Arguments& a, size_t minimum) {
    Arguments out = a;
    if (!c.interactive && a.words.size() >= minimum && text::slug(a.words[0]) == a.words[0] &&
        c.workspace.has_project(a.words[0])) {
        c.project = a.words[0];
        out.words.erase(out.words.begin());
    }
    c.project = c.need_project();
    return out;
}

Result cmd_note_new(Context& c, const Arguments& raw) {
    const Arguments a = legacy_project(c, raw, 2);
    const Document d = c.workspace.new_document(c.project, a.rest(), a.get("modelo", "nota"));
    record_change(c, files::parent(d.path).substr(0, d.path.find('/')) + ": novo documento, " + d.title, {d.path});
    Result r = say("Documento criado: " + d.path + ".");
    r.open = c.project + "/" + d.path;
    if (a.has("abrir")) r.edit = c.workspace.document_path(c.project, d.path);
    r.changed = true;
    return r;
}

Result cmd_note_list(Context& c, const Arguments& raw) {
    const Arguments a = legacy_project(c, raw, 1);
    Result r;
    r.heads = {"Documento", "Título"};
    r.json = Json::array();
    for (const Document& d : c.workspace.documents(c.project, a.get("modulo"))) {
        r.rows.push_back({d.path, d.title});
        r.json.push(Json::object()
                        .set("project", d.project)
                        .set("relative", d.path)
                        .set("title", d.title)
                        .set("size", static_cast<long long>(d.size))
                        .set("modified", d.modified));
    }
    r.open = c.project + "/" + a.get("modulo", "notae");
    return r;
}

Result cmd_note_open(Context& c, const Arguments& raw) {
    const Arguments a = legacy_project(c, raw, 2);
    Result r;
    r.edit = c.workspace.document_path(c.project, a.word(0));
    return r;
}

Result cmd_templates(Context&, const Arguments&) {
    Result r;
    r.heads = {"Modelo", "Destino", "Descrição"};
    for (const Template& t : kTemplates)
        r.rows.push_back({std::string(t.key), std::string(t.folder), std::string(t.label)});
    return r;
}

Result cmd_references(Context& c, const Arguments& raw) {
    legacy_project(c, raw, 1);
    Result r;
    r.heads = {"Chave", "Ano", "Autoria", "Título"};
    r.json = Json::array();
    for (const Reference& x : c.workspace.references(c.project)) {
        r.rows.push_back({x.key, x.year, x.author, x.title});
        r.json.push(Json::object()
                        .set("key", x.key)
                        .set("type", x.type)
                        .set("author", x.author)
                        .set("title", x.title)
                        .set("year", x.year));
    }
    r.open = c.project + "/bibliotheca";
    return r;
}

// busca: the index chooses the documents, their text as it is now decides (core/indice.hpp). The project of the
// context, or every project with --todos (and without a project); the Diarium only with --diario, and with the
// projects only when --todos says so too.
Result cmd_search(Context& c, const Arguments& a) {
    const int limit = std::atoi(a.get("limite", "100").c_str());
    const int page = std::atoi(a.get("pagina", "1").c_str());
    indice::Query q = indice::parse(a.rest(), Moment::now().date);
    q.accents = !a.has("sem-acentos");
    std::vector<std::string> scopes;
    if (a.has("diario") && !a.has("todos")) {
        scopes.emplace_back(indice::kDiary);
    } else {
        if (a.has("todos") || c.project.empty())
            for (const Project& p : c.workspace.projects()) scopes.push_back(p.id);
        else
            scopes.push_back(c.workspace.project(c.project).id);
        if (a.has("diario")) scopes.emplace_back(indice::kDiary);
    }
    if (c.interactive && !c.project.empty() && !a.has("todos") && !a.has("diario")) {
        Result r;
        r.open = c.project + "/busca/" + a.rest();
        return r;
    }
    const indice::Page found = indice::search(c.workspace, scopes, q, limit, page);
    Result r;
    r.heads = {"Local", "Trecho"};
    r.json = Json::array();
    for (const indice::Hit& m : found.hits) {
        const bool diary = m.scope == indice::kDiary;
        r.rows.push_back(
            {(diary ? "" : m.scope + "/") + m.path + (m.line ? ":" + std::to_string(m.line) : ""), m.excerpt});
        // The fields of 0.15 first, as the editors read them; then what the filters added.
        r.json.push(Json::object()
                        .set("project", diary ? std::string() : m.scope)
                        .set("relative", m.path)
                        .set("line", m.line)
                        .set("excerpt", m.excerpt)
                        .set("title", m.title)
                        .set("kind", m.kind)
                        .set("scope", diary ? "diario" : "projeto"));
    }
    if (found.hits.empty()) r.message = page > 1 ? "Nenhuma ocorrência nesta página." : "Nenhuma ocorrência.";
    if (found.more) r.message = "Há mais: --pagina " + std::to_string(page + 1) + ".";
    return r;
}

// ------------------------------------------------------------------ agenda

}  // namespace

std::vector<Command> project_commands() {
    return {
        {"ir", "go;abrir", "[endereço]", "Abre um projeto, módulo, documento ou painel", {}, Scope::Everywhere, cmd_go},

        {"projeto novo",
         "projeto nova;project new",
         "<título>",
         "Cria um projeto",
         {{"id", "", "<id>", "identificador; padrão: derivado do título"},
          {"natureza", "", "<natureza>", "legado: use scriptorium composicao tipo para novas obras"},
          {"inicio", "", "<data>", "início; padrão: hoje"},
          {"entrega", "", "<data>", "entrega final"},
          {"marcos", "", "", "propõe marcos intermediários até a entrega"},
          {"orientacao", "", "<nome>", "quem orienta"},
          {"instituicao", "", "<nome>", "instituição"},
          {"departamento", "", "<nome>", "departamento, faculdade ou centro"},
          {"programa", "", "<nome>", "curso ou programa de pós-graduação"},
          {"area", "", "<área>", "área do conhecimento"},
          {"pergunta", "", "<texto>", "pergunta de pesquisa"},
          {"resumo", "description", "<texto>", "resumo em uma linha"},
          {"palavras", "", "<lista>", "palavras-chave"},
          {"norma", "", "<norma>", "legado: use scriptorium composicao norma para novas obras"},
          {"sem-versoes", "", "", "não inicia o histórico"}},
         Scope::Everywhere,
         cmd_project_new},

        {"projeto lista", "project list;projetos", "", "Lista os projetos", {}, Scope::Everywhere, cmd_project_list},

        {"projeto abre",
         "projeto abrir",
         "[projeto]",
         "Abre o projeto na interface",
         {},
         Scope::Everywhere,
         cmd_project_open},

        {"projeto mostra",
         "project show",
         "[projeto]",
         "Mostra os dados do projeto em JSON",
         {},
         Scope::Shell,
         cmd_project_show},

        {"projeto edita",
         "project open",
         "[projeto]",
         "Abre projeto.org no editor",
         {},
         Scope::Everywhere,
         cmd_project_edit},

        {"projeto ficha",
         "",
         "[projeto]",
         "Altera a ficha: área, orientação, pergunta, prazo",
         {},
         Scope::Everywhere,
         cmd_project_record},

        {"nota nova",
         "note new;nota novo;documento novo",
         "<título>",
         "Cria um documento a partir de um modelo",
         {{"modelo", "template", "<modelo>",
           "nota, fichamento, hipotese, experimento, texto, revisao, reuniao, progresso"},
          {"abrir", "open", "", "abre no editor em seguida"}},
         Scope::Everywhere,
         cmd_note_new},

        {"nota lista",
         "note list;documentos",
         "",
         "Lista os documentos do projeto",
         {{"modulo", "module", "<módulo>", "somente um módulo"}},
         Scope::Everywhere,
         cmd_note_list},

        {"nota abre",
         "note open;nota abrir;edita",
         "<caminho>",
         "Abre um documento no editor",
         {},
         Scope::Everywhere,
         cmd_note_open},

        {"modelos", "templates list;templates", "", "Lista os modelos de documento", {}, Scope::Shell, cmd_templates},

        {"referencias", "refs", "", "Lista as referências do arquivo BibTeX", {}, Scope::Everywhere, cmd_references},

        {"busca",
         "search;buscar",
         "<expressão>",
         "Procura um texto nos documentos, com filtros: tipo:, etiqueta:, autor:, desde:, ate:, estado:, id:, em:",
         {{"limite", "limit", "<n>", "resultados por página; padrão: 100"},
          {"pagina", "", "<n>", "página dos resultados; padrão: 1"},
          {"todos", "", "", "todos os projetos"},
          {"diario", "", "", "o Diarium; com --todos, também os projetos"},
          {"sem-acentos", "", "", "acao encontra ação"}},
         Scope::Everywhere,
         cmd_search}};
}

}  // namespace studium
