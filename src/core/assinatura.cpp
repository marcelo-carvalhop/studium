#include "core/assinatura.hpp"

#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <mutex>

#include "base/date.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"

namespace studium::assinatura {

namespace {

constexpr std::size_t kSignatureMax = 64u << 10;

struct Type {
    std::string_view name, kind;
    bool physical;  // a security key: signing asks for its touch
};
constexpr Type kTypes[] = {
    {"ssh-ed25519", "Ed25519", false},
    {"ecdsa-sha2-nistp256", "ECDSA", false},
    {"ecdsa-sha2-nistp384", "ECDSA", false},
    {"ecdsa-sha2-nistp521", "ECDSA", false},
    {"ssh-rsa", "RSA", false},
    {"sk-ssh-ed25519@openssh.com", "Ed25519 em chave física", true},
    {"sk-ecdsa-sha2-nistp256@openssh.com", "ECDSA em chave física", true},
};

const Type* type_of(std::string_view name) {
    for (const Type& t : kTypes)
        if (t.name == name) return &t;
    return nullptr;
}

std::string program() { return process::which("ssh-keygen"); }

// OpenSSH signs files since 8.0 (ssh-keygen -Y). Asked to sign without a key, a newer one says what is missing,
// and an older one that -Y is an option it does not know. Asked once for each ssh-keygen found.
bool signs_files(const std::string& path) {
    static std::mutex guard;
    static std::map<std::string, bool> seen;
    const std::lock_guard<std::mutex> lock(guard);
    if (const auto it = seen.find(path); it != seen.end()) return it->second;
    const auto run = process::capture({path, "-Y", "sign", "-n", std::string(kNamespace)}, {}, {}, 1u << 14);
    const std::string said = run.err + run.out;
    const bool old = said.find("option -- Y") != std::string::npos || said.find("option -- 'Y'") != std::string::npos;
    return seen[path] = !old;
}

std::string hex_to_bytes(const std::string& hex) {
    std::string out;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
        out += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16));
    return out;
}

std::string known_file(const Workspace& w) { return files::safe(w.root(), std::string(kKnownFile)); }

std::string_view key_of(Decision d) {
    switch (d) {
        case Decision::seen: return "vista";
        case Decision::confirmed: return "confirmada";
        case Decision::revoked: return "revogada";
        case Decision::pending: return "pendente";
        case Decision::legacy: return "anterior";
    }
    return "vista";
}

std::optional<Decision> decision_of(std::string_view key) {
    for (const Decision d :
         {Decision::seen, Decision::confirmed, Decision::revoked, Decision::pending, Decision::legacy})
        if (key_of(d) == key) return d;
    return std::nullopt;
}

// Format 2 (0.15.0) keeps the decisions and the events; format 1 (0.10.0 to 0.14.1) had neither, and an older
// version that rewrote this file would lose them: 0.14.1 refuses a newer format instead.
void save_known(const Workspace& w, const std::vector<Known>& all) {
    Json list = Json::array();
    for (const Known& k : all) {
        Json events = Json::array();
        for (const auto& [when, what] : k.events) events.push(Json::object().set("data", when).set("o_que", what));
        list.push(Json::object()
                      .set("nome", k.name)
                      .set("chave", k.key)
                      .set("impressao", k.fingerprint)
                      .set("desde", k.since)
                      .set("de", k.from)
                      .set("propria", k.own)
                      .set("decisao", std::string(key_of(k.decision)))
                      .set("conferida", k.checked)
                      .set("eventos", std::move(events)));
    }
    files::make_directories(files::safe(w.root(), ".studium"));
    const std::string path = known_file(w);
    const files::Loaded before = files::load_for_change(path, 4u << 20);
    files::replace(path, Json::object().set("formato", 2).set("chaves", std::move(list)).dump() + "\n", before, 0600);
}

void note(Known& k, std::string what) {
    k.events.emplace_back(iso_now(), std::move(what));
    if (k.events.size() > 64) k.events.erase(k.events.begin(), k.events.end() - 64);
}

std::string date_of(const std::string& iso) {
    const auto d = Date::parse(iso.substr(0, std::min<std::size_t>(iso.size(), 10)), Date{0});
    return d ? d->br() : iso;
}

}  // namespace

