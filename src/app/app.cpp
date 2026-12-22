#include "app/app.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

#include "app/editors.hpp"
#include "core/bibliotheca.hpp"
#include "core/notae.hpp"
#include "core/scriptorium.hpp"
#include "core/investigatio.hpp"
#include "base/files.hpp"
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
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

App::App(Workspace workspace) : workspace_(std::move(workspace)), launcher_(*this) {
    canvas_.resize(120, 36);
    if (::pipe2(wake_, O_CLOEXEC | O_NONBLOCK) != 0) wake_[0] = wake_[1] = -1;
}

App::~App() {
    if (command_worker_.joinable()) command_worker_.join();
    if (worker_.joinable()) worker_.join();
    for (const int fd : wake_) if (fd >= 0) ::close(fd);
}

// ---------------------------------------------------------------- lifecycle

void App::apply_settings() {
    color_ = detect_color(workspace_.setting("cor", "auto"));
    inherit_background_ = workspace_.setting("fundo", "studium") == "terminal";
    letters_ = workspace_.setting("rodape", "funcao") == "letras";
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
    stack_.push_back(panels::home(*this));
    if (!address.empty()) attempt([&] { go(address); });
    if (!session_) watch();
}

int App::run(std::string_view address) {
    live_ = true;
    const std::string_view term = std::getenv("TERM") ? std::getenv("TERM") : "";
    use_ascii_glyphs(!terminal_speaks_utf8() || term == "linux" || workspace_.setting("simbolos", "auto") == "ascii");
    start(address);
    terminal_.enter(workspace_.setting("mouse", "sim") == "sim");
    terminal_.title("Studium");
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
                refresh_at = milliseconds() + 90;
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
    terminal_.leave();
    return 0;
}

void App::resize(int width, int height) { canvas_.resize(width, height); if(!stack_.empty()&&(panel().code()==144||panel().code()==145))attempt([&]{panel().refresh();}); }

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
    if (session_) watcher_.watch(session_->root, true);
    else watcher_.watch(files::join(workspace_.root(), "Proiecta"), false);
}

void App::enter_project(std::string_view id) {
    if (session_ && session_->id() == id) return;
    Context c{workspace_,std::string(id),true}; investigatio::synchronize(c);
    auto next = std::make_unique<Session>(workspace_, id);
    leave_project();
    while (stack_.size() > 1) { retired_.push_back(std::move(stack_.back())); stack_.pop_back(); }
    session_ = std::move(next);
    watch();
    load_history();
    stack_.push_back(panels::overview(*this));
    if (live_ && terminal_.active()) terminal_.title("Studium: " + session_->project.title);
}

void App::leave_project() {
    if (!session_) return;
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
    if (loading_) { load_again_ = true; return; }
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
            if (load_again_ || (session_ && session_->id() != id)) { load_again_ = false; load_history(); }
        });
    });
}

