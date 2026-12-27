// Integritas: what is read, written and recorded never loses what was there. Each test reproduces a failure seen
// in the 0.13.0 audit or exercises a contract of base/files, the history, the transactions and the locks.
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <fcntl.h>
#include <sys/file.h>

#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fstream>

#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "check.hpp"
#include "app/commands.hpp"
#include "core/agenda.hpp"
#include "core/bibliotheca.hpp"
#include "core/espaco.hpp"
#include "core/history.hpp"
#include "core/integridade.hpp"
#include "core/investigatio.hpp"
#include "core/lixeira.hpp"
#include "core/memoria.hpp"
#include "core/notae.hpp"
#include "core/praesentatio.hpp"
#include "core/recuperacao.hpp"
#include "core/settings.hpp"
#include "fixture.hpp"
#include "core/fundacao.hpp"

using namespace studium;
using fixture::Space;

namespace {

std::string git(const std::string& root, const std::vector<std::string>& arguments) {
    std::vector<std::string> argv = {"git", "-C", root};
    argv.insert(argv.end(), arguments.begin(), arguments.end());
    return process::capture(argv, {}, {}, 64u << 20).out;
}

// Bytes of any size, read without the limits of base/files: the test must see what is really on disk.
std::string bytes_of(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

void grow(const std::string& path, size_t size, char fill) {
    std::string block(1 << 20, fill);
    for (size_t i = 0; i < block.size(); i += 4096) block[i] = static_cast<char>('a' + (i / 4096) % 26);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    for (size_t written = 0; written < size; written += block.size())
        out.write(block.data(), static_cast<std::streamsize>(std::min(block.size(), size - written)));
}

}  // namespace

// REG-INT-001: an agenda above the reading limit, and a task added to it. Before 0.14.0 the read came back empty
// and the agenda was rewritten with the new task alone: 2.000.091 bytes became 64.
TEST(reg_int_001_agenda_acima_do_limite) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    Agenda agenda(root);
    agenda.add({EntryKind::Task, "Primeira", Date::from(2027, 3, 22), {}, {}});
    const std::string path = root + "/" + std::string(Agenda::kFile);
    std::string body = bytes_of(path);
    for (int i = 0; body.size() <= 2'000'090; ++i)
        body += "** TODO Tarefa antiga " + std::to_string(i) + "\nSCHEDULED: <2027-03-01 seg>\n";
    { std::ofstream(path, std::ios::binary | std::ios::trunc) << body; }
    const std::string before = sha256(bytes_of(path));
    bool refused = false;
    try {
        agenda.add({EntryKind::Task, "Nova", Date::from(2027, 3, 23), {}, {}});
    } catch (const Error& e) {
        refused = true;
        CHECK(std::string(e.what()).find("Nada foi alterado") != std::string::npos);
    }
    const std::string after = bytes_of(path);
    if (refused)
        EQUAL(sha256(after), before);
    else
        CHECK(after.size() > body.size() && after.find(body.substr(0, body.size() - 200)) != std::string::npos);
}

// REG-INT-004: a file of 21 MiB, too large for the automatic record, and an older version restored over it. Before
// 0.14.0 the current bytes were gone: nothing had recorded them.
TEST(reg_int_004_restauracao_sobre_arquivo_grande) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.start("Marina Duarte");
    const std::string relative = "Investigatio/Dados/medicao.csv";
    const std::string path = root + "/" + relative;
    files::write_new(path, "versão 1\n");
    h.record("Primeira medição", "Marina Duarte");
    const std::string first = h.versions().front().id;
    grow(path, 21u << 20, 'y');
    const std::string current = bytes_of(path);
    bool refused = false;
    try {
        h.restore(first, relative, "Marina Duarte");
    } catch (const Error&) {
        refused = true;
    }
    if (refused) {
        EQUAL(sha256(bytes_of(path)), sha256(current));
        return;
    }
    EQUAL(bytes_of(path), std::string("versão 1\n"));
    // The 21 MiB must be somewhere this program can give back: a version, or the private copy made before.
    bool kept = false;
    for (const std::string& commit : text::lines(git(root, {"rev-list", "--all", "--", relative})))
        kept = kept || git(root, {"cat-file", "blob", commit + ":" + relative}) == current;
    const std::string preserved = root + "/.git/studium/preservados";
    if (files::is_directory(preserved))
        for (const auto& moment : files::list(preserved))
            kept = kept || bytes_of(preserved + "/" + moment.name + "/" + relative) == current;
    CHECK(kept);
}

// REG-INT-005: b.org prepared by the person with git add, and a version of a.org alone. Before 0.14.0 the version
// took b.org too, and the person's preparation was gone.
TEST(reg_int_005_registro_seletivo_isolado) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.start("Marina Duarte");
    files::write_new(root + "/Notae/a.org", "a\n");
    files::write_new(root + "/Notae/b.org", "b\n");
    git(root, {"add", "--", "Notae/b.org"});
    CHECK(!h.record("Só a", "Marina Duarte", {"Notae/a.org"}).empty());
    EQUAL(git(root, {"show", "--name-only", "--format=", "HEAD"}), std::string("Notae/a.org\n"));
    EQUAL(git(root, {"diff", "--cached", "--name-only"}), std::string("Notae/b.org\n"));
}

// INT-001: each way of not having the bytes has its own state, and only an empty file is an empty success.
TEST(leitura_tipada_distingue_os_estados) {
    fixture::Temporary t;
    using S = files::Loaded::Status;
    const std::string none = t.path + "/nada.org", empty = t.path + "/vazio.org", full = t.path + "/cheio.org";
    EQUAL(static_cast<int>(files::load(none).status), static_cast<int>(S::missing));
    files::write_new(empty, "");
    files::write_new(full, "abcd");
    CHECK(files::load(empty).ok() && files::load(empty).bytes.empty());
    EQUAL(files::load(full).bytes, std::string("abcd"));
    const files::Loaded big = files::load(full, 3);
    EQUAL(static_cast<int>(big.status), static_cast<int>(S::too_large));
    CHECK(big.reason().find("o limite é") != std::string::npos);
    ::mkfifo((t.path + "/fila").c_str(), 0600);
    EQUAL(static_cast<int>(files::load(t.path + "/fila").status), static_cast<int>(S::not_regular));
    CHECK(::symlink(full.c_str(), (t.path + "/link.org").c_str()) == 0);
    const files::Loaded link = files::load(t.path + "/link.org");
    EQUAL(static_cast<int>(link.status), static_cast<int>(S::not_regular));
    EQUAL(link.reason(), std::string("é um link simbólico"));
    EQUAL(static_cast<int>(files::load(t.path).status), static_cast<int>(S::not_regular));
    files::faults::arm(files::faults::Call::open, EACCES);
    EQUAL(static_cast<int>(files::load(full).status), static_cast<int>(S::denied));
    files::faults::arm(files::faults::Call::read, EIO);
    const files::Loaded broken = files::load(full);
    EQUAL(static_cast<int>(broken.status), static_cast<int>(S::failed));
    CHECK(broken.bytes.empty() && broken.error == EIO);
    files::faults::disarm();
    // For a change: missing is allowed, the rest is an error that says nothing was changed.
    CHECK(files::load_for_change(none).missing());
    THROWS(files::load_for_change(full, 3));
    THROWS(files::load_for_change(t.path + "/link.org"));
    files::faults::arm(files::faults::Call::read, EIO);
    THROWS(files::load_for_change(full));
    files::faults::disarm();
}

