// Tutela (0.15.0): backups, encrypted or not, their checks and their retention.
#include <poll.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <fstream>
#include <map>
#include <thread>

#include "app/diagnostico.hpp"
#include "app/operacoes.hpp"
#include "app/watcher.hpp"
#include "base/files.hpp"
#include "base/log.hpp"
#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "check.hpp"
#include "core/backup.hpp"
#include "core/bibliotheca.hpp"
#include "core/history.hpp"
#include "core/integridade.hpp"
#include "core/investigatio.hpp"
#include "core/isolamento.hpp"
#include "core/praesentatio.hpp"
#include "fixture.hpp"

using namespace studium;
using fixture::Space;

namespace {

// A folder of its own, outside the workspace, that changes nothing else (fixture::Temporary also moves HOME).
struct Scratch {
    std::string path;
    Scratch() {
        char name[] = "/tmp/studium-fora-XXXXXX";
        path = ::mkdtemp(name);
    }
    ~Scratch() { files::remove_tree(path); }
};

std::string bytes_of(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

Result command(Space& s, std::string_view name, std::vector<std::string> words = {},
               std::map<std::string, std::string, std::less<>> options = {}) {
    Context c{s.ws, "tcc", false};
    for (const Command& cmd : commands())
        if (cmd.name == name) return cmd.run(c, Arguments{std::move(words), std::move(options)});
    throw Error("Comando ausente: " + std::string(name));
}

std::string refusal(const std::function<void()>& f) {
    try {
        f();
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}

// The SHA-256 of every file under a folder, by path, the way the backup sees them.
void tree(const std::string& root, const std::string& relative, std::map<std::string, std::string>& out) {
    for (const files::Entry& e : files::list(relative.empty() ? root : root + "/" + relative)) {
        const std::string path = relative.empty() ? e.name : relative + "/" + e.name;
        if (e.directory && !e.link)
            tree(root, path, out);
        else if (e.regular)
            out[path] = sha256(bytes_of(root + "/" + path));
    }
}

std::vector<std::string> names_in(const std::string& folder) {
    std::vector<std::string> out;
    for (const files::Entry& e : files::list(folder)) out.push_back(e.name);
    return out;
}

// What the archive holds, by name, read with the system's tar.
std::string archive_listing(const std::string& file) {
    return process::capture({"tar", "-tzf", file}, {{"LC_ALL", "C.UTF-8"}}).out;
}

// The SHA-256 of every file of the workspace, hidden ones included: what "reads only" is checked against.
std::map<std::string, std::string> everything(const Space& s) {
    std::map<std::string, std::string> out;
    tree(s.ws.root(), "", out);
    return out;
}

// A run planted as the Investigatio leaves it: its folder, its state and, when in course, the reservation.
void plant_run(const std::string& experiment, const std::string& token, Json state, bool reserved) {
    files::make_directories(experiment + "/execucoes/" + token);
    files::write_new(experiment + "/execucoes/" + token + "/estado.json", state.dump() + "\n");
    if (state.str("estado") != "executando")
        files::write_new(experiment + "/execucoes/" + token + "/execucao.log", "saída da execução\n");
    if (reserved) files::write_atomic(experiment + "/.execucao", token + "\n");
}

// The field of /proc/<pid>/stat the Investigatio keeps, to tell a living run from a reused process number.
std::string start_of(pid_t pid) {
    const std::string raw = bytes_of("/proc/" + std::to_string(pid) + "/stat");
    const auto fields = text::split(text::trim(raw.substr(raw.rfind(')') + 1)), ' ');
    return fields.size() > 19 ? fields[19] : std::string();
}

pid_t gone_process() {
    const pid_t child = ::fork();
    if (child == 0) ::_exit(0);
    ::waitpid(child, nullptr, 0);
    return child;
}

// An operation of two files cut after the first rename: a journal in "aplicando", as after a crash.
std::string interrupted_operation(Space& s) {
    const std::string root = s.ws.project_path("tcc");
    const std::string one = root + "/Notae/um.org", two = root + "/Notae/dois.org";
    {
        // The renames of a commit: the journal "preparando", the journal "aplicando", then um and dois.
        Transaction tx("Teste: dois arquivos", "tcc");
        tx.write(one, "um\n", files::load_for_change(one));
        tx.write(two, "dois\n", files::load_for_change(two));
        files::faults::arm(files::faults::Call::rename, EIO, 3);
        THROWS(tx.commit());
        files::faults::disarm();
    }
    const auto pending = transactions::interrupted(s.ws.root());
    EQUAL(pending.size(), size_t{1});
    return pending.empty() ? std::string() : pending.front().id;
}

}  // namespace

// TUT-008: the whole workspace, its versions and the sources out of the history, in one file outside it; the
// diary only when asked; no private key, link or editor leftover. Restored in a new folder, every file is the
// same, byte for byte, and the history is whole.
TEST(tut_008_backup_completo_e_restaurado) {
    Space s;
    s.complete();
    const std::string project = s.ws.project_path("tcc");
    files::make_directories(s.ws.root() + "/Diarium/2027");
    files::write_new(s.ws.root() + "/Diarium/2027/2027-03-22.org", "#+TITLE: Diário\nTexto pessoal.\n");
    files::write_new(project + "/Bibliotheca/fonte-grande.pdf", std::string(300000, 'p'));
    files::write_new(
        project + "/Notae/esquecida_id_ed25519",
        "-----BEGIN OPENSSH PRIVATE KEY-----\nSENTINELA-NAO-DEVE-SAIR\n-----END OPENSSH PRIVATE KEY-----\n");
    files::write_new(project + "/Notae/texto.org~", "cópia do editor\n");
    // An identity of the age, as age-keygen writes it: two comments, then the key (made up, of the right form).
    files::write_new(project + "/Notae/chave-age.txt",
                     "# created: 2027-03-22T13:42:00-03:00\n# public key: age1qq\nAGE-"
                     "SECRET-KEY-1" +
                         std::string(58, 'Q') + "\n");
    CHECK(::symlink("/etc/passwd", (project + "/Notae/atalho").c_str()) == 0);
    Scratch out;
    const std::string dest = out.path + "/backups";
    files::make_directories(dest);

    const backup::Made m = backup::create(s.ws, dest, {}, {});
    CHECK(files::is_file(m.file) && files::is_file(m.file + ".sha256"));
    EQUAL(sha256(bytes_of(m.file)), m.sha256);
    struct ::stat st {};
    CHECK(::stat(m.file.c_str(), &st) == 0 && (st.st_mode & 077) == 0);
    std::map<std::string, std::string> why;
    for (const backup::Left& l : m.left) why[l.path] = l.why;
    CHECK(why.count("Diarium") && why.count("Proiecta/tcc/Notae/esquecida_id_ed25519") &&
          why.count("Proiecta/tcc/Notae/atalho") && why.count("Proiecta/tcc/Notae/texto.org~"));
    CHECK(why.count("Proiecta/tcc/Notae/chave-age.txt"));
    const std::string listing = archive_listing(m.file);
    CHECK(listing.find("esquecida_id_ed25519") == std::string::npos);
    CHECK(process::capture({"sh", "-c", "gzip -dc \"$0\" | grep -c SENTINELA-NAO-DEVE-SAIR", m.file}).out == "0\n");

    const backup::Checked k = backup::verify(m.file);
    CHECK(k.sidecar && k.manifest.items.size() == m.files);
    const std::string target = out.path + "/restaurado";
    const backup::Restored r = backup::restore(m.file, target);
    EQUAL(r.files, m.files);
    std::map<std::string, std::string> before, after;
    tree(s.ws.root(), "", before);
    tree(target, "", after);
    for (const auto& [path, sha] : before) {
        if (why.count(path) || path.rfind("Diarium", 0) == 0 || path.rfind(".studium/escrita.lock", 0) == 0) continue;
        if (path == ".studium/backups.json") continue;  // written after the backup, and never part of one
        if (after.count(path) == 0 || after[path] != sha) check::fail(path.c_str(), 0, "não voltou igual");
    }
    CHECK(before.count(".studium/backups.json") == 1 && after.count(".studium/backups.json") == 0);
    CHECK(after.count("Proiecta/tcc/Bibliotheca/fonte-grande.pdf") == 1);
    CHECK(process::git({"git", "-C", target + "/Proiecta/tcc", "fsck", "--no-progress"}).ok());
    EQUAL(History(target + "/Proiecta/tcc").count(), History(project).count());
    EQUAL(Workspace(target).projects().size(), s.ws.projects().size());
    // A restoration never writes over a folder that exists.
    CHECK(refusal([&] { backup::restore(m.file, target); }).find("já existe") != std::string::npos);
    // The diary goes when asked.
    const backup::Made with_diary = backup::create(s.ws, dest, {true, false, false}, {});
    CHECK(archive_listing(with_diary.file).find("espaco/Diarium/2027/2027-03-22.org") != std::string::npos);
}

// TUT-008, TUT-010: a destination inside the workspace, a workspace with an interrupted operation and a damaged
// file are refused; a refused or failed backup leaves nothing in the destination, and a refused restoration no
// folder.
// UI-CMD-011: a long command says where it is by counts it has, never by an estimate, and a backup stopped by
// its report in the middle leaves nothing in the destination.
TEST(ui_cmd_011_andamento_contado_e_cancelamento) {
    const ProgressReport counted{"gravação dos arquivos", 412, 1030};
    EQUAL(counted.percent(), 40);
    EQUAL(counted.text(), std::string("gravação dos arquivos, 412 de 1.030 (40 %)"));
    const ProgressReport named{"conversão pelo Pandoc"};
    CHECK(named.percent() == -1 && named.text() == "conversão pelo Pandoc");
    // The course is the command's own (Course): one that can be stopped runs where STU010 can stop it.
    int slow = 0;
    for (const Command& c : commands()) {
        if (c.course.cancellable && !c.course.background)
            check::fail(std::string(c.name).c_str(), 0, "cancelável sem segundo plano");
        slow += c.course.background ? 1 : 0;
    }
    CHECK(slow > 20);
    const auto find = [](std::string_view name) {
        for (const Command& c : commands())
            if (c.name == name) return &c;
        return static_cast<const Command*>(nullptr);
    };
    Arguments plain, preview;
    preview.options["prever"] = "";
    CHECK(find("backup cria")->course.background(plain) && !find("backup cria")->course.background(preview));
    CHECK(find("backup cria")->course.cancellable && !find("referencia importa-doi")->course.cancellable);
    CHECK(find("referencia importa")->course.summary && !find("referencia lista")->course.summary);
    Space s;
    s.simple();
    Scratch out;
    const std::string dest = out.path + "/backups";
    files::make_directories(dest);
    std::vector<std::pair<std::string, long>> heard;
    long total = 0;
    const backup::Made m = backup::create(s.ws, dest, {}, {}, [&](std::string_view step, long done, long all) {
        heard.emplace_back(std::string(step), done);
        total = all;
    });
    CHECK(!heard.empty() && total == static_cast<long>(m.files));
    CHECK(heard.back().first == "gravação dos arquivos" && heard.back().second == total);
    for (size_t i = 1; i < heard.size(); ++i)
        if (heard[i].first == heard[i - 1].first) CHECK(heard[i].second >= heard[i - 1].second);
    long checked = 0;
    backup::verify(m.file, {}, [&](std::string_view, long done, long all) {
        checked = done;
        CHECK(all == total);
    });
    EQUAL(checked, total);
    // Asked to stop at the tenth file written: nothing is left in the destination.
    const auto before = files::list(dest).size();
    CHECK(refusal([&] {
              backup::create(s.ws, dest, {}, {}, [](std::string_view step, long done, long) {
                  if (step == "gravação dos arquivos" && done == 10) throw Error("Backup cancelado.");
              });
          }).find("cancelado") != std::string::npos);
    EQUAL(files::list(dest).size(), before);
    // Context::step costs nothing without a listener, and reaches one when there is.
    Context c{s.ws, "tcc", false};
    c.step("sem ninguém", 1, 2);
    std::string got;
    c.progress = [&](const ProgressReport& p) { got = p.text(); };
    c.step("registros", 3, 4);
    EQUAL(got, std::string("registros, 3 de 4 (75 %)"));
    // The rebuild of the index says which index and how many of how many.
    std::vector<ProgressReport> indexing;
    c.progress = [&](const ProgressReport& p) { indexing.push_back(p); };
    for (const Command& k : commands())
        if (k.name == "indice reconstroi") (void)k.run(c, Arguments{{}, {{"todos", ""}, {"diario", ""}}});
    CHECK(!indexing.empty() && indexing.front().step == "índice de tcc" && indexing.front().total >= 2);
    CHECK(std::any_of(indexing.begin(), indexing.end(),
                      [](const ProgressReport& p) { return p.step == "índice do Diarium"; }));
}

TEST(tut_010_backup_recusado_sem_rastro) {
    Space s;
    s.simple();
    Scratch out;
    CHECK(refusal([&] { backup::create(s.ws, s.ws.root() + "/Proiecta", {}, {}); }).find("dentro do espaço") !=
          std::string::npos);
    CHECK(refusal([&] { backup::create(s.ws, out.path + "/nao-existe", {}, {}); }).find("não existe") !=
          std::string::npos);
    // An interrupted operation: the backup would keep a state half done.
    files::make_directories(transactions::folder(s.ws.root()));
    files::write_new(transactions::folder(s.ws.root()) + "/20270322-134200-1-1.json",
                     "{\"formato\": 1, \"id\": \"20270322-134200-1-1\", \"operacao\": \"Teste\", \"escopo\": \"tcc\", "
                     "\"estado\": \"preparando\", \"inicio\": \"2027-03-22T13:42:00\", \"alvos\": []}\n");
    CHECK(refusal([&] { backup::create(s.ws, out.path, {}, {}); }).find("operação interrompida") != std::string::npos);
    transactions::resolve(s.ws.root(), "20270322-134200-1-1");
    EQUAL(names_in(out.path).size(), size_t{0});

    const backup::Made m = backup::create(s.ws, out.path, {}, {});
    // One byte changed in the middle: the file is refused, by its SHA-256 and by its content.
    std::string bytes = bytes_of(m.file);
    bytes[bytes.size() / 2] = static_cast<char>(bytes[bytes.size() / 2] ^ 0x20);
    { std::ofstream(m.file, std::ios::binary | std::ios::trunc) << bytes; }
    CHECK(!refusal([&] { backup::verify(m.file); }).empty());
    CHECK(!refusal([&] { backup::restore(m.file, out.path + "/r"); }).empty());
    CHECK(!files::exists(out.path + "/r"));
    for (const std::string& name : names_in(out.path)) CHECK(name.find(".parcial") == std::string::npos);
    for (const std::string& name : names_in(out.path)) CHECK(name.rfind(".studium-tmp-", 0) != 0);
}

// TUT-009: encrypted by age for a key: opened only with it; a wrong key, no key and a changed file are refused;
// without age, nothing unencrypted is written in its place; a passphrase without a terminal writes nothing.
TEST(tut_009_backup_cifrado_com_age) {
    if (process::which("age").empty() || process::which("age-keygen").empty()) return;
    Space s;
    s.simple();
    Scratch keys, out;
    const std::string identity = keys.path + "/chave.txt", other = keys.path + "/outra.txt";
    CHECK(process::capture({"age-keygen", "-o", identity}).ok());
    CHECK(process::capture({"age-keygen", "-o", other}).ok());
    std::string recipient;
    for (const std::string& line : text::lines(bytes_of(identity)))
        if (line.rfind("# public key: ", 0) == 0) recipient = line.substr(14);
    CHECK(recipient.rfind("age1", 0) == 0);
    backup::Protection p;
    p.kind = backup::Protection::Kind::recipients;
    p.recipients = {recipient};
    const backup::Made m = backup::create(s.ws, out.path, {}, p);
    CHECK(m.encrypted && text::ends_with(m.file, ".tar.gz.age"));
    CHECK(bytes_of(m.file).rfind("age-encryption.org/v1", 0) == 0);
    EQUAL(backup::verify(m.file, identity).manifest.items.size(), m.files);
    CHECK(refusal([&] { backup::verify(m.file); }).find("--identidade") != std::string::npos);
    CHECK(!refusal([&] { backup::verify(m.file, other); }).empty());
    const std::string target = out.path + "/restaurado";
    EQUAL(backup::restore(m.file, target, identity).files, m.files);
    std::string bytes = bytes_of(m.file);
    bytes[bytes.size() - 10] = static_cast<char>(bytes[bytes.size() - 10] ^ 1);
    { std::ofstream(m.file, std::ios::binary | std::ios::trunc) << bytes; }
    CHECK(!refusal([&] { backup::verify(m.file, identity); }).empty());

    // Without age on the PATH: refused, and no unencrypted file appears instead.
    Scratch empty;
    const std::string bin = empty.path + "/bin";
    files::make_directories(bin);
    for (const char* tool : {"gzip", "git"})
        CHECK(::symlink(process::which(tool).c_str(), (bin + "/" + tool).c_str()) == 0);
    const std::string path = std::getenv("PATH");
    ::setenv("PATH", bin.c_str(), 1);
    const std::string without = refusal([&] { backup::create(s.ws, empty.path, {}, p); });
    ::setenv("PATH", path.c_str(), 1);
    CHECK(without.find("age não foi encontrado") != std::string::npos);
    EQUAL(names_in(empty.path).size(), size_t{1});  // only bin
    // A passphrase is asked by age in the terminal; without one (a test, a script) nothing is written.
    backup::Protection secret;
    secret.kind = backup::Protection::Kind::passphrase;
    Scratch none;
    CHECK(refusal([&] { backup::create(s.ws, none.path, {}, secret); }).find("não há terminal") != std::string::npos);
    EQUAL(names_in(none.path).size(), size_t{0});
}

// TUT-010: retention keeps the newest intact backups, never a damaged one, never the last intact one, and only
// with --confirmar; files that are not backups of Studium in the folder are never touched.
TEST(tut_010_poda_dos_backups) {
    Space s;
    s.simple();
    Scratch out;
    std::vector<std::string> made;
    for (int i = 0; i < 3; ++i) made.push_back(backup::create(s.ws, out.path, {}, {}).file);
    files::write_new(out.path + "/notas-minhas.txt", "não é backup\n");
    // The oldest is damaged after being written.
    const auto all = backup::list(out.path);
    EQUAL(all.size(), size_t{3});
    const std::string oldest = all.back().file;
    { std::ofstream(oldest, std::ios::binary | std::ios::app) << "x"; }
    backup::Pruned p = backup::prune(out.path, 1, false);
    CHECK(p.kept.size() == 1 && p.removed.size() == 1 && p.damaged.size() == 1);
    EQUAL(backup::list(out.path).size(), size_t{3});  // without --confirmar nothing goes
    p = backup::prune(out.path, 1, true);
    const auto left = backup::list(out.path);
    EQUAL(left.size(), size_t{2});
    CHECK(files::is_file(oldest) && files::is_file(out.path + "/notas-minhas.txt"));
    CHECK(files::is_file(p.kept.front()) && !files::exists(p.removed.front()) &&
          !files::exists(p.removed.front() + ".sha256"));
    CHECK(refusal([&] { backup::prune(out.path, 0, true); }).find("ao menos um") != std::string::npos);
}

namespace {

// An experiment whose script tries what isolation must stop: read a file of the home, reach the network, write
// over its own input. It says what happened in resultados.json, and leaves the usual statistics.
void probe_experiment(Space& s) {
    s.simple();
    command(s, "investigatio objetivo novo", {"Conferir o isolamento"});
    command(s, "investigatio hipotese nova", {"O código não sai da pasta"}, {{"objetivo", "O01"}});
    command(s, "investigatio experimento novo", {"Sondagem"}, {{"hipotese", "H01"}});
    files::write_new(files::home() + "/segredo.txt", "SENTINELA-DA-CASA\n");
    const std::string folder = s.ws.project_path("tcc") + "/Investigatio/experimentos/exp01";
    files::write_new(folder + "/entrada.csv", "valor\n1\n2\n");
    files::write_atomic(folder + "/experimento.py",
                        "import json, socket\n"
                        "seen = {}\n"
                        "try:\n    seen['casa'] = open('" +
                            files::home() +
                            "/segredo.txt').read().strip()\n"
                            "except OSError as e:\n    seen['casa'] = 'negado'\n"
                            "try:\n    socket.create_connection(('1.1.1.1', 53), timeout=2); seen['rede'] = 'aberta'\n"
                            "except OSError:\n    seen['rede'] = 'negada'\n"
                            "try:\n    open('entrada.csv', 'a').write('3\\n'); seen['entrada'] = 'alterada'\n"
                            "except OSError:\n    seen['entrada'] = 'protegida'\n"
                            "json.dump({'metricas': [{'metrica': 'valor', 'media': 1.5}], 'sondagem': seen},"
                            " open('resultados.json', 'w'))\n"
                            "open('estatisticas.csv', 'w').write('metrica,media\\nvalor,1.5\\n')\n");
}

Json probe_result(Space& s) {
    const std::string folder = s.ws.project_path("tcc") + "/Investigatio/experimentos/exp01";
    return *Json::parse(bytes_of(folder + "/resultados.json")).find("sondagem");
}

}  // namespace

// TUT-002: isolated, the code cannot read the home, reach the network or change its input; where Bubblewrap cannot
// isolate, the isolated run is refused and nothing runs, and the local profile is a choice said each time.
TEST(tut_002_execucao_isolada) {
    if (process::which("python3").empty()) return;
    Space s;
    probe_experiment(s);
    if (!isolamento::missing().empty()) {
        const std::string why =
            refusal([&] { command(s, "investigatio experimento roda", {"EXP01"}, {{"aguardar", "sim"}}); });
        CHECK(why.find("isolada não é possível") != std::string::npos && why.find("--local") != std::string::npos);
        EQUAL(investigatio::get(s.ws, "tcc", "EXP01").status, std::string("planejado"));
        return;
    }
    const Result r = command(s, "investigatio experimento roda", {"EXP01"}, {{"aguardar", "sim"}});
    EQUAL(r.status, 0);
    const Json seen = probe_result(s);
    EQUAL(seen.str("casa"), std::string("negado"));
    EQUAL(seen.str("rede"), std::string("negada"));
    EQUAL(seen.str("entrada"), std::string("protegida"));
    CHECK(bytes_of(s.ws.project_path("tcc") + "/" + investigatio::get(s.ws, "tcc", "EXP01").path)
              .find("Perfil: isolado") != std::string::npos);
    // The local profile sees what the person sees: said in the protocol, and only when asked.
    command(s, "investigatio experimento roda", {"EXP01"}, {{"aguardar", "sim"}, {"local", "sim"}});
    EQUAL(probe_result(s).str("casa"), std::string("SENTINELA-DA-CASA"));
    CHECK(bytes_of(s.ws.project_path("tcc") + "/" + investigatio::get(s.ws, "tcc", "EXP01").path)
              .find("Perfil: local, sem isolamento") != std::string::npos);
}

// Empty path components are needed to resolve ".." without mounting an entire export directory.
TEST(tut_002_diretorio_de_referencia_sem_conteudo) {
    const auto why = isolamento::missing();
    if (!why.empty()) {
        std::printf("        Bubblewrap real não verificado: %s\n", why.c_str());
        if (const char* required = std::getenv("STUDIUM_REQUIRE_BWRAP"); required && std::string_view(required) == "1")
            CHECK(why.empty());
        return;
    }
    Scratch s;
    const auto work = s.path + "/trabalho";
    const auto exports = s.path + "/Scriptorium/Exportacoes";
    const auto figure = s.path + "/Scriptorium/figuras/curva.svg";
    files::make_directories(work);
    files::make_directories(exports);
    files::make_directories(files::parent(figure));
    files::write_new(exports + "/reservado.org", "Privado");
    files::write_new(figure, "Figura");
    isolamento::Job job;
    job.work = work;
    job.empty_dirs.push_back(exports);
    job.read_only.push_back(figure);
    job.argv = {"/bin/sh", "-ec",
                "test -d \"$1\"; test ! -e \"$1/reservado.org\"; "
                "test -f \"$1/../figuras/curva.svg\"; "
                "test \"$(cat \"$1/../figuras/curva.svg\")\" = Figura; "
                "! (printf inválido > \"$1/../figuras/curva.svg\")",
                "prova", exports};
    const auto result = isolamento::run(job);
    if (!result.ok()) check::fail(__FILE__, __LINE__, result.err);
    EQUAL(files::read(figure), std::string("Figura"));
    EQUAL(files::read(exports + "/reservado.org"), std::string("Privado"));
}

// TUT-003: a run past its outputs' limit is failed and publishes nothing: the last good result stays.
// TUT-004: a reservation whose process is gone is an orphan, never "em execução", and is settled.
TEST(tut_003_004_limites_e_execucoes_orfas) {
    if (process::which("python3").empty()) return;
    Space s;
    probe_experiment(s);
    const std::string folder = s.ws.project_path("tcc") + "/Investigatio/experimentos/exp01";
    command(s, "investigatio experimento roda", {"EXP01"}, fixture::run_options());
    const std::string good = bytes_of(folder + "/estatisticas.csv");
    // A script that leaves a link in its folder: refused, nothing published.
    files::write_atomic(folder + "/experimento.py",
                        "import os\nopen('estatisticas.csv', 'w').write('metrica,media\\nvalor,9\\n')\n"
                        "os.symlink('/etc/passwd', 'atalho')\n");
    const Result failed = command(s, "investigatio experimento roda", {"EXP01"}, fixture::run_options());
    CHECK(failed.status != 0);
    EQUAL(investigatio::get(s.ws, "tcc", "EXP01").status, std::string("falhou"));
    EQUAL(bytes_of(folder + "/estatisticas.csv"), good);
    // An orphan: a reservation and a record of a process that is gone.
    const pid_t child = ::fork();
    if (child == 0) ::_exit(0);
    ::waitpid(child, nullptr, 0);
    files::make_directories(folder + "/execucoes/run99");
    files::write_new(folder + "/execucoes/run99/estado.json",
                     "{\"execucao\": \"run99\", \"estado\": \"executando\", \"processo\": " + std::to_string(child) +
                         ", \"inicio_processo\": \"1\"}\n");
    files::write_new(folder + "/.execucao", "run99\n");
    const Result settled = command(s, "investigatio experimento cancela", {"EXP01"}, {{"confirmar", "sim"}});
    CHECK(settled.message.find("interrompida") != std::string::npos);
    CHECK(!files::exists(folder + "/.execucao"));
    EQUAL(Json::parse(bytes_of(folder + "/execucoes/run99/estado.json")).str("estado"), std::string("interrompido"));
    CHECK(refusal([&] {
              command(s, "investigatio experimento cancela", {"EXP01"}, {{"confirmar", "sim"}});
          }).find("Nenhuma execução") != std::string::npos);
}

// TUT-014: a failed command leaves a line with its code and module, never what the person wrote; the record turns
// over before it grows without end, never follows a link, and a record that cannot be written changes nothing.
TEST(tut_014_registro_sem_conteudo) {
    Space s;
    s.simple();
    const std::string sentinel = "SENTINELA-PRIVADA-7731";
    const auto shell = [&](std::vector<std::string> words) {
        std::vector<std::string> argv = {STUDIUM_BINARY, "--root", s.ws.root(), "-p", "tcc"};
        argv.insert(argv.end(), words.begin(), words.end());
        return process::capture(argv);
    };
    CHECK(shell({"notae", "nova", sentinel, "--id", "segredo", "--texto", sentinel}).ok());
    const process::Output again = shell({"notae", "nova", sentinel, "--id", "segredo"});
    CHECK(!again.ok() && again.err.find("segredo") != std::string::npos);
    const std::string record = s.ws.root() + "/.studium/registro.log";
    const std::string logged = bytes_of(record);
    CHECK(logged.find("erro comando.falhou modulo=notae operacao=notae_nova") != std::string::npos);
    CHECK(logged.find(sentinel) == std::string::npos && logged.find("segredo") == std::string::npos);
    struct ::stat st {};
    CHECK(::stat(record.c_str(), &st) == 0 && (st.st_mode & 077) == 0);
    // Turned over at 256 kB: the previous one stays as .1, and the current one starts again.
    log::start(s.ws.root());
    for (int i = 0; i < 4000; ++i)
        log::write(log::Level::info, "teste.volume", "teste", "linha", 0, "n=" + std::to_string(i));
    CHECK(files::is_file(record + ".1"));
    CHECK(::stat(record.c_str(), &st) == 0 && st.st_size < 300 * 1024);
    // A link in its place is not followed, and nothing breaks.
    files::remove_file(record);
    Scratch other;
    files::write_new(other.path + "/alvo.txt", "intacto\n");
    CHECK(::symlink((other.path + "/alvo.txt").c_str(), record.c_str()) == 0);
    log::write(log::Level::error, "teste.vinculo", "teste");
    EQUAL(bytes_of(other.path + "/alvo.txt"), std::string("intacto\n"));
    log::start("");
}

// TUT-020: what goes out of a project is written as text in its format: markup in a title or a hypothesis stays
// text in HTML, a link with a scheme other than the web's is not a link, and a LaTeX command stays text in LaTeX.
TEST(tut_020_publicacao_nao_executa_conteudo) {
    Space s;
    s.simple();
    command(s, "investigatio objetivo novo", {"Medir"});
    command(s, "investigatio hipotese nova",
            {"<script>alert(1)</script> [[javascript:alert(2)][clique]] \\write18{rm -rf x} <img src=x onerror=y>"},
            {{"objetivo", "O01"}});
    command(s, "investigatio hipotese estado", {"H01", "corroborada"});
    command(s, "praesentatio novo", {"<b>Relatório</b>"}, {{"data", "05/04/2027"}});
    const std::string slug = praesentatio::list(s.ws.project_path("tcc")).front().slug;
    command(s, "praesentatio inclui", {slug, "H01"});
    command(s, "praesentatio promove", {slug});
    command(s, "praesentatio prepara", {slug}, {{"formato", "html"}});
    command(s, "praesentatio publica", {slug}, {{"formato", "html"}, {"confirmar", ""}});
    command(s, "praesentatio prepara", {slug}, {{"formato", "tex"}});
    command(s, "praesentatio publica", {slug}, {{"formato", "tex"}, {"confirmar", ""}});
    const std::string published = s.ws.project_path("tcc") + "/Praesentatio/publicados";
    std::string html, tex;
    for (const files::Entry& e : files::list(published))
        for (const files::Entry& f : files::list(published + "/" + e.name)) {
            if (files::extension(f.name) == ".html") html = bytes_of(published + "/" + e.name + "/" + f.name);
            if (files::extension(f.name) == ".tex") tex = bytes_of(published + "/" + e.name + "/" + f.name);
        }
    CHECK(!html.empty() && !tex.empty());
    CHECK(html.find("<script") == std::string::npos && html.find("&lt;script&gt;") != std::string::npos);
    CHECK(html.find("<img src=x") == std::string::npos && html.find("<b>") == std::string::npos);
    CHECK(html.find("href=\"javascript:") == std::string::npos);
    CHECK(tex.find("\\write18") == std::string::npos && tex.find("\\textbackslash{}write18") != std::string::npos);
}

// TUT-021: the inspection of what goes out finds a planted key, a token and a personal path, says where, and
// never repeats the value.
TEST(tut_021_inspecao_de_segredos) {
    Scratch repo;
    CHECK(process::git({"git", "-C", repo.path, "init", "-q"}).ok());
    const std::string token = "ghp_" + std::string(36, 'Z');
    files::write_new(repo.path + "/config.ini", "token = " + token + "\n");
    files::write_new(repo.path + "/notas.txt", "arquivo em /home/fulana/pesquisa.txt\n");
    files::write_new(repo.path + "/chave",
                     "-----BEGIN OPENSSH PRIVATE KEY-----\nAAAAsegredoAAAA\n-----END OPENSSH PRIVATE KEY-----\n");
    const process::Output o = process::capture({"bash", std::string(STUDIUM_SOURCE) + "/tools/segredos.sh", repo.path});
    CHECK(o.code == 1);
    CHECK(o.out.find("config.ini:1: token do GitHub") != std::string::npos);
    CHECK(o.out.find("notas.txt:1: caminho pessoal") != std::string::npos);
    CHECK(o.out.find("chave:1: chave privada") != std::string::npos);
    CHECK(o.out.find(token) == std::string::npos && o.out.find("fulana") == std::string::npos &&
          o.out.find("AAAAsegredoAAAA") == std::string::npos);
}

// TUT-011: in a controlled PATH, what is there says its version, and what is missing says what depends on it and
// how to get it; the diagnosis changes nothing, and the report sent to someone says nothing of where one lives.
TEST(tut_011_diagnostico_em_path_controlado) {
    Space s;
    s.simple();
    Scratch out;
    const auto before = everything(s);
    {
        const fixture::OnlyPrograms path(out.path + "/programas",
                                         {{"git", "git version 2.43.0"}, {"gzip", "gzip 1.12"}});
        const std::vector<diagnostico::Item> items = diagnostico::run(s.ws);
        const auto item = [&](const std::string& name) -> const diagnostico::Item* {
            for (const diagnostico::Item& i : items)
                if (i.name == name) return &i;
            return nullptr;
        };
        const diagnostico::Item* git = item("Git");
        CHECK(git && git->level == diagnostico::Level::ok && git->state == "git version 2.43.0");
        const diagnostico::Item* pandoc = item("Pandoc");
        CHECK(pandoc && pandoc->level == diagnostico::Level::missing && pandoc->state == "ausente");
        CHECK(pandoc && pandoc->affects.find("BibTeX") != std::string::npos);
        CHECK(pandoc && pandoc->action == "sudo apt install pandoc");
        const diagnostico::Item* bwrap = item("Bubblewrap");
        CHECK(bwrap && bwrap->level == diagnostico::Level::missing && bwrap->action == "sudo apt install bubblewrap");
        const diagnostico::Item* age = item("age");
        CHECK(age && age->affects == "backups cifrados");
        const diagnostico::Item* last = item("Backup");
        CHECK(last && last->level == diagnostico::Level::warn && !last->action.empty());
        CHECK(!item("Jupyter"));  // without Python, nothing to ask it
        // For automation: a named format, its version, and the same keys in every item.
        const Result r = command(s, "diagnostico");
        EQUAL(r.json.str("formato"), std::string("studium-diagnostico"));
        CHECK(r.json.num("versao_formato") == 1);
        const Json* listed = r.json.find("itens");
        CHECK(listed && listed->items().size() == items.size());
        if (listed)
            for (const Json& i : listed->items())
                CHECK(i.has("grupo") && i.has("item") && i.has("situacao") && i.has("encontrado") && i.has("afeta") &&
                      i.has("acao"));
        // The report for someone else: neither the workspace nor the home by name.
        const std::string file = out.path + "/diagnostico.txt";
        command(s, "diagnostico", {}, {{"exportar", file}});
        const std::string report = bytes_of(file);
        CHECK(report.find("Pandoc") != std::string::npos &&
              report.find("sudo apt install pandoc") != std::string::npos);
        CHECK(report.find(s.ws.root()) == std::string::npos && report.find(files::home()) == std::string::npos);
    }
    CHECK(everything(s) == before);
}

// TUT-012: one workspace with a failure of each kind; each comes with its stable code, the path, what it affects
// and what to do, and the audit changes nothing. An altered source is a file that does not match, never a fraud.
TEST(tut_012_integridade_aponta_cada_categoria) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::write_new(s.path + "/a.txt", "Fonte A, sintética.\n");
    files::write_new(s.path + "/b.txt", "Fonte B, sintética.\n");
    command(s, "referencia nova", {"Fonte A"},
            {{"chave", "fontea"}, {"arquivo", s.path + "/a.txt"}, {"autor", "Silva, Ana"}, {"data", "2024"}});
    command(s, "referencia nova", {"Fonte B"},
            {{"chave", "fonteb"}, {"arquivo", s.path + "/b.txt"}, {"autor", "Souza, Bia"}, {"data", "2023"}});
    files::write_atomic(root + "/" + bib::get(s.ws, "tcc", "fontea").get("file"), "Outro texto.\n");
    files::remove_file(root + "/" + bib::get(s.ws, "tcc", "fonteb").get("file"));
    const std::string bib_file = root + "/Bibliotheca/referencias.bib";
    std::string bibtex = bytes_of(bib_file);
    bibtex.replace(bibtex.find("Fonte A"), 7, "Fonte Z");
    files::write_atomic(bib_file, bibtex);
    command(s, "notae nova", {"Nota quebrada"}, {{"id", "quebrada"}, {"texto", "texto"}});
    files::write_atomic(root + "/Notae/Registros/quebrada.json", "{\"id\": ");
    command(s, "praesentatio novo", {"Pauta"}, {{"destino", "orientador"}});
    files::write_atomic(root + "/Praesentatio/pauta.json", "{");
    command(s, "investigatio objetivo novo", {"Objetivo"});
    command(s, "investigatio hipotese nova", {"Hipótese"}, {{"objetivo", "O01"}});
    command(s, "investigatio experimento novo", {"Medição"}, {{"hipotese", "H01"}});
    plant_run(root + "/Investigatio/experimentos/exp01", "run01",
              Json::object()
                  .set("estado", "executando")
                  .set("processo", static_cast<long long>(gone_process()))
                  .set("inicio_processo", "1"),
              true);
    files::write_new(root + "/Notae/.studium-tmp-999999999-abc", "sobra");
    const std::string config = s.ws.root() + "/.studium/config.json";
    Json c = Json::parse(bytes_of(config));
    c.set("semana", "terça");
    files::write_atomic(config, c.dump());
    interrupted_operation(s);

    const auto before = everything(s);
    const std::vector<integridade::Finding> found = integridade::verify(s.ws);
    CHECK(everything(s) == before);
    const auto with = [&](const std::string& code) -> const integridade::Finding* {
        for (const integridade::Finding& f : found)
            if (f.code == code) return &f;
        return nullptr;
    };
    for (const char* code : {"INT.CONFIG.VALOR", "INT.TRANSACAO.PENDENTE", "INT.ESPACO.TEMPORARIO",
                             "INT.BIB.FONTE.ALTERADA", "INT.BIB.FONTE.AUSENTE", "INT.BIB.BIBTEX.DIVERGENTE",
                             "INT.NOTAE.ILEGIVEL", "INT.PRAESENTATIO.MANIFESTO", "INT.INVESTIGATIO.ORFA"}) {
        const integridade::Finding* f = with(code);
        if (!f) {
            check::fail(code, 0, "não apontado");
            continue;
        }
        CHECK(!f->what.empty() && !f->impact.empty() && !f->action.empty());
        if (std::string(code) != "INT.ESPACO.TEMPORARIO") CHECK(!f->path.empty());
    }
    const integridade::Finding* altered = with("INT.BIB.FONTE.ALTERADA");
    CHECK(altered && altered->what.find("não confere") != std::string::npos);
    CHECK(altered && altered->what.find("fraude") == std::string::npos);
    CHECK(with("INT.INVESTIGATIO.ORFA") && with("INT.INVESTIGATIO.ORFA")->action.find("-p tcc") != std::string::npos);
    // Errors before warnings before information; the codes are the same in the JSON, with a schema of their own.
    for (size_t i = 1; i < found.size(); ++i)
        CHECK(static_cast<int>(found[i - 1].severity) >= static_cast<int>(found[i].severity));
    const Result r = command(s, "integridade verifica");
    CHECK(r.status == 1);
    EQUAL(r.json.str("formato"), std::string("studium-integridade"));
    CHECK(r.json.num("versao_formato") == 1);
    const Json* listed = r.json.find("achados");
    CHECK(listed && listed->items().size() == found.size());
    if (listed)
        for (const Json& f : listed->items())
            CHECK(f.has("codigo") && f.has("gravidade") && f.has("projeto") && f.has("caminho") && f.has("descricao") &&
                  f.has("impacto") && f.has("acao") && f.has("reparavel"));
    CHECK(everything(s) == before);
}

TEST(integridade_caminho_invalido_nao_interrompe_conferencia) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    for (const std::string key : {"fontea", "fonteb"}) {
        files::write_new(s.path + "/" + key + ".txt", "Fonte sintética " + key);
        command(s, "referencia nova", {"Fonte " + key}, {{"chave", key}, {"arquivo", s.path + "/" + key + ".txt"}});
    }
    const std::string record = root + "/Bibliotheca/Referencias/fontea/registro.json";
    Json j = Json::parse_strict(files::read(record));
    j.set("file", "Bibliotheca/Referencias/fontea/Fontes/../../../../fora.txt");
    files::write_atomic(record, j.dump());
    files::remove_file(root + "/" + bib::get(s.ws, "tcc", "fonteb").get("file"));
    command(s, "notae nova", {"Nota quebrada"}, {{"id", "quebrada"}, {"texto", "texto"}});
    files::write_atomic(root + "/Notae/Registros/quebrada.json", "{");
    const auto before = everything(s);
    const auto r = command(s, "integridade verifica");
    CHECK(r.status == 1 && r.findings && !r.failed());
    CHECK(r.json.dump().find("INT.BIB.FONTE.CAMINHO") != std::string::npos);
    CHECK(r.json.dump().find("INT.BIB.FONTE.AUSENTE") != std::string::npos);
    CHECK(r.json.dump().find("INT.NOTAE.ILEGIVEL") != std::string::npos);
    CHECK(everything(s) == before);
}

