#include <chrono>
#include <cstring>
#include <map>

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

int main(int argc, char** argv) { return check::run(argc, argv); }
