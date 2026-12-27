#include "app/app.hpp"
#include "app/sessao.hpp"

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

constexpr int kMinimumWidth = 72;
constexpr int kMinimumHeight = 20;
constexpr int kHeaderHeight = 2;
constexpr int kFooterHeight = 4;  // message, command, keys, status
constexpr int kAiryHeight = 32;   // from this height on, a blank line separates the body from the frame

std::string panel_code(int code) {
    char out[8];
    std::snprintf(out, sizeof out, "STU%03d", code);
    return out;
}

long long milliseconds() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// The commands that read Context::stop between their steps and stop without changing anything (STU010, x).
bool cancellable(std::string_view name) {
    static constexpr std::string_view names[] = {"memoria ajusta",
                                                 "backup cria",
                                                 "backup verifica",
                                                 "backup restaura",
                                                 "scriptorium exemplaria importa",
                                                 "scriptorium exemplaria exporta",
                                                 "scriptorium exemplaria confere",
                                                 "scriptorium exportar-manuscrito",
                                                 "scriptorium composicao previa",
                                                 "scriptorium edicao congela",
                                                 "scriptorium edicao confere",
                                                 "scriptorium edicao abre"};
    return std::find(std::begin(names), std::end(names), name) != std::end(names);
}

}  // namespace

App::App(Workspace workspace) : workspace_(std::move(workspace)), launcher_(*this) {
    canvas_.resize(120, 36);
    if (::pipe2(wake_, O_CLOEXEC | O_NONBLOCK) != 0) wake_[0] = wake_[1] = -1;
    // A version recorded while the interface runs never waits for the packing of its history (ORD-011).
    History::deferred = [this](const std::string& root) { maintenance_.request(root); };
}

App::~App() {
    History::deferred = nullptr;
    if (command_worker_.joinable()) command_worker_.join();
    if (worker_.joinable()) worker_.join();
    for (const int fd : wake_)
        if (fd >= 0) ::close(fd);
}

// ---------------------------------------------------------------- lifecycle

void App::apply_settings() {
    color_ = detect_color(workspace_.setting("cor", "auto"));
    inherit_background_ = workspace_.setting("fundo", "studium") == "terminal";
    letters_ = workspace_.setting("rodape", "funcao") == "letras";
    use_high_contrast(workspace_.setting("contraste", "normal") == "alto");
    const char* term = std::getenv("TERM");
    keys_ = teclas::Map::load(workspace_.root(), term ? term : "");
    History::pack_threshold = pack_threshold(workspace_);
}

void App::start(std::string_view address) {
    // May be called by a panel (the first configuration): it must outlive its own call.
    for (auto& panel : stack_) retired_.push_back(std::move(panel));
    stack_.clear();
    running_ = true;
    apply_settings();
    if (!workspace_.initialized()) {
        stack_.push_back(panels::settings(*this, true));
        return;
    }
    if (live_) log::start(workspace_.root());  // the tests and `studium tela` record nothing
    stack_.push_back(panels::home(*this));
    if (!address.empty()) attempt([&] { go(address); });
    if (!session_) watch();
    // Without login, the permissions of the system are what keep the workspace its owner's: said once, at the start.
    struct ::stat st {};
    if (::lstat(workspace_.root().c_str(), &st) == 0 && ((st.st_mode & 077) != 0 || st.st_uid != ::getuid()))
        say(Tone::Warn, "A pasta do espaço está aberta a outros usuários do sistema. =025 a protege.");
}

