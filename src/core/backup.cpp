#include "core/backup.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <optional>
#include <set>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/log.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/tar.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/catalog.hpp"

namespace studium::backup {

namespace {

constexpr long long kFormat = 1;
constexpr std::uint64_t kManifestMax = 256ull << 20;
constexpr std::uint64_t kMargin = 32ull << 20;

tar::Limits limits() {
    tar::Limits l;
    l.total = 1ull << 44;
    l.file = 1ull << 40;
    l.entries = 4'000'000;
    l.name = 4096;
    l.depth = 64;
    return l;
}

// A file read in pieces, never through a link, never a fifo or a device.
struct Reader {
    int fd = -1;
    explicit Reader(const std::string& path)
        : fd(::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK)) {
        struct ::stat st {};
        if (fd >= 0 && (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode))) {
            ::close(fd);
            fd = -1;
            errno = EINVAL;
        }
    }
    ~Reader() {
        if (fd >= 0) ::close(fd);
    }
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
    // Bytes read into `buffer`, 0 at the end; throws on a read error.
    std::size_t read(char* buffer, std::size_t capacity, const std::string& what) {
        for (;;) {
            const ssize_t n = ::read(fd, buffer, capacity);
            if (n >= 0) return static_cast<std::size_t>(n);
            if (errno == EINTR || errno == EAGAIN) continue;
            throw Error("Não foi possível ler " + what + ": " + std::strerror(errno) + ".");
        }
    }
};

// A file being written, removed unless kept: nothing half written stays behind.
struct Writer {
    std::string path;
    int fd = -1;
    bool kept = false;
    Writer(std::string p, mode_t mode) : path(std::move(p)) {
        fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
        if (fd < 0) throw Error("Não foi possível criar " + files::shorten(path) + ": " + std::strerror(errno) + ".");
    }
    void put(std::string_view piece) {
        while (!piece.empty()) {
            const ssize_t n = ::write(fd, piece.data(), piece.size());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0)
                throw Error("Não foi possível gravar " + files::shorten(path) + ": " +
                            std::strerror(n == 0 ? ENOSPC : errno) + ".");
            piece.remove_prefix(static_cast<std::size_t>(n));
        }
    }
    void close() {
        if (fd < 0) return;
        const bool synced = ::fsync(fd) == 0;
        const bool closed = ::close(fd) == 0;
        fd = -1;
        if (!synced || !closed)
            throw Error("Não foi possível concluir " + files::shorten(path) + ": " + std::strerror(errno) + ".");
    }
    ~Writer() {
        if (fd >= 0) ::close(fd);
        if (!kept) ::unlink(path.c_str());
    }
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
};

std::string digest_of(const std::string& path, std::uint64_t* size = nullptr) { return files::sha256_of(path, size); }

std::string real(const std::string& path) {
    char out[PATH_MAX];
    return ::realpath(path.c_str(), out) ? std::string(out) : std::string();
}

bool inside(const std::string& path, const std::string& folder) {
    return path == folder || text::starts_with(path, folder + "/");
}

std::uint64_t free_space(const std::string& folder) {
    struct ::statvfs s {};
    if (::statvfs(folder.c_str(), &s) != 0) return UINT64_MAX;
    return static_cast<std::uint64_t>(s.f_bavail) * s.f_frsize;
}

bool editor_leftover(std::string_view name) {
    return text::ends_with(name, "~") || text::starts_with(name, ".#") || text::ends_with(name, ".swp") ||
           text::ends_with(name, ".swo") || (name.size() > 2 && name.front() == '#' && name.back() == '#');
}

// A private key never goes in a backup, wherever it was left: what its first bytes say is enough.
bool private_key(const std::string& path, std::uint64_t size) {
    if (size > (64u << 10)) return false;
    Reader in(path);
    if (in.fd < 0) return false;
    char head[256];
    const std::size_t n = in.read(head, sizeof head, path);
    const std::string_view start(head, n);
    // age-keygen writes two comment lines before the key; PuTTY has its own header.
    return start.find("PRIVATE KEY-----") != std::string_view::npos ||
           start.find("AGE-SECRET-KEY-1") != std::string_view::npos || text::starts_with(start, "PuTTY-User-Key-File-");
}

void walk(const std::string& root, const std::string& relative, const Choice& c, Plan& p) {
    const std::string folder = relative.empty() ? root : files::join(root, relative);
    std::vector<files::Entry> entries = files::list(folder);
    std::sort(entries.begin(), entries.end(),
              [](const files::Entry& a, const files::Entry& b) { return a.name < b.name; });
    for (const files::Entry& e : entries) {
        const std::string path = relative.empty() ? e.name : relative + "/" + e.name;
        if (text::starts_with(e.name, ".studium-tmp-") || text::starts_with(e.name, ".studium-tx-")) continue;
        if (relative.empty()) {
            if (c.diarium_only && e.name != "Diarium") {
                p.left.push_back({path, "fora do diário: diario backup leva só o Diarium"});
                continue;
            }
            if (e.name == "Diarium" && !c.diarium && !c.diarium_only) {
                p.left.push_back({path, "diário pessoal: entra só com --diario"});
                continue;
            }
            if (e.name == "Lixeira" && !c.trash) {
                p.left.push_back({path, "projetos excluídos: entram só com --lixeira"});
                continue;
            }
            if (e.name == "Copias" && !c.received) {
                p.left.push_back({path, "cópias recebidas: entram só com --copias"});
                continue;
            }
        }
        if (relative == ".studium") {
            if (e.name == "transacoes" || e.name == "escrita.lock" || files::extension(e.name) == ".log") {
                p.left.push_back({path, "estado do programa, refeito ao usar"});
                continue;
            }
            if (e.name == "backups.json") {
                p.left.push_back({path, "a lista dos backups deste computador, que apontam para os seus discos"});
                continue;
            }
        }
        if (!text::valid_utf8(path) || text::has_control(path)) {
            p.left.push_back({text::printable(path), "nome fora do UTF-8 ou com caractere de controle: renomeie-o"});
            continue;
        }
        if (e.link) {
            p.left.push_back({path, "vínculo simbólico: não é seguido"});
            continue;
        }
        if (e.directory) {
            p.folders.push_back(path);
            walk(root, path, c, p);
            continue;
        }
        if (!e.regular) {
            p.left.push_back({path, "não é um arquivo comum"});
            continue;
        }
        if (editor_leftover(e.name)) {
            p.left.push_back({path, "cópia de editor"});
            continue;
        }
        const std::string full = files::join(root, path);
        if (private_key(full, e.size)) {
            p.left.push_back({path, "chave privada: nunca vai num backup"});
            continue;
        }
        p.items.push_back({path, e.size, {}, e.modified});
        p.total += e.size;
    }
}

