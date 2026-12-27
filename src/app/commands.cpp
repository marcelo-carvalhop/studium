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

namespace studium {

std::string Arguments::get(std::string_view name, std::string_view fallback) const {
    const auto it = options.find(name);
    return it == options.end() || it->second.empty() ? std::string(fallback) : it->second;
}

std::string Arguments::word(size_t i, std::string_view fallback) const {
    return i < words.size() ? words[i] : std::string(fallback);
}

std::string Arguments::rest(size_t from) const {
    std::string out;
    for (size_t i = from; i < words.size(); ++i) out += (out.empty() ? "" : " ") + words[i];
    return out;
}

int ProgressReport::percent() const {
    if (total <= 0) return -1;
    return static_cast<int>(std::clamp<long long>(static_cast<long long>(done) * 100 / total, 0, 100));
}
std::string ProgressReport::text() const {
    std::string out = step;
    if (total > 0)
        out += (out.empty() ? "" : ", ") + text::number(done) + " de " + text::number(total) + " (" +
               std::to_string(percent()) + " %)";
    else if (done > 0)
        out += (out.empty() ? "" : ", ") + text::number(done);
    return out;
}
std::string Context::need_project() const {
    if (!project.empty()) return project;
    const auto all = workspace.projects();
    if (all.size() == 1) return all[0].id;
    std::vector<std::string> ids;
    for (const Project& p : all) ids.push_back(p.id);
    if (ids.empty()) throw Error("Nenhum projeto neste espaço. Crie um com: studium projeto novo \"Título\"");
    throw Error("Informe o projeto com -p. Disponíveis: " + text::join(ids, ", ") + ".");
}

std::string unconfirmed_note() {
    const std::vector<std::string> paths = files::take_unconfirmed();
    if (paths.empty()) return {};
    std::string more;
    if (paths.size() > 1)
        more = " e de mais " + text::count(static_cast<long>(paths.size() - 1), "arquivo", "arquivos");
    return "O sistema não confirmou a gravação de " + files::shorten(paths.front()) + more +
           " no disco; confira antes de desligar o computador.";
}

void record_change(const Context& context, std::string_view message, const std::vector<std::string>& paths) {
    // A project of an older version gets its origin at its first change: who it belongs to is fixed from then on.
    std::vector<std::string> recorded = paths;
    try {
        if (!context.project.empty() && origem::ensure(context.workspace, context.project)) {
            recorded.emplace_back(origem::kFile);
            recorded.emplace_back("project.json");
        }
    } catch (const Error&) {
        // an unreadable ficha is reported by the command that reads it
    }
    if (context.workspace.setting("versoes", "automatico") != "automatico" || !History::available()) return;
    History history(context.workspace.project_path(context.project));
    if (!history.active()) return;
    try {
        history.record(message, context.workspace.setting("author"), recorded);
    } catch (const Error& e) {
        // The change is in the folder; only its version is missing, and Versões shows it as not recorded.
        throw Error(std::string("A alteração foi gravada, mas a versão não foi registrada: ") + e.what() +
                    " Ela aparece em Versões como não registrada.");
    }
}

int pack_threshold(const Workspace& workspace) {
    const std::string chosen = workspace.setting("compactacao", "256");
    if (chosen == "manual") return 0;
    return chosen == "1024" ? 1024 : History::kPackAfter;
}

QuickEntry parse_quick_entry(std::string_view input, Date today) {
    std::vector<std::string> words;
    for (std::string& w : text::split(text::trim(input), ' '))
        if (!w.empty()) words.push_back(std::move(w));
    QuickEntry out;
    const auto drop_links = [&] {
        while (words.size() > 1) {
            const std::string w = text::plain(words.back());
            if (w != "as" && w != "em" && w != "dia" && w != "no" && w != "na" && w != "ate" && w != "para" && w != "-")
                break;
            words.pop_back();
        }
    };
    for (int pass = 0; pass < 2; ++pass) {
        if (!out.time && words.size() > 1) {
            if (const auto t = parse_time(words.back())) {
                out.time = t;
                words.pop_back();
                drop_links();
            }
        }
        if (!out.date) {
            for (size_t n = std::min<size_t>(5, words.size() > 1 ? words.size() - 1 : 0); n >= 1; --n) {
                std::string tail;
                for (size_t i = words.size() - n; i < words.size(); ++i) tail += (tail.empty() ? "" : " ") + words[i];
                if (const auto d = Date::parse(tail, today)) {
                    out.date = d;
                    words.resize(words.size() - n);
                    drop_links();
                    break;
                }
            }
        }
    }
    out.title = text::join(words, " ");
    if (text::starts_with(text::plain(out.title), "reuniao")) out.kind = EntryKind::Meeting;
    return out;
}

const std::vector<PanelName>& panel_names() {
    static const std::vector<PanelName> all = {
        {0, "inicio", "Início", false},
        {1, "novo-projeto", "Novo projeto", false},
        {8, "copias", "Cópias de projetos", false},
        {9, "lixeira", "Lixeira", false},
        {10, "operacoes", "Operações", false},
        {20, "configuracoes", "Configuração geral", false},
        {25, "protecao", "Proteção do espaço", false},
        {26, "chaves", "Chaves conhecidas", false},
        {27, "diagnostico", "Diagnóstico", false},
        {30, "diario", "Diarium", false},
        {31, "diario-nova", "Nova entrada do diário", false},
        {32, "diario-materiais", "Materiais dos projetos", false},
        {33, "diario-levar", "Levar ao projeto", false},
        {35, "diario-entrada", "Entrada do diário", false},
        {36, "agenda-pessoal", "Agenda pessoal", false},
        {90, "ajuda", "Ajuda", false},
        {91, "ajuda-tela", "Ajuda da tela", false},
        {100, "visao-geral", "Visão geral do projeto", true},
        {102, "contribuicoes", "Contribuições", true, 103},
        {103, "ficha", "Ficha do projeto", true},
        {107, "copia", "Cópia do projeto", true},
        {108, "papeis", "Papéis de uma pessoa", true, 102},
        {110, "bibliotheca", "Bibliotheca", true},
        {111, "referencia-nova", "Nova referência", true, 110},
        {112, "referencia", "Ficha bibliográfica", true, 110},
        {113, "referencia-alterar", "Alterar referência", true, 110},
        {114, "referencia-historico", "Histórico da referência", true, 110},
        {116, "referencia-estilos", "Estilos bibliográficos", true, 110},
        {117, "referencia-auditoria", "Auditoria bibliográfica", true, 110},
        {118, "referencia-importar", "Importar arquivo", true, 110},
        {120, "notae", "Notae", true},
        {121, "nota-nova", "Nova nota", true, 120},
        {122, "nota-ficha", "Ficha da nota", true, 120},
        {123, "nota-alterar", "Alterar ficha da nota", true, 120},
        {124, "nota-historico", "Histórico do Notae", true, 120},
        {126, "nota-tarefas", "Agenda do Notae", true, 120},
        {127, "nota-vinculos", "Vínculos da nota", true, 120},
        {128, "nota-promocao", "Promoção editorial", true, 120},
        {130, "investigatio", "Investigatio", true},
        {131, "experimento-novo", "Novo registro científico", true, 130},
        {132, "experimento", "Ficha experimental", true, 130},
        {135, "diario-cientifico", "Diário científico", true, 130},
        {140, "scriptorium", "Scriptorium", true},
        {141, "secao-nova", "Nova seção de manuscrito", true, 140},
        {142, "bibliotecas-redacao", "Dictionarium — dicionário científico", true, 140},
        {143, "composicao", "Composição do manuscrito", true, 140},
        {144, "transcricao", "Sessão de transcrição", true, 140},
        {145, "manuscrito", "Leitor de manuscrito", true, 140},
        {146, "exportacao-manuscrito", "Exportação do manuscrito", true, 140},
        {147, "obras", "Obras do projeto", true, 140},
        {148, "autoria-editorial", "Autoria editorial", true, 143},
        {149, "ficha-editorial", "Ficha editorial", true, 143},
        {150, "memoria", "Memoria", true},
        {151, "cartao-novo", "Novo cartão de revisão", true, 150},
        {154, "revisao", "Sessão de revisão", true, 150},
        {155, "cartao", "Cartão de revisão", true, 150},
        {160, "agenda", "Agenda", true},
        {161, "novo-agendamento", "Novo agendamento", true},
        {162, "dia", "Dia da agenda", true},
        {164, "cronograma", "Cronograma", true, 160},
        {165, "semana", "Semana", true, 160},
        {170, "praesentatio", "Praesentatio", true},
        {171, "pacote-novo", "Novo pacote de comunicação", true, 170},
        {172, "pacote", "Composição do pacote", true, 170},
        {175, "previa", "Prévia da publicação", true, 170},
        {180, "versoes", "Versões", true},
        {184, "edicoes-editoriais", "Edições congeladas", true, 143},
        {185, "exemplaria", "Exemplaria", true, 143},
        {186, "recentes", "Recentes", true, 180},
        {190, "busca", "Busca", true},
    };
    return all;
}

std::vector<Target> index_targets(const Workspace& workspace, std::string_view project) {
    std::vector<Target> out;
    const auto code = [](int c) {
        char b[8];
        std::snprintf(b, sizeof b, "%03d", c);
        return std::string(b);
    };
    for (const PanelName& p : panel_names()) {
        if (p.project && project.empty()) continue;
        std::string detail = "STU" + code(p.code);
        if (p.code >= 110 && p.code <= 170 && p.code % 10 == 0)
            detail += "  " + std::string(kModules[static_cast<size_t>(p.code / 10 - 11)].label);
        out.push_back(
            {"painel",
             std::string(p.title),
             detail,
             (p.project ? std::string(project) + "/" : "=") + (p.project ? std::string(p.word) : code(p.code)),
             {},
             0});
    }
    if (!project.empty()) {
        const std::string id(project);
        for (const auto& r : bib::list(workspace, id))
            out.push_back({"referência", r.key, r.get("title"), id + "/referencia/" + r.key, {}, 0});
        for (const Document& d : workspace.documents(project))
            out.push_back({"arquivo", d.title, d.path, id + "/" + d.path, d.path, 0});
        Agenda agenda(workspace.project_path(project));
        agenda.load();
        for (const Entry& e : agenda.entries()) {
            if (e.done) continue;
            out.push_back({std::string(kind_label(e.kind)), e.title, e.date.br(), id + "/dia/" + e.date.iso(), e.path,
                           e.line + 1});
        }
    }
    for (const Project& p : workspace.projects()) {
        if (p.id != project) out.push_back({"projeto", p.title, p.id, p.id, {}, 0});
    }
    return out;
}

namespace {

using Words = std::vector<std::string>;

Result say(std::string message) {
    Result r;
    r.message = std::move(message);
    return r;
}

Json entry_json(const Entry& e) {
    Json tags = Json::array();
    for (const std::string& t : e.tags) tags.push(t);
    return Json::object()
        .set("id", e.id)
        .set("title", e.title)
        .set("kind", kind_label(e.kind))
        .set("date", e.date.iso())
        .set("time", e.time ? format_time(*e.time) : "")
        .set("done", e.done)
        .set("relative", e.path)
        .set("line", e.line + 1)
        .set("note", e.note)
        .set("tags", tags);
}

Json project_json(const Context& c, const Project& p) {
    Agenda agenda(c.workspace.project_path(p.id));
    agenda.load();
    Json j = p.json();
    const Entry* delivery = agenda.delivery();
    j.set("delivery", delivery ? delivery->date.iso() : "");
    if (delivery) j.set("days_left", delivery->date - Moment::now().date);
    j.set("open_entries", agenda.open_count());
    j.set("late_entries", agenda.late_count(Moment::now().date));
    j.set("path", c.workspace.project_path(p.id));
    return j;
}

Date need_date(std::string_view s, Date today) {
    if (const auto d = Date::parse(s, today)) return *d;
    throw Error("Data não reconhecida: " + std::string(s) + ". Exemplos: 30/06/2027, 30 jun, sexta, +10d, +3s");
}

Entry need_entry(const Agenda& agenda, std::string_view id) {
    if (const Entry* e = agenda.find(id)) return *e;
    if (const auto o = agenda.occurrence(id)) return *o;  // a later date of a series
    throw Error("Entrada não encontrada: " + std::string(id) + ". Consulte: studium agenda lista");
}

Agenda open_agenda(const Context& c) {
    Agenda a(c.workspace.project_path(c.project));
    a.load();
    return a;
}

History open_history(const Context& c) {
    History h(c.workspace.project_path(c.project));
    h.load();
    return h;
}

// ------------------------------------------------------------------ general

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

Result cmd_init(Context& c, const Arguments& a) {
    const auto optional = [&](std::string_view name) {
        return a.has(name) ? std::optional(a.options.find(name)->second) : std::nullopt;
    };
    c.workspace.init(optional("autor"), optional("editor"));
    return say("Espaço de trabalho pronto em " + files::shorten(c.workspace.root()) + ".");
}

// A first run never changes the real workspace. Keep the example in a private
// directory until the person chooses to remove it; no network is needed.
Result cmd_tutorial(Context&, const Arguments&) {
    const std::string base = files::join(files::state_root(), "tutoriais");
    files::make_directories(base, 0700);
    std::string path = files::join(base, "studium-tutorial-XXXXXX");
    if (!::mkdtemp(path.data())) throw Error("Não foi possível criar o diretório do tutorial.");
    try {
        Workspace example(files::join(path, "Studium"));
        example.init("Pessoa de demonstração", {});
        Draft draft;
        draft.title = "Investigação de exemplo";
        draft.id = "exemplo";
        draft.description = "Projeto sintético para praticar o fluxo de pesquisa do Studium.";
        draft.nature = "projeto";
        example.create(draft);
        files::write_new(files::join(path, "fonte.txt"),
                         "Fonte sintética para o tutorial. Não constitui evidência científica.\n");
        const auto quoted = [](std::string_view value) {
            std::string out = "'";
            for (const char c : value) {
                if (c == '\'')
                    out += "'\\''";
                else
                    out += c;
            }
            return out + "'";
        };
        const std::string command = "studium --root " + quoted(example.root());
        Result r;
        r.message = "Tutorial criado em " + example.root() + ". O espaço habitual não foi alterado.";
        r.text = "1. Abra o projeto e explore os módulos: " + command +
                 " exemplo\n"
                 "2. Cadastre uma fonte: " +
                 command + " referencia nova 'Fonte de exemplo' -p exemplo --arquivo " +
                 quoted(files::join(path, "fonte.txt")) +
                 "\n"
                 "3. Registre uma nota: " +
                 command +
                 " notae nova 'Observação de exemplo' -p exemplo\n"
                 "4. Crie uma seção: " +
                 command +
                 " scriptorium nova 'Introdução' -p exemplo\n"
                 "5. Edite a seção no Scriptorium (F4 ou e) e organize o manuscrito.\n"
                 "6. Exporte em Org: " +
                 command +
                 " scriptorium exportar-manuscrito -p exemplo --formato org\n"
                 "7. Confira: " +
                 command +
                 " integridade verifica\n"
                 "Ao terminar, conserve ou remova o diretório de demonstração " +
                 path + ".";
        files::write_new(files::join(path, "GUIA.txt"), r.text + "\n");
        return r;
    } catch (...) {
        files::remove_tree(path);
        throw;
    }
}

Result cmd_path(Context& c, const Arguments& a) {
    Result r;
    std::string id = c.project;
    if (!a.words.empty()) id = a.words[0];
    r.text = id.empty() ? c.workspace.root() : c.workspace.project_path(id);
    return r;
}

// Every setting of this Studium, from the one table that the general configuration screen also shows.
Result cmd_config_show(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Nome", "Valor", "Para quê"};
    for (const settings::Setting& s : settings::all()) {
        const std::string v = settings::value(c.workspace, s);
        r.rows.push_back({std::string(s.name),
                          v.empty() ? std::string(s.key == "chave" ? "automática" : "(vazio)") : settings::shown(s, v),
                          std::string(s.help)});
    }
    r.json = c.workspace.config();
    r.open = "=020";
    return r;
}

Result cmd_config_set(Context& c, const Arguments& a) {
    const settings::Setting* s = settings::find(a.word(0));
    if (!s) {
        std::vector<std::string> names;
        for (const settings::Setting& each : settings::all()) names.emplace_back(each.name);
        throw Error("Configuração desconhecida: " + a.word(0) + ". Use: " + text::join(names, ", ") + ".");
    }
    const std::string stored = settings::check(*s, a.rest(1));
    c.workspace.configure(std::string(s->key), stored);
    Result r =
        say("Configuração gravada: " + std::string(s->name) + " = " +
            (stored.empty() ? std::string(s->key == "chave" ? "automática" : "(vazio)") : settings::shown(*s, stored)) +
            ".");
    r.changed = true;
    return r;
}

// What is wrong with the configuration file, without touching it.
Result cmd_config_check(Context& c, const Arguments&) {
    Result r;
    const auto issues = settings::review(c.workspace);
    r.heads = {"Chave", "O que há"};
    Json list = Json::array();
    long problems = 0;
    for (const settings::Issue& i : issues) {
        r.rows.push_back({i.key.empty() ? "(o arquivo)" : i.key, i.text});
        list.push(Json::object()
                      .set("chave", i.key)
                      .set("texto", i.text)
                      .set("critico", i.critical)
                      .set("informativo", i.info));
        problems += !i.info;
    }
    const std::string file = files::shorten(files::join(c.workspace.root(), ".studium/config.json"));
    if (r.rows.empty()) r.heads.clear();  // then the message is what is said, in a terminal or a pipe
    r.json = Json::object().set("formato", 1).set("arquivo", file).set("problemas", list);
    r.message = problems == 0 ? "A configuração está em ordem: " + file + "."
                              : text::count(problems, "problema", "problemas") + " em " + file +
                                    ". Nada foi alterado. Para corrigir: config repara";
    return r;
}

// Corrects the configuration file, once confirmed: a value that is not accepted leaves it (the default applies);
// a file that cannot be read is kept aside and a new one starts. The file as it was is always kept.
Result cmd_config_repair(Context& c, const Arguments& a) {
    const std::string path = files::join(c.workspace.root(), ".studium/config.json");
    const auto issues = settings::review(c.workspace);
    bool whole = false;
    std::vector<std::string> keys, plan;
    for (const settings::Issue& i : issues) {
        if (i.info) continue;
        if (i.key.empty()) {
            whole = true;
        } else {
            keys.push_back(i.key);
            plan.push_back(i.key + " sai do arquivo, e vale o padrão.");
        }
    }
    Result r;
    if (!whole && keys.empty()) {
        r.message = "A configuração está em ordem; nada a reparar.";
        return r;
    }
    const files::Loaded before = files::load(path, 1u << 20);
    if (whole) {
        // A file of a newer Studium is that version's to read: it is never replaced here.
        bool newer = false;
        if (before.ok()) try {
                const Json raw = Json::parse(before.bytes);
                newer = raw.is_object() && raw.num("schema_version") > kWorkspaceSchema;
            } catch (const std::exception&) {}
        if (newer)
            throw Error("A configuração é de uma versão mais nova do Studium; nada é reparado por esta. Use a versão "
                        "que a escreveu.");
        plan = {"O arquivo atual fica guardado ao lado, com o nome config.json.ilegivel-<data>, e uma configuração "
                "nova começa com os padrões (a autoria fica em branco: copie de lá o que quiser manter)."};
    }
    if (!a.has("confirmar")) {
        r.text = "Nada foi alterado. Com --confirmar:\n  " + text::join(plan, "\n  ") +
                 "\nA configuração de agora fica guardada antes.";
        return r;
    }
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&t, &local);
    char moment[32];
    std::strftime(moment, sizeof moment, "%Y%m%d-%H%M%S", &local);
    const files::WriteLock writers(path);
    if (whole) {
        const std::string aside = path + ".ilegivel-" + moment;
        files::rename(path, aside);
        c.workspace.init(std::nullopt, std::nullopt);
        r.message = "Configuração recomeçada com os padrões. A anterior ficou em " + files::shorten(aside) + ".";
    } else {
        if (!before.ok()) throw Error("Não foi possível ler " + files::shorten(path) + " (" + before.reason() + ").");
        const std::string kept = path + ".anterior-" + moment;
        files::copy_verified(path, kept);
        Json j = Json::parse(before.bytes);
        for (const std::string& k : keys) j.erase(k);
        files::replace(path, j.dump() + "\n", before, 0600);
        r.message = "Configuração reparada: " + text::join(keys, ", ") +
                    (keys.size() == 1 ? " voltou ao padrão." : " voltaram ao padrão.") + " A anterior ficou em " +
                    files::shorten(kept) + ".";
    }
    r.changed = true;
    return r;
}

Result cmd_quit(Context&, const Arguments&) {
    Result r;
    r.quit = true;
    return r;
}

}  // namespace