int App::run(std::string_view address) {
    live_ = true;
    const char* const term_variable = std::getenv("TERM");  // read once: the analyzer cannot know two reads agree
    const std::string_view term = term_variable ? term_variable : "";
    use_ascii_glyphs(!terminal_speaks_utf8() || term == "linux" || workspace_.setting("simbolos", "auto") == "ascii");
    // A project kept in the Lixeira past its time goes now, and the first screen says so.
    std::string expired;
    try {
        expired = lixeira::expire(workspace_);
    } catch (const std::exception&) {}
    start(address);
    if (address.empty() && workspace_.initialized() && workspace_.setting("sessao", "retoma") != "inicio") resume();
    if (!expired.empty()) say(Tone::Info, expired);
    if (const std::string wrong = settings::notice(workspace_); !wrong.empty()) say(Tone::Warn, wrong);
    if (const std::string pending = recuperacao::notice(workspace_, true); !pending.empty()) say(Tone::Warn, pending);
    terminal_.enter(workspace_.setting("mouse", "sim") == "sim");
    terminal_.title("Studium");
    // A program that asks the person something only it may read (the passphrase of a key) gets the terminal for
    // that moment: the screen leaves, the program asks, the screen comes back. Studium never sees the answer.
    process::lend_terminal([this](const std::vector<std::string>& argv, std::string_view why) {
        terminal_.leave();
        const std::string line = "\nStudium: " + std::string(why) + ".\n\n";
        ssize_t ignored = ::write(STDERR_FILENO, line.data(), line.size());
        (void)ignored;
        const int code = process::foreground(argv);
        terminal_.enter(workspace_.setting("mouse", "sim") == "sim");  // the whole screen is drawn again
        return code;
    });
    const auto [w, h] = terminal_.size();
    canvas_.resize(w, h);

    bool dirty = true;
    long long refresh_at = 0;  // changes on disk arrive in bursts: one refresh for all of them
    while (running_) {
        if (dirty) {
            draw();
            terminal_.present(canvas_, color_, inherit_background_);
            dirty = false;
        }
        // Idle costs one wake-up per minute, for the clock.
        const std::time_t now = std::time(nullptr);
        int timeout = static_cast<int>(60 - now % 60) * 1000;
        if (refresh_at) timeout = static_cast<int>(std::max<long long>(1, refresh_at - milliseconds()));
        std::vector<int> watched = {wake_[0]};
        if (watcher_.descriptor() >= 0) watched.push_back(watcher_.descriptor());
        const Terminal::Wake wake = terminal_.wait(timeout, watched);
        if (wake.terminate) break;
        if (wake.resized || wake.resumed) {
            const auto [nw, nh] = terminal_.size();
            resize(nw, nh);
            if (wake.resumed) terminal_.forget();
            dirty = true;
        }
        for (const Key& key : wake.keys) {
            route(key);
            retired_.clear();
            dirty = true;
            if (!running_) break;
        }
        for (const int fd : wake.ready) {
            if (fd == wake_[0]) {
                char bytes[64];
                while (::read(wake_[0], bytes, sizeof bytes) > 0) {}
                std::vector<std::function<void()>> actions;
                {
                    const std::lock_guard lock(mutex_);
                    actions.swap(posted_);
                }
                for (const auto& action : actions) action();
                dirty = true;
            } else {
                watcher_.drain();
                // A pause of 90 ms after the last change, but never more than a second after the first one: a
                // stream of changes (a build, a copy) does not hold the screen back.
                const long long now_ms = milliseconds();
                if (!refresh_at) first_change_ = now_ms;
                refresh_at = std::min(now_ms + 90, first_change_ + 1000);
            }
        }
        if (refresh_at && milliseconds() >= refresh_at) {
            refresh_at = 0;
            watch();
            refresh();
            dirty = true;
        }
        if (wake.keys.empty() && wake.ready.empty()) dirty = true;  // the minute turned
    }
    process::lend_terminal({});
    terminal_.leave();
    if (workspace_.initialized()) save_session();
    return 0;
}

void App::save_session() {
    // The deepest screen a session can go back to, and the row chosen there.
    for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
        const int code = (*it)->code();
        if (!sessao::resumable(code)) continue;
        sessao::save(workspace_, {code < 100 || !session_ ? "" : session_->id(), code, (*it)->place()});
        return;
    }
}

void App::resume() {
    std::string problem;
    const std::optional<sessao::State> s = sessao::load(workspace_, &problem);
    if (!s) {
        if (!problem.empty())
            say(Tone::Info, text::upper(problem.substr(0, 1)) + problem.substr(1) + ": começando pelo início.");
        return;
    }
    if (!s->project.empty() && !workspace_.has_project(s->project)) {
        say(Tone::Info, "O projeto em que se parou não está mais aqui: começando pelo início.");
        return;
    }
    char code[8];
    std::snprintf(code, sizeof code, "=%03d", s->code);
    const bool there = attempt([&] {
        if (!s->project.empty()) go(s->project);
        if (s->code != 100 && s->code != 0) go(code);
    });
    if (!there) return;
    if (!s->place.empty() && !panel().restore(s->place))
        say(Tone::Info, "A linha em que se parou não existe mais; o cursor está no início.");
}

