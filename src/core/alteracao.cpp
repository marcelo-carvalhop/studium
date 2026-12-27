#include "core/alteracao.hpp"

#include "base/error.hpp"
#include "core/history.hpp"
#include "core/origem.hpp"

namespace studium {

void record_change(const Context& context, std::string_view message, const std::vector<std::string>& paths) {
    // A project of an older version gets its origin at its first change: who it belongs to is fixed from then on.
    std::vector<std::string> recorded = paths;
    try {
        if (!context.project.empty() && origem::ensure(context.workspace, context.project)) {
            recorded.emplace_back(origem::kFile);
            recorded.emplace_back("project.json");
        }
    } catch (const Error&) {
        // an unreadable ficha is reported by the command that reads it
    }
    if (context.workspace.setting("versoes", "automatico") != "automatico" || !History::available()) return;
    History history(context.workspace.project_path(context.project));
    if (!history.active()) return;
    try {
        history.record(message, context.workspace.setting("author"), recorded);
    } catch (const Error& e) {
        // The change is in the folder; only its version is missing, and Versões shows it as not recorded.
        throw Error(std::string("A alteração foi gravada, mas a versão não foi registrada: ") + e.what() +
                    " Ela aparece em Versões como não registrada.");
    }
}

}  // namespace studium