// The command groups that belong to a screen: its help shows them first, and `ajuda =112` lists them.
std::vector<std::string_view> command_groups(int code) {
    if (code >= 110 && code < 120) return {"referencia", "referencias", "matriz"};
    if (code >= 120 && code < 130) return {"notae", "nota"};
    if (code >= 130 && code < 140) return {"investigatio"};
    if (code >= 140 && code < 150) return {"scriptorium"};
    if (code >= 150 && code < 160) return {"memoria"};
    if (code >= 160 && code < 170) return {"agenda"};
    if (code >= 170 && code < 180) return {"praesentatio"};
    if (code == 184 || code == 185) return {"scriptorium"};
    if (code >= 180 && code < 190) return {"versao"};
    if (code >= 100 && code < 110) return {"projeto", "agenda", "versao"};
    if (code >= 30 && code < 40) return {"diario"};
    if (code == 9) return {"lixeira"};
    if (code == 10) return {"tarefas", "recuperacao", "backup"};
    if (code == 27) return {"integridade", "backup", "recuperacao"};
    if (code == 8 || code == 0) return {"projeto", "copias", "lixeira", "recuperacao", "backup", "tarefas"};
    if (code >= 20 && code < 30) return {"config", "editor", "chave", "chaves", "espaco"};
    if (code == 190) return {"busca", "indice"};
    return {};
}

