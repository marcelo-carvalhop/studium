// The commands of the workspace and of the help: editor, config, tutorial, iniciar, indice, caminho, completar,
// tela, ajuda, sair.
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
        fundacao::create(example, draft);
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

Result cmd_date(Context&, const Arguments& a) {
    const Date base = a.words.size() > 1 ? need_date(a.words[1], Moment::now().date) : Moment::now().date;
    const Date d = need_date(a.word(0), base);
    Result r;
    r.text = "<" + d.iso() + " " + std::string(weekday_short(d.weekday())) + ">";
    return r;
}

// ------------------------------------------------------------------ versions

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
    std::vector<std::string> names = a.words;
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
    std::vector<std::string> names = a.words;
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

}  // namespace

std::vector<Command> workspace_commands() {
    return {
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
         {{"autor", "author", "<nome>", "autor padrão dos documentos"}, {"editor", "", "<comando>", "editor de texto"}},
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

        {"sair", "quit;q;exit", "", "Encerra o Studium", {}, Scope::Interface, cmd_quit}};
}

}  // namespace studium