// TUT-013: the preview changes nothing; the repair does only what has one right answer, keeps what the person
// wrote by hand and becomes a version; repeated, it finds nothing more to do and records nothing.
TEST(tut_013_reparo_previsto_feito_e_repetido) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::write_new(s.path + "/a.txt", "Fonte A, sintética.\n");
    command(s, "referencia nova", {"Fonte A"},
            {{"chave", "fontea"}, {"arquivo", s.path + "/a.txt"}, {"autor", "Silva, Ana"}, {"data", "2024"}});
    const std::string bib_file = root + "/Bibliotheca/referencias.bib";
    std::string bibtex = bytes_of(bib_file);
    bibtex.replace(bibtex.find("Fonte A"), 7, "Fonte Z");
    const std::string mine = "@misc{escrita,\n  title = {Escrita à mão}\n}\n";
    files::write_atomic(bib_file, mine + bibtex);
    command(s, "versao registra", {"Antes do reparo"});
    files::write_new(root + "/Notae/.studium-tmp-999999999-abc", "sobra");
    files::write_new(root + "/Notae/nota.org~", "cópia do editor");
    const auto versions = [&] {
        History h(root);
        h.load(500);
        return h.versions().size();
    };
    const size_t recorded = versions();
    const auto before = everything(s);
    const Result preview = command(s, "integridade repara", {}, {{"prever", "sim"}});
    CHECK(preview.message.find("Nada foi alterado") == 0);
    CHECK(preview.text.find("referencias.bib") != std::string::npos);
    CHECK(everything(s) == before);
    const Result done = command(s, "integridade repara", {}, {{"confirmar", "sim"}});
    CHECK(done.changed);
    CHECK(bib::bibliography_current(s.ws, "tcc"));
    const std::string repaired = bytes_of(bib_file);
    CHECK(repaired.find(mine) == 0 && repaired.find("Fonte A") != std::string::npos);
    CHECK(repaired.find("Fonte Z") == std::string::npos);
    CHECK(!files::exists(root + "/Notae/.studium-tmp-999999999-abc"));
    CHECK(files::exists(root + "/Notae/nota.org~"));  // the editor's copy is the person's to decide, in STU025
    EQUAL(versions(), recorded + 1);
    const auto after = everything(s);
    const Result again = command(s, "integridade repara", {}, {{"confirmar", "sim"}});
    CHECK(!again.changed && again.message.find("Nada a reparar") == 0);
    CHECK(everything(s) == after);
    EQUAL(versions(), recorded + 1);
}