// The commands that act on what each screen shows, in the order they are useful there; each entry is a command
// or the start of several ("scriptorium exemplaria"). The help of the screen (STU091) lists them, and the reference
// (STU090) shows them before the rest of the module. A test keeps every entry pointing at commands that exist.
const std::map<int, std::vector<std::string_view>>& screen_command_table() {
    static const std::map<int, std::vector<std::string_view>> table = {
        {0,
         {"projeto novo", "projeto lista", "projeto abre", "projeto importa", "projeto exclui", "tutorial", "busca"}},
        {1, {"projeto novo", "projeto importa", "tutorial"}},
        {8, {"copias", "projeto exporta", "projeto importa", "projeto confere", "projeto origem"}},
        {9, {"lixeira"}},
        {10, {"tarefas", "recuperacao", "backup"}},
        {20, {"config", "editor", "teclas", "teclado"}},
        {25, {"espaco"}},
        {26, {"chaves", "chave"}},
        {27, {"diagnostico", "integridade", "indice", "recuperacao verifica", "backup verifica"}},
        {30,
         {"diario nova", "diario hoje", "diario lista", "diario busca", "diario mostra", "diario colecao",
          "diario indice", "diario exporta", "diario backup"}},
        {31, {"diario nova", "diario hoje", "diario completa"}},
        {32, {"diario materiais", "diario insere"}},
        {33, {"diario leva"}},
        {35,
         {"diario mostra", "diario edita", "diario nota", "diario insere", "diario relaciona", "diario relacoes",
          "diario leva", "diario revisao", "diario retira", "diario restaura"}},
        {36, {"agenda nova", "agenda lista", "agenda semana", "agenda conclui", "agenda adia", "agenda remove"}},
        {90, {"ajuda", "comandos", "teclas lista"}},
        {100,
         {"projeto ficha", "projeto mostra", "projeto edita", "projeto exporta", "projeto confere", "versao registra",
          "versao lista", "agenda semana"}},
        {102, {"projeto papeis", "projeto papel", "projeto coautoria"}},
        {103, {"projeto ficha", "projeto edita", "projeto mostra", "projeto coautoria"}},
        {107, {"projeto exporta", "projeto confere", "projeto origem"}},
        {108, {"projeto papel", "projeto papeis"}},
        {110,
         {"referencia nova", "referencia lista", "referencia importa", "referencia importa-doi",
          "referencia importa-id", "referencia importa-pdf", "referencia exporta", "referencia etiquetas",
          "referencia auditoria", "referencia curadoria", "referencia duplicatas", "matriz"}},
        {111,
         {"referencia nova", "referencia consulta-doi", "referencia consulta-id", "referencia importa-doi",
          "referencia importa-id", "referencia importa-pdf", "referencia extrai"}},
        {112,
         {"referencia ficha",
          "referencia fonte",
          "referencia altera",
          "referencia atualiza",
          "referencia etiqueta",
          "referencia leitura",
          "referencia nota",
          "referencia ensaio",
          "referencia completa",
          "referencia acesso-aberto",
          "referencia abre-acesso-aberto",
          "referencia proveniencia",
          "referencia confirma",
          "referencia aceita",
          "referencia recusa",
          "referencia editorial",
          "referencia funde",
          "referencia separa",
          "referencia retira",
          "referencia restaura",
          "referencia historico"}},
        {113, {"referencia altera", "referencia confirma", "referencia proveniencia"}},
        {114, {"referencia historico", "referencia restaura", "referencia recupera", "referencia fontes"}},
        {116, {"referencia estilos", "referencia estilo", "scriptorium composicao norma"}},
        {117,
         {"referencia auditoria", "referencia curadoria", "referencia duplicatas", "referencia funde",
          "referencia fontes", "referencia cache"}},
        {118, {"referencia importa", "referencia adota", "referencia importa-pdf", "referencia extrai"}},
        {120,
         {"notae nova", "notae captura", "notae lista", "notae adota", "notae indice", "notae decisao",
          "notae decisoes", "notae revisao", "notae vinculos confere", "notae tipos", "notae modelos", "notae modelo",
          "notae historico", "notae diario"}},
        {121, {"notae nova", "notae captura", "notae modelos", "notae modelo", "notae tipos"}},
        {122, {"notae ficha",     "notae abre",      "notae edita",        "notae altera",   "notae estado",
               "notae ancora",    "notae evidencia", "notae relaciona",    "notae relacoes", "notae vincula",
               "notae vinculos",  "notae chamada",   "notae trecho",       "notae versao",   "notae executa",
               "notae renderiza", "notae resultado", "notae espelha",      "notae verifica", "notae sincroniza",
               "notae compila",   "notae registra",  "notae independente", "notae move",     "notae arquiva",
               "notae restaura"}},
        {123, {"notae altera", "notae estado"}},
        {124, {"notae historico", "notae versao", "notae restaura"}},
        {126, {"notae tarefas", "notae tarefa", "notae agenda", "notae vincula-agenda"}},
        {127, {"notae vinculos", "notae vincula", "notae relaciona", "notae relacoes"}},
        {128, {"scriptorium promove", "scriptorium promocoes"}},
        {130,
         {"investigatio experimento novo", "investigatio experimento lista", "investigatio objetivo",
          "investigatio hipotese", "investigatio protocolo", "investigatio lote", "investigatio ambiente",
          "investigatio pacote", "investigatio vinculos", "investigatio agenda", "investigatio diario"}},
        {131,
         {"investigatio experimento novo", "investigatio objetivo", "investigatio hipotese", "investigatio protocolo"}},
        {132,
         {"investigatio experimento", "investigatio execucao", "investigatio artefato", "investigatio lote",
          "investigatio ambiente", "investigatio pacote", "investigatio vinculos"}},
        {135, {"investigatio diario", "notae diario"}},
        {140,
         {"scriptorium nova", "scriptorium novas", "scriptorium listar", "scriptorium estado", "scriptorium formato",
          "scriptorium formatos", "scriptorium versao", "scriptorium remover", "scriptorium restaurar",
          "scriptorium ler", "scriptorium composicoes", "scriptorium comentarios", "scriptorium submissoes",
          "scriptorium objetos", "scriptorium glossario", "scriptorium indice", "scriptorium exportar-manuscrito",
          "scriptorium exportar"}},
        {141, {"scriptorium nova", "scriptorium novas", "scriptorium formatos"}},
        {142, {"scriptorium dicionario", "scriptorium biblioteca", "scriptorium inserir", "scriptorium rodape"}},
        {143,
         {"scriptorium compoe", "scriptorium composicao", "scriptorium transclusoes", "scriptorium transclusao",
          "scriptorium edicao congela", "scriptorium edicoes", "scriptorium perfil confere"}},
        {144, {"scriptorium transcricao", "scriptorium inserir", "scriptorium rodape"}},
        {145,
         {"scriptorium ler", "scriptorium comentario", "scriptorium comentarios", "scriptorium figura",
          "scriptorium objetos"}},
        {146,
         {"scriptorium exportar-manuscrito", "scriptorium exportar", "scriptorium composicao previa",
          "scriptorium composicao audita", "scriptorium composicao aceita", "scriptorium edicao congela",
          "scriptorium exemplaria exporta", "scriptorium perfis", "scriptorium perfil"}},
        {147,
         {"scriptorium composicoes", "scriptorium composicao nova", "scriptorium composicao tipo",
          "scriptorium composicao intitula", "scriptorium composicao retira"}},
        {148, {"scriptorium autoria", "scriptorium composicao afiliacao"}},
        {149,
         {"scriptorium composicao ficha", "scriptorium composicao afiliacao", "scriptorium composicao norma",
          "scriptorium perfis", "scriptorium perfil"}},
        {150,
         {"memoria novo", "memoria lista", "memoria gera", "memoria importa", "memoria exporta", "memoria estatistica",
          "memoria plano", "memoria parametros", "memoria ajusta", "memoria ids"}},
        {151, {"memoria novo", "memoria gera"}},
        {154, {"memoria revisa", "memoria avalia", "memoria suspende", "memoria retoma"}},
        {155, {"memoria mostra", "memoria suspende", "memoria retoma", "memoria recomeca", "memoria remove"}},
        {160,
         {"agenda nova", "agenda lista", "agenda conclui", "agenda adia", "agenda remove", "agenda serie",
          "agenda excecao", "agenda importa", "agenda exporta", "agenda identifica", "agenda tempo", "agenda caminho"}},
        {161, {"agenda nova", "agenda serie", "agenda depende"}},
        {162, {"agenda conclui", "agenda adia", "agenda remove", "agenda excecao", "agenda tempo"}},
        {164,
         {"agenda cronograma", "agenda planeja", "agenda replaneja", "agenda base", "agenda real", "agenda desvios",
          "agenda impacto", "agenda depende", "agenda dependencias", "agenda entrega"}},
        {165, {"agenda semana", "agenda conclui", "agenda adia", "agenda tempo"}},
        {170,
         {"praesentatio novo", "praesentatio lista", "praesentatio modelos", "praesentatio modelo",
          "praesentatio destinatarios", "praesentatio reunioes", "praesentatio reuniao", "praesentatio compara"}},
        {171, {"praesentatio novo", "praesentatio modelos", "praesentatio modelo", "praesentatio perfil"}},
        {172,
         {"praesentatio mostra", "praesentatio inclui", "praesentatio retira", "praesentatio altera",
          "praesentatio prepara", "praesentatio verifica", "praesentatio audita", "praesentatio mudancas",
          "praesentatio perfil", "praesentatio promove", "praesentatio reabre", "praesentatio publica",
          "praesentatio remove"}},
        {175, {"praesentatio prepara", "praesentatio verifica", "praesentatio audita", "praesentatio publica"}},
        {180, {"versao"}},
        {184, {"scriptorium edicoes", "scriptorium edicao", "scriptorium submissoes", "scriptorium submissao"}},
        {185, {"scriptorium exemplaria", "scriptorium composicao ficha"}},
        {186, {"versao lista", "comandos"}},
        {190, {"busca", "indice"}},
    };
    return table;
}
std::vector<std::string_view> screen_commands(int code) {
    const auto& table = screen_command_table();
    const auto it = table.find(code);
    return it == table.end() ? std::vector<std::string_view>{} : it->second;
}
bool command_starts(std::string_view name, std::string_view entry) {
    return name == entry || (name.size() > entry.size() && name.starts_with(entry) && name[entry.size()] == ' ');
}
std::vector<const Command*> commands_of_screen(int code) {
    std::vector<const Command*> out;
    for (const std::string_view entry : screen_commands(code))
        for (const Command& c : commands())
            if (c.name.front() != '_' && c.scope != Scope::Shell && command_starts(c.name, entry) &&
                std::find(out.begin(), out.end(), &c) == out.end())
                out.push_back(&c);
    return out;
}

