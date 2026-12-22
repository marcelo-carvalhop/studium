#include "app/editors.hpp"

#include <cstdlib>

#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "embedded.hpp"

namespace studium::editors {

namespace {

std::string data_home() {
    const char* x = std::getenv("XDG_DATA_HOME");
    return x && *x ? x : files::join(files::home(), ".local/share");
}

std::string emacs_directory() {  // same order as Emacs itself (startup.el)
    const std::string classic = files::join(files::home(), ".emacs.d");
    if (files::exists(classic) || files::exists(files::join(files::home(), ".emacs")) ||
        files::exists(files::join(files::home(), ".emacs.el")))
        return classic;
    const char* x = std::getenv("XDG_CONFIG_HOME");
    const std::string modern = files::join(x && *x ? x : files::join(files::home(), ".config"), "emacs");
    return files::exists(modern) ? modern : classic;
}

std::string directory(std::string_view name) {
    if (name == "vim") return files::join(files::home(), ".vim/pack/studium/start/studium");
    if (name == "nvim") return files::join(data_home(), "nvim/site/pack/studium/start/studium");
    return files::join(emacs_directory(), "elpa/studium-" + std::string(kVersion));
}

// Neovim receives the Vim files plus its own Lua layer.
std::vector<std::pair<std::string, std::string_view>> contents(std::string_view name) {
    std::vector<std::pair<std::string, std::string_view>> out;
    for (unsigned i = 0; i < embedded::kCount; ++i) {
        const auto& [path, data] = embedded::kFiles[i];
        for (const std::string_view folder : {std::string_view("editors/emacs/"), std::string_view("editors/vim/"),
                                              std::string_view("editors/nvim/")}) {
            if (!text::starts_with(path, folder)) continue;
            const std::string_view owner = folder.substr(8, folder.size() - 9);
            if (owner == name || (owner == "vim" && name == "nvim"))
                out.emplace_back(std::string(path.substr(folder.size())), data);
        }
    }
    return out;
}

void write_tree(const std::string& target, std::string_view name) {
    for (const auto& [relative, data] : contents(name)) {
        const std::string path = files::join(target, relative);
        if (files::read(path) == data) continue;
        files::make_directories(files::parent(path));
        files::write_atomic(path, data, 0644);
    }
}

bool same_tree(const std::string& target, std::string_view name) {
    for (const auto& [relative, data] : contents(name))
        if (files::read(files::join(target, relative)) != data) return false;
    return true;
}

std::string check(std::string_view raw) {
    std::string name = text::plain(raw);
    if (name == "neovim") name = "nvim";
    if (name != "emacs" && name != "vim" && name != "nvim")
        throw Error("Editor desconhecido: " + std::string(raw) + ". Use emacs, vim, nvim ou todos.");
    return name;
}

}  // namespace

std::vector<Status> status() {
    std::vector<Status> out;
    for (const std::string name : {"emacs", "vim", "nvim"}) {
        Status s{name, process::which(name), directory(name), false, false};
        s.installed = files::is_directory(s.directory);
        s.current = s.installed && same_tree(s.directory, name);
        out.push_back(s);
    }
    return out;
}

std::string install(std::string_view raw) {
    const std::string name = check(raw);
    const std::string target = directory(name);
    if (name == "emacs") {  // older versions of the package
        const std::string elpa = files::parent(target);
        for (const files::Entry& e : files::list(elpa)) {
            if (e.directory && !e.link && text::starts_with(e.name, "studium-") && e.name != files::name(target))
                files::remove_tree(files::join(elpa, e.name));
        }
    }
    write_tree(target, name);
    if (name != "emacs") {
        const std::string program = process::which(name);
        if (!program.empty())
            process::capture(
                {program, "-es", "-u", "NONE", "-c", "helptags " + files::join(target, "doc"), "-c", "qa!"});
    }
    return text::pad(name, 6) + " integração instalada em " + files::shorten(target);
}

std::string remove(std::string_view raw) {
    const std::string name = check(raw);
    const std::string target = directory(name);
    if (!files::is_directory(target)) return text::pad(name, 6) + " não havia integração instalada";
    files::remove_tree(target);
    // Directories left empty by the removal: pack/studium/start, pack/studium, pack.
    if (name != "emacs")
        for (std::string up = files::parent(target);
             files::name(up) == "start" || files::name(up) == "studium" || files::name(up) == "pack";
             up = files::parent(up)) {
            if (!files::list(up).empty()) break;
            files::remove_tree(up);
        }
    return text::pad(name, 6) + " integração removida de " + files::shorten(target);
}

std::vector<std::string> open_command(const std::vector<std::string>& editor, const std::string& path, int line) {
    std::vector<std::string> out = editor;
    const std::string program = files::name(editor[0]);
    const std::string at = "+" + std::to_string(line);
    const bool vim = program == "vim" || program == "vi" || program == "nvim" || program == "gvim" ||
                     program == "vim.basic" || program == "vim.gtk3";
    if (vim || program == "emacs") {
        // Not installed: the copy in Studium's own directory is loaded only for this session.
        const std::string name = program == "nvim" ? "nvim" : vim ? "vim" : "emacs";
        if (!files::is_directory(directory(name))) {
            const std::string runtime = files::join(data_home(), "studium/editors/" + name);
            write_tree(runtime, name);
            if (vim) {
                out.push_back("--cmd");
                out.push_back("set runtimepath^=" + runtime + " runtimepath+=" + runtime + "/after");
            } else {
                out.push_back("-L");
                out.push_back(runtime);
                out.push_back("-l");
                out.push_back("studium");
            }
        }
        if (line > 0) out.push_back(at);
        out.push_back(path);
    } else if (line > 0 && (program == "emacsclient" || program == "nano" || program == "kak" || program == "micro")) {
        out.push_back(at);
        out.push_back(path);
    } else if (line > 0 && program == "hx") {
        out.push_back(path + ":" + std::to_string(line));
    } else {
        out.push_back(path);
    }
    return out;
}

}  // namespace studium::editors
