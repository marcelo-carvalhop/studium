// The commands of the versions of a project and of the commands typed: versao, comandos.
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

}  // namespace

std::vector<Command> version_commands() {
    return {{"versao registra",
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
             cmd_version_start}};
}

}  // namespace studium
