#include "core/copia.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <map>
#include <optional>
#include <set>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/tar.hpp"
#include "base/text.hpp"
#include "core/catalog.hpp"
#include "core/credito.hpp"
#include "core/history.hpp"

namespace studium::copia {

namespace {

constexpr std::size_t kChunk = 1 << 16;
constexpr std::uint64_t kManifestMax = 64u << 20;
constexpr std::uint64_t kMargin = 64u << 20;  // free space kept after an import

std::string number_text(std::uint64_t n) { return std::to_string(n); }

std::uint64_t to_u64(const std::string& s, const char* what) {
    if (s.empty() || s.size() > 19) throw Error(std::string("Manifesto da cópia: ") + what + " ilegível.");
    std::uint64_t v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') throw Error(std::string("Manifesto da cópia: ") + what + " ilegível.");
        v = v * 10 + static_cast<std::uint64_t>(c - '0');
    }
    return v;
}

// A file opened for reading, never through a link.
struct Input {
    int fd = -1;
    explicit Input(const std::string& path) : fd(::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) {}
    ~Input() {
        if (fd >= 0) ::close(fd);
    }
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
};

// A file being written, removed unless kept: nothing half written stays behind.
struct Output {
    std::string path;
    int fd = -1;
    bool kept = false;
    explicit Output(std::string p, mode_t mode = 0600) : path(std::move(p)) {
        fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
        if (fd < 0) throw Error("Não foi possível criar " + files::shorten(path) + ": " + std::strerror(errno) + ".");
    }
    void put(std::string_view piece) {
        while (!piece.empty()) {
            const ssize_t n = ::write(fd, piece.data(), piece.size());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0)
                throw Error("Não foi possível gravar " + files::shorten(path) + ": " + std::strerror(errno) + ".");
            piece.remove_prefix(static_cast<std::size_t>(n));
        }
    }
    void close() {
        if (fd < 0) return;
        const bool ok = ::fsync(fd) == 0;
        if (::close(fd) != 0 || !ok) {
            fd = -1;
            throw Error("Não foi possível gravar " + files::shorten(path) + ": " + std::strerror(errno) + ".");
        }
        fd = -1;
    }
    ~Output() {
        if (fd >= 0) ::close(fd);
        if (!kept) ::unlink(path.c_str());
    }
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;
};

std::string hash_file(const std::string& path, std::uint64_t& bytes) {
    Input in(path);
    if (in.fd < 0) throw Error("Não foi possível ler " + files::shorten(path) + ": " + std::strerror(errno) + ".");
    Sha256 h;
    std::string buffer(kChunk, '\0');
    bytes = 0;
    while (true) {
        const ssize_t n = ::read(in.fd, buffer.data(), buffer.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) throw Error("Não foi possível ler " + files::shorten(path) + ": " + std::strerror(errno) + ".");
        if (n == 0) break;
        h.update(std::string_view(buffer.data(), static_cast<std::size_t>(n)));
        bytes += static_cast<std::uint64_t>(n);
    }
    return h.hex();
}

std::string iso_of(long long unix_seconds) {
    if (unix_seconds <= 0) return {};
    const Moment m = Moment::from_unix(unix_seconds);
    return m.date.iso() + "T" + m.clock() + ":00";
}

// What a copy leaves out, and why. Nothing of the person's work: only what an editor, a crash or Git keeps.
std::string left_out(const std::string& name, bool directory) {
    const std::string low = text::fold(name);
    if (directory && low == ".git") return "repositório Git: o histórico vai à parte";
    if (directory && low == ".compilacao") return "compilação do LaTeX interrompida";
    if (text::starts_with(name, ".studium-tmp-")) return "arquivo temporário do Studium";
    if (!directory && name.size() == 15 && text::starts_with(name, ".studium-")) return "arquivo temporário do Studium";
    if (directory) return {};
    if (name.back() == '~') return "cópia de segurança de editor";
    if (name.size() > 2 && name.front() == '#' && name.back() == '#') return "salvamento automático do Emacs";
    if (text::starts_with(name, ".#")) return "trava do Emacs";
    for (std::string_view swap : {".swp", ".swo", ".swx"})
        if (low.size() > swap.size() && low.substr(low.size() - swap.size()) == swap && low.front() == '.')
            return "arquivo de troca do Vim";
    return {};
}

struct Walked {
    std::vector<std::string> folders;  // relative
    std::vector<std::pair<std::string, files::Entry>> files;
    std::vector<std::string> skipped;
};

void walk(const std::string& root, const std::string& relative, int depth, Walked& out) {
    std::vector<files::Entry> entries = files::list(relative.empty() ? root : files::join(root, relative));
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    for (const files::Entry& e : entries) {
        const std::string path = relative.empty() ? e.name : relative + "/" + e.name;
        if (const std::string why = left_out(e.name, e.directory); !why.empty()) {
            if (!(e.directory && relative.empty() && e.name == ".git")) out.skipped.push_back(path + " (" + why + ")");
            continue;
        }
        try {
            tar::checked_name("projeto/" + path, {});
        } catch (const Error&) {
            out.skipped.push_back(path + " (nome que outro sistema não leria)");
            continue;
        }
        if (e.link) {
            out.skipped.push_back(path + " (vínculo simbólico)");
        } else if (e.directory) {
            if (depth >= 40) {
                out.skipped.push_back(path + " (pastas demais umas dentro das outras)");
                continue;
            }
            out.folders.push_back(path);
            walk(root, path, depth + 1, out);
        } else if (e.regular) {
            out.files.emplace_back(path, e);
        } else {
            out.skipped.push_back(path + " (nem arquivo nem pasta)");
        }
    }
}

struct Git {
    std::string program = process::which("git");
    process::Environment env = {{"GIT_TERMINAL_PROMPT", "0"}, {"GIT_OPTIONAL_LOCKS", "0"}, {"LC_ALL", "C.UTF-8"}};
    process::Output run(std::vector<std::string> args) const {
        std::vector<std::string> argv = {program,
                                         "-c",
                                         "core.hooksPath=/dev/null",
                                         "-c",
                                         "core.fsmonitor=false",
                                         "-c",
                                         "transfer.fsckObjects=true",
                                         "-c",
                                         "fetch.fsckObjects=true",
                                         "-c",
                                         "core.quotepath=false"};
        argv.insert(argv.end(), args.begin(), args.end());
        return process::git(argv, env, {}, 1u << 20);
    }
};

// The first version that brought each file: when and by whom.
std::map<std::string, std::pair<std::string, std::string>> creations(const History& h) {
    std::map<std::string, std::pair<std::string, std::string>> out;
    bool ok = false;
    const std::string log =
        h.ask({"log", "--reverse", "--diff-filter=A", "--format=%x01%aI%x01%an", "--name-only", "HEAD"}, &ok);
    if (!ok) return out;
    std::pair<std::string, std::string> current;
    for (const std::string& line : text::lines(log)) {
        if (line.empty()) continue;
        if (line.front() == '\x01') {
            const auto parts = text::split(line.substr(1), '\x01');
            current = {parts.empty() ? "" : parts[0], parts.size() > 1 ? parts[1] : ""};
        } else {
            out.emplace(line, current);  // the first one stays
        }
    }
    return out;
}

