// Local, versioned and consent-gated publication templates.
#pragma once
#include "core/edicoes.hpp"
#include "core/scriptorium.hpp"

namespace studium::exemplaria {
struct Choice {
    std::string selector, folder, engine, bibliography, division, adapted;
    Json manifest, adapter;
    std::vector<std::string> paths;
    bool maps(std::string_view field) const;
};
struct Entry {
    std::string selector, name, engine, kind, license, state;
};
bool valid_selector(std::string_view selector);
using edicoes::resource_path;  // the names a template may give its files
std::vector<Entry> list(const Workspace&);
Choice choice(const Workspace&, std::string_view);
std::vector<Command> commands();
// What the model and the composition would both generate, or cannot combine (EXM-008):
// `org` is the composed body, `cover` says a cover or title page was placed.
std::vector<std::string> conflicts(const Choice&, std::string_view org, bool cover, bool abstract_in_body,
                                   bool keywords_in_body);
// Called only after the ordinary manuscript audit has prepared the same retained inputs.
Result render(Context&, const Arguments&, edicoes::Capture&, const Choice&, const scriptorium::Work&,
              const scriptorium::Manuscript&, bool citations, bool references_placed, bool paged_index);
// Standard export and preview with a template use the immutable edition capture before publication.
Result publish(Context&, const Arguments&, bool preview);
}  // namespace studium::exemplaria