// UX-009: the runs, the interrupted operations and the backups are read from the disk, the same after the
// program is opened again; an orphan is settled, an interrupted operation is resolved, never cancelled, and a
// run that is publishing is never cut.
TEST(ux_009_operacoes_depois_de_reabrir) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    command(s, "investigatio objetivo novo", {"Objetivo"});
    command(s, "investigatio hipotese nova", {"Hipótese"}, {{"objetivo", "O01"}});
    command(s, "investigatio experimento novo", {"Medição"}, {{"hipotese", "H01"}});
    command(s, "investigatio experimento novo", {"Calibração"}, {{"hipotese", "H01"}});
    const std::string exp1 = root + "/Investigatio/experimentos/exp01",
                      exp2 = root + "/Investigatio/experimentos/exp02";
    plant_run(exp1, "run01",
              Json::object()
                  .set("estado", "executado")
                  .set("perfil", "isolado")
                  .set("inicio", "2027-03-20T10:00:00-03:00")
                  .set("fim", "2027-03-20T10:01:00-03:00")
                  .set("codigo", 0),
              false);
    plant_run(exp1, "run02",
              Json::object()
                  .set("estado", "executando")
                  .set("perfil", "local")
                  .set("inicio", "2027-03-21T09:00:00-03:00")
                  .set("processo", static_cast<long long>(gone_process()))
                  .set("inicio_processo", "1"),
              true);
    Scratch disk;
    command(s, "backup cria", {disk.path});
    const std::string operation = interrupted_operation(s);

    Workspace again(s.ws.root());
    std::vector<operacoes::Operation> all = operacoes::all(again);
    CHECK(all.size() == 4);
    if (all.size() == 4) {
        EQUAL(all[0].id, std::string("tcc/EXP01/run02"));
        EQUAL(all[0].state, std::string("órfã"));
        CHECK(all[0].cancellable && all[0].pending && !all[0].running);
        EQUAL(all[1].id, operation);
        EQUAL(all[1].state, std::string("interrompida"));
        CHECK(all[1].resolvable && !all[1].cancellable && all[1].pending);
        EQUAL(all[2].state, std::string("executado"));
        EQUAL(all[2].report, std::string("Investigatio/experimentos/exp01/execucoes/run01/execucao.log"));
        CHECK(!all[2].pending);
        CHECK(all[3].kind == operacoes::Operation::Kind::backup);
        EQUAL(all[3].state, std::string("gravado"));
    }
    const Result listed = command(s, "tarefas lista");
    EQUAL(listed.json.str("formato"), std::string("studium-tarefas"));
    CHECK(listed.json.find("tarefas") && listed.json.find("tarefas")->items().size() == 4);
    CHECK(listed.message.find("2 pedem decisão") == 0);
    CHECK(refusal([&] { command(s, "tarefas cancela", {operation}, {{"confirmar", "sim"}}); }).find("não se cancela") !=
          std::string::npos);
    CHECK(refusal([&] { command(s, "tarefas cancela", {"tcc/EXP01/run02"}); }).find("--confirmar") !=
          std::string::npos);
    const Result settled = command(s, "tarefas cancela", {"tcc/EXP01/run02"}, {{"confirmar", "sim"}});
    CHECK(settled.message.find("interrompida") != std::string::npos);
    CHECK(!files::exists(exp1 + "/.execucao"));
    command(s, "recuperacao resolve", {operation}, {{"confirmar", "sim"}});
    all = operacoes::all(Workspace(s.ws.root()));
    for (const operacoes::Operation& o : all) CHECK(!o.pending && !o.running);
    // Publishing: the program ended and the results are going in; that is not cut, by any of the two commands.
    plant_run(exp2, "run01",
              Json::object()
                  .set("estado", "executando")
                  .set("etapa", "publicando")
                  .set("inicio", "2027-03-22T13:40:00-03:00")
                  .set("processo", static_cast<long long>(::getpid()))
                  .set("inicio_processo", start_of(::getpid())),
              true);
    all = operacoes::all(s.ws);
    CHECK(!all.empty() && all[0].state == "publicando" && !all[0].cancellable);
    CHECK(refusal([&] {
              command(s, "tarefas cancela", {"tcc/EXP02/run01"}, {{"confirmar", "sim"}});
          }).find("não se interrompe") != std::string::npos);
    CHECK(refusal([&] {
              command(s, "investigatio experimento cancela", {"EXP02"}, {{"confirmar", "sim"}});
          }).find("não se interrompe") != std::string::npos);
    CHECK(files::exists(exp2 + "/.execucao"));
    // A backup moved after it was made is still listed, as no longer where it was.
    const std::vector<backup::Recorded> made = backup::history(s.ws);
    CHECK(made.size() == 1);
    if (!made.empty()) files::rename(made.front().file, made.front().file + ".movido");
    all = operacoes::all(s.ws);
    CHECK(!all.empty() && all.back().state == "fora do lugar");
}

