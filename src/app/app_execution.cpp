// Running what the person asks: a command line, a slow command in its own thread with its progress and its
// cancellation (UI-CMD-011), what a result asks of the interface (open, view, edit), the editors and the viewers.
#include "app/app.hpp"
#include "app/app_interno.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

#include "app/editors.hpp"
#include "core/bibliotheca.hpp"
#include "core/diarium.hpp"
#include "core/lixeira.hpp"
#include "core/recuperacao.hpp"
#include "core/settings.hpp"
#include "core/notae.hpp"
#include "core/scriptorium.hpp"
#include "core/investigatio.hpp"
#include "core/praesentatio.hpp"
#include "base/files.hpp"
#include "base/log.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "panels/panels.hpp"

namespace studium {

bool App::execute(std::string_view line) {
    bool succeeded = true;
    const bool completed = attempt([&] {
        const std::string typed = text::trim(line);
        if (typed.empty()) return;
        if (typed[0] == '=') {
            go(typed);
            return;
        }
        const std::vector<std::string> words = text::words(typed);
        size_t used = 0;
        const Command* command = find_command(words, used);
        if (!command) {
            go(typed);
            return;
        }
        if (command->scope == Scope::Shell)
            throw Error("Este comando é do shell: studium " + std::string(command->name) + ".");
        const Arguments arguments = parse_arguments(*command, {words.begin() + static_cast<long>(used), words.end()});
        succeeded = execute(*command, arguments);
    });
    return completed && succeeded;
}

void App::finish_command(const Result& r, const std::string& project) {
    if (r.quit) {
        quit();
        return;
    }
    if (r.changed) {
        apply_settings();
        refresh();
    }
    if (r.failed()) {
        say(Tone::Error,
            r.message.empty() ? "A operação terminou com erro (código " + std::to_string(r.status) + ")." : r.message);
        return;
    }
    if (!r.open.empty()) {
        go(r.open);
        if (r.json.str("formato") == "studium-integridade" && panel().code() == 27) {
            panel().key(Key::of(U'i'));
            if (!last_error().empty()) throw Error(last_error());
        }
        if (r.bibliography_filter) replace(panels::bibliotheca(*this, *r.bibliography_filter));
        if (r.notae_filter) replace(panels::notae_catalogue(*this, *r.notae_filter));
    }
    if (r.findings)
        say(Tone::Warn, r.message.empty() ? "A conferência apontou pendências." : r.message);
    else if (!r.message.empty())
        say(Tone::Done, r.message);
    bool viewed = false;
    if (!r.view.empty()) {
        if (r.view_background) {
            if (live_) {
#ifdef __APPLE__
                process::background(r.view_command.empty() ? std::vector<std::string>{"open", r.view} : r.view_command);
#else
                process::background(r.view_command.empty() ? std::vector<std::string>{"xdg-open", r.view}
                                                           : r.view_command);
#endif
            } else
                say(Tone::Info, "Visualizador: " + files::name(r.view));
            viewed = true;
        } else if (r.view_line > 0 && session_) {
            open(panels::reader(*this, files::relative(session_->root, r.view), r.view_line - 1));
            viewed = true;
        } else if (!r.view_command.empty()) {
            if (live_) {
                run_editor(r.view_command, session_ ? session_->root : workspace_.root());
                viewed = true;
            } else
                say(Tone::Info, "Evidência: " + files::name(r.view));
        } else
            viewed = view_file(r.view);
    }
    if (viewed && !r.view_reference.empty()) {
        Context c{workspace_, project, true};
        bib::record_access(c, r.view_reference, r.view);
        // A warning about what opened (a source that is not what came in) stays on the line; the access is recorded
        // either way.
        if (r.message.empty())
            say(Tone::Done, "Consulta registrada; data de acesso web inalterada.");
        else
            say(Tone::Warn, r.message);
    }
    if (!r.edit.empty() && !project.empty()) {
        enter_project(project);
        edit(files::relative(session_->root, r.edit), r.line);
    }
    if (!r.write.empty()) edit_personal(files::relative(workspace_.root(), r.write), r.line);
}

bool App::execute(const Command& command, const Arguments& arguments) {
    bool succeeded = true;
    const bool completed = attempt([&] {
        if (command_busy_) throw Error("Aguarde a operação em andamento.");
        Context context{workspace_, session_ ? session_->id() : "", true};
        if (arguments.has("projeto")) context.project = workspace_.project(arguments.get("projeto")).id;
        // A slow command says so in its registry entry (Course): its own thread, and the message line follows it.
        const bool slow = command.course.background && command.course.background(arguments);
        if (live_ && slow) {
            if (command_worker_.joinable()) command_worker_.join();
            const bool anywhere = text::starts_with(command.name, "backup ");
            auto project = anywhere ? context.project : context.need_project();
            command_busy_ = true;
            command_stop_ = false;
            busy_ = Busy{std::string(command.name), project, iso_now(), command.course.cancellable};
            {
                const std::lock_guard lock(progress_mutex_);
                progress_.reset();
            }
            // The line of the command in course takes the message line: what it does now, as it goes (UI-CMD-011).
            say(Tone::Info, "");
            command_worker_ = std::thread([this, command, arguments, project, workspace = workspace_]() mutable {
                try {
                    Context ctx{workspace, project, true};
                    ctx.stop = &command_stop_;
                    // Each report wakes the loop at most five times a second: the screen shows the last one.
                    ctx.progress = [this](const ProgressReport& report) {
                        {
                            const std::lock_guard lock(progress_mutex_);
                            progress_ = report;
                        }
                        const long long now = milliseconds();
                        if (now - progress_posted_.load() >= 200) {
                            progress_posted_ = now;
                            post([] {});
                        }
                    };
                    Result r = [&] {
                        try {
                            return command.run(ctx, arguments);
                        } catch (const std::exception&) {
                            log::write(log::Level::error, "comando.falhou", command_group(command), command.name);
                            throw;
                        }
                    }();
                    if (const std::string note = unconfirmed_note(); !note.empty()) r.message += " " + note;
                    post([this, project, r] {
                        command_busy_ = false;
                        busy_.reset();
                        attempt([&] {
                            if (!project.empty() && session_ && session_->id() == project)
                                finish_command(r, project);
                            else if (r.failed())
                                say(Tone::Error, r.message.empty() ? "A operação terminou com erro." : r.message);
                            else if (r.findings)
                                say(Tone::Warn, r.message.empty() ? "A conferência apontou pendências." : r.message);
                            else
                                say(Tone::Done, r.message);
                            if (!r.changed) panel().refresh();
                        });
                    });
                } catch (const std::exception& e) {
                    post([this, reason = std::string(e.what())] {
                        command_busy_ = false;
                        busy_.reset();
                        attempt([&] { panel().refresh(); });
                        say(Tone::Error, reason);
                    });
                }
            });
        } else {
            auto r = [&] {
                try {
                    return command.run(context, arguments);
                } catch (const std::exception&) {
                    log::write(log::Level::error, "comando.falhou", command_group(command), command.name);
                    throw;
                }
            }();
            if (const std::string note = unconfirmed_note(); !note.empty()) r.message += " " + note;
            finish_command(r, context.project);
            succeeded = !r.failed();
        }
    });
    return completed && succeeded;
}

bool App::cancel_busy() {
    if (!busy_ || !busy_->cancellable) return false;
    command_stop_ = true;
    return true;
}

std::optional<ProgressReport> App::progress() const {
    const std::lock_guard lock(progress_mutex_);
    return progress_;
}

bool App::view_file(const std::string& file) {
    if (session_ && !text::starts_with(file, "https://") && !text::starts_with(file, "http://") && is_text(file)) {
        open(panels::reader(*this, files::relative(session_->root, file)));
        return true;
    }
    if (!live_) {
        say(Tone::Info, "Fonte: " + files::name(file));
        return false;
    }
    run_editor({"xdg-open", file}, session_ ? session_->root : workspace_.root());
    return true;
}

// ---------------------------------------------------------------- editor

void App::run_editor(const std::vector<std::string>& argv, const std::string& directory, bool personal) {
    if (sketch_) {  // studium tela: a screen drawn as text has no terminal to lend
        say(Tone::Info, "Na tela em texto, o editor não abre: " + files::name(argv.back()) + ".");
        return;
    }
    if (process::which(argv[0]).empty())
        throw Error("Editor não encontrado: " + argv[0] + ". Altere em Configurações ou use: editor define \"nvim\"");
    const bool mouse = workspace_.setting("mouse", "sim") == "sim";
    char self[4096];
    const ssize_t length = ::readlink("/proc/self/exe", self, sizeof self - 1);
    process::Environment environment = {{"STUDIUM_PROJETO", session_ && !personal ? session_->id() : ""},
                                        {"STUDIUM_HOME", workspace_.root()}};
    if (length > 0) environment.emplace_back("STUDIUM_BIN", std::string(self, static_cast<size_t>(length)));
    if (live_) terminal_.leave();
    const int code = process::foreground(argv, directory, environment);
    if (live_) terminal_.enter(mouse);
    if (code != 0) throw Error("O editor terminou com o código " + std::to_string(code) + ".");
}

// A file of the Diarium: no project, no version, no history. The diary is only its author's.
void App::edit_personal(const std::string& relative, int line) {
    if (command_busy_) {
        say(Tone::Warn, "Aguarde a operação.");
        return;
    }
    attempt([&] {
        if (!diarium::entry_path(relative) &&
            relative != std::string(diarium::kFolder) + "/" + std::string(Agenda::kFile))
            throw Error("Fora do diário: " + relative + ".");
        const std::string path = files::safe(workspace_.root(), relative);
        if (!files::is_file(path)) throw Error("Entrada ausente: " + relative + ".");
        run_editor(editors::open_command(workspace_.editor_command(), path, line), diarium::folder(workspace_), true);
        stack_.back()->refresh();
    });
}

void App::edit(const std::string& relative, int line) {
    if (!session_) return;
    if (command_busy_) {
        say(Tone::Warn, "Aguarde a operação.");
        return;
    }
    attempt([&] {
        const std::string path = workspace_.document_path(session_->id(), relative);
        const auto mark = [&](const std::string& file) {
            const auto s = files::stat(files::join(session_->root, file));
            return s ? std::pair(s->modified, s->size) : std::pair(0LL, uintmax_t{0});
        };
        History before(session_->root);
        before.load(1);
        std::map<std::string, std::pair<long long, uintmax_t>> waiting;
        for (const Pending& p : before.pending()) waiting[p.path] = mark(p.path);
        const std::string content = files::read(path);
        run_editor(editors::open_command(workspace_.editor_command(), path, line), session_->root);

        // Only what changed during this editing session becomes a version;
        // earlier pending work keeps waiting for an explicit record.
        History after(session_->root);
        after.load(1);
        std::vector<std::string> changed;
        for (const Pending& p : after.pending()) {
            const auto known = waiting.find(p.path);
            const bool touched = p.path == relative ? files::read(path) != content
                                                    : known == waiting.end() || known->second != mark(p.path);
            if (touched) changed.push_back(p.path);
        }
        if (files::read(path) != content) {
            auto notes = notae::note_edited(session_->root, relative);
            changed.insert(changed.end(), notes.begin(), notes.end());
            auto linked = bib::note_edited(session_->root, relative);
            changed.insert(changed.end(), linked.begin(), linked.end());
        }
        if (changed.empty()) {
            refresh();
            return;
        }
        const std::string module =
            relative.find('/') == std::string::npos ? "Projeto" : relative.substr(0, relative.find('/'));
        record(module + ": edição de " + document_title(path), changed);
        say(Tone::Done, "Edição registrada: " + files::name(relative) + ".");
    });
}

}  // namespace studium
