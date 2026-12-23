// The "Comando ===>" line: commands, panels, documents, tasks and projects, by any part of the name.
#pragma once
#include <string>
#include <vector>

#include "app/commands.hpp"
#include "ui/widgets.hpp"

namespace studium {

class App;

// Whether a command line typed in the interface may be kept in .studium/historico (UX-003).
bool keep_in_history(const std::string& line);

class Launcher {
public:
    explicit Launcher(App& app) : app_(app) {}

    bool active() const { return active_; }
    void open(std::string text = {});
    void close();
    void handle(const Key& key);
    void draw(Area screen, int line);  // the line itself and, above it, the candidates
    std::string hint() const;          // usage of the command being typed

private:
    struct Candidate {
        std::string kind, label, detail;
        std::string action;       // command line to execute
        bool incomplete = false;  // needs arguments: Enter completes instead of running
        int score = 0;
    };
    void update();
    void accept(const Candidate& c);
    void remember(const std::string& line);
    void forget_if_cleared(const std::string& line);

    App& app_;
    bool active_ = false;
    ui::LineEdit edit_;
    std::vector<Target> targets_;
    std::vector<Candidate> candidates_;
    int selected_ = 0;
    bool chosen_ = false;      // the person moved through the list
    bool completing_ = false;  // the command is known and the list shows its argument
    std::vector<std::string> past_;
    int recall_ = -1;
};

}  // namespace studium
