// A workspace in a temporary directory, with a fixed clock: the same input always draws the same screen.
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "app/app.hpp"
#include "app/commands.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "core/agenda.hpp"
#include "core/history.hpp"
#include "core/isolamento.hpp"
#include "core/workspace.hpp"
#include "core/fundacao.hpp"

namespace fixture {

using namespace studium;

inline void clock(const std::string& moment) { ::setenv("STUDIUM_AGORA", moment.c_str(), 1); }

struct Temporary {
    std::string path;
    Temporary() {
        char name[] = "/tmp/studium-teste-XXXXXX";
        path = ::mkdtemp(name);
        ::setenv("TZ", "UTC+3", 1);
        ::tzset();
        ::setenv("GIT_CONFIG_GLOBAL", "/dev/null", 1);
        ::setenv("GIT_CONFIG_SYSTEM", "/dev/null", 1);
        ::unsetenv("STUDIUM_HOME");
        ::unsetenv("STUDIUM_PROJETO");
        ::setenv("STUDIUM_EDITOR", "true", 1);
        // No key of whoever runs the tests: the keys of a test are made in its own folder, when it wants them.
        ::setenv("STUDIUM_SSH", (path + "/ssh").c_str(), 1);
        ::unsetenv("SSH_AUTH_SOCK");
        // And no terminal is ever lent: a test that reaches a passphrase prompt finds none, as a script would.
        process::lend_terminal([](const std::vector<std::string>&, std::string_view) { return -1; });
        // A home of its own: an action reached on the Configuração geral installs the integrations of the
        // editors, and they go here, never into the home of whoever runs the tests. Temporary areas follow it.
        const std::string home = path + "/casa";
        ::mkdir(home.c_str(), 0700);
        ::setenv("HOME", home.c_str(), 1);
        for (const char* xdg :
             {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME", "XDG_RUNTIME_DIR"})
            ::unsetenv(xdg);
        clock("2027-03-22T13:42");
    }
    ~Temporary() { files::remove_tree(path); }
};

// The programs that only some machines have, and that change what a screen says (an editor found or not, the
// Pandoc and LaTeX of an export, a PDF reader): while this lives, they are absent, and the three editors are
// stand-ins that only answer to being found. Every other program on the PATH stays. A reference screen is then
// the same on any machine, the one that keeps the code and the one that checks it.
struct Programs {
    std::string saved;
    explicit Programs(const std::string& folder) {
        const char* path = std::getenv("PATH");
        saved = path ? path : "/usr/local/bin:/usr/bin:/bin";
        const std::string bin = folder + "/programas";
        ::mkdir(bin.c_str(), 0700);
        static const std::set<std::string> optional = {
            "emacs",    "emacsclient",  "vim",     "vi",        "nvim",     "gvim",    "vim.basic",
            "vim.gtk3", "vim.tiny",     "pandoc",  "latexmk",   "pdflatex", "xelatex", "lualatex",
            "typst",    "rsvg-convert", "pdfinfo", "pdftotext", "mpv",      "xreader", "evince"};
        std::set<std::string> taken;
        for (const std::string& dir : text::split(saved, ':')) {
            if (dir.empty() || dir == bin) continue;
            DIR* d = ::opendir(dir.c_str());
            if (!d) continue;
            while (const dirent* e = ::readdir(d)) {
                const std::string name = e->d_name;
                if (name == "." || name == ".." || optional.count(name) || !taken.insert(name).second) continue;
                if (::symlink((dir + "/" + name).c_str(), (bin + "/" + name).c_str()) != 0) taken.erase(name);
            }
            ::closedir(d);
        }
        for (const char* editor : {"emacs", "vim", "nvim"}) {
            const std::string stand_in = bin + "/" + editor;
            files::write_new(stand_in, "#!/bin/sh\nexit 0\n");
            ::chmod(stand_in.c_str(), 0755);
        }
        ::setenv("PATH", bin.c_str(), 1);
    }
    ~Programs() { ::setenv("PATH", saved.c_str(), 1); }
    Programs(const Programs&) = delete;
    Programs& operator=(const Programs&) = delete;
};

// A PATH with only the programs named, each a stand-in that answers --version with a fixed text and passes anything
// else to the real program: the diagnosis of a machine where nothing else is installed, the same on every machine.
struct OnlyPrograms {
    std::string saved;
    OnlyPrograms(const std::string& folder, const std::vector<std::pair<std::string, std::string>>& programs) {
        const char* path = std::getenv("PATH");
        saved = path ? path : "/usr/local/bin:/usr/bin:/bin";
        files::make_directories(folder);
        for (const auto& [name, version] : programs) {
            const std::string real = process::which(name);
            const std::string stand_in = folder + "/" + name;
            files::write_new(stand_in, "#!/bin/sh\nif [ \"$1\" = --version ]; then echo '" + version +
                                           "'; exit 0; fi\nexec '" + real + "' \"$@\"\n");
            ::chmod(stand_in.c_str(), 0755);
        }
        ::setenv("PATH", folder.c_str(), 1);
    }
    ~OnlyPrograms() { ::setenv("PATH", saved.c_str(), 1); }
    OnlyPrograms(const OnlyPrograms&) = delete;
    OnlyPrograms& operator=(const OnlyPrograms&) = delete;
};

// How a test runs an experiment: isolated where Bubblewrap can isolate, in the local profile where it cannot (a
// container without user namespaces, a CI runner without it). The isolation itself is tested where it works.
inline std::map<std::string, std::string, std::less<>> run_options() {
    std::map<std::string, std::string, std::less<>> o = {{"aguardar", "sim"}};
    if (!isolamento::missing().empty()) o["local"] = "sim";
    return o;
}

struct Space : Temporary {
    Workspace ws;
    Space() : ws(path + "/Pesquisa") { ws.init("Marina Duarte", ""); }

    Project simple(const std::string& id = "tcc", const std::string& title = "TCC — CAN FD") {
        Draft d;
        d.title = title;
        d.id = id;
        d.description = "Rede heterogênea";
        return fundacao::create(ws, d);
    }

    // Projects before 1.1 had no explicit-composition marker. Exercise that compatibility deliberately.
    Project simple_legacy() {
        auto p = simple();
        p.raw.erase("composition_explicit");
        ws.save(p);
        return p;
    }

    void touch(const std::string& relative, const std::string& moment) {
        ::setenv("STUDIUM_AGORA", moment.c_str(), 1);
        const Moment m = Moment::now();
        const timespec t{static_cast<time_t>(m.date.days) * 86400 + m.minutes * 60 + 3 * 3600, 0};
        const timespec both[2] = {t, t};
        ::utimensat(AT_FDCWD, files::join(ws.root(), relative).c_str(), both, AT_SYMLINK_NOFOLLOW);
    }

    // The project shown in the reference screens.
    void complete() {
        clock("2027-02-01T09:10");
        ws.configure({{"institution", "Universidade Federal"}, {"programme", "Engenharia Eletrônica"}});
        Draft d;
        d.title = "IoT sobre CAN FD: sincronização lógica em redes veiculares";
        d.id = "tcc";
        d.nature = "tcc";
        d.institution = "Universidade Federal";
        d.programme = "Engenharia Eletrônica";
        d.advisor = "Prof. Dr. Heitor Valadares";
        d.question = "Qual é o menor desvio de relógio que uma rede CAN FD consegue garantir?";
        d.description = "Protocolo de sincronização para sensores veiculares.";
        d.citation = "ABNT";
        d.delivery = Date::from(2027, 6, 30);
        d.milestones = true;
        auto legacy = fundacao::create(ws, d);
        legacy.raw.erase("composition_explicit");  // the reference project predates 1.1
        ws.save(legacy);
        const std::string root = ws.project_path("tcc");
        History history(root);
        history.start("Marina Duarte");
        clock("2027-03-03T22:47");
        ws.new_document("tcc", "Relógios lógicos", "fichamento");
        ws.new_document("tcc", "Fundamentação teórica", "texto");
        history.record("Scriptorium: fundamentação teórica", "Marina Duarte");
        clock("2027-03-18T22:30");
        ws.new_document("tcc", "Arbitragem", "nota");
        const std::string note = root + "/Notae/arbitragem.org";
        std::string text = files::read(note);
        for (int i = 1; i <= 60; ++i)
            text += "O identificador " + std::to_string(i) + " define a prioridade no barramento.\n";
        files::write_atomic(note, text);
        history.record("Notae: arbitragem", "Marina Duarte");
        clock("2027-03-19T17:00");
        Agenda agenda(root);
        agenda.add(
            {EntryKind::Meeting, "Reunião de orientação", Date::from(2027, 3, 24), 14 * 60, "Levar as medições"});
        agenda.add({EntryKind::Task, "Comprar transceptores", Date::from(2027, 3, 19), {}, {}});
        agenda.add({EntryKind::Note, "Usar o carimbo do controlador", Date::from(2027, 3, 22), {}, {}});
        history.record("Agenda: compromissos de março", "Marina Duarte");
        files::write_atomic(note, text + "Conferir a tolerância do cristal.\n");
        clock("2027-01-11T10:00");
        Draft other;
        other.title = "Estudo de probabilidade";
        other.id = "probabilidade";
        other.nature = "livre";
        fundacao::create(ws, other);
        for (const char* project : {"tcc", "probabilidade"})
            for (const Document& document : ws.documents(project)) {
                touch("Proiecta/" + std::string(project) + "/" + document.path, "2027-03-18T22:30");
            }
        for (const char* folder : {"Bibliotheca", "Notae", "Investigatio", "Scriptorium", "Memoria", "Agenda",
                                   "Praesentatio", "Bibliotheca/Fichamentos", "Bibliotheca/Anexos"}) {
            touch(std::string("Proiecta/tcc/") + folder, "2027-03-18T22:30");
        }
        clock("2027-03-22T13:42");
    }
};

// The interface without a terminal: keys in, text out.
struct Screen {
    App app;
    Screen(Workspace ws, int width, int height, const std::string& address = {}) : app(std::move(ws)) {
        app.resize(width, height);
        app.start(address);
        app.frame();
    }
    Screen& press(std::initializer_list<const char*> keys) {
        for (const char* k : keys) {
            app.press(Key::parse(k));
            app.frame();
        }
        return *this;
    }
    Screen& type(std::string_view s) {
        for (size_t i = 0; i < s.size();) app.press(Key::of(text::decode(s, i)));
        app.frame();
        return *this;
    }
    std::string text() { return app.frame().text(); }
    bool shows(std::string_view s) { return text().find(s) != std::string::npos; }
    int code() { return app.panel().code(); }
};

}  // namespace fixture
