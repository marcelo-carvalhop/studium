#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <thread>

#include "base/csv.hpp"
#include "base/date.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/tar.hpp"
#include "base/text.hpp"
#include "check.hpp"
#include "fixture.hpp"
#include "term/key.hpp"

using namespace studium;

namespace {

// Reads a whole tar stream in pieces of `step` bytes; files land in the map, folders with a value of "/".
std::map<std::string, std::string> untar(std::string_view stream, size_t step, tar::Limits limits = {}) {
    std::map<std::string, std::string> out;
    std::string current;
    tar::Reader r({[&](const std::string& p) { out[p] = "/"; },
                   [&](const std::string& p, std::uint64_t, long long) {
                       current = p;
                       out[p];
                   },
                   [&](std::string_view piece) { out[current] += piece; }, [] {}},
                  limits);
    for (size_t i = 0; i < stream.size(); i += step) r.feed(stream.substr(i, step));
    r.finish();
    return out;
}

}  // namespace

TEST(largura_e_corte) {
    EQUAL(text::width("Investigação"), 12);
    EQUAL(text::width("日本"), 4);
    EQUAL(text::width("e\xCC\x81"), 1);
    EQUAL(text::clip("Fundamentação teórica", 10), std::string("Fundament…"));
    EQUAL(text::clip("curto", 10), std::string("curto"));
    EQUAL(text::pad("ã", 3), std::string("ã  "));
    EQUAL(text::pad_left("42", 5), std::string("   42"));
}

// A name from the internet loses its middle: the beginning says what it is, the end keeps the copy number and the
// extension.
TEST(nome_longo_cortado_no_meio) {
    const std::string name = "Davis_2007_Controller_Area_Network_(CAN)_schedulability_analysis (1).pdf";
    const std::string shown = text::clip_middle(name, 30);
    EQUAL(text::width(shown), 30);
    CHECK(text::starts_with(shown, "Davis_2007_"));
    CHECK(shown.find("…") != std::string::npos);
    CHECK(shown.size() > 8 && shown.compare(shown.size() - 8, 8, " (1).pdf") == 0);
    EQUAL(text::clip_middle("curto.pdf", 30), std::string("curto.pdf"));
    const std::string accents = "Relatório_de_avaliação_" + std::string(40, 'x') + "_versão_final.pdf";
    EQUAL(text::width(text::clip_middle(accents, 20)), 20);
}

// Where the browser saves: the folder named in user-dirs.dirs, then ~/Downloads, then the home itself.
TEST(pasta_de_downloads) {
    fixture::Temporary t;
    const std::string home = files::home();
    EQUAL(files::downloads(), home);
    files::make_directories(home + "/Downloads");
    EQUAL(files::downloads(), home + "/Downloads");
    files::make_directories(home + "/Baixados");
    files::make_directories(home + "/.config");
    files::write_new(home + "/.config/user-dirs.dirs", "# gerado\nXDG_DOWNLOAD_DIR=\"$HOME/Baixados\"\n");
    EQUAL(files::downloads(), home + "/Baixados");
    files::write_atomic(home + "/.config/user-dirs.dirs", "XDG_DOWNLOAD_DIR=\"$HOME/Sumiu\"\n");
    EQUAL(files::downloads(), home + "/Downloads");  // a folder that is not there is not a choice
}

TEST(quebra_de_linha) {
    const auto lines = text::wrap("a ordem dos eventos não depende de relógio", 12);
    for (const auto& l : lines) CHECK(text::width(l) <= 12);
    EQUAL(text::join(lines, " "), std::string("a ordem dos eventos não depende de relógio"));
    EQUAL(text::wrap("palavramuitolonga", 5).size(), size_t{4});
}

// Found by fuzzing: a character wider than the whole line took the rest of its word along with it.
TEST(quebra_com_caractere_largo) {
    for (const int columns : {1, 2, 3}) {
        for (const std::string& line : text::wrap("錚錚錚 abc 漢字テキスト", columns)) {
            CHECK(text::width(line) <= std::max(columns, 2));
            CHECK(!line.empty());
        }
    }
    EQUAL(text::wrap("錚x", 1).size(), size_t{2});
}

TEST(utf8_invalido_nao_quebra) {
    const std::string broken = "ab\xFF\xC3";
    EQUAL(text::width(broken), 4);
    CHECK(text::has_control(broken));
    size_t i = 0;
    const std::string cut = "\xE2\x82";
    while (i < cut.size()) text::decode(cut, i);
    EQUAL(i, cut.size());
}

TEST(identificadores) {
    EQUAL(text::slug("TCC — CAN FD"), std::string("tcc-can-fd"));
    EQUAL(text::slug("Análise de Coração"), std::string("analise-de-coracao"));
    EQUAL(text::slug("  !!  "), std::string(""));
    EQUAL(text::slug(std::string(100, 'a')).size(), size_t{64});
}

TEST(maiusculas_e_busca) {
    EQUAL(text::upper("Visão geral"), std::string("VISÃO GERAL"));
    EQUAL(text::fold("SINCRONIZAÇÃO"), std::string("sincronização"));
    CHECK(text::fuzzy("qualif", "Exame de qualificação") > 600);
    CHECK(text::fuzzy("QUALIFICACAO", "Exame de qualificação") > 600);
    CHECK(text::fuzzy("xyz", "Exame de qualificação") < 0);
    CHECK(text::fuzzy("agenda", "agenda nova") > text::fuzzy("agenda", "Agenda de testes antigos"));
    EQUAL(text::distance("agneda", "agenda"), 1);
    EQUAL(text::count(1, "documento", "documentos"), std::string("1 documento"));
    EQUAL(text::count(3, "documento", "documentos"), std::string("3 documentos"));
}

TEST(datas_como_se_escreve) {
    const Date today = Date::from(2026, 12, 21);
    const std::pair<const char*, const char*> cases[] = {{"30/06/2027", "2027-06-30"},
                                                         {"30/06", "2027-06-30"},
                                                         {"2027-06-30", "2027-06-30"},
                                                         {"30 jun", "2027-06-30"},
                                                         {"30 de junho de 2027", "2027-06-30"},
                                                         {"hoje", "2026-12-21"},
                                                         {"amanhã", "2026-12-22"},
                                                         {"sexta", "2026-12-25"},
                                                         {"segunda", "2026-12-28"},
                                                         {"+10d", "2026-12-31"},
                                                         {"+3s", "2027-01-11"},
                                                         {"+2m", "2027-02-21"},
                                                         {"+1a", "2027-12-21"},
                                                         {"31/12", "2026-12-31"},
                                                         {"1 março", "2027-03-01"},
                                                         {"29/02", "2028-02-29"}};
    for (const auto& [typed, expected] : cases) {
        const auto d = Date::parse(typed, today);
        CHECK(d.has_value());
        if (d) EQUAL(d->iso(), std::string(expected));
    }
    for (const char* wrong : {"", "31/02/2027", "abc", "32/01", "2027-13-01", "+", "+99999999d", "12"})
        CHECK(!Date::parse(wrong, today));
}