void App::resize(int width, int height) {
    canvas_.resize(width, height);
    last_click_time_ = 0;
    if (!stack_.empty() && (panel().code() == 128 || panel().code() == 144 || panel().code() == 145))
        attempt([&] { panel().refresh(); });
}

void App::press(const Key& key) {
    route(key);
    retired_.clear();
}

const Canvas& App::frame() {
    draw();
    return canvas_;
}

void App::post(std::function<void()> action) {
    {
        const std::lock_guard lock(mutex_);
        posted_.push_back(std::move(action));
    }
    const char byte = 1;
    (void)!::write(wake_[1], &byte, 1);
}

// ---------------------------------------------------------------- project

void App::watch() {
    if (!live_) return;
    if (session_)
        watcher_.watch(session_->root, true);
    else
        watcher_.watch(files::join(workspace_.root(), "Proiecta"), false);
    // Said once for each reason: the screens do not claim to be up to date when they cannot be.
    if (const std::string& why = watcher_.degraded(); !why.empty() && why != told_degraded_) {
        told_degraded_ = why;
        say(Tone::Warn, "As telas podem não se atualizar sozinhas: " + why + ". Tecle r para atualizar.");
    }
}

void App::enter_project(std::string_view id) {
    if (session_ && session_->id() == id) return;
    Context c{workspace_, std::string(id), true};
    investigatio::synchronize(c);
    auto next = std::make_unique<Session>(workspace_, id);
    leave_project();
    while (stack_.size() > 1) {
        retired_.push_back(std::move(stack_.back()));
        stack_.pop_back();
    }
    session_ = std::move(next);
    watch();
    load_history();
    stack_.push_back(panels::overview(*this));
    if (live_ && terminal_.active()) terminal_.title("Studium: " + session_->project.title);
}

void App::leave_project() {
    if (!session_) return;
    // The history of the project left gets packed, if it has grown loose, by the worker: nobody waits on it.
    if (History::available() && session_->history.active()) maintenance_.request(session_->root);
    session_.reset();
    watch();
    if (live_ && terminal_.active()) terminal_.title("Studium");
}

void App::load_history() {
    if (!session_) return;
    if (!live_) {
        History h(session_->root);
        h.load();
        session_->adopt(std::move(h));
        return;
    }
    if (loading_) {
        load_again_ = true;
        return;
    }
    if (worker_.joinable()) worker_.join();
    loading_ = true;
    worker_ = std::thread([this, root = session_->root, id = session_->id()] {
        auto loaded = std::make_shared<History>(root);
        loaded->load();
        post([this, loaded, id] {
            loading_ = false;
            if (session_ && session_->id() == id) {
                session_->adopt(std::move(*loaded));
                for (const auto& p : stack_) p->refresh();
            }
            if (load_again_ || (session_ && session_->id() != id)) {
                load_again_ = false;
                load_history();
            }
        });
    });
}

void App::refresh() {
    attempt([&] {
        if (session_) {
            Context c{workspace_, session_->id(), true};
            investigatio::synchronize(c);
            session_->reload();
        }
        for (const auto& p : stack_) p->refresh();
    });
    load_history();
}

void App::record(std::string_view message, const std::vector<std::string>& paths) {
    Context context{workspace_, session_ ? session_->id() : "", true};
    attempt([&] { record_change(context, message, paths); });
    refresh();
}

// ---------------------------------------------------------------- navigation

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

void App::open(std::unique_ptr<Panel> next) {
    stack_.push_back(std::move(next));
    // Moving by addresses can go on for days without a step back: the oldest screens above the first two (the
    // start and the project) give way, and the stack, with what each screen holds, never grows without bound.
    while (stack_.size() > kDeepest) {
        retired_.push_back(std::move(stack_[2]));
        stack_.erase(stack_.begin() + 2);
    }
}

void App::replace(std::unique_ptr<Panel> next) {
    retired_.push_back(std::move(stack_.back()));
    stack_.back() = std::move(next);
}

void App::back() {
    if (stack_.size() <= 1) {
        quit();
        return;
    }
    retired_.push_back(std::move(stack_.back()));
    stack_.pop_back();
    if (stack_.size() == 1) leave_project();
    stack_.back()->refresh();
}

