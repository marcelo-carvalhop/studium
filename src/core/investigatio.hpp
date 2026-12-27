// The Investigatio of a project: hypotheses and objectives, experiments with their protocol, executions and
// artifacts, the research diary and the evidence (docs/modulos/INVESTIGATIO.md). Its files share
// core/investigatio_interno.hpp.
#pragma once
#include <optional>

#include "core/command.hpp"
namespace studium::investigatio {
struct Hypothesis {
    std::string id, title, objective, status;
    bool objective_record = false;
};
struct Experiment {
    std::string id, title, path, folder, hypothesis, baseline, seed, environment, status, deadline, entry;
    std::string kind;             // #+TIPO_INVESTIGACAO: bancada, simulacao, qualitativo...; "" is bancada
    std::string active;           // #+EXECUCAO_ATIVA: the run whose results are the experiment's; "" for none
    std::string last_run;         // #+ULTIMA_EXECUCAO: when the last run ended, whatever it ended as
    std::string preregistration;  // #+PREREGISTRO: the frozen version of the protocol in force, "p01"
    bool retired = false;
};
// A metric as the screens show it: the numbers with a decimal comma, "" where the file has none. A p-value is shown
// only with the test that produced it (docs/modulos/INVESTIGATIO.md).
struct Metric {
    std::string name, unit, n, mean, deviation, median, iqr, pvalue, method;
    std::vector<double> distribution;
};
// A run as its manifest (execucoes/<run>/manifesto.json) records it: what went in, what came out, with what.
struct FileItem {
    std::string path, sha256;
    uintmax_t size = 0;
    long long modified_ns = 0;  // inputs: the time of the file in the experiment's folder when it was copied
};
struct Manifest {
    std::string run, state, profile, isolation, started, ended, seed, entry, interpreter, interpreter_version;
    std::string commit, system, protocol_sha256, preregistration, analysis, analysis_reason, batch, external_data;
    std::string error;
    bool pending_changes = false;  // the project had changes not yet in a version when the run began
    bool published = false;        // its outputs became the experiment's results
    double seconds = 0;
    long long code = 0;
    std::vector<std::pair<std::string, std::string>> parameters;
    std::vector<FileItem> inputs, outputs, dependencies;
    std::string results_file;
    int results_version = 0;
};
std::optional<Manifest> manifest(const Workspace&, const std::string& project, const Experiment&,
                                 const std::string& run);
std::vector<Manifest> run_manifests(const Workspace&, const std::string& project, const Experiment&);  // oldest first
// Whether the results in the experiment's folder are still those of the active run, made from what is there now.
struct Currency {
    std::string active;                // "" when no run's results were published
    std::vector<std::string> changed;  // "entrada.csv mudou", "estatisticas.csv foi editado fora de uma execução"
    bool stale() const { return !changed.empty(); }
};
Currency currency(const Workspace&, const std::string& project, const Experiment&);
struct Artifact {
    std::string path, kind;
    uintmax_t size = 0;
};
// An entry of the scientific diary. What it records is said apart (INV-010): a failure of the run is not a
// limitation of the method, and neither is a valid result against the hypothesis.
struct Diary {
    std::string date, experiment, text;
    std::string kind = "observação";  // observação, anomalia, imprevisto, falha-de-procedimento,
                                      // resultado-negativo, limitação
    bool anomaly = false;             // kind == "anomalia"
};
// The kinds of entry, as written in the diary and as said on the screen.
const std::vector<std::pair<std::string, std::string>>& diary_kinds();
std::string diary_label(std::string_view kind);
std::vector<Hypothesis> hypotheses(const Workspace&, const std::string&);
// What the :EVIDENCIAS: of a hypothesis or objective name: "@chave" for a reference, "nota:<id>" for a note.
std::vector<std::string> evidences_of(const Workspace&, const std::string& p, const std::string& id);
std::vector<Experiment> experiments(const Workspace&, const std::string&);
// The run of an experiment as it really is: "" (none), "em execução" (its process lives), or "órfã" (reserved,
// and its process is gone: it ended badly and was not recorded). Reads only.
std::string run_state(const Workspace&, const std::string& project, const Experiment&);
// A run of an experiment, from its execucoes/<id>/estado.json: what STU010 and `tarefas lista` show.
struct RunRecord {
    std::string project, experiment, title, token;
    std::string state;  // "em execução", "publicando", "órfã", or how it ended: "executado", "falhou", "cancelado",
                        // "interrompido"
    std::string profile, started, ended;  // ISO 8601
    std::string log;                      // execucao.log, relative to the project; "" while the run goes on
    long long code = 0;
    bool current = false;  // the run in course of its experiment (em execução, publicando or órfã)
};
// Every run in course, then the last `finished` ones that ended, the newest first. Reads only.
std::vector<RunRecord> runs(const Workspace&, size_t finished = 5);
// Ends the run in course of an experiment, or records the orphan as interrupted; returns what was done. Never
// cuts a run that is already publishing its results.
std::string cancel_run(Context&, const std::string& project, const std::string& experiment);
Experiment get(const Workspace&, const std::string&, std::string_view);
std::vector<Metric> metrics(const Workspace&, const std::string&, const Experiment&);
std::vector<Artifact> artifacts(const Workspace&, const std::string&, const Experiment&);
std::vector<Diary> diary(const Workspace&, const std::string&);
bool synchronize(Context&);
std::vector<Command> commands();
}  // namespace studium::investigatio