std::string Public::fingerprint() const {
    std::string raw;
    if (!text::from_base64(blob, raw)) return {};
    return "SHA256:" + text::base64(hex_to_bytes(sha256(raw)), false);
}

std::string Public::kind() const {
    const Type* t = type_of(type);
    return t ? std::string(t->kind) : type;
}

std::optional<Public> parse_public(std::string_view line) {
    const std::string clean = text::trim(line);
    if (clean.empty() || clean.size() > 16384 || clean.find('\n') != std::string::npos) return std::nullopt;
    const std::size_t a = clean.find(' ');
    if (a == std::string::npos) return std::nullopt;
    const std::size_t b = clean.find(' ', a + 1);
    Public p;
    p.type = clean.substr(0, a);
    p.blob = clean.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
    if (b != std::string::npos) p.comment = text::printable(text::trim(clean.substr(b + 1)));
    if (!type_of(p.type) || p.blob.empty()) return std::nullopt;
    // The blob begins with its own type: a key that says one thing and is another is not one.
    std::string raw;
    if (!text::from_base64(p.blob, raw) || raw.size() < 4 + p.type.size()) return std::nullopt;
    const std::uint32_t length = static_cast<std::uint32_t>(static_cast<unsigned char>(raw[0])) << 24 |
                                 static_cast<std::uint32_t>(static_cast<unsigned char>(raw[1])) << 16 |
                                 static_cast<std::uint32_t>(static_cast<unsigned char>(raw[2])) << 8 |
                                 static_cast<std::uint32_t>(static_cast<unsigned char>(raw[3]));
    if (length != p.type.size() || raw.compare(4, length, p.type) != 0) return std::nullopt;
    return p;
}

bool available() {
    const std::string p = program();
    return !p.empty() && signs_files(p);
}

std::string missing() {
    const std::string p = program();
    if (p.empty()) return "sem o ssh-keygen";
    return signs_files(p) ? "" : "OpenSSH anterior ao 8.0";
}

std::string folder() {
    if (const char* own = std::getenv("STUDIUM_SSH"); own && *own) return files::expand(own);
    return files::join(files::home(), ".ssh");
}

std::vector<Key> candidates() {
    std::vector<Key> out;
    const std::string dir = folder();
    for (const files::Entry& e : files::list(dir)) {
        if (!e.regular || e.link || e.name.size() <= 4 || e.name.substr(e.name.size() - 4) != ".pub") continue;
        const std::string private_path = files::join(dir, e.name.substr(0, e.name.size() - 4));
        const auto st = files::stat(private_path);
        if (!st || !st->regular || st->link) continue;
        const auto pub = parse_public(text::trim(files::read(files::join(dir, e.name), 16384)));
        if (!pub) continue;
        out.push_back({private_path, *pub});
    }
    const auto rank = [](const Key& k) {
        static constexpr std::string_view order[] = {kOwnName,        "id_ed25519",  "id_ecdsa",
                                                     "id_ed25519_sk", "id_ecdsa_sk", "id_rsa"};
        const std::string name = files::name(k.path);
        for (std::size_t i = 0; i < std::size(order); ++i)
            if (name == order[i]) return static_cast<int>(i);
        return 100;
    };
    std::sort(out.begin(), out.end(),
              [&](const Key& a, const Key& b) { return rank(a) != rank(b) ? rank(a) < rank(b) : a.path < b.path; });
    return out;
}

std::string setting(const Workspace& w) { return w.setting("chave", ""); }

std::optional<Key> chosen(const Workspace& w) {
    const std::string wanted = setting(w);
    if (wanted == "nenhuma") return std::nullopt;
    if (wanted.empty()) {
        std::vector<Key> all = candidates();
        if (all.empty()) return std::nullopt;
        return all.front();
    }
    const std::string path = files::expand(wanted);
    const auto pub = parse_public(text::trim(files::read(path + ".pub", 16384)));
    const auto st = files::stat(path);
    if (!pub || !st || !st->regular || st->link)
        throw Error("A chave escolhida não está mais em " + files::shorten(path) +
                    ". Escolha outra em Configuração geral, ou: chave usa automatica");
    return Key{path, *pub};
}

