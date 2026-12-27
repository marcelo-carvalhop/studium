// The application: event loop, panel stack, frame, and the services panels rely on.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "app/commands.hpp"
#include "app/launcher.hpp"
#include "app/manutencao.hpp"
#include "app/teclas.hpp"
#include "app/panel.hpp"
#include "app/session.hpp"
#include "app/watcher.hpp"
#include "term/terminal.hpp"

namespace studium {

// The footer: function keys by number, then the panel's keys; F1 and F3 (or Esc) always present.
// The footer of a panel: F1 and the way back always, Tab and Enter never (they work on every screen), and, with a
// limit, only the first actions the panel lists (docs/DESIGN.md, 8.1). Then as many as fit in `width`.
std::vector<KeyHint> arranged_hints(std::vector<KeyHint> hints, int width, bool letters, bool panel = true,
                                    int limit = 0);
// Keys a panel shows in the footer: four, or all that fit on the screens where work starts (STU000, STU100).
int footer_limit(int code);

enum class Tone { Info, Done, Warn, Error };

class App {
public:
    explicit App(Workspace workspace);
    ~App();

    int run(std::string_view address = {});  // real terminal; returns the exit status

    // Without a terminal: tests, `studium tela`, documentation figures.
    void resize(int width, int height);
    void press(const Key& key);
    const Canvas& frame();
    void start(std::string_view address = {});
    // The session (ORD-007): where the person stopped, kept at the end of run(); resume() goes back there, or says
    // why it could not and stays at the start.
    void save_session();
    void resume();
    void sketch() { sketch_ = true; }  // `studium tela`: an editor would wait for a terminal that is not there

    // ---- services for panels
    Workspace& workspace() { return workspace_; }
    bool in_project() const { return session_ != nullptr; }
    Session& session() { return *session_; }
    Date today() const { return Moment::now().date; }

    void open(std::unique_ptr<Panel> panel);
    void replace(std::unique_ptr<Panel> panel);  // instead of the current one
    void back();
    void go(std::string_view address);  // "tcc/agenda", "=160", "Notae/x.org"
    bool execute(std::string_view line);
    bool execute(const Command& command, const Arguments& arguments);
    bool view_file(const std::string& path);
    void finish_command(const Result& result, const std::string& project);  // a command, as typed; false when it failed
    void ask(std::string text);                                             // opens the command line already filled
    void say(Tone tone, std::string text);
    void edit(const std::string& relative, int line = 0);           // document of the open project
    void edit_personal(const std::string& relative, int line = 0);  // file of the Diarium, relative to the workspace
    void record(std::string_view message, const std::vector<std::string>& paths);
    void refresh();  // reads the project again and redraws
    void quit() { running_ = false; }

    // Runs `action` and shows the reason if it fails. Returns whether it worked.
    bool attempt(const std::function<void()>& action);

    std::string last_error() const { return tone_ == Tone::Error ? message_ : ""; }

    Panel& panel() { return *stack_.back(); }
    int width() const { return canvas_.width(); }
    size_t depth() const { return stack_.size(); }

    // The folder where the last file was chosen (STU118), so that the next choice starts there.
    std::string chosen_folder;

    // The slow command running in the background of the interface, if any (STU010 shows it): it ends by itself,
    // and its result comes to the message line.
    struct Busy {
        std::string command, project, since;  // since: ISO 8601
        bool cancellable = false;             // the command stops in the middle when asked (cancel_busy)
    };
    const std::optional<Busy>& busy() const { return busy_; }
    // Asks the slow command in course to stop; false when there is none, or it cannot stop in the middle.
    bool cancel_busy();
    // The last step the slow command in course reported (UI-CMD-011), if it reported one.
    std::optional<ProgressReport> progress() const;

private:
    bool guessing_ = false;  // go_nearby() is opening what it found
    void draw();
    void draw_header(Area screen);
    void draw_footer(Area screen);
    void route(const Key& key);
    bool global(const Key& key);
    void enter_project(std::string_view id);
    void leave_project();
    void go_code(const std::string& number);
    std::unique_ptr<Panel> build(int code, const std::string& rest);
    void go_inside(std::string_view address);
    void go_nearby(std::string_view address);
    void load_history();
    void post(std::function<void()> action);
    void run_editor(const std::vector<std::string>& argv, const std::string& directory, bool personal = false);
    void apply_settings();
    void watch();

    Workspace workspace_;
    std::unique_ptr<Session> session_;
    std::vector<std::unique_ptr<Panel>> stack_;
    std::vector<std::unique_ptr<Panel>> retired_;  // destroyed only after the current event
    static constexpr size_t kDeepest = 48;         // screens kept for F3; the oldest give way
    Launcher launcher_;
    Terminal terminal_;
    Watcher watcher_;
    long long first_change_ = 0;  // the first change of a stream, for the longest wait before a refresh
    std::string told_degraded_;   // the degradation of the watcher already said
    int failed_drawing_ = -1;     // the code of the screen whose drawing failed, recorded once; -1 for none
    Canvas canvas_;
    ColorMode color_ = ColorMode::TrueColor;
    bool inherit_background_ = false;
    bool letters_ = false;
    bool live_ = false;
    bool sketch_ = false;
    bool running_ = false;
    Tone tone_ = Tone::Info;
    std::string message_;
    Key last_click_;
    long long last_click_time_ = 0;

    std::thread worker_;
    std::thread command_worker_;
    bool command_busy_ = false;
    std::atomic<bool> command_stop_{false};
    std::optional<Busy> busy_;
    mutable std::mutex progress_mutex_;  // the worker writes progress_, the loop reads it to draw
    std::optional<ProgressReport> progress_;
    std::atomic<long long> progress_posted_{0};
    bool loading_ = false;
    bool load_again_ = false;
    std::mutex mutex_;
    std::vector<std::function<void()>> posted_;
    int wake_[2] = {-1, -1};
    teclas::Map keys_;         // the keys of one's own (UX-001), of the profile of this terminal
    Maintenance maintenance_;  // last: the first to go, its job cancelled and waited for
};

Result render_panel(Context& context, const Arguments& arguments);  // studium tela

}  // namespace studium
