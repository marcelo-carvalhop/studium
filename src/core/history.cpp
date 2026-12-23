#include "core/history.hpp"

#include <algorithm>
#include <cstdlib>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"

namespace studium {

namespace {

// The user's hooks, pager and prompts never run from inside the interface.
const process::Environment kQuiet = {
    {"GIT_TERMINAL_PROMPT", "0"}, {"GIT_OPTIONAL_LOCKS", "0"}, {"GIT_PAGER", "cat"}, {"LC_ALL", "C.UTF-8"}};

std::string first_line(std::string_view s) { return text::trim(s.substr(0, s.find('\n'))); }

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

void History::start(std::string_view author) {
    if (!available()) throw Error("Git não encontrado. Instale-o para registrar versões: sudo apt install git");
    if (active()) return;
    auto out = process::capture(command({"init", "-q", "-b", "main"}), kQuiet);
    if (!out.ok()) out = process::capture(command({"init", "-q"}), kQuiet);  // Git older than 2.28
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
    if (!available() || !active()) return;

    const auto head = process::capture(command({"symbolic-ref", "--short", "-q", "HEAD"}), kQuiet);
    branch_ = head.ok() ? first_line(head.out) : "versão antiga";

    const std::string maximum = "-n" + std::to_string(limit);
    const auto log = process::capture(command({"log", maximum, "--no-show-signature", "--no-renames", "--numstat",
                                               "--format=%x1e%h%x1f%at%x1f%an%x1f%s"}),
                                      kQuiet);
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
    load_pending();
}

void History::load_pending() {
    pending_.clear();
    const auto out = process::capture(command({"status", "--porcelain=v1", "-z", "-uall", "--no-renames"}), kQuiet);
    if (!out.ok()) return;
    for (const std::string& item : text::split(out.out, '\0')) {
        if (item.size() < 4) continue;
        const char x = item[0], y = item[1];
        const char state = x == '?' || x == 'A' ? 'A' : x == 'D' || y == 'D' ? 'D' : 'M';
        pending_.push_back({item.substr(3), state});
    }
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

std::string History::commit(std::string_view message, std::string_view author) {
    // Git's own identity prevails; the name in Studium's settings is only a fallback.
    process::Environment environment = kQuiet;
    const auto configured = [&](const char* key) {
        const auto out = process::capture(command({"config", "--get", key}), kQuiet);
        return out.ok() && !text::trim(out.out).empty();
    };
    if (!configured("user.name") && !std::getenv("GIT_AUTHOR_NAME")) {
        const std::string name = author.empty() ? "Studium" : std::string(author);
        environment.emplace_back("GIT_AUTHOR_NAME", name);
        environment.emplace_back("GIT_COMMITTER_NAME", name);
    }
    if (!configured("user.email") && !std::getenv("GIT_AUTHOR_EMAIL")) {
        environment.emplace_back("GIT_AUTHOR_EMAIL", "studium@localhost");
        environment.emplace_back("GIT_COMMITTER_EMAIL", "studium@localhost");
    }
    if (const char* fixed = std::getenv("STUDIUM_AGORA"); fixed && *fixed) {  // tests and demonstration projects
        const Moment m = Moment::now();
        const std::string date = m.date.iso() + "T" + m.clock() + ":00";
        environment.emplace_back("GIT_AUTHOR_DATE", date);
        environment.emplace_back("GIT_COMMITTER_DATE", date);
    }
    const auto out = process::capture(command({"commit", "-q", "--no-verify", "-F", "-"}), environment, message);
    if (!out.ok())
        throw Error("Não foi possível registrar a versão: " + first_line(out.err.empty() ? out.out : out.err) + ".");
    return first_line(process::capture(command({"rev-parse", "--short", "HEAD"}), kQuiet).out);
}

std::string History::record(std::string_view message, std::string_view author, const std::vector<std::string>& only) {
    skipped_.clear();
    if (!active()) throw Error("Este projeto ainda não tem histórico. Execute: versao inicia");
    load_pending();
    std::string list;
    for (const Pending& p : pending_) {
        if (!only.empty() && std::find(only.begin(), only.end(), p.path) == only.end()) continue;
        const auto stat = files::stat(files::join(root_, p.path));
        if (stat && stat->size > static_cast<uintmax_t>(kLargeFile)) {
            skipped_.push_back(p.path);
            continue;
        }
        list += p.path + '\0';
    }
    if (list.empty()) return {};
    const auto add = process::capture(
        command({"add", "-A", "--pathspec-from-file=-", "--pathspec-file-nul"}),
        [] {
            auto e = kQuiet;
            e.emplace_back("GIT_LITERAL_PATHSPECS", "1");
            return e;
        }(),
        list);
    if (!add.ok()) throw Error("Não foi possível registrar a versão: " + first_line(add.err) + ".");
    if (process::capture(command({"diff", "--cached", "--quiet"}), kQuiet).code == 0) return {};
    std::string clean = text::trim(message);
    if (clean.empty())
        clean = "Alterações em " + text::count(static_cast<long>(pending_.size()), "arquivo", "arquivos");
    const std::string id = commit(clean, author);
    pack();
    load();
    return id;
}

void History::pack() const {
    // Git keeps each version as small files until thousands of them pile up, and on disk each one costs a whole
    // block: 83 versions took 2,7 MB loose and 62 kB packed. Packing early keeps a project small; when there is
    // little to pack, Git answers at once.
    const std::string limit = "gc.auto=" + std::to_string(kPackAfter);
    process::capture(command({"-c", limit, "-c", "gc.autoDetach=false", "-c", "maintenance.autoDetach=false", "gc",
                              "--auto", "--quiet"}),
                     kQuiet);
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
    const std::string current = files::read(ignore);
    if (files::exists(ignore) && current.empty() && files::stat(ignore) && files::stat(ignore)->size > 0)
        return false;  // unreadable: better to leave it as it is than to write over the person's lines
    for (const std::string& line : text::lines(current))
        if (text::trim(line) == pattern) return false;
    std::string next = current;
    if (!next.empty() && next.back() != '\n') next += '\n';
    next += "# " + std::string(why) + "\n" + std::string(pattern) + "\n";
    files::write_atomic(ignore, next);
    // What was recorded before leaves the index, never the folder.
    std::string glob(pattern);
    if (!glob.empty() && glob.front() == '/') glob.erase(0, 1);
    process::capture(command({"rm", "-r", "-q", "--cached", "--ignore-unmatch", "--", ":(glob)" + glob + "**"}),
                     kQuiet);
    process::capture(command({"add", "--", ".gitignore"}), kQuiet);
    if (process::capture(command({"diff", "--cached", "--quiet"}), kQuiet).code == 0) return false;
    commit(message, author);
    pack();
    load();
    return true;
}

std::string History::ask(const std::vector<std::string>& arguments, bool* ok) const {
    std::vector<std::string> argv = command({});
    argv.insert(argv.end(), arguments.begin(), arguments.end());
    const auto out = process::capture(argv, kQuiet, {}, 64u << 20);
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
    return process::capture(argv, kQuiet, {}, 32u << 20).out;  // a comparison to read, not a whole data file
}

void History::restore(std::string_view id, std::string_view path, std::string_view author) {
    if (id.empty() || path.empty() || id.front() == '-') throw Error("Informe a versão e o arquivo a restaurar.");
    files::safe(root_, path);
    const std::string spec = std::string(id) + ":" + std::string(path);
    if (!process::capture(command({"cat-file", "-e", spec}), kQuiet).ok()) {
        throw Error(std::string(path) + " não existe na versão " + std::string(id) + ".");
    }
    record("Estado anterior à restauração de " + std::string(path), author);  // nothing is lost by restoring
    const auto out = process::capture(command({"checkout", "-q", id, "--", path}), kQuiet);
    if (!out.ok()) throw Error("Não foi possível restaurar: " + first_line(out.err) + ".");
    // A file that the history no longer follows (a source of the Bibliotheca, recorded by an older version) comes
    // back to the folder and stays out of the history.
    if (process::capture(command({"check-ignore", "-q", "--no-index", "--", path}), kQuiet).code == 0)
        process::capture(command({"rm", "-q", "--cached", "--ignore-unmatch", "--", path}), kQuiet);
    record("Restaurado " + std::string(path) + " da versão " + std::string(id), author);
    load();
}

}  // namespace studium