TEST(calendario) {
    EQUAL(Date::from(2026, 12, 21).weekday(), 0);
    EQUAL(Date::from(2026, 12, 21).iso_week(), 52);
    EQUAL(Date::from(2026, 12, 31).iso_week(), 53);
    EQUAL(Date::from(2027, 1, 3).iso_week(), 53);
    EQUAL(Date::from(2027, 1, 4).iso_week(), 1);
    EQUAL(Date::from(2027, 1, 31).add_months(1).iso(), std::string("2027-02-28"));
    EQUAL(Date::from(2027, 6, 30) - Date::from(2026, 12, 21), 191);
    for (int d = -50000; d < 80000; d += 37) {
        const Date x{d};
        EQUAL(Date::from(x.year(), x.month(), x.day()).days, d);
    }
    EQUAL(remaining(Date::from(2027, 6, 30), Date::from(2026, 12, 21)), std::string("191 dias, 27 semanas"));
    EQUAL(relative(Date::from(2026, 12, 18), Date::from(2026, 12, 21)), std::string("há 3 dias"));
}

TEST(horas) {
    EQUAL(parse_time("14h30").value_or(-1), 870);
    EQUAL(parse_time("9:05").value_or(-1), 545);
    EQUAL(parse_time("14h").value_or(-1), 840);
    for (const char* wrong : {"14", "25:00", "14:7", "14h60", "x"}) CHECK(!parse_time(wrong));
}

TEST(json_preserva_o_que_nao_conhece) {
    const std::string source =
        "{\n  \"id\": \"tcc\",\n  \"novo\": [\n    1,\n    true,\n    null\n  ],\n  \"título\": \"a \\\"b\\\" é\"\n}";
    EQUAL(Json::parse(source).dump(), source);
    EQUAL(Json::parse("0.00018").text(), std::string("0.00018"));
    EQUAL(Json::parse("-1.25e-9").dump(0), std::string("-1.25e-9"));
    THROWS(Json::parse("1e"));
    THROWS(Json::parse("-."));
    THROWS(Json::parse("01"));
    EQUAL(Json::parse("{\"a\":\"\\u00e9\\ud83d\\ude00\"}").str("a"), std::string("é😀"));
    for (const char* wrong : {"{", "[1,]", "{\"a\" 1}", "\"x", "nul", "{} x"}) THROWS(Json::parse(wrong));
}

TEST(caminhos_nao_escapam) {
    fixture::Temporary t;
    files::make_directories(t.path + "/base/dentro");
    CHECK(::symlink("/etc", (t.path + "/base/atalho").c_str()) == 0);
    EQUAL(files::safe(t.path + "/base", "dentro/x.org"), t.path + "/base/dentro/x.org");
    THROWS(files::safe(t.path + "/base", "../fora"));
    THROWS(files::safe(t.path + "/base", "dentro/../../fora"));
    THROWS(files::safe(t.path + "/base", "/etc/passwd"));
    THROWS(files::safe(t.path + "/base", "atalho/passwd"));
    EQUAL(files::relative("/a/b/c", "/a/d/e.bib"), std::string("../../d/e.bib"));
}

TEST(partes_inteiras) {
    EQUAL(text::fit("100 dias, 14 semanas", 20), std::string("100 dias, 14 semanas"));
    EQUAL(text::fit("100 dias, 14 semanas", 19), std::string("100 dias"));
    EQUAL(text::fit("9 abertas, 1 atrasada", 12, true), std::string("1 atrasada"));
    EQUAL(text::fit("quarta-feira", 5), std::string(""));
    EQUAL(text::fit("a", -3), std::string(""));
}

TEST(palavras_digitadas) {
    const auto join = [](std::string_view s) { return text::join(text::words(s), "|"); };
    EQUAL(join("agenda nova \"Copo d'água\" 30/06"), std::string("agenda|nova|Copo d'água|30/06"));
    EQUAL(join("Copo d'água  'dois tres' fim"), std::string("Copo|d'água|dois tres|fim"));
    EQUAL(join("aspas \"sem fim"), std::string("aspas|\"sem|fim"));
    EQUAL(join("\"a \\\"b\\\" c\""), std::string("a \"b\" c"));
    CHECK(text::words("   ").empty());
}

TEST(comandos_externos_sem_shell) {
    const auto argv = process::split_command("emacs -nw --eval '(a b)' \"c d\"");
    EQUAL(argv.size(), size_t{5});
    EQUAL(argv[3], std::string("(a b)"));
    THROWS(process::split_command("vim 'aberto"));
    EQUAL(process::capture({"printf", "%s", "$HOME; ls"}).out, std::string("$HOME; ls"));
    EQUAL(process::capture({"cat"}, {}, std::string(200000, 'x')).out.size(), size_t{200000});
    EQUAL(process::capture({"/nao/existe"}).code, 127);
}

