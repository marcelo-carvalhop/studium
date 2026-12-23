#include "base/transaction.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <ctime>

#include "base/error.hpp"
#include "base/json.hpp"
#include "base/log.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"

namespace studium {

namespace {

constexpr long long kFormat = 1;

std::string now_iso() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&t, &local);
    char out[32];
    std::strftime(out, sizeof out, "%Y-%m-%dT%H:%M:%S", &local);
    return out;
}

std::string new_id() {
    static std::atomic<int> counter{0};
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&t, &local);
    char moment[32];
    std::strftime(moment, sizeof moment, "%Y%m%d-%H%M%S", &local);
    return std::string(moment) + "-" + std::to_string(static_cast<long>(::getpid())) + "-" + std::to_string(++counter);
}

// The SHA-256 of a file read in pieces, or nullopt when it cannot be read (a missing file is "").
std::optional<std::string> digest(const std::string& path) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return errno == ENOENT ? std::optional<std::string>("") : std::nullopt;
    struct ::stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return std::nullopt;
    }
    Sha256 hash;
    std::string buffer(1 << 16, '\0');
    for (;;) {
        const ssize_t n = ::read(fd, buffer.data(), buffer.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) {
            ::close(fd);
            return std::nullopt;
        }
        if (n == 0) break;
        hash.update(std::string_view(buffer.data(), static_cast<size_t>(n)));
    }
    ::close(fd);
    return hash.hex();
}

// Writes the whole content to a new file, flushed; false with errno on any failure (the file is then removed).
bool write_flushed(const std::string& path, std::string_view content, mode_t mode) {
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    bool ok = true;
    while (ok && !content.empty()) {
        const ssize_t n =
            files::faults::fires(files::faults::Call::write) ? -1 : ::write(fd, content.data(), content.size());
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            if (n == 0) errno = ENOSPC;
            ok = false;
            break;
        }
        content.remove_prefix(static_cast<size_t>(n));
    }
    ok = ok && ::fchmod(fd, mode) == 0 && !files::faults::fires(files::faults::Call::fsync) && ::fsync(fd) == 0;
    const int e = errno;
    ok = (::close(fd) == 0 || errno == EINTR) && ok;
    if (!ok) {
        ::unlink(path.c_str());
        errno = e ? e : errno;
    }
    return ok;
}

// Where the content for a file waits: beside it, so that the rename stays on the same disk, under a name that
// sweep() never collects (it is not a temporary of a process, but part of a journal) and Git ignores (.studium-*).
std::string waiting_name(const std::string& path, const std::string& id, size_t n) {
    return files::join(files::parent(path), ".studium-tx-" + id + "-" + std::to_string(n));
}

Json journal(const std::string& id, const std::string& what, const std::string& scope, const std::string& state,
             const std::string& started, const std::vector<transactions::Target>& targets) {
    Json list = Json::array();
    for (const transactions::Target& t : targets)
        list.push(Json::object()
                      .set("caminho", t.path)
                      .set("existia", t.existed)
                      .set("antes", t.before)
                      .set("depois", t.after)
                      .set("temporario", t.temporary));
    return Json::object()
        .set("formato", kFormat)
        .set("id", id)
        .set("operacao", what)
        .set("escopo", scope)
        .set("estado", state)
        .set("inicio", started)
        .set("processo", static_cast<long long>(::getpid()))
        .set("alvos", list);
}

// A content that could not go in place, kept beside the file it was for.
std::string keep_beside(const std::string& waiting, const std::string& target) {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&t, &local);
    char moment[32];
    std::strftime(moment, sizeof moment, "%Y%m%d-%H%M%S", &local);
    const std::string ext = files::extension(target);
    const std::string base = files::join(files::parent(target), files::stem(target) + ".conflito-" + moment);
    std::string kept = base + ext;
    for (int n = 2; files::exists(kept) || files::is_link(kept); ++n) kept = base + "-" + std::to_string(n) + ext;
    files::rename(waiting, kept);
    return kept;
}

}  // namespace

Transaction::Transaction(std::string what, std::string scope)
    : id_(new_id()), what_(std::move(what)), scope_(std::move(scope)) {}

Transaction::~Transaction() {
    // Before the renames began, the operation is undone here; once they began, its journal is what finishes it.
    if (!done_ && !applying_) {
        for (const Change& c : changes_)
            if (!c.temporary.empty()) ::unlink(c.temporary.c_str());
        if (!journals_.empty()) files::remove_file(files::join(journals_, id_ + ".json"));
    }
    if (lock_fd_ >= 0) {
        ::flock(lock_fd_, LOCK_UN);
        ::close(lock_fd_);
        files::remove_file(lock_);
    }
}