std::string stamp_now() {
    const Moment m = Moment::now();
    char out[32];
    std::snprintf(out, sizeof out, "%04d%02d%02d-%02d%02d%02d", m.date.year(), m.date.month(), m.date.day(),
                  m.minutes / 60, m.minutes % 60, static_cast<int>(std::time(nullptr) % 60));
    return out;
}

// The tar stream of a backup, made in pieces for the pipeline: the manifest first, then the folders and the files,
// each checked again as it is read: one that changed since its SHA-256 was taken stops the backup.
class Producer {
public:
    Producer(const std::string& root, const Manifest& m, std::string manifest_text, const Step& step)
        : root_(root), m_(m), manifest_(std::move(manifest_text)), step_(step) {
        pending_ = tar::header(kManifest, manifest_.size(), false, 0) + manifest_ + tar::padding(manifest_.size());
    }
    std::size_t operator()(char* buffer, std::size_t capacity) {
        while (pending_.size() - offset_ == 0) {
            pending_.clear();
            offset_ = 0;
            if (!next()) return 0;
        }
        const std::size_t n = std::min(capacity, pending_.size() - offset_);
        std::memcpy(buffer, pending_.data() + offset_, n);
        offset_ += n;
        return n;
    }

private:
    bool next() {
        if (folder_ < m_.folders.size()) {
            pending_ = tar::header(std::string(kInside) + m_.folders[folder_++], 0, true, 0);
            return true;
        }
        if (input_) {
            std::string buffer(1 << 16, '\0');
            const std::size_t n = input_->read(buffer.data(), buffer.size(), current().path);
            if (n > 0) {
                read_ += n;
                if (read_ > current().bytes) changed();
                // Also inside a large file: a cancellation is heard within a few megabytes.
                if (step_ && read_ % (4u << 20) < n)
                    step_("gravação dos arquivos", static_cast<long>(item_), static_cast<long>(m_.items.size()));
                hash_.update(std::string_view(buffer.data(), n));
                buffer.resize(n);
                pending_ = std::move(buffer);
                return true;
            }
            if (read_ != current().bytes || hash_.hex() != current().sha256) changed();
            input_.reset();
            pending_ = tar::padding(current().bytes);
            ++item_;
            if (step_) step_("gravação dos arquivos", static_cast<long>(item_), static_cast<long>(m_.items.size()));
            if (!pending_.empty()) return true;
        }
        if (item_ < m_.items.size()) {
            const Item& it = current();
            input_.emplace(files::join(root_, it.path));
            if (input_->fd < 0) changed();
            hash_ = Sha256();
            read_ = 0;
            pending_ = tar::header(std::string(kInside) + it.path, it.bytes, false, it.modified);
            return true;
        }
        if (!ended_) {
            ended_ = true;
            pending_ = tar::end();
            return true;
        }
        return false;
    }
    const Item& current() const { return m_.items[item_]; }
    [[noreturn]] void changed() const {
        throw Error(current().path + " mudou durante o backup. Nada foi gravado; tente de novo.");
    }
    const std::string& root_;
    const Manifest& m_;
    std::string manifest_;
    const Step& step_;
    std::string pending_;
    std::size_t offset_ = 0, folder_ = 0, item_ = 0;
    std::optional<Reader> input_;
    Sha256 hash_;
    std::uint64_t read_ = 0;
    bool ended_ = false;
};

bool age_file(const std::string& path) {
    if (files::extension(path) == ".age") return true;
    Reader in(path);
    if (in.fd < 0) return false;
    char head[32];
    const std::size_t n = in.read(head, sizeof head, path);
    return text::starts_with(std::string_view(head, n), "age-encryption.org/v1");
}

// One encrypted by a passphrase says so in its header ("-> scrypt").
bool passphrase_file(const std::string& path) {
    Reader in(path);
    if (in.fd < 0) return false;
    std::string head(4096, '\0');
    const std::size_t n = in.read(head.data(), head.size(), path);
    head.resize(n);
    return head.find("\n-> scrypt ") != std::string::npos;
}

void need_age() {
    if (process::which("age").empty())
        throw Error("O age não foi encontrado: sem ele o backup não é cifrado, e nada foi gravado. No Mint/Ubuntu: "
                    "sudo apt install age");
}