// The tar stream of a copy, produced on demand for gzip: headers, then each file read again, in pieces. A file
// that changes between its fingerprint and its turn stops everything.
class Producer {
public:
    struct Item {
        std::string name;     // in the copy
        std::string source;   // absolute path, "" for a folder or inline bytes
        std::string inline_;  // the manifest
        std::uint64_t size = 0;
        std::string sha256;
        long long modified = 0;
        bool folder = false;
    };
    std::vector<Item> items;

    std::size_t operator()(char* buffer, std::size_t capacity) {
        std::size_t used = 0;
        while (used < capacity) {
            if (pending_.size() > offset_) {
                const std::size_t take = std::min(capacity - used, pending_.size() - offset_);
                std::memcpy(buffer + used, pending_.data() + offset_, take);
                used += take;
                offset_ += take;
                continue;
            }
            pending_.clear();
            offset_ = 0;
            if (input_) {
                const std::size_t want = std::min(capacity - used, kChunk);
                const ssize_t n = ::read(input_->fd, buffer + used, want);
                if (n < 0 && errno == EINTR) continue;
                if (n < 0) throw Error("Não foi possível ler " + current().name + ": " + std::strerror(errno) + ".");
                if (n > 0) {
                    hash_.update(std::string_view(buffer + used, static_cast<std::size_t>(n)));
                    read_ += static_cast<std::uint64_t>(n);
                    if (read_ > current().size) changed();
                    used += static_cast<std::size_t>(n);
                    continue;
                }
                if (read_ != current().size || hash_.hex() != current().sha256) changed();
                input_.reset();
                pending_ = tar::padding(current().size);
                ++index_;
                continue;
            }
            if (index_ > items.size()) break;
            if (index_ == items.size()) {
                pending_ = tar::end();
                ++index_;
                continue;
            }
            const Item& it = items[index_];
            const std::uint64_t size = it.folder ? 0 : it.source.empty() ? it.inline_.size() : it.size;
            pending_ = tar::header(it.name, size, it.folder, it.modified);
            if (it.folder) {
                ++index_;
            } else if (!it.source.empty()) {
                input_.emplace(it.source);
                if (input_->fd < 0) throw Error("Não foi possível ler " + it.name + ": " + std::strerror(errno) + ".");
                hash_ = Sha256();
                read_ = 0;
            } else {
                pending_ += it.inline_ + tar::padding(it.inline_.size());
                ++index_;
            }
        }
        return used;
    }

private:
    const Item& current() const { return items[index_]; }
    [[noreturn]] void changed() const {
        throw Error(current().name.substr(8) + " mudou durante a cópia. Nada foi gravado; tente de novo.");
    }
    std::size_t index_ = 0;
    std::string pending_;
    std::size_t offset_ = 0;
    std::optional<Input> input_;
    Sha256 hash_;
    std::uint64_t read_ = 0;
};

void check_gzip() {
    if (process::which("gzip").empty()) throw Error("O gzip não foi encontrado. No Mint/Ubuntu: sudo apt install gzip");
}

std::uint64_t free_space(const std::string& folder) {
    struct ::statvfs s {};
    if (::statvfs(folder.c_str(), &s) != 0) return UINT64_MAX;
    return static_cast<std::uint64_t>(s.f_bavail) * s.f_frsize;
}

