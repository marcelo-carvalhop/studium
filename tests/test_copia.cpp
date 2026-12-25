// The copy of a whole project (.studium) and the origin of a project: who created it and when never changes,
// wherever the project goes.
#include <sys/stat.h>

#include <cstring>
#include <set>

#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/tar.hpp"
#include "check.hpp"
#include "core/assinatura.hpp"
#include "core/copia.hpp"
#include "core/credito.hpp"
#include "core/lixeira.hpp"
#include "core/history.hpp"
#include "core/origem.hpp"
#include "fixture.hpp"

using namespace studium;
using fixture::Screen;
using fixture::Space;

namespace {

Result run(Context& c, std::string_view name, std::vector<std::string> words,
           std::map<std::string, std::string, std::less<>> options = {}) {
    for (const Command& cmd : commands())
        if (cmd.name == name) return cmd.run(c, Arguments{std::move(words), std::move(options)});
    throw Error("Comando ausente: " + std::string(name));
}

struct Piece {
    std::string name, content;
    bool folder = false;
    long long modified = 0;
};

std::vector<Piece> unpack(const std::string& file) {
    std::vector<Piece> out;
    tar::Reader r({[&](const std::string& p) { out.push_back({p, {}, true, 0}); },
                   [&](const std::string& p, std::uint64_t, long long m) { out.push_back({p, {}, false, m}); },
                   [&](std::string_view piece) { out.back().content += piece; }, [] {}});
    const std::string packed = files::read(file, 1u << 30);
    size_t fed = 0;
    const auto done = process::filter(
        {"gzip", "-d", "-c"},
        [&](char* b, size_t cap) {
            const size_t n = std::min(cap, packed.size() - fed);
            std::memcpy(b, packed.data() + fed, n);
            fed += n;
            return n;
        },
        [&](std::string_view piece) {
            r.feed(piece);
            return true;
        });
    CHECK(done.ok());
    r.finish();
    return out;
}

void pack(const std::vector<Piece>& items, const std::string& file) {
    std::string t;
    for (const Piece& i : items)
        t += tar::header(i.name, i.content.size(), i.folder, i.modified) + i.content + tar::padding(i.content.size());
    t += tar::end();
    size_t fed = 0;
    std::string packed;
    process::filter(
        {"gzip", "-n", "-c"},
        [&](char* b, size_t cap) {
            const size_t n = std::min(cap, t.size() - fed);
            std::memcpy(b, t.data() + fed, n);
            fed += n;
            return n;
        },
        [&](std::string_view piece) {
            packed += piece;
            return true;
        });
    files::write_atomic(file, packed);
}

Piece& find(std::vector<Piece>& items, const std::string& name) {
    for (Piece& i : items)
        if (i.name == name) return i;
    throw Error("Ausente na cópia: " + name);
}

// A project of Marina with a few versions: the history the copy must carry.
std::string project_with_history(Space& space) {
    space.simple("tcc", "TCC — CAN FD");
    const std::string root = space.ws.project_path("tcc");
    History(root).start("Marina Duarte");
    Context c{space.ws, "tcc", false};
    run(c, "notae nova", {"O relógio lógico"}, {{"id", "relogio"}, {"tipo", "tecnica"}});
    run(c, "scriptorium nova", {"Introdução"}, {{"formato", "capitulo"}});
    return root;
}

// The keys of a test live in its own folder: STUDIUM_SSH points there while the test uses that workspace.
void keys_of(const Space& s) { ::setenv("STUDIUM_SSH", (s.path + "/ssh").c_str(), 1); }

bool no_ssh() {
    if (assinatura::available()) return false;
    std::printf("        ssh-keygen ausente: assinatura não testada\n");
    return true;
}

bool refused(const std::function<void()>& f, std::string_view why) {
    try {
        f();
    } catch (const Error& e) {
        if (std::string(e.what()).find(why) != std::string::npos) return true;
        std::printf("        recusada por outro motivo: %s\n", e.what());
        return false;
    }
    return false;
}

bool leftovers(const std::string& folder) {
    for (const files::Entry& e : files::list(folder))
        if (text::starts_with(e.name, ".studium-tmp-")) return true;
    return false;
}

}  // namespace

TEST(criacao_registra_a_origem) {
    Space space;
    space.simple("tcc", "TCC — CAN FD");
    const origem::Origin o = origem::read(space.ws, "tcc");
    CHECK(o.recorded);
    CHECK(o.authors == std::vector<std::string>{"Marina Duarte"});
    CHECK(!o.created.empty());
    EQUAL(o.events.size(), size_t{1});
    EQUAL(o.events[0].kind, std::string("criação"));
    CHECK(space.ws.project("tcc").authors == std::vector<std::string>{"Marina Duarte"});
    const auto st = files::stat(space.ws.project_path("tcc") + "/" + std::string(origem::kFile));
    struct ::stat raw {};
    CHECK(st && ::stat((space.ws.project_path("tcc") + "/" + std::string(origem::kFile)).c_str(), &raw) == 0 &&
          (raw.st_mode & 0222) == 0);  // read-only for people
    // Coauthorship is added, never swapped: the original authorship stays first, and a name is not repeated.
    Context c{space.ws, "tcc", false};
    run(c, "projeto coautoria", {"Joana Lima"});
    EQUAL(origem::authorship_of(space.ws, "tcc"), std::string("Marina Duarte e Joana Lima"));
    THROWS(run(c, "projeto coautoria", {"joana lima"}));
    CHECK(space.ws.project("tcc").authors == (std::vector<std::string>{"Marina Duarte", "Joana Lima"}));
}

TEST(origem_alterada_a_mao_e_apontada) {
    Space space;
    const std::string root = project_with_history(space);
    const std::string file = root + "/" + std::string(origem::kFile);
    EQUAL(origem::divergence(space.ws, "tcc"), std::string());
    // A hand edit of the authorship shows against the recorded versions, and the copy refuses to leave.
    std::string raw = files::read(file);
    raw.replace(raw.find("Marina Duarte"), 13, "Outra Pessoa");
    ::chmod(file.c_str(), 0644);
    files::write_atomic(file, raw);
    CHECK(!origem::divergence(space.ws, "tcc").empty());
    Context c{space.ws, "tcc", false};
    THROWS(run(c, "projeto exporta", {}));
    CHECK(!leftovers(copia::folder(space.ws)));
    // Recorded as a version, the change is left out of the chain; put back, the origin is whole again.
    History(root).record("troca", "Outra Pessoa");
    CHECK(origem::divergence(space.ws, "tcc").find("autoria") != std::string::npos);
    raw.replace(raw.find("Outra Pessoa"), 12, "Marina Duarte");
    files::write_atomic(file, raw);
    EQUAL(origem::divergence(space.ws, "tcc"), std::string());
    EQUAL(origem::chain_at(root).ignored.size(), size_t{1});
    // Removed, it comes back from the history at the next change, never rebuilt from the ficha.
    files::remove_file(file);
    Project p = space.ws.project("tcc");
    p.authors = {"Outra Pessoa"};
    space.ws.save(p);
    run(c, "projeto coautoria", {"Joana Lima"});
    CHECK(origem::read(space.ws, "tcc").authors == std::vector<std::string>{"Marina Duarte"});
}