// TUT-001: a program that takes too long, fails, is killed, writes too much, leaves a descendant holding the pipe,
// runs in a folder that does not exist, is cancelled, or does not exist ends, says how, and soon; no zombie and
// no descriptor stay behind.
TEST(subprocessos_terminam_e_dizem_como) {
    using namespace std::chrono;
    const auto descriptors = [] { return files::list("/proc/self/fd").size(); };
    const size_t before = descriptors();
    const auto quick = [](steady_clock::time_point since) { return steady_clock::now() - since < seconds(6); };

    process::Options slow;
    slow.timeout = milliseconds(300);
    auto t0 = steady_clock::now();
    const process::Output late = process::run({"sleep", "30"}, slow);
    CHECK(late.ending == process::Ending::timed_out && !late.ok() && quick(t0));
    CHECK(late.reason().find("tempo-limite") != std::string::npos);

    const process::Output failed = process::capture({"sh", "-c", "exit 3"});
    CHECK(failed.ending == process::Ending::exited && failed.code == 3 && !failed.ok());
    EQUAL(failed.reason(), std::string("terminou com o código 3"));

    const process::Output killed = process::capture({"sh", "-c", "kill -9 $$"});
    CHECK(killed.ending == process::Ending::signaled && killed.signal == 9 && !killed.ok());

    const process::Output much = process::capture({"head", "-c", "3000000", "/dev/zero"}, {}, {}, 1000);
    CHECK(much.ok() && much.truncated && much.out.size() == 1000);

    t0 = steady_clock::now();
    const process::Output parent = process::capture({"sh", "-c", "sleep 30 & echo pai"});
    CHECK(parent.ok() && text::trim(parent.out) == "pai" && quick(t0));

    const process::Output nowhere = process::capture({"true"}, {}, {}, 0, "/nao/existe/pasta");
    CHECK(nowhere.ending == process::Ending::not_started && nowhere.code == 127);
    CHECK(nowhere.reason().find("não existe") != std::string::npos);

    const process::Output missing = process::capture({"programa-que-nao-existe-em-lugar-algum"});
    CHECK(missing.ending == process::Ending::not_started && missing.code == 127);

    std::atomic<bool> stop{false};
    process::Options cancellable;
    cancellable.cancel = &stop;
    cancellable.timeout = seconds(60);
    std::thread stopper([&] {
        std::this_thread::sleep_for(milliseconds(200));
        stop = true;
    });
    t0 = steady_clock::now();
    const process::Output cancelled = process::run({"sh", "-c", "trap '' TERM; sleep 30"}, cancellable);
    stopper.join();
    CHECK(cancelled.ending == process::Ending::cancelled && quick(t0));  // SIGTERM ignored: SIGKILL follows

    // An input the program never reads, larger than a pipe holds.
    CHECK(process::capture({"true"}, {}, std::string(1 << 20, 'x')).ok());

    int status = 0;
    CHECK(::waitpid(-1, &status, WNOHANG) <= 0);  // nothing left to reap
    EQUAL(descriptors(), before);
}

// REG-TUT-001: what a program starts in a session of its own, as Bubblewrap does with the sandbox, ends with it when
// the program passes its time or is cancelled. Until 0.19.0 only the group ended: a sandbox that Bubblewrap was
// still preparing when the run was cancelled went on running, unseen (one round in five on a busy machine).
TEST(reg_tut_001_sessao_propria_encerrada) {
    using namespace std::chrono;
    if (process::which("setsid").empty() || process::which("pgrep").empty()) return;
    const std::string tag = "62." + std::to_string(::getpid());
    const auto alive = [&] { return process::capture({"pgrep", "-f", "^sleep " + tag + "$"}).code == 0; };
    process::Options limited;
    limited.timeout = milliseconds(500);
    const auto ends = [&](const std::vector<std::string>& argv) {
        const process::Output r = process::run(argv, limited);
        CHECK(r.ending == process::Ending::timed_out);
        bool gone = !alive();
        for (int i = 0; i < 100 && !gone; ++i) {
            std::this_thread::sleep_for(milliseconds(50));
            gone = !alive();
        }
        CHECK(gone);
    };
    ends({"sh", "-c", "setsid sleep " + tag + " & sleep 30"});
    // The first process of a PID namespace of its own ignores the SIGTERM sent to the group and may leave the group
    // after the leader ended, as Bubblewrap's sandbox does when the run is cancelled while it is still being
    // prepared: it is ended at once too. Where the system lets one make such a namespace.
    if (!process::which("unshare").empty() && process::capture({"unshare", "--user", "--pid", "--fork", "true"}).ok())
        ends({"sh", "-c", "unshare --user --pid --fork sh -c 'sleep 1; exec setsid sleep " + tag + "' & wait"});
}

// TUT-001: arguments arrive as written: spaces, quotes, a newline, a leading hyphen, shell metacharacters.
TEST(argumentos_chegam_literais) {
    const std::vector<std::string> words = {
        "com espaço", "\"aspas\" e 'aspas'", "linha\nnova", "-n", "--help", "$(rm -rf /)", "`id`", "*", "a;b|c&d>e<f"};
    std::vector<std::string> argv = {"printf", "%s\\0"};
    argv.insert(argv.end(), words.begin(), words.end());
    const process::Output o = process::capture(argv);
    CHECK(o.ok());
    std::vector<std::string> got;
    for (size_t at = 0; at < o.out.size();) {
        const size_t end = o.out.find('\0', at);
        got.push_back(o.out.substr(at, end - at));
        at = end + 1;
    }
    CHECK(got == words);
}

// TUT-001: Git gets no GIT_ variable of whoever runs Studium: the repository, the index and the programs it runs
// are the ones the call names.
TEST(git_sem_o_ambiente_de_quem_chama) {
    fixture::Temporary t;
    const std::string mine = t.path + "/meu", other = t.path + "/outro";
    files::make_directories(mine);
    files::make_directories(other);
    for (const std::string& r : {mine, other}) CHECK(process::git({"git", "-C", r, "init", "-q"}).ok());
    const std::vector<std::pair<const char*, std::string>> adverse = {
        {"GIT_DIR", other + "/.git"},
        {"GIT_WORK_TREE", other},
        {"GIT_INDEX_FILE", other + "/.git/index"},
        {"GIT_CONFIG_PARAMETERS", "'core.hooksPath'='" + t.path + "'"},
        {"GIT_EXTERNAL_DIFF", "false"}};
    for (const auto& [name, value] : adverse) ::setenv(name, value.c_str(), 1);
    const process::Output top = process::git({"git", "-C", mine, "rev-parse", "--show-toplevel"});
    const process::Output config = process::git({"git", "-C", mine, "config", "core.hooksPath"});
    for (const auto& [name, value] : adverse) ::unsetenv(name);
    EQUAL(text::trim(top.out), mine);
    CHECK(text::trim(config.out).empty());
    // Without the scrub, the same variables would have sent Git to the other repository.
    ::setenv("GIT_DIR", (other + "/.git").c_str(), 1);
    ::setenv("GIT_WORK_TREE", other.c_str(), 1);
    const process::Output plain = process::capture({"git", "-C", mine, "rev-parse", "--show-toplevel"});
    ::unsetenv("GIT_DIR");
    ::unsetenv("GIT_WORK_TREE");
    EQUAL(text::trim(plain.out), other);
}