// Creates the folders of `relative` inside `base`, one by one: each must be a folder this import made.
void make_parents(const std::string& base, const std::string& relative) {
    std::string path = base;
    const auto parts = text::split(relative, '/');
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        path = files::join(path, parts[i]);
        if (::mkdir(path.c_str(), 0700) != 0 && errno != EEXIST)
            throw Error("Não foi possível criar " + files::shorten(path) + ": " + std::strerror(errno) + ".");
        struct ::stat st {};
        if (::lstat(path.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
            throw Error("Cópia danificada: " + relative + " passa por algo que não é pasta.");
    }
}

// Reads a copy through gzip and its tar, checking as it goes. `write` decides whether the files of the project
// reach `area` (an import) or are only checked (a verification, a description).
struct Reading {
    enum class Mode { Describe, Verify, Import };
    Reading(Mode m, std::string where) : mode(m), area(std::move(where)) {}
    Mode mode;
    std::string area;  // where the project and the history are made
    std::optional<Manifest> manifest;
    std::string manifest_raw;
    std::map<std::string, const File*> expected;
    std::set<std::string> seen;
    std::string current;
    std::optional<Output> out;
    Sha256 hash;
    std::uint64_t bytes = 0;
    long long modified = 0;
    bool in_manifest = false, in_bundle = false;
    bool bundle_done = false;
    std::string signature_raw;
    bool in_signature = false, signature_seen = false, started = false;  // started: past manifest and signature
    Sha256 whole;                                                        // of the compressed file
    std::uint64_t whole_bytes = 0;

    bool keep(const std::string& path) const {
        // A verification keeps only what the check of the origin reads: the record and the ficha.
        return mode == Mode::Import || path == "projeto/" + std::string(origem::kFile) ||
               path == "projeto/project.json";
    }

    // The signature comes right after the manifest; whatever comes next means it did not come.
    void start() {
        if (started) return;
        started = true;
        if (manifest->signed_copy() && !signature_seen)
            throw Error("Cópia danificada: o manifesto diz que a cópia é assinada, e a assinatura não veio.");
    }

    void folder(const std::string& path) {
        if (!manifest) throw Error("Cópia danificada: o manifesto não vem primeiro.");
        start();
        if (!text::starts_with(path, "projeto/")) throw Error("Cópia danificada: pasta fora do projeto, " + path + ".");
        if (mode == Mode::Import) {
            make_parents(area, path + "/x");
        }
    }

    void begin(const std::string& path, std::uint64_t size, long long when) {
        current = path;
        hash = Sha256();
        bytes = 0;
        modified = when;
        in_manifest = in_bundle = in_signature = false;
        if (!manifest) {
            if (path != kManifest) throw Error("Isto não é uma cópia do Studium: falta o manifesto no começo.");
            if (size > kManifestMax) throw Error("Cópia danificada: manifesto grande demais.");
            in_manifest = true;
            return;
        }
        if (path == kSignature) {
            if (started || signature_seen) throw Error("Cópia danificada: assinatura fora do lugar.");
            if (!manifest->signed_copy()) throw Error("Cópia danificada: assinatura sem quem assine no manifesto.");
            if (size > (64u << 10)) throw Error("Cópia danificada: assinatura grande demais.");
            in_signature = true;
            return;
        }
        start();
        if (path == kBundle) {
            if (!manifest->history || bundle_done) throw Error("Cópia danificada: histórico inesperado.");
            if (size != manifest->bundle_bytes)
                throw Error("Cópia danificada: o histórico não tem o tamanho declarado.");
            in_bundle = true;
            if (mode != Mode::Describe) out.emplace(files::join(area, "historico.bundle"));
            return;
        }
        if (!text::starts_with(path, "projeto/"))
            throw Error("Cópia danificada: arquivo fora do projeto, " + path + ".");
        const std::string relative = path.substr(8);
        for (const auto& part : text::split(relative, '/'))
            if (text::fold(part) == ".git") throw Error("Cópia recusada: uma pasta .git dentro do projeto.");
        const auto it = expected.find(relative);
        if (it == expected.end()) throw Error("Cópia danificada: " + relative + " não está no manifesto.");
        if (!seen.insert(relative).second) throw Error("Cópia danificada: " + relative + " repetido.");
        if (it->second->bytes != size) throw Error("Cópia danificada: " + relative + " não tem o tamanho declarado.");
        if (mode != Mode::Describe && keep(path)) {
            make_parents(area, path);
            out.emplace(files::join(area, path), 0600);
        }
    }

    void data(std::string_view piece) {
        if (in_manifest) {
            manifest_raw.append(piece);
            return;
        }
        if (in_signature) {
            signature_raw.append(piece);
            return;
        }
        hash.update(piece);
        bytes += piece.size();
        if (out) out->put(piece);
    }

    void done() {
        if (in_manifest) {
            in_manifest = false;
            try {
                manifest = Manifest::from(Json::parse_strict(manifest_raw));
            } catch (const std::runtime_error& e) {
                std::string why = e.what();
                if (!why.empty() && why.back() == '.') why.pop_back();
                throw Error("Manifesto da cópia ilegível: " + why + ".");
            }
            for (const File& f : manifest->files) expected[f.path] = &f;
            return;
        }
        if (in_signature) {
            in_signature = false;
            signature_seen = true;
            return;
        }
        const std::string sum = hash.hex();
        if (in_bundle) {
            in_bundle = false;
            bundle_done = true;
            if (sum != manifest->bundle_sha256)
                throw Error("Cópia danificada: o histórico não confere com a impressão digital do manifesto.");
        } else {
            const File& f = *expected.at(current.substr(8));
            if (sum != f.sha256) throw Error("Cópia danificada: " + f.path + " não confere com o manifesto.");
        }
        if (out) {
            out->close();
            out->kept = true;
            if (modified > 0) {
                const timespec t[2] = {{static_cast<time_t>(modified), 0}, {static_cast<time_t>(modified), 0}};
                ::utimensat(AT_FDCWD, out->path.c_str(), t, AT_SYMLINK_NOFOLLOW);
            }
            out.reset();
        }
    }
};

// Runs a copy through gzip and the tar reader. In Describe mode it stops as soon as the manifest is known.
void read_copy(const std::string& file, Reading& r) {
    check_gzip();
    Input in(file);
    if (in.fd < 0) throw Error("Não foi possível abrir " + files::shorten(file) + ": " + std::strerror(errno) + ".");
    struct ::stat st {};
    if (::fstat(in.fd, &st) != 0 || !S_ISREG(st.st_mode)) throw Error(files::shorten(file) + " não é um arquivo.");
    tar::Limits limits;
    limits.entries = 260'000;
    tar::Reader reader({[&](const std::string& p) { r.folder(p); },
                        [&](const std::string& p, std::uint64_t size, long long when) { r.begin(p, size, when); },
                        [&](std::string_view piece) { r.data(piece); }, [&] { r.done(); }},
                       limits);
    std::uint64_t limit = 0;  // what the manifest allows, once known: nothing more is decompressed
    bool stop = false;
    std::uint64_t expanded = 0;
    const auto result = process::filter(
        {"gzip", "-d", "-c"},
        [&](char* buffer, std::size_t capacity) -> std::size_t {
            while (true) {
                const ssize_t n = ::read(in.fd, buffer, capacity);
                if (n < 0 && errno == EINTR) continue;
                if (n < 0) throw Error("Não foi possível ler " + files::shorten(file) + ".");
                r.whole.update(std::string_view(buffer, static_cast<std::size_t>(n)));
                r.whole_bytes += static_cast<std::uint64_t>(n);
                return static_cast<std::size_t>(n);
            }
        },
        [&](std::string_view piece) {
            expanded += piece.size();
            if (r.manifest && !limit) {
                // Headers and padding take at most three blocks per entry, besides the content.
                const std::uint64_t entries = r.manifest->files.size() + r.manifest->folders.size() + 3;
                limit = kManifestMax + r.manifest->total + r.manifest->bundle_bytes + entries * 4 * 512 + (1u << 20);
            }
            if (limit && expanded > limit)
                throw Error("Cópia danificada: o conteúdo passa do que o manifesto declara.");
            if (!limit && expanded > kManifestMax + (1u << 20))
                throw Error("Isto não é uma cópia do Studium: o manifesto não termina.");
            reader.feed(piece);
            if (r.mode == Reading::Mode::Describe && r.manifest && !r.in_manifest &&
                (!r.manifest->signed_copy() || r.signature_seen)) {
                stop = true;
                return false;
            }
            return true;
        });
    if (stop) return;
    if (!result.ok())
        throw Error("Cópia danificada ou incompleta: o gzip parou" +
                    (text::trim(result.err).empty() ? std::string(".")
                                                    : ": " + text::trim(text::lines(result.err).front()) + "."));
    reader.finish();
    if (!r.manifest) throw Error("Isto não é uma cópia do Studium.");
    if (r.manifest->signed_copy() && !r.signature_seen)
        throw Error("Cópia danificada: o manifesto diz que a cópia é assinada, e a assinatura não veio.");
    if (r.seen.size() != r.manifest->files.size()) {
        for (const File& f : r.manifest->files)
            if (!r.seen.count(f.path)) throw Error("Cópia incompleta: falta " + f.path + ".");
    }
    if (r.manifest->history && !r.bundle_done) throw Error("Cópia incompleta: falta o histórico.");
}

// Rebuilds the history of a copy in `project` from its bundle, and checks it against the manifest.
void restore_history(const std::string& area, const std::string& project, const Manifest& m) {
    const Git git;
    if (git.program.empty()) throw Error("Esta cópia traz histórico de versões, e o Git não foi encontrado.");
    const std::string staging = files::join(area, "historia");
    const auto clone =
        git.run({"clone", "--no-checkout", "--quiet", "--", files::join(area, "historico.bundle"), staging});
    if (!clone.ok())
        throw Error("O histórico da cópia não pôde ser lido: " + text::trim(text::lines(clone.err + "\n").front()) +
                    ".");
    files::rename(files::join(staging, ".git"), files::join(project, ".git"));
    const History h(project);
    h.ask({"remote", "remove", "origin"});
    if (h.head() != m.head) throw Error("Cópia danificada: a última versão não é a que o manifesto declara.");
    std::vector<std::string> roots = h.roots(), declared = m.roots;
    std::sort(roots.begin(), roots.end());
    std::sort(declared.begin(), declared.end());
    if (roots != declared) throw Error("Cópia danificada: a primeira versão não é a que o manifesto declara.");
    if (h.count() != m.versions) throw Error("Cópia danificada: o número de versões não confere com o manifesto.");
    bool ok = false;
    h.ask({"reset", "--quiet"}, &ok);  // the index follows the last version; the files stay as they came
    if (!ok) throw Error("O histórico da cópia não pôde ser preparado.");
}

// The origin the copy declares must be the one in its files and must agree with its own history.
void check_origin(const std::string& project, const Manifest& m) {
    const std::string raw = files::read(files::join(project, std::string(origem::kFile)), 4u << 20);
    if (raw.empty()) throw Error("Cópia recusada: falta a origem do projeto.");
    origem::Origin inside;
    try {
        inside = origem::from_json(Json::parse_strict(raw));
    } catch (const std::exception& e) {
        throw Error(std::string("Cópia recusada: origem ilegível, ") + e.what() + ".");
    }
    if (origem::to_json(inside).dump() != origem::to_json(m.origin).dump())
        throw Error("Cópia recusada: a origem declarada no manifesto não é a que o projeto guarda.");
    if (const std::string why = origem::divergence_at(project, inside); !why.empty())
        throw Error("Cópia recusada: " + why + ". A autoria e as datas originais não podem ser trocadas.");
    const std::string ficha = files::read(files::join(project, "project.json"));
    try {
        if (Json::parse_strict(ficha).str("id") != m.project)
            throw Error("Cópia danificada: a ficha não é a do projeto.");
    } catch (const std::runtime_error&) {
        throw Error("Cópia danificada: ficha do projeto ilegível.");
    }
}

// The signature of the manifest, which holds the SHA-256 of every file and of the history: checking it checks
// the whole copy. With a workspace, the key is weighed against the keys known there.
Summary::Signature check_signature(const Reading& r, const Workspace* w) {
    Summary::Signature out;
    const Manifest& m = *r.manifest;
    if (!m.signed_copy()) return out;
    const auto pub = assinatura::parse_public(m.signer_key);
    std::string why;
    const assinatura::Check c =
        pub ? assinatura::verify(*pub, r.manifest_raw, r.signature_raw, &why) : assinatura::Check::Bad;
    out.state = c == assinatura::Check::Good  ? Summary::Signature::Good
                : c == assinatura::Check::Bad ? Summary::Signature::Bad
                                              : Summary::Signature::Unchecked;
    out.why = why;
    if (w) {
        try {
            const assinatura::Standing st = assinatura::standing(*w, m.signer, m.signer_fingerprint);
            out.trust = st.trust;
            out.trust_detail = st.detail;
        } catch (const Error& e) {
            out.trust_detail = e.what();
        }
    }
    return out;
}

void refuse_bad(const Summary::Signature& s) {
    if (s.state == Summary::Signature::Bad)
        throw Error("Cópia recusada: a assinatura não confere (" + s.why +
                    "). O manifesto mudou depois de assinado, ou não foi assinado pela chave que declara.");
}

}  // namespace

