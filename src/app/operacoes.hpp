// What runs or stopped in the middle, in one place (UX-009): the runs of the experiments, the operations that were
// interrupted and wait for recuperacao, and the last backups. Read from what each one keeps on disk, so it is the
// same after the program is closed and opened again; nothing here is kept only in memory.
#pragma once
#include <string>
#include <vector>

#include "app/commands.hpp"
#include "core/workspace.hpp"

namespace studium::operacoes {

struct Operation {
    enum class Kind { run, interrupted, backup, command };  // command: a slow command of the interface, in memory
    Kind kind = Kind::run;
    std::string id;       // "tcc/EXP-001/run003", the operation of recuperacao, or the backup's file name
    std::string project;  // "" for the workspace
    std::string what;     // "EXP-001 · Tempo de resposta", "Bibliotheca: importação", "backup cifrado"
    std::string state;    // "em execução", "publicando", "órfã", "interrompida", "em andamento", "ilegível",
                          // "executado", "falhou", "cancelado", "interrompido", "gravado", "fora do lugar"
    std::string started, ended;  // ISO 8601, or ""
    std::string profile;         // of a run: "isolado" or "local"
    std::string report;          // a file to read: the run's log (relative to the project) or the backup
    std::string detail;          // one sentence on what it is and what can be done
    bool cancellable = false;    // x in STU010, tarefas cancela
    bool resolvable = false;     // r in STU010, recuperacao resolve
    bool running = false;        // in course: a run, or an operation another Studium is doing now
    bool pending = false;        // waits for a decision of the person: an orphan, an interrupted operation
};

// What is in course or waits for a decision first (runs, then interrupted operations), then the last runs that
// ended and the last backups. Reads only.
std::vector<Operation> all(const Workspace& w);

std::vector<Command> commands();  // tarefas lista, tarefas cancela

}  // namespace studium::operacoes