namespace {

namespace {

// "ajuda =112", "ajuda 112", "ajuda STU112": the screen, how to open it and the commands of its module (UX-005).
std::optional<std::string> screen_help(std::string_view typed) {
    std::string digits(typed);
    if (!digits.empty() && digits.front() == '=') digits.erase(0, 1);
    if (text::starts_with(text::plain(digits), "stu")) digits.erase(0, 3);
    if (digits.empty() || digits.size() > 3 || digits.find_first_not_of("0123456789") != std::string::npos)
        return std::nullopt;
    const int code = std::atoi(digits.c_str());
    for (const PanelName& p : panel_names()) {
        if (p.code != code) continue;
        char name[8];
        std::snprintf(name, sizeof name, "%03d", code);
        std::string out = "STU" + std::string(name) + "  " + std::string(p.title) + "\n\n  Abre: studium =" + name;
        if (p.project) out += ", ou studium <projeto>/" + std::string(p.word);
        out += "; na interface, =" + std::string(name) + ".\n";
        // The same lists as F1 there (STU091): what acts on what the screen shows, then the rest of its module.
        const std::vector<const Command*> screen = commands_of_screen(code);
        const std::vector<std::string_view> groups = command_groups(code);
        const auto line = [&](const Command& k) {
            out += "    " + text::pad(std::string(k.name) + " " + std::string(k.arguments), 34) + "  " +
                   std::string(k.help) + "\n";
        };
        if (!screen.empty()) out += "\n  Comandos desta tela:\n";
        for (const Command* k : screen)
            if (k->scope != Scope::Interface) line(*k);
        bool any = false;
        for (const Command& k : commands()) {
            const std::string_view group = command_group(k).empty() ? k.name : command_group(k);
            if (k.scope == Scope::Interface || k.name.front() == '_' ||
                std::find(screen.begin(), screen.end(), &k) != screen.end() ||
                std::find(groups.begin(), groups.end(), group) == groups.end())
                continue;
            if (!any) out += screen.empty() ? "\n  Comandos desta tela:\n" : "\n  Outros comandos do módulo:\n";
            any = true;
            line(k);
        }
        return out;
    }
    throw Error("Nenhuma tela STU" + digits + ". Consulte: studium ajuda telas");
}

}  // namespace

Result cmd_help(Context& c, const Arguments& a) {
    Result r;
    r.open = "=090";
    if (c.interactive) return r;
    if (const auto screen = screen_help(text::trim(a.rest()))) {
        r.text = *screen;
        return r;
    }
    if (text::plain(text::trim(a.rest())) == "telas") {
        for (const PanelName& p : panel_names()) {
            char name[8];
            std::snprintf(name, sizeof name, "%03d", p.code);
            r.text += "  STU" + std::string(name) + "  " + std::string(p.title) + "\n";
        }
        return r;
    }
    std::string filter = text::plain(a.rest());
    std::string out;
    if (filter.empty()) {
        out = "Studium " + std::string(kVersion) +
              ", ambiente de pesquisa acadêmica no terminal.\n\n"
              "Uso: studium [comando] [argumentos] [-p projeto] [--json] [--root diretório]\n"
              "Sem comando, abre a interface.\n\n";
    }
    size_t width = 0;
    for (const Command& k : commands())
        if (k.scope != Scope::Interface)
            width = std::max(width, static_cast<size_t>(text::width(k.name) + 1 + text::width(k.arguments)));
    bool any = false;
    std::string_view group;
    for (const Command& k : commands()) {
        if (k.scope == Scope::Interface || k.name.front() == '_') continue;
        if (!filter.empty() && !text::starts_with(text::plain(k.name), filter)) continue;
        if (filter.empty() && any && command_group(k) != group) out += "\n";
        group = command_group(k);
        any = true;
        out += "  " + text::pad(std::string(k.name) + " " + std::string(k.arguments), static_cast<int>(width)) + "  " +
               std::string(k.help) + "\n";
        if (!filter.empty()) {
            for (const Option& o : k.options) {
                out += "      --" + text::pad(std::string(o.name) + " " + std::string(o.value), 26) +
                       std::string(o.help) + "\n";
            }
        }
    }
    // The other names of a command that the filter names, beside it ("praesentatio parecer novo" is the same as
    // "scriptorium comentario novo"), when the command itself was not listed.
    if (!filter.empty())
        for (const Command& k : commands()) {
            if (k.scope == Scope::Interface || k.name.front() == '_' || k.aliases.empty() ||
                text::starts_with(text::plain(k.name), filter))
                continue;
            for (const std::string& alias : text::split(k.aliases, ';')) {
                if (!text::starts_with(text::plain(alias), filter)) continue;
                any = true;
                out += "  " + text::pad(alias + " " + std::string(k.arguments), static_cast<int>(width)) + "  " +
                       std::string(k.help) + "; o mesmo que " + std::string(k.name) + "\n";
                for (const Option& o : k.options)
                    out += "      --" + text::pad(std::string(o.name) + " " + std::string(o.value), 26) +
                           std::string(o.help) + "\n";
                break;
            }
        }
    // No command by that name: the commands whose description or options say the term.
    if (!any && !filter.empty()) {
        for (const Command& k : commands()) {
            if (k.scope == Scope::Interface || k.name.front() == '_') continue;
            std::string said = text::plain(k.help);
            for (const Option& o : k.options) said += " " + text::plain(o.name) + " " + text::plain(o.help);
            if (said.find(filter) == std::string::npos) continue;
            if (!any) out += "Comandos que falam de “" + a.rest() + "”:\n\n";
            any = true;
            out += "  " + text::pad(std::string(k.name) + " " + std::string(k.arguments), static_cast<int>(width)) +
                   "  " + std::string(k.help) + "\n";
        }
    }
    if (!any) throw Error("Nenhum comando com “" + a.rest() + "”. Consulte: studium ajuda");
    if (filter.empty())
        out += "\nDetalhes de um comando: studium ajuda agenda nova. Uma tela: studium ajuda =112. Todas: studium "
               "ajuda telas.\n";
    r.text = out;
    return r;
}

Result cmd_index(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Tipo", "Nome", "Detalhe", "Endereço"};
    r.json = Json::array();
    for (const Target& t : index_targets(c.workspace, c.project)) {
        r.rows.push_back({t.kind, t.label, t.detail, t.address});
        r.json.push(Json::object()
                        .set("kind", t.kind)
                        .set("label", t.label)
                        .set("detail", t.detail)
                        .set("address", t.address)
                        .set("file", t.file)
                        .set("line", t.line));
    }
    return r;
}

Result cmd_completion(Context&, const Arguments& a) {
    const std::string shell = a.word(0);
    const std::string_view script = embedded::find("shell/studium." + shell);
    if (script.empty()) throw Error("Shell desconhecido: " + shell + ". Use bash, zsh ou fish.");
    Result r;
    r.text = std::string(script);
    return r;
}

// ------------------------------------------------------------------ project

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
    const Project p = c.workspace.create(d);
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

Result cmd_agenda_new(Context& c, const Arguments& raw) {
    Arguments a = raw;
    c.project = c.need_project();
    const Date today = Moment::now().date;
    const QuickEntry quick = parse_quick_entry(a.rest(), today);
    if (!quick.date) {
        const std::string last = a.words.empty() ? "" : a.words.back();
        if (last.find('/') != std::string::npos && last.find_first_not_of("0123456789/") == std::string::npos)
            throw Error("Data inexistente: " + last + ".");
        if (c.interactive) {
            Result r;
            r.open = c.project + "/novo-agendamento/" + a.rest();
            return r;
        }
        throw Error("Informe a data no fim. Exemplo: studium agenda nova \"Reunião de orientação\" 23/12 14h");
    }
    NewEntry e;
    e.title = quick.title;
    e.date = *quick.date;
    e.time = quick.time;
    e.kind = quick.kind;
    e.note = a.get("obs");
    for (const auto& [option, kind] : {std::pair{"marco", EntryKind::Milestone},
                                       {"reuniao", EntryKind::Meeting},
                                       {"nota", EntryKind::Note},
                                       {"entrega", EntryKind::Delivery}}) {
        if (a.has(option)) e.kind = kind;
    }
    // A series (AGE-001) and the plan of an activity (AGE-003, AGE-008), in the Org of the entry.
    std::string repeat;
    std::vector<std::pair<std::string, std::string>> properties;
    if (a.has("repete")) {
        const std::string every = a.get("intervalo", "1");
        if (every.empty() || every.size() > 3 || every.find_first_not_of("0123456789") != std::string::npos)
            throw UsageError("Intervalo da repetição: de 1 a 999.");
        repeat = repeater_for(a.get("repete"), std::stoi(every));
        if (e.kind == EntryKind::Delivery) throw Error("A entrega final não se repete.");
    }
    if (a.has("ate")) {
        if (repeat.empty()) throw UsageError("--ate é o fim de uma série: use com --repete.");
        const Date until = need_date(a.get("ate"), e.date);
        if (until < e.date) throw Error("A série termina antes de começar.");
        properties.emplace_back("REPETE_ATE", until.iso());
    }
    if (a.has("inicio")) {
        const Date start = need_date(a.get("inicio"), today);
        if (start > e.date) throw Error("O início vem antes do fim, " + e.date.br() + ".");
        properties.emplace_back("INICIO", start.iso());
    }
    if (a.has("duracao")) {
        if (!planejamento::duration_days(a.get("duracao")))
            throw UsageError("Duração: dias (5), semanas (2s) ou meses (1m).");
        properties.emplace_back("DURACAO", text::trim(a.get("duracao")));
    }
    {
        Agenda agenda = open_agenda(c);
        agenda.add(e, repeat, properties);
        // A series changes its date at each occurrence: it gets an :ID: at once, so that it keeps its name.
        if (!repeat.empty())
            for (const Entry& made : agenda.entries())
                if (made.path == Agenda::kFile && made.title == text::trim(e.title) && made.date == e.date &&
                    made.repeat == repeat && !made.written_id) {
                    agenda.set_properties(made, {{"ID", made.id}});
                    break;
                }
    }
    record_change(c, "Agenda: " + std::string(kind_label(e.kind)) + ", " + e.title + " (" + e.date.br() + ")",
                  {std::string(Agenda::kFile)});
    Result r = say("Agendado para " + e.date.br() + (e.time ? " às " + format_time(*e.time) : "") + ": " + e.title +
                   (repeat.empty() ? "." : ", " + rule_label(repeat) + "."));
    r.open = c.project + "/dia/" + e.date.iso();
    r.changed = true;
    return r;
}

Result cmd_agenda_list(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Agenda agenda = open_agenda(c);
    const Date today = Moment::now().date;
    Result r;
    r.heads = {"Id", "Data", "Hora", "Tipo", "Assunto", "Situação"};
    r.json = Json::array();
    for (const Entry& e : a.has("todas") ? agenda.entries() : agenda.upcoming(today)) {
        r.rows.push_back({e.id, e.date.br(), e.time ? format_time(*e.time) : "", std::string(kind_label(e.kind)),
                          e.title, ui::situation(e, today).text});
        r.json.push(entry_json(e));
    }
    r.open = c.project + "/agenda";
    return r;
}

Result cmd_agenda_done(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open_agenda(c);
    const Entry e = need_entry(agenda, a.word(0));
    // A series asks which (AGE-001): this occurrence, which goes to the next date, or the whole series.
    if (!e.repeat.empty() && !e.done) {
        if (!a.has("ocorrencia") && !a.has("serie"))
            throw Error(e.title + " é uma série (" + rule_label(e.repeat) + "): --ocorrencia conclui a de " +
                        e.date.br() + " e passa à próxima; --serie encerra a série.");
        if (a.has("ocorrencia"))
            agenda.conclude_occurrence(e);
        else
            agenda.end_series(e);
        agenda.load();
        const Entry* now = agenda.find(e.id);
        const std::string what = a.has("serie")      ? "série encerrada"
                                 : now && !now->done ? "a próxima é " + now->date.br()
                                                     : "era a última";
        auto paths = notae::agenda_event(c.workspace.project_path(c.project), e, "Agenda: " + e.title + ", " + what);
        paths.push_back(e.path);
        record_change(c,
                      "Agenda: " + e.title + ", " +
                          (a.has("serie") ? "série encerrada" : "ocorrência de " + e.date.br() + " concluída"),
                      paths);
        Result r =
            say(e.title + ": " +
                (a.has("serie") ? "série encerrada." : "ocorrência de " + e.date.br() + " concluída; " + what + "."));
        r.changed = true;
        return r;
    }
    if (!e.occurrence_of.empty())
        throw Error("Conclua as ocorrências em ordem: a próxima de " + e.title + " é a da série " + e.occurrence_of +
                    ".");
    agenda.toggle_done(e);
    auto paths = notae::agenda_event(c.workspace.project_path(c.project), e,
                                     std::string(e.done ? "Agenda reaberta: " : "Agenda concluída: ") + e.title);
    paths.push_back(e.path);
    record_change(c, std::string("Agenda: ") + (e.done ? "reaberta, " : "concluída, ") + e.title, paths);
    Result r = say((e.done ? "Reaberta: " : "Concluída: ") + e.title + ".");
    r.changed = true;
    return r;
}

Result cmd_agenda_move(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open_agenda(c);
    const Entry e = need_entry(agenda, a.word(0));
    // "+7d" counts from the date of the entry, not from today.
    const std::string where = a.rest(1);
    const Date date =
        need_date(where, !where.empty() && (where[0] == '+' || where[0] == '-') ? e.date : Moment::now().date);
    if (!e.repeat.empty() || !e.occurrence_of.empty()) {
        if (!a.has("ocorrencia") && !a.has("serie"))
            throw Error(e.title + " é uma série: --ocorrencia muda só a de " + e.date.br() +
                        "; --serie muda todas as próximas.");
        if (a.has("ocorrencia")) {
            // Only this one: it leaves the series (an exception, or the series goes to its next date) and becomes an
            // entry of its own on the new date, which says where it came from.
            const Entry series = e.occurrence_of.empty() ? e : need_entry(agenda, e.occurrence_of);
            NewEntry single{series.kind, series.title, date, series.time, "", series.deadline};
            agenda.add(single, "", {{"SERIE", series.id}, {"OCORRENCIA_DE", e.date.iso()}});
            agenda.load();
            const Entry again = need_entry(agenda, series.id);
            if (e.occurrence_of.empty()) {
                const auto next = next_of_series(again, again.date);
                if (next)
                    agenda.move(again, *next);
                else
                    agenda.end_series(again);
            } else {
                std::string skipped = again.prop("EXCECOES");
                agenda.set_properties(again, {{"EXCECOES", text::trim(skipped + " " + e.date.iso())}});
            }
            record_change(c, "Agenda: " + e.title + ", só a de " + e.date.br() + " para " + date.br(),
                          {series.path, std::string(Agenda::kFile)});
            Result r =
                say(e.title + ": só a de " + e.date.br() + " vai para " + date.br() + "; a série segue como era.");
            r.changed = true;
            return r;
        }
        if (!e.occurrence_of.empty())
            throw Error("Para mudar a série toda, use o identificador dela: " + e.occurrence_of + ".");
        // The whole series: its anchor moves by the same days, so every later date follows.
        if (const std::string anchor = e.prop("SERIE_INICIO"); !anchor.empty())
            if (const auto d = Date::parse(anchor, e.date))
                agenda.set_properties(e, {{"SERIE_INICIO", (*d + (date - e.date)).iso()}});
        agenda.load();
    }
    // A change of date keeps the first plan (AGE-006): the baseline is written the first time, never again, and
    // the replanning goes to the logbook with its reason.
    {
        const Entry now = need_entry(agenda, e.id);
        std::vector<std::pair<std::string, std::string>> base;
        if (now.prop("BASE_DATA").empty() && now.kind != EntryKind::Note && now.kind != EntryKind::Event)
            base.emplace_back("BASE_DATA", now.date.iso());
        if (!base.empty()) agenda.set_properties(now, base);
        agenda.load();
        const Moment m = Moment::now();
        const std::string reason = text::trim(a.get("motivo"));
        if (text::has_control(reason)) throw UsageError("Motivo: uma linha.");
        if (now.kind != EntryKind::Note && now.kind != EntryKind::Event)
            agenda.log(need_entry(agenda, e.id),
                       {"- Replanejado de " + now.date.br() + " para " + date.br() + " " +
                        org_stamp(m.date, m.minutes, '[') + (reason.empty() ? "" : ": " + reason)});
        agenda.load();
    }
    agenda.move(need_entry(agenda, e.id), date);
    auto paths = notae::agenda_event(c.workspace.project_path(c.project), e,
                                     "Agenda adiada: " + e.title + ", de " + e.date.br() + " para " + date.br());
    paths.push_back(e.path);
    record_change(c, "Agenda: " + e.title + ", de " + e.date.br() + " para " + date.br(), paths);
    Result r = say(e.title + ": nova data, " + date.br() + ".");
    r.changed = true;
    return r;
}

Result cmd_agenda_remove(Context& c, const Arguments& a) {
    c.project = c.need_project();
    Agenda agenda = open_agenda(c);
    const Entry e = need_entry(agenda, a.word(0));
    agenda.remove(e);
    auto paths = notae::agenda_event(c.workspace.project_path(c.project), e, "Agenda removida: " + e.title);
    paths.push_back(e.path);
    record_change(c, "Agenda: removida, " + e.title, paths);
    Result r = say("Removida: " + e.title + ".");
    r.changed = true;
    return r;
}

Result cmd_agenda_delivery(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const Date date = need_date(a.rest(), Moment::now().date);
    const Project p = c.workspace.project(c.project);
    const Nature* n = find_nature(p.nature);
    open_agenda(c).set_delivery(date, n ? n->delivery : "Entrega final");
    record_change(c, "Agenda: entrega final em " + date.br(), {std::string(Agenda::kFile)});
    Result r = say("Entrega final em " + date.br() + ": " + remaining(date, Moment::now().date) + ".");
    r.changed = true;
    return r;
}

// Used by the editors, so that a date is understood the same way everywhere: `__data "30 jun"` -> <2027-06-30 qua>
Result cmd_date(Context&, const Arguments& a) {
    const Date base = a.words.size() > 1 ? need_date(a.words[1], Moment::now().date) : Moment::now().date;
    const Date d = need_date(a.word(0), base);
    Result r;
    r.text = "<" + d.iso() + " " + std::string(weekday_short(d.weekday())) + ">";
    return r;
}

// ------------------------------------------------------------------ versions

Result cmd_version_start(Context& c, const Arguments&) {
    c.project = c.need_project();
    History h(c.workspace.project_path(c.project));
    if (h.active()) return say("O projeto " + c.project + " já tem histórico.");
    h.start(c.workspace.setting("author"));
    Result r = say("Histórico iniciado para " + c.project + ". Tudo permanece nesta máquina.");
    r.changed = true;
    return r;
}

Result cmd_version_record(Context& c, const Arguments& a) {
    c.project = c.need_project();
    History h(c.workspace.project_path(c.project));
    if (!h.active()) h.start(c.workspace.setting("author"));
    const std::string id = h.record(a.rest(), c.workspace.setting("author"));
    if (id.empty() && h.skipped().empty()) return say("Nada a registrar: não há alterações desde a última versão.");
    std::string message = id.empty() ? "Nenhuma versão registrada." : "Versão " + id + " registrada.";
    if (!h.skipped().empty()) message += " Fora do registro, acima de 20 MB: " + text::join(h.skipped(), ", ") + ".";
    Result r = say(message);
    r.changed = true;
    return r;
}

// versao compacta: the packing of the history, now and whatever the threshold (ORD-011). Nothing is pruned.
Result cmd_version_pack(Context& c, const Arguments&) {
    c.project = c.need_project();
    const History h(c.workspace.project_path(c.project));
    if (!h.active()) throw Error("O projeto " + c.project + " não tem histórico.");
    const unsigned long long before = h.size();
    if (!h.pack(true)) throw Error("O Git não compactou o histórico; as versões continuam como estavam.");
    const auto mb = [](unsigned long long bytes) {
        char b[32];
        std::snprintf(b, sizeof b, "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
        std::string s = b;
        std::replace(s.begin(), s.end(), '.', ',');
        return s;
    };
    return say("Histórico compactado: " + mb(before) + " para " + mb(h.size()) + ". Todas as versões continuam.");
}

// versao desfaz (UX-006): the files of the last version go back to what they were before it, in a version of their
// own; the undone one stays in the history. Without --confirmar, only what would change. Refused when one of
// those files changed since, when the version made files (they stay: removing is the person's to do), when it
// touched the origin of the project (authorship is never undone) or when it is the first one.
Result cmd_version_undo(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const std::string root = c.workspace.project_path(c.project);
    History h(root);
    if (!h.active()) throw Error("O projeto " + c.project + " não tem histórico: nada a desfazer.");
    h.load(1);
    if (h.versions().empty()) throw Error("Nenhuma versão para desfazer.");
    const Version last = h.versions().front();
    bool ok = false;
    const std::string parent = text::trim(h.ask({"rev-parse", "--verify", "--quiet", last.id + "^"}, &ok));
    if (!ok || parent.empty()) throw Error("A primeira versão do projeto não se desfaz.");
    const std::string listing =
        h.ask({"diff-tree", "-r", "-z", "--no-commit-id", "--name-status", "--no-renames", parent, last.id}, &ok);
    if (!ok) throw Error("O Git não disse o que a versão " + last.id + " mudou. Nada foi alterado.");
    struct Change {
        char kind;
        std::string path;
    };
    std::vector<Change> changes;
    const std::vector<std::string> fields = text::split(listing, '\0');
    for (size_t i = 0; i + 1 < fields.size(); i += 2)
        if (!fields[i].empty()) changes.push_back({fields[i][0], fields[i + 1]});
    if (changes.empty()) throw Error("A versão " + last.id + " não mudou arquivos.");
    Result r;
    r.heads = {"Arquivo", "Desfazer"};
    for (const Change& ch : changes) {
        if (ch.path == origem::kFile || ch.path == "project.json")
            throw Error("A versão " + last.id + " alterou a origem ou a ficha do projeto, que não se desfazem.");
        if (ch.kind == 'A')
            throw Error("A versão " + last.id + " criou " + ch.path +
                        ". Desfazer não apaga: remova à mão o que quiser; a versão continua no histórico.");
        if (h.state(ch.path))
            throw Error(ch.path + " mudou depois da versão " + last.id +
                        ". Registre ou desfaça essa mudança antes; nada foi alterado.");
        r.rows.push_back({ch.path, ch.kind == 'D' ? "volta a existir" : "volta ao que era antes"});
    }
    if (!a.has("confirmar")) {
        r.message = "Desfazer a versão " + last.id + " (" + last.summary +
                    "): " + text::count(static_cast<long>(changes.size()), "arquivo", "arquivos") +
                    ". Repita com --confirmar; a versão desfeita continua no histórico.";
        return r;
    }
    Transaction tx("Versões: desfeita " + last.id, c.project);
    std::vector<std::string> paths;
    for (const Change& ch : changes) {
        const std::string content = h.ask({"show", parent + ":" + ch.path}, &ok);
        if (!ok) throw Error("O Git não devolveu " + ch.path + " como era. Nada foi alterado.");
        const std::string full = files::safe(root, ch.path);
        files::make_directories(files::parent(full));
        tx.write(full, content, files::load_for_change(full));
        paths.push_back(ch.path);
    }
    tx.commit();
    const std::string id =
        h.record("Desfeita a versão " + last.id + ": " + last.summary, c.workspace.setting("author"), paths);
    r.changed = true;
    r.message = "Versão " + last.id + " desfeita" + (id.empty() ? "" : " na versão " + id) + ": " +
                text::count(static_cast<long>(paths.size()), "arquivo voltou", "arquivos voltaram") +
                " ao que era antes. A versão desfeita continua no histórico.";
    return r;
}

Result cmd_version_list(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const History h = open_history(c);
    if (!h.active())
        throw Error("O projeto " + c.project + " ainda não tem histórico. Execute: studium versao inicia -p " +
                    c.project);
    Result r;
    r.heads = {"Versão", "Data", "Hora", "Linhas", "Descrição"};
    r.json = Json::array();
    const int limit = std::atoi(a.get("limite", "50").c_str());
    for (const Version& v : h.versions()) {
        if (static_cast<int>(r.rows.size()) >= limit) break;
        r.rows.push_back({v.id, v.when.date.br(), v.when.clock(),
                          "+" + std::to_string(v.added) + " -" + std::to_string(v.removed), v.summary});
        r.json.push(Json::object()
                        .set("id", v.id)
                        .set("date", v.when.date.iso())
                        .set("time", v.when.clock())
                        .set("author", v.author)
                        .set("summary", v.summary)
                        .set("added", v.added)
                        .set("removed", v.removed));
    }
    r.open = c.project + "/versoes";
    return r;
}

Result cmd_version_show(Context& c, const Arguments& a) {
    c.project = c.need_project();
    const History h(c.workspace.project_path(c.project));
    Result r;
    r.text = h.diff(a.word(0));
    r.open = c.project + "/versoes/" + a.word(0);
    return r;
}

Result cmd_version_restore(Context& c, const Arguments& a) {
    c.project = c.need_project();
    History h(c.workspace.project_path(c.project));
    h.restore(a.word(0), a.rest(1), c.workspace.setting("author"));
    // Where what was there went: a version, or the private copy made when it did not fit in one.
    Result r = say(
        a.rest(1) + " restaurado da versão " + a.word(0) + "." +
        (h.kept().empty() ? std::string(" Não havia arquivo antes.") : " O estado anterior ficou " + h.kept() + "."));
    r.changed = true;
    return r;
}

// ------------------------------------------------------------------ the history of the command line (UX-003)

Result cmd_history_list(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Comando"};
    r.json = Json::array();
    for (const std::string& line : text::lines(files::read(files::join(c.workspace.root(), ".studium/historico")))) {
        r.rows.push_back({line});
        r.json.push(line);
    }
    if (r.rows.empty())
        r.message = c.workspace.setting("historico_comandos", "filtrado") == "desligado"
                        ? "O histórico de comandos está desligado na configuração geral."
                        : "Nenhum comando guardado.";
    return r;
}

Result cmd_history_clear(Context& c, const Arguments&) {
    const std::string path = files::join(c.workspace.root(), ".studium/historico");
    if (!files::exists(path)) return say("O histórico de comandos já está vazio.");
    files::remove_file(path);
    Result r = say("Histórico de comandos apagado. Nada da pesquisa muda.");
    return r;
}

// ------------------------------------------------------------------ editors

Result cmd_editor_status(Context&, const Arguments&) {
    Result r;
    r.heads = {"Editor", "Programa", "Integração", "Local"};
    for (const editors::Status& s : editors::status()) {
        r.rows.push_back({s.name, s.program.empty() ? "ausente" : s.program,
                          !s.installed ? "não instalada"
                          : s.current  ? "instalada"
                                       : "desatualizada",
                          files::shorten(s.directory)});
    }
    return r;
}

Result cmd_editor_install(Context&, const Arguments& a) {
    Result r;
    Words names = a.words;
    if (names.empty() || text::plain(names[0]) == "todos") {
        names.clear();
        for (const editors::Status& s : editors::status())
            if (!s.program.empty()) names.push_back(s.name);
        if (names.empty()) throw Error("Nenhum editor compatível encontrado: instale emacs, vim ou neovim.");
    }
    for (const std::string& n : names) r.text += editors::install(n) + "\n";
    r.text += "Seus arquivos de configuração não foram alterados. Para desfazer: studium editor remove todos";
    return r;
}

Result cmd_editor_remove(Context&, const Arguments& a) {
    Result r;
    Words names = a.words;
    if (names.empty() || text::plain(names[0]) == "todos") names = {"emacs", "vim", "nvim"};
    for (const std::string& n : names) r.text += editors::remove(n) + "\n";
    return r;
}

Result cmd_editor_set(Context& c, const Arguments& a) {
    c.workspace.configure("editor", a.rest());
    Result r = say("Editor definido: " + a.rest() + ".");
    r.changed = true;
    return r;
}

}  // namespace

const std::vector<Command>& commands() {
    static const std::vector<Command> all = [] {
        std::vector<Command> registered = {
            {"ir",
             "go;abrir",
             "[endereço]",
             "Abre um projeto, módulo, documento ou painel",
             {},
             Scope::Everywhere,
             cmd_go},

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
            {"projeto lista",
             "project list;projetos",
             "",
             "Lista os projetos",
             {},
             Scope::Everywhere,
             cmd_project_list},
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
            {"modelos",
             "templates list;templates",
             "",
             "Lista os modelos de documento",
             {},
             Scope::Shell,
             cmd_templates},
            {"referencias",
             "refs",
             "",
             "Lista as referências do arquivo BibTeX",
             {},
             Scope::Everywhere,
             cmd_references},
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
             cmd_search},

            {"agenda nova",
             "agenda novo;agenda new;agendar",
             "<assunto> <data> [hora]",
             "Agenda uma tarefa, reunião, marco ou nota",
             {{"marco", "", "", "marco do cronograma"},
              {"reuniao", "", "", "reunião"},
              {"nota", "", "", "nota em uma data, sem estado de conclusão"},
              {"entrega", "", "", "entrega final"},
              {"obs", "", "<texto>", "observação"},
              {"repete", "", "<regra>", "diaria, semanal, mensal ou anual: uma série"},
              {"intervalo", "", "<n>", "a cada quantas; 1 por padrão"},
              {"ate", "", "<data>", "fim da série"},
              {"inicio", "", "<data>", "início planejado"},
              {"duracao", "", "<n>", "duração planejada: 5, 2s, 1m"}},
             Scope::Everywhere,
             cmd_agenda_new},
            {"agenda lista",
             "agenda list",
             "",
             "Lista o que está em aberto",
             {{"todas", "", "", "inclui as concluídas"}},
             Scope::Everywhere,
             cmd_agenda_list},
            {"agenda identifica",
             "",
             "<id>",
             "Atribui um identificador Org persistente a um compromisso",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 c.project = c.need_project();
                 auto agenda = open_agenda(c);
                 const auto id = a.word(0);
                 const auto e = need_entry(agenda, id);
                 if (e.id != id) throw Error("Informe o ID completo da entrada.");
                 if (!e.prop("ID").empty() &&
                     std::count_if(agenda.entries().begin(), agenda.entries().end(),
                                   [&](const Entry& x) { return x.prop("ID") == e.prop("ID"); }) > 1)
                     throw Error("ID Org repetido; confira os registros antes de atribuir o vínculo.");
                 std::string persistent = e.id;
                 if (!e.written_id) {
                     persistent =
                         "ag-" + sha256(e.path + "\n" + e.heading + "\n" + e.date.iso() + "\n" + std::to_string(e.line))
                                     .substr(0, 32);
                     if (std::any_of(agenda.entries().begin(), agenda.entries().end(),
                                     [&](const Entry& x) { return x.id == persistent || x.prop("ID") == persistent; }))
                         throw Error("Identificador já usado; confira a Agenda.");
                     agenda.set_properties(e, {{"ID", persistent}});
                     record_change(c, "Agenda: identificador persistente", {e.path});
                 }
                 Result r = say("ID persistente: " + persistent);
                 r.changed = !e.written_id;
                 r.json = Json::object().set("id", persistent);
                 return r;
             }},
            {"agenda conclui",
             "agenda concluir;agenda done",
             "<id>",
             "Conclui ou reabre uma entrada",
             {{"ocorrencia", "", "", "numa série: só esta, e a série passa à próxima"},
              {"serie", "", "", "numa série: encerra a série"}},
             Scope::Everywhere,
             cmd_agenda_done},
            {"agenda adia",
             "agenda move;agenda adiar",
             "<id> <data>",
             "Muda a data; aceita +7d, +2s",
             {{"motivo", "", "<texto>", "por que muda; fica no registro"},
              {"ocorrencia", "", "", "numa série: só esta"},
              {"serie", "", "", "numa série: todas as próximas"}},
             Scope::Everywhere,
             cmd_agenda_move},
            {"agenda remove", "agenda remover", "<id>", "Remove uma entrada", {}, Scope::Everywhere, cmd_agenda_remove},
            {"agenda entrega",
             "",
             "<data>",
             "Define a data da entrega final",
             {},
             Scope::Everywhere,
             cmd_agenda_delivery},

            {"versao registra",
             "versao registrar;versao nova;registrar",
             "[descrição]",
             "Registra uma versão de tudo que mudou",
             {},
             Scope::Everywhere,
             cmd_version_record},
            {"comandos lista",
             "comandos listar",
             "",
             "Mostra os comandos que a linha de comando guarda",
             {},
             Scope::Everywhere,
             cmd_history_list},
            {"comandos limpa",
             "comandos limpar",
             "",
             "Apaga os comandos guardados; nada da pesquisa muda",
             {},
             Scope::Everywhere,
             cmd_history_clear},
            {"versao compacta",
             "versao compactar",
             "",
             "Compacta o histórico agora; nenhuma versão se perde",
             {},
             Scope::Everywhere,
             cmd_version_pack},
            {"versao desfaz",
             "versao desfazer",
             "",
             "Desfaz a última versão numa versão nova; sem --confirmar, só mostra",
             {{"confirmar", "", "", "desfaz"}},
             Scope::Everywhere,
             cmd_version_undo},
            {"versao lista",
             "versoes",
             "",
             "Lista as versões registradas",
             {{"limite", "limit", "<n>", "máximo de linhas; padrão: 50"}},
             Scope::Everywhere,
             cmd_version_list},
            {"versao mostra",
             "versao ver",
             "<versão>",
             "Mostra o que mudou em uma versão",
             {},
             Scope::Everywhere,
             cmd_version_show},
            {"versao restaura",
             "versao restaurar",
             "<versão> <arquivo>",
             "Recupera um arquivo de uma versão anterior",
             {},
             Scope::Everywhere,
             cmd_version_restore},
            {"versao inicia",
             "versao iniciar",
             "",
             "Inicia o histórico de um projeto existente",
             {},
             Scope::Everywhere,
             cmd_version_start},

            {"editor estado",
             "editor",
             "",
             "Mostra as integrações com Emacs, Vim e Neovim",
             {},
             Scope::Shell,
             cmd_editor_status},
            {"editor instala",
             "editor instalar",
             "[emacs|vim|nvim|todos]",
             "Instala as integrações, sem tocar na sua configuração",
             {},
             Scope::Shell,
             cmd_editor_install},
            {"editor remove",
             "editor remover",
             "[emacs|vim|nvim|todos]",
             "Remove as integrações",
             {},
             Scope::Shell,
             cmd_editor_remove},
            {"editor define",
             "config set-editor",
             "<comando>",
             "Escolhe o editor, por exemplo \"emacs -nw\"",
             {},
             Scope::Everywhere,
             cmd_editor_set},

            {"config mostra",
             "config show;configuracoes;config",
             "",
             "Mostra as configurações",
             {},
             Scope::Everywhere,
             cmd_config_show},
            {"config verifica",
             "config confere",
             "",
             "Confere o arquivo de configuração e diz o que há de errado, sem alterá-lo",
             {},
             Scope::Everywhere,
             cmd_config_check},
            {"config repara",
             "config reparar",
             "",
             "Corrige o arquivo de configuração, guardando o anterior",
             {{"confirmar", "", "", "corrige; sem ela, diz o que seria feito"}},
             Scope::Everywhere,
             cmd_config_repair},
            {"config define",
             "config set",
             "<chave> <valor>",
             "Altera uma configuração",
             {},
             Scope::Everywhere,
             cmd_config_set},

            {"tutorial iniciar",
             "",
             "",
             "Cria um projeto de demonstração isolado e fornece o roteiro",
             {},
             Scope::Shell,
             cmd_tutorial},
            {"iniciar",
             "init",
             "",
             "Prepara o espaço de trabalho; não substitui arquivos",
             {{"autor", "author", "<nome>", "autor padrão dos documentos"},
              {"editor", "", "<comando>", "editor de texto"}},
             Scope::Shell,
             cmd_init},
            {"indice", "", "", "Lista tudo que pode ser aberto por nome", {}, Scope::Shell, cmd_index},
            {"caminho", "path", "[projeto]", "Mostra o diretório do espaço ou do projeto", {}, Scope::Shell, cmd_path},

            {"completar",
             "",
             "<bash|zsh|fish>",
             "Imprime o script que completa comandos com Tab",
             {},
             Scope::Shell,
             cmd_completion},
            {"tela",
             "",
             "<código>",
             "Desenha um painel em texto, ANSI ou SVG",
             {{"tamanho", "size", "<LxA>", "colunas por linhas; padrão: 120x36"},
              {"formato", "format", "<formato>", "texto, ansi ou svg"},
              {"teclas", "keys", "<teclas>", "teclas a pressionar antes, separadas por vírgula"}},
             Scope::Shell,
             render_panel},
            {"ajuda", "help", "[comando]", "Explica os comandos", {}, Scope::Everywhere, cmd_help},
            {"__data", "", "<data> [base]", "", {}, Scope::Shell, cmd_date},
            {"sair", "quit;q;exit", "", "Encerra o Studium", {}, Scope::Interface, cmd_quit},
        };
        auto extra = bib::commands();
        registered.insert(registered.end(), extra.begin(), extra.end());
        auto note_commands = notae::commands();
        registered.insert(registered.end(), note_commands.begin(), note_commands.end());
        auto inv = investigatio::commands();
        registered.insert(registered.end(), inv.begin(), inv.end());
        auto manuscript = scriptorium::manuscript_commands();
        registered.insert(registered.end(), manuscript.begin(), manuscript.end());
        auto dictionary = dicionario::commands();
        registered.insert(registered.end(), dictionary.begin(), dictionary.end());
        auto editions = edicoes::commands();
        registered.insert(registered.end(), editions.begin(), editions.end());
        auto promotions = scriptorium::promotion_commands();
        registered.insert(registered.end(), promotions.begin(), promotions.end());
        auto scr = scriptorium::commands();
        registered.insert(registered.end(), scr.begin(), scr.end());
        auto review = revisao::commands();
        registered.insert(registered.end(), review.begin(), review.end());
        auto submissions = submissoes::commands();
        registered.insert(registered.end(), submissions.begin(), submissions.end());
        auto exemplars = exemplaria::commands();
        registered.insert(registered.end(), exemplars.begin(), exemplars.end());
        auto formatting = perfis::commands();
        registered.insert(registered.end(), formatting.begin(), formatting.end());
        auto memory = memoria::commands();
        registered.insert(registered.end(), memory.begin(), memory.end());
        auto communication = praesentatio::commands();
        registered.insert(registered.end(), communication.begin(), communication.end());
        auto diary = diarium::commands();
        registered.insert(registered.end(), diary.begin(), diary.end());
        auto copies = copia::commands();
        registered.insert(registered.end(), copies.begin(), copies.end());
        auto space = espaco::commands();
        registered.insert(registered.end(), space.begin(), space.end());
        auto keys = assinatura::commands();
        registered.insert(registered.end(), keys.begin(), keys.end());
        auto roles = credito::commands();
        registered.insert(registered.end(), roles.begin(), roles.end());
        auto trash = lixeira::commands();
        registered.insert(registered.end(), trash.begin(), trash.end());
        auto recovery = recuperacao::commands();
        registered.insert(registered.end(), recovery.begin(), recovery.end());
        auto backups = backup::commands();
        registered.insert(registered.end(), backups.begin(), backups.end());
        auto audit = integridade::commands();
        registered.insert(registered.end(), audit.begin(), audit.end());
        auto diagnosis = diagnostico::commands();
        registered.insert(registered.end(), diagnosis.begin(), diagnosis.end());
        auto operations = operacoes::commands();
        registered.insert(registered.end(), operations.begin(), operations.end());
        auto planning = planejamento::commands();
        registered.insert(registered.end(), planning.begin(), planning.end());
        auto index = indice::commands();
        registered.insert(registered.end(), index.begin(), index.end());
        auto own_keys = teclas::commands();
        registered.insert(registered.end(), own_keys.begin(), own_keys.end());
        return registered;
    }();
    return all;
}