// Reads an archive (already decrypted, or plain) through gzip and the tar reader, checking every file against the
// manifest; `put` (when given) receives each file of the workspace, to write it somewhere.
struct Check {
    std::optional<Manifest> manifest;
    std::string manifest_raw;
    bool in_manifest = false;
    std::string current;
    const Item* item = nullptr;
    std::map<std::string, const Item*> expected;
    std::set<std::string> seen;
    Sha256 hash;
    std::uint64_t bytes = 0;
    std::function<void(const std::string&, bool folder, const Item*)> begin;
    std::function<void(std::string_view)> data;
    std::function<void(const Item&)> done;

    void folder(const std::string& path) {
        if (!manifest) throw Error("Backup danificado: o manifesto não vem primeiro.");
        if (!text::starts_with(path, kInside)) throw Error("Backup danificado: pasta fora do espaço, " + path + ".");
        if (begin) begin(path.substr(kInside.size()), true, nullptr);
    }
    void file(const std::string& path, std::uint64_t size) {
        if (!manifest) {
            if (path != kManifest) throw Error("Isto não é um backup do Studium: falta o manifesto no começo.");
            if (size > kManifestMax) throw Error("Backup danificado: manifesto grande demais.");
            in_manifest = true;
            return;
        }
        if (!text::starts_with(path, kInside)) throw Error("Backup danificado: arquivo fora do espaço, " + path + ".");
        current = path.substr(kInside.size());
        const auto it = expected.find(current);
        if (it == expected.end()) throw Error("Backup danificado: " + current + " não está no manifesto.");
        if (!seen.insert(current).second) throw Error("Backup danificado: " + current + " repetido.");
        if (it->second->bytes != size) throw Error("Backup danificado: " + current + " não tem o tamanho declarado.");
        item = it->second;
        hash = Sha256();
        bytes = 0;
        if (begin) begin(current, false, item);
    }
    void piece(std::string_view p) {
        if (in_manifest) {
            manifest_raw.append(p);
            return;
        }
        hash.update(p);
        bytes += p.size();
        if (data) data(p);
    }
    void end() {
        if (in_manifest) {
            in_manifest = false;
            try {
                manifest = Manifest::from(Json::parse_strict(manifest_raw, 8'000'000));
            } catch (const std::exception& e) {
                std::string why = e.what();
                if (!why.empty() && why.back() == '.') why.pop_back();
                throw Error("Manifesto do backup ilegível: " + why + ".");
            }
            for (const Item& i : manifest->items) expected[i.path] = &i;
            return;
        }
        if (hash.hex() != item->sha256) throw Error("Backup danificado: " + current + " não confere com o manifesto.");
        if (done) done(*item);
    }
    void finish() const {
        if (!manifest) throw Error("Isto não é um backup do Studium: falta o manifesto.");
        if (seen.size() != manifest->items.size()) {
            for (const Item& i : manifest->items)
                if (!seen.count(i.path)) throw Error("Backup incompleto: falta " + i.path + ".");
        }
    }
};

// The whole file through age (when encrypted), gzip and the reader. Returns the SHA-256 and size of the file.
std::pair<std::string, std::uint64_t> read_archive(const std::string& file, const std::string& identity, Check& c) {
    const bool encrypted = age_file(file);
    std::string source = file;
    std::optional<files::Temporary> clear;  // what age decrypted in the terminal: private, gone at the end
    std::vector<std::vector<std::string>> stages;
    if (encrypted) {
        need_age();
        if (identity.empty() && !passphrase_file(file))
            throw Error("Este backup é cifrado para uma chave: informe-a com --identidade <arquivo> (a chave age, ou "
                        "a chave SSH privada, que só o age lê).");
        if (identity.empty()) {
            // age asks for the passphrase in the terminal itself; what it opens goes to a private area.
            clear.emplace();
            const std::string out = clear->file("backup.tar.gz");
            const int code = process::with_terminal({process::which("age"), "-d", "-o", out, file},
                                                    "o age pede a senha do backup " + files::name(file));
            if (code < 0) throw Error("A senha do backup é pedida no terminal, e aqui não há terminal.");
            if (code != 0 || !files::is_file(out))
                throw Error("O age não abriu o backup: a senha não confere, ou o arquivo foi alterado.");
            source = out;
        } else {
            stages.push_back({process::which("age"), "-d", "-i", files::expand(identity)});
        }
    }
    stages.push_back({"gzip", "-dc"});
    Reader in(source);
    if (in.fd < 0) throw Error("Não foi possível abrir " + files::shorten(file) + ": " + std::strerror(errno) + ".");
    Sha256 whole;
    std::uint64_t whole_bytes = 0;
    tar::Reader reader({[&](const std::string& p) { c.folder(p); },
                        [&](const std::string& p, std::uint64_t size, long long) { c.file(p, size); },
                        [&](std::string_view piece) { c.piece(piece); }, [&] { c.end(); }},
                       limits());
    const process::Filtered run = process::pipeline(
        stages,
        [&](char* buffer, std::size_t capacity) {
            const std::size_t n = in.read(buffer, capacity, files::shorten(file));
            if (source == file) {
                whole.update(std::string_view(buffer, n));
                whole_bytes += n;
            }
            return n;
        },
        [&](std::string_view piece) {
            reader.feed(piece);
            return true;
        });
    if (!run.ok()) {
        const std::string why = text::trim(run.err);
        if (encrypted && !identity.empty())
            throw Error("O age não abriu o backup com " + files::shorten(identity) +
                        (why.empty() ? std::string(".") : ": " + text::lines(why).front() + "."));
        throw Error("Backup danificado: o gzip não o leu" +
                    (why.empty() ? std::string(".") : " (" + text::lines(why).front() + ")."));
    }
    reader.finish();
    c.finish();
    if (source != file) return {digest_of(file, &whole_bytes), whole_bytes};
    return {whole.hex(), whole_bytes};
}