void App::go(std::string_view raw) {
    std::string address = text::trim(raw);
    if (!address.empty() && address.back() == ':') {  // "tcc/:" opens the project with the launcher ready
        address.pop_back();
        if (!address.empty()) go(address);
        launcher_.open();
        return;
    }
    while (!address.empty() && address.back() == '/') address.pop_back();
    if (address.empty()) return;

    if (address[0] == '=') {
        go_code(address.substr(1));
        return;
    }

    const std::string word = text::plain(address);
    if (word == "inicio") {
        while (stack_.size() > 1) {
            retired_.push_back(std::move(stack_.back()));
            stack_.pop_back();
        }
        leave_project();
        stack_.back()->refresh();
        return;
    }
    if (word == "novo-projeto") {
        open(panels::new_project(*this));
        return;
    }
    if (word == "configuracoes") {
        open(panels::settings(*this));
        return;
    }
    if (word == "ajuda") {
        open(panels::help(*this, panel().code(), panel().guide()));
        return;
    }
    if (word == "ajuda-tela") {
        open(panels::screen_help(*this, panel().code(), panel().title(), panel().guide(), panel().fields()));
        return;
    }
    if (word == "copias") {
        open(panels::copies(*this));
        return;
    }
    // The Diarium belongs to no project: it opens over the current panel, and F3 returns to it.
    {
        const size_t slash = address.find('/');
        const std::string head = text::plain(address.substr(0, slash));
        const std::string rest = slash == std::string::npos ? "" : address.substr(slash + 1);
        if (head == "diario" && rest.empty()) {
            open(panels::diarium_entries(*this));
            return;
        }
        if (head == "diario-entrada" || head == "diario") {
            std::optional<diarium::Entry> e = rest.empty() ? std::nullopt : diarium::find(workspace_, rest);
            if (rest.empty()) {
                const auto all = diarium::entries(workspace_);
                e = diarium::find(workspace_, today().iso());
                if (!e && !all.empty()) e = all.front();
            }
            if (!e)
                throw Error(rest.empty() ? "Nenhuma entrada no diário. Em STU030, E escreve a página de hoje."
                                         : "Entrada não encontrada: " + rest + ".");
            open(panels::diarium_reader(*this, e->path));
            return;
        }
        if (head == "diario-nova") {
            const auto day = rest.empty() ? std::optional<Date>(today()) : diarium::day(rest, today());
            if (!day) throw Error("Data não reconhecida: " + rest + ".");
            open(panels::diarium_new(*this, day));
            return;
        }
        if (head == "diario-materiais") {
            open(panels::diarium_materials(
                *this, rest.empty() ? "" : diarium::find(workspace_, rest).value_or(diarium::Entry{}).path));
            return;
        }
        if (head == "protecao") {
            open(panels::protection(*this));
            return;
        }
        if (head == "chaves") {
            open(panels::known_keys(*this));
            return;
        }
        if (head == "lixeira") {
            open(panels::trash(*this));
            return;
        }
        if (head == "operacoes") {
            open(panels::operations(*this));
            return;
        }
        if (head == "diagnostico") {
            open(panels::diagnosis(*this));
            return;
        }
        if (head == "agenda-pessoal") {
            open(panels::diarium_agenda(*this));
            return;
        }
        if (head == "diario-levar") {
            std::optional<diarium::Entry> e = diarium::find(workspace_, rest.empty() ? today().iso() : rest);
            if (!e && rest.empty()) {
                const auto all = diarium::entries(workspace_);
                if (!all.empty()) e = all.front();
            }
            if (!e) throw Error("Entrada não encontrada. Escolha uma em =030 e tecle L na leitura.");
            open(panels::diarium_take(*this, e->path));
            return;
        }
    }

    const size_t slash = address.find('/');
    const std::string first = address.substr(0, slash);
    const std::string rest = slash == std::string::npos ? "" : address.substr(slash + 1);
    if (text::slug(first) == first && workspace_.has_project(first)) {
        enter_project(first);
        if (!rest.empty() && rest[0] == '=')
            go(rest);
        else
            go_nearby(rest);
        return;
    }
    go_nearby(address);
}