Json Manifest::json() const {
    Json j = Json::object();
    // A signed copy is format 2: a Studium 0.9.0, which does not know the signature, says to update instead of
    // calling the copy damaged. An unsigned copy stays format 1, and any 0.9.0 opens it.
    j.set("formato", "studium-copia").set("versao_formato", signed_copy() ? 2 : 1).set("studium", studium);
    j.set("exportada_em", exported).set("exportada_por", exporter);
    j.set("projeto", Json::object().set("id", project).set("titulo", title));
    j.set("origem", origem::to_json(origin));
    if (history) {
        Json r = Json::array();
        for (const std::string& id : roots) r.push(id);
        j.set("historico", Json::object()
                               .set("arquivo", std::string(kBundle))
                               .set("bytes", number_text(bundle_bytes))
                               .set("sha256", bundle_sha256)
                               .set("ultima_versao", head)
                               .set("primeiras_versoes", std::move(r))
                               .set("versoes", static_cast<long long>(versions))
                               .set("nao_registrados", static_cast<long long>(pending)));
    }
    Json list = Json::array();
    for (const File& f : files) {
        Json e = Json::object().set("caminho", f.path).set("bytes", number_text(f.bytes)).set("sha256", f.sha256);
        if (!f.modified.empty()) e.set("alterado_em", f.modified);
        if (!f.created.empty()) e.set("criado_em", f.created).set("criado_por", f.creator);
        list.push(std::move(e));
    }
    j.set("arquivos", std::move(list));
    Json dirs = Json::array();
    for (const std::string& d : folders) dirs.push(d);
    j.set("pastas", std::move(dirs));
    j.set("bytes", number_text(total));
    if (signed_copy())
        j.set("assinatura", Json::object()
                                .set("nome", signer)
                                .set("chave", signer_key)
                                .set("impressao", signer_fingerprint)
                                .set("arquivo", std::string(kSignature)));
    return j;
}