void App::refresh() {
    attempt([&] {
        if (session_) { Context c{workspace_,session_->id(),true}; investigatio::synchronize(c); session_->reload(); }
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

void App::open(std::unique_ptr<Panel> next) { stack_.push_back(std::move(next)); }

void App::replace(std::unique_ptr<Panel> next) {
    retired_.push_back(std::move(stack_.back()));
    stack_.back() = std::move(next);
}

void App::back() {
    if (stack_.size() <= 1) { quit(); return; }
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

    if (address[0] == '=') { go_code(address.substr(1)); return; }

    const std::string word = text::plain(address);
    if (word == "inicio") {
        while (stack_.size() > 1) { retired_.push_back(std::move(stack_.back())); stack_.pop_back(); }
        leave_project();
        stack_.back()->refresh();
        return;
    }
    if (word == "novo-projeto") { open(panels::new_project(*this)); return; }
    if (word == "configuracoes") { open(panels::settings(*this)); return; }
    if (word == "ajuda") { open(panels::help(*this, panel().code(), panel().guide())); return; }

    const size_t slash = address.find('/');
    const std::string first = address.substr(0, slash);
    const std::string rest = slash == std::string::npos ? "" : address.substr(slash + 1);
    if (text::slug(first) == first && workspace_.has_project(first)) {
        enter_project(first);
        if (!rest.empty() && rest[0] == '=') go(rest);
        else go_nearby(rest);
        return;
    }
    go_nearby(address);
}

// A panel code, as in ISPF: =160, or =6 for the module. A panel that shows one thing opens the most natural one:
// the day of today, the newest version, the document last changed.
void App::go_code(const std::string& number) {
    if (number.empty() || number.size() > 3 || number.find_first_not_of("0123456789") != std::string::npos) throw Error("Código de painel inválido: =" + number + ".");
    const int n = std::atoi(number.c_str());
    const int code = number.size() == 1 ? 100 + n * 10 : n;
    const PanelName* named = nullptr;
    for (const PanelName& p : panel_names()) if (p.code == code) named = &p;
    if (named && !named->project) { go(named->word); return; }
    if (code >= 100 && code < 200 && !session_) throw Error("O painel " + panel_code(code) + " pertence a um projeto. Abra um projeto primeiro.");
    if (named) { go_inside(named->word); return; }

    if (code == 105) { go_inside("projeto.org"); return; }
    if (code == 162) { go_inside("dia/" + today().iso()); return; }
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
        if (function == 1) { go_inside(name); open(panels::new_document(*this, index)); return; }
        for (const Document& d : session_->documents) if (text::starts_with(d.path, name + "/")) { go_inside(d.path); return; }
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
        if (score > best) { best = score; found = t.address; }
    }
    if (found.empty()) throw Error(reason);
    go(found);
}

void App::go_inside(std::string_view address) {
    // The project overview stays right above the home panel; everything else opens over it.
    const auto to_overview = [&] {
        while (stack_.size() > 2) { retired_.push_back(std::move(stack_.back())); stack_.pop_back(); }
    };
    const std::string whole(address);
    const size_t slash = whole.find('/');
    const std::string head = text::plain(whole.substr(0, slash));
    const std::string rest = slash == std::string::npos ? "" : whole.substr(slash + 1);

    if (whole.empty() || head == "visao-geral") { to_overview(); stack_.back()->refresh(); return; }
    std::unique_ptr<Panel> next;
    if (head == "ficha") next = panels::record(*this);
    else if (head == "referencia-nova") next = panels::bib_form(*this);
    else if (head == "referencia-estilos") next = panels::bib_styles(*this);
    else if (head == "referencia-auditoria") next = panels::bib_audit(*this);
    else if (head == "referencia" || head == "referencia-alterar" || head == "referencia-historico") {
        auto key = rest;
        if (key.empty()) {
            for (const auto& rec : bib::list(workspace_, session_->id())) {
                if (head == "referencia" || !rec.legacy) { key = rec.key; break; }
            }
        }
        if (key.empty()) throw Error("Crie uma referência na Bibliotheca primeiro.");
        next = head == "referencia" ? panels::bib_detail(*this, key) :
            head == "referencia-alterar" ? panels::bib_form(*this, key) : panels::bib_history(*this,key);
    }
    else if(head=="experimento-novo")next=panels::investigatio_new(*this);
    else if(head=="experimento")next=panels::investigatio_detail(*this,rest);
    else if(head=="diario-cientifico")next=panels::investigatio_diary(*this);
    else if(head=="bibliotecas-redacao")next=panels::scriptorium_library(*this);
    else if(head=="composicao")next=panels::scriptorium_composition(*this);
    else if(head=="exportacao-manuscrito")next=panels::scriptorium_export(*this);
    else if(head=="secao-nova")next=panels::scriptorium_new(*this);
    else if(head=="transcricao"||head=="manuscrito"){
        auto path=rest.empty()||rest=="principal"?"@principal":rest;
        if(path!="@principal")workspace_.document_path(session_->id(),path);next=panels::scriptorium_reader(*this,path,head=="transcricao");
    }
    else if (head=="nota-nova") next=panels::note_form(*this);
    else if (head=="nota-historico") next=panels::note_history(*this,rest);
    else if (head=="nota-tarefas") next=panels::note_tasks(*this,rest);
    else if (head=="nota-ficha"||head=="nota-alterar"){
        auto id=rest;
        if(id.empty())for(auto& n:notae::list(workspace_,session_->id()))if(!n.legacy){id=n.id;break;}
        if(id.empty())throw Error("Crie ou incorpore uma nota primeiro.");
        next=head=="nota-ficha"?panels::note_detail(*this,id):panels::note_form(*this,id);
    }
    else if (head == "versoes") next = rest.empty() ? panels::versions(*this) : panels::version(*this, rest);
    else if (head == "busca") next = panels::search(*this, rest);
    else if (head == "novo-agendamento") {
        const QuickEntry quick = parse_quick_entry(rest, today());
        next = panels::entry(*this, {}, quick.date.value_or(today()), quick.title);
    } else if (head == "editar") {
        const Entry* existing = session_->agenda.find(rest);
        if (!existing) throw Error("Entrada não encontrada: " + rest + ".");
        next = panels::entry(*this, *existing, existing->date);
        open(std::move(next));  // over the panel it was called from
        return;
    } else if (head == "dia") {
        const auto date = Date::parse(rest, today());
        if (!date) throw Error("Data não reconhecida: " + rest + ".");
        next = panels::day(*this, *date);
    } else if (const int index = module_index(head); index >= 0) {
        const std::string name(kModules[static_cast<size_t>(index)].name);
        const std::string path = rest.empty() ? name : name + "/" + rest;
        const std::string full = files::safe(session_->root, path);
        if(name=="Scriptorium"&&rest.empty())next=panels::scriptorium_catalogue(*this);
        else if(name=="Investigatio"&&rest.empty())next=panels::investigatio_catalogue(*this);
        else if (name=="Notae"&&rest.empty()) next=panels::notae_catalogue(*this);
        else if (files::is_directory(full)) {
            next = name == "Agenda" && rest.empty() ? panels::agenda(*this) : name == "Bibliotheca" && rest.empty() ? panels::bibliotheca(*this) : name == "Notae" && rest.empty() ? panels::notae_catalogue(*this) : panels::module(*this, index, path);
        } else {
            workspace_.document_path(session_->id(), path);
            next = panels::reader(*this, path);
        }
    } else {
        workspace_.document_path(session_->id(), whole);
        next = panels::reader(*this, whole);
    }
    to_overview();
    if (text::starts_with(head, "referencia")) {
        open(panels::bibliotheca(*this));
    }else if(text::starts_with(head,"nota-")){open(panels::notae_catalogue(*this));}
    else if(head=="experimento-novo"||head=="experimento"||head=="diario-cientifico"){open(panels::investigatio_catalogue(*this));}
    else if(head=="bibliotecas-redacao"||head=="composicao"||head=="exportacao-manuscrito"||head=="secao-nova"||head=="transcricao"||head=="manuscrito"){open(panels::scriptorium_catalogue(*this));}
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
    return attempt([&] {
        const std::string typed = text::trim(line);
        if (typed.empty()) return;
        if (typed[0] == '=') { go(typed); return; }
        const std::vector<std::string> words = text::words(typed);
        size_t used = 0;
        const Command* command = find_command(words, used);
        if (!command) { go(typed); return; }
        if (command->scope == Scope::Shell) throw Error("Este comando é do shell: studium " + std::string(command->name) + ".");
        const Arguments arguments = parse_arguments(*command, {words.begin() + static_cast<long>(used), words.end()});
        if (!execute(*command, arguments)) throw Error(last_error());
    });
}

void App::finish_command(const Result& r, const std::string& project) {
    if (r.quit) { quit(); return; }
    if (r.changed) { apply_settings(); refresh(); }
    if (!r.open.empty()) {go(r.open);if(r.bibliography_filter)replace(panels::bibliotheca(*this,*r.bibliography_filter));if(r.notae_filter)replace(panels::notae_catalogue(*this,*r.notae_filter));}
    if (!r.message.empty()) say(Tone::Done, r.message);
    bool viewed=false;
    if(!r.view.empty()){
        if(r.view_background){if(live_){
#ifdef __APPLE__
            process::background(r.view_command.empty()?std::vector<std::string>{"open",r.view}:r.view_command);
#else
            process::background(r.view_command.empty()?std::vector<std::string>{"xdg-open",r.view}:r.view_command);
#endif
            }else say(Tone::Info,"Visualizador: "+files::name(r.view));viewed=true;}
        else if(r.view_line>0&&session_){open(panels::reader(*this,files::relative(session_->root,r.view),r.view_line-1));viewed=true;}
        else if(!r.view_command.empty()){if(live_){run_editor(r.view_command,session_?session_->root:workspace_.root());viewed=true;}else say(Tone::Info,"Evidência: "+files::name(r.view));}
        else viewed=view_file(r.view);
    }
    if (viewed && !r.view_reference.empty()) {
        Context c{workspace_,project,true};bib::record_access(c,r.view_reference,r.view);
        say(Tone::Done,"Consulta registrada; data de acesso web inalterada.");
    }
    if (!r.edit.empty() && !project.empty()) {
        enter_project(project);
        edit(files::relative(session_->root, r.edit), r.line);
    }
}

bool App::execute(const Command& command, const Arguments& arguments) {
    return attempt([&] {
        if (command_busy_) throw Error("Aguarde a operação em andamento.");
        Context context{workspace_, session_ ? session_->id() : "", true};
        if (arguments.has("projeto")) context.project = workspace_.project(arguments.get("projeto")).id;
        const bool slow = ((command.name == "referencia nova" || command.name == "referencia adota") && arguments.has("captura")) ||
            command.name == "referencia atualiza" || command.name == "referencia importa-doi" || command.name == "referencia importa-id" || command.name == "referencia acesso-aberto" || command.name == "referencia completa" || command.name == "referencia extrai" || command.name == "referencia importa-pdf" || command.name == "referencia importa" || (command.name == "referencia estilo instala" && !arguments.has("arquivo")) ||
            (command.name == "referencia exporta" && arguments.word(0) == "csl") || command.name=="scriptorium exportar-manuscrito" || (command.name=="investigatio experimento roda" && arguments.has("aguardar"));
        if (live_ && slow) {
            if (command_worker_.joinable()) command_worker_.join();
            auto project = context.need_project();
            command_busy_ = true;
            say(Tone::Info, "Operação em andamento. Aguarde.");
            command_worker_ = std::thread([this, command, arguments, project, workspace = workspace_]() mutable {
                try {
                    Context ctx{workspace, project, true};
                    Result r = command.run(ctx, arguments);
                    post([this, project, r] {
                        command_busy_ = false;
                        attempt([&] {
                            if (session_ && session_->id() == project) finish_command(r, project);
                            else say(Tone::Done, r.message);
                        });
                    });
                } catch (const std::exception& e) {
                    post([this, reason = std::string(e.what())] { command_busy_ = false; say(Tone::Error, reason); });
                }
            });
        } else {
            auto r = command.run(context, arguments);
            finish_command(r, context.project);
        }
    });
}

bool App::view_file(const std::string& file) {
    if (session_ && !text::starts_with(file,"https://") && !text::starts_with(file,"http://") && is_text(file)) {
        open(panels::reader(*this, files::relative(session_->root, file)));
        return true;
    }
    if (!live_) { say(Tone::Info, "Fonte: " + files::name(file)); return false; }
    run_editor({"xdg-open", file}, session_ ? session_->root : workspace_.root());
    return true;
}

// ---------------------------------------------------------------- editor

void App::run_editor(const std::vector<std::string>& argv, const std::string& directory) {
    if (process::which(argv[0]).empty()) throw Error("Editor não encontrado: " + argv[0] + ". Altere em Configurações ou use: editor define \"nvim\"");
    const bool mouse = workspace_.setting("mouse", "sim") == "sim";
    char self[4096];
    const ssize_t length = ::readlink("/proc/self/exe", self, sizeof self - 1);
    process::Environment environment = {{"STUDIUM_PROJETO", session_ ? session_->id() : ""}, {"STUDIUM_HOME", workspace_.root()}};
    if (length > 0) environment.emplace_back("STUDIUM_BIN", std::string(self, static_cast<size_t>(length)));
    if (live_) terminal_.leave();
    const int code = process::foreground(argv, directory, environment);
    if (live_) terminal_.enter(mouse);
    if (code != 0) throw Error("O editor terminou com o código " + std::to_string(code) + ".");
}

void App::edit(const std::string& relative, int line) {
    if (!session_) return;
    if (command_busy_) { say(Tone::Warn, "Aguarde a operação."); return; }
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
            const bool touched = p.path == relative ? files::read(path) != content : known == waiting.end() || known->second != mark(p.path);
            if (touched) changed.push_back(p.path);
        }
        if (files::read(path) != content) {
            auto notes = notae::note_edited(session_->root,relative);
            changed.insert(changed.end(),notes.begin(),notes.end());
            auto linked = bib::note_edited(session_->root, relative);
            changed.insert(changed.end(), linked.begin(), linked.end());
        }
        if (changed.empty()) { refresh(); return; }
        const std::string module = relative.find('/') == std::string::npos ? "Projeto" : relative.substr(0, relative.find('/'));
        record(module + ": edição de " + document_title(path), changed);
        say(Tone::Done, "Edição registrada: " + files::name(relative) + ".");
    });
}

