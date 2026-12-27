// The frame around every panel (DESIGN 5.1): the keys, before the panel and after it, the header, the message and
// command lines, the footer of keys and the status line; and `studium tela`, which draws any screen as text.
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

namespace {

int function_number(const std::string& key) {
    if (key.size() < 2 || key[0] != 'F') return -1;
    for (size_t i = 1; i < key.size(); ++i)
        if (key[i] < '0' || key[i] > '9') return -1;
    return std::atoi(key.c_str() + 1);
}

}  // namespace

// The footer of every panel, in one order (docs/DESIGN.md, 8.1): function keys by number, then the
// panel's own keys as declared. F1 and the way back (F3 or Esc) are always there; when the window is
// narrow, the panel's last keys leave first.
int footer_limit(int code) { return code == 0 || code == 100 ? 0 : 4; }

std::vector<KeyHint> arranged_hints(std::vector<KeyHint> hints, int width, bool letters, bool panel, int limit) {
    std::vector<KeyHint> unique;
    for (KeyHint& h : hints) {
        if (panel && h.key == "Tab") continue;
        if (panel && h.key == "Enter") {
            if (h.letter.empty()) continue;  // the action of the line, on every screen
            h.key = h.letter;                // "s=Ler": the letter that does the same
        }
        if (std::none_of(unique.begin(), unique.end(), [&](const KeyHint& u) { return u.key == h.key; }))
            unique.push_back(std::move(h));
    }
    const auto has = [&](std::string_view key) {
        return std::any_of(unique.begin(), unique.end(), [&](const KeyHint& h) { return h.key == key; });
    };
    if (panel && !has("F1")) unique.push_back({"F1", "?", "Ajuda"});
    if (panel && !has("F3") && !has("Esc")) unique.push_back({"F3", "q", "Voltar"});
    const auto way = [](const KeyHint& h) { return h.key == "F1" || h.key == "F3" || h.key == "Esc"; };
    if (limit > 0) {  // the essential ones, then the first actions in the order the panel gives
        int room = limit - static_cast<int>(std::count_if(unique.begin(), unique.end(), way));
        std::vector<KeyHint> kept;
        for (KeyHint& h : unique)
            if (way(h) || room-- > 0) kept.push_back(std::move(h));
        unique = std::move(kept);
    }
    std::stable_sort(unique.begin(), unique.end(), [](const KeyHint& a, const KeyHint& b) {
        const int x = function_number(a.key), y = function_number(b.key);
        if (y < 0) return x >= 0;
        return x >= 0 && x < y;
    });
    const auto essential = [](const KeyHint& h) { return h.key == "F1" || h.key == "F3" || h.key == "Esc"; };
    const auto need = [&](const KeyHint& h) {
        const std::string& name = letters && !h.letter.empty() ? h.letter : h.key;
        return text::width(name) + 1 + text::width(h.label) + 2;
    };
    int total = 0;
    for (const KeyHint& h : unique) total += need(h);
    for (size_t i = unique.size(); i-- > 0 && total - 2 > width;) {
        if (essential(unique[i])) continue;
        total -= need(unique[i]);
        unique.erase(unique.begin() + static_cast<long>(i));
    }
    return unique;
}

// ---------------------------------------------------------------- input