std::string sidecar_of(const std::string& file) { return file + ".sha256"; }

std::optional<std::string> sidecar_digest(const std::string& file) {
    const files::Loaded l = files::load(sidecar_of(file), 4096);
    if (!l.ok() || l.bytes.size() < 64) return std::nullopt;
    return l.bytes.substr(0, 64);
}

bool backup_name(std::string_view name) {
    return text::starts_with(name, kPrefix) &&
           (text::ends_with(name, ".tar.gz") || text::ends_with(name, ".tar.gz.age"));
}

std::string size_text(std::uint64_t bytes) { return text::size(bytes); }

}  // namespace

Json Manifest::json() const {
    Json folders_json = Json::array();
    for (const std::string& f : folders) folders_json.push(f);
    Json items_json = Json::array();
    for (const Item& i : items)
        items_json.push(Json::object()
                            .set("caminho", i.path)
                            .set("bytes", static_cast<long long>(i.bytes))
                            .set("sha256", i.sha256)
                            .set("data", i.modified));
    Json left_json = Json::array();
    for (const Left& l : left) left_json.push(Json::object().set("caminho", l.path).set("motivo", l.why));
    return Json::object()
        .set("formato", std::string("studium-backup"))
        .set("versao_formato", kFormat)
        .set("studium", studium)
        .set("criado", created)
        .set("diario", choice.diarium || choice.diarium_only)
        .set("somente_diario", choice.diarium_only)
        .set("lixeira", choice.trash)
        .set("copias", choice.received)
        .set("bytes", static_cast<long long>(total))
        .set("pastas", std::move(folders_json))
        .set("arquivos", std::move(items_json))
        .set("fora", std::move(left_json));
}

Manifest Manifest::from(const Json& j) {
    if (!j.is_object() || j.str("formato") != "studium-backup") throw Error("não é o manifesto de um backup");
    if (j.num("versao_formato") != kFormat)
        throw Error("formato " + std::to_string(j.num("versao_formato")) + ", que esta versão não lê");
    Manifest m;
    m.studium = j.str("studium");
    m.created = j.str("criado");
    m.choice.diarium = j.flag("diario");
    m.choice.diarium_only = j.flag("somente_diario");
    m.choice.trash = j.flag("lixeira");
    m.choice.received = j.flag("copias");
    const tar::Limits l = limits();
    if (const Json* f = j.find("pastas"); f && f->kind() == Json::Kind::Array)
        for (const Json& x : f->items()) {
            if (x.kind() != Json::Kind::String) throw Error("pasta sem nome");
            m.folders.push_back(tar::checked_name(x.text(), l));
        }
    const Json* items = j.find("arquivos");
    if (!items || items->kind() != Json::Kind::Array) throw Error("sem a lista de arquivos");
    std::set<std::string> names;
    for (const Json& x : items->items()) {
        Item i{tar::checked_name(x.str("caminho"), l), 0, x.str("sha256"), x.num("data")};
        const long long bytes = x.num("bytes", -1);
        if (bytes < 0) throw Error("tamanho inválido de " + i.path);
        i.bytes = static_cast<std::uint64_t>(bytes);
        if (i.sha256.size() != 64 || i.sha256.find_first_not_of("0123456789abcdef") != std::string::npos)
            throw Error("SHA-256 inválido de " + i.path);
        if (!names.insert(i.path).second) throw Error(i.path + " repetido");
        m.total += i.bytes;
        m.items.push_back(std::move(i));
    }
    if (const Json* f = j.find("fora"); f && f->kind() == Json::Kind::Array)
        for (const Json& x : f->items()) m.left.push_back({x.str("caminho"), x.str("motivo")});
    if (j.num("bytes", -1) != static_cast<long long>(m.total)) throw Error("o total não confere com os arquivos");
    return m;
}

Plan plan(const Workspace& w, const Choice& c) {
    Plan p;
    walk(w.root(), "", c, p);
    return p;
}

namespace {

constexpr std::size_t kRemembered = 20;
std::string history_path(const Workspace& w) { return files::join(w.root(), ".studium/backups.json"); }

// The backup is already whole beside its .sha256; failing to note it here never undoes it.
void remember(const Workspace& w, const Made& made, const std::string& created) {
    try {
        const std::string path = history_path(w);
        const files::Loaded before = files::load_for_change(path, 1 << 20);
        Json all = Json::object().set("formato", "studium-backups").set("versao_formato", 1);
        Json list = Json::array();
        if (before.ok()) {
            const Json old = Json::parse_strict(before.bytes);
            if (old.num("versao_formato") > 1) return;  // written by a newer Studium: left as it is
            all = old;
            if (const Json* previous = old.find("backups"))
                for (const Json& b : previous->items())
                    if (list.items().size() + 1 < kRemembered) list.push(b);
        }
        Json now = Json::object()
                       .set("arquivo", made.file)
                       .set("criado", created)
                       .set("bytes", static_cast<long long>(made.bytes))
                       .set("sha256", made.sha256)
                       .set("cifrado", made.encrypted);
        Json ordered = Json::array();
        ordered.push(std::move(now));
        for (const Json& b : list.items()) ordered.push(b);
        all.set("backups", std::move(ordered));
        files::make_directories(files::parent(path));
        files::replace(path, all.dump() + "\n", before);
    } catch (const std::exception&) {
        // Only the code: the reason may carry a path, and the record never keeps where the person's files are.
        log::write(log::Level::warn, "backup.historico", "backup", "anotar");
    }
}

}  // namespace

