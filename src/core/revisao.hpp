// Review comments (SCR-007, PRE-007): what the person, an advisor or a reviewer said about a passage of a text of
// the Scriptorium or of a publication of the Praesentatio. Kept apart, in Scriptorium/Revisao/comentarios.json,
// never inside the text: nothing of them goes out with an export. Each one keeps the passage it was written for;
// when the text moves on, the passage is looked for again, and a comment that no longer finds it says so and
// waits for the person to anchor it again by hand.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "base/json.hpp"

namespace studium::revisao {

inline constexpr std::string_view kFile = "Scriptorium/Revisao/comentarios.json";

struct Comment {
    std::string id;                // c0001
    std::string target;            // Scriptorium/x.org, or a publication: Praesentatio/publicados/<pasta>
    std::string file;              // the file the passage is in: the text itself, or the main file of the publication
    int line = 0;                  // where the passage was
    std::string excerpt;           // the passage, as it was
    std::string section;           // the heading above it, then
    std::string author;            // who said it: the person, the advisor, a reviewer
    std::string date;              // ISO
    std::string category;          // redação, conteúdo, método, referência, formatação, outro
    std::string state = "aberto";  // aberto, respondido, resolvido
    std::string text, response, responded_by, responded_on, evidence;
    std::string internal;        // the person's own note about it: never exported
    std::string recorded_by;     // who recorded it in the Studium
    Json kept = Json::object();  // the comment as it was read: what a newer Studium wrote stays
};

// Where the passage of a comment is now, in `file` (its own when empty): "no lugar", "movido" (at `line`), or
// "deslocado" (not found: anchored again only by hand).
struct Anchor {
    std::string state;
    int line = 0;
};

std::vector<Comment> list(const std::string& project_root);
Anchor anchor(const std::string& project_root, const Comment& comment, std::string_view file = {});
std::vector<Command> commands();

}  // namespace studium::revisao
