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
Experiment get(const Workspace&, const std::string&, std::string_view);
std::vector<Metric> metrics(const Workspace&, const std::string&, const Experiment&);
std::vector<Artifact> artifacts(const Workspace&, const std::string&, const Experiment&);
std::vector<Diary> diary(const Workspace&, const std::string&);
bool synchronize(Context&);
std::vector<Command> commands();
}  // namespace studium::investigatio