TEST(origem_chave_repetida_compara_cada_ocorrencia) {
    const std::string path = std::string(STUDIUM_SOURCE) + "/tests/fuzz/sementes/origem-chave-repetida.json";
    const origem::Origin first = origem::from_json(Json::parse_strict(files::read(path)));
    EQUAL(first.keys.size(), size_t{2});
    CHECK(first.keys[0].fingerprint == first.keys[1].fingerprint && first.keys[0].name == first.keys[1].name);
    CHECK(first.keys[0].when != first.keys[1].when);
    const origem::Origin roundtrip = origem::from_json(Json::parse_strict(origem::to_json(first).dump()));
    EQUAL(origem::compare(first, first), std::string());
    EQUAL(origem::compare(first, roundtrip), std::string());
    origem::Origin changed = roundtrip;
    changed.keys[1].when = changed.keys[0].when;
    CHECK(!origem::compare(first, changed).empty());
    changed = roundtrip;
    changed.keys.pop_back();
    CHECK(!origem::compare(first, changed).empty());
    changed = roundtrip;
    changed.events.pop_back();
    CHECK(!origem::compare(first, changed).empty());
    // A missing public key in an older record is still compatible.
    changed = roundtrip;
    changed.keys[0].key = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHNfi/ibdRk8AxMev+OVbnZzzfMvcb9NkbNPQgHwvKtD";
    EQUAL(origem::compare(first, changed), std::string());
    EQUAL(origem::compare(changed, first), std::string());
    // Even identical timestamps do not let one occurrence stand in for two.
    changed.keys[1].when = changed.keys[0].when;
    origem::Origin reversed = changed;
    std::swap(reversed.keys[0], reversed.keys[1]);
    EQUAL(origem::compare(changed, reversed), std::string());
    reversed.keys.pop_back();
    CHECK(!origem::compare(changed, reversed).empty());
}

TEST(copia_vai_e_volta_com_historico_e_origem) {
    Space space;
    const std::string root = project_with_history(space);
    Context c{space.ws, "tcc", false};
    files::write_atomic(root + "/Notae/rascunho.org~", "cópia de segurança do editor");
    const Result out = run(c, "projeto exporta", {});
    const std::string copy = out.json.str("arquivo");
    CHECK(files::is_file(copy));
    CHECK(out.text.find("rascunho.org~ (cópia de segurança de editor)") != std::string::npos);
    const auto st = files::stat(copy);
    struct ::stat raw {};
    CHECK(st && ::stat(copy.c_str(), &raw) == 0 && (raw.st_mode & 077) == 0);  // the owner's alone
    CHECK(!leftovers(copia::folder(space.ws)));
    const std::string fingerprint = out.json.str("sha256");
    EQUAL(fingerprint.size(), size_t{64});
    EQUAL(sha256(files::read(copy, 1u << 30)), fingerprint);

    // Another instance, another person.
    fixture::Temporary other;
    Workspace there(other.path + "/Outra");
    there.init("Heitor Valadares", "");
    Context h{there, "", false};
    const copia::Summary seen = copia::describe(copy);
    EQUAL(seen.manifest.project, std::string("tcc"));
    CHECK(seen.manifest.origin.authors == std::vector<std::string>{"Marina Duarte"});
    const Result in = run(h, "projeto importa", {copy});
    EQUAL(in.json.str("projeto"), std::string("tcc"));
    EQUAL(in.json.str("sha256"), fingerprint);
    const std::string arrived = there.project_path("tcc");
    // The same files, byte for byte, without the editor's backup.
    for (const std::string& f : {"project.json", "projeto.org", "Scriptorium/introducao.org"})
        EQUAL(sha256(files::read(arrived + "/" + f)), sha256(files::read(root + "/" + f)));
    CHECK(!files::exists(arrived + "/Notae/rascunho.org~"));
    // The history came whole: Marina's versions, then the arrival, recorded by Heitor.
    const History hh(arrived);
    CHECK(hh.active());
    const std::string authors = hh.ask({"log", "--format=%an"});
    CHECK(authors.find("Marina Duarte") != std::string::npos);
    EQUAL(text::lines(authors).front(), std::string("Heitor Valadares"));
    CHECK(hh.roots() == History(root).roots());
    // The authorship is Marina's in Heitor's instance too: no document there takes his name in its place.
    EQUAL(origem::authorship_of(there, "tcc"), std::string("Marina Duarte"));
    const origem::Origin o = origem::read(there, "tcc");
    EQUAL(o.events.back().kind, std::string("importação"));
    EQUAL(o.events.back().who, std::string("Heitor Valadares"));
    CHECK(o.events.back().detail.find(fingerprint) != std::string::npos);
    EQUAL(origem::divergence(there, "tcc"), std::string());
    Context in_project{there, "tcc", false};
    run(in_project, "scriptorium composicao grava", {});
    CHECK(files::read(arrived + "/Scriptorium/Estrutura/manuscrito.org").find("#+AUTHOR: Marina Duarte\n") !=
          std::string::npos);
    CHECK(!leftovers(there.root() + "/Proiecta"));
    // The same file again is the same copy (TUT-019): refused, saying as which project it came, even with
    // another name. As an independent project it needs --de-novo, and another name; the ficha follows, and the
    // original identifier stays.
    THROWS(run(h, "projeto importa", {copy}));
    bool told = false;
    try {
        run(h, "projeto importa", {copy}, {{"como", "tcc-revisao"}});
    } catch (const Error& e) {
        told = std::string(e.what()).find("já foi importada como tcc") != std::string::npos;
    }
    CHECK(told && !files::exists(there.root() + "/Proiecta/tcc-revisao"));
    run(h, "projeto importa", {copy}, {{"como", "tcc-revisao"}, {"de-novo", "sim"}});
    EQUAL(there.project("tcc-revisao").id, std::string("tcc-revisao"));
    EQUAL(origem::read(there, "tcc-revisao").project, std::string("tcc"));
}

TEST(copia_alterada_e_recusada) {
    Space space;
    project_with_history(space);
    Context c{space.ws, "tcc", false};
    const std::string copy = run(c, "projeto exporta", {}).json.str("arquivo");
    fixture::Temporary other;
    Workspace there(other.path + "/Outra");
    there.init("Heitor Valadares", "");
    const std::string wrong = other.path + "/alterada.studium";
    const auto refused = [&](const std::vector<Piece>& items, std::string_view why) {
        pack(items, wrong);
        bool thrown = false;
        try {
            copia::import(there, wrong);
        } catch (const Error& e) {
            thrown = std::string(e.what()).find(why) != std::string::npos;
            if (!thrown) std::printf("        recusada por outro motivo: %s\n", e.what());
        }
        CHECK(thrown);
        CHECK(!there.has_project("tcc"));
        CHECK(!leftovers(there.root() + "/Proiecta"));
    };
    const std::vector<Piece> original = unpack(copy);
    // One byte of a text.
    auto items = original;
    find(items, "projeto/projeto.org").content += " ";
    refused(items, "tamanho");
    items = original;
    find(items, "projeto/projeto.org").content[0] ^= 1;
    refused(items, "não confere");
    // A file that the manifest does not know, a link, a path that leaves the copy.
    items = original;
    items.push_back({"projeto/intruso.sh", "rm -rf ~", false, 0});
    refused(items, "não está no manifesto");
    items = original;
    items.push_back({"projeto/../../fora.txt", "x", false, 0});
    refused(items, "sai da cópia");
    // The authorship swapped in the manifest and in the project alike: the history still says otherwise.
    items = original;
    for (const std::string& name :
         std::vector<std::string>{"studium/manifesto.json", "projeto/" + std::string(origem::kFile)}) {
        std::string& text = find(items, name).content;
        for (size_t at = text.find("Marina Duarte"); at != std::string::npos; at = text.find("Marina Duarte", at))
            text.replace(at, 13, "Heitor Valadares");
    }
    // The manifest must then also say the new fingerprints, as a forger would write them.
    Json m = Json::parse(find(items, "studium/manifesto.json").content);
    Json fixed = m;
    Json list = Json::array();
    for (const Json& f : m.find("arquivos")->items()) {
        Json e = f;
        const std::string& content = find(items, "projeto/" + f.str("caminho")).content;
        e.set("sha256", sha256(content)).set("bytes", std::to_string(content.size()));
        list.push(std::move(e));
    }
    fixed.set("arquivos", std::move(list));
    long long total = 0;
    for (const Json& f : fixed.find("arquivos")->items()) total += std::stoll(f.str("bytes"));
    fixed.set("bytes", std::to_string(total));
    find(items, "studium/manifesto.json").content = fixed.dump() + "\n";
    refused(items, "autoria");
    // Not a copy at all.
    files::write_atomic(wrong, "texto qualquer");
    THROWS(copia::describe(wrong));
}