// TUT-017: what Studium checks before trusting it is read strictly; every reader has bounds.
TEST(json_estrito_para_o_que_se_confere) {
    THROWS(Json::parse_strict("{\"a\": 1, \"a\": 2}"));  // a repeated key: refused, never resolved
    EQUAL(Json::parse("{\"a\": 1, \"a\": 2}").num("a"), 2LL);
    THROWS(Json::parse_strict("{\"a\": \"\xff\"}"));  // bytes that are not UTF-8
    THROWS(Json::parse("{\"a\": \"\\ud800\"}"));      // a lone surrogate, in either mode
    THROWS(Json::parse("{\"a\": \"\\udc00x\"}"));
    EQUAL(Json::parse("{\"a\": \"\\ud83d\\ude00\"}").str("a"), std::string("\xf0\x9f\x98\x80"));
    THROWS(Json::parse(std::string(70, '[') + std::string(70, ']')));  // too deep
    std::string many = "[";
    for (int i = 0; i < 600000; ++i) many += "0,";
    many += "0]";
    THROWS(Json::parse_strict(many));  // more values than a manifest has
    CHECK(Json::parse(many).items().size() == 600001);
    // Integers whole and in range; the rest gives the fallback.
    const Json n = Json::parse("{\"a\": 1.5, \"b\": 99999999999999999999, \"c\": -3, \"d\": 1e3, \"e\": 42}");
    EQUAL(n.num("a", -1), -1LL);
    EQUAL(n.num("b", -1), -1LL);
    EQUAL(n.num("c", -1), -3LL);
    EQUAL(n.num("d", -1), -1LL);
    EQUAL(n.num("e", -1), 42LL);
    // Whitespace and order do not change what is read.
    const Json x = Json::parse_strict("{ \"b\" : [1, 2],\n\"a\":\"t\" }"),
               y = Json::parse_strict("{\"a\":\"t\",\"b\":[1,2]}");
    EQUAL(x.str("a"), y.str("a"));
    EQUAL(x.find("b")->items().size(), y.find("b")->items().size());
}

// TUT-005: a read beneath a folder never passes through a link, at the end or on the way, nor leaves the folder;
// a fifo is not waited on; the containment check refuses what goes out.
TEST(caminhos_sob_a_pasta) {
    fixture::Temporary t;
    const std::string base = t.path + "/base", outside = t.path + "/fora";
    files::make_directories(base + "/a/b");
    files::make_directories(outside);
    files::write_new(base + "/a/b/dentro.txt", "dentro\n");
    files::write_new(outside + "/segredo.txt", "fora\n");
    EQUAL(files::load_beneath(base, "a/b/dentro.txt").bytes, std::string("dentro\n"));
    CHECK(::symlink((outside + "/segredo.txt").c_str(), (base + "/a/atalho.txt").c_str()) == 0);
    CHECK(::symlink(outside.c_str(), (base + "/a/pasta").c_str()) == 0);
    const files::Loaded last = files::load_beneath(base, "a/atalho.txt");
    const files::Loaded way = files::load_beneath(base, "a/pasta/segredo.txt");
    CHECK(last.status == files::Loaded::Status::not_regular && last.bytes.empty());
    CHECK(way.status == files::Loaded::Status::not_regular && way.bytes.empty());
    CHECK(files::load_beneath(base, "../fora/segredo.txt").status == files::Loaded::Status::not_regular);
    CHECK(files::load_beneath(base, "/etc/passwd").status == files::Loaded::Status::not_regular);
    // The folder on the way swapped for a link after it was checked: still refused.
    const std::string checked = files::safe(base, "a/b/dentro.txt");
    files::remove_tree(base + "/a/b");
    CHECK(::symlink(outside.c_str(), (base + "/a/b").c_str()) == 0);
    files::write_new(outside + "/dentro.txt", "trocado\n");
    CHECK(files::load_beneath(base, "a/b/dentro.txt").status == files::Loaded::Status::not_regular);
    CHECK(!checked.empty());
    THROWS(files::safe(base, "a/b/dentro.txt"));  // the link is seen by the check too
    THROWS(files::safe(base, "../fora"));
    THROWS(files::safe(base, "/etc"));
    // A fifo answers at once, as something that is not a file.
    CHECK(::mkfifo((base + "/fila").c_str(), 0600) == 0);
    CHECK(files::load_beneath(base, "fila").status == files::Loaded::Status::not_regular);
    CHECK(files::load(base + "/fila").status == files::Loaded::Status::not_regular);
}

TEST(tar_ida_e_volta) {
    const std::string long_name = "Notae/" + std::string(120, 'a') + "/fundamentação teórica.org";
    std::string t = tar::header("Notae", 0, true, 1700000000);
    const std::pair<std::string, std::string> items[] = {
        {"projeto.org", "#+TITLE: Ensaio\n"}, {long_name, std::string(1000, 'x')}, {"vazio.txt", ""}};
    for (const auto& [name, content] : items)
        t += tar::header(name, content.size(), false, 1700000000) + content + tar::padding(content.size());
    t += tar::end();
    EQUAL(t.size() % 512, size_t{0});
    for (const size_t step : {size_t{1}, size_t{7}, size_t{512}, size_t{100000}}) {
        const auto files = untar(t, step);
        EQUAL(files.size(), size_t{4});
        EQUAL(files.at("Notae"), std::string("/"));
        EQUAL(files.at(long_name), std::string(1000, 'x'));
        EQUAL(files.at("projeto.org"), std::string("#+TITLE: Ensaio\n"));
        EQUAL(files.at("vazio.txt"), std::string());
    }
    // The system tar reads what this writer writes.
    if (!process::which("tar").empty()) {
        fixture::Temporary dir;
        files::write_atomic(dir.path + "/a.tar", t);
        const auto listed =
            process::capture({"tar", "--quoting-style=literal", "-tf", dir.path + "/a.tar"}, {{"LC_ALL", "C.UTF-8"}});
        CHECK(listed.ok() && listed.out.find("fundamentação teórica.org") != std::string::npos);
    }
}

// The seeds of the fuzzer of the tar reader (tools/sementes.py) still say what they mean: three streams it takes, and
// a link, a way out of the copy and a size that does not close, which it refuses.
TEST(tar_sementes_do_fuzzing) {
    const std::string folder = std::string(STUDIUM_SOURCE) + "/tests/fuzz/sementes/tar/";
    for (const char* good : {"copia.tar", "backup.tar", "nome-longo.tar"})
        EQUAL(untar(files::read(folder + good).substr(1), 512).empty(), false);
    for (const char* bad : {"vinculo.tar", "fora.tar", "truncado.tar"})
        THROWS(untar(files::read(folder + bad).substr(1), 512));
}