// A panel code, as in ISPF: =160, or =6 for the module. A panel that shows one thing opens the most natural one:
// the day of today, the newest version, the document last changed.
void App::go_code(const std::string& number) {
    if (number.empty() || number.size() > 3 || number.find_first_not_of("0123456789") != std::string::npos)
        throw Error("Código de painel inválido: =" + number + ".");
    const int n = std::atoi(number.c_str());
    const int code = number.size() == 1 ? 100 + n * 10 : n;
    const PanelName* named = nullptr;
    for (const PanelName& p : panel_names())
        if (p.code == code) named = &p;
    if (named && !named->project) {
        go(named->word);
        return;
    }
    if (code >= 100 && code < 200 && !session_)
        throw Error("O painel " + panel_code(code) + " pertence a um projeto. Abra um projeto primeiro.");
    if (named) {
        go_inside(named->word);
        return;
    }

    if (code == 105) {
        go_inside("projeto.org");
        return;
    }
    if (code == 163) throw Error("STU163 altera uma entrada que já existe. Na agenda, tecle e sobre ela.");
    if (code == 182) {
        const auto& versions = session_->history.versions();
        go_inside(versions.empty() ? "versoes" : "versoes/" + versions.front().id);
        return;
    }
    const int function = code % 10;
    if (code >= 110 && code < 180 && (function == 1 || function == 5)) {
        const int index = code / 10 - 11;
        const std::string name(kModules[static_cast<size_t>(index)].name);
        if (function == 1) {
            go_inside(name);
            open(panels::new_document(*this, index));
            return;
        }
        for (const Document& d : session_->documents)
            if (text::starts_with(d.path, name + "/")) {
                go_inside(d.path);
                return;
            }
        throw Error(name + " ainda não tem documentos. Tecle n para criar o primeiro.");
    }
    throw Error("Painel desconhecido: " + panel_code(code) + ". Consulte a ajuda com F1.");
}

// An exact address or, failing that, the closest name: "qualif" opens the day of "Exame de qualificação".
void App::go_nearby(std::string_view address) {
    std::string reason = "Projeto não encontrado: " + std::string(address) + ".";
    if (session_) {
        try {
            go_inside(address);
            return;
        } catch (const Error& e) {
            reason = e.what();
        }
    }
    int best = 600;
    std::string found;
    for (const Target& t : index_targets(workspace_, session_ ? session_->id() : "")) {
        const int score = std::max(text::fuzzy(address, t.label), text::fuzzy(address, t.detail) - 50);
        if (score > best) {
            best = score;
            found = t.address;
        }
    }
    // A name found here is opened as it is: if it does not open either, the reason is said, and the search
    // does not start again from what it found (that would never end).
    if (found.empty() || guessing_) throw Error(reason);
    guessing_ = true;
    struct Reset {
        bool& flag;
        ~Reset() { flag = false; }
    } reset{guessing_};
    go(found);
}