Manifest Manifest::from(const Json& j) {
    if (!j.is_object() || j.str("formato") != "studium-copia") throw Error("Isto não é uma cópia do Studium.");
    if (j.num("versao_formato") != 1 && j.num("versao_formato") != 2)
        throw Error("Esta cópia foi escrita por uma versão mais nova do Studium. Atualize o programa.");
    Manifest m;
    m.studium = j.str("studium");
    m.exported = j.str("exportada_em");
    m.exporter = j.str("exportada_por");
    const Json* p = j.find("projeto");
    if (!p || !p->is_object()) throw Error("Manifesto da cópia sem projeto.");
    m.project = check_id(p->str("id"));
    m.title = single_line(p->str("titulo"), "Título");
    const Json* o = j.find("origem");
    if (!o) throw Error("Manifesto da cópia sem origem.");
    m.origin = origem::from_json(*o);
    if (const Json* h = j.find("historico"); h && h->is_object()) {
        m.history = true;
        m.bundle_bytes = to_u64(h->str("bytes"), "tamanho do histórico");
        m.bundle_sha256 = h->str("sha256");
        m.head = h->str("ultima_versao");
        if (const Json* r = h->find("primeiras_versoes"); r && r->kind() == Json::Kind::Array)
            for (const Json& id : r->items()) m.roots.push_back(id.text());
        m.versions = static_cast<long>(h->num("versoes"));
        m.pending = static_cast<long>(h->num("nao_registrados"));
        const auto hex = [](const std::string& s, std::size_t n) {
            return s.size() == n && std::all_of(s.begin(), s.end(), [](char c) {
                       return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
                   });
        };
        if (!hex(m.bundle_sha256, 64) || !(hex(m.head, 40) || hex(m.head, 64)) || m.roots.empty())
            throw Error("Manifesto da cópia: histórico mal descrito.");
    }
    const Json* list = j.find("arquivos");
    if (!list || list->kind() != Json::Kind::Array) throw Error("Manifesto da cópia sem lista de arquivos.");
    std::set<std::string> names;
    tar::Limits limits;
    for (const Json& e : list->items()) {
        File f;
        f.path = tar::checked_name(e.str("caminho"), limits);
        if (!names.insert(f.path).second) throw Error("Manifesto da cópia: " + f.path + " repetido.");
        f.bytes = to_u64(e.str("bytes"), "tamanho");
        f.sha256 = e.str("sha256");
        if (f.sha256.size() != 64) throw Error("Manifesto da cópia: impressão digital de " + f.path + " ilegível.");
        f.modified = e.str("alterado_em");
        f.created = e.str("criado_em");
        f.creator = e.str("criado_por");
        if (f.bytes > UINT64_MAX / 2 - m.total) throw Error("Manifesto da cópia: tamanhos impossíveis.");
        m.total += f.bytes;
        m.files.push_back(std::move(f));
    }
    if (const Json* dirs = j.find("pastas"); dirs && dirs->kind() == Json::Kind::Array)
        for (const Json& d : dirs->items()) m.folders.push_back(tar::checked_name(d.text(), limits));
    if (to_u64(j.str("bytes"), "tamanho total") != m.total)
        throw Error("Manifesto da cópia: tamanho total não confere.");
    if (const Json* sig = j.find("assinatura")) {
        if (!sig->is_object()) throw Error("Manifesto da cópia: assinatura mal descrita.");
        m.signer = single_line(sig->str("nome"), "Assinatura", 160);
        const auto pub = assinatura::parse_public(sig->str("chave"));
        if (!pub) throw Error("Manifesto da cópia: a chave da assinatura não é uma chave SSH.");
        m.signer_key = pub->line();
        m.signer_fingerprint = sig->str("impressao");
        if (m.signer_fingerprint != pub->fingerprint())
            throw Error("Manifesto da cópia: a impressão digital não é a da chave declarada.");
        // A key that signs a copy is in the origin it carries: who signs is part of the history of the project.
        if (!origem::key_of(m.origin, m.signer_fingerprint))
            throw Error("Manifesto da cópia: a chave que assina não está registrada na origem do projeto.");
    }
    return m;
}

std::string folder(const Workspace& w) { return files::join(w.root(), std::string(kFolder)); }

Contents survey(const Workspace& w, const std::string& id) {
    const std::string root = w.project_path(id);
    Walked walked;
    walk(root, "", 0, walked);
    Contents c;
    c.files = walked.files.size();
    c.folders = walked.folders.size();
    for (const auto& [path, e] : walked.files) c.bytes += e.size;
    c.skipped = walked.skipped;
    const History h(root);
    if (h.active()) {
        c.versions = h.count();
        bool ok = false;
        const std::string status = h.ask({"status", "--porcelain", "--untracked-files=all"}, &ok);
        if (ok)
            for (const std::string& line : text::lines(status)) c.pending += !text::trim(line).empty();
    }
    return c;
}

Exported write(const Workspace& w, const std::string& id, const std::string& destination, const assinatura::Key* key) {
    check_gzip();
    const Project project = w.project(id);
    const std::string root = w.project_path(id);
    if (const std::string why = origem::divergence(w, id); !why.empty())
        throw Error("A origem do projeto foi alterada fora do Studium (" + why +
                    "). Restaure-a pelas versões antes de exportar.");
    Manifest m;
    m.studium = std::string(kVersion);
    m.exported = iso_now();
    m.exporter = w.setting("author");
    m.project = project.id;
    m.title = project.title;
    m.origin = origem::read(w, id);
    if (!m.origin.recorded)
        throw Error("O projeto ainda não tem a origem registrada. Execute: projeto origem -p " + id);
    if (key) {
        m.signer = w.setting("author");
        m.signer_key = key->pub.line();
        m.signer_fingerprint = key->pub.fingerprint();
        if (m.signer.empty())
            throw Error(
                "Para assinar, a autoria precisa estar configurada: Configuração geral, ou config define autor");
        if (!origem::key_of(m.origin, m.signer_fingerprint))
            throw Error("A chave ainda não está registrada na origem do projeto.");
    }

    const std::string target_folder = destination.empty() ? folder(w) : files::expand(destination);
    files::make_directories(target_folder, 0700);
    files::Temporary area;  // the bundle, before it goes into the copy

    Exported result;
    const History h(root);
    if (h.active() && !h.head().empty()) {
        const Git git;
        const std::string bundle = area.file("historico.bundle");
        const auto made = git.run({"-C", root, "bundle", "create", "--quiet", bundle, "--all"});
        if (!made.ok())
            throw Error("O histórico não pôde ser empacotado: " + text::trim(text::lines(made.err + "\n").front()) +
                        ".");
        m.history = true;
        m.bundle_sha256 = hash_file(bundle, m.bundle_bytes);
        m.head = h.head();
        m.roots = h.roots();
        m.versions = h.count();
        result.versions = m.versions;
    }
    Walked walked;
    walk(root, "", 0, walked);
    const auto created = m.history ? creations(h) : std::map<std::string, std::pair<std::string, std::string>>{};
    for (const auto& [path, e] : walked.files) {
        File f;
        f.path = path;
        f.sha256 = hash_file(files::join(root, path), f.bytes);
        f.modified = iso_of(e.modified);
        if (const auto it = created.find(path); it != created.end()) {
            f.created = it->second.first;
            f.creator = it->second.second;
        }
        m.total += f.bytes;
        m.files.push_back(std::move(f));
    }
    m.folders = walked.folders;
    if (m.history) {
        bool ok = false;
        const std::string status = h.ask({"status", "--porcelain", "--untracked-files=all"}, &ok);
        if (ok)
            for (const std::string& line : text::lines(status)) m.pending += !text::trim(line).empty();
    }
    result.skipped = walked.skipped;
    result.files = m.files.size();

    Producer producer;
    const long long now = static_cast<long long>(::time(nullptr));
    const std::string manifest_text = m.json().dump() + "\n";
    producer.items.push_back({std::string(kManifest), {}, manifest_text, 0, {}, now, false});
    if (key) {
        // The manifest holds the SHA-256 of every file and of the history: signed, it signs the whole copy.
        producer.items.push_back(
            {std::string(kSignature), {}, assinatura::sign(*key, manifest_text), 0, {}, now, false});
        result.signer = m.signer;
        result.signer_fingerprint = m.signer_fingerprint;
    }
    if (m.history)
        producer.items.push_back(
            {std::string(kBundle), area.file("historico.bundle"), {}, m.bundle_bytes, m.bundle_sha256, now, false});
    for (const std::string& f : m.folders) producer.items.push_back({"projeto/" + f, {}, {}, 0, {}, now, true});
    for (std::size_t i = 0; i < m.files.size(); ++i)
        producer.items.push_back({"projeto/" + m.files[i].path,
                                  files::join(root, m.files[i].path),
                                  {},
                                  m.files[i].bytes,
                                  m.files[i].sha256,
                                  walked.files[i].second.modified,
                                  false});

    const std::string base = project.id + "-" + Moment::now().date.iso();
    std::string name = base + std::string(kExtension);
    for (int n = 2; files::exists(files::join(target_folder, name)); ++n)
        name = base + "-" + std::to_string(n) + std::string(kExtension);
    Output out(files::join(target_folder, files::temporary_prefix() + name), 0600);
    Sha256 whole;
    std::uint64_t written = 0;
    const auto run = process::filter({"gzip", "-n", "-6", "-c"}, std::ref(producer), [&](std::string_view piece) {
        out.put(piece);
        whole.update(piece);
        written += piece.size();
        return true;
    });
    if (!run.ok()) throw Error("O gzip não terminou a cópia: " + text::trim(run.err) + ".");
    out.close();
    const std::string final_path = files::join(target_folder, name);
    files::rename(out.path, final_path);
    out.kept = true;
    result.file = final_path;
    result.fingerprint = whole.hex();
    result.bytes = written;
    return result;
}