// The one stream of the copies and the backups: what goes out is what was fingerprinted, or nothing goes out.
TEST(tar_fluxo_conferido) {
    fixture::Temporary dir;
    const std::string file = dir.path + "/nota.org", other = dir.path + "/outra.org";
    files::write_atomic(file, std::string(5u << 20, 'n'));  // past 4 MiB: progress also inside the file
    files::write_atomic(other, "#+TITLE: Outra\n");
    std::uint64_t size = 0;
    const std::string sha = files::sha256_of(file, &size);
    const auto entries = [&] {
        return std::vector<tar::Stream::Entry>{{"manifesto.json", {}, "{}\n", 0, {}, 0, false},
                                               {"Notae", {}, {}, 0, {}, 0, true},
                                               {"Notae/nota.org", file, {}, size, sha, 1700000000, false}};
    };
    const auto all = [](tar::Stream& s, size_t piece) {
        std::string out(piece, '\0'), got;
        for (size_t n; (n = s(out.data(), out.size())) > 0;) got.append(out.data(), n);
        return got;
    };
    std::vector<std::pair<long, long>> heard;
    tar::Stream stream(
        entries(), [](const tar::Stream::Entry& e) { throw Error(e.name + " mudou"); },
        [&](long done, long total) { heard.emplace_back(done, total); });
    const auto read = untar(all(stream, 7777), 4096);
    EQUAL(read.size(), size_t{3});
    EQUAL(read.at("manifesto.json"), std::string("{}\n"));
    EQUAL(read.at("Notae/nota.org").size(), size_t{5u << 20});
    CHECK(heard.size() >= 2 && heard.back() == std::make_pair(1L, 1L) && heard.front().first == 0);
    // The same size, other bytes: the fingerprint says so, and the stream stops.
    files::write_atomic(file, std::string(5u << 20, 'm'));
    tar::Stream changed(entries(), [](const tar::Stream::Entry& e) { throw Error(e.name + " mudou"); });
    try {
        (void)all(changed, 65536);
        check::fail(__FILE__, __LINE__, "um arquivo mudado saiu no fluxo");
    } catch (const Error& e) {
        EQUAL(std::string(e.what()), std::string("Notae/nota.org mudou"));
    }
    // Replaced by a link meanwhile: never followed.
    CHECK(::unlink(file.c_str()) == 0 && ::symlink(other.c_str(), file.c_str()) == 0);
    tar::Stream linked(entries(), [](const tar::Stream::Entry& e) { throw Error(e.name + " mudou"); });
    THROWS(all(linked, 65536));
    CHECK(files::free_space(dir.path) > 0);
}

TEST(tar_recusa_o_que_nao_e_arquivo_nem_pasta) {
    const auto with_type = [](std::string name, char type) {
        std::string h = tar::header("x", 0, false, 0);
        std::memset(h.data(), 0, 100);
        std::memcpy(h.data(), name.data(), std::min<size_t>(name.size(), 99));
        h[156] = type;
        std::memset(h.data() + 148, ' ', 8);
        unsigned sum = 0;
        for (const char c : h.substr(0, 512)) sum += static_cast<unsigned char>(c);
        std::snprintf(h.data() + 148, 8, "%06o", sum);
        h[155] = ' ';
        return h + tar::end();
    };
    THROWS(untar(with_type("atalho", '2'), 512));   // symbolic link
    THROWS(untar(with_type("duro", '1'), 512));     // hard link
    THROWS(untar(with_type("disco", '4'), 512));    // device
    THROWS(untar(with_type("../fora", '0'), 512));  // leaves the copy
    THROWS(untar(with_type("/etc/passwd", '0'), 512));
    THROWS(untar(with_type("a//b", '0'), 512));
    THROWS(untar(with_type("a/./b", '0'), 512));
    THROWS(untar(with_type("nome\x01", '0'), 512));
    THROWS(untar(with_type("\xff\xfe", '0'), 512));  // not UTF-8
    // A damaged checksum, a repeated name, a file used as a folder, and a stream cut short.
    std::string damaged = tar::header("a", 0, false, 0) + tar::end();
    damaged[0] = 'b';
    THROWS(untar(damaged, 512));
    const std::string twice = tar::header("a", 0, false, 0) + tar::header("a", 0, false, 0) + tar::end();
    THROWS(untar(twice, 512));
    const std::string under = tar::header("a", 0, false, 0) + tar::header("a/b", 0, false, 0) + tar::end();
    THROWS(untar(under, 512));
    const std::string cut = tar::header("a", 10, false, 0) + "12345";
    THROWS(untar(cut, 512));
    THROWS(untar(tar::header("a", 0, false, 0) + tar::end() + "lixo", 512));
    // Extensions this reader does not implement are refused with the reason, never read as a plain file: a GNU
    // long name, a sparse file, names in another encoding.
    THROWS(untar(with_type("././@LongLink", 'L'), 512));
    const auto pax = [](std::string records) {
        const std::string body = records;
        std::string h = tar::header("PaxHeader", body.size(), false, 0);
        h[156] = 'x';
        std::memset(h.data() + 148, ' ', 8);
        unsigned sum = 0;
        for (const char c : h.substr(0, 512)) sum += static_cast<unsigned char>(c);
        std::snprintf(h.data() + 148, 8, "%06o", sum);
        h[155] = ' ';
        return h + body + tar::padding(body.size()) + tar::header("a", 0, false, 0) + tar::end();
    };
    const auto record = [](std::string key, std::string value) {
        std::string line = " " + key + "=" + value + "\n";
        size_t n = line.size() + 1;
        while (std::to_string(n).size() + line.size() != n) ++n;
        return std::to_string(n) + line;
    };
    CHECK(untar(pax(record("comment", "ok")), 512).count("a") == 1);  // a harmless key is read past
    THROWS(untar(pax(record("GNU.sparse.map", "0,1")), 512));
    THROWS(untar(pax(record("hdrcharset", "BINARY")), 512));
    // A size that is not octal, and one beyond every limit.
    std::string letters = tar::header("a", 0, false, 0) + tar::end();
    std::memcpy(letters.data() + 124, "0000000000x", 11);
    THROWS(untar(letters, 512));
    // Limits: one file too big, too many entries.
    tar::Limits small;
    small.file = 4;
    THROWS(untar(tar::header("a", 5, false, 0) + "12345" + tar::padding(5) + tar::end(), 512, small));
    small = {};
    small.entries = 2;
    THROWS(untar(tar::header("a", 0, false, 0) + tar::header("b", 0, false, 0) + tar::header("c", 0, false, 0) +
                     tar::end(),
                 512, small));
}