// INT-001 and INT-002: a write over a file that could not be read is refused until the file changes, and the
// legacy read() can no longer be the first half of a loss.
TEST(gravacao_recusa_o_que_nao_foi_lido) {
    fixture::Temporary t;
    const std::string path = t.path + "/grande.org";
    grow(path, 3u << 20, 'z');
    const std::string before = bytes_of(path);
    EQUAL(files::read(path), std::string());
    bool refused = false;
    try {
        files::write_atomic(path, "só isto\n");
    } catch (const Error& e) {
        refused = std::string(e.what()).find("não pôde ser lido") != std::string::npos;
    }
    CHECK(refused);
    EQUAL(sha256(bytes_of(path)), sha256(before));
    // Changed by someone else, it is another file now: the guard does not stand in the way.
    { std::ofstream(path, std::ios::binary | std::ios::app) << "mais\n"; }
    files::write_atomic(path, "novo\n");
    EQUAL(bytes_of(path), std::string("novo\n"));
    // And a caller that kept the bytes first may write over an unreadable file.
    grow(path, 3u << 20, 'w');
    EQUAL(files::read(path), std::string());
    files::write_replacing(path, "restaurado\n");
    EQUAL(bytes_of(path), std::string("restaurado\n"));
}

// INT-009: a file changed between being read and being replaced keeps the other version; nothing is merged.
TEST(substituicao_com_conflito_guarda_as_duas_versoes) {
    fixture::Temporary t;
    const std::string path = t.path + "/nota.org";
    files::write_new(path, "um\n");
    const files::Loaded before = files::load_for_change(path);
    ::usleep(10000);
    { std::ofstream(path, std::ios::binary | std::ios::trunc) << "do editor\n"; }
    std::string kept;
    try {
        files::replace(path, "do Studium\n", before);
    } catch (const files::Conflict& c) {
        kept = c.kept;
    }
    CHECK(!kept.empty() && kept.find("nota.conflito-") != std::string::npos);
    EQUAL(bytes_of(path), std::string("do editor\n"));
    EQUAL(bytes_of(kept), std::string("do Studium\n"));
    // Only touched, the same bytes: no conflict.
    const files::Loaded again = files::load_for_change(path);
    ::usleep(10000);
    { std::ofstream(path, std::ios::binary | std::ios::trunc) << "do editor\n"; }
    files::replace(path, "agora sim\n", again);
    EQUAL(bytes_of(path), std::string("agora sim\n"));
    // Missing then, created meanwhile: a conflict too.
    const std::string fresh = t.path + "/nova.org";
    const files::Loaded absent = files::load_for_change(fresh);
    files::write_new(fresh, "de outro\n");
    THROWS(files::replace(fresh, "meu\n", absent));
    EQUAL(bytes_of(fresh), std::string("de outro\n"));
}

TEST(conflito_com_nome_longo_preserva_ambas_as_versoes) {
    Space s;
    s.simple();
    const std::string folder = s.ws.project_path("tcc") + "/Notae";
    const std::string path = folder + "/" + text::repeat("é", 125) + ".org";
    files::write_new(path, "original");
    const auto before = files::load_for_change(path);
    files::write_atomic(path, "editor externo");
    std::string kept;
    try {
        files::replace(path, "proposta", before);
    } catch (const files::Conflict& conflict) {
        kept = conflict.kept;
    }
    CHECK(!kept.empty());
    CHECK(files::name(kept).size() <= 255);
    EQUAL(files::read(path), std::string("editor externo"));
    EQUAL(files::read(kept), std::string("proposta"));
    bool listed = false;
    for (const auto& f : integridade::verify(s.ws)) {
        if (f.code == "INT.ARQUIVO.CONFLITO") {
            CHECK(!f.repairable);
            listed = true;
        }
    }
    CHECK(listed);
    espaco::clean(s.ws);
    EQUAL(files::read(kept), std::string("proposta"));
}

// A filesystem that refuses RENAME_NOREPLACE still preserves both versions.
TEST(conflito_sem_rename_noreplace) {
    fixture::Temporary t;
    const std::string path = t.path + "/nota.org";
    files::write_new(path, "original");
    const auto before = files::load_for_change(path);
    files::write_atomic(path, "edição externa");
    std::vector<std::string> kept;
    for (const std::string proposal : {"primeira proposta", "segunda proposta"}) {
        files::faults::arm(files::faults::Call::rename, EOPNOTSUPP);
        try {
            files::replace(path, proposal, before);
        } catch (const files::Conflict& e) {
            kept.push_back(e.kept);
            EQUAL(files::read(e.kept), proposal);
        } catch (const Error& e) {
            check::fail(__FILE__, __LINE__, e.what());
        }
        files::faults::disarm();
        EQUAL(files::read(path), std::string("edição externa"));
    }
    EQUAL(kept.size(), size_t{2});
    if (kept.size() == 2) {
        CHECK(kept[0] != kept[1]);
        EQUAL(files::read(kept[0]), std::string("primeira proposta"));
        EQUAL(files::read(kept[1]), std::string("segunda proposta"));
    }
}

// INT-003: every failure before the rename leaves the old content and no temporary behind; after it, the content
// is in place and an unconfirmed folder is reported, never hidden.
TEST(falhas_de_gravacao_preservam_o_anterior) {
    fixture::Temporary t;
    const std::string folder = t.path + "/p";
    files::make_directories(folder);
    const std::string path = folder + "/a.org";
    files::write_new(path, "antigo\n");
    using C = files::faults::Call;
    const std::vector<std::pair<C, int>> before_rename = {{C::open, ENOSPC}, {C::write, ENOSPC}, {C::chmod, EPERM},
                                                          {C::fsync, EIO},   {C::close, EIO},    {C::rename, EXDEV}};
    for (const auto& [call, error] : before_rename) {
        files::faults::arm(call, error);
        bool threw = false;
        try {
            files::write_atomic(path, "novo\n");
        } catch (const Error& e) {
            threw = std::string(e.what()).find(std::strerror(error)) != std::string::npos;
        }
        files::faults::disarm();
        CHECK(threw);
        EQUAL(bytes_of(path), std::string("antigo\n"));
        EQUAL(files::list(folder).size(), size_t{1});
    }
    CHECK(files::take_unconfirmed().empty());
    files::faults::arm(C::directory_sync, EIO);
    files::write_atomic(path, "novo\n");
    EQUAL(bytes_of(path), std::string("novo\n"));
    const auto unconfirmed = files::take_unconfirmed();
    EQUAL(unconfirmed.size(), size_t{1});
    CHECK(files::take_unconfirmed().empty());
}

// INT-003: a new file appears whole or not at all, and never in place of one that exists.
TEST(arquivo_novo_inteiro_ou_nada) {
    fixture::Temporary t;
    const std::string folder = t.path + "/p";
    files::make_directories(folder);
    const std::string path = folder + "/b.org";
    using C = files::faults::Call;
    files::faults::arm(C::write, ENOSPC);
    THROWS(files::write_new(path, "conteúdo\n"));
    files::faults::disarm();
    CHECK(!files::exists(path));
    CHECK(files::list(folder).empty());
    files::write_new(path, "primeiro\n");
    THROWS(files::write_new(path, "segundo\n"));
    EQUAL(bytes_of(path), std::string("primeiro\n"));
    // Without hard links, the exclusive creation does the same.
    files::faults::arm(C::link, EPERM);
    files::write_new(folder + "/c.org", "sem link\n");
    files::faults::disarm();
    EQUAL(bytes_of(folder + "/c.org"), std::string("sem link\n"));
    EQUAL(files::list(folder).size(), size_t{2});
}

