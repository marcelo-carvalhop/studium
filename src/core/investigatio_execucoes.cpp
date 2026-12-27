// The runs of an experiment after they happened: what each recorded (its manifest, INV-004), which run's results
// are the experiment's (INV-009), how runs compare (INV-007), batches of parametrized runs (INV-006), the package
// that lets someone else repeat one (INV-011) and the check of the links between the Investigatio and the other
// modules (INV-012). A run's folder is never changed after it ended; everything here reads it, or copies from it.
#include <algorithm>
#include "core/alteracao.hpp"
#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <thread>

#include <csignal>
#include <unistd.h>

#include "base/csv.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/tar.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/bibliotheca.hpp"
#include "core/investigatio_interno.hpp"
#include "core/isolamento.hpp"
#include "core/notae.hpp"
#include "core/resultados.hpp"

namespace studium::investigatio {
namespace detail {

namespace {
Json items_json(const std::vector<FileItem>& items, bool stamps) {
    Json out = Json::array();
    for (const FileItem& f : items) {
        Json j = Json::object()
                     .set("arquivo", f.path)
                     .set("tamanho", static_cast<long long>(f.size))
                     .set("sha256", f.sha256);
        if (stamps) j.set("modificado_ns", f.modified_ns);
        out.push(std::move(j));
    }
    return out;
}
std::vector<FileItem> items_from(const Json* list) {
    std::vector<FileItem> out;
    if (!list || list->kind() != Json::Kind::Array) return out;
    for (const Json& j : list->items())
        out.push_back({j.str("arquivo"), j.str("sha256"), static_cast<uintmax_t>(std::max(0LL, j.num("tamanho"))),
                       j.num("modificado_ns")});
    return out;
}
}  // namespace

Json manifest_json(const Manifest& m, const Experiment& e, const std::string& project) {
    Json parameters = Json::object();
    for (const auto& [name, value] : m.parameters) parameters.set(name, value);
    Json j =
        Json::object()
            .set("formato", "studium-execucao")
            .set("versao_formato", 1)
            .set("execucao", m.run)
            .set("experimento", e.id)
            .set("projeto", project)
            .set("situacao", m.state)
            .set("inicio", m.started)
            .set("fim", m.ended)
            .set("duracao_s", Json::number_literal(resultados::exact(m.seconds)))
            .set("perfil", m.profile)
            .set("isolamento", m.isolation)
            .set("entrada", m.entry)
            .set("semente", m.seed)
            .set("parametros", parameters)
            .set("interpretador", Json::object().set("programa", m.interpreter).set("versao", m.interpreter_version))
            .set("dependencias", items_json(m.dependencies, false))
            .set("git", Json::object().set("commit", m.commit).set("alteracoes_pendentes", m.pending_changes))
            .set("sistema", m.system)
            .set("protocolo", Json::object()
                                  .set("arquivo", e.path)
                                  .set("sha256", m.protocol_sha256)
                                  .set("preregistro", m.preregistration)
                                  .set("analise", m.analysis)
                                  .set("motivo", m.analysis_reason))
            .set("dados_externos", m.external_data)
            .set("entradas", items_json(m.inputs, true))
            .set("saidas", items_json(m.outputs, false))
            .set("resultados", Json::object().set("arquivo", m.results_file).set("versao_formato", m.results_version))
            .set("codigo_saida", m.code)
            .set("publicado", m.published)
            .set("aviso", "A semente fixa o gerador que o script usa; sozinha, não garante o mesmo resultado em outra "
                          "máquina, sistema ou versão das bibliotecas.");
    if (!m.batch.empty()) j.set("lote", m.batch);
    if (!m.error.empty()) j.set("erro", m.error);
    return j;
}

Manifest manifest_from(const Json& j) {
    Manifest m;
    m.run = j.str("execucao");
    m.state = j.str("situacao");
    m.started = j.str("inicio");
    m.ended = j.str("fim");
    if (const Json* d = j.find("duracao_s"); d && d->kind() == Json::Kind::Number) m.seconds = std::stod(d->text());
    m.profile = j.str("perfil");
    m.isolation = j.str("isolamento");
    m.entry = j.str("entrada");
    m.seed = j.str("semente");
    if (const Json* ps = j.find("parametros"); ps && ps->is_object())
        for (const auto& [name, value] : ps->members()) m.parameters.emplace_back(name, value.text());
    if (const Json* i = j.find("interpretador"); i && i->is_object()) {
        m.interpreter = i->str("programa");
        m.interpreter_version = i->str("versao");
    }
    m.dependencies = items_from(j.find("dependencias"));
    if (const Json* g = j.find("git"); g && g->is_object()) {
        m.commit = g->str("commit");
        m.pending_changes = g->flag("alteracoes_pendentes");
    }
    m.system = j.str("sistema");
    if (const Json* p = j.find("protocolo"); p && p->is_object()) {
        m.protocol_sha256 = p->str("sha256");
        m.preregistration = p->str("preregistro");
        m.analysis = p->str("analise");
        m.analysis_reason = p->str("motivo");
    }
    m.external_data = j.str("dados_externos");
    m.inputs = items_from(j.find("entradas"));
    m.outputs = items_from(j.find("saidas"));
    if (const Json* r = j.find("resultados"); r && r->is_object()) {
        m.results_file = r->str("arquivo");
        m.results_version = static_cast<int>(r->num("versao_formato"));
    }
    m.code = j.num("codigo_saida");
    m.published = j.flag("publicado");
    m.batch = j.str("lote");
    m.error = j.str("erro");
    return m;
}

}  // namespace detail

using namespace detail;

std::optional<Manifest> manifest(const Workspace& w, const std::string& p, const Experiment& e,
                                 const std::string& run) {
    if (!valid_id(run, "run")) return std::nullopt;
    const files::Loaded l = files::load(safe(w, p, e.folder + "/execucoes/" + run + "/manifesto.json"), 4u << 20);
    if (l.missing()) return std::nullopt;
    if (!l.ok()) throw Error("Manifesto de " + run + " ilegível: " + l.reason() + ".");
    try {
        const Json j = Json::parse_strict(l.bytes);
        if (j.str("formato") != "studium-execucao") throw Error("não é um manifesto de execução");
        if (j.num("versao_formato", 0) > 1) throw Error("é de um Studium mais novo");
        return manifest_from(j);
    } catch (const Error& x) {
        throw Error("Manifesto de " + run + ": " + x.what() + ".");
    }
}

std::vector<Manifest> run_manifests(const Workspace& w, const std::string& p, const Experiment& e) {
    std::vector<Manifest> out;
    const std::string folder = safe(w, p, e.folder + "/execucoes");
    if (!files::is_directory(folder) || files::is_link(folder)) return out;
    std::vector<std::string> names;
    for (const files::Entry& f : files::list(folder))
        if (f.directory && !f.link && valid_id(f.name, "run")) names.push_back(f.name);
    std::sort(names.begin(), names.end(), [](auto& a, auto& b) { return id_number(a, "run") < id_number(b, "run"); });
    for (const std::string& n : names) {
        std::optional<Manifest> m;
        try {
            m = manifest(w, p, e, n);
        } catch (const Error& x) {
            Manifest broken;
            broken.run = n;
            broken.state = "ilegível";
            broken.error = x.what();
            m = broken;
        }
        if (!m) {  // a run of an older version: only its state is known
            Manifest older;
            older.run = n;
            const files::Loaded l = files::load(files::join(folder, n + "/estado.json"), 65536);
            if (l.ok()) try {
                    const Json j = Json::parse_strict(l.bytes);
                    older.state = j.str("estado");
                    older.started = j.str("inicio");
                    older.ended = j.str("fim");
                    older.profile = j.str("perfil");
                } catch (const Error&) {}
            older.error = "sem manifesto (anterior à versão 0.17.0)";
            m = older;
        }
        out.push_back(std::move(*m));
    }
    return out;
}

Currency currency(const Workspace& w, const std::string& p, const Experiment& e) {
    Currency out;
    out.active = e.active;
    if (e.active.empty()) return out;
    std::optional<Manifest> m;
    try {
        m = manifest(w, p, e, e.active);
    } catch (const Error& x) {
        out.changed.push_back(x.what());
        return out;
    }
    if (!m) {
        out.changed.push_back("a execução " + e.active + " não tem manifesto");
        return out;
    }
    const std::string folder = safe(w, p, e.folder);
    std::vector<std::string> now;
    try {
        collect_inputs(folder, "", now);
    } catch (const Error& x) {
        out.changed.push_back(x.what());
        return out;
    }
    std::set<std::string> seen;
    for (const FileItem& f : m->inputs) {
        seen.insert(f.path);
        const std::optional<files::Entry> st = files::stat(files::safe(folder, f.path));
        if (!st || !st->regular) {
            out.changed.push_back(f.path + " saiu da pasta");
            continue;
        }
        if (st->size == f.size && st->modified_ns == f.modified_ns) continue;  // the same file, as copied
        const files::Loaded l = files::load_beneath(folder, f.path, 64u << 20);
        if (!l.ok() || sha256(l.bytes) != f.sha256) out.changed.push_back(f.path + " mudou");
    }
    for (const std::string& rel : now)
        if (!seen.count(rel)) out.changed.push_back(rel + " entrou depois");
    // The canonical results are copies of the active run's; one that differs was edited outside a run.
    for (const FileItem& f : m->outputs) {
        const files::Loaded l = files::load(files::safe(folder, f.path), 64u << 20);
        if (l.missing())
            out.changed.push_back(f.path + " falta entre os resultados");
        else if (!l.ok() || l.bytes.size() != f.size || sha256(l.bytes) != f.sha256)
            out.changed.push_back(f.path + " foi alterado fora de uma execução");
    }
    return out;
}

namespace {

Result batch_worker(Context& c, const Arguments& a);

std::string without(std::string s, std::string_view chars) {
    s.erase(std::remove_if(s.begin(), s.end(), [&](char ch) { return chars.find(ch) != std::string_view::npos; }),
            s.end());
    return s;
}
long whole_number(std::string_view written, std::string_view what) {
    const std::string t = text::trim(written);
    if (t.empty() || t.size() > 6 || t.find_first_not_of("0123456789") != std::string::npos)
        throw UsageError(std::string(what) + ": um número inteiro.");
    return std::stol(t);
}

std::string seconds_text(double s) {
    if (s < 1) return "<1 s";
    if (s < 120) return std::to_string(static_cast<long>(s + 0.5)) + " s";
    if (s < 7200) return std::to_string(static_cast<long>(s / 60 + 0.5)) + " min";
    return resultados::shown(s / 3600, 2) + " h";
}
std::string parameters_text(const Manifest& m) {
    std::vector<std::string> parts;
    for (const auto& [n, v] : m.parameters) parts.push_back(n + "=" + v);
    return text::join(parts, ", ");
}
const FileItem* find_item(const std::vector<FileItem>& items, const std::string& path) {
    for (const FileItem& f : items)
        if (f.path == path) return &f;
    return nullptr;
}

// The results a run left in its own folder, checked as when it ran.
resultados::Results run_results(const Workspace& w, const std::string& p, const Experiment& e, const std::string& run) {
    try {
        return resultados::read(safe(w, p, e.folder + "/execucoes/" + run));
    } catch (const Error&) {
        return {};
    }
}

// The outputs in the run's folder, as the manifest recorded them; what differs is said.
std::vector<std::string> run_folder_problems(const Workspace& w, const std::string& p, const Experiment& e,
                                             const Manifest& m) {
    std::vector<std::string> out;
    const std::string folder = safe(w, p, e.folder + "/execucoes/" + m.run);
    for (const FileItem& f : m.outputs) {
        const files::Loaded l = files::load_beneath(folder, f.path, 64u << 20);
        if (!l.ok())
            out.push_back(f.path + (l.missing() ? " falta" : " ilegível"));
        else if (sha256(l.bytes) != f.sha256)
            out.push_back(f.path + " mudou depois da execução");
    }
    return out;
}

Result list_runs(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    Result r;
    r.heads = {"Execução", "Situação", "Início", "Duração", "Parâmetros", "Semente", "Análise", "Resultado"};
    r.json = Json::array();
    for (const Manifest& m : run_manifests(c.workspace, p, e)) {
        std::string first;
        const resultados::Results res = run_results(c.workspace, p, e, m.run);
        if (!res.metrics.empty() && res.metrics.front().mean)
            first = res.metrics.front().name + " " + resultados::shown(*res.metrics.front().mean) +
                    (res.metrics.front().unit.empty() ? "" : " " + res.metrics.front().unit);
        const std::string state = m.run == e.active ? m.state + ", ativa" : m.state;
        r.rows.push_back({m.run, state, m.started.substr(0, 16), m.ended.empty() ? "" : seconds_text(m.seconds),
                          parameters_text(m), m.seed, m.analysis, first});
        Json j = Json::object()
                     .set("execucao", m.run)
                     .set("situacao", m.state)
                     .set("ativa", m.run == e.active)
                     .set("inicio", m.started)
                     .set("fim", m.ended)
                     .set("semente", m.seed)
                     .set("analise", m.analysis)
                     .set("lote", m.batch);
        Json params = Json::object();
        for (const auto& [n, v] : m.parameters) params.set(n, v);
        j.set("parametros", params);
        if (!m.error.empty()) j.set("erro", m.error);
        r.json.push(std::move(j));
    }
    const Currency cur = currency(c.workspace, p, e);
    r.message =
        r.rows.empty() ? e.id + " ainda não foi executado."
        : cur.active.empty()
            ? "Nenhuma execução tem os resultados do experimento: investigatio execucao ativa " + e.id + " <execução>"
        : cur.stale() ? "Resultados de " + cur.active + ", desatualizados: " + text::join(cur.changed, "; ") + "."
                      : "Resultados de " + cur.active + ".";
    return r;
}

Result show_run(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    const std::string run = text::fold(a.word(1));
    const std::optional<Manifest> m = manifest(c.workspace, p, e, run);
    if (!m) throw Error(run + " não tem manifesto: só as execuções da versão 0.17.0 em diante o têm.");
    Result r;
    r.heads = {"Campo", "Valor"};
    const auto row = [&](std::string k, std::string v) {
        if (!v.empty()) r.rows.push_back({std::move(k), std::move(v)});
    };
    row("Situação", m->state + (m->run == e.active ? ", ativa" : m->published ? ", foi ativa" : ""));
    row("Início", m->started);
    row("Fim", m->ended);
    row("Duração", seconds_text(m->seconds));
    row("Perfil", m->profile + (m->isolation.empty() ? "" : " (" + m->isolation + ")"));
    row("Parâmetros", parameters_text(*m));
    row("Semente", m->seed);
    row("Interpretador", m->interpreter + (m->interpreter_version.empty() ? "" : ", " + m->interpreter_version));
    std::vector<std::string> deps;
    for (const FileItem& f : m->dependencies) deps.push_back(f.path);
    row("Dependências", deps.empty() ? "não declaradas" : text::join(deps, ", "));
    row("Git", m->commit.empty()
                   ? "sem histórico"
                   : m->commit.substr(0, 12) + (m->pending_changes ? ", com alterações não registradas" : ""));
    row("Sistema", m->system);
    row("Protocolo",
        m->protocol_sha256.substr(0, 16) + (m->preregistration.empty() ? "" : ", pré-registro " + m->preregistration));
    row("Análise", m->analysis + (m->analysis_reason.empty() ? "" : " (" + m->analysis_reason + ")"));
    row("Dados externos", m->external_data);
    row("Entradas", text::count(m->inputs.size(), "arquivo", "arquivos"));
    row("Saídas", text::count(m->outputs.size(), "arquivo", "arquivos"));
    row("Código de saída", std::to_string(m->code));
    row("Erro", m->error);
    row("Lote", m->batch);
    for (const std::string& problem : run_folder_problems(c.workspace, p, e, *m)) row("Conferência", problem);
    const files::Loaded raw =
        files::load(safe(c.workspace, p, e.folder + "/execucoes/" + run + "/manifesto.json"), 4u << 20);
    r.json = raw.ok() ? Json::parse_strict(raw.bytes) : Json::object();
    return r;
}

// Side by side: what each run had and what it found. Metrics with different units are compared only by name.
Result compare_runs(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    if (a.words.size() < 3)
        throw UsageError("Uso: investigatio execucao compara <experimento> <execução> <execução>...");
    std::vector<Manifest> ms;
    std::vector<resultados::Results> rs;
    std::vector<std::string> unreadable;  // said in the message: its metrics are not "ausente", they are unknown
    for (size_t i = 1; i < a.words.size() && i <= 6; ++i) {
        const std::string run = text::fold(a.words[i]);
        const std::optional<Manifest> m = manifest(c.workspace, p, e, run);
        if (!m) throw Error(run + " não tem manifesto: só as execuções da versão 0.17.0 em diante se comparam.");
        ms.push_back(*m);
        try {
            rs.push_back(resultados::read(safe(c.workspace, p, e.folder + "/execucoes/" + run)));
        } catch (const Error& err) {
            rs.emplace_back();
            unreadable.push_back(err.what());
        }
    }
    csv::Rows table;
    std::vector<std::string> head = {"Item"};
    for (const Manifest& m : ms) head.push_back(m.run);
    head.push_back("Compara");
    table.push_back(head);
    const auto line = [&](const std::string& item, const std::function<std::string(size_t)>& value) {
        std::vector<std::string> row = {item};
        std::set<std::string> distinct;
        for (size_t i = 0; i < ms.size(); ++i) {
            row.push_back(value(i));
            distinct.insert(row.back());
        }
        row.push_back(distinct.size() == 1 ? "igual" : "difere");
        table.push_back(std::move(row));
    };
    line("Situação", [&](size_t i) { return ms[i].state; });
    line("Parâmetros", [&](size_t i) { return parameters_text(ms[i]); });
    line("Semente", [&](size_t i) { return ms[i].seed; });
    line("Interpretador", [&](size_t i) { return ms[i].interpreter_version; });
    line("Protocolo", [&](size_t i) { return ms[i].protocol_sha256.substr(0, 12); });
    line("Pré-registro", [&](size_t i) { return ms[i].preregistration; });
    line("Análise", [&](size_t i) { return ms[i].analysis; });
    line("Commit", [&](size_t i) { return ms[i].commit.substr(0, 12) + (ms[i].pending_changes ? "+" : ""); });
    line("Sistema", [&](size_t i) { return ms[i].system; });
    std::set<std::string> inputs;
    for (const Manifest& m : ms)
        for (const FileItem& f : m.inputs) inputs.insert(f.path);
    for (const std::string& path : inputs)
        line("Entrada " + path, [&](size_t i) {
            const FileItem* f = find_item(ms[i].inputs, path);
            return f ? f->sha256.substr(0, 12) : std::string("ausente");
        });
    std::set<std::string> deps;
    for (const Manifest& m : ms)
        for (const FileItem& f : m.dependencies) deps.insert(f.path);
    for (const std::string& path : deps)
        line("Dependências " + path, [&](size_t i) {
            const FileItem* f = find_item(ms[i].dependencies, path);
            return f ? f->sha256.substr(0, 12) : std::string("ausente");
        });
    // The metrics, by name (INV-007). Each value goes with its unit; what a run does not have is said, never filled in:
    // "ausente" (the run has no such metric), "indefinido" (it has the metric, not this value). Different units or
    // tests are not comparable, and a different n is said beside "difere".
    std::vector<std::string> names;
    for (const resultados::Results& r : rs)
        for (const resultados::Metric& m : r.metrics)
            if (std::find(names.begin(), names.end(), m.name) == names.end()) names.push_back(m.name);
    for (const std::string& name : names) {
        std::set<std::string> units, methods;
        std::set<long long> samples;
        std::vector<const resultados::Metric*> found(rs.size(), nullptr);
        for (size_t i = 0; i < rs.size(); ++i)
            for (const resultados::Metric& m : rs[i].metrics)
                if (m.name == name) {
                    found[i] = &m;
                    units.insert(m.unit);
                    if (m.n) samples.insert(*m.n);
                    if (m.pvalue && !m.p_without_method) methods.insert(m.method);
                }
        // One row: the values, then what can be said of them side by side.
        const auto row_of = [&](const std::string& label,
                                const std::function<std::optional<std::string>(const resultados::Metric&)>& value,
                                const std::string& incomparable) {
            std::vector<std::string> row = {name + ", " + label};
            std::set<std::string> distinct;
            bool any = false, gap = false;
            for (const auto* m : found) {
                const std::optional<std::string> v = m ? value(*m) : std::nullopt;
                any = any || v;
                gap = gap || !v;
                row.push_back(!m ? "ausente" : v ? *v : "indefinido");
                distinct.insert(row.back());
            }
            if (!any) return;
            row.push_back(!incomparable.empty()                ? "não comparável: " + incomparable
                          : gap                                ? "incompleto"
                          : distinct.size() == 1               ? "igual"
                          : samples.size() > 1 && label != "n" ? "difere, com n diferente"
                                                               : "difere");
            table.push_back(std::move(row));
        };
        const std::string unit_clash = units.size() > 1 ? "unidades diferentes" : "";
        row_of(
            "n",
            [](const resultados::Metric& m) -> std::optional<std::string> {
                return m.n ? std::optional(std::to_string(*m.n)) : std::nullopt;
            },
            "");
        for (const auto& [label, field] :
             std::vector<std::pair<std::string, std::optional<double> resultados::Metric::*>>{
                 {"média", &resultados::Metric::mean},
                 {"desvio padrão", &resultados::Metric::deviation},
                 {"mediana", &resultados::Metric::median},
                 {"IQR", &resultados::Metric::iqr}})
            row_of(
                label,
                [field = field](const resultados::Metric& m) -> std::optional<std::string> {
                    if (!(m.*field)) return std::nullopt;
                    return resultados::shown(*(m.*field)) + (m.unit.empty() ? "" : " " + m.unit);
                },
                unit_clash);
        // A p-value only with the test that produced it (INV-008); tests that differ are not compared.
        row_of(
            "p",
            [](const resultados::Metric& m) -> std::optional<std::string> {
                if (!m.pvalue || m.p_without_method) return std::nullopt;
                return resultados::shown(*m.pvalue) + " (" + m.method + ")";
            },
            methods.size() > 1 ? "testes diferentes" : "");
        row_of(
            "distribuição",
            [](const resultados::Metric& m) -> std::optional<std::string> {
                if (!m.distribution_count) return std::nullopt;
                const std::string u = m.unit.empty() ? "" : " " + m.unit;
                return text::count(static_cast<long>(m.distribution_count), "valor", "valores") + ", de " +
                       resultados::shown(m.distribution_min) + u + " a " + resultados::shown(m.distribution_max) + u;
            },
            unit_clash);
    }
    Result r;
    const std::string format = text::fold(a.get("formato", "tabela"));
    if (format == "csv" || format == "org") {
        std::vector<std::string> runs;
        for (const Manifest& m : ms) runs.push_back(m.run);
        const std::string rel =
            "Investigatio/Exportacoes/" + text::fold(e.id) + "-" + text::join(runs, "-") + "." + format;
        const std::string target = safe(c.workspace, p, rel);
        if (files::exists(target) && !a.has("confirmar"))
            throw Error(rel + " já existe; para escrever por cima: --confirmar");
        files::make_directories(files::parent(target));
        files::write_atomic(target, format == "csv" ? csv::write(table).text : csv::org(table));
        record_change(c, "Investigatio: comparação de " + text::join(runs, ", ") + " de " + e.id, {rel});
        r.changed = true;
        r.message = "Comparação gravada em " + rel + ".";
        for (const std::string& why : unreadable) r.message += " Resultados ilegíveis: " + why;
        return r;
    }
    if (format != "tabela") throw UsageError("Formato: tabela, csv ou org.");
    r.heads = table.front();
    r.rows.assign(table.begin() + 1, table.end());
    r.message = "A comparação mostra o que cada execução registrou; não conclui sobre as hipóteses.";
    for (const std::string& why : unreadable) r.message += " Resultados ilegíveis: " + why;
    return r;
}

// The results of one run become the experiment's: its outputs, verified against its manifest, replace the
// canonical ones together with the pointer in the protocol, in one transaction.
Result activate(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    const std::string run = text::fold(a.word(1));
    if (running(c.workspace, p, e)) throw Error("Há uma execução em andamento em " + e.id + ".");
    const std::optional<Manifest> m = manifest(c.workspace, p, e, run);
    if (!m) throw Error(run + " não tem manifesto: só as execuções da versão 0.17.0 em diante se ativam.");
    if (m->state != "executado")
        throw Error(run + " terminou como " + m->state + ": só uma execução bem-sucedida se ativa.");
    if (const auto problems = run_folder_problems(c.workspace, p, e, *m); !problems.empty())
        throw Error("A pasta de " + run + " não confere com o manifesto: " + text::join(problems, "; ") + ".");
    const std::string folder = safe(c.workspace, p, e.folder);
    std::vector<std::string> leaving;
    for (const files::Entry& f : files::list(folder))
        if (f.regular && output_name(f.name) && !find_item(m->outputs, f.name)) leaving.push_back(f.name);
    std::vector<std::string> coming;
    for (const FileItem& f : m->outputs) coming.push_back(f.path);
    if (!a.has("confirmar")) {
        Result r;
        r.message =
            "Ativar " + run + " em " + e.id + (e.active.empty() ? "" : " (no lugar de " + e.active + ")") +
            ": entram " + (coming.empty() ? std::string("nenhum arquivo") : text::join(coming, ", ")) +
            (leaving.empty() ? ""
                             : "; saem " + text::join(leaving, ", ") + ", que continuam nas pastas das execuções") +
            ". Repita com --confirmar.";
        return r;
    }
    // What leaves and is not a copy of some run's output is kept apart first, verified.
    std::vector<std::pair<std::string, std::string>> retired;  // place, sha256 of what was kept
    std::vector<std::string> versions = {e.path};
    const std::vector<Manifest> all = run_manifests(c.workspace, p, e);
    const std::string stamp = without(iso_now().substr(0, 19), ":-");
    for (const std::string& name : leaving) {
        const std::string place = files::join(folder, name);
        const files::Loaded l = files::load(place, 64u << 20);
        if (!l.ok()) throw Error(name + " não pôde ser lido: " + l.reason() + ". Nada foi alterado.");
        const std::string sha = sha256(l.bytes);
        bool known = false;
        for (const Manifest& other : all)
            for (const FileItem& f : other.outputs) known = known || (f.path == name && f.sha256 == sha);
        if (!known) {
            const std::string kept = e.folder + "/anteriores/" + stamp + "/" + name;
            files::make_directories(files::parent(safe(c.workspace, p, kept)));
            files::copy_verified(place, safe(c.workspace, p, kept));
            versions.push_back(kept);
        }
        retired.emplace_back(place, sha);
        versions.push_back(e.folder + "/" + name);
    }
    const std::string full = safe(c.workspace, p, e.path);
    const files::Loaded protocol = files::load_for_change(full);
    std::string raw = set_header(protocol.bytes, "EXECUCAO_ATIVA", run);
    const std::string entry = "** Resultados de " + run + " ativados · " + iso_now() + "\n";
    if (const auto summary = raw.find("\n* Resumo dos resultados"); summary == std::string::npos)
        append(raw, entry);
    else
        raw.insert(summary, "\n" + entry);
    Transaction tx("Investigatio: " + run + " ativada em " + e.id, p);
    tx.write(full, raw, protocol);
    const std::string from = safe(c.workspace, p, e.folder + "/execucoes/" + run);
    for (const FileItem& f : m->outputs) {
        const files::Loaded l = files::load_beneath(from, f.path, 64u << 20);
        if (!l.ok() || sha256(l.bytes) != f.sha256)
            throw Error(f.path + " mudou durante a ativação. Nada foi alterado.");
        const std::string to = files::join(folder, f.path);
        tx.write(to, l.bytes, files::load_for_change(to, 64u << 20));
        versions.push_back(e.folder + "/" + f.path);
    }
    tx.commit();
    for (const auto& [place, sha] : retired) {
        const files::Loaded now = files::load(place, 64u << 20);
        if (now.ok() && sha256(now.bytes) == sha) files::remove_file(place);
    }
    record_change(c, "Investigatio: resultados de " + run + " ativados em " + e.id, versions);
    return changed("Os resultados de " + e.id + " agora são os de " + run + ".");
}

// --- Batches (INV-006) ---

struct Item {
    std::vector<std::pair<std::string, std::string>> parameters;
    std::string seed;
};

std::vector<std::string> list_values(std::string_view written) {
    std::vector<std::string> out;
    for (const std::string& v : text::split(written, ','))
        if (const std::string t = text::trim(v); !t.empty()) out.push_back(t);
    return out;
}

// The runs a batch asks for: every combination of the values (all declared ones, or those of --grade), minus what
// the protocol excludes, once for each seed.
std::vector<Item> plan(const Experiment& e, const std::string& protocol, const Arguments& a,
                       std::vector<std::string>* notes) {
    const Design d = design_of(protocol);
    if (!d.problems.empty()) throw Error("Variáveis do protocolo: " + d.problems.front());
    std::map<std::string, std::vector<std::string>> chosen;
    for (const auto& [name, values] : parse_assignments(without(a.get("grade"), " "))) {
        const auto v = std::find_if(d.variables.begin(), d.variables.end(),
                                    [&](const Variable& x) { return x.name == name && x.parameter(); });
        if (v == d.variables.end()) throw Error("Parâmetro não declarado no protocolo: " + name + ".");
        for (const std::string& x : list_values(values))
            if (std::find(v->values.begin(), v->values.end(), x) == v->values.end())
                throw Error(name + "=" + x + " não está entre os valores do protocolo (" + text::join(v->values, "; ") +
                            ").");
        chosen[name] = list_values(values);
    }
    std::vector<std::vector<std::pair<std::string, std::string>>> combos = {{}};
    for (const Variable& v : d.variables) {
        if (!v.parameter()) continue;
        const std::vector<std::string>& values = chosen.count(v.name) ? chosen[v.name] : v.values;
        std::vector<std::vector<std::pair<std::string, std::string>>> next;
        for (const auto& combo : combos)
            for (const std::string& value : values) {
                auto extended = combo;
                extended.emplace_back(v.name, value);
                next.push_back(std::move(extended));
                if (next.size() > 1000)
                    throw Error("A grade passa de 1000 combinações; escolha menos valores com --grade.");
            }
        combos = std::move(next);
    }
    std::vector<std::string> seeds = list_values(a.get("sementes"));
    const long repetitions = a.has("repeticoes") ? whole_number(a.get("repeticoes"), "Repetições") : 0;
    if (a.has("repeticoes") && (repetitions < 1 || repetitions > 100)) throw UsageError("Repetições: de 1 a 100.");
    if (!seeds.empty() && repetitions && static_cast<long>(seeds.size()) != repetitions)
        throw UsageError("Dê --sementes ou --repeticoes, ou o mesmo número nos dois.");
    if (seeds.empty()) {
        // Without seeds given, each repetition takes the protocol's seed plus its number, minus one.
        const long base = whole_number(e.seed.empty() ? "42" : e.seed, "Semente");
        for (long i = 0; i < std::max(1L, repetitions); ++i) seeds.push_back(std::to_string(base + i));
    }
    for (const std::string& s : seeds)
        if (s.empty() || s.size() > 9 || s.find_first_not_of("0123456789") != std::string::npos)
            throw UsageError("Semente: um inteiro de até 9 dígitos, não " + s + ".");
    std::vector<Item> out;
    int excluded = 0;
    for (const auto& combo : combos) {
        std::vector<std::string> given;
        for (const auto& [n, v] : combo) given.push_back(n + "=" + v);
        try {
            const auto checked = parameters_for(d, text::join(given, ";"));
            for (const std::string& s : seeds) out.push_back({checked, s});
        } catch (const Error&) {
            ++excluded;
        }
        if (out.size() > 1000) throw Error("O lote passa de 1000 execuções; reduza a grade ou as repetições.");
    }
    if (notes && excluded)
        notes->push_back(text::count(excluded, "combinação excluída", "combinações excluídas") +
                         " pelo protocolo (#+EXCLUI).");
    if (out.empty()) throw Error("Nenhuma execução a fazer: todas as combinações estão excluídas.");
    return out;
}

std::string batch_rel(const Experiment& e, const std::string& id) { return e.folder + "/lotes/" + id + ".json"; }

Json load_batch(const Workspace& w, const std::string& p, const Experiment& e, const std::string& id,
                files::Loaded* raw = nullptr) {
    if (!valid_id(id, "lote")) throw UsageError("Lote: lote01, lote02...");
    const files::Loaded l = files::load_for_change(safe(w, p, batch_rel(e, id)), 8u << 20);
    if (raw) *raw = l;
    if (l.missing()) throw Error("Lote não encontrado: " + id + ".");
    Json j = Json::parse_strict(l.bytes);
    if (j.str("formato") != "studium-lote") throw Error(batch_rel(e, id) + " não é um lote.");
    if (j.num("versao_formato", 0) > 1) throw Error(batch_rel(e, id) + " é de um Studium mais novo.");
    return j;
}
void save_batch(const Workspace& w, const std::string& p, const Experiment& e, const std::string& id, const Json& j,
                const files::Loaded& before) {
    files::replace(safe(w, p, batch_rel(e, id)), j.dump() + "\n", before);
}
bool runner_alive(const Json& j) {
    const long long pid = j.num("processo");
    return pid > 0 && ::kill(static_cast<pid_t>(pid), 0) == 0;
}

// A batch bigger than this starts only with --confirmar: the preview said how many and how much space.
constexpr size_t kBatchWithoutConfirmation = 50;

// What each run of a batch copies and writes, before anything runs: the inputs as they are now, and what the last
// run with a manifest wrote, as the estimate of a run's outputs.
std::string batch_space(const Workspace& w, const std::string& p, const Experiment& e, size_t runs) {
    const std::string src = safe(w, p, e.folder);
    std::vector<std::string> inputs;
    collect_inputs(src, "", inputs);
    std::sort(inputs.begin(), inputs.end());
    std::uintmax_t in = 0, out = 0;
    for (const std::string& rel : inputs)
        if (const auto st = files::stat(files::safe(src, rel))) in += st->size;
    const std::vector<Manifest> before = run_manifests(w, p, e);
    if (!before.empty())
        for (const FileItem& f : before.back().outputs) out += f.size;
    std::string said = "Entradas: " + (inputs.empty() ? std::string("nenhuma") : text::join(inputs, ", ")) + " (" +
                       text::size(in) + " por execução).";
    said += before.empty() ? " Espaço estimado: " + text::size(in * runs) +
                                 " para as entradas; as saídas, sem execução "
                                 "anterior para estimar."
                           : " Espaço estimado: " + text::size((in + out) * runs) +
                                 ", pelas entradas e pelas saídas de " + before.back().run + ".";
    return said;
}

Result batch_preview(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    std::vector<std::string> notes;
    const std::vector<Item> items = plan(e, read(safe(c.workspace, p, e.path)), a, &notes);
    Result r;
    r.heads = {"Item", "Parâmetros", "Semente"};
    int n = 0;
    for (const Item& it : items) {
        std::vector<std::string> parts;
        for (const auto& [k, v] : it.parameters) parts.push_back(k + "=" + v);
        r.rows.push_back({std::to_string(++n), text::join(parts, ", "), it.seed});
    }
    r.message = text::count(items.size(), "execução", "execuções") +
                (notes.empty() ? "." : "; " + text::join(notes, " ")) + " " +
                batch_space(c.workspace, p, e, items.size()) + " Para começar: investigatio lote inicia " + e.id +
                " com as mesmas opções" + (items.size() > kBatchWithoutConfirmation ? " e --confirmar." : ".");
    return r;
}

Result batch_start(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    if (e.retired) throw Error("Experimento retirado.");
    if (!kind_has_code(kind_key(e.kind)))
        throw Error(e.id + " é um " + kind_label(kind_key(e.kind)) + ": não há código a executar.");
    std::vector<std::string> notes;
    const std::vector<Item> items = plan(e, read(safe(c.workspace, p, e.path)), a, &notes);
    if (items.size() > kBatchWithoutConfirmation && !a.has("confirmar"))
        throw Error("O lote tem " + text::count(items.size(), "execução", "execuções") +
                    ": veja antes investigatio lote "
                    "prever " +
                    e.id + " com as mesmas opções, e repita com --confirmar.");
    const bool local = a.has("local");
    if (local && received(c.workspace, p) && !a.has("confirmar"))
        throw Error("Este projeto veio de uma cópia: sem isolamento, o código dele roda com as suas permissões. "
                    "Para rodar o lote assim mesmo: --local --confirmar");
    if (!local)
        if (const std::string why = isolamento::missing(); !why.empty())
            throw Error("A execução isolada não é possível: " + why + ". Nada foi executado.");
    const std::string folder = safe(c.workspace, p, e.folder + "/lotes");
    files::make_directories(folder);
    int n = 1;
    for (const files::Entry& f : files::list(folder))
        if (f.regular && files::extension(f.name) == ".json")
            n = std::max(n, id_number(files::stem(f.name), "lote") + 1);
    const std::string id = numbered("lote", n);
    Json list = Json::array();
    int k = 0;
    for (const Item& it : items) {
        Json params = Json::object();
        for (const auto& [name, v] : it.parameters) params.set(name, v);
        list.push(
            Json::object().set("n", ++k).set("parametros", params).set("semente", it.seed).set("estado", "pendente"));
    }
    const Json batch = Json::object()
                           .set("formato", "studium-lote")
                           .set("versao_formato", 1)
                           .set("id", id)
                           .set("experimento", e.id)
                           .set("criado", iso_now())
                           .set("perfil", local ? "local" : "isolado")
                           .set("para_na_falha", a.has("para-na-falha"))
                           .set("estado", "em curso")
                           .set("itens", list);
    files::write_new(safe(c.workspace, p, batch_rel(e, id)), batch.dump() + "\n");
    record_change(c, "Investigatio: lote " + id + " de " + e.id, {batch_rel(e, id)});
    if (a.has("aguardar")) return batch_worker(c, Arguments{{e.id}, {{"lote", id}}});
    std::string executable;
    char self[4096];
    if (const ssize_t len = ::readlink("/proc/self/exe", self, sizeof self); len > 0 && len < ssize_t(sizeof self))
        executable.assign(self, static_cast<size_t>(len));
    if (executable.empty()) executable = process::which("studium");
    if (executable.empty()) throw Error("Executável do Studium indisponível.");
    process::background(
        {executable, "--root", c.workspace.root(), "-p", p, "investigatio", "lote", "worker", e.id, "--lote", id});
    return changed("Lote " + id + " iniciado: " + text::count(items.size(), "execução", "execuções") +
                   ", uma de cada vez" + (notes.empty() ? "." : "; " + text::join(notes, " ")) +
                   " investigatio lote situacao " + e.id + " " + id + " acompanha.");
}

// Runs the pending items of a batch, one at a time, each through the same worker as any run. A failure stays
// with its item; a pause or a cancellation is seen between items; an item whose run was cut is done again, never
// one that ended.
Result batch_worker(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e0 = get(c.workspace, p, a.word(0));
    const std::string id = a.get("lote");
    {
        files::Loaded raw;
        Json j = load_batch(c.workspace, p, e0, id, &raw);
        if (runner_alive(j) && j.num("processo") != ::getpid()) throw Error("O lote " + id + " já está em andamento.");
        j.set("processo", static_cast<long long>(::getpid()));
        save_batch(c.workspace, p, e0, id, j, raw);
    }
    int done = 0, failed = 0;
    for (;;) {
        files::Loaded raw;
        Json j = load_batch(c.workspace, p, e0, id, &raw);
        if (j.str("estado") != "em curso") break;
        Json items = *j.find("itens");
        int next = -1;
        for (size_t i = 0; i < items.items().size(); ++i) {
            const std::string st = items.items()[i].str("estado");
            if (st == "pendente" || st == "em execução" || st == "interrompido") {
                next = static_cast<int>(i);
                break;
            }
        }
        if (next < 0) {
            j.set("estado", "concluído").set("fim", iso_now()).erase("processo");
            save_batch(c.workspace, p, e0, id, j, raw);
            break;
        }
        const Experiment e = get(c.workspace, p, e0.id);
        if (running(c.workspace, p, e)) {  // someone else's run: the batch waits for it
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }
        // Reserve the run as investigatio experimento roda does.
        const std::string dir = safe(c.workspace, p, e.folder + "/execucoes");
        files::make_directories(dir);
        int n = 1;
        for (const files::Entry& f : files::list(dir))
            if (f.directory) n = std::max(n, id_number(f.name, "run") + 1);
        const std::string token = numbered("run", n);
        files::write_new(safe(c.workspace, p, lock_path(e)), token + "\n");
        set_protocol(c.workspace, p, e, "SITUACAO", "em execução");
        Json item = items.items()[static_cast<size_t>(next)];
        item.set("estado", "em execução").set("execucao", token);
        std::vector<Json> updated = items.items();
        updated[static_cast<size_t>(next)] = item;
        Json list = Json::array();
        for (Json& x : updated) list.push(std::move(x));
        j.set("itens", list);
        save_batch(c.workspace, p, e, id, j, raw);
        std::vector<std::string> given;
        if (const Json* ps = item.find("parametros"); ps && ps->is_object())
            for (const auto& [name, v] : ps->members()) given.push_back(name + "=" + v.text());
        Arguments w{{e.id},
                    {{"token", token},
                     {"parametros", text::join(given, ";")},
                     {"semente", item.str("semente")},
                     {"sem-publicar", "sim"},
                     {"lote", id}}};
        if (j.str("perfil") == "local") w.options["local"] = "sim";
        try {
            worker_run(c, w);
        } catch (const Error&) {}
        // How the item ended is how its run ended, as the run recorded it.
        std::string how = "falhou";
        const files::Loaded st = files::load(safe(c.workspace, p, state_path(e, token)), 65536);
        if (st.ok()) try {
                const std::string ended = Json::parse_strict(st.bytes).str("estado");
                if (ended == "executado" || ended == "cancelado" || ended == "interrompido") how = ended;
            } catch (const Error&) {}
        (how == "executado" ? done : failed)++;
        files::Loaded after_raw;
        Json after = load_batch(c.workspace, p, e, id, &after_raw);
        std::vector<Json> now = after.find("itens")->items();
        now[static_cast<size_t>(next)].set("estado", how);
        Json rebuilt = Json::array();
        for (Json& x : now) rebuilt.push(std::move(x));
        after.set("itens", rebuilt);
        if (how == "falhou" && after.flag("para_na_falha")) after.set("estado", "pausado");
        if (how == "cancelado") after.set("estado", "cancelado");
        save_batch(c.workspace, p, e, id, after, after_raw);
        if (how == "cancelado") break;
    }
    try {
        files::Loaded raw;
        Json j = load_batch(c.workspace, p, e0, id, &raw);
        if (j.num("processo") == ::getpid()) {
            j.erase("processo");
            save_batch(c.workspace, p, e0, id, j, raw);
        }
        record_change(c, "Investigatio: lote " + id + " de " + e0.id, {batch_rel(e0, id)});
    } catch (const Error&) {}
    Result r = changed("Lote " + id + ": " + text::count(done, "execução feita", "execuções feitas") + ", " +
                       text::count(failed, "falhou", "falharam") + ".");
    r.status = failed ? 1 : 0;
    return r;
}

Result batch_state(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    std::string id = text::fold(a.word(1));
    if (id.empty()) {
        int n = 0;
        for (const files::Entry& f : files::list(safe(c.workspace, p, e.folder + "/lotes")))
            if (f.regular && files::extension(f.name) == ".json")
                n = std::max(n, id_number(files::stem(f.name), "lote"));
        if (!n) throw Error(e.id + " não tem lotes.");
        id = numbered("lote", n);
    }
    const Json j = load_batch(c.workspace, p, e, id);
    Result r;
    r.heads = {"Item", "Parâmetros", "Semente", "Situação", "Execução"};
    std::map<std::string, int> count;
    for (const Json& it : j.find("itens")->items()) {
        std::vector<std::string> parts;
        if (const Json* ps = it.find("parametros"); ps && ps->is_object())
            for (const auto& [n, v] : ps->members()) parts.push_back(n + "=" + v.text());
        r.rows.push_back({std::to_string(it.num("n")), text::join(parts, ", "), it.str("semente"), it.str("estado"),
                          it.str("execucao")});
        ++count[it.str("estado")];
    }
    std::vector<std::string> summary;
    for (const auto& [state, n] : count) summary.push_back(std::to_string(n) + " " + state);
    const bool alive = runner_alive(j);
    r.json = j;
    r.message = id + ": " + j.str("estado") +
                (j.str("estado") == "em curso" && !alive ? ", parado (retome com investigatio lote retoma)" : "") +
                "; " + text::join(summary, ", ") + ".";
    return r;
}

Result batch_set(Context& c, const Arguments& a, const std::string& to) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    const std::string id = text::fold(a.word(1));
    files::Loaded raw;
    Json j = load_batch(c.workspace, p, e, id, &raw);
    const std::string from = j.str("estado");
    if (from == "concluído" || from == "cancelado") throw Error("O lote " + id + " já está " + from + ".");
    if (to == "cancelado" && !a.has("confirmar"))
        throw Error("Cancelar o lote " + id +
                    "? As execuções feitas ficam; a que estiver em andamento é encerrada, e "
                    "nada dela é publicado. Repita com --confirmar.");
    // Items cut in the middle go back to the queue when the batch resumes.
    if (to == "em curso") {
        std::vector<Json> items = j.find("itens")->items();
        for (Json& it : items)
            if (it.str("estado") == "em execução" && !runner_alive(j)) it.set("estado", "interrompido");
        Json list = Json::array();
        for (Json& x : items) list.push(std::move(x));
        j.set("itens", list);
    }
    j.set("estado", to);
    save_batch(c.workspace, p, e, id, j, raw);
    record_change(c, "Investigatio: lote " + id + " " + to, {batch_rel(e, id)});
    if (to == "cancelado" && running(c.workspace, p, e)) {
        try {
            cancel_run(c, p, e.id);
        } catch (const Error&) {}
    }
    if (to == "em curso" && !runner_alive(j)) {
        std::string executable;
        char self[4096];
        if (const ssize_t len = ::readlink("/proc/self/exe", self, sizeof self); len > 0 && len < ssize_t(sizeof self))
            executable.assign(self, static_cast<size_t>(len));
        if (executable.empty()) executable = process::which("studium");
        if (a.has("aguardar")) return batch_worker(c, Arguments{{e.id}, {{"lote", id}}});
        process::background(
            {executable, "--root", c.workspace.root(), "-p", p, "investigatio", "lote", "worker", e.id, "--lote", id});
    }
    return changed(to == "pausado" ? "Lote " + id + " pausado: a execução em andamento termina, e a próxima não começa."
                   : to == "em curso" ? "Lote " + id + " retomado; o que já terminou não se repete."
                                      : "Lote " + id + " cancelado.");
}

// --- The reproducible package (INV-011) ---

bool code_file(std::string_view name) {
    const std::string ext = files::extension(name);
    return ext == ".py" || ext == ".ipynb" || ext == ".r" || ext == ".R" || ext == ".jl" || ext == ".m" ||
           ext == ".sh" || ext == ".toml" || ext == ".cfg" || ext == ".yml" || ext == ".yaml" ||
           (ext == ".txt" && text::starts_with(name, "requirements")) || ext == ".lock";
}

Result package(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    const std::string run = text::fold(a.get("execucao", e.active));
    if (run.empty()) throw Error(e.id + " não tem execução ativa: diga qual, com --execucao run01.");
    const std::optional<Manifest> m = manifest(c.workspace, p, e, run);
    if (!m)
        throw Error(run + " não tem manifesto: o pacote reproduzível precisa dele (execuções da 0.17.0 em diante).");
    if (const auto problems = run_folder_problems(c.workspace, p, e, *m); !problems.empty())
        throw Error("A pasta de " + run + " não confere com o manifesto: " + text::join(problems, "; ") + ".");
    const std::string protocol = read(safe(c.workspace, p, e.path));
    std::set<std::string> restricted;
    for (const std::string& x : text::split(header(protocol, "DADOS_RESTRITOS"), ';'))
        if (!text::trim(x).empty()) restricted.insert(text::trim(x));
    const bool without_data = a.has("sem-dados");
    struct Entry {
        std::string name, from;  // name inside the package; absolute source
    };
    std::vector<Entry> in;
    std::vector<std::string> out_list;  // left out, with the reason
    const std::string prefix = text::fold(e.id) + "-" + run + "/";
    const std::string run_folder = safe(c.workspace, p, e.folder + "/execucoes/" + run);
    in.push_back({"protocolo.org", safe(c.workspace, p, e.path)});
    for (const Preregistration& r : preregistrations(c.workspace, p, e))
        if (r.intact) in.push_back({"preregistros/" + r.id + ".org", safe(c.workspace, p, r.file)});
    in.push_back({"execucao/manifesto.json", files::join(run_folder, "manifesto.json")});
    if (files::is_file(files::join(run_folder, "parametros.json")))
        in.push_back({"execucao/parametros.json", files::join(run_folder, "parametros.json")});
    for (const FileItem& f : m->inputs) {
        if (restricted.count(f.path) || restricted.count(files::name(f.path))) {
            out_list.push_back("entradas/" + f.path + ": restrito pelo protocolo (#+DADOS_RESTRITOS)");
            continue;
        }
        if (without_data && !code_file(files::name(f.path))) {
            out_list.push_back("entradas/" + f.path + ": dado, deixado de fora com --sem-dados");
            continue;
        }
        in.push_back({"entradas/" + f.path, files::safe(run_folder, f.path)});
    }
    for (const FileItem& f : m->outputs) in.push_back({"saidas/" + f.path, files::safe(run_folder, f.path)});
    out_list.push_back("execucao/execucao.log: o registro da saída do programa, que pode ter caminhos e dados");
    // What the person reads first: what is in it, what is not, and how to run it again.
    std::string params_env;
    for (const auto& [name, value] : m->parameters)
        params_env += "STUDIUM_PARAM_" + text::upper(name) + "='" + value + "' ";
    Json parameters = Json::object();
    for (const auto& [name, value] : m->parameters) parameters.set(name, value);
    std::string readme =
        "Pacote reproduzível de " + e.id + " (" + e.title + "), execução " + run + "\n\n" + "Feito pelo Studium em " +
        iso_now() + ". O manifesto (execucao/manifesto.json) registra as " +
        "entradas, as saídas e o ambiente, com o SHA-256 de cada arquivo; SHA256SUMS confere o pacote.\n\n" +
        "Ambiente da execução original\n" + "  Interpretador: " + m->interpreter_version + "\n" +
        "  Sistema: " + m->system + "\n" + "  Semente: " + m->seed + "\n" +
        (m->parameters.empty() ? "" : "  Parâmetros: " + parameters_text(*m) + "\n") +
        (m->dependencies.empty() ? "  Dependências: não declaradas\n"
                                 : "  Dependências: veja os arquivos em entradas/\n") +
        (m->external_data.empty() ? "" : "  Dados externos: " + m->external_data + "\n") +
        "\nPara repetir, na pasta entradas/:\n" + "  STUDIUM_SEED=" + m->seed + " PYTHONHASHSEED=" + m->seed +
        " STUDIUM_PARAMETROS='" + parameters.dump(0) + "' " + params_env + "python3 " + m->entry + "\n" +
        "\nCompare as saídas com saidas/. " +
        "A semente fixa o gerador que o script usa; sozinha, não garante o mesmo resultado em outra máquina, "
        "sistema ou versão das bibliotecas.\n";
    if (!out_list.empty()) {
        readme += "\nFora do pacote\n";
        for (const std::string& x : out_list) readme += "  " + x + "\n";
    }
    if (!a.has("confirmar")) {
        Result r;
        r.heads = {"No pacote", "Tamanho"};
        for (const Entry& x : in) {
            const auto st = files::stat(x.from);
            r.rows.push_back({prefix + x.name, st ? text::size(st->size) : "falta"});
        }
        for (const std::string& x : out_list) r.rows.push_back({"fora: " + x, ""});
        r.message = "Confira a lista. Para gravar o pacote: investigatio pacote " + e.id + " --execucao " + run +
                    (without_data ? " --sem-dados" : "") + " --confirmar";
        return r;
    }
    std::string sums, archive;
    const auto add = [&](const std::string& name, const std::string& bytes) {
        archive += tar::header(prefix + name, bytes.size(), false, 0) + bytes + tar::padding(bytes.size());
        sums += sha256(bytes) + "  " + name + "\n";
        if (archive.size() > (512u << 20)) throw Error("O pacote passa de 512 MiB; use --sem-dados.");
    };
    for (const Entry& x : in) {
        const files::Loaded l = files::load(x.from, 256u << 20);
        if (!l.ok()) throw Error(x.name + " não pôde ser lido: " + l.reason() + ". Nada foi gravado.");
        add(x.name, l.bytes);
    }
    add("LEIA-ME.txt", readme);
    archive +=
        tar::header(prefix + "SHA256SUMS", sums.size(), false, 0) + sums + tar::padding(sums.size()) + tar::end();
    const std::string rel =
        "Investigatio/Pacotes/" + text::fold(e.id) + "-" + run + (without_data ? "-sem-dados" : "") + ".tar";
    const std::string target = safe(c.workspace, p, rel);
    files::make_directories(files::parent(target));
    if (files::exists(target)) throw Error(rel + " já existe. Nada foi gravado.");
    files::write_new(target, archive);
    Result r = changed("Pacote gravado: " + rel + " (" + text::size(archive.size()) + ").");
    return r;
}

// --- Links between the modules (INV-012) ---

Result links_check(Context& c, const Arguments&) {
    const std::string p = c.need_project();
    Result r;
    r.heads = {"Origem", "Vínculo", "Situação"};
    r.json = Json::array();
    int problems = 0;
    const auto row = [&](const std::string& from, const std::string& link, const std::string& state, bool bad) {
        r.rows.push_back({from, link, state});
        r.json.push(
            Json::object().set("origem", from).set("vinculo", link).set("situacao", state).set("problema", bad));
        problems += bad;
    };
    std::map<std::string, bib::Record> refs;
    try {
        for (bib::Record& x : bib::list(c.workspace, p)) refs[x.key] = std::move(x);
    } catch (const Error&) {}
    const std::vector<Hypothesis> hs = hypotheses(c.workspace, p);
    for (const Hypothesis& h : hs)
        for (const std::string& ev : evidences_of(c.workspace, p, h.id)) {
            if (text::starts_with(ev, "@")) {
                const auto it = refs.find(ev.substr(1));
                row(h.id, ev,
                    it == refs.end()       ? "referência não cadastrada"
                    : it->second.retired() ? "referência retirada"
                    : !it->second.data.str("editorial").empty() && it->second.data.str("editorial") != "sem-informacao"
                        ? "referência com situação editorial: " + it->second.data.str("editorial")
                        : "viva",
                    it == refs.end() || it->second.retired());
            } else if (text::starts_with(ev, "nota:")) {
                bool ok = true;
                try {
                    notae::get(c.workspace, p, ev.substr(5));
                } catch (const Error&) {
                    ok = false;
                }
                row(h.id, ev, ok ? "viva" : "nota não encontrada", !ok);
            }
        }
    for (const Experiment& e : experiments(c.workspace, p)) {
        if (!e.hypothesis.empty())
            row(e.id, e.hypothesis,
                std::any_of(hs.begin(), hs.end(), [&](auto& h) { return h.id == e.hypothesis; })
                    ? "viva"
                    : "hipótese não encontrada",
                std::none_of(hs.begin(), hs.end(), [&](auto& h) { return h.id == e.hypothesis; }));
        const Currency cur = currency(c.workspace, p, e);
        if (cur.stale())
            row(e.id, "resultados de " + cur.active, "desatualizados: " + text::join(cur.changed, "; "), false);
    }
    // What the texts take from the Investigatio: the live results (the folder of the experiment) or a run's
    // (execucoes/runNN): a pinned one is said when it is not the active run.
    for (const auto& doc : c.workspace.documents(p, "Scriptorium")) {
        if (files::extension(doc.path) != ".org") continue;
        const files::Loaded l = files::load(safe(c.workspace, p, doc.path), 2u << 20);
        if (!l.ok()) continue;
        for (const std::string& line : text::lines(l.bytes)) {
            const auto at = line.find("Investigatio/experimentos/exp");
            if (at == std::string::npos) continue;
            std::string target = line.substr(at);
            for (const char* stop : {"]", " ", "\""})
                if (const auto end = target.find(stop); end != std::string::npos) target = target.substr(0, end);
            const auto parts = text::split(target, '/');
            if (parts.size() < 4) continue;
            Experiment e;
            try {
                e = get(c.workspace, p, text::upper(parts[2]));
            } catch (const Error&) {
                row(doc.path, target, "experimento não encontrado", true);
                continue;
            }
            const bool exists = files::is_file(safe(c.workspace, p, target));
            if (parts.size() >= 6 && parts[3] == "execucoes") {
                const std::string pinned = parts[4];
                row(doc.path, target,
                    !exists ? "arquivo não encontrado"
                    : pinned == e.active
                        ? "fixado em " + pinned + ", a execução ativa"
                        : "fixado em " + pinned + "; a ativa é " + (e.active.empty() ? "nenhuma" : e.active),
                    !exists);
            } else {
                const Currency cur = currency(c.workspace, p, e);
                row(doc.path, target,
                    !exists       ? "arquivo não encontrado"
                    : cur.stale() ? "vivo, de " + cur.active + ", desatualizado"
                                  : "vivo" + (cur.active.empty() ? std::string() : ", de " + cur.active),
                    !exists);
            }
        }
    }
    r.status = problems ? 1 : 0;
    r.findings = problems != 0;
    r.message = r.rows.empty() ? "Nenhum vínculo do Investigatio a conferir."
                : problems     ? text::count(problems, "vínculo quebrado", "vínculos quebrados") + "."
                               : "Os vínculos estão vivos.";
    return r;
}

}  // namespace