TEST(paineis_da_copia) {
    Space space;
    project_with_history(space);
    Screen s(space.ws, 100, 30, "tcc");
    s.press({"X"});
    EQUAL(s.code(), 107);
    CHECK(s.shows("Marina Duarte"));
    CHECK(s.shows("O QUE A CÓPIA LEVA"));
    s.press({"enter"});
    CHECK(s.shows("Cópia gravada"));
    CHECK(s.shows("CÓPIAS GRAVADAS"));
    // The row shows the start of the file's SHA-256 and that it went unsigned: no blank column, no stray space.
    const std::string sum = sha256(files::read(copia::folder(space.ws) + "/tcc-2027-03-22.studium", 1u << 30));
    CHECK(s.shows("  " + sum.substr(0, 12)));
    CHECK(s.shows("  não  "));
    s.press({"I"});
    EQUAL(s.code(), 8);
    CHECK(s.shows("tcc-2027-03-22.studium"));
    s.press({"enter"});  // the identifier is taken here: the command line asks for another
    CHECK(s.shows("--como tcc-2"));
}

// TUT-006: a signature that could not be checked never makes a key known, and the copy never says it was checked.
// A checked one makes it "vista", not confirmed: only the person confirms, after comparing the fingerprint.
TEST(tut_006_chave_nao_conferida_nunca_fica_conhecida) {
    if (no_ssh()) return;
    Space marina;
    project_with_history(marina);
    keys_of(marina);
    Context c{marina.ws, "tcc", false};
    const std::string fp = run(c, "chave cria", {}, {{"sem-senha", "sim"}}).json.str("impressao");
    const std::string file = run(c, "projeto exporta", {}).json.str("arquivo");

    Space heitor;
    heitor.ws.configure("author", "Heitor Lima");
    Context h{heitor.ws, "", false};
    // Without ssh-keygen: the copy opens, says the signature was not checked, and the key stays unknown.
    const std::string bin = heitor.path + "/bin";
    files::make_directories(bin);
    for (const char* tool : {"git", "gzip"})
        CHECK(::symlink(process::which(tool).c_str(), (bin + "/" + tool).c_str()) == 0);
    const std::string path = std::getenv("PATH");
    ::setenv("PATH", bin.c_str(), 1);
    const Result unchecked = run(h, "projeto importa", {file});
    ::setenv("PATH", path.c_str(), 1);
    CHECK(unchecked.text.find("não conferida") != std::string::npos);
    CHECK(unchecked.text.find("válida") == std::string::npos);
    CHECK(assinatura::known(heitor.ws).empty());
    CHECK(origem::read(heitor.ws, "tcc").events.back().detail.find("não conferida") != std::string::npos);

    // With it, in another workspace: checked, the key is seen; confirmed only by the person.
    Space lia;
    lia.ws.configure("author", "Lia Souza");
    Context l{lia.ws, "", false};
    run(l, "projeto importa", {file});
    const auto seen = assinatura::known(lia.ws);
    CHECK(seen.size() == 1 && seen.front().decision == assinatura::Decision::seen && seen.front().checked);
    CHECK(assinatura::standing(lia.ws, "Marina Duarte", fp).trust == assinatura::Trust::Known);
    CHECK(refused([&] { run(l, "chave confirma", {fp}); }, "repita com --confirmar"));
    run(l, "chave confirma", {fp}, {{"confirmar", "sim"}});
    CHECK(assinatura::standing(lia.ws, "Marina Duarte", fp).trust == assinatura::Trust::Confirmed);
    CHECK(assinatura::known(lia.ws).front().events.size() == 2);  // seen, then confirmed: the decisions stay
}

// TUT-006, TUT-019: another key under a known name, and the known key under another name, wait for the person:
// they count for nothing, and the key that was known stays as it was. A revoked key makes its copies refused;
// confirmed again, they are accepted.
TEST(tut_019_ciclo_de_confianca) {
    if (no_ssh()) return;
    Space marina;
    project_with_history(marina);
    keys_of(marina);
    Context c{marina.ws, "tcc", false};
    const std::string fp = run(c, "chave cria", {}, {{"sem-senha", "sim"}}).json.str("impressao");
    const std::string first = run(c, "projeto exporta", {}).json.str("arquivo");

    Space heitor;
    heitor.ws.configure("author", "Heitor Lima");
    Context h{heitor.ws, "", false};
    run(h, "projeto importa", {first});
    run(h, "chave confirma", {fp}, {{"confirmar", "sim"}});

    // Someone else signs as Marina Duarte, with another key.
    Space other;
    project_with_history(other);
    ::setenv("STUDIUM_SSH", (other.path + "/ssh").c_str(), 1);
    Context o{other.ws, "tcc", false};
    const std::string fp2 = run(o, "chave cria", {}, {{"sem-senha", "sim"}}).json.str("impressao");
    const std::string forged = run(o, "projeto exporta", {}).json.str("arquivo");
    CHECK(fp2 != fp);
    CHECK(copia::verify(heitor.ws, forged).signature.trust == assinatura::Trust::OtherKey);
    run(h, "projeto importa", {forged}, {{"como", "tcc-outra"}});
    bool pending = false;
    for (const assinatura::Known& k : assinatura::known(heitor.ws)) {
        if (k.fingerprint == fp) CHECK(k.decision == assinatura::Decision::confirmed);
        if (k.fingerprint == fp2) pending = k.decision == assinatura::Decision::pending;
    }
    CHECK(pending);
    CHECK(assinatura::standing(heitor.ws, "Marina Duarte", fp2).trust == assinatura::Trust::OtherKey);
    CHECK(assinatura::standing(heitor.ws, "Marina Duarte", fp).trust == assinatura::Trust::Confirmed);

    // Revoked: the next copy it signs is refused before anything is made; confirmed again, it is accepted.
    run(h, "chave revoga", {fp}, {{"confirmar", "sim"}});
    keys_of(marina);
    const std::string later = run(c, "projeto exporta", {}).json.str("arquivo");
    CHECK(refused([&] { run(h, "projeto importa", {later}, {{"como", "tcc-depois"}}); }, "uma chave que você revogou"));
    CHECK(!files::exists(heitor.ws.root() + "/Proiecta/tcc-depois"));
    run(h, "chave confirma", {fp}, {{"confirmar", "sim"}});
    run(h, "projeto importa", {later}, {{"como", "tcc-depois"}});
    CHECK(files::is_file(heitor.ws.root() + "/Proiecta/tcc-depois/project.json"));
}

// TUT-019: a list of keys from an earlier version (format 1) is read with its keys "anterior à 0.15": shown, never
// taken for confirmed; the next change writes format 2, and 0.14.1 refuses a format it does not know.
TEST(tut_019_chaves_de_versao_anterior) {
    Space s;
    const std::string file = s.ws.root() + "/" + std::string(assinatura::kKnownFile);
    files::make_directories(files::parent(file));
    files::write_atomic(file,
                        "{\"formato\": 1, \"chaves\": [{\"nome\": \"Ana\", \"chave\": \"ssh-ed25519 AAAA\", "
                        "\"impressao\": \"SHA256:antiga\", \"desde\": \"2026-01-02T10:00:00\", \"de\": \"cópia x\", "
                        "\"propria\": false}]}\n");
    const auto old = assinatura::known(s.ws);
    CHECK(old.size() == 1 && old.front().decision == assinatura::Decision::legacy && !old.front().checked);
    CHECK(assinatura::standing(s.ws, "Ana", "SHA256:antiga").trust == assinatura::Trust::Legacy);
    CHECK(assinatura::confirm(s.ws, "SHA256:antiga"));
    EQUAL(Json::parse(files::read(file)).num("formato"), 2LL);
    CHECK(assinatura::standing(s.ws, "Ana", "SHA256:antiga").trust == assinatura::Trust::Confirmed);
}

int main(int argc, char** argv) { return check::run(argc, argv); }

