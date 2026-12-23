#pragma once
#include "app/commands.hpp"
namespace studium::investigatio {
struct Hypothesis {
    std::string id, title, objective, status;
    bool objective_record = false;
};
struct Experiment {
    std::string id, title, path, folder, hypothesis, baseline, seed, environment, status, deadline, entry;
    bool retired = false;
};
struct Metric {
    std::string name, mean, deviation, median, iqr, pvalue;
    std::vector<double> distribution;
};
struct Artifact {
    std::string path, kind;
    uintmax_t size = 0;
};
struct Diary {
    std::string date, experiment, text;
    bool anomaly = false;
};
std::vector<Hypothesis> hypotheses(const Workspace&, const std::string&);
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