// Restoration and imports copy through this: the copy has the bytes of the source, or it is not there.
TEST(copia_verificada) {
    fixture::Temporary t;
    const std::string from = t.path + "/fonte.pdf", to = t.path + "/copia.pdf";
    grow(from, 3u << 20, 'p');
    const files::Copied c = files::copy_verified(from, to);
    EQUAL(c.sha256, sha256(bytes_of(from)));
    EQUAL(bytes_of(to), bytes_of(from));
    THROWS(files::copy_verified(from, to));  // never over a file
    CHECK(::symlink(from.c_str(), (t.path + "/link.pdf").c_str()) == 0);
    THROWS(files::copy_verified(t.path + "/link.pdf", t.path + "/outra.pdf"));
    files::faults::arm(files::faults::Call::read, EIO);
    THROWS(files::copy_verified(from, t.path + "/terceira.pdf"));
    files::faults::disarm();
    CHECK(!files::exists(t.path + "/terceira.pdf"));
}

// INT-005: the same isolation with names that a shell or an option parser would misread, a removal, and a file
// prepared by the person that the version also takes: the version has exactly what was asked.
TEST(registro_seletivo_com_nomes_especiais) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.start("Marina Duarte");
    for (const char* name : {"-x.org", "a b.org", "ção [1].org", "b.org"})
        files::write_new(root + "/Notae/" + name, std::string(name) + "\n");
    git(root, {"add", "--", "Notae/b.org"});
    CHECK(!h.record("Três", "Marina Duarte", {"Notae/-x.org", "Notae/a b.org", "Notae/ção [1].org"}).empty());
    EQUAL(git(root, {"-c", "core.quotepath=false", "show", "--name-only", "--format=", "HEAD"}),
          std::string("Notae/-x.org\nNotae/a b.org\nNotae/ção [1].org\n"));
    EQUAL(git(root, {"diff", "--cached", "--name-only"}), std::string("Notae/b.org\n"));
    ::unlink((root + "/Notae/a b.org").c_str());
    CHECK(!h.record("Remoção", "Marina Duarte", {"Notae/a b.org"}).empty());
    EQUAL(git(root, {"show", "--name-status", "--format=", "HEAD"}), std::string("D\tNotae/a b.org\n"));
    EQUAL(git(root, {"diff", "--cached", "--name-only"}), std::string("Notae/b.org\n"));
    // The person's index agrees with the version for what was recorded: nothing shows as prepared or pending.
    EQUAL(git(root, {"status", "--porcelain"}), std::string("A  Notae/b.org\n"));
}

// INT-004: a source of the Bibliotheca recorded by an older version and now outside the history: restoring the old
// one keeps the current one in a private copy, read back, with its SHA-256 beside it.
TEST(restauracao_de_fonte_fora_do_historico) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.start("Marina Duarte");
    const std::string relative = "Bibliotheca/Referencias/davis/Fontes/0001.txt";
    files::make_directories(root + "/Bibliotheca/Referencias/davis/Fontes");
    files::write_new(root + "/" + relative, "fonte antiga\n");
    git(root, {"add", "-f", "--", relative});  // as 0.12.0 recorded sources
    git(root, {"-c", "user.name=M", "-c", "user.email=m@x", "commit", "-q", "-m", "Fonte na 0.12.0"});
    const std::string old = text::trim(git(root, {"rev-parse", "--short", "HEAD"}));
    git(root, {"rm", "-q", "--cached", "--", relative});
    git(root, {"-c", "user.name=M", "-c", "user.email=m@x", "commit", "-q", "-m", "Fontes fora do histórico"});
    files::write_atomic(root + "/" + relative, "fonte nova\n");
    h.restore(old, relative, "Marina Duarte");
    EQUAL(bytes_of(root + "/" + relative), std::string("fonte antiga\n"));
    CHECK(text::starts_with(h.kept(), "em "));
    const std::string copy = files::expand(h.kept().substr(3));
    EQUAL(bytes_of(copy), std::string("fonte nova\n"));
    CHECK(bytes_of(copy + ".sha256").find(sha256("fonte nova\n")) == 0);
    // A folder is not restored at once, and a file absent from the version says so.
    THROWS(h.restore(old, "Bibliotheca", "Marina Duarte"));
    THROWS(h.restore(old, "Notae/nada.org", "Marina Duarte"));
}

namespace {

// Three files of a workspace: two that exist and one to be made.
struct Three {
    Space s;
    std::string a, b, c;
    Three() {
        s.simple();
        const std::string root = s.ws.project_path("tcc");
        a = root + "/Notae/a.org";
        b = root + "/Notae/b.org";
        c = root + "/Notae/c.org";
        files::write_new(a, "a antigo\n");
        files::write_new(b, "b antigo\n");
    }
    void prepare(Transaction& t) const {
        t.write(a, "a novo\n", files::load_for_change(a));
        t.write(b, "b novo\n", files::load_for_change(b));
        t.write(c, "c novo\n", files::load_for_change(c));
    }
    bool all_old() const { return bytes_of(a) == "a antigo\n" && bytes_of(b) == "b antigo\n" && !files::exists(c); }
    bool all_new() const { return bytes_of(a) == "a novo\n" && bytes_of(b) == "b novo\n" && bytes_of(c) == "c novo\n"; }
    size_t waiting() const {
        size_t n = 0;
        for (const auto& e : files::list(files::parent(a))) n += text::starts_with(e.name, ".studium-");
        return n;
    }
};

}  // namespace

// INT-007: the files of an operation change together, and nothing of the operation is left behind.
TEST(transacao_inteira) {
    Three t;
    {
        Transaction tx("Teste: três arquivos", "tcc");
        t.prepare(tx);
        tx.commit();
    }
    CHECK(t.all_new());
    EQUAL(t.waiting(), size_t{0});
    CHECK(transactions::interrupted(t.s.ws.root()).empty());
}

// INT-007 and INT-009: a file changed by someone else after being loaded stops the operation before anything moves;
// a failure while preparing leaves everything as it was.
TEST(transacao_para_antes_de_mexer) {
    Three t;
    {
        Transaction tx("Teste: conflito", "tcc");
        t.prepare(tx);
        ::usleep(10000);
        { std::ofstream(t.b, std::ios::binary | std::ios::trunc) << "b do editor\n"; }
        THROWS(tx.commit());
    }
    CHECK(bytes_of(t.a) == "a antigo\n" && bytes_of(t.b) == "b do editor\n" && !files::exists(t.c));
    EQUAL(t.waiting(), size_t{0});
    { std::ofstream(t.b, std::ios::binary | std::ios::trunc) << "b antigo\n"; }
    {
        Transaction tx("Teste: disco cheio", "tcc");
        t.prepare(tx);
        files::faults::arm(files::faults::Call::write, ENOSPC, 1);
        THROWS(tx.commit());
        files::faults::disarm();
    }
    CHECK(t.all_old());
    EQUAL(t.waiting(), size_t{0});
    CHECK(transactions::interrupted(t.s.ws.root()).empty());
}