// The panel of a code, built from the rest of its address: 112 with "lamport1978". A panel that shows one
// thing and receives no argument opens the most natural one: the first reference, today, the newest version.
std::unique_ptr<Panel> App::build(int code, const std::string& rest) {
    const std::string& project = session_->id();
    switch (code) {
        case 102: return panels::contributions(*this);
        case 103: return panels::record(*this);
        case 107: return panels::project_copy(*this);
        case 108: return panels::roles_of(*this, rest);
        case 110: return panels::bibliotheca(*this);
        case 111: return panels::bib_form(*this);
        case 112:
        case 113:
        case 114: {
            std::string key = rest;
            if (key.empty())
                for (const auto& rec : bib::list(workspace_, project))
                    if (code == 112 || !rec.legacy) {
                        key = rec.key;
                        break;
                    }
            if (key.empty()) throw Error("Crie uma referência na Bibliotheca primeiro.");
            if (code == 112) return panels::bib_detail(*this, key);
            return code == 113 ? panels::bib_form(*this, key) : panels::bib_history(*this, key);
        }
        case 116: return panels::bib_styles(*this);
        case 117: return panels::bib_audit(*this);
        case 118: {                                                  // with a key: a new source of that reference
            if (!rest.empty()) bib::get(workspace_, project, rest);  // says when it does not exist
            return panels::bib_import(*this, rest);
        }
        case 120: return panels::notae_catalogue(*this);
        case 121: return panels::note_form(*this);
        case 122:
        case 123: {
            std::string id = rest;
            if (id.empty())
                for (auto& n : notae::list(workspace_, project))
                    if (!n.legacy) {
                        id = n.id;
                        break;
                    }
            if (id.empty()) throw Error("Crie ou incorpore uma nota primeiro.");
            return code == 122 ? panels::note_detail(*this, id) : panels::note_form(*this, id);
        }
        case 124: return panels::note_history(*this, rest);
        case 126: return panels::note_tasks(*this, rest);
        case 127:
        case 128: {
            std::string id = rest;
            if (id.empty())
                for (auto& n : notae::list(workspace_, project))
                    if (!n.legacy) {
                        id = n.id;
                        break;
                    }
            if (id.empty()) throw Error("Crie ou incorpore uma nota primeiro.");
            return code == 127 ? panels::note_links(*this, id) : panels::note_promotion(*this, id);
        }
        case 130: return panels::investigatio_catalogue(*this);
        case 131: return panels::investigatio_new(*this);
        case 132: return panels::investigatio_detail(*this, rest);
        case 135: return panels::investigatio_diary(*this);
        case 140: return panels::scriptorium_catalogue(*this);
        case 141: return panels::scriptorium_new(*this);
        case 142: return panels::scriptorium_library(*this);
        case 143: return panels::scriptorium_composition(*this, rest.empty() ? "manuscrito" : rest);
        case 147: return panels::scriptorium_works(*this);
        case 148: return panels::scriptorium_authors(*this, rest.empty() ? "manuscrito" : rest);
        case 149: return panels::scriptorium_editorial(*this, rest.empty() ? "manuscrito" : rest);
        case 144:
        case 145: {
            const std::string path = rest.empty() || rest == "principal" ? "@principal" : rest;
            if (path.front() != '@') workspace_.document_path(project, scriptorium::source_path(path));
            return panels::scriptorium_reader(*this, path, code == 144);
        }
        case 146: return panels::scriptorium_export(*this);
        case 150: return panels::memoria_catalogue(*this);
        case 151: return panels::memoria_card_form(*this);
        case 154: return panels::memoria_review(*this, rest);
        case 155: {
            if (!rest.empty() && !session_->deck.find(rest)) throw Error("Cartão não encontrado: " + rest + ".");
            if (session_->deck.cards.empty()) throw Error("Nenhum cartão. Tecle n em STU150 para criar.");
            return panels::memoria_card(*this, rest);
        }
        case 160: return panels::agenda(*this);
        case 164: return panels::agenda_schedule(*this);
        case 165: return panels::agenda_week(*this);
        case 161: {
            const QuickEntry quick = parse_quick_entry(rest, today());
            return panels::entry(*this, {}, quick.date.value_or(today()), quick.title);
        }
        case 162: {
            const auto date = rest.empty() ? std::optional<Date>(today()) : Date::parse(rest, today());
            if (!date) throw Error("Data não reconhecida: " + rest + ".");
            return panels::day(*this, *date);
        }
        case 170: return panels::praesentatio_packages(*this);
        case 171: return panels::praesentatio_form(*this);
        case 172:
        case 175: {
            // Without a name, the package changed last.
            const std::string slug = rest.empty() ? "" : praesentatio::get(session_->root, rest).slug;
            const auto all = slug.empty() ? praesentatio::list(session_->root) : std::vector<praesentatio::Package>{};
            if (slug.empty() && all.empty()) throw Error("Nenhum pacote. Tecle n em STU170 para criar.");
            const std::string chosen = slug.empty() ? all.front().slug : slug;
            return code == 172 ? panels::praesentatio_package(*this, chosen)
                               : panels::praesentatio_preview(*this, chosen);
        }
        case 180: return rest.empty() ? panels::versions(*this) : panels::version(*this, rest);
        case 185: return panels::scriptorium_exemplars(*this, rest.empty() ? "manuscrito" : rest);
        case 184: return panels::scriptorium_editions(*this, rest.empty() ? "manuscrito" : rest);
        case 186: return panels::recent(*this);
        case 190: return panels::search(*this, rest);
        default: break;
    }
    throw Error("Painel desconhecido: " + panel_code(code) + ". Consulte a ajuda com F1.");
}