// ---------------------------------------------------------------- input

void App::route(const Key& key) {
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
    if (key.with_ctrl('l')) { terminal_.forget(); refresh(); return; }
    if (key.with_ctrl('z')) { if (live_) terminal_.suspend(); return; }
    message_.clear();
    if (launcher_.active()) { launcher_.handle(key); return; }
    if (session_ && key.with_alt('n') && !panel().typing()) { launcher_.open("notae captura --tipo post-it "); return; }
    if (key.with_alt('x')) { launcher_.open(); return; }
    bool handled = false;
    if (!attempt([&] { handled = panel().key(key); })) return;
    if (!handled && !panel().typing()) attempt([&] { global(key); });
    else if (!handled && (key.is(Key::F1) || key.is(Key::F3))) attempt([&] { global(key); });
}

bool App::global(const Key& key) {
    if (key.is(U':') || key.is(Key::F10)) { launcher_.open(); return true; }
    if (key.is(U'=')) { launcher_.open("="); return true; }
    if (key.is(Key::F1) || key.is(U'?')) { go("ajuda"); return true; }
    if (key.is(Key::F3) || key.is(U'q')) { back(); return true; }
    if (key.is(Key::Escape) || key.with_ctrl('g')) { if (stack_.size() > 1) back(); return true; }
    if (key.with_ctrl('c')) { say(Tone::Info, "Para encerrar: q até a tela inicial, ou o comando sair."); return true; }
    if (key.is(U'r')) { refresh(); say(Tone::Info, "Atualizado."); return true; }
    if (!session_) return false;
    if (key.is(Key::F5)) { go("agenda"); return true; }
    if (key.is(Key::F6) || key.is(U'v')) { launcher_.open("versao registra "); return true; }
    if (key.is(Key::F9) || key.is(U'/')) { open(panels::search(*this)); return true; }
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
        screen.put_center(h / 2, "O Studium precisa de " + std::to_string(kMinimumWidth) + " colunas e " + std::to_string(kMinimumHeight) + " linhas.", {Ink::Text});
        screen.put_center(h / 2 + 1, "Janela atual: " + std::to_string(w) + " por " + std::to_string(h) + ".", {Ink::Muted});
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
    if (session_) screen.put(x, 0, text::clip(session_->id(), w / 4), {Ink::Link});
    screen.put_center(0, text::clip(text::upper(current.title()), w / 2), {Ink::Strong, Ink::Canvas, kBold});
    const Moment now = Moment::now();
    std::string date = w >= 100 ? std::string(weekday_short(now.date.weekday())) + " " + now.date.br() : now.date.br_short();
    screen.put_right(w - 2, 0, date + "  " + now.clock(), {Ink::Label});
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
        const Ink ink = tone_ == Tone::Error ? Ink::Alert : tone_ == Tone::Warn ? Ink::Warn : tone_ == Tone::Done ? Ink::Good : Ink::Label;
        screen.put(2, message_line, text::clip(message_, w - 4), {ink});
    } else {
        screen.put(2, message_line, text::clip(current.help(), w - 4), {Ink::Muted});
    }

    // Function keys: F1=Ajuda  F3=Voltar
    int x = 2;
    static const std::vector<KeyHint> launcher_hints = {{"Enter", "", "Executar"}, {"Tab", "", "Completar"}, {"↑↓", "", "Escolher"}, {"Esc", "", "Cancelar"}};
    for (const KeyHint& hint : launcher_.active() ? launcher_hints : current.hints()) {
        const std::string& name = letters_ && !hint.letter.empty() ? hint.letter : hint.key;
        const int need = text::width(name) + 1 + text::width(hint.label);
        if (x + need > w - 2) break;
        const int from = x;
        x = screen.put(x, h - 2, name, {Ink::Text});
        x = screen.put(x, h - 2, "=", {Ink::Muted});
        x = screen.put(x, h - 2, hint.label, {Ink::Label});
        screen.hit(from, h - 2, need, 1, [this, key = hint.key] { route(Key::parse(key == "Enter" ? "enter" : key == "Esc" ? "esc" : key == "Tab" ? "tab" : key == "Ctrl+S" ? "ctrl+s" : key)); });
        x += 2;
    }

    // Status: where we are, what is not recorded yet, position in the panel.
    screen.put(0, h - 1, text::repeat(" ", w), {Ink::Text, Ink::Band});
    if (session_ && current.code()==144) {
        const int available=std::max(0,w-4-text::width(current.status())-2);
        screen.put(2,h-1,text::clip(session_->id(),available),{Ink::Text,Ink::Band,kBold});
    } else if (session_) {
        int at = screen.put(2, h - 1, session_->id(), {Ink::Text, Ink::Band, kBold}) + 3;
        const History& history = session_->history;
        if (!session_->history_ready) {
            screen.put(at, h - 1, "lendo versões", {Ink::Muted, Ink::Band});
        } else if (!history.active()) {
            screen.put(at, h - 1, "sem histórico", {Ink::Muted, Ink::Band});
        } else {
            at = screen.put(at, h - 1, text::clip(history.branch(), 24), {Ink::Label, Ink::Band}) + 3;
            const long pending = static_cast<long>(history.pending().size());
            if (pending) screen.put(at, h - 1, text::count(pending, "arquivo não registrado", "arquivos não registrados"), {Ink::Warn, Ink::Band});
            else screen.put(at, h - 1, "tudo registrado", {Ink::Muted, Ink::Band});
        }
    } else {
        const int at = screen.put(2, h - 1, "Studium " + std::string(kVersion), {Ink::Text, Ink::Band, kBold}) + 3;
        screen.put(at, h - 1, text::clip(files::shorten(workspace_.root()), w / 2), {Ink::Muted, Ink::Band});
    }
    screen.put_right(w - 2, h - 1, text::clip(launcher_.active() ? "COMANDO" : current.status(), current.code()==144 ? w-8 : w / 3), {Ink::Label, Ink::Band});

    launcher_.draw(screen, h - 3);
}

// ---------------------------------------------------------------- studium tela

Result render_panel(Context& context, const Arguments& a) {
    int width = 120, height = 36;
    const std::string size = a.get("tamanho", "120x36");
    if (std::sscanf(size.c_str(), "%dx%d", &width, &height) != 2 || width < 20 || height < 8 || width > 400 || height > 200) {
        throw Error("Tamanho inválido: " + size + ". Exemplo: 120x36");
    }
    std::string code = a.word(0);
    if (text::starts_with(text::fold(code), "stu")) code = code.substr(3);
    App app(context.workspace);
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
    if (format == "texto") r.text = canvas.text();
    else if (format == "ansi") r.text = canvas.ansi(ColorMode::TrueColor);
    else if (format == "svg") r.text = canvas.svg("Studium, painel " + panel_code(app.panel().code()));
    else throw Error("Formato inválido: " + format + ". Use texto, ansi ou svg.");
    return r;
}

}  // namespace studium
