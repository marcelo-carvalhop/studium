// Formatting shared by the panels, so that a date or a size reads the same everywhere.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "app/app.hpp"
#include "core/agenda.hpp"
#include "core/history.hpp"
#include "ui/pager.hpp"
#include "ui/table.hpp"
#include "ui/widgets.hpp"

namespace studium::panels {

// Every form has the same footer and the same guide (docs/DESIGN.md, 6.7); only the verb of Ctrl+S changes.
inline constexpr int kFormLabel = 22;  // label width of a form
std::vector<KeyHint> form_hints(std::string_view verb);
std::vector<std::pair<std::string, std::string>> form_guide(
    std::string_view save, std::vector<std::pair<std::string, std::string>> extra = {});

// Runs a command of the registry, as if it had been typed: every change made by a panel also exists in the shell.
// Returns false when it failed; the reason is already on the message line.
bool run_command(App& app, std::string_view name, std::vector<std::string> words = {},
                 std::map<std::string, std::string, std::less<>> options = {});

std::string when(Moment moment, Date today);  // "hoje 11:20", "ontem 22:03", "18/12 09:12", "03/05/2025"
std::string when(long long unix_seconds, Date today);
std::string number(long n);              // 4.210
std::string size_text(uintmax_t bytes);  // 1,2 kB
std::string change_text(int added, int removed);
// "Davis_2007_Controller_Area_Network (1).pdf" -> "Davis 2007 Controller Area Network": a title to start from.
std::string title_from_file(std::string_view name);
// A path as the command line reads it: between quotes, with the quotes and the backslashes escaped.
std::string quoted_path(std::string_view path);

// Agenda table: the same columns and operations in the overview, the agenda and the day panel.
ui::Table entry_table();
// The density follows the width available: full dates, short dates, or dates that carry the situation in their colour.
void fill_entries(ui::Table& table, const std::vector<Entry>& entries, Date today, int width);
std::string agenda_count(const Agenda& agenda, Date today);  // "9 abertas, 1 atrasada"; empty when nothing is open
void run_entry_operations(App& app, const std::vector<Entry>& entries, const std::vector<std::pair<int, char>>& run);

ui::Table version_table();
void fill_versions(ui::Table& table, const std::vector<Version>& versions, Date today);

// The body of a document as STU1m5 shows it, for `width` columns.
std::vector<ui::Line> document_lines(const std::string& content, std::string_view extension, int width);
// The same, with each [cite:…] written out: `cite` receives what is inside the brackets after "cite:".
using CitationText = std::function<std::string(std::string_view)>;
std::vector<ui::Line> document_lines(const std::string& content, std::string_view extension, int width,
                                     const CitationText& cite);

bool monday_first(App& app);
ui::CalendarModel calendar_model(App& app, Date cursor, bool active);
std::string day_summary(const Session& session, Date day, Date today);  // for the message line

}  // namespace studium::panels