// REG-INT-007: an operation stopped after each of its phases. Reopened, it is finished or undone, never half done;
// resolving twice does nothing the second time.
TEST(reg_int_007_interrupcao_em_cada_fase) {
    // The renames of a commit: the journal "preparando" (0), the journal "aplicando" (1), then a, b and c.
    for (int stop = 1; stop <= 4; ++stop) {
        Three t;
        {
            Transaction tx("Teste: interrompida", "tcc");
            t.prepare(tx);
            files::faults::arm(files::faults::Call::rename, EIO, stop);
            THROWS(tx.commit());
            files::faults::disarm();
        }
        const auto left = transactions::interrupted(t.s.ws.root());
        if (stop == 1) {  // before the journal said "aplicando": undone at once, nothing to recover
            CHECK(t.all_old());
            CHECK(left.empty());
            continue;
        }
        EQUAL(left.size(), size_t{1});
        CHECK(!left[0].active && left[0].state == "aplicando" && left[0].scope == "tcc");
        CHECK(!recuperacao::notice(t.s.ws).empty());
        const auto plan = transactions::plan(left[0]);
        EQUAL(plan.size(), size_t{3});
        const auto done = transactions::resolve(t.s.ws.root(), left[0].id);
        EQUAL(done.size(), size_t{3});
        CHECK(t.all_new());
        EQUAL(t.waiting(), size_t{0});
        CHECK(transactions::interrupted(t.s.ws.root()).empty());
        THROWS(transactions::resolve(t.s.ws.root(), left[0].id));
        CHECK(t.all_new());
    }
    // After the last rename, before the journal went away: everything is in place, resolving only says so.
    Three t;
    {
        Transaction tx("Teste: quase", "tcc");
        t.prepare(tx);
        files::faults::arm(files::faults::Call::unlink, EIO);
        tx.commit();
        files::faults::disarm();
    }
    const auto left = transactions::interrupted(t.s.ws.root());
    EQUAL(left.size(), size_t{1});
    CHECK(t.all_new());
    transactions::resolve(t.s.ws.root(), left[0].id);
    CHECK(transactions::interrupted(t.s.ws.root()).empty());
}

// INT-010: a journal of an operation that never got to move anything is undone; a file changed after the
// interruption keeps the person's version, and the operation's version goes beside it.
TEST(recuperacao_respeita_o_que_mudou_depois) {
    Three t;
    {
        Transaction tx("Teste: depois", "tcc");
        t.prepare(tx);
        files::faults::arm(files::faults::Call::rename, EIO, 2);  // stops before a's rename
        THROWS(tx.commit());
        files::faults::disarm();
    }
    { std::ofstream(t.a, std::ios::binary | std::ios::trunc) << "a da pessoa\n"; }
    const auto left = transactions::interrupted(t.s.ws.root());
    EQUAL(left.size(), size_t{1});
    transactions::resolve(t.s.ws.root(), left[0].id);
    EQUAL(bytes_of(t.a), std::string("a da pessoa\n"));
    bool beside = false;
    for (const auto& e : files::list(files::parent(t.a)))
        beside = beside || (text::starts_with(e.name, "a.conflito-") &&
                            bytes_of(files::parent(t.a) + "/" + e.name) == "a novo\n");
    CHECK(beside);
    CHECK(bytes_of(t.b) == "b novo\n" && bytes_of(t.c) == "c novo\n");
}

// INT-010: a journal written by a process that died while preparing ("preparando") is undone by resolve; one whose
// process is alive is left alone, and one that cannot be read is kept for a person to look at.
TEST(recuperacao_de_diario_preparando_ativo_e_ilegivel) {
    Three t;
    const std::string dir = transactions::folder(t.s.ws.root());
    files::make_directories(dir);
    const std::string waiting = files::parent(t.a) + "/.studium-tx-manual-1-0";
    files::write_new(waiting, "a novo\n");
    const Json one = Json::object()
                         .set("formato", 1)
                         .set("id", "manual-1")
                         .set("operacao", "Teste: preparando")
                         .set("escopo", "tcc")
                         .set("estado", "preparando")
                         .set("inicio", "2027-03-22T13:42:00")
                         .set("alvos", [&] {
                             Json list = Json::array();
                             list.push(Json::object()
                                           .set("caminho", t.a)
                                           .set("existia", true)
                                           .set("antes", sha256("a antigo\n"))
                                           .set("depois", sha256("a novo\n"))
                                           .set("temporario", waiting));
                             return list;
                         }());
    files::write_new(dir + "/manual-1.json", one.dump());
    files::write_new(dir + "/estranho.json", "{ isto não é JSON");
    // A journal that sends a rename outside its folder is refused, not followed.
    Json far = one;
    far.set("id", "manual-2");
    files::write_new(dir + "/manual-2.json", far.dump());
    const auto all = transactions::interrupted(t.s.ws.root());
    EQUAL(all.size(), size_t{3});
    for (const auto& i : all) {
        if (i.id == "estranho" || i.id == "manual-2") CHECK(!i.problem.empty());
        if (i.id == "manual-1") CHECK(i.problem.empty() && i.state == "preparando");
    }
    THROWS(transactions::resolve(t.s.ws.root(), "estranho"));
    CHECK(files::exists(dir + "/estranho.json"));
    transactions::resolve(t.s.ws.root(), "manual-1");
    CHECK(!files::exists(waiting));
    CHECK(t.all_old());
    // An operation in progress: its lock is held by a live process.
    const int fd = ::open((dir + "/vivo.lock").c_str(), O_RDWR | O_CREAT, 0600);
    const pid_t child = ::fork();
    if (child == 0) {
        ::flock(fd, LOCK_EX);
        ::sleep(5);
        ::_exit(0);
    }
    ::usleep(200000);
    Json alive = one;
    alive.set("id", "vivo");
    files::write_new(dir + "/vivo.json", alive.dump());
    bool active = false;
    for (const auto& i : transactions::interrupted(t.s.ws.root())) active = active || (i.id == "vivo" && i.active);
    CHECK(active);
    THROWS(transactions::resolve(t.s.ws.root(), "vivo"));
    ::kill(child, SIGKILL);
    ::waitpid(child, nullptr, 0);
    ::close(fd);
    // Killed, its lock is free: the operation can now be resolved.
    bool free_now = false;
    for (const auto& i : transactions::interrupted(t.s.ws.root())) free_now = free_now || (i.id == "vivo" && !i.active);
    CHECK(free_now);
}