void probe(Key& k) {
    k.probed = true;
    // In the agent: it answers for the key, and nothing is asked.
    if (const char* sock = std::getenv("SSH_AUTH_SOCK"); sock && *sock && !process::which("ssh-add").empty()) {
        const auto listed = process::capture({process::which("ssh-add"), "-L"}, {}, {}, 1u << 20);
        if (listed.ok())
            for (const std::string& line : text::lines(listed.out))
                if (const auto p = parse_public(line); p && p->line() == k.pub.line()) k.agent = true;
    }
    const Type* t = type_of(k.pub.type);
    if (t && t->physical) {
        k.passphrase = true;
        return;
    }
    if (program().empty()) return;
    // An empty passphrase given beforehand: ssh-keygen opens the key without asking, or says it cannot.
    const auto open = process::capture({program(), "-y", "-P", "", "-f", k.path}, {}, {}, 1u << 16);
    k.passphrase = !open.ok();
}

std::string state(const Key& k) {
    const Type* t = type_of(k.pub.type);
    if (k.agent) return "no agente, nada é perguntado";
    if (t && t->physical) return "pede o toque da chave física";
    return k.passphrase ? "pede a senha ao assinar" : "sem senha";
}

std::string sign(Key k, std::string_view data) {
    if (program().empty())
        throw Error("Sem o ssh-keygen (pacote openssh-client) não há assinatura. Instale-o, ou: chave usa nenhuma");
    if (!available())
        throw Error("O ssh-keygen daqui é anterior ao OpenSSH 8.0 e não assina arquivos. Atualize o OpenSSH, ou: "
                    "chave usa nenhuma");
    if (!k.probed) probe(k);
    files::Temporary area;
    const std::string message = area.file("manifesto.json");
    files::write_atomic(message, data, 0600);
    const std::vector<std::string> argv = {
        program(), "-q", "-Y", "sign", "-n", std::string(kNamespace), "-f", k.agent ? k.path + ".pub" : k.path,
        message};
    if (k.passphrase && !k.agent) {
        const int code =
            process::with_terminal(argv, "a chave " + files::shorten(k.path) + " assina a cópia e pede a senha dela");
        if (code == -1)
            throw Error("A chave " + files::shorten(k.path) +
                        " pede senha, e aqui não há terminal para digitá-la. Carregue-a no agente (ssh-add) ou "
                        "exporte pelo terminal.");
        if (code != 0) throw Error("A cópia não foi assinada: o ssh-keygen terminou sem assinar (senha recusada?).");
    } else {
        const auto run = process::capture(argv, {}, {}, 1u << 16);
        if (!run.ok())
            throw Error(
                "A cópia não foi assinada: " + text::printable(text::trim(text::lines(run.err + "\n").front())) + ".");
    }
    std::string signature = files::read(message + ".sig", kSignatureMax);
    if (!text::starts_with(signature, "-----BEGIN SSH SIGNATURE-----"))
        throw Error("A cópia não foi assinada: o ssh-keygen não deixou a assinatura.");
    return signature;
}

Check verify(const Public& key, std::string_view data, std::string_view signature, std::string* why) {
    if (!available()) {
        if (why) *why = missing() + ", a assinatura não pôde ser conferida";
        return Check::Unchecked;
    }
    if (signature.size() > kSignatureMax || !text::starts_with(signature, "-----BEGIN SSH SIGNATURE-----")) {
        if (why) *why = "a assinatura não está no formato do OpenSSH";
        return Check::Bad;
    }
    files::Temporary area;
    // Only this key may have signed, and only for Studium: the namespace keeps a signature made for anything
    // else (a version of Git, a file) from passing as the signature of a copy.
    const std::string signers = area.file("assinantes");
    files::write_atomic(signers, "studium namespaces=\"" + std::string(kNamespace) + "\" " + key.line() + "\n", 0600);
    const std::string sig = area.file("manifesto.sig");
    files::write_atomic(sig, signature, 0600);
    const auto run = process::capture(
        {program(), "-Y", "verify", "-f", signers, "-I", "studium", "-n", std::string(kNamespace), "-s", sig}, {}, data,
        1u << 16);
    if (run.ok()) return Check::Good;
    if (why) *why = text::printable(text::trim(text::lines(run.err + run.out + "\n").front()));
    return Check::Bad;
}

