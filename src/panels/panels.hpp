// Constructors of the panels. A new sub-application adds its own line here.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/panel.hpp"
#include "app/commands.hpp"
#include "base/date.hpp"
#include "core/agenda.hpp"

namespace studium::panels {

using Made = std::unique_ptr<Panel>;

Made home(App& app);                                                                        // STU000
Made new_project(App& app);                                                                 // STU001
Made settings(App& app, bool first_run = false);                                            // STU020, STU021
Made help(App& app, int from_code, std::vector<std::pair<std::string, std::string>> keys);  // STU090
Made diarium_entries(App& app);                                                             // STU030
Made diarium_new(App& app, std::optional<Date> day = {});                                   // STU031
Made diarium_materials(App& app, std::string entry = {});                                   // STU032
Made diarium_take(App& app, std::string entry);                                             // STU033
Made protection(App& app);                                                                  // STU025
Made known_keys(App& app);                                                                  // STU026
Made trash(App& app);                                                                       // STU009
Made operations(App& app);                                                                  // STU010
Made diagnosis(App& app);                                                                   // STU027
Made diarium_reader(App& app, std::string path);                                            // STU035
Made diarium_agenda(App& app);                                                              // STU036
Made copies(App& app);                                                                      // STU008
Made project_copy(App& app);                                                                // STU107
Made overview(App& app);                                                                    // STU100
Made record(App& app);                                                                      // STU103
Made contributions(App& app);                                                               // STU102
Made roles_of(App& app, std::string person);  // STU108; "" for the person who uses Studium, or the first author
Made bibliotheca(App& app, const Arguments& filter = {});
Made bib_form(App& app, std::string key = {});
Made bib_form_with(App& app, std::string file, std::string title);  // STU111, with a source chosen in STU118
// STU118: a file from Downloads into the Bibliotheca, moved into the project. With `key`, a new source of that
// reference; with `chosen`, only the path, for the form that asked for it.
Made bib_import(App& app, std::string key = {}, std::function<void(const std::string&)> chosen = {});
Made bib_detail(App& app, std::string key);
Made bib_history(App& app, std::string key);
Made bib_styles(App& app);
Made bib_audit(App& app);
Made notae_catalogue(App& app, const Arguments& filter = {});
Made note_form(App& app, std::string id = {}, std::string reference = {}, std::string entry = {});
Made note_detail(App& app, std::string id);
Made note_history(App& app, std::string id = {});
Made note_tasks(App& app, std::string id = {});
Made note_promotion(App& app, std::string id);  // STU128
Made note_links(App& app, std::string id);      // STU127
Made investigatio_catalogue(App& app);
Made investigatio_new(App& app);
Made investigatio_detail(App& app, std::string id = {});
Made investigatio_diary(App& app);
Made scriptorium_library(App& app, std::string path = {}, int line = 0);
Made scriptorium_composition(App& app, std::string work = "manuscrito");
Made scriptorium_works(App& app);
Made scriptorium_exemplars(App& app, std::string work = "manuscrito");
Made scriptorium_editions(App& app, std::string work = "manuscrito");
Made scriptorium_editorial(App& app, std::string work = "manuscrito");
Made scriptorium_authors(App& app, std::string work = "manuscrito");
Made scriptorium_export(App& app, std::string work = "manuscrito");
Made scriptorium_catalogue(App& app);
Made scriptorium_new(App& app);
Made scriptorium_reader(App& app, std::string path, bool transcribe = false, int line = 0, std::string call = {});
Made memoria_catalogue(App& app);                           // STU150
Made memoria_card_form(App& app);                           // STU151
Made memoria_review(App& app, std::string first = {});      // STU154: today's cards, `first` before them
Made memoria_card(App& app, std::string id = {});           // STU155
Made praesentatio_packages(App& app);                       // STU170
Made praesentatio_form(App& app);                           // STU171
Made praesentatio_package(App& app, std::string slug);      // STU172
Made praesentatio_preview(App& app, std::string slug);      // STU175
Made module(App& app, int index, std::string folder = {});  // STU110 to STU170
Made new_document(App& app, int module_index);              // STU1m1
Made agenda(App& app);                                      // STU160
Made entry(App& app, std::optional<Entry> existing, Date date, std::string title = {});  // STU161, STU163
Made day(App& app, Date date);                                                           // STU162
Made agenda_schedule(App& app);                                                          // STU164
Made agenda_week(App& app);                                                              // STU165
Made versions(App& app);                                                                 // STU180
Made version(App& app, std::string id);                                                  // STU182
Made recent(App& app);                                                                   // STU186
Made search(App& app, std::string query = {});                                           // STU190
Made reader(App& app, std::string path, int line = 0);                                   // STU1m5

}  // namespace studium::panels