Summary describe(const std::string& file, const Workspace* w) {
    Reading r(Reading::Mode::Describe, {});
    read_copy(file, r);
    if (!r.manifest) throw Error("Isto não é uma cópia do Studium.");
    Summary s;
    s.file = file;
    s.manifest = *r.manifest;
    s.signature = check_signature(r, w);
    if (const auto st = files::stat(file)) {
        s.bytes = st->size;
        s.modified = st->modified;
    }
    return s;
}

Summary verify(const Workspace& w, const std::string& file) {
    files::Temporary area(files::safe(w.root(), "Proiecta"));
    Reading r(Reading::Mode::Verify, area.path());
    read_copy(file, r);
    const Summary::Signature signature = check_signature(r, &w);
    refuse_bad(signature);
    const std::string project = area.file("projeto");
    files::make_directories(project);
    if (r.manifest->history) restore_history(area.path(), project, *r.manifest);
    check_origin(project, *r.manifest);
    Summary s;
    s.file = file;
    s.manifest = *r.manifest;
    s.bytes = r.whole_bytes;
    s.fingerprint = r.whole.hex();
    s.verified = true;
    s.signature = signature;
    return s;
}

namespace {
std::string when_text(const std::string& iso);  // below
}  // namespace

std::pair<std::string, std::string> imported_as(const Workspace& w, std::string_view fingerprint) {
    if (fingerprint.empty()) return {};
    const std::string mark = "SHA-256 " + std::string(fingerprint);
    for (const Project& p : w.projects()) {
        try {
            for (const origem::Event& e : origem::read(w, p.id).events)
                if (e.kind == "importação" && e.detail.find(mark) != std::string::npos) return {p.id, e.when};
        } catch (const Error&) {
            // an origin that cannot be read is reported where it is read; it hides no other project
        }
    }
    return {};
}

Imported import(const Workspace& w, const std::string& file, const std::string& as, bool again) {
    const std::string projects = files::safe(w.root(), "Proiecta");
    // The copy is described first: a name taken, or too little room, stops it before anything is written.
    const Summary first = describe(file);
    const std::string id = check_id(as.empty() ? first.manifest.project : as);
    if (files::exists(files::join(projects, id)))
        throw Error("Já existe o projeto " + id + ". Importe com outro identificador: projeto importa " +
                    files::shorten(file) + " --como " + id + "-2");
    const std::uint64_t need = first.manifest.total + 2 * first.manifest.bundle_bytes + kMargin;
    if (free_space(projects) < need)
        throw Error("Espaço insuficiente para importar a cópia: ela precisa de " +
                    std::to_string(need / (1u << 20) + 1) + " MB.");
    files::Temporary area(projects);  // on the same disk: the project is renamed into place at the end
    Reading r(Reading::Mode::Import, area.path());
    files::make_directories(area.file("projeto"));
    read_copy(file, r);
    const Summary::Signature signature = check_signature(r, &w);
    refuse_bad(signature);
    if (signature.state == Summary::Signature::Good && signature.trust == assinatura::Trust::Revoked)
        throw Error("Cópia recusada: assinada por " + r.manifest->signer + ", " + r.manifest->signer_fingerprint +
                    ", uma chave que você revogou. Para aceitá-la de novo: chave confirma " +
                    r.manifest->signer_fingerprint + " --confirmar");
    // The same file a second time is the same copy, not a new project: said, and nothing is made.
    const std::string whole = r.whole.hex();  // read once: the digest is then spent
    if (const auto [earlier, when] = imported_as(w, whole); !earlier.empty() && !again)
        throw Error("Esta cópia já foi importada como " + earlier + " em " + when_text(when) +
                    ". Nada foi feito. Para abri-la de novo como um projeto independente: projeto importa " +
                    files::shorten(file) + " --de-novo --como " + id + "-2");
    const std::string project = area.file("projeto");
    for (const std::string& f : r.manifest->folders) make_parents(project, f + "/x");
    if (r.manifest->history) restore_history(area.path(), project, *r.manifest);
    check_origin(project, *r.manifest);
    if (id != r.manifest->project) {
        Json ficha = Json::parse(files::read(files::join(project, "project.json")));
        ficha.set("id", id);
        files::write_atomic(files::join(project, "project.json"), ficha.dump() + "\n", 0600);
    }
    ::chmod(files::join(project, "project.json").c_str(), 0600);
    ::chmod(files::join(project, std::string(origem::kFile)).c_str(), 0400);
    try {
        files::rename_new(project, files::join(projects, id));  // never over a project made there meanwhile
    } catch (const Error&) {
        if (files::exists(files::join(projects, id)))
            throw Error("Já existe o projeto " + id + ": ele foi criado durante a importação. Nada foi substituído.");
        throw;
    }
    Summary s;
    s.file = file;
    s.manifest = *r.manifest;
    s.bytes = r.whole_bytes;
    s.fingerprint = whole;
    s.verified = true;
    s.signature = signature;
    // The first copy from a key makes it known here, under the name it signed as, as ~/.ssh/known_hosts does:
    // the next copy from another key with the same name is said. Only a signature that was checked makes a key
    // known: one that could not be checked (no ssh-keygen, an older OpenSSH) is never remembered.
    if (s.manifest.signed_copy() && signature.state == Summary::Signature::Good)
        assinatura::remember(w, {s.manifest.signer, s.manifest.signer_key, s.manifest.signer_fingerprint, iso_now(),
                                 "cópia " + files::name(file), false, assinatura::Decision::seen, true});
    return {id, s};
}

