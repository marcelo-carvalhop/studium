#include "core/command.hpp"

#include <algorithm>

#include "base/error.hpp"
#include "base/text.hpp"

namespace studium {

std::string Arguments::get(std::string_view name, std::string_view fallback) const {
    const auto it = options.find(name);
    return it == options.end() || it->second.empty() ? std::string(fallback) : it->second;
}

std::string Arguments::word(size_t i, std::string_view fallback) const {
    return i < words.size() ? words[i] : std::string(fallback);
}

std::string Arguments::rest(size_t from) const {
    std::string out;
    for (size_t i = from; i < words.size(); ++i) out += (out.empty() ? "" : " ") + words[i];
    return out;
}

int ProgressReport::percent() const {
    if (total <= 0) return -1;
    return static_cast<int>(std::clamp<long long>(static_cast<long long>(done) * 100 / total, 0, 100));
}
std::string ProgressReport::text() const {
    std::string out = step;
    if (total > 0)
        out += (out.empty() ? "" : ", ") + text::number(done) + " de " + text::number(total) + " (" +
               std::to_string(percent()) + " %)";
    else if (done > 0)
        out += (out.empty() ? "" : ", ") + text::number(done);
    return out;
}
std::string Context::need_project() const {
    if (!project.empty()) return project;
    const auto all = workspace.projects();
    if (all.size() == 1) return all[0].id;
    std::vector<std::string> ids;
    for (const Project& p : all) ids.push_back(p.id);
    if (ids.empty()) throw Error("Nenhum projeto neste espaço. Crie um com: studium projeto novo \"Título\"");
    throw Error("Informe o projeto com -p. Disponíveis: " + text::join(ids, ", ") + ".");
}

}  // namespace studium