Key create(const Workspace& w, bool passphrase) {
    // An older OpenSSH makes the key; it signs once OpenSSH is updated.
    if (program().empty())
        throw Error("Sem o ssh-keygen não há como criar a chave. Instale-o: sudo apt install openssh-client");
    const std::string dir = folder();
    files::make_directories(dir, 0700);
    const std::string path = files::join(dir, std::string(kOwnName));
    if (files::exists(path) || files::exists(path + ".pub"))
        throw Error("Já existe " + files::shorten(path) +
                    ". Ela pode ser escolhida em Configuração geral, ou: chave usa " + files::shorten(path));
    const std::string author = w.setting("author"), email = w.setting("email");
    const std::string comment = single_line((author.empty() ? std::string("Studium") : author) +
                                                (email.empty() ? "" : " <" + email + ">") + " · Studium",
                                            "Comentário", 300);
    std::vector<std::string> argv = {program(), "-t", "ed25519", "-C", comment, "-f", path};
    if (!passphrase) {
        argv.insert(argv.end(), {"-q", "-N", ""});
        const auto run = process::capture(argv, {}, {}, 1u << 16);
        if (!run.ok()) throw Error("A chave não foi criada: " + text::trim(run.err) + ".");
    } else {
        const int code = process::with_terminal(
            argv, "o ssh-keygen cria a chave e pede uma senha para ela (Enter, sem nada, deixa sem senha)");
        if (code == -1) throw Error("Sem terminal para a senha. Crie a chave sem senha: chave cria --sem-senha");
        if (code != 0)
            throw Error("A chave não foi criada: o ssh-keygen terminou com o código " + std::to_string(code) + ".");
    }
    const auto pub = parse_public(text::trim(files::read(path + ".pub", 16384)));
    if (!pub || !files::is_file(path)) throw Error("A chave não foi criada.");
    w.configure("chave", path);
    remember(w, {author, pub->line(), pub->fingerprint(), iso_now(), "criada neste Studium", true});
    return {path, *pub};
}

std::vector<Known> known(const Workspace& w) {
    std::vector<Known> out;
    const std::string path = known_file(w);
    if (!files::exists(path)) return out;
    const std::string raw = files::read(path, 4u << 20);
    Json j;
    long long format = 1;
    try {
        j = Json::parse_strict(raw);
        if (!j.is_object()) throw Error("não é um objeto");
        format = j.num("formato", 1);
        if (format > 2) throw Error("é de uma versão mais nova do Studium (formato " + std::to_string(format) + ")");
    } catch (const Error& e) {
        throw Error("Lista de chaves conhecidas ilegível (" + std::string(kKnownFile) + "): " + e.what());
    }
    if (const Json* list = j.find("chaves"); list && list->kind() == Json::Kind::Array)
        for (const Json& item : list->items()) {
            Known k{item.str("nome"), item.str("chave"), item.str("impressao"), item.str("desde"), item.str("de")};
            k.own = item.flag("propria");
            // Of format 1 nothing says what was checked: an earlier version remembered the key of any signed copy.
            k.decision = format >= 2 ? decision_of(item.str("decisao")).value_or(Decision::pending) : Decision::legacy;
            k.checked = format >= 2 && item.flag("conferida");
            if (const Json* events = item.find("eventos"); events && events->kind() == Json::Kind::Array)
                for (const Json& e : events->items()) k.events.emplace_back(e.str("data"), e.str("o_que"));
            if (!k.fingerprint.empty()) out.push_back(std::move(k));
        }
    return out;
}