void App::route(const Key& typed) {
    // A key of one's own becomes its action's function key, except where text is typed (UX-001).
    const bool typing = launcher_.active() || (!stack_.empty() && panel().typing());
    const Key key = typing ? typed : keys_.translate(typed);
    // No hidden form, command line or pending destructive operation may receive keys.
    if (canvas_.width() < kMinimumWidth || canvas_.height() < kMinimumHeight) {
        if (typed.with_ctrl('z') && live_)
            terminal_.suspend();
        else if (typed.is(Key::F3) || typed.is(U'q'))
            quit();
        return;
    }
    if (key.code == Key::Click) {
        const long long now = milliseconds();
        const bool twice = now - last_click_time_ < 400 && last_click_.x == key.x && last_click_.y == key.y;
        last_click_ = key;
        last_click_time_ = twice ? 0 : now;
        for (auto it = canvas_.hits.rbegin(); it != canvas_.hits.rend(); ++it) {
            if (!it->area.contains(key.x, key.y)) continue;
            const auto action = it->action;
            attempt(action);
            if (twice && !launcher_.active()) route(Key::of(Key::Enter));
            return;
        }
        return;
    }
    if (key.with_ctrl('l')) {
        terminal_.forget();
        refresh();
        return;
    }
    if (key.with_ctrl('z')) {
        if (live_) terminal_.suspend();
        return;
    }
    message_.clear();
    if (launcher_.active()) {
        attempt([&] { launcher_.handle(key); });
        return;
    }
    if (session_ && panel().code() >= 100 && key.with_alt('n') && !panel().typing()) {
        // A capture knows where it came from (NOT-007): the reference chosen in the Bibliotheca, the text chosen
        // in the Scriptorium. Only what needs no quoting goes on the line.
        const std::string at = panel().place();
        const bool plain = !at.empty() && at.find_first_of(" \"'\\") == std::string::npos;
        std::string line = "notae captura --tipo post-it ";
        if (plain && panel().code() == 110) line += "--referencia " + at + " ";
        if (plain && panel().code() == 140) line += "--origem " + at + " ";
        launcher_.open(line);
        return;
    }
    if (key.with_alt('x')) {
        launcher_.open();
        return;
    }
    // A screen that could not be drawn answers no key: the frame takes them all (F3, Esc, r, the command line).
    if (failed_drawing_ >= 0 && failed_drawing_ == panel().code()) {
        attempt([&] { global(key); });
        return;
    }
    bool handled = false;
    if (!attempt([&] { handled = panel().key(key); })) return;
    if (!handled && !panel().typing())
        attempt([&] { global(key); });
    else if (!handled && (key.is(Key::F1) || key.is(Key::F3)))
        attempt([&] { global(key); });
}