// REG-INT-009: two processes change the same file through load_for_change and replace: neither update is lost;
// the one that comes second gets a conflict, and both versions remain.
TEST(reg_int_009_dois_processos_no_mesmo_arquivo) {
    Space s;
    s.simple();
    const std::string path = s.ws.project_path("tcc") + "/Notae/comum.org";
    files::write_new(path, "início\n");
    const files::Loaded mine = files::load_for_change(path);
    const pid_t child = ::fork();
    if (child == 0) {
        try {
            const files::Loaded theirs = files::load_for_change(path);
            files::replace(path, theirs.bytes + "do outro processo\n", theirs);
            ::_exit(0);
        } catch (...) {
            ::_exit(1);
        }
    }
    int status = 0;
    ::waitpid(child, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::string kept;
    try {
        files::replace(path, mine.bytes + "deste processo\n", mine);
    } catch (const files::Conflict& c) {
        kept = c.kept;
    }
    EQUAL(bytes_of(path), std::string("início\ndo outro processo\n"));
    EQUAL(bytes_of(kept), std::string("início\ndeste processo\n"));
}

// INT-009: the writers' lock is held by one process at a time and released when the process ends, even killed.
TEST(bloqueio_de_escrita_entre_processos) {
    Space s;
    const std::string inside = s.ws.root() + "/Proiecta";
    const pid_t child = ::fork();
    if (child == 0) {
        const files::WriteLock held(inside + "/x");
        ::sleep(5);
        ::_exit(0);
    }
    ::usleep(300000);
    bool waited_and_gave_up = false;
    try {
        const files::WriteLock mine(inside + "/y", 200);
    } catch (const Error& e) {
        waited_and_gave_up = std::string(e.what()).find("Outro processo do Studium") != std::string::npos;
    }
    CHECK(waited_and_gave_up);
    ::kill(child, SIGKILL);
    ::waitpid(child, nullptr, 0);
    const files::WriteLock now(inside + "/y", 200);    // released by the system
    const files::WriteLock again(inside + "/z", 200);  // and re-entrant in the same process
}

namespace {

Result run_command(Space& s, std::string_view name, const Arguments& a) {
    Context c{s.ws, "tcc", false};
    for (const auto& k : commands())
        if (k.name == name) return k.run(c, a);
    throw Error("Comando ausente.");
}

}  // namespace

// REG-INT-011: the file in Downloads replaced while the import runs (here when the SHA-256 is computed, between the
// copy and the move). The new file is not removed, and the message does not say that it moved.
TEST(reg_int_011_origem_trocada_durante_a_importacao) {
    Space s;
    s.simple();
    const std::string downloads = files::home() + "/Downloads";
    files::make_directories(downloads);
    const std::string original = downloads + "/artigo.txt";
    files::write_new(original, "Fonte baixada.\n");
    files::faults::on_hashed([&](const std::string&) {
        files::faults::on_hashed({});
        files::write_new(original + ".novo", "Outro arquivo, posto no lugar.\n");
        files::rename(original + ".novo", original);
    });
    Arguments a;
    a.words = {"Fonte baixada"};
    a.options = {{"arquivo", original}, {"mover", "sim"}, {"chave", "baixada"}};
    const Result r = run_command(s, "referencia nova", a);
    files::faults::disarm();
    CHECK(r.message.find("O original continua em ~/Downloads: mudou durante a importação") != std::string::npos);
    CHECK(r.message.find("saiu de") == std::string::npos);
    EQUAL(bytes_of(original), std::string("Outro arquivo, posto no lugar.\n"));
    const auto rec = bib::get(s.ws, "tcc", "baixada");
    EQUAL(bytes_of(s.ws.project_path("tcc") + "/" + rec.get("file")), std::string("Fonte baixada.\n"));
}

// REG-INT-012: three references, one with a registro.json that cannot be read. The other two stay usable, the bad
// one is listed with the reason, nothing is changed by listing, and no write regenerates referencias.bib over it.
TEST(reg_int_012_registro_ilegivel_isolado) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    for (const char* k : {"alfa", "beta", "gama"}) {
        files::write_new(s.path + "/" + k + ".txt", std::string("Fonte ") + k + ".\n");
        Arguments a;
        a.words = {std::string("Título ") + k};
        a.options = {{"chave", k}, {"arquivo", s.path + "/" + k + ".txt"}, {"date", "2020"}};
        run_command(s, "referencia nova", a);
    }
    const std::string bad = root + "/Bibliotheca/Referencias/beta/registro.json";
    { std::ofstream(bad, std::ios::binary | std::ios::trunc) << "{ \"title\": \"Título beta\", "; }
    const std::string bad_before = sha256(bytes_of(bad));
    const std::string bib_before = sha256(bytes_of(root + "/Bibliotheca/referencias.bib"));
    const auto all = bib::list(s.ws, "tcc");
    EQUAL(all.size(), size_t{3});
    int readable = 0;
    for (const auto& r : all) {
        if (r.key == "beta") CHECK(!r.problem.empty());
        readable += r.problem.empty();
    }
    EQUAL(readable, 2);
    EQUAL(bib::get(s.ws, "tcc", "alfa").get("title"), std::string("Título alfa"));
    bool told = false;
    try {
        bib::get(s.ws, "tcc", "beta");
    } catch (const Error& e) {
        told = std::string(e.what()).find("beta/registro.json") != std::string::npos;
    }
    CHECK(told);
    // A change to another reference would rewrite referencias.bib without beta: refused, nothing written.
    Arguments change;
    change.words = {"alfa"};
    change.options = {{"tags", "nova"}};
    std::string refusal;
    try {
        run_command(s, "referencia altera", change);
    } catch (const Error& e) {
        refusal = e.what();
    }
    CHECK(refusal.find("não grava enquanto houver um registro ilegível") != std::string::npos);
    EQUAL(sha256(bytes_of(bad)), bad_before);
    EQUAL(sha256(bytes_of(root + "/Bibliotheca/referencias.bib")), bib_before);
}

// INT-012: a project.json that cannot be read hides no other project, and the listing names it with the reason.
TEST(projeto_ilegivel_isolado) {
    Space s;
    s.simple("um", "Projeto um");
    s.simple("dois", "Projeto dois");
    s.simple("tres", "Projeto três");
    const std::string ficha = s.ws.project_path("dois") + "/project.json";
    { std::ofstream(ficha, std::ios::binary | std::ios::trunc) << "{ \"id\": \"dois\""; }
    const std::string before = sha256(bytes_of(ficha));
    EQUAL(s.ws.projects().size(), size_t{2});
    const auto bad = s.ws.unreadable_projects();
    EQUAL(bad.size(), size_t{1});
    CHECK(bad[0].id == "dois" && !bad[0].problem.empty());
    Context c{s.ws, "", false};
    const Result r = [&] {
        for (const auto& k : commands())
            if (k.name == "projeto lista") return k.run(c, Arguments{});
        throw Error("Comando ausente.");
    }();
    EQUAL(r.rows.size(), size_t{3});
    EQUAL(r.rows.back()[2], std::string("ilegível"));
    EQUAL(sha256(bytes_of(ficha)), before);
}

namespace {

Result config_command(Space& s, std::string_view name, Arguments a = {}) {
    Context c{s.ws, "", false};
    for (const auto& k : commands())
        if (k.name == name) return k.run(c, a);
    throw Error("Comando ausente.");
}

}  // namespace

// REG-INT-016: a configuration that cannot be trusted never turns into a deletion. Truncated, of the wrong type, with
// a value not accepted or of a newer format: the expired project stays in the Lixeira, the file is not rewritten.
TEST(reg_int_016_configuracao_invalida_falha_fechada) {
    const std::vector<std::string> bad = {
        "{ \"schema_version\": 1, \"author\": \"M",        // truncated
        "{ \"schema_version\": 1, \"lixeira\": 30 }",      // a number, not a text
        "{ \"schema_version\": 1, \"lixeira\": \"3\" }",   // not one of the choices
        "{ \"schema_version\": 99, \"lixeira\": \"7\" }",  // a newer format
    };
    for (const std::string& content : bad) {
        Space s;
        s.simple();
        fixture::clock("2027-01-02T10:00");
        config_command(s, "projeto exclui", [] {
            Arguments a;
            a.words = {"tcc"};
            a.options = {{"confirmar", ""}};
            return a;
        }());
        fixture::clock("2027-03-22T13:42");  // 79 days later: past any term
        const std::string path = s.ws.root() + "/.studium/config.json";
        { std::ofstream(path, std::ios::binary | std::ios::trunc) << content; }
        const std::string before = sha256(bytes_of(path));
        EQUAL(lixeira::retention(s.ws), lixeira::kUntrusted);
        const std::string said = lixeira::expire(s.ws);
        CHECK(said.find("não apagou nada") != std::string::npos);
        EQUAL(lixeira::entries(s.ws).size(), size_t{1});
        const auto issues = settings::review(s.ws);
        CHECK(!issues.empty() && !settings::notice(s.ws).empty());
        bool critical = false;
        for (const auto& i : issues) critical = critical || i.critical;
        CHECK(critical);
        // Looking and previewing change nothing; a file of a newer format is not even offered a repair.
        config_command(s, "config verifica");
        try {
            config_command(s, "config repara");
        } catch (const Error& e) {
            CHECK(std::string(e.what()).find("versão mais nova") != std::string::npos);
        }
        EQUAL(sha256(bytes_of(path)), before);
    }
}