namespace detail {

std::vector<Command> run_commands() {
    return {
        {"investigatio execucao lista",
         "",
         "<id>",
         "Lista as execuções de um experimento, com o manifesto de cada uma",
         {},
         Scope::Everywhere,
         list_runs},
        {"investigatio execucao mostra",
         "",
         "<id> <execução>",
         "Mostra o manifesto de uma execução",
         {},
         Scope::Everywhere,
         show_run},
        {"investigatio execucao compara",
         "",
         "<id> <execução> <execução>",
         "Compara execuções lado a lado: parâmetros, entradas, ambiente e métricas",
         {{"formato", "", "<tabela|csv|org>", "csv e org gravam em Investigatio/Exportacoes"},
          {"confirmar", "", "", "escreve por cima de uma comparação gravada"}},
         Scope::Everywhere,
         compare_runs},
        {"investigatio execucao ativa",
         "",
         "<id> <execução>",
         "Faz dos resultados de uma execução os do experimento; sem --confirmar, só mostra",
         {{"confirmar", "", "", "ativa de fato"}},
         Scope::Everywhere,
         activate},
        {"investigatio lote prever",
         "",
         "<id>",
         "Mostra as execuções de um lote: a grade de parâmetros, vezes as sementes",
         {{"grade", "", "<nome=v1,v2;...>", "valores a combinar; todos os do protocolo se omitido"},
          {"repeticoes", "", "<n>", "repetições de cada combinação"},
          {"sementes", "", "<s1,s2,...>", "sementes, uma por repetição"}},
         Scope::Everywhere,
         batch_preview},
        {"investigatio lote inicia",
         "",
         "<id>",
         "Executa um lote em segundo plano, uma execução de cada vez",
         {{"grade", "", "<nome=v1,v2;...>", "valores a combinar"},
          {"repeticoes", "", "<n>", "repetições de cada combinação"},
          {"sementes", "", "<s1,s2,...>", "sementes"},
          {"local", "", "", "perfil local, sem isolamento"},
          {"confirmar", "", "", "confirma um lote de mais de 50 execuções, ou o perfil local num projeto recebido"},
          {"para-na-falha", "", "", "pausa o lote na primeira execução que falhar"},
          {"aguardar", "", "", "executa no shell, até o fim"}},
         Scope::Everywhere,
         batch_start},
        {"investigatio lote situacao",
         "",
         "<id> [lote]",
         "Mostra os itens de um lote e a situação de cada um",
         {},
         Scope::Everywhere,
         batch_state},
        {"investigatio lote pausa",
         "",
         "<id> <lote>",
         "Pausa o lote depois da execução em andamento",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return batch_set(c, a, "pausado"); }},
        {"investigatio lote retoma",
         "",
         "<id> <lote>",
         "Retoma um lote pausado ou parado; o que terminou não se repete",
         {{"aguardar", "", "", "executa no shell, até o fim"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return batch_set(c, a, "em curso"); }},
        {"investigatio lote cancela",
         "",
         "<id> <lote>",
         "Cancela o lote; as execuções feitas ficam",
         {{"confirmar", "", "", "cancela de fato"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return batch_set(c, a, "cancelado"); }},
        {"investigatio lote worker",
         "",
         "<id>",
         "Executa os itens pendentes de um lote",
         {{"lote", "", "<lote>", "o lote"}},
         Scope::Shell,
         batch_worker},
        {"investigatio pacote",
         "",
         "<id>",
         "Prepara o pacote reproduzível de uma execução; sem --confirmar, só lista o que entra",
         {{"execucao", "", "<execução>", "a execução; a ativa se omitido"},
          {"sem-dados", "", "", "deixa os dados de fora, só o código e os resultados"},
          {"confirmar", "", "", "grava o pacote em Investigatio/Pacotes"}},
         Scope::Everywhere,
         package},
        {"investigatio vinculos confere",
         "",
         "",
         "Confere os vínculos das hipóteses, experimentos e textos com o Investigatio",
         {},
         Scope::Everywhere,
         links_check},
    };
}

}  // namespace detail
}  // namespace studium::investigatio