// UX-009, TUT-004: a run in course is seen as such from another process, cancelled from the list of operations,
// and ends with nothing published; what it started is gone with it.
TEST(ux_009_execucao_real_cancelada) {
    if (process::which("python3").empty()) return;
    Space s;
    s.simple();
    command(s, "investigatio objetivo novo", {"Objetivo"});
    command(s, "investigatio hipotese nova", {"Hipótese"}, {{"objetivo", "O01"}});
    command(s, "investigatio experimento novo", {"Demorado"}, {{"hipotese", "H01"}});
    const std::string folder = s.ws.project_path("tcc") + "/Investigatio/experimentos/exp01";
    files::write_new(folder + "/entrada.csv", "valor\n1\n");
    // What it starts lives in its process group: the sleep goes with it. The duration is this run's own, so a
    // second run of the suite at the same time, or one interrupted before, is never taken for it.
    const std::string duration = "61." + std::to_string(::getpid());
    files::write_atomic(folder + "/experimento.py",
                        "import subprocess\nsubprocess.run(['sleep', '" + duration +
                            "'])\n"
                            "open('estatisticas.csv', 'w').write('metrica,media\\nvalor,1\\n')\n");
    std::vector<std::string> argv = {STUDIUM_BINARY, "--root",      s.ws.root(), "-p",   "tcc",
                                     "investigatio", "experimento", "roda",      "EXP01"};
    if (fixture::run_options().count("local")) argv.emplace_back("--local");
    CHECK(process::capture(argv).ok());
    bool running = false;
    for (int i = 0; i < 200 && !running; ++i) {
        const auto all = operacoes::all(s.ws);
        running = !all.empty() && all.front().state == "em execução";
        if (!running) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    CHECK(running);
    EQUAL(investigatio::run_state(s.ws, "tcc", investigatio::get(s.ws, "tcc", "EXP01")), std::string("em execução"));
    CHECK(operacoes::all(s.ws).front().running && !operacoes::all(s.ws).front().pending);
    CHECK(command(s, "tarefas lista").message.find("1 em andamento") == 0);
    const auto start = std::chrono::steady_clock::now();
    const Result done = command(s, "tarefas cancela", {"tcc/EXP01/run01"}, {{"confirmar", "sim"}});
    CHECK(done.message.find("cancelada") != std::string::npos);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(20));
    CHECK(!files::exists(folder + "/.execucao"));
    CHECK(!files::exists(folder + "/estatisticas.csv"));
    EQUAL(Json::parse(bytes_of(folder + "/execucoes/run01/estado.json")).str("estado"), std::string("cancelado"));
    const auto all = operacoes::all(s.ws);
    CHECK(!all.empty() && all.front().state == "cancelado" && !all.front().pending);
    // Nothing of it still runs: the sandbox is in a session of its own, and is ended even when the cancellation
    // comes while Bubblewrap prepares it (reg_tut_001_sessao_propria_encerrada).
    if (!process::which("pgrep").empty()) {
        bool gone = false;
        for (int i = 0; i < 60 && !gone; ++i) {
            gone = process::capture({"pgrep", "-f", "^sleep 61[.]" + std::to_string(::getpid()) + "$"}).code == 1;
            if (!gone) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(gone);
    }
}

// TUT-015: what an editor does when it saves (a new file renamed over the old one) and a folder made afterwards are
// seen; a flood the system cannot queue says so, and a watcher the system refuses says why, never that the
// screens are up to date.
TEST(tut_015_monitoramento_de_arquivos) {
    Scratch dir;
    files::make_directories(dir.path + "/Notae");
    Watcher w;
    w.watch(dir.path, true);
    if (w.descriptor() < 0) return;  // a system without inotify: degraded() says so, below in a child
    const auto seen = [&](int wait = 2000) {
        pollfd p{w.descriptor(), POLLIN, 0};
        const bool ready = ::poll(&p, 1, wait) == 1;
        w.drain();
        return ready;
    };
    CHECK(!seen(100));
    files::write_new(dir.path + "/Notae/.nota.org.tmp", "salvo por um editor\n");
    files::rename(dir.path + "/Notae/.nota.org.tmp", dir.path + "/Notae/nota.org");
    CHECK(seen());
    files::make_directories(dir.path + "/Notae/nova");
    CHECK(seen());
    w.watch(dir.path, true);  // what the interface does on each refresh: the new folder is followed too
    files::write_new(dir.path + "/Notae/nova/dentro.org", "x\n");
    CHECK(seen());
    // More events than the system queues: drain() says that what changed is not known.
    std::string queued = "16384";
    {
        std::ifstream in("/proc/sys/fs/inotify/max_queued_events");
        if (in) in >> queued;
    }
    const long limit = std::atol(queued.c_str());
    if (limit > 0 && limit <= 65536) {
        // Each file made and removed is three events: made, closed, removed.
        for (long i = 0; i <= limit / 3 + 8; ++i) {
            const std::string f = dir.path + "/Notae/f" + std::to_string(i % 64);
            { std::ofstream(f) << 'x'; }
            ::unlink(f.c_str());
        }
        bool overflow = false;
        for (int i = 0; i < 4 && !overflow; ++i) overflow = w.drain();
        CHECK(overflow);
    }
    CHECK(w.degraded().empty());
    // Without a descriptor to spare, the system refuses: the reason is kept for the message line.
    const pid_t child = ::fork();
    if (child == 0) {
        const rlimit none{3, 3};
        ::setrlimit(RLIMIT_NOFILE, &none);
        for (int fd = 3; fd < 1024; ++fd) ::close(fd);
        Watcher refused;
        refused.watch(dir.path, true);
        ::_exit(refused.descriptor() < 0 && refused.degraded().find("inotify") != std::string::npos ? 0 : 1);
    }
    int status = 0;
    ::waitpid(child, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

// TUT-002: the code of a note runs in the same executor as the experiments: it prints, it does not read the home,
// and it does not reach the network.
TEST(tut_002_notae_no_mesmo_executor) {
    if (process::which("python3").empty() || !isolamento::missing().empty()) return;
    Space s;
    s.simple();
    files::write_new(files::home() + "/segredo.txt", "SENTINELA-DA-CASA\n");
    const std::string code = "#+begin_src python\nimport socket\nprint(6 * 7)\n"
                             "try:\n    print(open('" +
                             files::home() +
                             "/segredo.txt').read())\n"
                             "except OSError:\n    print('casa negada')\n"
                             "try:\n    socket.create_connection(('1.1.1.1', 53), timeout=2); print('rede aberta')\n"
                             "except OSError:\n    print('rede negada')\n#+end_src";
    command(s, "notae nova", {"Código"}, {{"id", "codigo"}, {"tipo", "codigo"}, {"formato", "org"}, {"texto", code}});
    const Result r = command(s, "notae executa", {"codigo"}, {{"linguagem", "python"}});
    CHECK(r.status == 0);
    CHECK(r.text.find("42") != std::string::npos);
    CHECK(r.text.find("casa negada") != std::string::npos && r.text.find("SENTINELA") == std::string::npos);
    CHECK(r.text.find("rede negada") != std::string::npos);
}

// A fatal error writes no image of the memory to the disk, and what the program creates is only its owner's; with
// STUDIUM_DEPURA the system's limit stays, for debugging.
TEST(sem_imagem_de_memoria_e_mascara_077) {
    const auto child = [](bool debug) {
        const pid_t pid = ::fork();
        if (pid == 0) {
            if (debug)
                ::setenv("STUDIUM_DEPURA", "1", 1);
            else
                ::unsetenv("STUDIUM_DEPURA");
            rlimit some{1u << 20, RLIM_INFINITY};
            ::setrlimit(RLIMIT_CORE, &some);
            process::restrict_self();
            rlimit now{};
            ::getrlimit(RLIMIT_CORE, &now);
            const mode_t mask = ::umask(0);
            ::_exit(mask == 077 && (debug ? now.rlim_cur == (1u << 20) : now.rlim_cur == 0) ? 0 : 1);
        }
        int status = 0;
        ::waitpid(pid, &status, 0);
        return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    };
    CHECK(child(false));
    CHECK(child(true));
}

int main(int argc, char** argv) { return check::run(argc, argv); }