std::string_view command_group(const Command& c) {
    const size_t space = c.name.find(' ');
    return space == std::string_view::npos ? std::string_view() : c.name.substr(0, space);
}

const Command* find_command(const std::vector<std::string>& words, size_t& used) {
    const Command* best = nullptr;
    used = 0;
    const auto consider = [&](const Command& c, std::string_view name) {
        const auto parts = text::split(name, ' ');
        if (parts.size() > words.size() || parts.size() <= used) return;
        for (size_t i = 0; i < parts.size(); ++i)
            if (text::plain(words[i]) != parts[i]) return;
        best = &c;
        used = parts.size();
    };
    for (const Command& c : commands()) {
        consider(c, c.name);
        if (!c.aliases.empty())
            for (const std::string& alias : text::split(c.aliases, ';')) consider(c, alias);
    }
    return best;
}

Arguments parse_arguments(const Command& command, const std::vector<std::string>& words) {
    Arguments out;
    bool literal = false;
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string& w = words[i];
        if (literal || w.size() < 2 || w[0] != '-' || (w[1] >= '0' && w[1] <= '9')) {
            out.words.push_back(w);
            continue;
        }  // "-3d" is a date
        if (w == "--") {
            literal = true;
            continue;
        }
        std::string name = w == "-p" ? "projeto" : text::starts_with(w, "--") ? w.substr(2) : "";
        std::string value;
        bool attached = false;
        if (const size_t eq = name.find('='); eq != std::string::npos) {
            value = name.substr(eq + 1);
            name = name.substr(0, eq);
            attached = true;
        }
        name = text::plain(name);
        if (name == "json") {
            out.options["json"] = "";
            continue;
        }
        if (name == "project") name = "projeto";
        const Option* option = nullptr;
        for (const Option& o : command.options)
            if (!name.empty() && (o.name == name || o.alias == name)) option = &o;
        if (!option && name != "projeto") {
            throw UsageError("Opção desconhecida: " + w + ". Consulte: studium ajuda " + std::string(command.name));
        }
        const bool takes_value = !option || !option->value.empty();
        if (takes_value && !attached) {
            if (i + 1 >= words.size()) throw UsageError("Falta o valor de " + w + ".");
            value = words[++i];
        }
        out.options[option ? std::string(option->name) : name] = value;
    }
    if (command.needs_words() && out.words.empty()) {
        throw UsageError("Uso: studium " + std::string(command.name) + " " + std::string(command.arguments));
    }
    return out;
}

}  // namespace studium