TEST(chaves_ssh) {
    // RFC 4648, the vectors of section 10.
    for (const auto& [plain, coded] : std::vector<std::pair<std::string, std::string>>{
             {"", ""}, {"f", "Zg=="}, {"fo", "Zm8="}, {"foo", "Zm9v"}, {"foob", "Zm9vYg=="}, {"foobar", "Zm9vYmFy"}}) {
        EQUAL(text::base64(plain), coded);
        std::string back;
        CHECK(text::from_base64(coded, back) && back == plain);
    }
    std::string ignored;
    CHECK(!text::from_base64("Zm9v!", ignored));
    CHECK(!text::from_base64("Zg==Zg==", ignored));
    if (no_ssh()) return;
    Space space;
    keys_of(space);
    Context c{space.ws, "", false};
    const Result made = run(c, "chave cria", {}, {{"sem-senha", "sim"}});
    const std::string pub_file = space.path + "/ssh/id_ed25519_studium.pub";
    const std::string line = text::trim(files::read(pub_file));
    const auto pub = assinatura::parse_public(line);
    CHECK(pub.has_value());
    EQUAL(pub->kind(), std::string("Ed25519"));
    EQUAL(pub->comment, std::string("Marina Duarte · Studium"));
    // The fingerprint Studium computes is the one ssh-keygen shows.
    const auto shown = process::capture({"ssh-keygen", "-lf", pub_file});
    CHECK(shown.out.find(pub->fingerprint()) != std::string::npos);
    EQUAL(made.json.str("impressao"), pub->fingerprint());
    // A key that says one type and is another, an old DSA key and a line with more than a key are not keys.
    CHECK(!assinatura::parse_public("ssh-rsa " + pub->blob));
    CHECK(!assinatura::parse_public("ssh-dss " + pub->blob));
    CHECK(!assinatura::parse_public(pub->line() + "\nssh-ed25519 " + pub->blob));
    CHECK(!assinatura::parse_public("ssh-ed25519 não-é-base64"));
    // Chosen at once, known as the person's own, and never created twice.
    const auto chosen = assinatura::chosen(space.ws);
    CHECK(chosen && chosen->pub.fingerprint() == pub->fingerprint());
    CHECK(assinatura::standing(space.ws, "Marina Duarte", pub->fingerprint()).trust == assinatura::Trust::Own);
    CHECK(refused([&] { run(c, "chave cria", {}, {{"sem-senha", "sim"}}); }, "Já existe"));
    // A signature checks only with its key, its data and its purpose.
    assinatura::Key k = *chosen;
    const std::string signature = assinatura::sign(k, "dados");
    CHECK(assinatura::verify(*pub, "dados", signature) == assinatura::Check::Good);
    CHECK(assinatura::verify(*pub, "dados!", signature) == assinatura::Check::Bad);
    const auto git = process::capture({"ssh-keygen", "-Y", "sign", "-n", "git", "-f", k.path}, {}, "dados");
    CHECK(git.ok());
    CHECK(assinatura::verify(*pub, "dados", git.out) == assinatura::Check::Bad);  // made for Git, not for a copy
    run(c, "chave usa", {"nenhuma"});
    CHECK(!assinatura::chosen(space.ws));
    run(c, "chave usa", {"automatica"});
    CHECK(assinatura::chosen(space.ws).has_value());
}

// A project that passes through a Studium 0.9.0 comes back: 0.9.0 rewrites the origin with the fields it knows,
// and leaves the list of keys out. The event of each key stays (every version keeps the events), and the key
// reads from it; the next copy signed with that key puts the key itself back.
TEST(chave_na_origem_sobrevive_a_versao_anterior) {
    if (no_ssh()) return;
    Space marina;
    const std::string root = project_with_history(marina);
    keys_of(marina);
    Context c{marina.ws, "tcc", false};
    const std::string fp = run(c, "chave cria", {}, {{"sem-senha", "sim"}}).json.str("impressao");
    run(c, "projeto exporta", {});
    const std::string file = root + "/" + std::string(origem::kFile);
    // What 0.9.0 writes: the same record, without "chaves", recorded as a version.
    Json raw = Json::parse(files::read(file));
    CHECK(raw.find("chaves") != nullptr);
    Json older = Json::object();
    for (const char* field : {"formato", "projeto", "titulo", "autoria", "criacao", "coautoria", "eventos"})
        older.set(field, *raw.find(field));
    ::chmod(file.c_str(), 0644);
    files::write_atomic(file, older.dump() + "\n", 0400);
    History(root).record("Cópia importada", "Heitor Lima");
    EQUAL(origem::divergence(marina.ws, "tcc"), std::string());
    const origem::Origin o = origem::read(marina.ws, "tcc");
    EQUAL(o.keys.size(), size_t{1});
    CHECK(o.keys[0].key.empty() && o.keys[0].fingerprint == fp && o.keys[0].name == "Marina Duarte");
    EQUAL(o.keys[0].kind, std::string("Ed25519"));
    CHECK(run(c, "projeto origem", {}).text.find("Chave de Marina Duarte: " + fp + " (Ed25519)") != std::string::npos);
    // The next signed copy puts the key back, in its own version, and the copy checks on the other side.
    const Result again = run(c, "projeto exporta", {});
    CHECK(again.message.find("Cópia gravada e assinada") != std::string::npos);
    const auto pub = assinatura::parse_public(files::read(marina.path + "/ssh/id_ed25519_studium.pub"));
    CHECK(pub && origem::read(marina.ws, "tcc").keys[0].key == pub->line());
    bool ok = false;
    CHECK(History(root).ask({"log", "--format=%s"}, &ok).find("Chave de assinatura reposta na origem") !=
          std::string::npos);
    EQUAL(origem::divergence(marina.ws, "tcc"), std::string());
    Space heitor;
    heitor.ws.configure("author", "Heitor Lima");
    const copia::Summary s = copia::verify(heitor.ws, again.json.str("arquivo"));
    CHECK(s.signature.state == copia::Summary::Signature::Good);
    // Taking the event away too is taking the key away: the chain says so.
    Json bare = Json::parse(files::read(file));
    Json events = Json::array();
    for (const Json& e : bare.find("eventos")->items())
        if (e.str("tipo") != "chave") events.push(e);
    Json stripped = Json::object();
    for (const char* field : {"formato", "projeto", "titulo", "autoria", "criacao", "coautoria"})
        stripped.set(field, *bare.find(field));
    stripped.set("eventos", std::move(events));
    files::write_atomic(file, stripped.dump() + "\n", 0400);
    EQUAL(origem::divergence(marina.ws, "tcc"),
          std::string("uma chave foi retirada em relação às versões registradas"));
}

