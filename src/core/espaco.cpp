#include "core/espaco.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <optional>

#include "base/files.hpp"
#include "base/text.hpp"

namespace studium::espaco {

namespace {

constexpr int kDepth = 64;             // deeper than any project; a loop of folders cannot be made without links
constexpr std::size_t kExamples = 12;  // open items named in the report
constexpr std::size_t kListed = 2000;  // leftovers listed; a workspace with more says so in the count

bool ends_with(std::string_view s, std::string_view tail) {
    return s.size() >= tail.size() && s.substr(s.size() - tail.size()) == tail;
}

bool vim_swap(std::string_view name) {  // .texto.org.swp, .swo, ... .swa
    if (name.size() < 6 || name[0] != '.') return false;
    const std::string_view tail = name.substr(name.size() - 4);
    return tail[0] == '.' && tail[1] == 's' && tail[2] == 'w' && tail[3] >= 'a' && tail[3] <= 'p';
}

std::string mode_text(unsigned mode) {
    char out[8];
    std::snprintf(out, sizeof out, "%04o", mode & 07777);
    return out;
}

// One walk over the workspace, by descriptors, never through a link. `visit` sees every entry but "." and "..".
struct Walker {
    int depth = 0;
    template <typename Visit> void walk(int fd, const std::string& rel, Visit& visit) {
        DIR* dir = ::fdopendir(fd);
        if (!dir) {
            ::close(fd);
            return;
        }
        std::vector<std::string> folders;
        while (const dirent* item = ::readdir(dir)) {
            const std::string name = item->d_name;
            if (name == "." || name == "..") continue;
            struct ::stat st {};
            if (::fstatat(::dirfd(dir), name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
            const std::string path = rel.empty() ? name : rel + "/" + name;
            if (visit(::dirfd(dir), name, path, st) && S_ISDIR(st.st_mode)) folders.push_back(name);
        }
        for (const std::string& name : folders) {
            if (depth >= kDepth) break;
            const int sub = ::openat(::dirfd(dir), name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub < 0) continue;
            ++depth;
            walk(sub, rel.empty() ? name : rel + "/" + name, visit);
            --depth;
        }
        ::closedir(dir);
    }
};

int open_root(const Workspace& w) { return ::open(w.root().c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC); }

// What an entry left beside the work is, if it is one.
std::optional<Leftover> classify(int dir, const std::string& name, const std::string& path, const struct ::stat& st) {
    Leftover l;
    l.path = path;
    l.bytes = S_ISREG(st.st_mode) ? static_cast<std::uintmax_t>(st.st_size) : 0;
    l.modified = static_cast<long long>(st.st_mtime);
    if (files::temporary_name(name)) {
        l.kind = Kind::Temporary;
        l.removable = files::stale_temporary(name);
        l.note = l.removable ? "de um Studium que terminou sem limpar" : "de um Studium aberto agora";
        return l;
    }
    if (S_ISLNK(st.st_mode)) {
        char target[1024];
        const ssize_t n = ::readlinkat(dir, name.c_str(), target, sizeof target - 1);
        const std::string to = n > 0 ? std::string(target, static_cast<size_t>(n)) : "";
        if (text::starts_with(name, ".#")) {
            l.kind = Kind::Lock;
            l.note = "o Emacs edita o arquivo, ou fechou sem soltá-lo";
            return l;
        }
        l.kind = Kind::Link;
        l.note = "aponta para " + (to.empty() ? std::string("?") : to) + "; o Studium não segue vínculos";
        return l;
    }
    if (!S_ISREG(st.st_mode)) return std::nullopt;
    if (name.find(".conflito-") != std::string::npos) {
        l.kind = Kind::Conflict;
        l.note = "versão preservada: compare com o original; limpeza automática não permitida";
        return l;
    }
    if (ends_with(name, "~") && name.size() > 1) {
        l.kind = Kind::Backup;
        l.removable = true;
        l.note = "cópia anterior, guardada pelo editor";
        return l;
    }
    if (name.size() > 2 && name.front() == '#' && name.back() == '#') {
        l.kind = Kind::AutoSave;
        // Emacs removes it when the file is saved: one older than the file is left over; a newer one holds
        // changes that were never saved, and recover-this-file brings them back.
        struct ::stat original {};
        const std::string base = name.substr(1, name.size() - 2);
        const bool exists = ::fstatat(dir, base.c_str(), &original, AT_SYMLINK_NOFOLLOW) == 0;
        l.removable = exists && S_ISREG(original.st_mode) && original.st_mtime >= st.st_mtime;
        l.note = l.removable ? "anterior à última gravação" : "possível conteúdo não gravado: M-x recover-this-file";
        return l;
    }
    if (vim_swap(name)) {
        l.kind = Kind::Swap;
        l.note = "o Vim edita o arquivo, ou fechou sem gravar: vim -r recupera";
        return l;
    }
    return std::nullopt;
}

Result report_result(const Report& r) {
    Result out;
    out.heads = {"Tipo", "Caminho", "Tamanho", "Situação"};
    Json items = Json::array();
    for (const Leftover& l : r.leftovers) {
        out.rows.push_back({std::string(label(l.kind)), l.path, l.bytes ? text::size(l.bytes) : "",
                            l.removable ? "removível: " + l.note : l.note});
        items.push(Json::object()
                       .set("tipo", std::string(label(l.kind)))
                       .set("caminho", l.path)
                       .set("bytes", static_cast<long long>(l.bytes))
                       .set("removivel", l.removable)
                       .set("nota", l.note));
    }
    Json open = Json::array();
    for (const std::string& e : r.open_examples) open.push(e);
    out.json = Json::object()
                   .set("espaco", r.root)
                   .set("permissao", mode_text(r.mode))
                   .set("do_dono", r.owner)
                   .set("exposto", r.exposed())
                   .set("arquivos", static_cast<long long>(r.files))
                   .set("pastas", static_cast<long long>(r.folders))
                   .set("bytes", static_cast<long long>(r.bytes))
                   .set("abertos", static_cast<long long>(r.open))
                   .set("exemplos_abertos", open)
                   .set("restos", items)
                   .set("nucleo", r.cores)
                   .set("mascara", mode_text(r.mask));
    std::string m = r.exposed() ? "A pasta do espaço (" + mode_text(r.mode) +
                                      ") está aberta a outros usuários: "
                                      "espaco protege a fecha."
                                : "A pasta do espaço é só do dono (" + mode_text(r.mode) + ").";
    if (r.open && !r.exposed())
        m += " " + text::count(static_cast<long>(r.open), "item dentro dela tem", "itens dentro dela têm") +
             " permissão para outros, que não chegam até ele" + (r.open == 1 ? "" : "s") + ".";
    if (const std::size_t n = r.removable(); n)
        m += " " + text::count(static_cast<long>(n), "resto removível", "restos removíveis") + ": espaco limpa.";
    else if (r.leftovers.empty())
        m += " Nenhum resto de editor nem arquivo temporário.";
    if (r.cores) m += " Um erro grave gravaria a memória do programa em disco (limite de core diferente de 0).";
    out.message = m;
    return out;
}

}  // namespace

std::string_view label(Kind k) {
    switch (k) {
        case Kind::Temporary: return "temporário";
        case Kind::Backup: return "cópia de editor";
        case Kind::AutoSave: return "gravação automática";
        case Kind::Swap: return "troca do Vim";
        case Kind::Lock: return "trava do Emacs";
        case Kind::Link: return "vínculo";
        case Kind::Conflict: return "conflito";
    }
    return "";
}

std::size_t Report::removable() const {
    return static_cast<std::size_t>(
        std::count_if(leftovers.begin(), leftovers.end(), [](const Leftover& l) { return l.removable; }));
}

Report survey(const Workspace& w) {
    Report r;
    r.root = w.root();
    struct ::stat st {};
    if (::lstat(r.root.c_str(), &st) != 0) throw Error("Espaço de trabalho não encontrado: " + r.root + ".");
    if (!S_ISDIR(st.st_mode)) throw Error("O espaço de trabalho não é uma pasta: " + r.root + ".");
    r.mode = static_cast<unsigned>(st.st_mode & 07777);
    r.owner = st.st_uid == ::getuid();
    const mode_t mask = ::umask(077);
    ::umask(mask);
    r.mask = static_cast<unsigned>(mask);
    struct ::rlimit core {};
    r.cores = ::getrlimit(RLIMIT_CORE, &core) == 0 && core.rlim_cur != 0;

    const int fd = open_root(w);
    if (fd < 0) throw Error("Não foi possível ler " + files::shorten(r.root) + ": " + std::strerror(errno) + ".");
    auto visit = [&](int dir, const std::string& name, const std::string& path, const struct ::stat& s) {
        const bool history = path.find("/.git/") != std::string::npos || text::starts_with(path, ".git/");
        if (S_ISDIR(s.st_mode)) ++r.folders;
        if (S_ISREG(s.st_mode)) {
            ++r.files;
            r.bytes += static_cast<std::uintmax_t>(s.st_size);
        }
        if (!S_ISLNK(s.st_mode) && (s.st_mode & 077) != 0) {
            ++r.open;
            if (!history && r.open_examples.size() < kExamples) r.open_examples.push_back(path);
        }
        if (history) return true;  // Git keeps its own house; what it holds is the history itself
        if (const auto l = classify(dir, name, path, s)) {
            if (r.leftovers.size() < kListed) r.leftovers.push_back(*l);
            return false;  // a temporary folder is gone with what it holds
        }
        return true;
    };
    Walker{}.walk(fd, "", visit);
    std::sort(r.leftovers.begin(), r.leftovers.end(),
              [](const Leftover& a, const Leftover& b) { return a.path < b.path; });
    return r;
}

std::size_t protect(const Workspace& w) {
    std::size_t changed = 0;
    if (::chmod(w.root().c_str(), 0700) == 0) ++changed;
    const int fd = open_root(w);
    if (fd < 0) throw Error("Não foi possível ler " + files::shorten(w.root()) + ": " + std::strerror(errno) + ".");
    auto visit = [&](int dir, const std::string& name, const std::string&, const struct ::stat& s) {
        if (S_ISLNK(s.st_mode)) return false;
        if ((s.st_mode & 077) != 0 && (S_ISREG(s.st_mode) || S_ISDIR(s.st_mode))) {
            // Never through a link: glibc refuses one with AT_SYMLINK_NOFOLLOW; where it cannot tell, the
            // entry is opened without following and changed by its descriptor.
            const auto mode = static_cast<mode_t>(s.st_mode & 07700);
            if (::fchmodat(dir, name.c_str(), mode, AT_SYMLINK_NOFOLLOW) == 0) {
                ++changed;
            } else if (errno == ENOTSUP || errno == EOPNOTSUPP) {
                const int one =
                    ::openat(dir, name.c_str(),
                             O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK | (S_ISDIR(s.st_mode) ? O_DIRECTORY : 0));
                if (one >= 0) {
                    struct ::stat again {};
                    if (::fstat(one, &again) == 0 && again.st_ino == s.st_ino && ::fchmod(one, mode) == 0) ++changed;
                    ::close(one);
                }
            }
        }
        return true;
    };
    Walker{}.walk(fd, "", visit);
    return changed;
}

std::vector<Leftover> clean(const Workspace& w, std::optional<Kind> only) {
    std::vector<Leftover> gone;
    for (const Leftover& l : survey(w).leftovers) {
        if (!l.removable || (only && l.kind != *only)) continue;
        const std::string full = files::safe(w.root(), l.path);
        struct ::stat st {};
        if (::lstat(full.c_str(), &st) != 0) continue;
        if (l.kind == Kind::Temporary && S_ISDIR(st.st_mode)) {
            files::remove_tree(full);
        } else if (S_ISREG(st.st_mode)) {
            if (::unlink(full.c_str()) != 0) continue;
        } else {
            continue;
        }
        gone.push_back(l);
    }
    return gone;
}

std::size_t drop_companions(const std::string& path) {
    std::size_t n = 0;
    const std::string folder = files::parent(path), name = files::name(path);
    for (const std::string& other : {path + "~", files::join(folder, "#" + name + "#")}) {
        struct ::stat st {};
        if (::lstat(other.c_str(), &st) == 0 && S_ISREG(st.st_mode) && ::unlink(other.c_str()) == 0) ++n;
    }
    return n;
}

std::vector<Command> commands() {
    return {
        {"espaco verifica",
         "espaco;espaço verifica",
         "",
         "Verifica as permissões do espaço e o que sobrou de editores e de arquivos temporários",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) { return report_result(survey(c.workspace)); },
         {.summary = true}},
        {"espaco protege",
         "espaço protege",
         "",
         "Tira de outros usuários toda permissão dentro do espaço de trabalho",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             const std::size_t n = protect(c.workspace);
             Result r;
             r.message = n <= 1 ? "O espaço já era só do dono. Nada mudou."
                                : text::count(static_cast<long>(n), "item fechado", "itens fechados") +
                                      " a outros usuários. O espaço é só do dono.";
             r.json = Json::object().set("alterados", static_cast<long long>(n));
             r.changed = true;
             return r;
         }},
        {"espaco limpa",
         "espaço limpa",
         "",
         "Remove temporários de processos encerrados e cópias deixadas por editores",
         {{"confirmar", "", "", "remove de fato; sem ela, só lista"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.heads = {"Tipo", "Caminho", "Tamanho"};
             Json items = Json::array();
             const auto list = [&](const Leftover& l) {
                 r.rows.push_back({std::string(label(l.kind)), l.path, l.bytes ? text::size(l.bytes) : ""});
                 items.push(Json::object().set("tipo", std::string(label(l.kind))).set("caminho", l.path));
             };
             if (!a.has("confirmar")) {
                 for (const Leftover& l : survey(c.workspace).leftovers)
                     if (l.removable) list(l);
                 r.message = r.rows.empty() ? "Nada a limpar."
                                            : text::count(static_cast<long>(r.rows.size()), "resto", "restos") +
                                                  " a remover. Nada foi removido: acrescente --confirmar.";
             } else {
                 for (const Leftover& l : clean(c.workspace)) list(l);
                 r.message = r.rows.empty()
                                 ? "Nada a limpar."
                                 : text::count(static_cast<long>(r.rows.size()), "resto removido", "restos removidos") +
                                       ". Trocas do Vim, travas do Emacs e vínculos ficam: só o "
                                       "editor sabe se ainda servem.";
             }
             r.json = Json::object().set("removidos", a.has("confirmar")).set("restos", items);
             r.changed = a.has("confirmar");
             return r;
         },
         {.summary = true}},
    };
}

}  // namespace studium::espaco