std::vector<Recorded> history(const Workspace& w) {
    std::vector<Recorded> out;
    const files::Loaded l = files::load(history_path(w), 1 << 20);
    if (!l.ok()) return out;
    Json all;
    try {
        all = Json::parse_strict(l.bytes);
    } catch (const Error&) {
        return out;
    }
    if (const Json* list = all.find("backups"))
        for (const Json& b : list->items()) {
            if (!b.is_object()) continue;
            Recorded r;
            r.file = b.str("arquivo");
            r.created = b.str("criado");
            r.sha256 = b.str("sha256");
            r.bytes = static_cast<std::uint64_t>(std::max(0LL, b.num("bytes")));
            r.encrypted = b.flag("cifrado");
            if (r.file.empty() || r.file[0] != '/') continue;
            const auto st = files::stat(r.file);
            r.present = st && st->regular && !files::is_link(r.file) && st->size == r.bytes;
            out.push_back(std::move(r));
            if (out.size() == kRemembered) break;
        }
    return out;
}

Made create(const Workspace& w, const std::string& destination, const Choice& c, const Protection& protection,
            const Step& step) {
    const std::string root = real(w.root());
    const std::string dest = real(files::expand(destination));
    if (dest.empty() || !files::is_directory(dest))
        throw Error("O destino " + files::shorten(destination) + " não existe ou não é uma pasta.");
    if (inside(dest, root))
        throw Error("O destino está dentro do espaço de trabalho: o backup copiaria a si mesmo e se perderia junto "
                    "com ele. Escolha uma pasta fora dele, de preferência em outro disco.");
    if (::access(dest.c_str(), W_OK) != 0) throw Error("Sem permissão de gravar em " + files::shorten(dest) + ".");
    if (!transactions::interrupted(w.root()).empty())
        throw Error("Há uma operação interrompida neste espaço: o backup guardaria um estado pela metade. Conclua-a "
                    "antes: studium recuperacao lista");
    if (protection.kind != Protection::Kind::none) need_age();
    if (protection.kind == Protection::Kind::recipients && protection.recipients.empty())
        throw Error("Diga para quem cifrar: --para <chave age, chave SSH pública ou arquivo delas>.");

    Plan p = plan(w, c);
    if (free_space(dest) < p.total + kMargin)
        throw Error("Espaço insuficiente em " + files::shorten(dest) + ": o espaço de trabalho tem " +
                    size_text(p.total) + ", e lá há " + size_text(free_space(dest)) + " livres.");
    Manifest m;
    m.studium = std::string(kVersion);
    m.created = iso_now();
    m.choice = c;
    m.folders = std::move(p.folders);
    m.left = p.left;
    const long count = static_cast<long>(p.items.size());
    long hashed = 0;
    for (Item& i : p.items) {
        if (step) step("conferência dos arquivos", hashed++, count);
        std::uint64_t bytes = 0;
        i.sha256 = digest_of(files::join(w.root(), i.path), &bytes);
        i.bytes = bytes;
        m.total += bytes;
        m.items.push_back(std::move(i));
    }

    // The file is written under a temporary name and renamed when complete; a second one in the same second
    // gets a number.
    // A backup of the diary alone has a name of its own: the list and the pruning of the backups of the workspace
    // never take one for the other.
    const std::string prefix = c.diarium_only ? "studium-diario-" : std::string(kPrefix);
    std::string name = prefix + stamp_now();
    const std::string extension = protection.kind == Protection::Kind::none ? ".tar.gz" : ".tar.gz.age";
    for (int n = 2; files::exists(files::join(dest, name + extension)); ++n)
        name = prefix + stamp_now() + "-" + std::to_string(n);
    const std::string final_path = files::join(dest, name + extension);
    const std::string part = files::join(dest, "." + name + ".parcial");

    std::vector<std::vector<std::string>> stages = {{"gzip", "-n", "-6", "-c"}};
    if (protection.kind == Protection::Kind::recipients) {
        std::vector<std::string> age = {process::which("age")};
        for (const std::string& r : protection.recipients) {
            const std::string expanded = files::expand(r);
            if (files::is_file(expanded)) {
                age.insert(age.end(), {"-R", expanded});
            } else {
                if (r.empty() || r.front() == '-') throw Error("Destinatário inválido: " + r + ".");
                age.insert(age.end(), {"-r", r});
            }
        }
        stages.push_back(std::move(age));
    }
    Producer producer(w.root(), m, m.json().dump() + "\n", step);
    // With a passphrase, age asks for it in the terminal: the compressed archive waits in a private area first.
    std::optional<files::Temporary> clear;
    std::string written = part;
    if (protection.kind == Protection::Kind::passphrase) {
        clear.emplace();
        written = clear->file("backup.tar.gz");
    }
    Made made;
    {
        Writer out(written, 0600);
        Sha256 hash;
        const process::Filtered run = process::pipeline(stages, std::ref(producer), [&](std::string_view piece) {
            out.put(piece);
            hash.update(piece);
            made.bytes += piece.size();
            return true;
        });
        if (!run.ok())
            throw Error("O backup não foi gravado: " +
                        (text::trim(run.err).empty() ? std::string("um dos programas falhou")
                                                     : text::lines(text::trim(run.err)).front()) +
                        ". Nada ficou no destino.");
        out.close();
        made.sha256 = hash.hex();
        if (protection.kind == Protection::Kind::passphrase) {
            const int code = process::with_terminal({process::which("age"), "-p", "-o", part, written},
                                                    "o age pede a senha do backup (duas vezes)");
            if (code < 0) throw Error("A senha é pedida no terminal, e aqui não há terminal. Nada foi gravado.");
            if (code != 0 || !files::is_file(part)) {
                ::unlink(part.c_str());
                throw Error("O age não cifrou o backup. Nada foi gravado.");
            }
            made.sha256 = digest_of(part, &made.bytes);
        } else {
            out.kept = true;
        }
    }
    try {
        files::rename_new(part, final_path);
    } catch (...) {
        ::unlink(part.c_str());
        throw;
    }
    files::write_new(sidecar_of(final_path), made.sha256 + "  " + files::name(final_path) + "\n");
    ::chmod(sidecar_of(final_path).c_str(), 0600);
    made.file = final_path;
    made.files = m.items.size();
    made.total = m.total;
    made.left = m.left;
    made.encrypted = protection.kind != Protection::Kind::none;
    if (!c.diarium_only) remember(w, made, m.created);  // the list of the backups is of the whole workspace
    return made;
}

