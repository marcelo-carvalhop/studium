#include "app/diagnostico.hpp"
#include "core/perfis.hpp"
#include "core/praesentatio.hpp"

#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <cstdlib>

#include "app/editors.hpp"
#include "base/error.hpp"
#include "base/date.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/assinatura.hpp"
#include "core/catalog.hpp"
#include "core/backup.hpp"
#include "core/isolamento.hpp"
#include "core/settings.hpp"
#include "term/terminal.hpp"

namespace studium::diagnostico {

std::string_view label(Level l) {
    switch (l) {
        case Level::ok: return "ok";
        case Level::warn: return "aviso";
        case Level::missing: return "indisponível";
        case Level::error: return "erro";
    }
    return "";
}

namespace {

// The first line a program says about its version, or "" when it is not there or says nothing in two seconds.
std::string version_of(const std::string& program, std::vector<std::string> args = {"--version"}) {
    const std::string path = process::which(program);
    if (path.empty()) return {};
    std::vector<std::string> argv = {path};
    argv.insert(argv.end(), args.begin(), args.end());
    process::Options o;
    o.timeout = std::chrono::seconds(2);
    o.max_output = 4096;
    const process::Output out = process::run(argv, o);
    const std::string said = text::trim(out.out.empty() ? out.err : out.out);
    return said.empty() ? "presente" : text::clip(text::printable(text::lines(said).front()), 60);
}

struct Tool {
    const char* program;
    const char* name;
    const char* affects;
    const char* install;  // the Mint/Ubuntu package
    bool needed;          // without it something essential stops
};

}  // namespace

std::vector<Item> run(const Workspace& w) {
    std::vector<Item> out;
    const auto add = [&](std::string group, std::string name, Level level, std::string state, std::string affects,
                         std::string action) {
        out.push_back(
            {std::move(group), std::move(name), level, std::move(state), std::move(affects), std::move(action)});
    };

    // The program.
    add("Programa", "Studium", Level::ok, std::string(kVersion) + " " + std::string(kRelease), "", "");
#if defined(__clang__)
    add("Programa", "Compilado com", Level::ok, "Clang " __clang_version__, "", "");
#elif defined(__GNUC__)
    add("Programa", "Compilado com", Level::ok, "GCC " __VERSION__, "", "");
#endif

    // The workspace.
    const std::string root = w.root();
    struct ::stat st {};
    if (::stat(root.c_str(), &st) == 0) {
        char mode[8];
        std::snprintf(mode, sizeof mode, "%04o", static_cast<unsigned>(st.st_mode & 07777));
        const bool mine = st.st_uid == ::getuid();
        const bool open = (st.st_mode & 077) != 0;
        add("Espaço", "Pasta", !mine || open ? Level::warn : Level::ok,
            std::string(mode) + (mine ? "" : ", de outro usuário"), "quem mais pode ler a pesquisa",
            open ? "P na tela inicial fecha o espaço a outros (STU025)" : "");
    } else {
        add("Espaço", "Pasta", Level::error, "não pôde ser lida", "tudo", "confira o caminho do espaço");
    }
    struct ::statvfs fs {};
    if (::statvfs(root.c_str(), &fs) == 0) {
        const std::uint64_t free = static_cast<std::uint64_t>(fs.f_bavail) * fs.f_frsize;
        add("Espaço", "Espaço livre", free < (512ull << 20) ? Level::warn : Level::ok, text::size(free),
            "gravar, registrar versões, importar", free < (512ull << 20) ? "libere espaço no disco" : "");
    }
    try {
        std::size_t problems = 0, critical = 0;
        for (const settings::Issue& i : settings::review(w)) {
            if (i.info) continue;
            ++problems;
            critical += i.critical;
        }
        add("Espaço", "Configuração",
            critical   ? Level::error
            : problems ? Level::warn
                       : Level::ok,
            problems ? text::count(static_cast<long>(problems), "problema", "problemas") : "em ordem",
            "os valores configurados", problems ? "studium config verifica" : "");
    } catch (const Error& e) {
        add("Espaço", "Configuração", Level::error, e.what(), "os valores configurados", "studium config verifica");
    }
    const std::size_t unreadable = w.unreadable_projects().size();
    add("Espaço", "Projetos", unreadable ? Level::error : Level::ok,
        text::count(static_cast<long>(w.projects().size()), "projeto", "projetos") +
            (unreadable ? ", " + text::count(static_cast<long>(unreadable), "ilegível", "ilegíveis") : ""),
        "", unreadable ? "studium projeto lista mostra o motivo" : "");
    // The person's profiles that cannot be used: never skipped in silence (perfis::problems).
    try {
        const auto profiles = perfis::refused(w);
        add("Espaço", "Perfis de formatação", profiles.empty() ? Level::ok : Level::warn,
            profiles.empty() ? "todos legíveis" : profiles.front().file + ": " + profiles.front().problem,
            "exportação e pré-verificação", profiles.empty() ? "" : "corrija o arquivo; scriptorium perfis os lista");
        const auto recipients = praesentatio::refused_recipients(w);
        add("Espaço", "Perfis de destinatário", recipients.empty() ? Level::ok : Level::warn,
            recipients.empty() ? "todos legíveis" : recipients.front().file + ": " + recipients.front().problem,
            "pacotes da Praesentatio",
            recipients.empty() ? "" : "corrija o arquivo; praesentatio destinatarios os lista");
    } catch (const std::exception& e) {
        add("Espaço", "Perfis", Level::error, e.what(), "exportação e pacotes", "");
    }

    // The last backup this Studium made: how long ago, and whether it is still where it was written.
    {
        const std::vector<backup::Recorded> made = backup::history(w);
        if (made.empty()) {
            add("Espaço", "Backup", Level::warn, "nenhum feito por este Studium", "recuperar a pesquisa inteira",
                "studium backup cria <pasta fora do espaço>, num disco externo");
        } else {
            const backup::Recorded& last = made.front();
            const std::optional<Date> day =
                last.created.size() >= 10 ? Date::parse(last.created.substr(0, 10), Moment::now().date) : std::nullopt;
            const int age = day ? Moment::now().date - *day : 0;
            const std::string when = day ? day->br() + (age > 1 ? ", há " + std::to_string(age) + " dias" : "") : "";
            if (!last.present)
                add("Espaço", "Backup", Level::warn, "o último, de " + when + ", não está mais onde foi gravado",
                    "recuperar a pesquisa inteira", "studium backup lista <pasta> confere os que há");
            else
                add("Espaço", "Backup", age > 30 ? Level::warn : Level::ok, "último em " + when,
                    "recuperar a pesquisa inteira", age > 30 ? "studium backup cria <pasta fora do espaço>" : "");
        }
    }

    // What is pending.
    const auto interrupted = transactions::interrupted(root);
    add("Pendências", "Operações interrompidas", interrupted.empty() ? Level::ok : Level::warn,
        interrupted.empty() ? "nenhuma" : text::count(static_cast<long>(interrupted.size()), "operação", "operações"),
        "arquivos de uma operação pela metade", interrupted.empty() ? "" : "studium recuperacao lista");

    // The terminal.
    const char* term = std::getenv("TERM");
    add("Terminal", "TERM", Level::ok, term && *term ? term : "não definido", "", "");
    const char* color = std::getenv("NO_COLOR");
    add("Terminal", "Cores", Level::ok, color && *color ? "desligadas (NO_COLOR)" : "ligadas", "", "");
    // What the screens use to choose between UTF-8 symbols and ASCII: the first of LC_ALL, LC_CTYPE and LANG.
    std::string locale, variable;
    for (const char* name : {"LC_ALL", "LC_CTYPE", "LANG"})
        if (const char* value = std::getenv(name); value && *value) {
            locale = value;
            variable = name;
            break;
        }
    const bool utf8 = terminal_speaks_utf8();
    add("Terminal", "Codificação", utf8 ? Level::ok : Level::warn,
        locale.empty() ? "não definida" : text::clip(text::printable(locale), 40) + " (" + variable + ")",
        "acentos e símbolos", utf8 ? "" : "defina LANG=pt_BR.UTF-8; sem UTF-8, os símbolos viram ASCII");

    // The tools it calls.
    static const Tool tools[] = {
        {"git", "Git", "versões dos projetos", "git", true},
        {"gzip", "gzip", "cópias de projeto e backups", "gzip", true},
        {"curl", "curl", "metadados por DOI, ISBN e páginas web", "curl", false},
        {"pandoc", "Pandoc", "importar BibTeX/RIS, estilos CSL, exportar manuscritos", "pandoc", false},
        {"pdfinfo", "Poppler", "título, autoria e DOI de PDFs", "poppler-utils", false},
        {"latexmk", "LaTeX", "publicar em PDF", "latexmk texlive-latex-recommended", false},
        {"rsvg-convert", "rsvg-convert", "figuras SVG em LaTeX", "librsvg2-bin", false},
        {"python3", "Python 3", "experimentos do Investigatio", "python3", false},
        {"ssh-keygen", "OpenSSH", "assinatura das cópias", "openssh-client", false},
        {"age", "age", "backups cifrados", "age", false},
        {"prlimit", "prlimit", "limites de recursos das execuções", "util-linux", false},
        {"xdg-open", "xdg-open", "abrir PDFs e páginas no programa do sistema", "xdg-utils", false},
    };
    for (const Tool& t : tools) {
        const std::string program = t.program;
        std::string found = program == "pdfinfo" ? version_of(program, {"-v"}) : version_of(program);
        if (program == "ssh-keygen" && !found.empty()) {
            const std::string ssh = version_of("ssh", {"-V"});  // ssh-keygen says no version of its own
            found = ssh.empty() ? "presente" : ssh;
        }
        if (found.empty())
            add("Ferramentas", t.name, t.needed ? Level::error : Level::missing, "ausente", t.affects,
                std::string("sudo apt install ") + t.install);
        else
            add("Ferramentas", t.name, Level::ok, found, t.affects, "");
    }
    if (!process::which("ssh-keygen").empty() && !assinatura::available())
        add("Ferramentas", "Assinatura", Level::warn, assinatura::missing(), "assinatura das cópias",
            "atualize o OpenSSH para 8.0 ou mais novo");
    if (const std::string why = isolamento::missing(); why.empty())
        add("Ferramentas", "Bubblewrap", Level::ok, version_of("bwrap"), "execução isolada dos experimentos", "");
    else
        add("Ferramentas", "Bubblewrap", Level::missing, why, "execução isolada dos experimentos",
            process::which("bwrap").empty() ? "sudo apt install bubblewrap"
                                            : "permita namespaces de usuário, ou rode com --local");
    if (!process::which("python3").empty()) {
        process::Options o;
        o.timeout = std::chrono::seconds(5);
        o.max_output = 4096;
        const bool jupyter = process::run({process::which("python3"), "-m", "jupyter", "--version"}, o).ok();
        add("Ferramentas", "Jupyter", jupyter ? Level::ok : Level::missing, jupyter ? "presente" : "ausente",
            "experimentos em notebook", jupyter ? "" : "sudo apt install jupyter-nbconvert");
    }

    // The editors.
    for (const editors::Status& e : editors::status()) {
        const std::string name = e.name == "nvim" ? "Neovim" : e.name == "vim" ? "Vim" : "Emacs";
        if (e.program.empty()) {
            add("Editores", name, Level::missing, "ausente", "edição integrada", "");
            continue;
        }
        add("Editores", name, e.current ? Level::ok : Level::warn,
            e.current     ? "integração em dia"
            : e.installed ? "integração a atualizar"
                          : "sem integração",
            "edição integrada", e.current ? "" : "studium editor instala " + e.name);
    }
    return out;
}

std::string report(const Workspace& w, const std::vector<Item>& items) {
    // What would say who the person is or where their research lives is left out: the home and the workspace
    // become names, the rest stays as it was found.
    const auto mask = [&](std::string s) {
        for (const auto& [from, to] : {std::pair<std::string, std::string>{w.root(), "<espaço>"},
                                       std::pair<std::string, std::string>{files::home(), "~"}})
            for (size_t at; !from.empty() && from != "/" && (at = s.find(from)) != std::string::npos;)
                s.replace(at, from.size(), to);
        return s;
    };
    std::string out = "Diagnóstico do Studium " + std::string(kVersion) + "\n";
    std::string group;
    for (const Item& i : items) {
        if (i.group != group) {
            group = i.group;
            out += "\n" + group + "\n";
        }
        out += "  " + i.name + ": " + std::string(label(i.level)) + ", " + mask(i.state);
        if (!i.affects.empty() && i.level != Level::ok) out += " (afeta: " + i.affects + ")";
        if (!i.action.empty()) out += "; " + mask(i.action);
        out += "\n";
    }
    return out;
}

std::vector<Command> commands() {
    return {
        {"diagnostico",
         "doctor;diagnóstico",
         "",
         "Diz o que este Studium pode fazer aqui e o que o impede, sem alterar nada",
         {{"exportar", "", "<arquivo>", "grava o relatório num arquivo novo, sem caminhos pessoais"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::vector<Item> items = run(c.workspace);
             Result r;
             if (a.has("exportar")) {
                 const std::string file = files::expand(a.get("exportar"));
                 files::write_new(file, report(c.workspace, items));
                 r.message = "Relatório gravado em " + files::shorten(file) +
                             ". Os caminhos da sua pasta pessoal e do espaço foram trocados por nomes.";
                 return r;
             }
             r.heads = {"Grupo", "Item", "Situação", "Encontrado", "O que fazer"};
             r.json = Json::object().set("formato", std::string("studium-diagnostico")).set("versao_formato", 1);
             Json list = Json::array();
             std::size_t bad = 0;
             for (const Item& i : items) {
                 r.rows.push_back({i.group, i.name, std::string(label(i.level)), i.state, i.action});
                 list.push(Json::object()
                               .set("grupo", i.group)
                               .set("item", i.name)
                               .set("situacao", std::string(label(i.level)))
                               .set("encontrado", i.state)
                               .set("afeta", i.affects)
                               .set("acao", i.action));
                 bad += i.level == Level::error;
             }
             r.json.set("itens", std::move(list));
             if (c.interactive) r.open = "=027";
             r.status = bad ? 1 : 0;
             r.findings = bad != 0;
             return r;
         }},
    };
}

}  // namespace studium::diagnostico
