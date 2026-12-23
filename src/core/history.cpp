#include "core/history.hpp"

#include <algorithm>
#include <cstdlib>
#include <ctime>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"

namespace studium {

namespace {

// The user's hooks, pager and prompts never run from inside the interface.
const process::Environment kQuiet = {
    {"GIT_TERMINAL_PROMPT", "0"}, {"GIT_OPTIONAL_LOCKS", "0"}, {"GIT_PAGER", "cat"}, {"LC_ALL", "C.UTF-8"}};

std::string first_line(std::string_view s) { return text::trim(s.substr(0, s.find('\n'))); }

// Paths as they are written: no glob, no magic, a name that begins with a hyphen is still a name.
process::Environment literal(process::Environment e = kQuiet) {
    e.emplace_back("GIT_LITERAL_PATHSPECS", "1");
    return e;
}

std::string nul_list(const std::vector<std::string>& paths) {
    std::string out;
    for (const std::string& p : paths) out += p + '\0';
    return out;
}

}  // namespace

namespace {
const std::string& program() {
    static const std::string path = process::which("git");
    return path;
}
}  // namespace

bool History::available() { return !program().empty(); }

bool History::active() const { return files::exists(files::join(root_, ".git")); }

std::vector<std::string> History::command(std::initializer_list<std::string_view> arguments) const {
    std::vector<std::string> argv = {program(),
                                     "-C",
                                     root_,
                                     "-c",
                                     "core.quotepath=false",
                                     "-c",
                                     "color.ui=false",
                                     "-c",
                                     "core.hooksPath=/dev/null",
                                     "-c",
                                     "commit.gpgsign=false",
                                     "-c",
                                     "core.fsmonitor=false"};
    for (const std::string_view a : arguments) argv.emplace_back(a);
    return argv;
}

std::vector<std::string> History::command(const std::vector<std::string>& arguments) const {
    std::vector<std::string> argv = command({});
    argv.insert(argv.end(), arguments.begin(), arguments.end());
    return argv;
}

std::string History::run(const std::vector<std::string>& arguments, const process::Environment& environment,
                         std::string_view input) const {
    const auto out = process::git(command(arguments), environment, input);
    if (!out.ok())
        throw Error("Não foi possível registrar a versão: " + first_line(out.err.empty() ? out.out : out.err) + ".");
    return out.out;
}

void History::start(std::string_view author) {
    if (!available()) throw Error("Git não encontrado. Instale-o para registrar versões: sudo apt install git");
    if (active()) return;
    auto out = process::git(command({"init", "-q", "-b", "main"}), kQuiet);
    if (!out.ok()) out = process::git(command({"init", "-q"}), kQuiet);  // Git older than 2.28
    if (!out.ok()) throw Error("Não foi possível iniciar o histórico: " + first_line(out.err) + ".");
    const std::string ignore = files::join(root_, ".gitignore");
    if (!files::exists(ignore)) {
        files::write_new(ignore,
                         "# Arquivos temporários de editores e de compilação\n*~\n\\#*\\#\n.\\#*\n*.swp\n*.swo\n"
                         ".studium-*\n*.aux\n*.log\n*.synctex.gz\n"
                         "# Fontes da Bibliotheca: ficam na pasta e na cópia; a ficha guarda o SHA-256\n" +
                             std::string(kSources) + "\n");
    }
    record("Projeto iniciado", author);
}

void History::load(int limit) {
    versions_.clear();
    pending_.clear();
    days_.clear();
    branch_.clear();
    problem_.clear();
    if (!available() || !active()) return;

    const auto head = process::git(command({"symbolic-ref", "--short", "-q", "HEAD"}), kQuiet);
    branch_ = head.ok() ? first_line(head.out) : "versão antiga";

    const std::string maximum = "-n" + std::to_string(limit);
    const auto log = process::git(command({"log", maximum, "--no-show-signature", "--no-renames", "--numstat",
                                           "--format=%x1e%h%x1f%at%x1f%an%x1f%s"}),
                                  kQuiet);
    // A repository without versions yet answers with an error too: that is not a problem.
    if (!log.ok() && !History::head().empty()) problem_ = first_line(log.err.empty() ? log.out : log.err);
    if (log.ok()) {
        for (const std::string& record : text::split(log.out, '\x1e')) {
            if (record.empty()) continue;
            const auto lines = text::lines(record);
            const auto fields = text::split(lines[0], '\x1f');
            if (fields.size() < 4) continue;
            Version v{fields[0],
                      Moment::from_unix(std::atoll(fields[1].c_str())),
                      text::printable(fields[2]),
                      text::printable(fields[3]),
                      {},
                      0,
                      0};
            for (size_t i = 1; i < lines.size(); ++i) {
                const auto parts = text::split(lines[i], '\t');
                if (parts.size() < 3) continue;
                FileChange change;
                change.binary = parts[0] == "-";
                change.added = std::atoi(parts[0].c_str());
                change.removed = std::atoi(parts[1].c_str());
                change.path = text::printable(parts[2]);
                v.added += change.added;
                v.removed += change.removed;
                v.files.push_back(std::move(change));
            }
            DayActivity& day = days_[v.when.date];
            ++day.versions;
            day.lines += v.added + v.removed;
            versions_.push_back(std::move(v));
        }
    }
    if (!load_pending() && problem_.empty()) problem_ = "o Git não disse o que mudou neste projeto";
}

bool History::load_pending() {
    pending_.clear();
    const auto out = process::git(command({"status", "--porcelain=v1", "-z", "-uall", "--no-renames"}), kQuiet);
    if (!out.ok()) return false;
    for (const std::string& item : text::split(out.out, '\0')) {
        if (item.size() < 4) continue;
        const char x = item[0], y = item[1];
        const char state = x == '?' || x == 'A' ? 'A' : x == 'D' || y == 'D' ? 'D' : 'M';
        pending_.push_back({item.substr(3), state});
    }
    return true;
}

std::vector<Version> History::on(Date day) const {
    std::vector<Version> out;
    for (const Version& v : versions_)
        if (v.when.date == day) out.push_back(v);
    return out;
}

char History::state(std::string_view path) const {
    for (const Pending& p : pending_) {
        if (p.path == path) return p.state;
        if (p.path.size() > path.size() && p.path[path.size()] == '/' && text::starts_with(p.path, path)) return 'M';
    }
    return 0;
}

namespace {

// Who signs a version: Git's own identity prevails; the name in Studium's settings is only a fallback.
process::Environment identity(const std::vector<std::string>& config_get_name,
                              const std::vector<std::string>& config_get_email, std::string_view author) {
    process::Environment environment = kQuiet;
    const auto configured = [&](const std::vector<std::string>& argv) {
        const auto out = process::git(argv, kQuiet);
        return out.ok() && !text::trim(out.out).empty();
    };
    if (!configured(config_get_name) && !std::getenv("GIT_AUTHOR_NAME")) {
        const std::string name = author.empty() ? "Studium" : std::string(author);
        environment.emplace_back("GIT_AUTHOR_NAME", name);
        environment.emplace_back("GIT_COMMITTER_NAME", name);
    }
    if (!configured(config_get_email) && !std::getenv("GIT_AUTHOR_EMAIL")) {
        environment.emplace_back("GIT_AUTHOR_EMAIL", "studium@localhost");
        environment.emplace_back("GIT_COMMITTER_EMAIL", "studium@localhost");
    }
    if (const char* fixed = std::getenv("STUDIUM_AGORA"); fixed && *fixed) {  // tests and demonstration projects
        const Moment m = Moment::now();
        const std::string date = m.date.iso() + "T" + m.clock() + ":00";
        environment.emplace_back("GIT_AUTHOR_DATE", date);
        environment.emplace_back("GIT_COMMITTER_DATE", date);
    }
    return environment;
}

}  // namespace

std::string History::commit_with(std::string_view message, std::string_view author, const Stage& stage,
                                 const Stage& settle) {
    const std::string parent = head();
    // An index of its own, outside the project: removed with its folder, also when something fails.
    const files::Temporary area;
    process::Environment own = literal();
    own.emplace_back("GIT_INDEX_FILE", area.file("index"));
    if (parent.empty())
        run({"read-tree", "--empty"}, own);
    else
        run({"read-tree", parent}, own);
    stage(own);
    const std::string tree = first_line(run({"write-tree"}, own));
    if (!parent.empty() && tree == first_line(run({"rev-parse", parent + "^{tree}"}, kQuiet))) return {};

    std::string clean = text::trim(message);
    std::vector<std::string> make = {"commit-tree", tree};
    if (!parent.empty()) make.insert(make.end(), {"-p", parent});
    make.insert(make.end(), {"-F", "-"});
    const std::string commit = first_line(run(
        make, identity(command({"config", "--get", "user.name"}), command({"config", "--get", "user.email"}), author),
        clean + "\n"));
    // HEAD moves from the version this one was made on, or not at all: a version made meanwhile by someone else
    // (another program, a git commit) is never lost.
    const auto moved =
        process::git(command({"update-ref", "-m", "studium: " + first_line(clean), "HEAD", commit, parent}), kQuiet);
    if (!moved.ok())
        throw Error("O histórico mudou enquanto a versão era registrada, e nada foi registrado; nada se perdeu. "
                    "Repita a operação.");
    settle(literal());
    return first_line(process::git(command({"rev-parse", "--short", commit}), kQuiet).out);
}

std::string History::record(std::string_view message, std::string_view author, const std::vector<std::string>& only) {
    skipped_.clear();
    if (!active()) throw Error("Este projeto ainda não tem histórico. Execute: versao inicia");
    if (!load_pending()) throw Error("Não foi possível registrar a versão: o Git não disse o que mudou neste projeto.");
    std::vector<std::string> chosen;
    for (const Pending& p : pending_) {
        if (!only.empty() && std::find(only.begin(), only.end(), p.path) == only.end()) continue;
        const auto stat = files::stat(files::join(root_, p.path));
        if (stat && stat->size > static_cast<uintmax_t>(kLargeFile)) {
            skipped_.push_back(p.path);
            continue;
        }
        chosen.push_back(p.path);
    }
    if (chosen.empty()) return {};
    std::string clean = text::trim(message);
    if (clean.empty()) clean = "Alterações em " + text::count(static_cast<long>(chosen.size()), "arquivo", "arquivos");
    const std::string list = nul_list(chosen);
    const std::string id = commit_with(
        clean, author,
        [&](const process::Environment& own) {
            run({"add", "-A", "--pathspec-from-file=-", "--pathspec-file-nul"}, own, list);
        },
        [&](const process::Environment& theirs) {
            // What was recorded matches the new version in the person's index; the rest of it is untouched.
            process::git(command({"reset", "-q", "--pathspec-from-file=-", "--pathspec-file-nul"}), theirs, list);
        });
    if (id.empty()) {
        load_pending();
        return {};
    }
    after_change();
    load();
    return id;
}

void History::after_change() const {
    if (deferred)
        deferred(root_);
    else if (pack_threshold > 0)
        pack();
}

long History::loose() const {
    if (!active()) return 0;
    for (const std::string& line : text::lines(ask({"count-objects", "-v"})))
        if (text::starts_with(line, "count:")) return std::strtol(text::trim(line.substr(6)).c_str(), nullptr, 10);
    return 0;
}

bool History::pack(bool force, const std::atomic<bool>* cancel) const {
    // Git keeps each version as small files until thousands of them pile up, and on disk each one costs a whole
    // block. Packing early keeps a project small; nothing is ever pruned or expired here.
    if (!active()) return true;
    if (!force && (pack_threshold <= 0 || loose() < pack_threshold)) return true;
    process::Options o;
    o.extra = kQuiet;
    o.timeout = std::chrono::minutes(30);
    o.cancel = cancel;
    const auto out =
        process::git_with(command({"-c", "gc.autoDetach=false", "-c", "maintenance.autoDetach=false", "-c",
                                   "gc.pruneExpire=never", "-c", "gc.reflogExpire=never", "-c",
                                   "gc.reflogExpireUnreachable=never", "-c", "gc.worktreePruneExpire=never", "-c",
                                   "gc.rerereResolved=never", "-c", "gc.rerereUnresolved=never", "gc", "--quiet"}),
                          o);
    return out.ok();
}

unsigned long long History::size() const {
    if (!active()) return 0;
    unsigned long long kib = 0;
    for (const std::string& line : text::lines(ask({"count-objects", "-v"}))) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string name = line.substr(0, colon);
        if (name != "size" && name != "size-pack") continue;
        kib += std::strtoull(text::trim(line.substr(colon + 1)).c_str(), nullptr, 10);
    }
    return kib * 1024;
}

