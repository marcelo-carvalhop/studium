#include "core/recuperacao.hpp"
#include "core/alteracao.hpp"

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"

namespace studium::recuperacao {

namespace {

constexpr uintmax_t kLogLimit = 256 * 1024;

std::string state_text(const transactions::Interrupted& t) {
    if (t.active) return "em andamento";
    if (!t.problem.empty()) return "registro ilegível";
    return t.state == "aplicando" ? "pela metade" : "não começou";
}

transactions::Interrupted find(const Workspace& w, const std::string& id) {
    for (const transactions::Interrupted& t : transactions::interrupted(w.root()))
        if (t.id == id) return t;
    throw Error("Nenhuma operação interrompida com o identificador " + id + ". Para ver as que há: recuperacao lista");
}

std::string what_resolve_does(const transactions::Interrupted& t) {
    return t.state == "aplicando" ? "conclui a operação, com o conteúdo que estava pronto"
                                  : "desfaz a operação, que ainda não tinha mudado nenhum arquivo";
}

// The private log of what recovery did: kept small, the oldest lines go first.
void log(const Workspace& w, const transactions::Interrupted& t, const std::vector<std::string>& done) {
    const std::string path = files::join(w.root(), ".studium/recuperacao.log");
    files::Loaded before;
    try {
        before = files::load_for_change(path, kLogLimit * 2);
    } catch (const Error&) {
        return;  // a log that cannot be read is left alone; the recovery itself is done
    }
    std::string text = before.bytes;
    text += Moment::now().date.iso() + " " + Moment::now().clock() + " " + t.id + " " + text::printable(t.what) + "\n";
    for (const std::string& line : done) text += "  " + text::printable(line) + "\n";
    if (text.size() > kLogLimit) {
        const size_t cut = text.find('\n', text.size() - kLogLimit);
        text = cut == std::string::npos ? std::string() : text.substr(cut + 1);
    }
    try {
        files::replace(path, text, before, 0600);
    } catch (const Error&) {}
}

Result list(Context& c, const Arguments&) {
    Result r;
    const auto all = transactions::interrupted(c.workspace.root());
    Json items = Json::array();
    r.heads = {"Identificador", "Operação", "Projeto", "Situação", "Início", "Arquivos"};
    for (const transactions::Interrupted& t : all) {
        r.rows.push_back({t.id, t.what, t.scope.empty() ? "—" : t.scope, state_text(t), t.started,
                          std::to_string(t.targets.size())});
        Json files = Json::array();
        for (const transactions::Target& target : t.targets) files.push(target.path);
        items.push(Json::object()
                       .set("id", t.id)
                       .set("operacao", t.what)
                       .set("projeto", t.scope)
                       .set("estado", t.state)
                       .set("situacao", state_text(t))
                       .set("inicio", t.started)
                       .set("problema", t.problem)
                       .set("arquivos", files));
    }
    if (r.rows.empty()) r.heads.clear();  // then the message is what is said, in a terminal or a pipe
    r.json = Json::object().set("formato", 1).set("operacoes", items);
    r.message = all.empty()
                    ? "Nenhuma operação interrompida."
                    : text::count(static_cast<long>(all.size()), "operação interrompida", "operações interrompidas") +
                          ". Para ver uma: recuperacao verifica <identificador>";
    return r;
}

Result verify(Context& c, const Arguments& a) {
    const transactions::Interrupted t = find(c.workspace, a.word(0));
    Result r;
    std::vector<std::string> lines = {"Operação: " + t.what, "Projeto: " + (t.scope.empty() ? "—" : t.scope),
                                      "Início: " + t.started, "Situação: " + state_text(t)};
    if (!t.problem.empty()) {
        lines.push_back("O registro não pôde ser lido: " + t.problem + ". Ele fica como está, para ser conferido.");
    } else if (t.active) {
        lines.push_back("Outro processo do Studium ainda faz esta operação; nada a fazer por aqui.");
    } else {
        lines.push_back("Com recuperacao resolve " + t.id + " --confirmar, o Studium " + what_resolve_does(t) + ":");
        for (const std::string& step : transactions::plan(t)) lines.push_back("  " + step);
    }
    r.text = text::join(lines, "\n");
    return r;
}

Result resolve(Context& c, const Arguments& a) {
    const transactions::Interrupted t = find(c.workspace, a.word(0));
    Result r;
    if (!a.has("confirmar") || a.has("prever")) {
        if (!t.problem.empty() || t.active) return verify(c, a);
        std::vector<std::string> lines = {"Nada foi feito ainda. Com --confirmar, o Studium " + what_resolve_does(t) +
                                          ":"};
        for (const std::string& step : transactions::plan(t)) lines.push_back("  " + step);
        lines.push_back("Para fazer: recuperacao resolve " + t.id + " --confirmar");
        r.text = text::join(lines, "\n");
        return r;
    }
    const std::vector<std::string> done = transactions::resolve(c.workspace.root(), t.id);
    log(c.workspace, t, done);
    r.text = text::join(done, "\n");
    r.message = (t.state == "aplicando" ? "Operação concluída: " : "Operação desfeita: ") + t.what + ".";
    r.changed = true;
    // The version the interrupted operation did not get to record, once, for the files it changed.
    if (t.state == "aplicando" && !t.scope.empty() && c.workspace.has_project(t.scope)) {
        const std::string root = c.workspace.project_path(t.scope);
        std::vector<std::string> paths;
        for (const transactions::Target& target : t.targets)
            if (text::starts_with(target.path, root + "/")) paths.push_back(target.path.substr(root.size() + 1));
        Context project{c.workspace, t.scope, c.interactive};
        try {
            record_change(project, "Recuperação: " + t.what, paths);
        } catch (const Error& e) {
            r.message += std::string(" ") + e.what();
        }
    }
    return r;
}

}  // namespace

std::string notice(const Workspace& w, bool interface) {
    try {
        size_t waiting = 0;
        for (const transactions::Interrupted& t : transactions::interrupted(w.root()))
            if (!t.active) ++waiting;
        if (waiting == 0) return {};
        return text::count(static_cast<long>(waiting), "operação ficou interrompida",
                           "operações ficaram interrompidas") +
               (interface ? " no meio; =010 mostra e conclui."
                          : " no meio; para ver e concluir: studium recuperacao lista");
    } catch (const std::exception&) {
        return {};
    }
}

std::vector<Command> commands() {
    return {
        {"recuperacao lista",
         "recuperacao",
         "",
         "As operações que ficaram interrompidas no meio, à espera de conclusão",
         {},
         Scope::Everywhere,
         list},
        {"recuperacao verifica",
         "",
         "<operação>",
         "O que aconteceu a cada arquivo de uma operação interrompida, e o que a conclusão faria",
         {},
         Scope::Everywhere,
         verify},
        {"recuperacao resolve",
         "recuperacao conclui",
         "<operação>",
         "Conclui ou desfaz uma operação interrompida",
         {{"confirmar", "", "", "faz; sem ela, diz o que seria feito"}, {"prever", "", "", "só diz o que seria feito"}},
         Scope::Everywhere,
         resolve},
    };
}

}  // namespace studium::recuperacao
