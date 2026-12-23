#include "app/operacoes.hpp"

#include <algorithm>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/backup.hpp"
#include "core/investigatio.hpp"
#include "ui/theme.hpp"

namespace studium::operacoes {

namespace {

constexpr std::size_t kBackups = 3;  // the last backups shown: when the newest was made matters, not all of them

std::string interrupted_state(const transactions::Interrupted& t) {
    if (t.active) return "em andamento";
    if (!t.problem.empty()) return "ilegível";
    return "interrompida";
}

std::string run_detail(const investigatio::RunRecord& r) {
    if (r.state == "em execução") return "Roda em segundo plano; x a cancela, e nada dela é publicado.";
    if (r.state == "publicando") return "Os resultados estão sendo gravados no projeto; essa etapa não se corta.";
    if (r.state == "órfã") return "O processo desta execução já não existe; x a registra como interrompida.";
    if (r.state == "executado") return "Terminou bem; os resultados estão no experimento. s abre o registro.";
    if (r.state == "cancelado") return "Foi cancelada; nada dela foi publicado. s abre o registro.";
    if (r.state == "interrompido") return "Parou sem terminar; nada dela foi publicado.";
    return "Terminou com erro (código " + std::to_string(r.code) + "); nada dela foi publicado. s abre o registro.";
}

}  // namespace

std::vector<Operation> all(const Workspace& w) {
    std::vector<Operation> current, interrupted, ended, backups;
    for (const investigatio::RunRecord& r : investigatio::runs(w)) {
        Operation o;
        o.kind = Operation::Kind::run;
        o.id = r.project + "/" + r.experiment + "/" + r.token;
        o.project = r.project;
        o.what = r.experiment + " " + std::string(glyphs().dot) + " " + r.title;
        o.state = r.state;
        o.started = r.started;
        o.ended = r.ended;
        o.profile = r.profile;
        o.report = r.log;
        o.detail = run_detail(r);
        o.cancellable = r.state == "em execução" || r.state == "órfã";
        o.running = r.state == "em execução" || r.state == "publicando";
        o.pending = r.state == "órfã";
        (r.current ? current : ended).push_back(std::move(o));
    }
    for (const transactions::Interrupted& t : transactions::interrupted(w.root())) {
        Operation o;
        o.kind = Operation::Kind::interrupted;
        o.id = t.id;
        o.project = t.scope;
        o.what = t.what.empty() ? "operação" : t.what;
        o.state = interrupted_state(t);
        o.started = t.started;
        o.detail = t.active ? "Outro processo do Studium ainda a faz; nada a fazer por aqui."
                   : !t.problem.empty()
                       ? "O registro não pôde ser lido (" + t.problem + "); fica como está, para ser conferido."
                       : "Parou no meio, sem perder nada; r a conclui ou desfaz, s mostra como.";
        o.resolvable = !t.active && t.problem.empty();
        o.running = t.active;
        o.pending = !t.active;
        interrupted.push_back(std::move(o));
    }
    for (const backup::Recorded& b : backup::history(w)) {
        if (backups.size() == kBackups) break;
        Operation o;
        o.kind = Operation::Kind::backup;
        o.id = files::name(b.file);
        o.what = std::string(b.encrypted ? "backup cifrado" : "backup") + ", " + text::size(b.bytes);
        o.state = b.present ? "gravado" : "fora do lugar";
        o.started = b.created;
        o.report = b.file;
        o.detail = b.present ? "Em " + files::shorten(files::parent(b.file)) +
                                   "; studium backup verifica confere o que há dentro."
                             : "Não está mais em " + files::shorten(files::parent(b.file)) +
                                   " como foi gravado: movido, alterado ou apagado.";
        backups.push_back(std::move(o));
    }
    std::vector<Operation> out = std::move(current);
    out.insert(out.end(), interrupted.begin(), interrupted.end());
    out.insert(out.end(), ended.begin(), ended.end());
    out.insert(out.end(), backups.begin(), backups.end());
    return out;
}

namespace {

std::string_view kind_name(Operation::Kind k) {
    switch (k) {
        case Operation::Kind::run: return "execucao";
        case Operation::Kind::interrupted: return "recuperacao";
        case Operation::Kind::backup: return "backup";
        case Operation::Kind::command: return "comando";
    }
    return "";
}

Result list(Context& c, const Arguments&) {
    Result r;
    const std::vector<Operation> found = all(c.workspace);
    Json items = Json::array();
    r.heads = {"Identificador", "Tipo", "Projeto", "Operação", "Situação", "Início"};
    std::size_t pending = 0, running = 0;
    for (const Operation& o : found) {
        pending += o.pending;
        running += o.running;
        r.rows.push_back({o.id, std::string(kind_name(o.kind)), o.project.empty() ? "—" : o.project, o.what, o.state,
                          o.started.substr(0, 16)});
        items.push(Json::object()
                       .set("id", o.id)
                       .set("tipo", kind_name(o.kind))
                       .set("projeto", o.project)
                       .set("operacao", o.what)
                       .set("situacao", o.state)
                       .set("inicio", o.started)
                       .set("fim", o.ended)
                       .set("perfil", o.profile)
                       .set("cancelavel", o.cancellable)
                       .set("resolvivel", o.resolvable)
                       .set("em_andamento", o.running)
                       .set("pede_decisao", o.pending));
    }
    if (r.rows.empty()) r.heads.clear();
    r.json = Json::object().set("formato", "studium-tarefas").set("versao_formato", 1).set("tarefas", items);
    std::vector<std::string> said;
    if (running) said.push_back(text::count(static_cast<long>(running), "em andamento", "em andamento"));
    if (pending) said.push_back(text::count(static_cast<long>(pending), "pede decisão", "pedem decisão"));
    r.message = found.empty()  ? "Nada em andamento, interrompido ou recente."
                : said.empty() ? "Nada em andamento nem à espera de decisão."
                               : text::join(said, "; ") +
                                     ". Uma execução se cancela com tarefas cancela <identificador>; uma operação "
                                     "interrompida se resolve com recuperacao resolve <identificador>.";
    return r;
}

Result cancel(Context& c, const Arguments& a) {
    const std::string id = a.word(0);
    for (const Operation& o : all(c.workspace)) {
        if (o.id != id) continue;
        if (o.kind == Operation::Kind::interrupted)
            throw Error("Uma operação interrompida não se cancela: recuperacao resolve " + id +
                        " a conclui ou desfaz, sem perder nada.");
        if (o.kind == Operation::Kind::backup) throw Error("Um backup pronto não se cancela.");
        if (o.state == "publicando")
            throw Error("A execução " + id +
                        " já terminou e está gravando os resultados; essa etapa não se interrompe.");
        if (!o.cancellable) throw Error("A execução " + id + " já terminou (" + o.state + "); não há o que cancelar.");
        if (!a.has("confirmar"))
            throw Error("Cancelar a execução " + id +
                        "? O que ela já produziu não é publicado. Repita com --confirmar.");
        const std::size_t first = id.find('/'), second = id.find('/', first + 1);
        Context in{c.workspace, o.project, c.interactive};
        Result r;
        r.message = investigatio::cancel_run(in, o.project, id.substr(first + 1, second - first - 1));
        r.changed = true;
        return r;
    }
    throw Error("Nenhuma operação com o identificador " + id + ". Para ver as que há: tarefas lista");
}

}  // namespace

std::vector<Command> commands() {
    return {
        {"tarefas lista",
         "tarefas;operacoes;operações",
         "",
         "O que roda, o que parou no meio e os últimos backups (=010)",
         {},
         Scope::Everywhere,
         list},
        {"tarefas cancela",
         "",
         "<identificador>",
         "Cancela uma execução em andamento, ou registra a órfã como interrompida",
         {{"confirmar", "", "", "cancela de fato"}},
         Scope::Everywhere,
         cancel},
    };
}

}  // namespace studium::operacoes