// INT-016: what is only worth knowing is not a problem; a repair is shown first, then done keeping the old file.
TEST(configuracao_reparada_com_previa) {
    Space s;
    const std::string path = s.ws.root() + "/.studium/config.json";
    Json c = Json::parse(bytes_of(path));
    c.set("chave_de_outra_versao", "x");
    { std::ofstream(path, std::ios::binary | std::ios::trunc) << c.dump(); }
    CHECK(settings::notice(s.ws).empty());  // an unknown key is kept as it is, and said only by config verifica
    c.set("semana", "terça");
    { std::ofstream(path, std::ios::binary | std::ios::trunc) << c.dump(); }
    EQUAL(settings::notice(s.ws), std::string("A configuração tem 1 problema: studium config verifica"));
    const std::string before = bytes_of(path);
    const Result preview = config_command(s, "config repara");
    CHECK(preview.text.find("Nada foi alterado") == 0);
    EQUAL(bytes_of(path), before);
    Arguments yes;
    yes.options = {{"confirmar", ""}};
    const Result done = config_command(s, "config repara", yes);
    CHECK(done.message.find("semana") != std::string::npos);
    const Json after = Json::parse(bytes_of(path));
    CHECK(!after.has("semana") && after.has("chave_de_outra_versao"));
    bool kept = false;
    for (const auto& e : files::list(s.ws.root() + "/.studium"))
        kept = kept || (text::starts_with(e.name, "config.json.anterior-") &&
                        bytes_of(s.ws.root() + "/.studium/" + e.name) == before);
    CHECK(kept);
    CHECK(settings::review(s.ws).size() == 1);  // the unknown key, still there
    // A file that cannot be read is kept aside, and a new one starts.
    { std::ofstream(path, std::ios::binary | std::ios::trunc) << "{ quebrado"; }
    config_command(s, "config repara", yes);
    CHECK(settings::review(s.ws).empty());
    bool aside = false;
    for (const auto& e : files::list(s.ws.root() + "/.studium"))
        aside = aside || (text::starts_with(e.name, "config.json.ilegivel-") &&
                          bytes_of(s.ws.root() + "/.studium/" + e.name) == "{ quebrado");
    CHECK(aside);
}

// INT-014: the Lixeira moves a project with a rename that never lands on something made there in the meantime,
// not even an empty folder, which a plain rename would replace.
TEST(movimento_nunca_por_cima) {
    fixture::Temporary t;
    const std::string from = t.path + "/projeto", to = t.path + "/destino";
    files::make_directories(from);
    files::write_new(from + "/a.org", "a\n");
    files::make_directories(to);
    bool refused = false;
    try {
        files::rename_new(from, to);
    } catch (const Error& e) {
        refused = std::string(e.what()).find("Já existe") != std::string::npos;
    }
    CHECK(refused);
    CHECK(files::is_file(from + "/a.org") && files::list(to).empty());
    ::rmdir(to.c_str());
    files::rename_new(from, to);
    EQUAL(bytes_of(to + "/a.org"), std::string("a\n"));
}

// INT-006: a history Git cannot read is not a history without versions: the screen and the program say so.
TEST(historico_ilegivel_nao_e_historico_vazio) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.start("Marina Duarte");
    h.load();
    CHECK(!h.versions().empty() && h.problem().empty());
    const std::string id = text::trim(git(root, {"rev-parse", "HEAD"}));
    const std::string object = root + "/.git/objects/" + id.substr(0, 2) + "/" + id.substr(2);
    CHECK(files::is_file(object));
    ::chmod(object.c_str(), 0600);
    ::unlink(object.c_str());
    h.load();
    CHECK(h.versions().empty());
    CHECK(!h.problem().empty());
}

// A file whose folder was removed since comes back with its folder, as a checkout would bring it.
TEST(restauracao_recria_a_pasta) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.start("Marina Duarte");
    files::make_directories(root + "/Notae/sub");
    files::write_new(root + "/Notae/sub/x.org", "x\n");
    const std::string id = h.record("Com subpasta", "Marina Duarte", {"Notae/sub/x.org"});
    files::remove_tree(root + "/Notae/sub");
    h.record("Sem subpasta", "Marina Duarte");
    h.restore(id, "Notae/sub/x.org", "Marina Duarte");
    EQUAL(bytes_of(root + "/Notae/sub/x.org"), std::string("x\n"));
    EQUAL(h.kept(), std::string());  // nothing was there to keep
}

namespace {

Result command(Space& s, std::string_view name, std::vector<std::string> words = {},
               std::map<std::string, std::string, std::less<>> options = {}) {
    Context c{s.ws, "tcc", false};
    for (const Command& cmd : commands())
        if (cmd.name == name) return cmd.run(c, Arguments{std::move(words), std::move(options)});
    throw Error("Comando ausente: " + std::string(name));
}

// Every operation still open in the workspace, finished: what a person does with studium recuperacao.
void resolve_all(Space& s) {
    for (const transactions::Interrupted& t : transactions::interrupted(s.ws.root()))
        transactions::resolve(s.ws.root(), t.id);
}

std::vector<std::string> temporaries(const std::string& folder) {
    std::vector<std::string> out;
    if (!files::is_directory(folder)) return out;
    for (const files::Entry& e : files::list(folder))
        if (files::temporary_name(e.name)) out.push_back(e.name);
    return out;
}

}  // namespace

// INT-008: a project is made whole in a folder of its own and renamed into place. A creation that fails at any
// write leaves no project and no temporary; a folder of the same name is never replaced; what a creation cut short
// by the end of its process leaves is a temporary, never listed as a project, that Espaço can remove.
TEST(int_008_projeto_inteiro_ou_nada) {
    Space s;
    const std::string proiecta = s.ws.root() + "/Proiecta";
    Draft d;
    d.title = "Projeto interrompido";
    d.id = "interrompido";
    d.nature = "tcc";
    d.delivery = Date::from(2027, 6, 30);
    d.milestones = true;
    int failed = 0;
    for (int after = 0; after < 200; ++after) {
        files::faults::arm(files::faults::Call::write, EIO, after);
        bool made = true;
        try {
            fundacao::create(s.ws, d);
        } catch (const Error&) {
            made = false;
        }
        files::faults::disarm();
        if (made) break;
        ++failed;
        CHECK(!files::exists(proiecta + "/interrompido"));
        CHECK(temporaries(proiecta).empty());
        CHECK(s.ws.projects().empty() && s.ws.unreadable_projects().empty());
    }
    CHECK(failed >= 5);
    CHECK(files::is_file(proiecta + "/interrompido/project.json"));
    CHECK(files::is_file(proiecta + "/interrompido/.studium/origem.json"));
    CHECK(files::is_file(proiecta + "/interrompido/Agenda/agenda.org"));
    EQUAL(s.ws.projects().size(), size_t{1});

    // A folder of the same name, made by hand: refused, and nothing in it changes.
    files::make_directories(proiecta + "/manual");
    files::write_new(proiecta + "/manual/notas.txt", "minhas notas\n");
    d.id = "manual";
    THROWS(fundacao::create(s.ws, d));
    EQUAL(bytes_of(proiecta + "/manual/notas.txt"), std::string("minhas notas\n"));
    EQUAL(files::list(proiecta + "/manual").size(), size_t{1});

    // The process that was making a project ended in the middle: its folder stays as a temporary of a process that
    // is gone. It is no project, and Espaço offers to remove it.
    const pid_t child = ::fork();
    if (child == 0) ::_exit(0);
    ::waitpid(child, nullptr, 0);
    const std::string left = proiecta + "/.studium-tmp-" + std::to_string(child) + "-abc123";
    files::make_directories(left + "/.studium");
    files::write_new(left + "/project.json", "{\"id\": \"meio\", \"title\": \"Meio feito\"}\n");
    EQUAL(s.ws.projects().size(), size_t{1});
    CHECK(s.ws.unreadable_projects().empty());
    bool offered = false;
    for (const espaco::Leftover& l : espaco::survey(s.ws).leftovers)
        if (l.path.find(".studium-tmp-" + std::to_string(child)) != std::string::npos) offered = l.removable;
    CHECK(offered);
}