void App::go_inside(std::string_view address) {
    // The project overview stays right above the home panel; everything else opens over it.
    const auto to_overview = [&] {
        while (stack_.size() > 2) {
            retired_.push_back(std::move(stack_.back()));
            stack_.pop_back();
        }
    };
    const std::string whole(address);
    const size_t slash = whole.find('/');
    const std::string head = text::plain(whole.substr(0, slash));
    const std::string rest = slash == std::string::npos ? "" : whole.substr(slash + 1);

    if (whole.empty() || head == "visao-geral") {
        to_overview();
        stack_.back()->refresh();
        return;
    }
    // A panel of the table, by its word. A module name followed by a path is a directory or a document.
    const bool module_path = !rest.empty() && module_index(head) >= 0;
    for (const PanelName& p : panel_names()) {
        if (!p.project || p.word != head || p.code == 100 || module_path) continue;
        std::unique_ptr<Panel> next = build(p.code, rest);
        to_overview();
        if (p.below) open(build(p.below, ""));
        open(std::move(next));
        return;
    }
    std::unique_ptr<Panel> next;
    if (head == "editar") {
        const Entry* existing = session_->agenda.find(rest);
        if (!existing) throw Error("Entrada não encontrada: " + rest + ".");
        open(panels::entry(*this, *existing, existing->date));  // over the panel it was called from
        return;
    } else if (const int index = module_index(head); index >= 0) {  // "Notae/Acervo", "Scriptorium/x.org"
        const std::string path = std::string(kModules[static_cast<size_t>(index)].name) + "/" + rest;
        if (files::is_directory(files::safe(session_->root, path))) {
            next = panels::module(*this, index, path);
        } else {
            workspace_.document_path(session_->id(), path);
            next = panels::reader(*this, path);
        }
    } else {
        workspace_.document_path(session_->id(), whole);
        next = panels::reader(*this, whole);
    }
    to_overview();
    open(std::move(next));
}

void App::ask(std::string text) { launcher_.open(std::move(text)); }

void App::say(Tone tone, std::string text) {
    tone_ = tone;
    message_ = std::move(text);
}

bool App::attempt(const std::function<void()>& action) {
    try {
        action();
        return true;
    } catch (const std::exception& e) {
        say(Tone::Error, e.what());
        return false;
    }
}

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
        const bool slow =
            ((command.name == "referencia nova" || command.name == "referencia adota") && arguments.has("captura")) ||
            command.name == "referencia atualiza" || command.name == "referencia importa-doi" ||
            command.name == "referencia importa-id" || command.name == "referencia acesso-aberto" ||
            command.name == "referencia completa" || command.name == "referencia extrai" ||
            command.name == "referencia importa-pdf" || command.name == "referencia importa" ||
            (command.name == "referencia estilo instala" && !arguments.has("arquivo")) ||
            (command.name == "referencia exporta" && arguments.word(0) == "csl") ||
            command.name == "scriptorium edicao congela" || command.name == "scriptorium edicao confere" ||
            command.name == "scriptorium edicao abre" || command.name == "scriptorium exportar-manuscrito" ||
            command.name == "scriptorium composicao previa" || command.name == "scriptorium exemplaria importa" ||
            command.name == "scriptorium exemplaria exporta" || command.name == "scriptorium exemplaria confere" ||
            command.name == "scriptorium exemplaria adapta" ||
            (command.name == "investigatio experimento roda" && arguments.has("aguardar")) ||
            ((command.name == "praesentatio publica" || command.name == "praesentatio promove" ||
              command.name == "praesentatio prepara") &&
             arguments.get("formato") != "md" && arguments.get("formato") != "html") ||
            // A backup reads the whole workspace; a passphrase, though, is asked in the terminal, here.
            (command.name == "backup cria" && !arguments.has("senha") && !arguments.has("prever")) ||
            (command.name == "memoria ajusta" && !arguments.has("padrao")) ||
            ((command.name == "backup verifica" || command.name == "backup restaura") &&
             (arguments.has("identidade") || !text::ends_with(arguments.word(0), ".age")) && !arguments.has("prever"));
        if (live_ && slow) {
            if (command_worker_.joinable()) command_worker_.join();
            const bool anywhere = text::starts_with(command.name, "backup ");
            auto project = anywhere ? context.project : context.need_project();
            command_busy_ = true;
            command_stop_ = false;
            busy_ = Busy{std::string(command.name), project, iso_now(), cancellable(command.name)};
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
        launcher_.handle(key);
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
    draw_header(screen);
    const int air = h >= kAiryHeight ? 1 : 0;
    Area body = screen.sub(2, kHeaderHeight + air, w - 4, h - kHeaderHeight - kFooterHeight - 2 * air);
    panel().draw(body);
    draw_footer(screen);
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
