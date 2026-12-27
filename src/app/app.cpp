#include "app/app.hpp"
#include "app/app_interno.hpp"
#include "app/retomada.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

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
                for (const auto& action : actions) attempt(action);  // what a thread hands over fails here, not there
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
        if (!retomada::resumable(code)) continue;
        retomada::save(workspace_, {code < 100 || !session_ ? "" : session_->id(), code, (*it)->place()});
        return;
    }
}

void App::resume() {
    std::string problem;
    const std::optional<retomada::State> s = retomada::load(workspace_, &problem);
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
    if (!there || s->place.empty()) return;
    bool restored = false;
    if (attempt([&] { restored = panel().restore(s->place); }) && !restored)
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
        try {
            h.load();
        } catch (const std::exception& e) {
            h = History::unreadable(session_->root, e.what());
        }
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
        // An exception out of a thread ends the program: what Git could not do becomes the history's problem.
        std::shared_ptr<History> loaded;
        try {
            loaded = std::make_shared<History>(root);
            loaded->load();
        } catch (const std::exception& e) {
            loaded = std::make_shared<History>(History::unreadable(root, e.what()));
        }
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
        case 143: {  // "composicao/artigo", or "composicao/artigo/Scriptorium/metodo.org" with the call chosen
            const size_t slash = rest.find('/');
            const std::string work = rest.substr(0, slash),
                              focus = slash == std::string::npos ? "" : rest.substr(slash + 1);
            return panels::scriptorium_composition(*this, work.empty() ? "manuscrito" : work, focus);
        }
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

}  // namespace studium
