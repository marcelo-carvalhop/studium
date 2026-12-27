// The shell side of the program: parsing, completion and printing.
#include <signal.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "app/app.hpp"
#include "app/commands.hpp"
#include "base/files.hpp"
#include "base/log.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "core/history.hpp"
#include "core/lixeira.hpp"
#include "core/recuperacao.hpp"
#include "core/settings.hpp"
#include "core/bibliotheca.hpp"
#include "app/operacoes.hpp"
#include "base/transaction.hpp"
#include "core/diarium.hpp"
#include "core/investigatio.hpp"
#include "core/memoria.hpp"
#include "core/notae.hpp"
#include "core/praesentatio.hpp"

namespace studium {

namespace {

// Where a long command is, on one line of the error stream of a terminal that it rewrites (UI-CMD-011): at most
// five times a second, and at once when the step changes. The line goes away when the count is complete and before
// the result is printed; scripts and pipes see nothing of it.
class ProgressLine {
public:
    void show(const ProgressReport& p) {
        const long long now =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count();
        const bool complete = p.total > 0 && p.done >= p.total;
        if (complete) {
            clear();
            return;
        }
        if (p.step == step_ && now - shown_ < 200) return;
        step_ = p.step;
        shown_ = now;
        winsize size{};
        const int width = ::ioctl(STDERR_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 20 ? size.ws_col : 80;
        const std::string line = text::clip("studium: " + p.text(), width - 1);
        std::fprintf(stderr, "\r%s\x1b[K", line.c_str());
        std::fflush(stderr);
        visible_ = true;
    }
    void clear() {
        if (!visible_) return;
        std::fputs("\r\x1b[K", stderr);
        std::fflush(stderr);
        visible_ = false;
    }
    ProgressLine() = default;
    ProgressLine(const ProgressLine&) = delete;
    ProgressLine& operator=(const ProgressLine&) = delete;
    ~ProgressLine() { clear(); }

private:
    std::string step_;
    long long shown_ = 0;
    bool visible_ = false;
};

using Words = std::vector<std::string>;

void print(const std::string& s) {
    std::fwrite(s.data(), 1, s.size(), stdout);
    if (!s.empty() && s.back() != '\n') std::fputc('\n', stdout);
}

// Aligned columns for people; tabs and no heading for programs.
void print_table(const Result& r) {
    if (!::isatty(STDOUT_FILENO)) {
        for (const Words& row : r.rows) print(text::join(row, "\t"));
        return;
    }
    if (r.rows.empty()) {
        print("Nenhum resultado.");
        return;
    }
    std::vector<int> widths;
    for (const std::string& h : r.heads) widths.push_back(text::width(h));
    for (const Words& row : r.rows)
        for (size_t i = 0; i < row.size() && i < widths.size(); ++i)
            widths[i] = std::max(widths[i], text::width(row[i]));
    const bool color = !std::getenv("NO_COLOR");
    const auto line = [&](const Words& cells) {
        std::string out;
        for (size_t i = 0; i < cells.size(); ++i)
            out += i + 1 == cells.size() ? cells[i] : text::pad(cells[i], widths[i]) + "  ";
        return out;
    };
    print((color ? "\x1b[2m" : "") + line(r.heads) + (color ? "\x1b[0m" : ""));
    for (const Words& row : r.rows) print(line(row));
}

std::string project_from_surroundings(const Workspace& w) {
    if (!w.initialized()) return {};
    char cwd[4096];
    if (::getcwd(cwd, sizeof cwd))
        if (const auto id = w.project_at(cwd)) return *id;
    if (const char* id = std::getenv("STUDIUM_PROJETO"); id && *id && w.has_project(id)) return id;
    return {};
}

}  // namespace

// UX-008 and UX-010: the interface draws screens with the cursor, so it needs a terminal that reads keys and moves
// the cursor; everything it shows is also said by the commands, as plain text.
std::string interface_refusal(bool terminal, std::string_view term) {
    if (!terminal)
        return "A interface precisa de um terminal interativo. Para usar em scripts, consulte: studium ajuda";
    if (term.empty() || term == "dumb")
        return "Este terminal não desenha telas (TERM=" + std::string(term.empty() ? "vazio" : term) +
               "). Os comandos dizem o mesmo em texto: studium ajuda; uma tela: studium tela <código>.";
    return {};
}

namespace {

int open_interface(Workspace workspace, const std::string& address) {
    const char* term = std::getenv("TERM");
    if (const std::string why = interface_refusal(::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO), term ? term : "");
        !why.empty())
        throw Error(why);
    App app(std::move(workspace));
    return app.run(address);
}

// studium __completar <words...>: the last word is the one being typed.
int complete(const Workspace& workspace, Words words) {
    std::string partial;
    if (!words.empty()) {
        partial = words.back();
        words.pop_back();
    }
    std::set<std::string> seen;
    const auto offer = [&](std::string_view value, std::string_view meaning) {
        if (text::starts_with(text::plain(value), text::plain(partial)) && seen.insert(std::string(value)).second) {
            print(std::string(value) + "\t" + std::string(meaning));
        }
    };
    std::string project = project_from_surroundings(workspace);
    // "-p tcc" anywhere names the project and is no word of the command: what follows completes the same.
    for (size_t i = 0; i + 1 < words.size();) {
        if (words[i] == "-p" || words[i] == "--projeto" || words[i] == "--project") {
            project = words[i + 1];
            words.erase(words.begin() + static_cast<long>(i), words.begin() + static_cast<long>(i) + 2);
        } else {
            ++i;
        }
    }
    const auto projects = [&] {
        if (workspace.initialized())
            for (const Project& p : workspace.projects()) offer(p.id, p.title);
    };
    if (project.empty() && workspace.initialized())
        if (const auto all = workspace.projects(); all.size() == 1) project = all[0].id;

    if (!words.empty()) {  // values of options
        const std::string& last = words.back();
        if (last == "-p" || last == "--projeto" || last == "--project") {
            projects();
            return 0;
        }
        if (last == "--modelo" || last == "--template") {
            for (const Template& t : kTemplates) offer(t.key, t.label);
            return 0;
        }
        if (last == "--natureza") {
            for (const Nature& n : natures()) offer(n.key, n.label);
            return 0;
        }
        if (last == "--modulo" || last == "--module") {
            for (const Module& m : kModules) offer(m.name, m.label);
            return 0;
        }
        if (last == "--norma") {
            for (const std::string_view s : kCitationStyles) offer(s, "norma");
            return 0;
        }
        if (last == "--formato") {
            for (const char* f : {"texto", "ansi", "svg"}) offer(f, "formato");
            return 0;
        }
    }
    size_t used = 0;
    const Command* command = find_command(words, used);
    // Next word of a command name: "agenda" -> nova, lista, conclui...
    for (const Command& c : commands()) {
        if (c.scope == Scope::Interface || c.name.front() == '_') continue;
        const auto parts = text::split(c.name, ' ');
        if (parts.size() <= words.size() || !std::equal(words.begin(), words.end(), parts.begin())) continue;
        const std::string& next = parts[words.size()];
        std::string meaning(c.help);
        if (words.empty() && parts.size() > 1) {
            std::vector<std::string> verbs;
            for (const Command& k : commands())
                if (text::starts_with(k.name, next + " ") && k.scope != Scope::Interface)
                    verbs.push_back(std::string(k.name.substr(next.size() + 1)));
            meaning = text::join(verbs, ", ");
        }
        offer(next, meaning);
    }
    if (words.empty()) projects();  // "studium tcc" opens the project
    if (!command) return 0;
    if (text::starts_with(partial, "-")) {
        for (const Option& o : command->options) offer("--" + std::string(o.name), o.help);
        offer("-p", "projeto");
        offer("--json", "saída em JSON, nas listagens");
        return 0;
    }
    const std::string arguments(command->arguments);
    if (words.size() > used && arguments.find(' ') == std::string::npos) return 0;
    const std::string first = arguments.substr(0, arguments.find(' '));
    if (first.find('|') != std::string::npos) {
        for (const std::string& v : text::split(std::string_view(first).substr(1, first.size() - 2), '|')) offer(v, "");
    } else if (first == "[projeto]") {
        projects();
    } else if (first == "<código>") {
        for (const PanelName& p : panel_names()) {
            char c[8];
            std::snprintf(c, sizeof c, "%03d", p.code);
            offer(c, p.title);
        }
    } else if (first == "[endereço]") {
        projects();
        if (!project.empty())
            for (const Target& t : index_targets(workspace, project)) offer(t.address, t.label);
    } else if (!project.empty() && first == "<caminho>") {
        for (const Document& d : workspace.documents(project)) offer(d.path, d.title);
    } else if (!project.empty() && (first == "<chave>" || first == "<principal>") &&
               text::starts_with(command->name, "referencia ")) {
        for (const auto& r : bib::list(workspace, project)) offer(r.key, r.get("title"));
    } else if (!project.empty() && first == "<matriz>") {
        for (const files::Entry& f : files::list(files::join(workspace.project_path(project), "Bibliotheca/Matrizes")))
            if (f.regular && files::extension(f.name) == ".json") offer(files::stem(f.name), "matriz de literatura");
    } else if (!project.empty() && first == "<id>" && text::starts_with(command->name, "notae ")) {
        for (const notae::Note& n : notae::list(workspace, project)) offer(n.id, n.title);
    } else if (!project.empty() && first == "<id>" && text::starts_with(command->name, "investigatio hipotese")) {
        for (const investigatio::Hypothesis& h : investigatio::hypotheses(workspace, project)) offer(h.id, h.title);
    } else if (!project.empty() && first == "<id>" && text::starts_with(command->name, "investigatio ")) {
        for (const investigatio::Experiment& e : investigatio::experiments(workspace, project))
            if (!e.retired || text::ends_with(command->name, "restaura")) offer(e.id, e.title);
    } else if (!project.empty() && first == "<id>" && text::starts_with(command->name, "agenda ")) {
        Agenda agenda(workspace.project_path(project));
        agenda.load();
        for (const Entry& e : agenda.upcoming(Moment::now().date)) offer(e.id, e.date.br_short() + "  " + e.title);
    } else if (!project.empty() && first == "<cartão>") {
        for (const memoria::Card& c : memoria::load(workspace.project_path(project)).cards)
            offer(c.id, text::lines(c.question).front());
    } else if (!project.empty() && first == "<pacote>") {
        for (const praesentatio::Package& p : praesentatio::list(workspace.project_path(project)))
            offer(p.slug, p.title);
    } else if (first == "<entrada>" && text::starts_with(command->name, "diario ")) {
        for (const diarium::Entry& e : diarium::entries(workspace)) offer(files::name(e.path), e.title);
    } else if (first == "<entrada>" && text::starts_with(command->name, "lixeira ")) {
        for (const lixeira::Entry& e : lixeira::entries(workspace)) offer(e.name, e.title);
    } else if (first == "<identificador>") {
        for (const operacoes::Operation& o : operacoes::all(workspace))
            if (o.cancellable) offer(o.id, o.what);
    } else if (first == "<operação>") {
        for (const transactions::Interrupted& t : transactions::interrupted(workspace.root())) offer(t.id, t.what);
    } else if (!project.empty() && first == "<versão>") {
        History h(workspace.project_path(project));
        h.load(30);
        for (const Version& v : h.versions()) offer(v.id, v.when.date.br_short() + "  " + v.summary);
    }
    return 0;
}

int dispatch(Words words) {
    std::string root;
    std::string chosen;
    for (size_t i = 0; i < words.size();) {  // global options may come anywhere
        const std::string w = words[i];
        if (w == "--root" && i + 1 < words.size()) {
            root = words[i + 1];
            words.erase(words.begin() + static_cast<long>(i), words.begin() + static_cast<long>(i) + 2);
        } else if (text::starts_with(w, "--root=")) {
            root = w.substr(7);
            words.erase(words.begin() + static_cast<long>(i));
        } else {
            ++i;
        }
    }
    Workspace workspace(root);
    if (!words.empty() && words[0] == "__completar") return complete(workspace, {words.begin() + 1, words.end()});
    if (!words.empty() && (words[0] == "--version" || words[0] == "-V")) {
        print("Studium " + std::string(kVersion));
        return 0;
    }
    if (!words.empty() && (words[0] == "--help" || words[0] == "-h")) words = {"ajuda"};
    // A project kept in the Lixeira past its time goes before a command reads the workspace; the interface says it
    // on its first screen, the shell on the terminal.
    const bool interface = words.empty() || words[0] == "tui" || (words[0] == "-p" && words.size() == 2);
    if (!interface && workspace.initialized()) {
        try {
            if (const std::string expired = lixeira::expire(workspace); !expired.empty() && ::isatty(STDERR_FILENO))
                std::fprintf(stderr, "studium: %s\n", expired.c_str());
        } catch (const std::exception&) {}
        // An operation left in the middle is said before anything else, except to the commands that resolve it.
        if (words[0] != "recuperacao" && words[0] != "recuperação")
            if (const std::string pending = recuperacao::notice(workspace); !pending.empty())
                std::fprintf(stderr, "studium: %s\n", pending.c_str());
        if (words[0] != "config" && ::isatty(STDERR_FILENO))
            if (const std::string wrong = settings::notice(workspace); !wrong.empty())
                std::fprintf(stderr, "studium: %s\n", wrong.c_str());
    }
    if (words.empty() || words[0] == "tui")
        return open_interface(std::move(workspace), project_from_surroundings(workspace));
    if (words[0] == "-p" && words.size() == 2) return open_interface(std::move(workspace), words[1]);
    // "-p tcc" before the command names the project; it is no word of the command, nor the value of its last option.
    std::string leading_project;
    if ((words[0] == "-p" || words[0] == "--projeto") && words.size() > 2) {
        leading_project = words[1];
        words.erase(words.begin(), words.begin() + 2);
    }

    size_t used = 0;
    const Command* command = find_command(words, used);
    if (!command) {  // "studium tcc", "studium tcc/agenda", "studium =160": an address alone opens it
        const std::string first = words[0].substr(0, words[0].find('/'));
        if (words[0].front() == '=' ||
            (workspace.initialized() && text::slug(first) == first && workspace.has_project(first))) {
            words.insert(words.begin(), "ir");
            command = find_command(words, used);
        }
    }
    if (command && std::find(words.begin(), words.end(), "--help") != words.end()) {
        words = {"ajuda", std::string(command->name)};
        command = find_command(words, used);
    }
    if (!command) {
        std::string message = "Comando desconhecido: " + words[0] + ".";
        std::string near;
        int best = 3;  // up to two letters wrong
        for (const Command& c : commands()) {
            if (c.scope == Scope::Interface || c.name.front() == '_') continue;
            const std::string head(c.name.substr(0, c.name.find(' ')));
            const int distance = text::starts_with(head, words[0]) ? 0 : text::distance(text::plain(words[0]), head);
            if (distance < best) {
                best = distance;
                near = head;
            }
        }
        std::vector<std::string> group;
        for (const Command& c : commands())
            if (text::starts_with(c.name, words[0] + " ")) group.push_back(std::string(c.name));
        if (!group.empty())
            message = "Complete o comando: " + text::join(group, ", ") + ".";
        else if (!near.empty())
            message += " Talvez: studium " + near + ".";
        throw UsageError(message + " Consulte: studium ajuda");
    }
    Arguments arguments = parse_arguments(*command, {words.begin() + static_cast<long>(used), words.end()});
    if (!leading_project.empty() && !arguments.has("projeto")) arguments.options["projeto"] = leading_project;
    Context context{workspace, "", false};
    const std::string_view name = command->name;
    const bool standalone = name == "iniciar" || name == "ajuda" || name == "diagnostico" || name == "completar" ||
                            name == "modelos" || text::starts_with(name, "editor ") || name == "caminho" ||
                            name == "tela" || name == "__data" || name == "tutorial iniciar";
    if (!standalone && !workspace.initialized()) workspace.config();  // explains how to start
    if (arguments.has("projeto"))
        context.project = workspace.project(arguments.get("projeto")).id;
    else
        context.project = project_from_surroundings(workspace);

    if (workspace.initialized()) log::start(workspace.root());
    History::pack_threshold = pack_threshold(workspace);
    ProgressLine progress;
    if (::isatty(STDERR_FILENO)) context.progress = [&](const ProgressReport& p) { progress.show(p); };
    const Result r = [&] {
        try {
            return command->run(context, arguments);
        } catch (const std::exception&) {
            // The command and its module, never the message: it may hold a title, a path or a value.
            log::write(log::Level::error, "comando.falhou", command_group(*command), command->name);
            throw;
        }
    }();
    progress.clear();
    // On the error stream: --json keeps its standard output for data only.
    if (const std::string note = unconfirmed_note(); !note.empty()) std::fprintf(stderr, "%s\n", note.c_str());
    const bool navigation =
        !r.open.empty() && r.message.empty() && r.text.empty() && r.heads.empty() && r.json.kind() == Json::Kind::Null;
    if (navigation) return open_interface(std::move(workspace), r.open);
    if (arguments.has("json") && r.json.kind() != Json::Kind::Null) {
        print(r.json.dump());
        return r.status;
    }
    if (!r.message.empty() && r.heads.empty()) print(r.message);
    if (!r.heads.empty()) print_table(r);
    if (!r.text.empty()) print(r.text);
    if (!r.message.empty() && !r.heads.empty() &&
        (::isatty(STDOUT_FILENO) || name == "referencia importa" || name == "referencia consulta-doi" ||
         name == "referencia consulta-id" || name == "referencia auditoria" || name == "espaco verifica" ||
         name == "espaco limpa" || name == "memoria ids" || name == "memoria importa" || name == "notae move" ||
         name == "notae vinculos corrige" || name == "notae vinculos confere" || name == "diario exporta" ||
         name == "agenda importa ics" || name == "agenda base" || name == "agenda replaneja" ||
         name == "agenda caminho" || name == "agenda semana" || name == "agenda tempo relatorio" ||
         name == "agenda desvios" || name == "agenda serie" || name == "agenda impacto" ||
         name == "praesentatio prepara" || name == "praesentatio publica" || name == "praesentatio promove" ||
         name == "praesentatio verifica" || name == "praesentatio compara" || name == "scriptorium composicao audita"))
        print("\n" + r.message);
    if (!r.view.empty()) {
        if (r.view_background) {
#ifdef __APPLE__
            process::background(r.view_command.empty() ? std::vector<std::string>{"open", r.view} : r.view_command);
#else
            process::background(r.view_command.empty() ? std::vector<std::string>{"xdg-open", r.view} : r.view_command);
#endif
        } else if (r.view_line == 0 &&
                   process::foreground(r.view_command.empty() ? std::vector<std::string>{"xdg-open", r.view}
                                                              : r.view_command) != 0)
            throw Error("Não foi possível abrir a fonte; verifique xdg-open.");
        if (!r.view_reference.empty()) {
            bib::record_access(context, r.view_reference, r.view);
            print("Consulta registrada; data de acesso web inalterada.");
        }
    }
    if (!r.write.empty()) {  // the Diarium: no project and no version
        App app(std::move(workspace));
        app.start();
        app.edit_personal(files::relative(app.workspace().root(), r.write), r.line);
        if (!app.last_error().empty()) throw Error(app.last_error());
        return r.status;
    }
    if (!r.edit.empty()) {
        // The same path as the interface: the integration is loaded and the edition becomes a version.
        App app(std::move(workspace));
        app.start(context.project);
        app.edit(files::relative(app.session().root, r.edit), r.line);
        if (!app.last_error().empty()) throw Error(app.last_error());
    }
    return r.status;
}

}  // namespace

int run_shell(int argc, char** argv) {
    std::setlocale(LC_ALL, "");
    ::signal(SIGPIPE, SIG_IGN);
    process::restrict_self();
    // What a Studium that ended badly left in the private temporary area goes now; nothing of a live one does.
    try {
        files::sweep(files::temporary_root());
    } catch (...) {}
    try {
        return dispatch(Words(argv + 1, argv + argc));
    } catch (const UsageError& e) {
        std::fflush(stdout);
        std::fprintf(stderr, "studium: %s\n", e.what());
        return 2;
    } catch (const std::exception& e) {
        std::fflush(stdout);
        std::fprintf(stderr, "studium: %s\n", e.what());
        return 1;
    }
}

}  // namespace studium
