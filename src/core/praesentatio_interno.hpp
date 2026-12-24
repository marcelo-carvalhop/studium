// The model of a package that the commands of the Praesentatio (praesentatio_comandos.cpp) share with the
// composition (praesentatio.cpp): the vocabulary, the outline in Org, the manifest beside it and where an item goes.
// Not a public interface: core/praesentatio.hpp is what the rest of Studium uses.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/date.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "core/praesentatio.hpp"

namespace studium::praesentatio {

extern const std::vector<Choice> kDestinations;
extern const std::vector<Choice> kLayouts;
inline constexpr std::uintmax_t kMaxAsset = 64u << 20;  // a figure, a table or an excerpt that enters a package

// The sections a new outline has for a destination; an item goes under the first that names its kind.
const std::vector<std::string_view>& outline_sections(std::string_view destination);
int level_of(std::string_view line);                        // of an Org heading; 0 for any other line
bool has_tag(std::string_view line, std::string_view tag);  // :tag: at the end of a heading
std::string stamp(Date d);                                  // <2027-03-22 seg>
std::string read_project(const std::string& root, const std::string& relative, std::uintmax_t limit = files::kMaxText);
std::string outline_path(std::string_view slug);   // Praesentatio/<slug>.org
std::string manifest_path(std::string_view slug);  // Praesentatio/<slug>.json
Json read_manifest(const std::string& root, const std::string& slug);
Json items_json(const std::vector<Item>& items);
void write_manifest(const std::string& root, const Package& p, Json base, std::string_view change = {});
std::string new_outline(const std::string& title, std::string_view destination, std::optional<Date> due,
                        const std::string& author, const std::string& project);
void place(const std::string& root, const Package& p, const Item& item);             // into the outline
void unplace(const std::string& root, const Package& p, const std::string& target);  // out of it
Item resolve(const std::string& root, std::string_view typed);  // "H01", "exp01/grafico.svg", "@silva2024"
std::string latex_figure(const std::string& asset);             // the PDF a LaTeX publication uses for an SVG
std::vector<Command> meeting_commands();                        // the meetings of orientation (PRE-006)

}  // namespace studium::praesentatio