bool History::leave_out(std::string_view pattern, std::string_view why, std::string_view message,
                        std::string_view author) {
    if (!active()) return false;
    const std::string ignore = files::join(root_, ".gitignore");
    // Unreadable: better to leave it as it is than to write over the person's lines (load_for_change throws).
    files::Loaded current;
    try {
        current = files::load_for_change(ignore);
    } catch (const Error&) {
        return false;
    }
    for (const std::string& line : text::lines(current.bytes))
        if (text::trim(line) == pattern) return false;
    std::string next = current.bytes;
    if (!next.empty() && next.back() != '\n') next += '\n';
    next += "# " + std::string(why) + "\n" + std::string(pattern) + "\n";
    files::replace(ignore, next, current);
    // What was recorded before leaves the index, never the folder: first in a version of its own, then in the
    // person's index, where it would otherwise look like something prepared to be added again.
    std::string glob(pattern);
    if (!glob.empty() && glob.front() == '/') glob.erase(0, 1);
    const std::string spec = ":(glob)" + glob + "**";
    const auto untrack = [&](const process::Environment& e) {
        process::Environment magic;
        for (const auto& kv : e)
            if (kv.first != "GIT_LITERAL_PATHSPECS") magic.push_back(kv);
        process::git(command({"rm", "-r", "-q", "--cached", "--ignore-unmatch", "--", spec}), magic);
    };
    const std::string id = commit_with(
        message, author,
        [&](const process::Environment& own) {
            untrack(own);
            run({"add", "--", ".gitignore"}, own);
        },
        [&](const process::Environment& theirs) {
            untrack(theirs);
            process::git(command({"reset", "-q", "--", ".gitignore"}), theirs);
        });
    if (id.empty()) return false;
    after_change();
    load();
    return true;
}