TEST(sha256_por_partes) {
    const std::string data = std::string(1000, 'a') + "fim";
    for (const size_t step : {size_t{1}, size_t{63}, size_t{64}, size_t{65}, size_t{4096}}) {
        Sha256 h;
        for (size_t i = 0; i < data.size(); i += step) h.update(std::string_view(data).substr(i, step));
        EQUAL(h.hex(), sha256(data));
    }
    Sha256 empty;
    EQUAL(empty.hex(), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
}

// TUT-016: the vectors of FIPS 180-2 (appendix B) and of the NIST examples, the lengths around a block's end, every
// way of cutting a message in two, and the system's sha256sum over binary data.
TEST(sha256_vetores_conhecidos) {
    EQUAL(sha256(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    EQUAL(sha256("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    EQUAL(sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
          std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    EQUAL(sha256("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmn"
                 "opqrstnopqrstu"),
          std::string("cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1"));
    EQUAL(sha256(std::string(1000000, 'a')),
          std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    // Lengths where the padding moves to a second block.
    const std::map<size_t, std::string> lengths = {
        {55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
        {64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {65, "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"}};
    for (const auto& [n, digest] : lengths) EQUAL(sha256(std::string(n, 'a')), digest);
    // Every cut of a message into two pieces gives the same digest.
    std::string message;
    for (int i = 0; i < 130; ++i) message += static_cast<char>((i * 37 + 11) & 0xff);
    for (size_t cut = 0; cut <= message.size(); ++cut) {
        Sha256 h;
        h.update(std::string_view(message).substr(0, cut));
        h.update(std::string_view(message).substr(cut));
        EQUAL(h.hex(), sha256(message));
    }
    // A digest is read once; nothing is added after it.
    Sha256 spent;
    spent.update("abc");
    spent.hex();
    THROWS(spent.update("d"));
    THROWS(spent.hex());
    // The system's tool, over binary bytes (zeros, 0xff, every value), when it is there.
    if (!process::which("sha256sum").empty()) {
        std::string binary(1 << 20, '\0');
        for (size_t i = 0; i < binary.size(); ++i) binary[i] = static_cast<char>((i * 2654435761u) >> 13);
        const process::Output o = process::capture({"sha256sum"}, {}, binary);
        EQUAL(o.out.substr(0, 64), sha256(binary));
    }
}

TEST(filtro_em_memoria_limitada) {
    // gzip as a filter, both ways, a megabyte at a time through 64 KiB pieces.
    const std::string data = [] {
        std::string d;
        for (int i = 0; i < 200000; ++i) d += std::to_string(i * 7919 % 10007) + " ";
        return d;
    }();
    size_t fed = 0;
    std::string packed;
    const auto in = process::filter(
        {"gzip", "-n", "-c"},
        [&](char* buffer, size_t capacity) {
            const size_t n = std::min(capacity, data.size() - fed);
            std::memcpy(buffer, data.data() + fed, n);
            fed += n;
            return n;
        },
        [&](std::string_view piece) {
            packed += piece;
            return true;
        });
    CHECK(in.ok());
    CHECK(packed.size() < data.size() / 2);
    fed = 0;
    std::string back;
    const auto out = process::filter(
        {"gzip", "-d", "-c"},
        [&](char* buffer, size_t capacity) {
            const size_t n = std::min(capacity, packed.size() - fed);
            std::memcpy(buffer, packed.data() + fed, n);
            fed += n;
            return n;
        },
        [&](std::string_view piece) {
            back += piece;
            return true;
        });
    CHECK(out.ok());
    CHECK(back == data);
    // A sink that has had enough stops the program: an endless output ends here.
    size_t seen = 0;
    const auto endless = process::filter(
        {"yes"}, [](char*, size_t) { return size_t{0}; },
        [&](std::string_view piece) {
            seen += piece.size();
            return seen < 1000000;
        });
    CHECK(endless.stopped && !endless.ok());
    EQUAL(process::filter(
              {"/nao/existe"}, [](char*, size_t) { return size_t{0}; }, [](std::string_view) { return true; })
              .code,
          127);
}

TEST(json_com_muitas_chaves) {
    std::string big = "{";
    for (int i = 0; i < 200000; ++i) big += (i ? ",\"k" : "\"k") + std::to_string(i) + "\":" + std::to_string(i);
    big += ",\"k5\":\"último\"}";
    const auto start = std::chrono::steady_clock::now();
    const Json j = Json::parse(big);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
    EQUAL(j.members().size(), size_t{200000});
    EQUAL(j.str("k5"), std::string("último"));  // a repeated key keeps its place and its last value
    EQUAL(j.members()[5].first, std::string("k5"));
    THROWS(Json::parse(std::string(100, '[') + std::string(100, ']')));  // nesting has a limit
}

TEST(area_temporaria_privada) {
    fixture::Temporary home;
    std::string kept;
    {
        files::Temporary t(home.path);
        kept = t.path();
        CHECK(files::is_directory(kept));
        CHECK(text::starts_with(files::name(kept), files::temporary_prefix()));
        const auto st = files::stat(kept);
        CHECK(st && st->directory);
        files::write_atomic(t.file("dentro.txt"), "segredo");
    }
    CHECK(!files::exists(kept));  // gone with everything in it
    try {
        files::Temporary t(home.path);
        kept = t.path();
        throw Error("falhou no meio");
    } catch (const Error&) {}
    CHECK(!files::exists(kept));  // also when an exception leaves the scope
    // What a process that died left behind is collected; what a living one holds is not.
    files::make_directories(home.path + "/.studium-tmp-999999999-abcdef");
    files::make_directories(home.path + "/.studium-tmp-" + std::to_string(::getpid()) + "-vivo00");
    files::make_directories(home.path + "/.studium-alheio");
    EQUAL(files::sweep(home.path), size_t{1});
    CHECK(!files::exists(home.path + "/.studium-tmp-999999999-abcdef"));
    CHECK(files::exists(home.path + "/.studium-tmp-" + std::to_string(::getpid()) + "-vivo00"));
    CHECK(files::exists(home.path + "/.studium-alheio"));
}

TEST(remocao_nao_segue_vinculos) {
    fixture::Temporary t;
    files::make_directories(t.path + "/fora");
    files::write_atomic(t.path + "/fora/precioso.txt", "não apague");
    files::make_directories(t.path + "/lixo/sub");
    files::write_atomic(t.path + "/lixo/sub/a.txt", "a");
    CHECK(::symlink((t.path + "/fora").c_str(), (t.path + "/lixo/atalho").c_str()) == 0);
    CHECK(::symlink((t.path + "/fora").c_str(), (t.path + "/atalho-solto").c_str()) == 0);
    files::remove_tree(t.path + "/lixo");
    CHECK(!files::exists(t.path + "/lixo"));
    files::remove_tree(t.path + "/atalho-solto");  // a link given as the folder goes as a link
    CHECK(!files::exists(t.path + "/atalho-solto"));
    EQUAL(files::read(t.path + "/fora/precioso.txt"), std::string("não apague"));
}

TEST(teclas) {
    KeyDecoder d;
    std::vector<Key> k;
    d.feed("\x1b[A\x1bOP\x1b[15~\x1b[1;5C\x1b[Z\x13\x1bxé\r", k);
    EQUAL(k.size(), size_t{9});
    CHECK(k[0].is(Key::Up));
    CHECK(k[1].is(Key::F1));
    CHECK(k[2].is(Key::F5));
    CHECK(k[3].code == Key::Right && k[3].ctrl);
    CHECK(k[4].code == Key::BackTab);
    CHECK(k[5].with_ctrl('s'));
    CHECK(k[6].with_alt('x'));
    CHECK(k[7].is(U'é'));
    CHECK(k[8].is(Key::Enter));
    k.clear();
    d.feed("\x1b[", k);  // the rest arrives later
    CHECK(k.empty());
    d.feed("B", k);
    CHECK(k.size() == 1 && k[0].is(Key::Down));
    k.clear();
    d.feed("\x1b[200~duas\nlinhas\x1b[201~", k);
    CHECK(k.size() == 1 && k[0].code == Key::Paste);
    if (!k.empty()) EQUAL(k[0].text, std::string("duas\nlinhas"));
    k.clear();
    d.feed("\x1b[<0;11;5M", k);
    CHECK(k.size() == 1 && k[0].code == Key::Click && k[0].x == 10 && k[0].y == 4);
}

// ORD-012: CSV read and written as RFC 4180 has it. The raw mode keeps every value; the spreadsheet mode changes
// only the text a spreadsheet would run as a formula, and says how many; a malformed file names its line.
TEST(ord_012_csv_de_ida_e_volta) {
    const csv::Rows hard = {
        {"metrica", "valor", "observação"},
        {"atraso, médio", "-3.5", "aspas \"duplas\" aqui"},
        {"=SOMA(A1:A9)", "+2", "linha\nquebrada"},
        {"@usuario", "-1e-3", ""},
        {"-texto", "1,5", "\tcom tabulação"},
        {"crlf\r\ndentro", "+", "ação ñ 中文 😀"},
        {"", "", "fim"},
    };
    for (const bool crlf : {true, false})
        for (const char separator : {',', ';', '\t'}) {
            csv::Writing how;
            how.crlf = crlf;
            how.separator = separator;
            const csv::Written raw = csv::write(hard, how);
            EQUAL(raw.neutralized, 0);
            EQUAL(raw.risky, 5);  // =SOMA, @usuario, -texto, \tcom and "+": numbers are not
            csv::Reading back;
            back.separator = separator;
            CHECK(csv::parse(raw.text, back) == hard);
        }
    // Written with the comma, read back without saying the separator. Found by the fuzzer: a header whose fields
    // hold semicolons and tabs, and a field that starts with a BOM, read back the same.
    CHECK(csv::parse(csv::write(hard).text) == hard);
    const csv::Rows tricky = {{"a;b;c", "d\te\tf", "g"}, {"\xef\xbb\xbf", "x", "y"}};
    CHECK(csv::parse(csv::write(tricky).text) == tricky);
    CHECK(csv::parse(csv::write({{"\xef\xbb\xbf"}}).text) == (csv::Rows{{"\xef\xbb\xbf"}}));
    EQUAL(csv::write({{"a,b", "c\"d"}}).text, std::string("\"a,b\",\"c\"\"d\"\r\n"));
    EQUAL(csv::write({{""}, {"x"}}).text, std::string("\"\"\r\nx\r\n"));  // an empty field is no blank line

    // For a spreadsheet: a ' in front of each text that looks like a formula, numbers untouched, a BOM.
    csv::Writing sheet;
    sheet.spreadsheet = true;
    const csv::Written s = csv::write(hard, sheet);
    EQUAL(s.neutralized, 5);
    CHECK(text::starts_with(s.text, "\xef\xbb\xbf"));
    const csv::Rows seen = csv::parse(s.text);
    EQUAL(seen[2][0], std::string("'=SOMA(A1:A9)"));
    EQUAL(seen[2][1], std::string("+2"));
    EQUAL(seen[1][1], std::string("-3.5"));
    EQUAL(seen[3][0], std::string("'@usuario"));
    EQUAL(seen[3][1], std::string("-1e-3"));
    EQUAL(seen[4][0], std::string("'-texto"));
    EQUAL(seen[5][1], std::string("'+"));
    for (const std::string_view n : {"-3", "+2,5", "1.5e-3", "-0", "10"})
        CHECK(csv::number(n) && !csv::formula_like(n));
    for (const std::string_view f : {"=1+1", "+A1", "-A1", "@SUM(A1)", "\tx", "\rx", "-", "1e"})
        CHECK(!csv::number(f) || f == "1e");
    CHECK(csv::formula_like("-") && !csv::formula_like("texto") && !csv::formula_like(""));

    // LF, CRLF, blank lines and the BOM; the semicolon of a Brazilian spreadsheet found in the header.
    CHECK(csv::parse("a;b\r\n1;2\r\n\r\n") == (csv::Rows{{"a", "b"}, {"1", "2"}}));
    CHECK(csv::parse("\xef\xbb\xbf"
                     "a,b\n1,2") == (csv::Rows{{"a", "b"}, {"1", "2"}}));
    EQUAL(csv::separator_of("a\tb\tc\n"), '\t');

    // Malformed: the line is said, nothing is guessed.
    const auto error = [](std::string_view raw) {
        try {
            csv::parse(raw);
        } catch (const Error& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    EQUAL(error("a,b\n1,2,3\n"), std::string("CSV, linha 2: 3 colunas, e a primeira linha tem 2."));
    EQUAL(error("a,b\n\"1,2\n3,4\n"), std::string("CSV, linha 2: aspas abertas e nunca fechadas."));
    EQUAL(error("a,b\n\"1\"x,2\n"), std::string("CSV, linha 2: texto depois das aspas que fecham um campo."));
    EQUAL(error("a,b\n1\"2,3\n"), std::string("CSV, linha 2: aspas no meio de um campo que não começa com elas."));
    EQUAL(error("a,b\n\"x\ny\",1\n2,3,4\n"), std::string("CSV, linha 4: 3 colunas, e a primeira linha tem 2."));
    csv::Reading small;
    small.max_rows = 2;
    THROWS(csv::parse("a\n1\n2\n", small));
}

// ORD-009: a terminal sequence written in a file leaves nothing on the screen; accents, combining marks, wide
// characters and emoji keep their width, and nothing cuts them in half.
TEST(ord_009_texto_na_tela) {
    EQUAL(text::printable("a\x1b[31mvermelho\x1b[0m b"), std::string("avermelho b"));
    EQUAL(text::printable("\x1b]0;título trocado\x07texto"), std::string("texto"));
    EQUAL(text::printable("\x1b]8;;http://exemplo.invalid\x1b\\link\x1b]8;;\x1b\\"), std::string("link"));
    EQUAL(text::printable("\x1bPq#0;2;0;0;0\x1b\\fim"), std::string("fim"));
    EQUAL(text::printable("\xc2\x9b"
                          "2Jlimpo"),
          std::string("limpo"));  // the CSI of C1
    EQUAL(text::printable("um\x07"
                          "dois\x08tres"),
          std::string("um dois tres"));
    EQUAL(text::printable("\x1b["
                          "31"),
          std::string(""));  // cut in the middle: nothing of it passes
    EQUAL(text::printable("ação 中文 😀 e\xcc\x81"), std::string("ação 中文 😀 e\xcc\x81"));
    EQUAL(text::printable("inválido \xff\xfe fim").find('\xff'), std::string::npos);
    EQUAL(text::width("e\xcc\x81"), 1);  // e and a combining acute: one column
    EQUAL(text::width("é"), 1);
    EQUAL(text::width("中文"), 4);
    EQUAL(text::width("😀"), 2);
    // Clipped, a base keeps its mark, and a wide character is never cut in half.
    EQUAL(text::clip("e\xcc\x81"
                     "e\xcc\x81"
                     "e\xcc\x81",
                     2),
          std::string("e\xcc\x81…"));
    CHECK(text::width(text::clip("中文中文", 5)) <= 5);
    EQUAL(text::clip("中文中文", 5), std::string("中文…"));
}

// ORD-009: civil dates are days, with no time zone: a deadline stays on its day in any zone; leap years, turns of
// month and year and the days of a change of the clock (DST) give the days of the calendar.
TEST(ord_009_datas_civis) {
    CHECK(Date::valid(2028, 2, 29) && !Date::valid(2027, 2, 29) && !Date::valid(2100, 2, 29) &&
          Date::valid(2000, 2, 29));
    const Date today = Date::from(2027, 3, 22);
    CHECK(Date::parse("29/02/2028", today) && Date::parse("29/02/2028", today)->iso() == "2028-02-29");
    CHECK(!Date::parse("29/02/2027", today));
    EQUAL((Date::from(2027, 12, 31) + 1).iso(), std::string("2028-01-01"));
    EQUAL(Date::from(2028, 3, 1) - Date::from(2028, 2, 1), 29);
    EQUAL(Date::from(2027, 1, 31).add_months(1).iso(), std::string("2027-02-28"));
    // A day of the change of the clock is still one day: the days of a date never depend on the zone.
    const char* saved = std::getenv("TZ");
    const std::string before = saved ? saved : "";
    for (const char* zone : {"America/Sao_Paulo", "Europe/Lisbon", "UTC+3"}) {
        ::setenv("TZ", zone, 1);
        ::tzset();
        EQUAL(Date::from(2018, 11, 5) - Date::from(2018, 11, 3), 2);  // DST began on the 4th in Brazil
        EQUAL(Date::from(2027, 3, 29) - Date::from(2027, 3, 27), 2);  // and on the 28th in Portugal
        EQUAL(Date::parse("30/06/2027", today)->iso(), std::string("2027-06-30"));
    }
    // An instant becomes the day of the zone it is read in, at noon nothing changes across zones near Brazil.
    ::setenv("TZ", "America/Sao_Paulo", 1);
    ::tzset();
    EQUAL(Moment::from_unix(1541332800).date.iso(), std::string("2018-11-04"));  // 2018-11-04 12:00 UTC
    if (before.empty())
        ::unsetenv("TZ");
    else
        ::setenv("TZ", before.c_str(), 1);
    ::tzset();
}

// UX-002: what each terminal sends for the keys; a sequence cut in two arrives whole; an Esc alone is Esc only
// when nothing follows it; a paste is one key; UTF-8 split across reads is one letter.
TEST(ux_002_sequencias_de_teclas) {
    KeyDecoder d;
    std::vector<Key> k;
    // F1 to F4 by SS3 and by CSI; F5 to F12 by CSI with a tilde.
    d.feed("\x1bOP\x1bOQ\x1bOR\x1bOS\x1b[11~\x1b[12~\x1b[13~\x1b[14~", k);
    d.feed("\x1b[15~\x1b[17~\x1b[18~\x1b[19~\x1b[20~\x1b[21~\x1b[23~\x1b[24~", k);
    EQUAL(k.size(), size_t{16});
    const Key::Code f[] = {Key::F1, Key::F2, Key::F3, Key::F4, Key::F1, Key::F2,  Key::F3,  Key::F4,
                           Key::F5, Key::F6, Key::F7, Key::F8, Key::F9, Key::F10, Key::F11, Key::F12};
    for (size_t i = 0; i < k.size() && i < 16; ++i) CHECK(k[i].code == f[i]);
    k.clear();
    // Modifiers: Ctrl+letter, Alt+letter, Ctrl+arrow, Shift+Tab.
    d.feed("\x0f\x1bk\x1b[1;5A\x1b[Z", k);
    CHECK(k.size() == 4 && k[0].with_ctrl('o') && k[1].with_alt('k') && k[2].code == Key::Up && k[2].ctrl &&
          k[3].code == Key::BackTab);
    k.clear();
    // Cut in two reads: nothing until the end arrives.
    d.feed("\x1b[1", k);
    d.feed("5", k);
    CHECK(k.empty() && d.pending());
    d.feed("~", k);
    CHECK(k.size() == 1 && k[0].is(Key::F5));
    k.clear();
    // Esc alone: pending until the wait is over.
    d.feed("\x1b", k);
    CHECK(k.empty() && d.pending());
    d.feed({}, k, true);
    CHECK(k.size() == 1 && k[0].is(Key::Escape));
    k.clear();
    // UTF-8 split across reads.
    d.feed("\xc3", k);
    d.feed("\xa7", k);
    CHECK(k.size() == 1 && k[0].is(U'ç'));
    k.clear();
    // A paste with keys inside is text, not keys.
    d.feed("\x1b[200~q\x1b[A:sair\x1b[201~", k);
    CHECK(k.size() == 1 && k[0].code == Key::Paste && k[0].text == "q\x1b[A:sair");
}

int main(int argc, char** argv) { return check::run(argc, argv); }