bool App::global(const Key& key) {
    if (key.is(U':') || key.is(Key::F10)) {
        launcher_.open();
        return true;
    }
    if (key.is(U'=')) {
        launcher_.open("=");
        return true;
    }
    if (key.is(Key::F1) || key.is(U'?')) {
        go("ajuda-tela");  // the help of this screen (STU091); F1 there opens the whole reference (STU090)
        return true;
    }
    if (key.is(Key::F3) || key.is(U'q')) {
        back();
        return true;
    }
    if (key.is(Key::Escape) || key.with_ctrl('g')) {
        if (stack_.size() > 1) back();
        return true;
    }
    if (key.with_ctrl('c')) {
        say(Tone::Info, "Para encerrar: q até a tela inicial, ou o comando sair.");
        return true;
    }
    if (key.is(U'r')) {
        refresh();
        say(Tone::Info, "Atualizado.");
        return true;
    }
    // Over a panel of the Diarium, the keys of the project (F5, F6, F9, digits) do nothing.
    if (!session_ || (panel().code() >= 30 && panel().code() < 40)) return false;
    if (key.is(Key::F5)) {
        go("agenda");
        return true;
    }
    if (key.is(Key::F6) || key.is(U'v')) {  // the versions of the project, where a version is registered (F6 again)
        if (panel().code() != 180) open(panels::versions(*this));  // over this screen: F3 comes back here
        return true;
    }
    if (key.is(Key::F9) || key.is(U'/')) {
        open(panels::search(*this));
        return true;
    }
    if (key.code == Key::Char && !key.ctrl && !key.alt && key.ch >= '0' && key.ch <= '7') {
        go("=" + std::string(1, static_cast<char>(key.ch)));
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- frame

void App::draw() {
    canvas_.clear();
    const int w = canvas_.width(), h = canvas_.height();
    Area screen(canvas_, {0, 0, w, h});
    if (w < kMinimumWidth || h < kMinimumHeight) {
        const int top = std::max(0, h / 2 - 2);
        screen.put(0, top,
                   "O Studium precisa de " + std::to_string(kMinimumWidth) + " x " + std::to_string(kMinimumHeight) +
                       ".",
                   {Ink::Strong});
        screen.put(0, top + 1, "Janela atual: " + std::to_string(w) + " x " + std::to_string(h) + ".", {Ink::Label});
        screen.put(0, top + 2, "Amplie a janela para continuar.", {Ink::Text});
        screen.put(0, top + 3, "q/F3=Encerrar", {Ink::Label});
        return;
    }
    try {
        draw_header(screen);
    } catch (const std::exception&) {}  // the code, the title and the clock: the body and the footer still speak
    const int air = h >= kAiryHeight ? 1 : 0;
    Area body = screen.sub(2, kHeaderHeight + air, w - 4, h - kHeaderHeight - kFooterHeight - 2 * air);
    // A screen that fails to draw says so in its own place (DESIGN 5.1): the frame, the command line and F3 go on.
    const size_t hits = canvas_.hits.size();
    try {
        panel().draw(body);
        failed_drawing_ = -1;
    } catch (const std::exception& e) {
        canvas_.hits.erase(canvas_.hits.begin() + static_cast<long>(hits), canvas_.hits.end());
        body.fill(0, 0, body.w(), body.h(), Ink::Canvas);
        body.put(0, 0, text::clip("Esta tela não pôde ser desenhada.", body.w()), {Ink::Alert});
        body.put(0, 1, text::clip(e.what(), body.w()), {Ink::Text});
        body.put(0, 3, text::clip("F3 volta à tela anterior; r a lê de novo.", body.w()), {Ink::Label});
        // Once for each screen that fails, with its code only: the message may hold a title or a path.
        if (failed_drawing_ != panel().code()) {
            failed_drawing_ = panel().code();
            log::write(log::Level::error, "tela.nao_desenhada", "interface", panel_code(failed_drawing_));
        }
    }
    try {
        draw_footer(screen);
    } catch (const std::exception& e) {
        // What the screen gives the footer failed: the message line says so; F3 and the command line stay.
        screen.fill(0, h - kFooterHeight, w, kFooterHeight, Ink::Canvas);
        screen.put(2, h - 4, text::clip("Erro: " + std::string(e.what()), w - 4), {Ink::Alert});
        const int x = screen.put(2, h - 2, "F3", {Ink::Text});
        screen.put(screen.put(x, h - 2, "=", {Ink::Muted}), h - 2, "Voltar", {Ink::Label});
        screen.put(0, h - 1, text::repeat(" ", w), {Ink::Text, Ink::Band});
        launcher_.draw(screen, h - 3);
    }
}

void App::draw_header(Area screen) {
    const int w = screen.w();
    const Panel& current = *stack_.back();
    int x = screen.put(2, 0, panel_code(current.code()), {Ink::Muted}) + 2;
    // A panel of the workspace (STU0xx) shows no project, even over one: the diary and the settings belong to none.
    if (session_ && current.code() >= 100) x = screen.put(x, 0, text::clip(session_->id(), w / 4), {Ink::Link});
    const Moment now = Moment::now();
    const std::string date =
        (w >= 100 ? std::string(weekday_short(now.date.weekday())) + " " + now.date.br() : now.date.br_short()) + "  " +
        now.clock();
    // The title is centred and never touches the project or the clock: two columns of air on each side.
    const int room = 2 * std::max(0, std::min(w / 2 - x - 2, w - 2 - text::width(date) - w / 2 - 2));
    // A module's own panel says what the module holds, beside the Latin name (docs/DESIGN.md, 7.4):
    // "BIBLIOTHECA · FONTES E FICHAMENTOS". The longer description first; when nothing fits, the name alone.
    std::string title = text::upper(current.title());
    const int code = current.code();
    if ((code >= 110 && code <= 170 && code % 10 == 0) || code == 30) {
        // The Diarium is no module of a project, but its list says what it holds in the same way.
        static constexpr Module kDiarium = {"Diarium", "Escrita pessoal", "", "entrada", "entradas"};
        const Module& m = code == 30 ? kDiarium : kModules[size_t(code / 10 - 11)];
        for (const std::string_view said : {m.description, m.label}) {
            const std::string described = title + " " + std::string(glyphs().dot) + " " + text::upper(said);
            if (!said.empty() && text::width(described) <= room) {
                title = described;
                break;
            }
        }
    }
    screen.put_center(0, text::clip(title, room), {Ink::Strong, Ink::Canvas, kBold});
    screen.put_right(w - 2, 0, date, {Ink::Label});
    screen.rule(2, 1, w - 4);
}

void App::draw_footer(Area screen) {
    const int w = screen.w(), h = screen.h();
    Panel& current = panel();

    // Message, or what the current field expects.
    const int message_line = h - 4;
    if (launcher_.active()) {
        screen.put(2, message_line, text::clip(launcher_.hint(), w - 4), {Ink::Label});
    } else if (!message_.empty()) {
        const Ink ink = tone_ == Tone::Error  ? Ink::Alert
                        : tone_ == Tone::Warn ? Ink::Warn
                        : tone_ == Tone::Done ? Ink::Good
                                              : Ink::Label;
        const std::string prefix = tone_ == Tone::Error ? "Erro: " : tone_ == Tone::Warn ? "Aviso: " : "";
        screen.put(2, message_line, text::clip(prefix + message_, w - 4), {ink});
    } else if (busy_) {
        const auto report = progress();
        const std::string step = report ? report->text() : "";
        screen.put(2, message_line,
                   text::clip("Em andamento: " + busy_->command + (step.empty() ? "" : ", " + step) +
                                  (busy_->cancellable ? ". =010 acompanha e cancela." : ". =010 acompanha."),
                              w - 4),
                   {Ink::Label});
    } else {
        screen.put(2, message_line, text::clip(current.help(), w - 4), {Ink::Muted});
    }

    // Function keys: F1=Ajuda  F3=Voltar
    int x = 2;
    const std::vector<KeyHint> launcher_hints = {{"Enter", "", "Executar"},
                                                 {"Tab", "", "Completar"},
                                                 {ascii_glyphs() ? "^v" : "↑↓", "", "Escolher"},
                                                 {"Esc", "", "Cancelar"}};
    for (const KeyHint& hint : arranged_hints(launcher_.active() ? launcher_hints : current.hints(), w - 4, letters_,
                                              !launcher_.active(), footer_limit(current.code()))) {
        // A function key that has a key of one's own shows that one: it is the one that works here.
        const Key function = Key::parse(hint.key);
        const std::string mine = !launcher_.active() && function.code >= Key::F1 && function.code <= Key::F12
                                     ? keys_.shown(function.code)
                                     : std::string();
        const std::string& name = !mine.empty() ? mine : letters_ && !hint.letter.empty() ? hint.letter : hint.key;
        const int need = text::width(name) + 1 + text::width(hint.label);
        const int from = x;
        x = screen.put(x, h - 2, name, {Ink::Text});
        x = screen.put(x, h - 2, "=", {Ink::Muted});
        x = screen.put(x, h - 2, hint.label, {Ink::Label});
        screen.hit(from, h - 2, need, 1, [this, key = hint.key] {
            route(Key::parse(key == "Enter"    ? "enter"
                             : key == "Esc"    ? "esc"
                             : key == "Tab"    ? "tab"
                             : key == "Ctrl+S" ? "ctrl+s"
                                               : key));
        });
        x += 2;
    }

    // Status: where we are, what is not recorded yet, position in the panel.
    screen.put(0, h - 1, text::repeat(" ", w), {Ink::Text, Ink::Band});
    if (session_ && current.code() == 144) {
        const int available = std::max(0, w - 4 - text::width(current.status()) - 2);
        screen.put(2, h - 1, text::clip(session_->id(), available), {Ink::Text, Ink::Band, kBold});
    } else if (session_ && current.code() >= 100) {  // a workspace panel over a project is still the workspace's
        int at = screen.put(2, h - 1, session_->id(), {Ink::Text, Ink::Band, kBold}) + 3;
        const History& history = session_->history;
        if (!session_->history_ready) {
            screen.put(at, h - 1, "lendo versões", {Ink::Muted, Ink::Band});
        } else if (!history.problem().empty()) {  // =180 says why
            screen.put(at, h - 1, "versões ilegíveis", {Ink::Warn, Ink::Band});
        } else if (!history.active()) {
            screen.put(at, h - 1, "sem histórico", {Ink::Muted, Ink::Band});
        } else {
            at = screen.put(at, h - 1, text::clip(history.branch(), 24), {Ink::Label, Ink::Band}) + 3;
            const long pending = static_cast<long>(history.pending().size());
            if (pending)
                screen.put(at, h - 1, text::count(pending, "arquivo não registrado", "arquivos não registrados"),
                           {Ink::Warn, Ink::Band});
            else
                screen.put(at, h - 1, "tudo registrado", {Ink::Muted, Ink::Band});
        }
    } else {
        const int at = screen.put(2, h - 1, "Studium " + std::string(kVersion), {Ink::Text, Ink::Band, kBold}) + 3;
        screen.put(at, h - 1, text::clip(files::shorten(workspace_.root()), w / 2), {Ink::Muted, Ink::Band});
    }
    // A percentage only from a count the command gave (DESIGN 5.1): never an estimate.
    std::string underway = "EM ANDAMENTO (=010)";
    if (const auto report = busy_ ? progress() : std::nullopt; report && report->percent() >= 0)
        underway = "EM ANDAMENTO " + std::to_string(report->percent()) + " % (=010)";
    screen.put_right(w - 2, h - 1,
                     text::clip(launcher_.active() ? "COMANDO"
                                : busy_            ? underway
                                                   : text::trim(current.status()),
                                current.code() == 144 ? w - 8 : w / 3),
                     {Ink::Label, Ink::Band});

    launcher_.draw(screen, h - 3);
}

// ---------------------------------------------------------------- studium tela

Result render_panel(Context& context, const Arguments& a) {
    int width = 120, height = 36;
    const std::string size = a.get("tamanho", "120x36");
    if (std::sscanf(size.c_str(), "%dx%d", &width, &height) != 2 || width < 20 || height < 8 ||
        width > Canvas::max_width || height > Canvas::max_height) {
        throw Error("Tamanho inválido: " + size + ". Exemplo: 120x36");
    }
    std::string code = a.word(0);
    if (text::starts_with(text::fold(code), "stu")) code = code.substr(3);
    App app(context.workspace);
    app.sketch();
    app.resize(width, height);
    app.start(context.project);
    app.frame();
    const bool number = !code.empty() && code.find_first_not_of("0123456789") == std::string::npos;
    app.go(number ? "=" + code : code);
    app.frame();
    for (const std::string& key : text::split(a.get("teclas"), ',')) {
        if (key.empty()) continue;
        if (text::starts_with(key, "texto:")) {
            for (size_t i = 6; i < key.size();) app.press(Key::of(text::decode(key, i)));
        } else {
            app.press(Key::parse(key));
        }
        app.frame();
    }
    const Canvas& canvas = app.frame();
    Result r;
    const std::string format = a.get("formato", "texto");
    if (format == "texto")
        r.text = canvas.text();
    else if (format == "ansi")
        r.text = canvas.ansi(ColorMode::TrueColor);
    else if (format == "svg")
        r.text = canvas.svg("Studium, painel " + panel_code(app.panel().code()));
    else
        throw Error("Formato inválido: " + format + ". Use texto, ansi ou svg.");
    return r;
}

}  // namespace studium
