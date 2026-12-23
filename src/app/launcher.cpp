#include "app/launcher.hpp"

#include <algorithm>
#include <set>

#include "app/app.hpp"
#include "app/commands.hpp"
#include "base/files.hpp"
#include "base/text.hpp"

namespace studium {

namespace {

constexpr size_t kMaximum = 9;

std::string history_file(const Workspace& w) { return files::join(w.root(), ".studium/historico"); }

}  // namespace

// What may be kept of a command line (UX-003): the commands whose words are names the Studium gave (an identifier,
// a key, a code, a project, a version) or none; never one with a text of the research or of the person (a title,
// a question, a search, a diary). A line not understood is not kept either.
bool keep_in_history(const std::string& line) {
    static const std::set<std::string_view> safe = {
        "<id>",     "[id]",         "<chave>",      "<cartão>",        "<código>",   "[projeto]", "[endereço]",
        "<pacote>", "<versão>",     "<formato>",    "<norma>",         "<tipo>",     "<data>",    "[data]",
        "<n>",      "<manuscrito>", "[manuscrito]", "<identificador>", "<operação>", "[comando]", "<id|chave>"};
    const auto allowed = [](std::string_view placeholder) {
        if (placeholder.empty()) return true;
        const std::string first(placeholder.substr(0, placeholder.find(' ')));
        return safe.count(first) > 0 || (first.find('|') != std::string::npos && first.find(' ') == std::string::npos);
    };
    const std::vector<std::string> words = text::words(line);
    size_t used = 0;
    const Command* command = words.empty() ? nullptr : find_command(words, used);
    if (!command || text::starts_with(command->name, "diario") || text::starts_with(command->name, "config"))
        return false;
    bool positional = false;
    for (size_t i = used; i < words.size(); ++i) {
        const std::string& w = words[i];
        if (w.size() > 1 && w[0] == '-' && !(w[1] >= '0' && w[1] <= '9')) {
            const std::string name = text::plain(w.substr(w.find_first_not_of('-')));
            if (name == "json" || name == "p" || name == "projeto") {
                if (name != "json") ++i;
                continue;
            }
            const auto option = std::find_if(command->options.begin(), command->options.end(), [&](const Option& o) {
                return o.name == name.substr(0, name.find('=')) || o.alias == name.substr(0, name.find('='));
            });
            if (option == command->options.end()) return false;
            if (option->value.empty()) continue;
            if (!allowed(option->value)) return false;
            if (name.find('=') == std::string::npos) ++i;
            continue;
        }
        positional = true;
    }
    return !positional || allowed(command->arguments);
}

namespace {

// Quotes a value so that it goes through the command parser unchanged.
std::string quoted(const std::string& s) {
    if (s.find_first_of(" \"'\\") == std::string::npos) return s;
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

}  // namespace

void Launcher::open(std::string text) {
    active_ = true;
    edit_.set(std::move(text));
    recall_ = -1;
    targets_ = index_targets(app_.workspace(), app_.in_project() ? app_.session().id() : "");
    if (past_.empty() && app_.workspace().setting("historico_comandos", "filtrado") != "desligado")
        for (const std::string& line : text::lines(files::read(history_file(app_.workspace()))))
            if (keep_in_history(line)) past_.push_back(line);  // a file of 0.15 may hold what is no longer kept
    update();
}

void Launcher::close() {
    active_ = false;
    edit_.set("");
    candidates_.clear();
}

void Launcher::update() {
    candidates_.clear();
    selected_ = 0;
    chosen_ = false;
    const std::string typed = text::trim(edit_.text);
    const auto usable = [](const Command& c) { return c.scope != Scope::Shell; };

    const std::vector<std::string> words = text::words(typed);
    size_t used = 0;
    const Command* command = words.empty() ? nullptr : find_command(words, used);
    const bool complete = command && usable(*command) && (words.size() > used || edit_.text.back() == ' ');
    completing_ = complete;

    if (complete) {
        // The command is known: offer values for its first argument.
        const std::string name = text::join({words.begin(), words.begin() + static_cast<long>(used)}, " ");
        const std::string partial = text::join({words.begin() + static_cast<long>(used), words.end()}, " ");
        const auto offer = [&](std::string kind, std::string label, std::string detail, const std::string& value,
                               bool more) {
            const int score = std::max(text::fuzzy(partial, label), text::fuzzy(partial, detail));
            if (score >= 0)
                candidates_.push_back(
                    {std::move(kind), std::move(label), std::move(detail), name + " " + quoted(value), more, score});
        };
        const std::string_view first = command->arguments.substr(0, command->arguments.find(' '));
        if (first == "<id>" && app_.in_project()) {
            for (const Entry& e : app_.session().agenda.entries()) {
                if (!e.done && words.size() <= used + 1)
                    offer(std::string(kind_label(e.kind)), e.title, e.date.br(), e.id, command->arguments != first);
            }
        } else if (first == "<caminho>" && app_.in_project()) {
            for (const Target& t : targets_)
                if (t.kind == "arquivo") offer(t.kind, t.label, t.detail, t.detail, false);
        } else if (first == "[projeto]") {
            for (const Project& p : app_.workspace().projects()) offer("projeto", p.title, p.id, p.id, false);
        } else if (first == "[endereço]") {
            for (const Target& t : targets_) offer(t.kind, t.label, t.detail, t.address, false);
        }
    } else {
        for (const Command& c : commands()) {
            if (!usable(c) || c.name.front() == '_') continue;
            int score = typed.empty() ? 1 : text::fuzzy(typed, c.name);
            if (score < 0 && !c.aliases.empty()) score = text::fuzzy(typed, c.aliases) - 200;
            if (score < 0 || (typed.empty() && c.name == "ir")) continue;
            if (text::starts_with(c.name, text::plain(typed))) score += 400;
            const std::string label = std::string(c.name) + (c.arguments.empty() ? "" : " " + std::string(c.arguments));
            candidates_.push_back({"comando", label, std::string(c.help), std::string(c.name), c.needs_words(), score});
        }
        if (typed.empty()) {
            // Before anything is typed: what the person was probably about to open.
            int score = 100;
            const auto suggest = [&](std::string kind, std::string label, std::string detail,
                                     const std::string& address) {
                candidates_.push_back(
                    {std::move(kind), std::move(label), std::move(detail), "ir " + quoted(address), false, score--});
            };
            if (app_.in_project()) {
                const Session& s = app_.session();
                for (size_t i = 0; i < std::min<size_t>(3, s.documents.size()); ++i)
                    suggest("arquivo", s.documents[i].title, s.documents[i].path, s.id() + "/" + s.documents[i].path);
                const auto next = s.agenda.upcoming(app_.today());
                for (size_t i = 0; i < std::min<size_t>(2, next.size()); ++i) {
                    suggest(std::string(kind_label(next[i].kind)), next[i].title,
                            ui::situation(next[i], app_.today()).text, s.id() + "/dia/" + next[i].date.iso());
                }
            } else {
                for (const Target& t : targets_)
                    if (t.kind == "projeto") suggest(t.kind, t.label, t.detail, t.address);
            }
        } else {
            for (const Target& t : targets_) {
                const int by_label = text::fuzzy(typed, t.label), by_detail = text::fuzzy(typed, t.detail);
                const int score = std::max(by_label, by_detail - 100) + (t.kind == "painel" ? 450 : 0);
                if (std::max(by_label, by_detail) >= 0)
                    candidates_.push_back({t.kind, t.label, t.detail, "ir " + quoted(t.address), false, score});
            }
            // A weak match is noise when there are strong ones.
            const auto best =
                std::max_element(candidates_.begin(), candidates_.end(),
                                 [](const Candidate& a, const Candidate& b) { return a.score < b.score; });
            if (best != candidates_.end() && best->score > 600)
                std::erase_if(candidates_, [](const Candidate& c) { return c.score < 400; });
        }
    }
    std::stable_sort(candidates_.begin(), candidates_.end(),
                     [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    if (candidates_.size() > 60) candidates_.resize(60);
}

void Launcher::remember(const std::string& line) {
    // The whole line is recalled while the interface runs; the file keeps only what keep_in_history allows.
    std::erase(past_, line);
    past_.push_back(line);
    if (past_.size() > 200) past_.erase(past_.begin(), past_.end() - 200);
    if (app_.workspace().setting("historico_comandos", "filtrado") == "desligado") return;
    std::vector<std::string> kept;
    for (const std::string& l : past_)
        if (keep_in_history(l)) kept.push_back(l);
    const std::string path = history_file(app_.workspace());
    app_.attempt([&] { files::write_replacing(path, kept.empty() ? "" : text::join(kept, "\n") + "\n", 0600); });
}

void Launcher::accept(const Candidate& c) {
    if (c.incomplete) {
        edit_.set(c.action + " ");
        update();
        return;
    }
    const std::string line = c.action;
    close();
    if (!text::starts_with(line, "ir ")) remember(line);
    app_.execute(line);
    forget_if_cleared(line);
}

// After "comandos limpa", what this session recalls goes too: nothing of it is written back.
void Launcher::forget_if_cleared(const std::string& line) {
    size_t used = 0;
    const std::vector<std::string> words = text::words(line);
    const Command* command = words.empty() ? nullptr : find_command(words, used);
    if (command && command->name == "comandos limpa" && !files::exists(history_file(app_.workspace()))) past_.clear();
}

void Launcher::handle(const Key& key) {
    if (key.is(Key::Escape) || key.with_ctrl('g') || key.with_ctrl('c') || key.is(Key::F3)) {
        close();
        return;
    }
    const int last = static_cast<int>(candidates_.size()) - 1;
    if (key.is(Key::Down) || key.with_ctrl('n')) {
        selected_ = std::min(selected_ + 1, std::max(0, last));
        chosen_ = true;
        return;
    }
    if (key.is(Key::Up) || key.with_ctrl('p')) {
        if (selected_ > 0) {
            --selected_;
            chosen_ = true;
            return;
        }
        if (!chosen_ && !past_.empty()) {  // from the first line upwards: previous commands
            recall_ = recall_ < 0 ? static_cast<int>(past_.size()) - 1 : std::max(0, recall_ - 1);
            edit_.set(past_[static_cast<size_t>(recall_)]);
            const int keep = recall_;
            update();
            recall_ = keep;
        }
        return;
    }
    if (key.is(Key::Tab)) {
        if (candidates_.empty()) return;
        const Candidate& c = candidates_[static_cast<size_t>(selected_)];
        edit_.set(c.action + (c.incomplete ? " " : ""));
        update();
        return;
    }
    if (key.is(Key::Backspace) && edit_.text.empty()) {
        close();
        return;
    }
    if (key.is(Key::Enter)) {
        const std::string typed = text::trim(edit_.text);
        if (typed.empty() && !chosen_) {
            close();
            return;
        }
        if (!chosen_) {
            size_t used = 0;
            const std::vector<std::string> words = text::words(typed);
            const Command* command = words.empty() ? nullptr : find_command(words, used);
            const bool ready = command && (words.size() > used || !command->needs_words());
            // "agenda conclui comprar": the argument is part of a name, and the list shows which one.
            const bool exact = std::any_of(candidates_.begin(), candidates_.end(),
                                           [&](const Candidate& c) { return c.action == typed; });
            const bool by_name = completing_ && words.size() > used && !candidates_.empty() && !exact;
            if (typed.front() == '=' || (ready && !by_name)) {
                close();
                remember(typed);
                app_.execute(typed);
                forget_if_cleared(typed);
                return;
            }
        }
        if (!candidates_.empty()) {
            accept(Candidate(candidates_[static_cast<size_t>(selected_)]));
            return;
        }
        close();
        app_.say(Tone::Error, "Nada encontrado para “" + typed + "”. Tecle : e comece a digitar para ver as opções.");
        return;
    }
    if (edit_.handle(key)) {
        recall_ = -1;
        update();
    }
}

std::string Launcher::hint() const {
    const std::vector<std::string> words = text::words(edit_.text);
    size_t used = 0;
    const Command* c = words.empty() ? nullptr : find_command(words, used);
    if (!c)
        return "Digite parte de um comando, painel, documento, tarefa ou projeto. Tab completa, Enter abre, Esc cancela.";
    std::string out = std::string(c->name) + " " + std::string(c->arguments);
    for (const Option& o : c->options)
        out += " [--" + std::string(o.name) + (o.value.empty() ? "" : " " + std::string(o.value)) + "]";
    return out;
}

void Launcher::draw(Area screen, int line) {
    const int width = screen.w() - 4;
    int x = screen.put(2, line, "Comando ", {active_ ? Ink::Text : Ink::Muted});
    x = screen.put(x, line, "===>", {active_ ? Ink::Focus : Ink::Muted, Ink::Canvas, active_ ? kBold : kPlain}) + 1;
    edit_.draw(screen, x, line, width - x + 2, active_, Ink::Strong);
    if (!active_) {
        screen.hit(2, line, width, 1, [this] { open(); });
        return;
    }

    const size_t shown = std::min({candidates_.size(), kMaximum, static_cast<size_t>(std::max(0, line - 4))});
    if (shown == 0) return;
    const size_t first = selected_ >= static_cast<int>(shown) ? static_cast<size_t>(selected_) - shown + 1 : 0;
    const int top = line - 1 - static_cast<int>(shown);  // the message line stays between the list and the command
    screen.sub(0, top - 1, screen.w(), 1).put(0, 0, text::repeat(" ", screen.w()));
    screen.rule(0, top - 1, screen.w());
    const int label_width = std::min(52, width / 2);
    for (size_t i = 0; i < shown; ++i) {
        const Candidate& c = candidates_[first + i];
        const bool current = first + i == static_cast<size_t>(selected_);
        const Ink background = current ? Ink::Selected : Ink::Band;
        const int y = top + static_cast<int>(i);
        screen.put(0, y, text::repeat(" ", screen.w()), {Ink::Text, background});
        screen.put(2, y, text::pad(c.kind, 9), {current ? Ink::Label : Ink::Muted, background});
        screen.put(12, y, text::clip(c.label, label_width), {current ? Ink::Strong : Ink::Text, background});
        screen.put(12 + label_width + 2, y, text::clip(c.detail, width - label_width - 12),
                   {current ? Ink::Label : Ink::Muted, background});
        screen.hit(0, y, screen.w(), 1, [this, index = first + i] { accept(Candidate(candidates_[index])); });
    }
}

}  // namespace studium