// Only projects are deleted, and to the Lixeira first: whole, with the history, and back again with what happened
// recorded in the origin.
TEST(projeto_excluido_vai_para_a_lixeira) {
    Space s;
    const std::string root = project_with_history(s);
    Context c{s.ws, "", false};
    fixture::clock("2027-03-22T13:42");
    const Result asked = run(c, "projeto exclui", {"tcc"});
    CHECK(asked.message.find("Para confirmar: projeto exclui tcc --confirmar") != std::string::npos);
    CHECK(s.ws.has_project("tcc"));  // nothing happens without --confirmar
    const Result gone = run(c, "projeto exclui", {"tcc"}, {{"confirmar", "sim"}});
    EQUAL(gone.message,
          std::string("Projeto tcc na Lixeira, até 21/04/2027. Para trazê-lo de volta: lixeira restaura tcc"));
    CHECK(!s.ws.has_project("tcc"));
    const auto all = lixeira::entries(s.ws);
    EQUAL(all.size(), size_t{1});
    const lixeira::Entry& e = all[0];
    EQUAL(e.name, std::string("tcc-2027-03-22-1342"));
    CHECK(e.readable && e.project == "tcc" && e.by == "Marina Duarte" && e.files > 0);
    CHECK(e.expires && e.expires->iso() == "2027-04-21");
    struct ::stat st {};
    CHECK(::stat(e.path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0700);
    CHECK(::stat((e.path + "/exclusao.json").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
    // The history went with it, and says the deletion; the origin, too.
    bool ok = false;
    CHECK(History(e.path + "/tcc").ask({"log", "--format=%s", "-1"}, &ok).find("Projeto excluído") !=
          std::string::npos);
    CHECK(files::read(e.path + "/tcc/" + std::string(origem::kFile)).find("\"exclusão\"") != std::string::npos);

    fixture::clock("2027-03-25T10:00");
    const Result back = run(c, "lixeira restaura", {"tcc"});
    CHECK(back.message.find("Projeto tcc de volta") != std::string::npos);
    CHECK(s.ws.has_project("tcc"));
    CHECK(lixeira::entries(s.ws).empty());  // the entry leaves with the project
    std::vector<std::string> kinds;
    for (const origem::Event& ev : origem::read(s.ws, "tcc").events) kinds.push_back(ev.kind);
    CHECK(kinds.size() >= 2 && kinds[kinds.size() - 2] == "exclusão" && kinds.back() == "restauração");
    EQUAL(origem::divergence(s.ws, "tcc"), std::string());
    CHECK(History(root).ask({"log", "--format=%s", "-1"}, &ok).find("Projeto de volta da Lixeira") !=
          std::string::npos);

    // With the name taken, it comes back under another, and the origin keeps the identifier it was created with.
    run(c, "projeto exclui", {"tcc"}, {{"confirmar", "sim"}});
    s.simple("tcc", "Outro TCC");
    CHECK(refused([&] { run(c, "lixeira restaura", {"tcc"}); }, "--como tcc-2"));
    run(c, "lixeira restaura", {"tcc"}, {{"como", "tcc-antigo"}});
    EQUAL(s.ws.project("tcc-antigo").id, std::string("tcc-antigo"));
    EQUAL(origem::read(s.ws, "tcc-antigo").project, std::string("tcc"));
    EQUAL(origem::divergence(s.ws, "tcc-antigo"), std::string());
    EQUAL(s.ws.project("tcc").title, std::string("Outro TCC"));

    // For good: one entry, or all of them; never outside the Lixeira.
    run(c, "projeto exclui", {"tcc"}, {{"confirmar", "sim"}});
    run(c, "projeto exclui", {"tcc-antigo"}, {{"confirmar", "sim"}});
    EQUAL(lixeira::entries(s.ws).size(), size_t{2});
    CHECK(run(c, "lixeira apaga", {"tcc"}).message.find("--confirmar") != std::string::npos);
    EQUAL(lixeira::entries(s.ws).size(), size_t{2});
    run(c, "lixeira apaga", {"tcc"}, {{"confirmar", "sim"}});
    EQUAL(lixeira::entries(s.ws).size(), size_t{1});
    CHECK(refused([&] { lixeira::erase(s.ws, "../Proiecta"); }, "inválida"));
    run(c, "lixeira esvazia", {}, {{"confirmar", "sim"}});
    CHECK(lixeira::entries(s.ws).empty());
    CHECK(s.ws.projects().empty());
    fixture::clock("2027-03-22T13:42");
}

// A deletion that cannot happen leaves the project as it was: no event in the origin, no version, nothing in the
// Lixeira. When the move fails after the record, the project stays and the Lixeira is left clean.
TEST(exclusao_que_falha_nao_deixa_rastro) {
    Space s;
    const std::string root = project_with_history(s);
    Context c{s.ws, "", false};
    fixture::clock("2027-03-22T13:42");
    const auto events = [&] { return origem::read(s.ws, "tcc").events.size(); };
    bool ok = false;
    const std::string head = History(root).head();
    const size_t before = events();

    // A file where the Lixeira should be: the deletion does not start.
    files::write_atomic(s.ws.root() + "/Lixeira", "não é uma pasta\n", 0600);
    CHECK(refused([&] { run(c, "projeto exclui", {"tcc"}, {{"confirmar", "sim"}}); }, ""));
    CHECK(s.ws.has_project("tcc"));
    EQUAL(events(), before);
    EQUAL(History(root).head(), head);
    files::remove_tree(s.ws.root() + "/Lixeira");

    // The move refused after the record: the project stays whole, and the entry goes.
    bool called = false;
    CHECK(refused(
        [&] {
            lixeira::remove(s.ws, "tcc", [&] {
                called = true;
                files::make_directories(lixeira::folder(s.ws) + "/tcc-2027-03-22-1342/tcc/ocupado");
            });
        },
        ""));
    CHECK(called && s.ws.has_project("tcc"));
    CHECK(lixeira::entries(s.ws).empty());
    CHECK(files::list(lixeira::folder(s.ws)).empty());
    EQUAL(History(root).ask({"status", "--porcelain"}, &ok), std::string());
    EQUAL(origem::divergence(s.ws, "tcc"), std::string());
}

// The Lixeira empties itself: what passed the time chosen goes for good, the day it is due, and not before.
TEST(lixeira_esvazia_no_prazo) {
    Space s;
    s.simple("tcc");
    s.simple("artigo", "Artigo");
    Context c{s.ws, "", false};
    fixture::clock("2027-03-01T09:00");
    run(c, "projeto exclui", {"tcc"}, {{"confirmar", "sim"}});
    fixture::clock("2027-03-30T23:59");
    EQUAL(lixeira::expire(s.ws), std::string());
    EQUAL(lixeira::entries(s.ws).size(), size_t{1});
    fixture::clock("2027-03-31T08:00");
    EQUAL(lixeira::expire(s.ws),
          std::string("A Lixeira apagou de vez, passado o prazo de 30 dias: tcc (excluído em 01/03/2027)."));
    CHECK(lixeira::entries(s.ws).empty());
    // Until emptied: nothing goes by itself; 7 days: what is older goes.
    run(c, "projeto exclui", {"artigo"}, {{"confirmar", "sim"}});
    s.ws.configure("lixeira", "manual");
    fixture::clock("2028-01-01T08:00");
    EQUAL(lixeira::expire(s.ws), std::string());
    CHECK(!lixeira::entries(s.ws)[0].expires);
    s.ws.configure("lixeira", "7");
    CHECK(lixeira::expire(s.ws).find("artigo") != std::string::npos);
    CHECK(lixeira::entries(s.ws).empty());
    // A folder put there by hand, without a record, is listed and never emptied by itself.
    files::make_directories(lixeira::folder(s.ws) + "/feito-a-mao");
    EQUAL(lixeira::expire(s.ws), std::string());
    const auto odd = lixeira::entries(s.ws);
    CHECK(odd.size() == 1 && !odd[0].readable);
    fixture::clock("2027-03-22T13:42");
}

TEST(lixeira_nas_telas) {
    Space s;
    s.simple("tcc");
    Screen screen(s.ws, 100, 30);
    screen.press({"d"});
    CHECK(screen.shows("operação pendente"));
    screen.press({"enter"});
    CHECK(screen.shows("Projeto tcc na Lixeira"));
    CHECK(screen.shows("1 na Lixeira"));
    CHECK(!s.ws.has_project("tcc"));
    screen.press({"L"});
    EQUAL(screen.code(), 9);
    CHECK(screen.shows("PROJETOS EXCLUÍDOS"));
    CHECK(screen.shows("em 30 dias"));
    screen.press({"r"});
    CHECK(!s.ws.has_project("tcc"));  // restaurar waits for Enter, as in every table (docs/DESIGN.md, 8.2)
    screen.press({"enter"});
    CHECK(s.ws.has_project("tcc"));
    EQUAL(screen.code(), 100);  // the project that came back opens
    // The configuration screen holds the time and the way to the Lixeira.
    screen.app.go("configuracoes");
    screen.press({"backtab"});  // the last field: the Lixeira, at the end of the workspace section
    CHECK(screen.shows("Prazo da Lixeira"));
    CHECK(screen.shows("Lixeira . . . . . . . : vazia"));
}

// UI-CMD-008: a new deletion from another session must not redirect a pending permanent deletion.
TEST(lixeira_operacoes_preservam_alvos) {
    Space s;
    for (const char* id : {"alpha", "beta", "gamma", "delta"}) s.simple(id);
    Context c{s.ws, "", false};
    fixture::clock("2027-03-22T13:00");
    run(c, "projeto exclui", {"alpha"}, {{"confirmar", "sim"}});
    Screen screen(s.ws, 100, 30, "lixeira");
    EQUAL(screen.code(), 9);
    screen.press({"d"});
    CHECK(screen.shows("operação pendente"));
    fixture::clock("2027-03-22T13:01");
    run(c, "projeto exclui", {"beta"}, {{"confirmar", "sim"}});
    screen.app.refresh();
    CHECK(screen.shows("operação pendente"));
    screen.press({"enter"});
    auto remaining = lixeira::entries(s.ws);
    CHECK(remaining.size() == 1 && remaining[0].project == "beta");

    // Every target of the confirmed batch must be captured before the first command refreshes the table.
    fixture::clock("2027-03-22T13:02");
    run(c, "projeto exclui", {"gamma"}, {{"confirmar", "sim"}});
    fixture::clock("2027-03-22T13:03");
    run(c, "projeto exclui", {"delta"}, {{"confirmar", "sim"}});
    screen.app.refresh();
    screen.press({"g", "space", "space", "d", "enter"});
    remaining = lixeira::entries(s.ws);
    CHECK(remaining.size() == 1 && remaining[0].project == "beta");
}

// CRediT: fourteen roles, each with its identifier, its Portuguese and English names and a line that says it.
TEST(papeis_credit_a_tabela) {
    const auto& all = credito::roles();
    EQUAL(all.size(), size_t{14});
    std::set<std::string> ids, keys, labels;
    for (const credito::Role& r : all) {
        ids.insert(std::string(r.id));
        keys.insert(std::string(r.key));
        labels.insert(std::string(r.label));
        CHECK(!r.english.empty() && !r.group.empty());
        CHECK(text::width(r.definition) <= 72);  // the message line of a window of 80 columns
        CHECK(credito::by_id(r.id) == &r);
        CHECK(credito::url(r) == "https://credit.niso.org/contributor-roles/" + std::string(r.id) + "/");
    }
    EQUAL(ids.size(), size_t{14});
    EQUAL(keys.size(), size_t{14});
    EQUAL(labels.size(), size_t{14});
    // What one types: a key, a label or an English name, with or without accents, or the start of one.
    const auto one = [](std::string_view typed) {
        const auto m = credito::matches(typed);
        return m.size() == 1 ? std::string(m.front()->id) : std::to_string(m.size());
    };
    EQUAL(one("conceitualizacao"), std::string("conceptualization"));
    EQUAL(one("Conceituação"), std::string("conceptualization"));
    EQUAL(one("CONCEPTUALIZATION"), std::string("conceptualization"));
    EQUAL(one("writing-review-editing"), std::string("writing-review-editing"));
    EQUAL(one("revisão"), std::string("writing-review-editing"));
    EQUAL(one("orientação"), std::string("supervision"));
    EQUAL(one("rascunho"), std::string("writing-original-draft"));
    EQUAL(one("anal"), std::string("formal-analysis"));
    EQUAL(one("escrita"), std::string("2"));  // two roles: the person chooses
    EQUAL(one("ana"), std::string("0"));      // three letters say nothing: "Ana" is a name
    EQUAL(one("relógio"), std::string("0"));
}

TEST(papeis_credit_opcionais) {
    Space s;
    const std::string root = project_with_history(s);
    Context c{s.ws, "tcc", false};
    // Nothing is asked: a project without roles lists its authorship and says that roles are optional.
    Result none = run(c, "projeto papeis", {});
    EQUAL(none.rows.size(), size_t{1});
    EQUAL(none.rows[0][2], std::string("—"));
    CHECK(none.message.find("opcional") != std::string::npos);
    CHECK(run(c, "projeto papeis", {}, {{"declaracao", "sim"}}).message.find("Nenhum papel") != std::string::npos);
    CHECK(!credito::any(origem::read(s.ws, "tcc")));
    run(c, "projeto coautoria", {"Prof. Dr. Heitor Valadares"});

    const Result marina = run(c, "projeto papel", {"Marina Duarte", "conceitualizacao", "metodologia", "esboco"});
    EQUAL(marina.message,
          std::string("Papéis de Marina Duarte: Conceitualização, Metodologia e Escrita – esboço original."));
    // Unquoted, the words at the end that are roles are the roles; a part of a name that only one person has
    // names that person.
    run(c, "projeto papel", {"Heitor", "supervisao", "revisao"});
    CHECK(refused([&] { run(c, "projeto papel", {"Heitor", "escrita"}); }, "(esboco) ou"));
    CHECK(refused([&] { run(c, "projeto papel", {"Heitor", "relogio"}); }, "não é um papel do CRediT"));
    CHECK(refused([&] { run(c, "projeto papel", {"Ana Lima", "recursos"}); }, "--colaborador"));
    run(c, "projeto papel", {"Ana", "Lima", "recursos"}, {{"colaborador", "sim"}});
    EQUAL(run(c, "projeto papel", {"Marina Duarte", "metodologia"}).message,
          std::string("Nada mudou: Marina Duarte já tinha esses papéis."));
    run(c, "projeto papel", {"Marina", "investigacao"});
    run(c, "projeto papel", {"Marina", "investigacao"}, {{"retira", "sim"}});
    CHECK(refused([&] { run(c, "projeto papel", {"Marina", "software"}, {{"retira", "sim"}, {"apenas", "sim"}}); },
                  "--retira ou --apenas"));

    const origem::Origin o = origem::read(s.ws, "tcc");
    const auto people = credito::contributions(o);
    EQUAL(people.size(), size_t{3});
    EQUAL(people[1].person, std::string("Prof. Dr. Heitor Valadares"));
    CHECK(people[2].standing == credito::Standing::Collaborator);
    EQUAL(credito::statement(o, false),
          std::string("Marina Duarte: Conceitualização, Metodologia, Escrita – esboço original. Prof. Dr. Heitor "
                      "Valadares: Supervisão, Escrita – revisão e edição. Colaboração: Ana Lima (Recursos)."));
    EQUAL(credito::statement(o, true),
          std::string("Marina Duarte: Conceptualization, Methodology, Writing – original draft. Prof. Dr. Heitor "
                      "Valadares: Supervision, Writing – review & editing. Other contributors: Ana Lima "
                      "(Resources)."));
    // Every role given or taken is an event, with who and when; the one taken away is still there.
    int given = 0, taken = 0;
    for (const origem::Event& e : o.events) {
        given += e.kind == "papel";
        taken += e.kind == "papel retirado";
        if (e.kind == "papel retirado") EQUAL(e.detail, std::string("Investigação (investigation): Marina Duarte"));
    }
    EQUAL(given, 7);
    EQUAL(taken, 1);
    bool ok = false;
    const std::string log = History(root).ask({"log", "--format=%s"}, &ok);
    CHECK(log.find("Papéis CRediT de Marina Duarte: com Conceitualização, Metodologia e Escrita – esboço original") !=
          std::string::npos);
    CHECK(log.find("Papéis CRediT de Marina Duarte: sem Investigação") != std::string::npos);
    EQUAL(origem::divergence(s.ws, "tcc"), std::string());
    // --apenas leaves exactly the roles listed: here, none.
    EQUAL(run(c, "projeto papel", {"Ana Lima"}, {{"apenas", "sim"}}).message,
          std::string("Ana Lima fica sem papéis registrados."));
    EQUAL(credito::contributions(origem::read(s.ws, "tcc")).size(), size_t{2});

    // The roles travel with the copy and arrive as they were, with the events that say them.
    const Result exported = run(c, "projeto exporta", {});
    Space heitor;
    heitor.ws.configure("author", "Heitor Valadares");
    Context h{heitor.ws, "", false};
    const Result imported = run(h, "projeto importa", {exported.json.str("arquivo")});
    CHECK(imported.text.find("Papéis de Marina Duarte: Conceitualização, Metodologia, Escrita – esboço original") !=
          std::string::npos);
    const origem::Origin there = origem::read(heitor.ws, "tcc");
    EQUAL(credito::statement(there, false), credito::statement(origem::read(s.ws, "tcc"), false));

    // A role event taken away by hand is a change of the record: the chain says so.
    const std::string file = root + "/" + std::string(origem::kFile);
    Json raw = Json::parse(files::read(file));
    Json events = Json::array();
    bool dropped = false;
    for (const Json& e : raw.find("eventos")->items())
        if (!dropped && e.str("tipo") == "papel retirado")
            dropped = true;
        else
            events.push(e);
    raw.set("eventos", std::move(events));
    ::chmod(file.c_str(), 0644);
    files::write_atomic(file, raw.dump() + "\n", 0400);
    EQUAL(origem::divergence(s.ws, "tcc"), std::string("um evento foi apagado em relação às versões registradas"));
}

// The screens: the sheet opens on the title as before, the roles are one Enter away, and saving the form of a
// person records only what changed.
TEST(papeis_credit_nas_telas) {
    Space s;
    project_with_history(s);
    Screen screen(s.ws, 100, 30, "tcc");
    screen.app.go("tcc/ficha");
    CHECK(screen.shows("Papéis (CRediT) . . . : nenhum registrado; opcional"));
    EQUAL(screen.app.panel().status(), std::string("CAMPO 2/14"));  // the title, as it always opened
    screen.press({"backtab"}).press({"enter"});
    EQUAL(screen.code(), 102);
    CHECK(screen.shows("Nenhum papel registrado. É opcional"));
    screen.press({"enter"});
    EQUAL(screen.code(), 108);
    CHECK(screen.shows("PAPÉIS DE MARINA DUARTE"));
    CHECK(screen.shows("Ideias; formular ou fazer evoluir os objetivos gerais da pesquisa."));
    screen.press({"space"}).press({"tab"}).press({"s"}).press({"ctrl+s"});
    EQUAL(screen.code(), 102);
    CHECK(screen.shows("Papéis de Marina Duarte: Conceitualização e Metodologia."));
    CHECK(screen.shows("Marina Duarte: Conceitualização, Metodologia."));
    screen.press({"i"});
    CHECK(screen.shows("Marina Duarte: Conceptualization, Methodology."));
    screen.press({"q"});
    EQUAL(screen.code(), 103);
    CHECK(screen.shows("Marina Duarte (2 papéis)"));
}

TEST(copia_assinada_vai_e_volta) {
    if (no_ssh()) return;
    Space marina;
    project_with_history(marina);
    keys_of(marina);
    Context c{marina.ws, "tcc", false};
    const std::string fp = run(c, "chave cria", {}, {{"sem-senha", "sim"}}).json.str("impressao");
    const Result exported = run(c, "projeto exporta", {});
    CHECK(exported.message.find("Cópia gravada e assinada") != std::string::npos);
    const std::string file = exported.json.str("arquivo");
    std::vector<Piece> items = unpack(file);
    EQUAL(items[0].name, std::string(copia::kManifest));
    EQUAL(items[1].name, std::string(copia::kSignature));
    CHECK(text::starts_with(items[1].content, "-----BEGIN SSH SIGNATURE-----"));
    const origem::Origin o = origem::read(marina.ws, "tcc");
    CHECK(origem::key_of(o, fp) && origem::key_of(o, fp)->name == "Marina Duarte");
    CHECK(o.events.back().detail.find("assinada, " + fp) != std::string::npos);
    // The key was recorded in a version before the copy was made: the history inside the copy has it.
    bool ok = false;
    CHECK(History(marina.ws.project_path("tcc"))
              .ask({"log", "--format=%s"}, &ok)
              .find("Chave de assinatura registrada") != std::string::npos);

    Space heitor;  // another person, another Studium, without a key
    heitor.ws.configure("author", "Heitor Lima");
    copia::Summary s = copia::verify(heitor.ws, file);
    CHECK(s.signature.state == copia::Summary::Signature::Good);
    CHECK(s.signature.trust == assinatura::Trust::New);
    Context h{heitor.ws, "", false};
    const Result imported = run(h, "projeto importa", {file});
    CHECK(imported.text.find("Assinatura: válida, de Marina Duarte") != std::string::npos);
    CHECK(origem::read(heitor.ws, "tcc").events.back().detail.find("assinada por Marina Duarte, " + fp) !=
          std::string::npos);
    // From then on the key is known here, under the name it signed as.
    CHECK(copia::verify(heitor.ws, file).signature.trust == assinatura::Trust::Known);
    EQUAL(assinatura::known(heitor.ws).size(), size_t{1});
    CHECK(assinatura::standing(heitor.ws, "Marina Duarte", "SHA256:outra").trust == assinatura::Trust::OtherKey);
    CHECK(assinatura::standing(heitor.ws, "Outra pessoa", fp).trust == assinatura::Trust::OtherName);
    // Heitor continues the work and exports without a key: the copy goes, unsigned, and says why.
    Context there{heitor.ws, "tcc", false};
    const Result again = run(there, "projeto exporta", {});
    CHECK(again.message.find("sem assinatura (nenhuma chave SSH encontrada)") != std::string::npos);
    // The copies received are listed with their signature, checked.
    const std::string received = copia::folder(heitor.ws) + "/" + files::name(file);
    files::write_atomic(received, files::read(file, 1u << 30));
    bool listed = false;
    for (const copia::Summary& r : copia::received(heitor.ws))
        if (files::name(r.file) == files::name(file))
            listed =
                r.signature.state == copia::Summary::Signature::Good && r.signature.trust == assinatura::Trust::Known;
    CHECK(listed);
}

TEST(copia_assinada_alterada_e_recusada) {
    if (no_ssh()) return;
    Space marina;
    project_with_history(marina);
    keys_of(marina);
    Context c{marina.ws, "tcc", false};
    run(c, "chave cria", {}, {{"sem-senha", "sim"}});
    const std::string file = run(c, "projeto exporta", {}).json.str("arquivo");
    const std::vector<Piece> original = unpack(file);
    const std::string bad = marina.path + "/alterada.studium";

    // A byte of the signature changed.
    std::vector<Piece> items = original;
    std::string& sig = find(items, std::string(copia::kSignature)).content;
    sig[sig.size() / 2] = sig[sig.size() / 2] == 'A' ? 'B' : 'A';
    pack(items, bad);
    CHECK(refused([&] { copia::verify(marina.ws, bad); }, "assinatura não confere"));

    // The manifest changed after it was signed, every SHA-256 still right.
    items = original;
    std::string& manifest = find(items, std::string(copia::kManifest)).content;
    const size_t at = manifest.find("\"exportada_por\": \"Marina Duarte\"");
    CHECK(at != std::string::npos);
    manifest.replace(at, 32, "\"exportada_por\": \"Outra Pessoa\"");
    pack(items, bad);
    CHECK(refused([&] { copia::verify(marina.ws, bad); }, "assinatura não confere"));

    // The signature taken out, while the manifest says the copy is signed.
    items = original;
    items.erase(items.begin() + 1);
    pack(items, bad);
    CHECK(refused([&] { copia::verify(marina.ws, bad); }, "a assinatura não veio"));

    // Signed again by a key that is not in the origin of the project.
    const std::string other = marina.path + "/outra";
    CHECK(process::capture({"ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "outra", "-f", other}).ok());
    const auto other_pub = assinatura::parse_public(files::read(other + ".pub"));
    items = original;
    std::string forged = find(items, std::string(copia::kManifest)).content;
    Json j = Json::parse(forged);
    Json signer = *j.find("assinatura");
    signer.set("chave", other_pub->line()).set("impressao", other_pub->fingerprint());
    j.set("assinatura", signer);
    forged = j.dump() + "\n";
    find(items, std::string(copia::kManifest)).content = forged;
    assinatura::Key stranger{other, *other_pub};
    find(items, std::string(copia::kSignature)).content = assinatura::sign(stranger, forged);
    pack(items, bad);
    CHECK(refused([&] { copia::verify(marina.ws, bad); }, "não está registrada na origem"));

    // A signature in a copy whose manifest names no one.
    items = original;
    j = Json::parse(find(items, std::string(copia::kManifest)).content);
    Json plain = Json::object();
    for (const auto& [k, v] : j.members())
        if (k != "assinatura") plain.set(k, v);
    find(items, std::string(copia::kManifest)).content = plain.dump() + "\n";
    pack(items, bad);
    CHECK(refused([&] { copia::verify(marina.ws, bad); }, "assinatura sem quem assine"));

    // The copy as it was is still whole.
    CHECK(copia::verify(marina.ws, file).signature.state == copia::Summary::Signature::Good);
}

TEST(copia_assinada_sem_ssh_keygen) {
    if (no_ssh()) return;
    Space marina;
    project_with_history(marina);
    keys_of(marina);
    Context c{marina.ws, "tcc", false};
    run(c, "chave cria", {}, {{"sem-senha", "sim"}});
    const std::string file = run(c, "projeto exporta", {}).json.str("arquivo");
    // A PATH with Git and gzip, and without OpenSSH.
    const std::string bin = marina.path + "/bin";
    files::make_directories(bin);
    for (const char* tool : {"git", "gzip"})
        CHECK(::symlink(process::which(tool).c_str(), (bin + "/" + tool).c_str()) == 0);
    const std::string path = std::getenv("PATH");
    ::setenv("PATH", bin.c_str(), 1);
    const copia::Summary s = copia::verify(marina.ws, file);
    const Result exported = run(c, "projeto exporta", {});
    ::setenv("PATH", path.c_str(), 1);
    CHECK(s.signature.state == copia::Summary::Signature::Unchecked);  // opened, and said it was not checked
    CHECK(exported.message.find("sem assinatura (sem o ssh-keygen") != std::string::npos);
    // An OpenSSH older than 8.0 (RHEL 7, Ubuntu 18.04) has ssh-keygen and no -Y: the copy goes unsigned, the one
    // received opens unchecked, and both say why, instead of a failed export.
    const std::string old = bin + "/ssh-keygen";
    files::write_atomic(old,
                        "#!/bin/sh\ncase \" $* \" in *\" -Y\"*) echo \"ssh-keygen: invalid option -- 'Y'\" >&2; "
                        "exit 1;; esac\nexec " +
                            process::which("ssh-keygen") + " \"$@\"\n",
                        0700);
    ::setenv("PATH", bin.c_str(), 1);
    const bool signs = assinatura::available();
    const std::string why = assinatura::missing();
    const copia::Summary older = copia::verify(marina.ws, file);
    const Result unsigned_copy = run(c, "projeto exporta", {});
    ::setenv("PATH", path.c_str(), 1);
    CHECK(!signs);
    EQUAL(why, std::string("OpenSSH anterior ao 8.0"));
    CHECK(older.signature.state == copia::Summary::Signature::Unchecked);
    CHECK(older.signature.why.find("OpenSSH anterior ao 8.0") != std::string::npos);
    CHECK(unsigned_copy.message.find("sem assinatura (OpenSSH anterior ao 8.0") != std::string::npos);
    CHECK(assinatura::available());  // the real one, back on the PATH
}

TEST(chave_com_senha_sem_terminal) {
    if (no_ssh()) return;
    Space marina;
    project_with_history(marina);
    keys_of(marina);
    files::make_directories(marina.path + "/ssh", 0700);
    CHECK(process::capture({"ssh-keygen", "-q", "-t", "ed25519", "-N", "uma senha longa", "-C", "marina", "-f",
                            marina.path + "/ssh/id_ed25519"})
              .ok());
    auto k = assinatura::chosen(marina.ws);
    CHECK(k.has_value());
    assinatura::probe(*k);
    CHECK(k->passphrase && !k->agent);
    EQUAL(assinatura::state(*k), std::string("pede a senha ao assinar"));
    // No terminal here (a test, a script): Studium never asks for the passphrase itself, and says what to do.
    Context c{marina.ws, "tcc", false};
    CHECK(refused([&] { run(c, "projeto exporta", {}); }, "pede senha, e aqui não há terminal"));
    for (const files::Entry& e : files::list(copia::folder(marina.ws))) CHECK(e.name.front() == '.' && false);
}

// The general configuration on the start screen, and the keys known here.
TEST(configuracao_geral_e_chaves_conhecidas) {
    Space space;
    space.simple("tcc", "TCC — CAN FD");
    Screen s(space.ws, 100, 30);
    CHECK(!s.shows("nenhuma chave"));  // routine configuration belongs in STU020
    CHECK(s.shows("c=Configuração"));
    s.press({"c"});
    EQUAL(s.code(), 20);
    CHECK(s.shows("CONFIGURAÇÃO GERAL"));
    CHECK(s.shows("IDENTIDADE"));
    CHECK(s.shows("ASSINATURA"));
    CHECK(s.shows("automática: nenhuma encontrada"));
    // An answer that is not one is said beside the field, and nothing is written.
    s.press({"tab"}).type("marina").press({"ctrl+s"});
    EQUAL(s.code(), 20);
    CHECK(s.shows("E-mail: escreva um endereço completo"));
    CHECK(space.ws.setting("email").empty());
    s.press({"backspace", "backspace", "backspace", "backspace", "backspace", "backspace"}).type("marina@ufsc.br");
    s.press({"ctrl+s"});
    EQUAL(s.code(), 0);
    EQUAL(space.ws.setting("email"), std::string("marina@ufsc.br"));
    // The actions: Enter opens what changes what is not a setting.
    s.press({"c", "tab", "tab", "tab", "tab", "tab", "tab", "tab"});  // past the identity, with the department
    CHECK(s.shows("Enter lista"));
    s.press({"enter"});
    EQUAL(s.code(), 26);
    CHECK(s.shows("CHAVES CONHECIDAS"));
    CHECK(s.shows("Nenhuma chave conhecida"));
    if (!assinatura::available()) return;
    keys_of(space);
    Context c{space.ws, "", false};
    const std::string fp = run(c, "chave cria", {}, {{"sem-senha", "sim"}}).json.str("impressao");
    s.app.refresh();
    s.app.frame();
    CHECK(s.shows(fp));
    CHECK(s.shows("a sua"));
    // Forgetting asks first, on the command line.
    s.press({"d"});
    CHECK(s.shows("chave esquece " + fp + " --confirmar"));
    s.press({"enter"});
    CHECK(assinatura::known(space.ws).empty());
    // With a key, the copy screen says which one signs.
    Screen p(space.ws, 100, 30, "tcc/copia");
    CHECK(p.shows("Assinatura"));
    CHECK(p.shows("id_ed25519_studium"));
    CHECK(p.shows("sem senha"));
}

// A key chosen by its path, outside the folder where keys are looked for, is described as it is; only a key that
// left its place is said to be gone.
TEST(chave_escolhida_fora_da_pasta) {
    if (no_ssh()) return;
    Space space;
    space.simple("tcc", "TCC — CAN FD");
    keys_of(space);
    Context c{space.ws, "", false};
    run(c, "chave cria", {}, {{"sem-senha", "sim"}});
    const std::string key = space.path + "/ssh/id_ed25519_studium";
    run(c, "chave usa", {key});
    ::setenv("STUDIUM_SSH", (space.path + "/outra").c_str(), 1);
    {
        Screen s(space.ws, 100, 30, "=020");
        EQUAL(s.code(), 20);
        CHECK(s.shows("sem senha"));
        CHECK(!s.shows("não está mais lá"));
    }
    CHECK(files::remove_file(key + ".pub"));
    Screen s(space.ws, 100, 30, "=020");
    CHECK(s.shows("não está mais lá"));
}