void remember(const Workspace& w, Known k) {
    std::vector<Known> all = known(w);
    for (Known& e : all)
        if (e.fingerprint == k.fingerprint && text::plain(e.name) == text::plain(k.name)) {
            // Known by this name: what was checked is added, and the decision stays the person's.
            e.checked = e.checked || k.checked;
            if (k.own && !e.own) {  // a key received before and now chosen here
                e.own = true;
                e.decision = Decision::confirmed;
            }
            note(e, k.own ? k.from : "assinatura conferida: " + k.from);
            save_known(w, all);
            return;
        }
    if (k.own) {
        k.decision = Decision::confirmed;
    } else {
        // A name already known with another key, or this key known by another name: it is recorded, so that the
        // person can confirm it, and counts for nothing until then.
        const bool differs = std::any_of(all.begin(), all.end(), [&](const Known& e) {
            return e.decision != Decision::pending &&
                   (e.fingerprint == k.fingerprint || text::plain(e.name) == text::plain(k.name));
        });
        k.decision = differs ? Decision::pending : Decision::seen;
    }
    if (k.since.empty()) k.since = iso_now();
    note(k, k.own ? k.from : "assinatura conferida: " + k.from);
    all.push_back(std::move(k));
    save_known(w, all);
}

namespace {

bool decide(const Workspace& w, std::string_view fingerprint, Decision d, const std::string& what) {
    std::vector<Known> all = known(w);
    bool found = false;
    for (Known& k : all)
        if (k.fingerprint == fingerprint) {
            k.decision = d;
            note(k, what);
            found = true;
        }
    if (found) save_known(w, all);
    return found;
}

}  // namespace

bool confirm(const Workspace& w, std::string_view fingerprint) {
    return decide(w, fingerprint, Decision::confirmed, "impressão digital confirmada pela pessoa");
}

bool revoke(const Workspace& w, std::string_view fingerprint) {
    return decide(w, fingerprint, Decision::revoked, "revogada pela pessoa");
}

std::string_view label(Decision d) {
    switch (d) {
        case Decision::seen: return "vista";
        case Decision::confirmed: return "confirmada";
        case Decision::revoked: return "revogada";
        case Decision::pending: return "aguarda confirmação";
        case Decision::legacy: return "anterior à 0.15";
    }
    return "";
}

bool forget(const Workspace& w, std::string_view fingerprint) {
    std::vector<Known> all = known(w);
    const auto before = all.size();
    std::erase_if(all, [&](const Known& k) { return k.fingerprint == fingerprint; });
    if (all.size() == before) return false;
    save_known(w, all);
    return true;
}

Standing standing(const Workspace& w, std::string_view name, std::string_view fingerprint) {
    const std::vector<Known> all = known(w);
    // Each detail reads after the label and a comma: "chave nova, a primeira cópia dela aqui; ...". A key that
    // waits for confirmation counts for nothing here.
    const auto same_name = [&](const Known& k) { return text::plain(k.name) == text::plain(name); };
    for (const Known& k : all)
        if (k.fingerprint == fingerprint && k.own) return {Trust::Own, {}};
    for (const Known& k : all)
        if (k.fingerprint == fingerprint && k.decision == Decision::revoked)
            return {Trust::Revoked,
                    "revogada por você" + (k.events.empty() ? std::string() : " em " + date_of(k.events.back().first))};
    for (const Known& k : all)
        if (k.fingerprint == fingerprint && same_name(k) && k.decision != Decision::pending) {
            const std::string since = "desde " + date_of(k.since) + (k.from.empty() ? "" : ", " + k.from);
            if (k.decision == Decision::confirmed) return {Trust::Confirmed, since};
            if (k.decision == Decision::legacy)
                return {Trust::Legacy, since + "; confira a impressão digital com a pessoa e confirme"};
            return {Trust::Known, since + "; a impressão digital ainda não foi confirmada"};
        }
    for (const Known& k : all)
        if (k.fingerprint == fingerprint && k.decision != Decision::pending)
            return {Trust::OtherName, "já assinou como " + k.name};
    for (const Known& k : all)
        if (same_name(k) && k.decision != Decision::pending && k.decision != Decision::revoked)
            return {Trust::OtherKey, k.name + " assinava com " + short_fingerprint(k.fingerprint) +
                                         "; confira a impressão digital com a pessoa"};
    return {Trust::New, "a primeira cópia dela aqui; confira a impressão digital com a pessoa"};
}