std::vector<Summary> received(const Workspace& w) {
    std::vector<Summary> out;
    const std::string dir = folder(w);
    for (const files::Entry& e : files::list(dir)) {
        if (!e.regular || e.link || files::extension(e.name) != kExtension || e.name.front() == '.') continue;
        try {
            out.push_back(describe(files::join(dir, e.name), &w));
        } catch (const Error& err) {
            Summary broken;
            broken.file = files::join(dir, e.name);
            broken.bytes = e.size;
            broken.modified = e.modified;
            broken.manifest.title = err.what();
            out.push_back(std::move(broken));
        }
    }
    std::sort(out.begin(), out.end(), [](const Summary& a, const Summary& b) { return a.modified > b.modified; });
    return out;
}

namespace {

Result said(std::string message, std::string open = {}) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    r.open = std::move(open);
    return r;
}

std::string size_text(std::uint64_t bytes) { return text::size(bytes); }

std::string when_text(const std::string& iso) {
    const auto d = Date::parse(iso.substr(0, std::min<std::size_t>(iso.size(), 10)), Date{0});
    if (!d) return iso;
    return d->br() + (iso.size() >= 16 ? " " + iso.substr(11, 5) : "");
}

std::string origin_text(const origem::Origin& o) {
    std::string out =
        "Autoria original: " + (o.authors.empty() ? std::string("não registrada") : text::join(o.authors, "; ")) +
        "\nCriação: " + when_text(o.created) + "\n";
    for (const origem::Coauthor& c : o.coauthors)
        out += "Coautoria: " + c.name + ", acrescentada por " + c.by + " em " + when_text(c.when) + "\n";
    for (const origem::KeyRecord& k : o.keys)
        out += "Chave de " + k.name + ": " + k.fingerprint + (k.kind.empty() ? "" : " (" + k.kind + ")") + ", desde " +
               when_text(k.when) + "\n";
    // The roles in force; each one given or taken is among the events below, with who and when.
    for (const credito::Contribution& k : credito::contributions(o)) {
        if (k.roles.empty()) continue;
        std::vector<std::string> labels;
        for (const credito::Role* r : k.roles) labels.emplace_back(r->label);
        out += "Papéis de " + k.person + ": " + text::join(labels, ", ") +
               (k.standing == credito::Standing::Collaborator ? " (colaboração)" : "") + "\n";
    }
    for (const origem::Event& e : o.events)
        out += "  " + when_text(e.when) + "  " + e.kind + (e.who.empty() ? "" : ", " + e.who) +
               (e.detail.empty() ? "" : ": " + e.detail) + "\n";
    return out;
}

std::string signature_text(const Summary& s) {
    const Manifest& m = s.manifest;
    if (!m.signed_copy()) return "sem assinatura";
    switch (s.signature.state) {
        case Summary::Signature::Good:
            return "válida, de " + m.signer + ", " + m.signer_fingerprint + "; " +
                   std::string(assinatura::label(s.signature.trust)) +
                   (s.signature.trust_detail.empty() ? "" : ", " + s.signature.trust_detail);
        case Summary::Signature::Bad: return "não confere (" + s.signature.why + ")";
        case Summary::Signature::Unchecked:
            return "de " + m.signer + ", " + m.signer_fingerprint + ", não conferida: " + s.signature.why;
        case Summary::Signature::None: break;
    }
    return "sem assinatura";
}

std::string summary_text(const Summary& s) {
    const Manifest& m = s.manifest;
    std::string out = "Projeto: " + m.title + " (" + m.project + ")\n";
    out += origin_text(m.origin);
    out += "Exportada por " + (m.exporter.empty() ? std::string("autoria não configurada") : m.exporter) + " em " +
           when_text(m.exported) + ", Studium " + m.studium + "\n";
    out += text::count(static_cast<long>(m.files.size()), "arquivo", "arquivos") + ", " + size_text(m.total);
    out += m.history ? ", " + text::count(m.versions, "versão", "versões") + " de histórico\n" : ", sem histórico\n";
    out += "Assinatura: " + signature_text(s) + "\n";
    if (!s.fingerprint.empty()) out += "Impressão digital (SHA-256): " + s.fingerprint + "\n";
    return out;
}

}  // namespace