// INT-008: a publication is written and checked in a folder of its own, then renamed into place. Cut at any write,
// what exists in publicados is whole (every file its manifest lists, with the same SHA-256), and an earlier
// publication is never touched.
TEST(int_008_publicacao_inteira_ou_nenhuma) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    command(s, "investigatio objetivo novo", {"Caracterizar o desvio"});
    command(s, "investigatio hipotese nova", {"O desvio permanece limitado"}, {{"objetivo", "O01"}});
    command(s, "investigatio hipotese estado", {"H01", "corroborada"});
    command(s, "praesentatio novo", {"Relatório"}, {{"data", "05/04/2027"}});
    command(s, "praesentatio inclui", {"relatorio", "H01"});
    command(s, "praesentatio promove", {"relatorio"});
    const std::string published = root + "/Praesentatio/publicados";
    const auto whole = [&](const std::string& folder) {
        const files::Loaded m = files::load(folder + "/manifesto.json");
        if (!m.ok()) return false;
        const Json manifest = Json::parse(m.bytes);
        const Json* list = manifest.find("arquivos");
        if (!list || list->items().empty()) return false;
        for (const Json& f : list->items())
            if (sha256(bytes_of(folder + "/" + f.str("arquivo"))) != f.str("sha256")) return false;
        return true;
    };
    const auto check_folders = [&] {
        CHECK(temporaries(published).empty());
        if (!files::is_directory(published)) return;
        for (const files::Entry& e : files::list(published)) CHECK(whole(published + "/" + e.name));
    };
    int failed = 0;
    for (int after = 0; after < 200; ++after) {
        files::faults::arm(files::faults::Call::write, EIO, after);
        bool done = true;
        try {
            command(s, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
            command(s, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
        } catch (const Error&) {
            done = false;
        }
        files::faults::disarm();
        resolve_all(s);
        check_folders();
        if (done) break;
        ++failed;
    }
    CHECK(failed >= 3);
    const std::string first = published + "/2027-03-22-relatorio";
    CHECK(whole(first));
    const std::string before = bytes_of(first + "/relatorio.md");
    for (int after = 0; after < 200; ++after) {
        files::faults::arm(files::faults::Call::rename, EIO, after);
        bool done = true;
        try {
            command(s, "praesentatio prepara", {"relatorio"}, {{"formato", "html"}});
            command(s, "praesentatio publica", {"relatorio"}, {{"formato", "html"}, {"confirmar", ""}});
        } catch (const Error&) {
            done = false;
        }
        files::faults::disarm();
        resolve_all(s);
        check_folders();
        EQUAL(bytes_of(first + "/relatorio.md"), before);
        if (done) break;
    }
    CHECK(whole(published + "/2027-03-22-relatorio-2"));
}

// INT-008: the canonical results of an experiment and its protocol change together. Cut at any rename, and after
// the interrupted operation is finished, the results on disk are those of the run the protocol says executed last.
TEST(int_008_resultados_com_o_protocolo) {
    Space s;
    s.simple();
    if (process::which("python3").empty()) return;
    command(s, "investigatio objetivo novo", {"Medir desvio"});
    command(s, "investigatio hipotese nova", {"Desvio limitado"}, {{"objetivo", "O01"}});
    command(s, "investigatio experimento novo", {"Medição"}, {{"hipotese", "H01"}});
    const std::string root = s.ws.project_path("tcc"), folder = root + "/Investigatio/experimentos/exp01";
    files::write_new(folder + "/entrada.csv", "valor\n1\n2\n3\n4\n");
    command(s, "investigatio experimento roda", {"EXP01"}, fixture::run_options());
    const auto mean = [&] {
        for (const investigatio::Metric& m :
             investigatio::metrics(s.ws, "tcc", investigatio::get(s.ws, "tcc", "EXP01")))
            return m.mean;
        return std::string();
    };
    EQUAL(mean(), std::string("2,5"));  // as the screens show it, with the decimal comma
    int cut = 0;
    for (int after = 0; after < 40; ++after) {
        // A new input each time: its results can be told apart from those of every earlier run.
        std::string input = "valor\n";
        for (int v = 1; v <= after + 5; ++v) input += std::to_string(v) + "\n";
        const double expected = (after + 6) / 2.0;
        const auto is_expected = [&] {
            std::string m = mean();
            std::replace(m.begin(), m.end(), ',', '.');
            return !m.empty() && std::abs(std::stod(m) - expected) < 1e-9;
        };
        files::write_atomic(folder + "/entrada.csv", input);
        const std::string results_before = bytes_of(folder + "/estatisticas.csv");
        const std::string protocol_before = bytes_of(root + "/Investigatio/experimentos/exp01.org");
        files::faults::arm(files::faults::Call::rename, EIO, after);
        bool done = true;
        try {
            done = command(s, "investigatio experimento roda", {"EXP01"}, fixture::run_options()).status == 0;
        } catch (const Error&) {
            done = false;
        }
        files::faults::disarm();
        resolve_all(s);
        const std::string results_after = bytes_of(folder + "/estatisticas.csv");
        const std::string protocol_after = bytes_of(root + "/Investigatio/experimentos/exp01.org");
        const investigatio::Experiment e = investigatio::get(s.ws, "tcc", "EXP01");
        if (protocol_after == protocol_before) {
            CHECK(results_after == results_before);  // nothing of the run went in
        } else if (e.status == "executado") {
            CHECK(is_expected());  // the protocol says this run: the results are its own
        } else {
            CHECK(results_after == results_before);  // a run that failed publishes nothing
        }
        if (done) {
            CHECK(is_expected());
            break;
        }
        ++cut;
    }
    CHECK(cut >= 3);
}

// INT-008 in Notae: restoring a version changes the text and its record together, or neither; the version made
// of the current text before restoring exists only if the record lists it.
TEST(int_008_restauracao_de_nota_inteira) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    command(s, "notae nova", {"dados"}, {{"id", "dados"}, {"tipo", "tabela"}, {"texto", "v1"}});
    command(s, "notae versao salva", {"dados", "Dados originais"});
    const notae::Note n = notae::get(s.ws, "tcc", "dados");
    files::write_atomic(root + "/" + n.path, "v2\n");
    const auto listed = [&] {
        const notae::Note now = notae::get(s.ws, "tcc", "dados");
        const Json* list = now.data.find("snapshots");
        return list ? list->items().size() : size_t{0};
    };
    const auto on_disk = [&] { return files::list(root + "/Notae/Versoes/dados").size(); };
    int failed = 0;
    for (int after = 0; after < 60; ++after) {
        files::faults::arm(files::faults::Call::write, EIO, after);
        bool done = true;
        try {
            command(s, "notae versao restaura", {"dados", "v0001"}, {{"confirmar", "sim"}});
        } catch (const Error&) {
            done = false;
        }
        files::faults::disarm();
        resolve_all(s);
        EQUAL(listed(), on_disk());
        const std::string body = bytes_of(root + "/" + n.path);
        const notae::Note now = notae::get(s.ws, "tcc", "dados");
        if (done) {
            EQUAL(body, std::string("v1\n"));
            EQUAL(now.epistemic, std::string("em-verificacao"));
            break;
        }
        ++failed;
        EQUAL(body, std::string("v2\n"));
    }
    CHECK(failed >= 2);
}

