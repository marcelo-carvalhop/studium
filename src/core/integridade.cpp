#include "core/integridade.hpp"

#include <algorithm>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/agenda.hpp"
#include "core/bibliotheca.hpp"
#include "core/espaco.hpp"
#include "core/history.hpp"
#include "core/investigatio.hpp"
#include "core/memoria.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/praesentatio.hpp"
#include "core/settings.hpp"

namespace studium::integridade {

std::string_view label(Severity s) {
    switch (s) {
        case Severity::info: return "informação";
        case Severity::warn: return "aviso";
        case Severity::error: return "erro";
    }
    return "";
}

namespace {

// The SHA-256 of a file read in pieces, whatever its size, or "" when it cannot be read.
std::string digest(const std::string& path) {
    try {
        return files::sha256_of(path);
    } catch (const Error&) {
        return {};
    }
}

struct Audit {
    std::vector<Finding> out;
    void add(std::string code, Severity s, std::string project, std::string path, std::string what, std::string impact,
             std::string action, bool repairable = false) {
        out.push_back({std::move(code), s, std::move(project), std::move(path), std::move(what), std::move(impact),
                       std::move(action), repairable});
    }
};

void workspace_checks(const Workspace& w, Audit& a) {
    try {
        for (const settings::Issue& i : settings::review(w))
            if (!i.info)
                a.add(i.critical ? "INT.CONFIG.ILEGIVEL" : "INT.CONFIG.VALOR",
                      i.critical ? Severity::error : Severity::warn, "", ".studium/config.json", i.text,
                      "valem os padrões; a Lixeira não apaga nada", "studium config verifica");
    } catch (const Error& e) {
        a.add("INT.CONFIG.ILEGIVEL", Severity::error, "", ".studium/config.json", e.what(), "valem os padrões",
              "studium config verifica");
    }
    for (const transactions::Interrupted& t : transactions::interrupted(w.root())) {
        if (t.active) continue;
        a.add("INT.TRANSACAO.PENDENTE", t.problem.empty() ? Severity::warn : Severity::error, t.scope,
              ".studium/transacoes/" + t.id + ".json",
              t.what.empty() ? "operação interrompida" : "operação interrompida: " + t.what,
              "os arquivos dela podem estar pela metade", "studium recuperacao verifica " + t.id);
    }
    for (const Project& p : w.unreadable_projects())
        a.add("INT.PROJETO.ILEGIVEL", Severity::error, p.id, "project.json", p.problem, "o projeto não abre",
              "corrija o arquivo, ou restaure-o de uma versão");
    std::size_t leftovers = 0;
    for (const espaco::Leftover& l : espaco::survey(w).leftovers) {
        leftovers += l.removable && l.kind == espaco::Kind::Temporary;
        if (l.kind == espaco::Kind::Conflict)
            a.add("INT.ARQUIVO.CONFLITO", Severity::warn, "", l.path, "versão concorrente preservada",
                  "as duas versões podem conter alterações distintas",
                  "compare os arquivos no editor; só retire a cópia depois de conferir o resultado");
    }
    if (leftovers)
        a.add("INT.ESPACO.TEMPORARIO", Severity::info, "", "",
              text::count(static_cast<long>(leftovers), "temporário deixado", "temporários deixados") +
                  " por processos que terminaram",
              "só ocupam espaço", "integridade repara, ou L em STU025", true);
}

void project_checks(const Workspace& w, const Project& p, Audit& a) {
    const std::string root = w.project_path(p.id);
    if (const std::string d = origem::divergence(w, p.id); !d.empty())
        a.add("INT.ORIGEM.DIVERGENTE", Severity::warn, p.id, std::string(origem::kFile), d,
              "a autoria registrada não confere com o histórico", "confira com studium projeto origem");
    if (History::available() && History(root).active()) {
        History h(root);
        h.load(50);
        if (!h.problem().empty())
            a.add("INT.HISTORICO.ILEGIVEL", Severity::error, p.id, ".git", h.problem(),
                  "as versões não podem ser lidas", "faça um backup e confira o repositório com git fsck");
        else if (!h.pending().empty())
            a.add("INT.HISTORICO.PENDENTE", Severity::info, p.id, "",
                  text::count(static_cast<long>(h.pending().size()), "arquivo alterado", "arquivos alterados") +
                      " sem versão registrada",
                  "o estado atual não está no histórico", "F6 em Versões, ou studium versao registra");
    }
    // Bibliotheca: each record, its source and its fingerprint; referencias.bib against the records.
    bool readable = true;
    for (const bib::Record& r : bib::list(w, p.id)) {
        const std::string path = "Bibliotheca/Referencias/" + r.key + "/registro.json";
        if (!r.problem.empty()) {
            readable = false;
            a.add("INT.BIB.ILEGIVEL", Severity::error, p.id, path, r.problem, "a referência não pode ser usada",
                  "corrija o arquivo, ou restaure-o de uma versão");
            continue;
        }
        if (r.legacy || r.retired()) continue;
        const std::string source = r.get("file");
        if (source.empty()) continue;
        std::string full;
        try {
            const std::string prefix = "Bibliotheca/Referencias/" + r.key + "/Fontes/";
            if (!text::starts_with(source, prefix)) throw Error("Fonte fora do diretório da referência.");
            full = files::safe(root, source);
        } catch (const Error& e) {
            a.add("INT.BIB.FONTE.CAMINHO", Severity::error, p.id, path, e.what(), "a fonte não pode ser conferida",
                  "corrija o campo file do registro, ou restaure-o de uma versão");
            continue;
        }
        if (!files::is_file(full)) {
            a.add("INT.BIB.FONTE.AUSENTE", Severity::warn, p.id, source, "a fonte de " + r.key + " não está na pasta",
                  "a referência fica sem o arquivo lido", "restaure-a de um backup, ou cadastre a fonte de novo");
            continue;
        }
        const std::string recorded = r.get("sha256");
        if (!recorded.empty() && digest(full) != recorded)
            a.add("INT.BIB.FONTE.ALTERADA", Severity::error, p.id, source,
                  "a fonte de " + r.key + " não é a que foi cadastrada: o SHA-256 dela não confere",
                  "citações e notas apontam para outro texto",
                  "confira o arquivo; restaure-o de um backup, ou "
                  "cadastre a fonte nova como outra versão");
    }
    if (readable) {
        try {
            if (!bib::bibliography_current(w, p.id))
                a.add("INT.BIB.BIBTEX.DIVERGENTE", Severity::warn, p.id, "Bibliotheca/referencias.bib",
                      "referencias.bib não é o que os registros dão", "a compilação cita entradas diferentes",
                      "integridade repara", true);
        } catch (const Error& e) {
            a.add("INT.BIB.BIBTEX.ILEGIVEL", Severity::error, p.id, "Bibliotheca/referencias.bib", e.what(),
                  "a compilação não encontra as referências", "corrija o arquivo, ou restaure-o de uma versão");
        }
    }
    try {
        for (const bib::AuditIssue& i : bib::audit(w, p.id, notae::broken_anchors(w, p.id)).issues)
            if (!i.has_reference)
                a.add("INT.CITACAO.SEM.REFERENCIA", Severity::warn, p.id, i.document,
                      "a citação de " + i.key + " não tem referência na Bibliotheca", "a bibliografia sai incompleta",
                      "cadastre a referência, ou corrija a chave");
    } catch (const Error&) {}
    // Notae.
    for (const notae::Note& n : notae::unreadable(w, p.id))
        a.add("INT.NOTAE.ILEGIVEL", Severity::error, p.id, n.path, n.problem, "a nota não pode ser usada",
              "corrija o arquivo, ou restaure-o de uma versão");
    for (const notae::Note& n : notae::list(w, p.id))
        if (!n.legacy && n.missing && !n.archived)
            a.add("INT.NOTAE.AUSENTE", Severity::warn, p.id, n.path, "o texto da nota " + n.id + " não está na pasta",
                  "a nota fica só com a ficha", "restaure-o de uma versão");
    // Memoria.
    for (const std::string& problem : memoria::load(root).problems)
        a.add("INT.MEMORIA.ARQUIVO", Severity::warn, p.id, "Memoria", problem, "cartões ficam fora da revisão",
              "corrija o arquivo indicado");
    // Agenda.
    try {
        Agenda agenda(root);
        agenda.load();
    } catch (const Error& e) {
        a.add("INT.AGENDA.ILEGIVEL", Severity::error, p.id, "Agenda/agenda.org", e.what(), "a agenda não abre",
              "corrija o arquivo, ou restaure-o de uma versão");
    }
    // Praesentatio: the manifest of each package, and each publication against its own manifest.
    for (const praesentatio::Package& k : praesentatio::list(root)) {
        if (!k.problem.empty())
            a.add("INT.PRAESENTATIO.MANIFESTO", Severity::error, p.id, "Praesentatio/" + k.slug + ".json", k.problem,
                  "o pacote não pode ser alterado", "corrija o arquivo, ou restaure-o de uma versão");
        for (const praesentatio::Publication& pub : k.publications) {
            try {
                if (pub.folder.empty() || !text::starts_with(pub.folder, std::string(praesentatio::kPublished) + "/"))
                    throw Error("Pasta de publicação fora de Praesentatio.");
                const std::string folder = files::safe(root, pub.folder);
                const files::Loaded m = files::load(files::safe(folder, "manifesto.json"), 16u << 20);
                if (!m.ok()) {
                    a.add("INT.PRAESENTATIO.PUBLICACAO", Severity::warn, p.id, pub.folder,
                          "a publicação não tem o manifesto (" + m.reason() + ")", "não se pode conferir o que saiu",
                          "restaure a pasta de uma versão");
                    continue;
                }
                const Json j = Json::parse_strict(m.bytes);
                if (const Json* list = j.find("arquivos"))
                    for (const Json& f : list->items()) {
                        std::string file;
                        try {
                            if (f.str("arquivo").empty()) throw Error("Caminho de arquivo vazio.");
                            file = files::safe(folder, f.str("arquivo"));
                        } catch (const Error& e) {
                            a.add("INT.PRAESENTATIO.CAMINHO", Severity::error, p.id, pub.folder + "/manifesto.json",
                                  e.what(), "um arquivo publicado não foi conferido",
                                  "corrija o registro ou restaure a publicação");
                            continue;
                        }
                        if (digest(file) != f.str("sha256"))
                            a.add("INT.PRAESENTATIO.PUBLICACAO", Severity::error, p.id,
                                  pub.folder + "/" + f.str("arquivo"),
                                  "o arquivo publicado não confere com o manifesto da publicação",
                                  "o que está na pasta não é o que saiu", "restaure-o de uma versão");
                    }
            } catch (const Error& e) {
                a.add("INT.PRAESENTATIO.PUBLICACAO", Severity::error, p.id, "Praesentatio/" + k.slug + ".json",
                      e.what(), "não se pode conferir o que saiu", "restaure-o de uma versão");
            }
        }
    }
    // Investigatio: runs reserved whose process is gone.
    for (const investigatio::Experiment& e : investigatio::experiments(w, p.id))
        if (investigatio::run_state(w, p.id, e) == "órfã")
            a.add("INT.INVESTIGATIO.ORFA", Severity::warn, p.id, e.folder + "/.execucao",
                  "a execução de " + e.id + " terminou sem ser registrada", "o experimento parece em execução",
                  "studium investigatio experimento cancela " + e.id + " -p " + p.id + " --confirmar");
}

}  // namespace

std::vector<Finding> verify(const Workspace& w, const std::string& project) {
    Audit a;
    if (project.empty()) workspace_checks(w, a);
    for (const Project& p : w.projects()) {
        if (!project.empty() && p.id != project) continue;
        try {
            project_checks(w, p, a);
        } catch (const Error& e) {
            a.add("INT.PROJETO.AUDITORIA", Severity::error, p.id, "", e.what(), "parte do projeto não foi conferida",
                  "corrija o que a mensagem aponta e repita");
        }
    }
    std::stable_sort(a.out.begin(), a.out.end(), [](const Finding& x, const Finding& y) {
        return static_cast<int>(x.severity) > static_cast<int>(y.severity);
    });
    return a.out;
}

Repair repair(Context& c, const std::string& project, bool confirm, const std::string& code) {
    Repair r;
    for (const Finding& f : verify(c.workspace, project)) {
        if (!f.repairable || (!code.empty() && f.code != code)) continue;
        if (f.code == "INT.BIB.BIBTEX.DIVERGENTE") {
            r.steps.push_back(f.project + ": refazer Bibliotheca/referencias.bib a partir dos registros (as linhas "
                                          "escritas por você ficam)");
            if (confirm) {
                Context here{c.workspace, f.project, c.interactive};
                bib::regenerate_bibliography(here);
            }
        } else if (f.code == "INT.ESPACO.TEMPORARIO") {
            r.steps.push_back("remover " + f.what);
            if (confirm) espaco::clean(c.workspace, espaco::Kind::Temporary);
        }
    }
    r.done = confirm && !r.steps.empty();
    return r;
}

std::vector<Command> commands() {
    return {
        {"integridade verifica",
         "integridade",
         "",
         "Confere o espaço inteiro, ou um projeto (-p), sem alterar nada",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             // One project only when asked with -p: from inside a project, the audit is still of the whole space.
             const std::string project = a.has("projeto") ? c.project : std::string();
             if (c.interactive && project.empty()) {
                 // The dedicated panel performs the audit once, in its refresh path.
                 Result r;
                 r.open = "=027";
                 r.json = Json::object().set("formato", "studium-integridade");
                 return r;
             }
             const std::vector<Finding> found = verify(c.workspace, project);
             Result r;
             r.heads = {"Código", "Gravidade", "Projeto", "Caminho", "O que é", "O que fazer"};
             Json list = Json::array();
             std::size_t errors = 0;
             for (const Finding& f : found) {
                 r.rows.push_back({f.code, std::string(label(f.severity)), f.project, f.path, f.what, f.action});
                 list.push(Json::object()
                               .set("codigo", f.code)
                               .set("gravidade", std::string(label(f.severity)))
                               .set("projeto", f.project)
                               .set("caminho", f.path)
                               .set("descricao", f.what)
                               .set("impacto", f.impact)
                               .set("acao", f.action)
                               .set("reparavel", f.repairable));
                 errors += f.severity == Severity::error;
             }
             r.json = Json::object()
                          .set("formato", std::string("studium-integridade"))
                          .set("versao_formato", 1)
                          .set("achados", std::move(list));
             if (found.empty()) {
                 r.heads.clear();
                 r.message =
                     project.empty() ? "Nada a apontar no espaço de trabalho." : "Nada a apontar em " + project + ".";
             }
             r.status = errors ? 1 : 0;
             r.findings =
                 std::any_of(found.begin(), found.end(), [](const Finding& f) { return f.severity != Severity::info; });
             if (!found.empty())
                 r.message = text::count(static_cast<long>(found.size()), "achado", "achados") + "; " +
                             text::count(static_cast<long>(errors), "erro", "erros") +
                             ". Consulte STU027 para a conferência completa.";
             return r;
         }},
        {"integridade repara",
         "",
         "",
         "Faz os reparos que não pedem decisão; sem --confirmar, só diz quais",
         {{"confirmar", "", "", "repara de fato"},
          {"prever", "", "", "só diz o que faria (o padrão)"},
          {"codigo", "", "<código>", "limita o reparo a um tipo de achado"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const bool confirm = a.has("confirmar") && !a.has("prever");
             const Repair rep = repair(c, a.has("projeto") ? c.project : std::string(), confirm, a.get("codigo"));
             Result r;
             if (rep.steps.empty()) {
                 r.message = "Nada a reparar sem uma decisão sua. O resto está em: studium integridade verifica";
                 return r;
             }
             std::string text;
             for (const std::string& s : rep.steps) text += "  " + s + "\n";
             r.text = text;
             r.changed = rep.done;
             r.message = confirm ? text::count(static_cast<long>(rep.steps.size()), "reparo feito", "reparos feitos") +
                                       "; execute integridade verifica para conferir o estado restante."
                                 : "Nada foi alterado. Com --confirmar: " +
                                       text::count(static_cast<long>(rep.steps.size()), "reparo", "reparos") + ".";
             return r;
         }},
    };
}

}  // namespace studium::integridade