std::vector<Command> commands() {
    return {
        {"projeto exporta",
         "projeto exportar;projeto copia",
         "",
         "Grava uma cópia do projeto inteiro, com o histórico e a origem, num arquivo .studium",
         {{"destino", "", "<pasta>", "onde gravar; ~/Studium/Copias por padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string id = c.need_project();
             if (origem::ensure(c.workspace, id))
                 record_change(c, "Origem do projeto registrada", {std::string(origem::kFile), "project.json"});
             // The key that signs, when there is one: recorded in the origin before the copy is made, so that the
             // history inside the copy already says who signs it.
             std::optional<assinatura::Key> key = assinatura::chosen(c.workspace);
             std::string unsigned_why;
             if (key && !assinatura::available()) {
                 unsigned_why = assinatura::missing() == "sem o ssh-keygen"
                                    ? "sem o ssh-keygen (pacote openssh-client)"
                                    : "OpenSSH anterior ao 8.0, que não assina arquivos";
                 key.reset();
             } else if (!key) {
                 unsigned_why = assinatura::setting(c.workspace) == "nenhuma" ? "chave nenhuma, na configuração"
                                                                              : "nenhuma chave SSH encontrada";
             }
             if (key) {
                 const std::string me = c.workspace.setting("author");
                 if (me.empty())
                     throw Error(
                         "Para assinar, configure a autoria: Configuração geral, ou config define autor \"Nome\"");
                 // The key goes into the origin, in a version recorded before the copy: the copy carries it.
                 const origem::Added added = origem::add_key(c.workspace, id, me, key->pub.line());
                 if (added != origem::Added::Already)
                     record_change(c,
                                   (added == origem::Added::New ? "Chave de assinatura registrada: "
                                                                : "Chave de assinatura reposta na origem: ") +
                                       me + ", " + key->pub.fingerprint(),
                                   {std::string(origem::kFile)});
                 assinatura::remember(c.workspace, {me, key->pub.line(), key->pub.fingerprint(), iso_now(),
                                                    "chave deste Studium", true});
             }
             const Exported e = write(c.workspace, id, a.get("destino"), key ? &*key : nullptr);
             origem::append(c.workspace, id,
                            {"exportação",
                             {},
                             {},
                             files::name(e.file) + " · SHA-256 " + e.fingerprint +
                                 (e.signer.empty() ? " · sem assinatura" : " · assinada, " + e.signer_fingerprint)});
             record_change(c, "Cópia do projeto exportada: " + files::name(e.file), {std::string(origem::kFile)});
             Result r = said((e.signer.empty() ? "Cópia gravada, sem assinatura (" + unsigned_why + "): "
                                               : "Cópia gravada e assinada: ") +
                             files::shorten(e.file) + " (" + size_text(e.bytes) + "). SHA-256 " +
                             e.fingerprint.substr(0, 16) + "…");
             r.text = "Arquivo: " + files::shorten(e.file) + "\nImpressão digital (SHA-256): " + e.fingerprint + "\n" +
                      (e.signer.empty() ? "Sem assinatura: " + unsigned_why + "\n"
                                        : "Assinada por " + e.signer + ", chave " + e.signer_fingerprint + "\n") +
                      text::count(static_cast<long>(e.files), "arquivo", "arquivos") +
                      (e.versions ? ", " + text::count(e.versions, "versão", "versões") + " de histórico" : "") + "\n";
             for (const std::string& skip : e.skipped) r.text += "Fora da cópia: " + skip + "\n";
             r.json = Json::object()
                          .set("arquivo", e.file)
                          .set("sha256", e.fingerprint)
                          .set("assinada", !e.signer.empty())
                          .set("chave", e.signer_fingerprint)
                          .set("bytes", static_cast<long long>(e.bytes))
                          .set("arquivos", static_cast<long long>(e.files))
                          .set("versoes", static_cast<long long>(e.versions));
             return r;
         }},
        {"projeto importa",
         "projeto importar",
         "<arquivo>",
         "Abre uma cópia .studium como projeto deste espaço, depois de conferir tudo",
         {{"como", "", "<id>", "outro identificador, quando o da cópia já existe"},
          {"de-novo", "", "", "abre como projeto independente uma cópia já importada aqui"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string file = files::expand(a.rest());
             const Imported got = import(c.workspace, file, a.get("como"), a.has("de-novo"));
             const Manifest& m = got.summary.manifest;
             // The arrival is part of the origin: from whom, when it left, and which file it was.
             const Summary::Signature& sig = got.summary.signature;
             origem::append(c.workspace, got.id,
                            {"importação",
                             {},
                             {},
                             files::name(file) + " · exportada por " + m.exporter + " em " + when_text(m.exported) +
                                 " · SHA-256 " + got.summary.fingerprint +
                                 (m.signed_copy() ? " · assinada por " + m.signer + ", " + m.signer_fingerprint + ", " +
                                                        (sig.state == Summary::Signature::Unchecked
                                                             ? std::string("não conferida")
                                                             : std::string(assinatura::label(sig.trust)))
                                                  : " · sem assinatura")});
             const std::string kept = std::string(kReceived) + "/recebida-" + Moment::now().date.iso() + "-" +
                                      got.summary.fingerprint.substr(0, 12) + ".json";
             const std::string root = c.workspace.project_path(got.id);
             files::make_directories(files::safe(root, std::string(kReceived)));
             files::write_atomic(files::safe(root, kept), m.json().dump() + "\n", 0400);
             Context here{c.workspace, got.id, c.interactive};
             record_change(here,
                           "Cópia importada: " + files::name(file) + ", exportada por " + m.exporter + " em " +
                               when_text(m.exported),
                           {std::string(origem::kFile), kept, "project.json"});
             Result r = said(
                 "Projeto importado: " + got.id + ". Autoria original: " +
                     (m.origin.authors.empty() ? std::string("não registrada") : text::join(m.origin.authors, "; ")) +
                     ".",
                 got.id);
             r.text = summary_text(got.summary);
             r.json = Json::object()
                          .set("projeto", got.id)
                          .set("sha256", got.summary.fingerprint)
                          .set("assinatura", signature_text(got.summary));
             return r;
         }},
        {"projeto confere",
         "projeto conferir",
         "<arquivo>",
         "Confere uma cópia .studium por inteiro, sem importá-la",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Summary s = verify(c.workspace, files::expand(a.rest()));
             Result r;
             r.message = "Cópia íntegra: " + s.manifest.title + ". " +
                         (s.manifest.signed_copy() ? "Assinatura " + signature_text(s) + ". "
                                                   : std::string("Sem assinatura. ")) +
                         "SHA-256 " + s.fingerprint.substr(0, 16) + "…";
             r.text = summary_text(s);
             r.json = s.manifest.json();
             r.json.set("sha256_do_arquivo", s.fingerprint);
             return r;
         }},
        {"projeto origem",
         "",
         "",
         "Mostra a autoria original, a data de criação e o que aconteceu ao projeto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             const std::string id = c.need_project();
             Result r;
             if (origem::ensure(c.workspace, id)) {
                 record_change(c, "Origem do projeto registrada", {std::string(origem::kFile), "project.json"});
                 r.changed = true;
             }
             const origem::Origin o = origem::read(c.workspace, id);
             const std::string why = origem::divergence(c.workspace, id);
             r.text = origin_text(o);
             for (const std::string& v : origem::chain_at(c.workspace.project_path(id)).ignored)
                 r.text += "Versão que tentou mudar a origem, desconsiderada: " + v + "\n";
             r.message = why.empty()
                             ? "Origem íntegra: " + origem::authorship(o) + ", desde " + when_text(o.created) + "."
                             : "A origem foi alterada fora do Studium: " + why + ".";
             r.json = origem::to_json(o);
             r.json.set("integra", why.empty());
             return r;
         }},
        {"projeto coautoria",
         "",
         "<nome>",
         "Acrescenta uma coautoria ao projeto; a autoria original não muda",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string id = c.need_project();
             origem::add_coauthor(c.workspace, id, a.rest());
             record_change(c, "Coautoria acrescentada: " + text::trim(a.rest()),
                           {std::string(origem::kFile), "project.json"});
             return said("Coautoria acrescentada: " + text::trim(a.rest()) +
                         ". Autoria: " + origem::authorship_of(c.workspace, id) + ".");
         }},
        {"copias lista",
         "copias",
         "",
         "Lista as cópias de projetos em ~/Studium/Copias",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             Result r;
             r.heads = {"Arquivo", "Projeto", "Autoria", "Exportada em", "Por", "Tamanho"};
             r.json = Json::array();
             for (const Summary& s : received(c.workspace)) {
                 const Manifest& m = s.manifest;
                 r.rows.push_back({files::name(s.file), m.title, text::join(m.origin.authors, "; "),
                                   when_text(m.exported), m.exporter, size_text(s.bytes)});
                 r.json.push(Json::object()
                                 .set("arquivo", s.file)
                                 .set("projeto", m.project)
                                 .set("titulo", m.title)
                                 .set("exportada_em", m.exported)
                                 .set("exportada_por", m.exporter));
             }
             if (r.rows.empty()) r.message = "Nenhuma cópia em " + files::shorten(folder(c.workspace)) + ".";
             return r;
         }},
    };
}

}  // namespace studium::copia