std::string History::ask(const std::vector<std::string>& arguments, bool* ok) const {
    std::vector<std::string> argv = command({});
    argv.insert(argv.end(), arguments.begin(), arguments.end());
    const auto out = process::git(argv, kQuiet, {}, 64u << 20);
    if (ok) *ok = out.ok() && !out.truncated;
    return out.ok() ? out.out : std::string();
}

std::string History::head() const {
    if (!active()) return {};
    return first_line(ask({"rev-parse", "--verify", "--quiet", "HEAD"}));
}

std::vector<std::string> History::roots() const {
    std::vector<std::string> out;
    if (!active()) return out;
    for (const std::string& line : text::lines(ask({"rev-list", "--max-parents=0", "HEAD"})))
        if (!text::trim(line).empty()) out.push_back(text::trim(line));
    return out;
}

long History::count() const {
    if (!active()) return 0;
    const std::string n = first_line(ask({"rev-list", "--count", "HEAD"}));
    long v = 0;
    for (const char c : n) {
        if (c < '0' || c > '9') return 0;
        v = v * 10 + (c - '0');
    }
    return v;
}

std::string History::diff(std::string_view id, std::string_view path) const {
    std::vector<std::string> argv;
    if (id.empty())
        argv = command({"diff", "--no-color", "--no-ext-diff", "HEAD"});
    else
        argv = command({"show", "--no-color", "--no-ext-diff", "--format=", id});
    argv.emplace_back("--");
    if (!path.empty()) argv.emplace_back(path);
    return process::git(argv, kQuiet, {}, 32u << 20).out;  // a comparison to read, not a whole data file
}