Checked verify(const std::string& file, const std::string& identity, const Step& step) {
    Check c;
    long read = 0;
    if (step)
        c.done = [&](const Item&) {
            step("conferência dos arquivos", ++read, c.manifest ? static_cast<long>(c.manifest->items.size()) : 0);
        };
    const auto [sha, bytes] = read_archive(file, identity, c);
    Checked out;
    out.file = file;
    out.manifest = *c.manifest;
    out.encrypted = age_file(file);
    out.bytes = bytes;
    out.sha256 = sha;
    if (const auto recorded = sidecar_digest(file)) {
        if (*recorded != sha)
            throw Error("O arquivo não é mais o que foi gravado: o SHA-256 dele não confere com " +
                        files::name(sidecar_of(file)) + ".");
        out.sidecar = true;
    }
    return out;
}

Restored restore(const std::string& file, const std::string& target, const std::string& identity,
                 const std::string& only, const Step& step) {
    const std::string where = files::absolute(files::expand(target));
    if (files::exists(where) || files::is_link(where))
        throw Error(files::shorten(where) + " já existe: a restauração vai para uma pasta nova, e nada é gravado "
                                            "por cima.");
    const std::string parent = files::parent(where);
    if (!files::is_directory(parent)) throw Error("A pasta " + files::shorten(parent) + " não existe.");
    const std::string part = only.empty() ? std::string() : tar::checked_name(only, limits());
    const auto wanted = [&](const std::string& path) {
        return part.empty() || path == part || text::starts_with(path, part + "/") ||
               text::starts_with(part, path + "/");
    };
    files::Temporary staging(parent);  // on the same disk: renamed into place when every file checked
    std::optional<Writer> out;
    Restored r;
    Check c;
    c.begin = [&](const std::string& path, bool folder, const Item* item) {
        if (!wanted(path)) return;
        const std::string full = files::join(staging.path(), path);
        // Each folder is made here, by this restoration; one that is anything else stops it.
        std::string at = staging.path();
        const auto parts = text::split(path, '/');
        for (std::size_t i = 0; i + (folder ? 0 : 1) < parts.size(); ++i) {
            at = files::join(at, parts[i]);
            if (::mkdir(at.c_str(), 0700) != 0 && errno != EEXIST)
                throw Error("Não foi possível criar " + files::shorten(at) + ": " + std::strerror(errno) + ".");
            struct ::stat st {};
            if (::lstat(at.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
                throw Error("Backup danificado: " + path + " passa por algo que não é pasta.");
        }
        if (!folder) {
            out.emplace(full, 0600);
            (void)item;
        }
    };
    c.data = [&](std::string_view piece) {
        if (out) out->put(piece);
    };
    long read = 0;
    c.done = [&](const Item& item) {
        if (step)
            step("restauração dos arquivos", ++read, c.manifest ? static_cast<long>(c.manifest->items.size()) : 0);
        if (!out) return;
        out->close();
        out->kept = true;
        if (item.modified > 0) {
            const timespec t[2] = {{static_cast<time_t>(item.modified), 0}, {static_cast<time_t>(item.modified), 0}};
            ::utimensat(AT_FDCWD, out->path.c_str(), t, AT_SYMLINK_NOFOLLOW);
        }
        out.reset();
        ++r.files;
        r.total += item.bytes;
    };
    read_archive(file, identity, c);
    if (!part.empty() && r.files == 0) throw Error("Nada no backup corresponde a " + part + ".");
    if (const auto recorded = sidecar_digest(file); recorded && *recorded != digest_of(file))
        throw Error("O arquivo não é mais o que foi gravado: o SHA-256 dele não confere com " +
                    files::name(sidecar_of(file)) + ". Nada foi restaurado.");
    files::rename_new(staging.path(), where);
    r.target = where;
    return r;
}

std::vector<Listed> list(const std::string& destination) {
    std::vector<Listed> out;
    const std::string dest = files::expand(destination);
    if (!files::is_directory(dest)) throw Error("A pasta " + files::shorten(dest) + " não existe.");
    for (const files::Entry& e : files::list(dest)) {
        if (!e.regular || e.link || !backup_name(e.name)) continue;
        Listed l;
        l.file = files::join(dest, e.name);
        l.bytes = e.size;
        l.encrypted = text::ends_with(e.name, ".age");
        const std::string stamp = e.name.substr(kPrefix.size(), 15);  // YYYYMMDD-HHMMSS
        l.created = stamp.size() == 15
                        ? stamp.substr(0, 4) + "-" + stamp.substr(4, 2) + "-" + stamp.substr(6, 2) + "T" +
                              stamp.substr(9, 2) + ":" + stamp.substr(11, 2) + ":" + stamp.substr(13, 2)
                        : std::string();
        const auto recorded = sidecar_digest(l.file);
        if (!recorded) {
            l.why = "sem o " + files::name(sidecar_of(l.file)) + " ao lado";
        } else {
            try {
                l.intact = digest_of(l.file) == *recorded;
                if (!l.intact) l.why = "o SHA-256 não confere: o arquivo mudou depois de gravado";
            } catch (const Error& err) {
                l.why = err.what();
            }
        }
        out.push_back(std::move(l));
    }
    std::sort(out.begin(), out.end(), [](const Listed& a, const Listed& b) {
        return a.created != b.created ? a.created > b.created : a.file > b.file;
    });
    return out;
}

Pruned prune(const std::string& destination, int keep, bool confirm) {
    if (keep < 1) throw Error("Mantenha ao menos um backup: --manter 1 ou mais.");
    Pruned p;
    int intact = 0;
    for (const Listed& l : list(destination)) {
        if (!l.intact) {
            p.damaged.push_back(l.file);
            continue;
        }
        if (intact++ < keep)
            p.kept.push_back(l.file);
        else
            p.removed.push_back(l.file);
    }
    if (confirm)
        for (const std::string& f : p.removed) {
            files::remove_file(f);
            files::remove_file(sidecar_of(f));
        }
    return p;
}

namespace {

// The progress of a backup command (UI-CMD-011), and its cancellation: asked in STU010, it stops the reading or
// the writing at the next file, before anything is published.
Step reporting(Context& c, std::string_view stopped) {
    return [&c, stopped](std::string_view what, long done, long total) {
        if (c.stopped()) throw Error(std::string(stopped));
        c.step(std::string(what), done, total);
    };
}
Result said(std::string message) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    return r;
}

std::string left_text(const std::vector<Left>& left) {
    std::string out;
    std::map<std::string, int> reasons;
    for (const Left& l : left) ++reasons[l.why];
    for (const auto& [why, n] : reasons) out += "  " + text::count(n, "item", "itens") + ": " + why + "\n";
    return out;
}

}  // namespace

Protection protection_of(const Arguments& a) {
    Protection p;
    if (a.has("senha")) p.kind = Protection::Kind::passphrase;
    if (a.has("para")) {
        if (p.kind == Protection::Kind::passphrase) throw Error("Use --para ou --senha, não os dois.");
        p.kind = Protection::Kind::recipients;
        for (std::string r : text::split(a.get("para"), ',')) {
            r = text::trim(r);
            if (!r.empty()) p.recipients.push_back(r);
        }
    }
    return p;
}

std::vector<Command> commands() {
    return {
        {"backup cria",
         "backup",
         "<pasta de destino>",
         "Grava um backup do espaço inteiro numa pasta fora dele, com o SHA-256 de cada arquivo",
         {{"diario", "", "", "inclui o Diarium, que fica fora por padrão"},
          {"lixeira", "", "", "inclui os projetos da Lixeira"},
          {"copias", "", "", "inclui as cópias recebidas"},
          {"para", "", "<chave>", "cifra com o age para estas chaves: age1…, ssh-ed25519 …, ou um arquivo delas"},
          {"senha", "", "", "cifra com o age por uma senha, pedida no terminal pelo próprio age"},
          {"prever", "", "", "só diz o que iria e o tamanho, sem gravar"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Choice choice{a.has("diario"), a.has("lixeira"), a.has("copias"), false};
             if (a.has("prever")) {
                 const Plan p = plan(c.workspace, choice);
                 Result r;
                 r.text = "Iriam " + text::count(static_cast<long>(p.items.size()), "arquivo", "arquivos") + ", " +
                          size_text(p.total) + " antes de comprimir. Ficariam de fora:\n" + left_text(p.left);
                 r.json = Json::object()
                              .set("arquivos", static_cast<long long>(p.items.size()))
                              .set("bytes", static_cast<long long>(p.total));
                 return r;
             }
             if (a.rest().empty()) throw Error("Informe a pasta de destino, fora do espaço de trabalho.");
             const Made m = create(c.workspace, a.rest(), choice, protection_of(a),
                                   reporting(c, "Backup cancelado: nada ficou no destino."));
             Result r = said("Backup gravado: " + files::shorten(m.file) + ", " + size_text(m.bytes) + ", " +
                             text::count(static_cast<long>(m.files), "arquivo", "arquivos") +
                             (m.encrypted ? ", cifrado pelo age." : ", sem cifra.") +
                             " Confira com: studium backup verifica " + files::shorten(m.file));
             r.text = "SHA-256: " + m.sha256 + "\nDe fora:\n" + left_text(m.left);
             r.json = Json::object()
                          .set("arquivo", m.file)
                          .set("sha256", m.sha256)
                          .set("bytes", static_cast<long long>(m.bytes))
                          .set("arquivos", static_cast<long long>(m.files))
                          .set("cifrado", m.encrypted);
             return r;
         }},
        {"backup verifica",
         "backup confere",
         "<arquivo>",
         "Lê o backup inteiro e confere cada arquivo com o manifesto, sem restaurar nada",
         {{"identidade", "", "<arquivo>", "a chave que abre um backup cifrado para ela (age ou SSH)"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Checked k =
                 verify(files::expand(a.rest()), a.get("identidade"), reporting(c, "Conferência cancelada."));
             Result r;
             r.message =
                 "Backup íntegro: " + text::count(static_cast<long>(k.manifest.items.size()), "arquivo", "arquivos") +
                 ", " + size_text(k.manifest.total) + ", gravado em " + k.manifest.created.substr(0, 16) +
                 " pelo Studium " + k.manifest.studium + (k.encrypted ? ", cifrado." : ".") +
                 (k.sidecar ? "" : " Sem o .sha256 ao lado: só o conteúdo foi conferido.");
             r.json = Json::object()
                          .set("arquivo", k.file)
                          .set("sha256", k.sha256)
                          .set("arquivos", static_cast<long long>(k.manifest.items.size()))
                          .set("criado", k.manifest.created)
                          .set("studium", k.manifest.studium);
             return r;
         }},
        {"backup restaura",
         "",
         "<arquivo> <pasta nova>",
         "Restaura um backup numa pasta nova, conferindo tudo antes; nada é gravado por cima",
         {{"identidade", "", "<arquivo>", "a chave que abre um backup cifrado para ela (age ou SSH)"},
          {"so", "", "<caminho>", "restaura só esta parte, como Proiecta/tcc"},
          {"prever", "", "", "confere e diz o que viria, sem gravar"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string file = files::expand(a.word(0));
             if (a.has("prever")) {
                 const Checked k = verify(file, a.get("identidade"));
                 std::size_t n = 0;
                 std::uint64_t total = 0;
                 const std::string only = a.get("so");
                 for (const Item& i : k.manifest.items)
                     if (only.empty() || i.path == only || text::starts_with(i.path, only + "/")) {
                         ++n;
                         total += i.bytes;
                     }
                 Result r;
                 r.message = "Nada foi gravado. A restauração criaria " + files::shorten(a.word(1)) + " com " +
                             text::count(static_cast<long>(n), "arquivo", "arquivos") + ", " + size_text(total) +
                             ", todos conferidos.";
                 return r;
             }
             if (a.word(1).empty()) throw Error("Informe a pasta nova onde restaurar.");
             const Restored got = restore(file, a.word(1), a.get("identidade"), a.get("so"),
                                          reporting(c, "Restauração cancelada: nada foi restaurado."));
             return said("Backup restaurado em " + files::shorten(got.target) + ": " +
                         text::count(static_cast<long>(got.files), "arquivo", "arquivos") + ", " +
                         size_text(got.total) + ", cada um conferido. Para usá-lo: studium --root " +
                         files::shorten(got.target));
         }},
        {"backup lista",
         "",
         "<pasta>",
         "Lista os backups de uma pasta, com a conferência de cada arquivo",
         {},
         Scope::Everywhere,
         [](Context&, const Arguments& a) {
             Result r;
             r.heads = {"Arquivo", "Criado", "Tamanho", "Cifrado", "Situação"};
             Json found = Json::array();
             for (const Listed& l : list(a.rest())) {
                 r.rows.push_back({files::name(l.file), l.created.substr(0, 16), size_text(l.bytes),
                                   l.encrypted ? "sim" : "não", l.intact ? "íntegro" : l.why});
                 found.push(Json::object()
                                .set("arquivo", l.file)
                                .set("criado", l.created)
                                .set("bytes", static_cast<long long>(l.bytes))
                                .set("cifrado", l.encrypted)
                                .set("integro", l.intact)
                                .set("motivo", l.why));
             }
             r.json = Json::object()
                          .set("formato", std::string("studium-backup-lista"))
                          .set("versao_formato", 1)
                          .set("backups", std::move(found));
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhum backup do Studium nessa pasta.";
             }
             return r;
         }},
        {"backup poda",
         "",
         "<pasta>",
         "Mantém os backups íntegros mais novos de uma pasta e remove os mais antigos",
         {{"manter", "", "<n>", "quantos backups íntegros ficam (o padrão é 5)"},
          {"confirmar", "", "", "remove de fato"}},
         Scope::Everywhere,
         [](Context&, const Arguments& a) {
             int keep = 5;
             if (a.has("manter")) {
                 const std::string n = a.get("manter");
                 if (n.empty() || n.find_first_not_of("0123456789") != std::string::npos || n.size() > 4)
                     throw Error("--manter pede um número.");
                 keep = std::stoi(n);
             }
             const Pruned p = prune(a.rest(), keep, a.has("confirmar"));
             std::string text;
             for (const std::string& f : p.removed) text += "  sai: " + files::name(f) + "\n";
             for (const std::string& f : p.kept) text += "  fica: " + files::name(f) + "\n";
             for (const std::string& f : p.damaged)
                 text += "  danificado, fica para você conferir: " + files::name(f) + "\n";
             Result r;
             r.text = text;
             if (!a.has("confirmar")) {
                 r.message = p.removed.empty()
                                 ? "Nada a remover: há " + std::to_string(p.kept.size()) +
                                       " backup(s) íntegro(s), e ficam até " + std::to_string(keep) + "."
                                 : "Nada foi removido ainda. Com --confirmar, saem " +
                                       text::count(static_cast<long>(p.removed.size()), "backup", "backups") +
                                       " e ficam os " + std::to_string(p.kept.size()) + " mais novos.";
                 return r;
             }
             r.changed = !p.removed.empty();
             r.message = p.removed.empty()
                             ? "Nada a remover."
                             : "Removidos " + text::count(static_cast<long>(p.removed.size()), "backup", "backups") +
                                   "; ficam " + std::to_string(p.kept.size()) + " íntegros.";
             return r;
         }},
    };
}

}  // namespace studium::backup