std::string_view label(Trust t) {
    switch (t) {
        case Trust::Own: return "a sua chave";
        case Trust::Known: return "chave conhecida";
        case Trust::New: return "chave nova";
        case Trust::OtherKey: return "chave diferente da conhecida";
        case Trust::OtherName: return "chave conhecida com outro nome";
        case Trust::Confirmed: return "chave confirmada";
        case Trust::Revoked: return "chave revogada";
        case Trust::Legacy: return "chave conhecida de uma versão anterior";
    }
    return "";
}

std::string short_fingerprint(std::string_view fingerprint) {
    return fingerprint.size() > 15 ? std::string(fingerprint.substr(0, 15)) + "…" : std::string(fingerprint);
}

namespace {

Result said(std::string message) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    return r;
}

std::string key_text(const Key& k) {
    return files::shorten(k.path) + " · " + k.pub.kind() + " · " + k.pub.fingerprint() + " · " + state(k);
}

}  // namespace

std::vector<Command> commands() {
    return {
        {"chave mostra",
         "chave",
         "",
         "Mostra a chave SSH que assina as cópias e as outras encontradas",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             Result r;
             std::string text;
             Json j = Json::object();
             if (program().empty())
                 text += "ssh-keygen ausente: as cópias saem sem assinatura (sudo apt install openssh-client).\n";
             else if (!available())
                 text += "O ssh-keygen daqui é anterior ao OpenSSH 8.0: as cópias saem sem assinatura até que ele "
                         "seja atualizado.\n";
             std::optional<Key> k;
             try {
                 k = chosen(c.workspace);
             } catch (const Error& e) {
                 text += std::string(e.what()) + "\n";
             }
             if (k) {
                 probe(*k);
                 text += "Assina as cópias: " + key_text(*k) + "\n";
                 j.set("chave", files::shorten(k->path))
                     .set("impressao", k->pub.fingerprint())
                     .set("estado", state(*k));
             } else if (setting(c.workspace) == "nenhuma") {
                 text += "As cópias saem sem assinatura (chave nenhuma).\n";
             } else {
                 text += "Nenhuma chave SSH em " + files::shorten(folder()) +
                         ". As cópias saem sem assinatura; para criar a do Studium: chave cria\n";
             }
             const std::vector<Key> all = candidates();
             if (!all.empty()) {
                 text += "\nChaves encontradas em " + files::shorten(folder()) + ":\n";
                 Json list = Json::array();
                 for (const Key& other : all) {
                     text += "  " + files::shorten(other.path) + "  " + other.pub.kind() + "  " +
                             other.pub.fingerprint() + "\n";
                     list.push(Json::object()
                                   .set("caminho", files::shorten(other.path))
                                   .set("impressao", other.pub.fingerprint()));
                 }
                 j.set("encontradas", std::move(list));
             }
             r.text = text;
             r.json = j;
             return r;
         }},
        {"chave cria",
         "",
         "",
         "Cria a chave SSH do Studium (~/.ssh/id_ed25519_studium) para assinar as cópias",
         {{"sem-senha", "", "", "sem senha: a chave fica protegida só pelas permissões do sistema"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Key k = create(c.workspace, !a.has("sem-senha"));
             Result r = said("Chave criada: " + files::shorten(k.path) + ", " + k.pub.fingerprint() +
                             ". As próximas cópias saem assinadas com ela.");
             r.json = Json::object().set("chave", files::shorten(k.path)).set("impressao", k.pub.fingerprint());
             return r;
         }},
        {"chave usa",
         "",
         "<caminho|automatica|nenhuma>",
         "Escolhe a chave que assina as cópias: um arquivo de ~/.ssh, a automática ou nenhuma",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string word = text::trim(a.rest());
             const std::string plain = text::plain(word);
             if (plain == "nenhuma" || plain == "nenhum") {
                 c.workspace.configure("chave", "nenhuma");
                 return said("As cópias passam a sair sem assinatura.");
             }
             if (plain == "automatica" || plain.empty()) {
                 c.workspace.configure("chave", "");
                 const auto k = chosen(c.workspace);
                 return said(k ? "Chave automática: " + files::shorten(k->path) + ", " + k->pub.fingerprint() + "."
                               : "Chave automática: nenhuma encontrada; as cópias saem sem assinatura.");
             }
             const std::string path = files::expand(
                 word.size() > 4 && word.substr(word.size() - 4) == ".pub" ? word.substr(0, word.size() - 4) : word);
             const auto pub = parse_public(text::trim(files::read(path + ".pub", 16384)));
             if (!pub || !files::is_file(path))
                 throw Error("Não há uma chave SSH em " + files::shorten(path) + " (com o arquivo .pub ao lado).");
             c.workspace.configure("chave", path);
             remember(c.workspace, {c.workspace.setting("author"), pub->line(), pub->fingerprint(), iso_now(),
                                    "escolhida neste Studium", true});
             return said("As cópias passam a ser assinadas com " + files::shorten(path) + ", " + pub->fingerprint() +
                         ".");
         }},
        {"chaves",
         "chave lista;chaves lista",
         "",
         "Lista as chaves conhecidas: a sua e as das cópias recebidas",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             Result r;
             r.heads = {"Nome", "Impressão digital", "Desde", "De onde", "Situação"};
             r.json = Json::array();
             for (const Known& k : known(c.workspace)) {
                 r.rows.push_back({k.name, k.fingerprint, date_of(k.since), k.from,
                                   k.own ? "a sua" : std::string(label(k.decision))});
                 r.json.push(Json::object()
                                 .set("nome", k.name)
                                 .set("impressao", k.fingerprint)
                                 .set("desde", k.since)
                                 .set("de", k.from)
                                 .set("propria", k.own)
                                 .set("decisao", std::string(label(k.decision)))
                                 .set("conferida", k.checked));
             }
             if (r.rows.empty()) r.message = "Nenhuma chave conhecida ainda.";
             r.open = "=026";
             return r;
         }},
        {"chave confirma",
         "",
         "<impressão digital>",
         "Registra que você conferiu a impressão digital com a pessoa, por outro meio",
         {{"confirmar", "", "", "registra de fato"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string fingerprint = text::trim(a.rest());
             std::string name;
             for (const Known& k : known(c.workspace))
                 if (k.fingerprint == fingerprint) name = k.name;
             if (name.empty()) throw Error("Chave desconhecida: " + fingerprint + ".");
             if (!a.has("confirmar"))
                 throw Error("Você conferiu " + fingerprint + " com " + name +
                             " por outro meio (telefone, mensagem, pessoalmente)? Se sim, repita com --confirmar.");
             confirm(c.workspace, fingerprint);
             return said("Chave de " + name + " confirmada: " + fingerprint +
                         ". As cópias assinadas por ela aparecem como de chave confirmada.");
         }},
        {"chave revoga",
         "",
         "<impressão digital>",
         "Deixa de aceitar uma chave: as cópias que ela assinar passam a ser recusadas",
         {{"confirmar", "", "", "revoga de fato"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string fingerprint = text::trim(a.rest());
             std::string name;
             for (const Known& k : known(c.workspace))
                 if (k.fingerprint == fingerprint) name = k.name;
             if (name.empty()) throw Error("Chave desconhecida: " + fingerprint + ".");
             if (!a.has("confirmar"))
                 throw Error("Revogar " + fingerprint + " (" + name +
                             ")? As próximas cópias assinadas por ela serão recusadas; os projetos já importados "
                             "ficam como estão. Repita com --confirmar.");
             revoke(c.workspace, fingerprint);
             return said("Chave de " + name + " revogada: " + fingerprint +
                         ". Para voltar a aceitá-la: chave confirma " + fingerprint + " --confirmar");
         }},
        {"chave esquece",
         "",
         "<impressão digital>",
         "Tira uma chave da lista das conhecidas; as cópias que ela assinou continuam como estão",
         {{"confirmar", "", "", "tira de fato"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string fingerprint = text::trim(a.rest());
             if (!a.has("confirmar"))
                 throw Error("Tirar " + fingerprint + " das chaves conhecidas? Repita com --confirmar.");
             if (!forget(c.workspace, fingerprint)) throw Error("Chave desconhecida: " + fingerprint + ".");
             return said("Chave esquecida: " + fingerprint + ". A próxima cópia dela será tratada como nova.");
         }},
    };
}

}  // namespace studium::assinatura
