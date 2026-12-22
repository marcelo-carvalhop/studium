// Constructors of the panels. A new sub-application adds its own line here.
#pragma once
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

Made home(App& app);                                                       // STU000
Made new_project(App& app);                                                // STU001
Made settings(App& app, bool first_run = false);                           // STU020, STU021
Made help(App& app, int from_code, std::vector<std::pair<std::string, std::string>> keys);  // STU090
Made overview(App& app);                                                   // STU100
Made record(App& app);                                                     // STU103
Made bibliotheca(App& app, const Arguments& filter = {});
Made bib_form(App& app, std::string key = {});
Made bib_detail(App& app, std::string key);
Made bib_history(App& app, std::string key);
Made bib_styles(App& app);
Made bib_audit(App& app);
Made notae_catalogue(App& app,const Arguments& filter = {});
Made note_form(App& app,std::string id = {},std::string reference = {},std::string entry = {});
Made note_detail(App& app,std::string id);
Made note_history(App& app,std::string id = {});
Made note_tasks(App& app,std::string id = {});
Made investigatio_catalogue(App& app);
Made investigatio_new(App& app);
Made investigatio_detail(App& app,std::string id={});
Made investigatio_diary(App& app);
Made scriptorium_library(App& app,std::string path={},int line=0);
Made scriptorium_composition(App& app);
Made scriptorium_export(App& app);
Made scriptorium_catalogue(App& app);
Made scriptorium_new(App& app);
Made scriptorium_reader(App& app,std::string path,bool transcribe=false,int line=0);
Made module(App& app, int index, std::string folder = {});                 // STU110 to STU170
Made new_document(App& app, int module_index);                             // STU1m1
Made agenda(App& app);                                                     // STU160
Made entry(App& app, std::optional<Entry> existing, Date date, std::string title = {});  // STU161, STU163
Made day(App& app, Date date);                                             // STU162
Made versions(App& app);                                                   // STU180
Made version(App& app, std::string id);                                    // STU182
Made search(App& app, std::string query = {});                             // STU190
Made reader(App& app, std::string path, int line = 0);                     // STU1m5

}  // namespace studium::panels