std::string History::keep_current(std::string_view path, const std::string& full, std::string_view author) {
    const auto now = files::stamp(full);
    verified_ = now;
    if (!now) return {};  // nothing there: nothing to keep
    if (files::is_link(full) || !files::is_file(full))
        throw Error("Nada foi restaurado: " + std::string(path) + " não é um arquivo comum.");
    const auto in_last = [&] {
        const auto blob = process::git(command({"hash-object", "--no-filters", "--", std::string(path)}), literal());
        const auto recorded =
            process::git(command({"rev-parse", "--verify", "--quiet", "HEAD:" + std::string(path)}), kQuiet);
        return blob.ok() && recorded.ok() && first_line(blob.out) == first_line(recorded.out);
    };
    if (in_last()) return "na última versão";
    // A version when Git can take it: the same as before 0.14.0, now of this file alone.
    if (now->size <= static_cast<uintmax_t>(kLargeFile)) {
        try {
            const std::string id =
                record("Estado anterior à restauração de " + std::string(path), author, {std::string(path)});
            if (!id.empty() && in_last()) return "na versão " + id;
        } catch (const Error&) {
            // Git could not record it: the private copy below keeps it.
        }
    }
    // Too large for the history, left out of it, or not recordable: a private copy, read back before going on.
    const std::string git_dir = files::join(root_, ".git");
    if (!files::is_directory(git_dir))
        throw Error("Nada foi restaurado: não foi possível guardar o estado atual de " + std::string(path) +
                    " (o histórico não está em .git).");
    const std::time_t t = std::time(nullptr);
    std::tm local{};
    ::localtime_r(&t, &local);
    char moment[32];
    std::strftime(moment, sizeof moment, "%Y%m%d-%H%M%S", &local);
    std::string folder = files::join(git_dir, std::string("studium/preservados/") + moment);
    for (int n = 2; files::exists(folder); ++n)
        folder = files::join(git_dir, std::string("studium/preservados/") + moment + "-" + std::to_string(n));
    const std::string copy = files::join(folder, std::string(path));
    try {
        files::make_directories(files::parent(copy), 0700);
        const files::Copied made = files::copy_verified(full, copy);
        files::write_new(copy + ".sha256", made.sha256 + "  " + files::name(copy) + "\n");
        if (!(made.source == *now)) throw Error("o arquivo mudou durante a cópia");
    } catch (const Error& e) {
        throw Error("Nada foi restaurado: não foi possível guardar o estado atual de " + std::string(path) + " (" +
                    e.what() + ")");
    }
    return "em " + files::shorten(copy);
}