void Transaction::write(const std::string& path, std::string content, const files::Loaded& before,
                        std::optional<unsigned> mode) {
    if (done_) throw Error("Operação já concluída.");
    changes_.push_back({path, std::move(content), before, mode, {}});
}

void Transaction::commit() {
    if (done_ || changes_.empty()) {
        done_ = true;
        return;
    }
    const std::string space = files::workspace_of(changes_.front().path);
    if (space.empty()) throw Error("Operação fora de um espaço de trabalho do Studium: " + changes_.front().path);
    journals_ = transactions::folder(space);
    files::make_directories(journals_);
    // Held while the operation lasts: the system releases it when the process ends, so a journal whose lock can
    // be taken belongs to an operation whose process is gone.
    lock_ = files::join(journals_, id_ + ".lock");
    lock_fd_ = ::open(lock_.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock_fd_ < 0 || ::flock(lock_fd_, LOCK_EX | LOCK_NB) != 0)
        throw Error("Não foi possível começar a operação: " + std::string(std::strerror(errno)) + ".");

    std::vector<transactions::Target> targets;
    for (size_t i = 0; i < changes_.size(); ++i) {
        Change& c = changes_[i];
        c.temporary = waiting_name(c.path, id_, i);
        targets.push_back({c.path, !c.before.missing(), c.before.missing() ? "" : sha256(c.before.bytes),
                           sha256(c.content), c.temporary});
    }
    const std::string started = now_iso();
    const std::string file = files::join(journals_, id_ + ".json");
    files::write_atomic(file, journal(id_, what_, scope_, "preparando", started, targets).dump() + "\n", 0600);
    for (Change& c : changes_) {
        struct ::stat st {};
        const mode_t mode = c.mode                                                     ? static_cast<mode_t>(*c.mode)
                            : ::lstat(c.path.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? (st.st_mode & 0777)
                                                                                       : 0600;
        if (!write_flushed(c.temporary, c.content, mode))
            throw Error("Não foi possível gravar " + files::shorten(c.path) + ": " + std::strerror(errno) +
                        ". Nada foi alterado.");
    }
    {
        // Nothing moves while another Studium checks or moves files in this workspace; a file changed by anyone
        // since it was loaded stops everything here, before the first rename.
        const files::WriteLock writers(changes_.front().path);
        for (const Change& c : changes_) {
            const auto now = files::stamp(c.path);
            const bool same = c.before.missing() ? !now : now && *now == c.before.stamp;
            if (same) continue;
            const files::Loaded again = files::load(c.path, std::max<uintmax_t>(c.before.limit, files::kMaxText));
            if (!c.before.missing() && again.ok() && again.bytes == c.before.bytes) continue;
            throw Error(files::shorten(c.path) + " mudou por fora enquanto o Studium o alterava. Nada foi alterado; "
                                                 "repita a operação.");
        }
        files::write_atomic(file, journal(id_, what_, scope_, "aplicando", started, targets).dump() + "\n", 0600);
        applying_ = true;
        try {
            for (const Change& c : changes_) files::rename(c.temporary, c.path);
        } catch (const Error& e) {
            log::write(log::Level::error, "transacao.interrompida", "transacao", id_, errno);
            throw Error(std::string(e.what()) + " A operação \"" + what_ +
                        "\" ficou pela metade; o que falta está guardado e é concluído por: studium recuperacao "
                        "resolve " +
                        id_ + " --confirmar");
        }
    }
    done_ = true;
    files::remove_file(file);
}

namespace transactions {

std::string folder(const std::string& workspace) { return files::join(workspace, ".studium/transacoes"); }

std::vector<Interrupted> interrupted(const std::string& workspace) {
    std::vector<Interrupted> out;
    const std::string dir = folder(workspace);
    if (!files::is_directory(dir)) return out;
    for (const files::Entry& e : files::list(dir)) {
        if (!e.regular || files::extension(e.name) != ".json") continue;
        Interrupted t;
        t.id = files::stem(e.name);
        try {
            const files::Loaded raw = files::load(files::join(dir, e.name), 4u << 20);
            if (!raw.ok()) throw Error(raw.reason());
            const Json j = Json::parse_strict(raw.bytes);
            if (j.num("formato") != kFormat) throw Error("formato desconhecido");
            t.what = j.str("operacao");
            t.scope = j.str("escopo");
            t.state = j.str("estado");
            t.started = j.str("inicio");
            if (t.state != "preparando" && t.state != "aplicando") throw Error("estado desconhecido: " + t.state);
            const Json* list = j.find("alvos");
            if (!list) throw Error("sem a lista de arquivos");
            for (const Json& a : list->items()) {
                Target target{a.str("caminho"), a.flag("existia"), a.str("antes"), a.str("depois"),
                              a.str("temporario")};
                // Only names this program makes: a journal cannot send a rename anywhere else.
                if (target.path.empty() || target.path.front() != '/' ||
                    files::parent(target.temporary) != files::parent(target.path) ||
                    !text::starts_with(files::name(target.temporary), ".studium-tx-" + t.id + "-"))
                    throw Error("arquivo fora do esperado: " + target.path);
                t.targets.push_back(std::move(target));
            }
        } catch (const std::exception& ex) {
            t.problem = ex.what();
        }
        const std::string lock = files::join(dir, t.id + ".lock");
        const int fd = ::open(lock.c_str(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
        if (fd >= 0) {
            t.active = ::flock(fd, LOCK_EX | LOCK_NB) != 0;
            if (!t.active) ::flock(fd, LOCK_UN);
            ::close(fd);
        }
        out.push_back(std::move(t));
    }
    return out;
}

namespace {

enum class Step { put, already, kept, changed, discard, nothing };

Step step_for(const Interrupted& t, const Target& target) {
    const bool waiting = files::exists(target.temporary);
    if (t.state == "preparando") return waiting ? Step::discard : Step::nothing;
    const auto now = digest(target.path);
    if (!waiting) return now && *now == target.after ? Step::already : Step::changed;
    if (now && *now == target.after) return Step::already;
    if (now && *now == target.before) return Step::put;
    return Step::kept;
}

// What happens to a file, before (`done` false) or after it was done.
std::string sentence(Step s, const Target& target, bool done = false) {
    const std::string f = files::shorten(target.path);
    switch (s) {
        case Step::put:
            return f + (done ? ": recebeu o conteúdo novo." : ": recebe o conteúdo novo, que estava pronto.");
        case Step::already: return f + (done ? ": já tinha o conteúdo novo." : ": já tem o conteúdo novo.");
        case Step::kept: return f + ": mudou depois; o conteúdo novo fica ao lado, num arquivo .conflito.";
        case Step::changed: return f + ": não tem o conteúdo esperado e o novo não está mais disponível; nada muda.";
        case Step::discard:
            return f + (done ? ": continua como estava; o conteúdo preparado foi descartado."
                             : ": continua como estava; o conteúdo preparado é descartado.");
        case Step::nothing: return f + ": continua como estava.";
    }
    return f;
}

}  // namespace

std::vector<std::string> plan(const Interrupted& t) {
    std::vector<std::string> out;
    for (const Target& target : t.targets) out.push_back(sentence(step_for(t, target), target));
    return out;
}

std::vector<std::string> resolve(const std::string& workspace, const std::string& id) {
    for (const Interrupted& t : interrupted(workspace)) {
        if (t.id != id) continue;
        if (t.active) throw Error("A operação " + id + " ainda está em andamento em outro processo do Studium.");
        if (!t.problem.empty())
            throw Error("O registro da operação " + id + " não pôde ser lido (" + t.problem +
                        "). Ele fica como está, em " + files::shorten(folder(workspace)) + ", para ser conferido.");
        const std::string dir = folder(workspace);
        const std::string lock = files::join(dir, id + ".lock");
        const int fd = ::open(lock.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (fd < 0 || ::flock(fd, LOCK_EX | LOCK_NB) != 0) {
            if (fd >= 0) ::close(fd);
            throw Error("A operação " + id + " ainda está em andamento em outro processo do Studium.");
        }
        std::vector<std::string> done;
        const files::WriteLock writers(t.targets.empty() ? dir : t.targets.front().path);
        for (const Target& target : t.targets) {
            const Step s = step_for(t, target);
            if (s == Step::put) files::rename(target.temporary, target.path);
            if (s == Step::discard) files::remove_file(target.temporary);
            std::string line = sentence(s, target, true);
            if (s == Step::kept)
                line = files::shorten(target.path) + ": mudou depois; o conteúdo novo ficou em " +
                       files::shorten(keep_beside(target.temporary, target.path)) + ".";
            done.push_back(line);
        }
        files::remove_file(files::join(dir, id + ".json"));
        ::flock(fd, LOCK_UN);
        ::close(fd);
        files::remove_file(lock);
        log::write(log::Level::info, "transacao.resolvida", "recuperacao", id, 0,
                   "arquivos=" + std::to_string(t.targets.size()));
        return done;
    }
    throw Error("Nenhuma operação interrompida com o identificador " + id + ".");
}

}  // namespace transactions

}  // namespace studium