// INT-012 in Notae: of three records, one malformed. The two others are listed and usable, the malformed one is
// listed apart with its path and reason, and nothing is written over it, by the listing or by changes to the others.
TEST(int_012_nota_ilegivel_isolada) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    for (const char* id : {"alfa", "beta", "gama"})
        command(s, "notae nova", {id}, {{"id", id}, {"texto", std::string("Texto ") + id}});
    const std::string bad = root + "/Notae/Registros/beta.json";
    { std::ofstream(bad, std::ios::binary | std::ios::trunc) << "{ \"id\": \"beta\", "; }
    const std::string bad_before = bytes_of(bad);
    int managed = 0;
    for (const notae::Note& n : notae::list(s.ws, "tcc")) managed += !n.legacy;
    EQUAL(managed, 2);
    const std::vector<notae::Note> broken = notae::unreadable(s.ws, "tcc");
    EQUAL(broken.size(), size_t{1});
    CHECK(!broken.empty() && broken.front().id == "beta" && broken.front().path == "Notae/Registros/beta.json" &&
          !broken.front().problem.empty());
    const Result listed = command(s, "notae lista");
    bool shown = false;
    for (const auto& row : listed.rows) shown = shown || (row.size() > 4 && row[0] == "beta" && row[4] == "ilegível");
    CHECK(shown);
    command(s, "notae altera", {"alfa"}, {{"etiquetas", "nova"}});
    command(s, "notae versao salva", {"gama", "Primeira"});
    EQUAL(notae::get(s.ws, "tcc", "alfa").tags, std::string("nova"));
    bool told = false;
    try {
        notae::get(s.ws, "tcc", "beta");
    } catch (const Error& e) {
        told = std::string(e.what()).find("não pôde ser lido") != std::string::npos;
    }
    CHECK(told);
    EQUAL(bytes_of(bad), bad_before);
}

// INT-012 in Memoria: a card file that cannot be read is said, never passed over in silence.
TEST(int_012_arquivo_de_cartoes_ilegivel_e_dito) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    command(s, "memoria novo", {"Qual a taxa do CAN?"}, {{"resposta", "1 Mbit/s"}});
    files::make_directories(root + "/Memoria");
    grow(root + "/Memoria/grande.org", files::kMaxText + 1024, 'x');
    const memoria::Deck deck = memoria::load(root);
    EQUAL(deck.cards.size(), size_t{1});
    bool said = false;
    for (const std::string& p : deck.problems) said = said || p.find("Memoria/grande.org") != std::string::npos;
    CHECK(said);
}

// INT-013: a record written by a newer Studium is read-only here. It is listed with the reason and nothing writes
// over it: a note record, a reference record, a package manifest, the review state and the list of known keys.
TEST(int_013_esquema_mais_novo_nao_e_sobrescrito) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    command(s, "notae nova", {"futuro"}, {{"id", "futuro"}, {"texto", "Texto"}});
    const std::string note = root + "/Notae/Registros/futuro.json";
    {
        Json j = Json::parse(bytes_of(note));
        j.set("schema", 2);
        std::ofstream(note, std::ios::binary | std::ios::trunc) << j.dump() << "\n";
    }
    const std::string note_before = bytes_of(note);
    const std::vector<notae::Note> broken = notae::unreadable(s.ws, "tcc");
    CHECK(broken.size() == 1 && broken.front().problem.find("versão mais nova") != std::string::npos);
    THROWS(command(s, "notae altera", {"futuro"}, {{"etiquetas", "x"}}));
    EQUAL(bytes_of(note), note_before);

    files::write_new(s.path + "/fonte.txt", "Fonte.\n");
    command(s, "referencia nova", {"Título"},
            {{"chave", "nova"}, {"arquivo", s.path + "/fonte.txt"}, {"date", "2020"}});
    const std::string record = root + "/Bibliotheca/Referencias/nova/registro.json";
    {
        Json j = Json::parse(bytes_of(record));
        j.set("schema", 2);
        std::ofstream(record, std::ios::binary | std::ios::trunc) << j.dump() << "\n";
    }
    const std::string record_before = bytes_of(record);
    bool flagged = false;
    for (const bib::Record& r : bib::list(s.ws, "tcc"))
        flagged = flagged || (r.key == "nova" && r.problem.find("versão mais nova") != std::string::npos);
    CHECK(flagged);
    THROWS(command(s, "referencia altera", {"nova"}, {{"tags", "x"}}));
    EQUAL(bytes_of(record), record_before);

    command(s, "praesentatio novo", {"Relatório"});
    const std::string manifest = root + "/Praesentatio/relatorio.json";
    CHECK(files::is_file(manifest));
    {
        Json j = Json::parse(bytes_of(manifest));
        j.set("formato_manifesto", 2);
        std::ofstream(manifest, std::ios::binary | std::ios::trunc) << j.dump() << "\n";
    }
    const std::string manifest_before = bytes_of(manifest);
    CHECK(praesentatio::get(root, "relatorio").problem.find("versão mais nova") != std::string::npos);
    THROWS(command(s, "praesentatio altera", {"relatorio"}, {{"titulo", "Outro"}}));
    EQUAL(bytes_of(manifest), manifest_before);

    command(s, "memoria novo", {"Pergunta"}, {{"resposta", "Resposta"}});
    const memoria::Deck deck = memoria::load(root);
    CHECK(!deck.cards.empty());
    const std::string state = root + "/" + std::string(memoria::kStateFile);
    files::make_directories(files::parent(state));
    files::write_atomic(state, "{\"formato\": 2, \"cartoes\": {}}\n");
    THROWS(memoria::grade(root, deck.cards.front(), 3, Moment::now().date));
    EQUAL(bytes_of(state), std::string("{\"formato\": 2, \"cartoes\": {}}\n"));
}

// INT-013: fields this version does not know survive a change made by it (a note record, a reference record).
TEST(int_013_campos_desconhecidos_preservados) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    command(s, "notae nova", {"campo"}, {{"id", "campo"}, {"texto", "Texto"}});
    const std::string note = root + "/Notae/Registros/campo.json";
    {
        Json j = Json::parse(bytes_of(note));
        j.set("campo_futuro", Json::object().set("valor", 7));
        std::ofstream(note, std::ios::binary | std::ios::trunc) << j.dump() << "\n";
    }
    command(s, "notae altera", {"campo"}, {{"etiquetas", "x"}});
    const Json after = Json::parse(bytes_of(note));
    const Json* kept = after.find("campo_futuro");
    CHECK(kept && kept->num("valor") == 7);
    EQUAL(after.str("tags"), std::string("x"));

    files::write_new(s.path + "/fonte.txt", "Fonte.\n");
    command(s, "referencia nova", {"Título"},
            {{"chave", "campo"}, {"arquivo", s.path + "/fonte.txt"}, {"date", "2020"}});
    const std::string record = root + "/Bibliotheca/Referencias/campo/registro.json";
    {
        Json j = Json::parse(bytes_of(record));
        j.set("campo_futuro", "guardado");
        std::ofstream(record, std::ios::binary | std::ios::trunc) << j.dump() << "\n";
    }
    command(s, "referencia altera", {"campo"}, {{"tags", "y"}});
    EQUAL(Json::parse(bytes_of(record)).str("campo_futuro"), std::string("guardado"));
}

int main(int argc, char** argv) { return check::run(argc, argv); }