void History::restore(std::string_view id, std::string_view path, std::string_view author) {
    kept_.clear();
    if (id.empty() || path.empty() || id.front() == '-') throw Error("Informe a versão e o arquivo a restaurar.");
    const std::string full = files::safe(root_, path);
    const std::string spec = std::string(id) + ":" + std::string(path);
    const auto type = process::git(command({"cat-file", "-t", spec}), kQuiet);
    if (!type.ok()) throw Error(std::string(path) + " não existe na versão " + std::string(id) + ".");
    if (first_line(type.out) != "blob")
        throw Error("Restaure um arquivo de cada vez: " + std::string(path) + " é uma pasta na versão " +
                    std::string(id) + ".");
    const auto entry = process::git(command({"ls-tree", std::string(id), "--", std::string(path)}), literal());
    const std::string mode = first_line(entry.out).substr(0, 6);
    if (!entry.ok() || mode == "120000" || mode == "160000")
        throw Error("Nada foi restaurado: " + std::string(path) + " não é um arquivo comum na versão " +
                    std::string(id) + ".");
    bool whole = false;
    const std::string content = ask({"cat-file", "blob", spec}, &whole);
    if (!whole) throw Error("Não foi possível ler " + std::string(path) + " na versão " + std::string(id) + ".");

    // What is there now is kept first; then the file must still be what was kept.
    const std::string where = keep_current(path, full, author);
    if (files::stamp(full) != verified_)
        throw Error("Nada foi restaurado: " + std::string(path) + " mudou durante a restauração.");
    // The bytes are those of the version, written whole beside the file and renamed over it.
    const std::optional<unsigned> executable = mode == "100755" ? std::optional<unsigned>(0700) : std::nullopt;
    files::make_directories(files::parent(full));  // a file whose folder was removed comes back with it
    files::write_replacing(full, content, executable);
    kept_ = where;
    // A file that the history no longer follows (a source of the Bibliotheca, recorded by an older version) comes
    // back to the folder and stays out of the history: there is nothing to record then.
    try {
        record("Restaurado " + std::string(path) + " da versão " + std::string(id), author, {std::string(path)});
    } catch (const Error& e) {
        load();
        throw Error(std::string(path) + " foi restaurado, mas a versão não foi registrada (" + e.what() +
                    ") O estado anterior ficou " + where + ".");
    }
    load();
}

}  // namespace studium
