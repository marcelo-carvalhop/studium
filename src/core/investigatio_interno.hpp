// What the parts of the Investigatio share among themselves: the files of a project's investigation, the headers
// of a protocol, the reservation of a run. Not a public interface: core/investigatio.hpp is.
#pragma once
#include <atomic>
#include <string>
#include <string_view>
#include <vector>

#include "core/investigatio.hpp"

namespace studium::investigatio::detail {

inline constexpr std::string_view hypotheses_file = "Investigatio/hipoteses.org";
inline constexpr std::string_view diary_file = "Investigatio/diario.org";
inline constexpr std::string_view experiments_dir = "Investigatio/experimentos";

std::string base(const Workspace& w, const std::string& p);
std::string safe(const Workspace& w, const std::string& p, std::string_view rel);
std::string clean(std::string_view s, std::string_view what, bool required = true);
// A header line (#+KEY: value) before the first heading, and the body with it changed or added.
std::string header(const std::string& body, std::string_view key);
std::string set_header(std::string body, std::string_view key, std::string_view value);
std::string read(const std::string& path);
void append(std::string& target, std::string_view block);
std::string numbered(std::string_view prefix, int n);  // "run03"
bool valid_id(std::string_view id, std::string_view prefix);
int id_number(std::string_view id, std::string_view prefix);
std::string exp_path(std::string_view id);    // Investigatio/experimentos/exp01.org
std::string exp_folder(std::string_view id);  // Investigatio/experimentos/exp01
std::string get_body(const Workspace& w, const std::string& p, std::string_view path, std::string_view initial);
void save_new_or_existing(const std::string& full, const std::string& body);
Result changed(std::string message, std::string address = {});
std::string digest(const std::string& path);
bool output_name(std::string_view s);  // what a run publishes: resultados.json, estatisticas.csv, figures
std::string lock_path(const Experiment& e);
std::string state_path(const Experiment& e, const std::string& token);

struct Run {
    enum class State { idle, running, orphaned } state = State::idle;
    std::string token, profile, started;
    long pid = 0;
    bool publishing = false;  // the program ended and the results are going in: not to be cut
};
Run run_status(const Workspace& w, const std::string& p, const Experiment& e);
bool running(const Workspace& w, const std::string& p, const Experiment& e);
void write_state(const Workspace& w, const std::string& p, const Experiment& e, const std::string& token,
                 const Json& j);
void set_protocol(const Workspace& w, const std::string& p, const Experiment& e, std::string_view key,
                  std::string_view val);
bool pending(const Workspace& w, const std::string& path);  // an interrupted operation holds this file
bool received(const Workspace& w, const std::string& p);    // the project came from a copy
// The files of an experiment's folder that a run copies as its inputs (scripts, data), relative to it.
void collect_inputs(const std::string& root, const std::string& rel, std::vector<std::string>& out, int depth = 0);

std::string home_relative(const std::string& path);  // "~/venv/bin/python": the home folder is never written out

// --- The runs, in investigatio_execucoes.cpp ---

// The run of investigatio experimento worker, for a batch that runs its items in its own process.
Result worker_run(Context& c, const Arguments& a);
Json manifest_json(const Manifest& m, const Experiment& e, const std::string& project);
Manifest manifest_from(const Json& j);
std::vector<Command> run_commands();

// --- The protocol, in investigatio_protocolo.cpp ---

// A first-level heading of the protocol and what is written under it, comments and drawers left out. `key` is the
// section it is (pergunta, delineamento, variaveis...), "" for a heading of the person's own.
struct ProtocolSection {
    std::string key, title;
    int line = 0;
    std::string content;
};
std::vector<ProtocolSection> protocol_sections(const std::string& body);
std::string section_text(const std::string& body, std::string_view key);
// The kinds of investigation (INV-001): bancada, simulacao, secundaria, replicacao, qualitativo, teorico.
std::string kind_key(std::string_view written);  // "" when it is none of them; "bancada" when nothing is written
std::string kind_label(std::string_view key);
bool kind_has_code(std::string_view key);  // a new protocol of the kind comes with a script
std::string kinds_list();
std::string protocol_template(std::string_view kind, std::string_view initial);
struct ProtocolCheck {
    std::string key, title;
    bool required = false, present = false, filled = false;
};
std::vector<ProtocolCheck> check_protocol(const std::string& body, std::string_view kind);

// The variables table of the protocol and the combinations it excludes (INV-003).
struct Variable {
    std::string name, written, unit, role;  // role: independente, dependente, controle, fator
    std::vector<std::string> values;
    int line = 0;
    bool parameter() const { return role != "dependente" && !values.empty(); }
};
struct Design {
    std::vector<Variable> variables;
    struct Exclusion {
        int line = 0;
        std::vector<std::pair<std::string, std::string>> pairs;
    };
    std::vector<Exclusion> excluded;
    std::vector<std::string> problems;
};
Design design_of(const std::string& body);
std::vector<std::pair<std::string, std::string>> parse_assignments(std::string_view given);  // "a=1;b=2"
// The parameters of one run: those given, checked against the design, and the single declared values for the
// others. Throws on a name not declared, a value outside the list, a combination excluded, a choice left open.
std::vector<std::pair<std::string, std::string>> parameters_for(const Design&, std::string_view given);

// The frozen versions of the protocol (INV-002), from preregistros/registro.json.
struct Preregistration {
    std::string id, sha256, at, author, amends, reason, moment, file, problem;
    bool intact = false;
};
std::vector<Preregistration> preregistrations(const Workspace&, const std::string& p, const Experiment&);
// What a run's analysis is, given the protocol it ran with: confirmatória when it follows the version in force.
struct Analysis {
    std::string preregistration, kind, reason;
};
Analysis analysis_of(const Workspace&, const std::string& p, const Experiment&, const std::string& protocol);
std::vector<std::string> evidences_of(const Workspace&, const std::string& p, const std::string& id);
std::vector<Command> protocol_commands();

}  // namespace studium::investigatio::detail
