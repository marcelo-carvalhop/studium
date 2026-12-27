#include <algorithm>
#include "check.hpp"
#include "fixture.hpp"
#include "core/scriptorium.hpp"
#include "core/promocao.hpp"
#include "core/edicoes.hpp"
#include "core/notae.hpp"
#include "core/bibliotheca.hpp"
#include "base/sha256.hpp"
#include "core/genres.hpp"
#include "core/perfis.hpp"
#include "core/origem.hpp"
#include "base/process.hpp"
#include "core/conhecimento.hpp"
using namespace studium;
using namespace studium::scriptorium;
using namespace std::string_literals;
using fixture::Screen;
using fixture::Space;
namespace {
Result cmd(Space& s, std::string_view name, std::vector<std::string> words = {},
           std::map<std::string, std::string, std::less<>> options = {}) {
    Context c{s.ws, "tcc", false};
    for (auto& x : studium::commands())
        if (x.name == name) return x.run(c, Arguments{words, options});
    throw Error("Comando não encontrado");
}
const std::string file = "Scriptorium/artigo.org";
void seed(Space& s) {
    s.simple();
    auto root = s.ws.project_path("tcc");
    files::make_directories(root + "/Scriptorium/figuras");
    std::string png("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR\0\0\x07\x80\0\0\x04\x38", 24);
    files::write_new(root + "/Scriptorium/figuras/rede.png", png);
    files::write_new(root + "/Scriptorium/figuras/rede.svg", "<svg viewBox='0 0 900 600'></svg>");
    files::write_new(root + "/Notae/tabelas.org",
                     "#+NAME: dados\n| A | B |\n|---+---|\n| 1 | 2 |\n\n#+BEGIN_COMMENT\nSEGREDO\n#+END_COMMENT\n");
    files::write_new(
        root + "/" + file,
        "#+TITLE: Artigo\n#+TAGS: interna\n#+STATUS: privado\n\nIntrodução @silva2024. Ver [[fig:rede]].\n\n#+TRANSCLUIR: Notae/tabelas.org#dados\n\n#+CAPTION: Rede\n#+LABEL: fig:rede\n#+ATTR_STUDIUM: :caderno-linhas 8 :fonte @silva2024\n[[file:figuras/rede.png]]\n\n#+LABEL: fig:svg\n[[file:figuras/rede.svg]]\n\n#+BEGIN_SRC python\n    print(42)\n#+END_SRC\n\n* Interno :noexport:\nNão publicar.\n* Discussão\nConclusão.\n");
}
}  // namespace
TEST(compilacao_figuras_e_privacidade) {
    Space s;
    seed(s);
    auto m = compile(s.ws, "tcc", file);
    CHECK(!m.error);
    EQUAL(m.figures, 2);
    bool table = false, png = false, svg = false, code = false;
    for (auto& b : m.blocks) {
        CHECK(b.content.find("SEGREDO") == std::string::npos);
        CHECK(b.content.find("Não publicar") == std::string::npos);
        if (b.kind == Kind::Table) {
            table = true;
            EQUAL(b.rows, 2);
            EQUAL(b.cols, 2);
            EQUAL(b.origin.path, std::string("Notae/tabelas.org"));
            EQUAL(b.origin.line, 2);
        }
        if (b.kind == Kind::Figure && b.figure.format == "PNG") {
            png = true;
            EQUAL(b.figure.width, 1920);
            EQUAL(b.figure.height, 1080);
            EQUAL(b.figure.lines, 8);
        }
        if (b.kind == Kind::Figure && b.figure.format == "SVG") {
            svg = true;
            EQUAL(b.figure.width, 900);
            EQUAL(b.figure.height, 600);
        }
        if (b.kind == Kind::Code) {
            code = true;
            CHECK(b.content.find("    print") != std::string::npos);
        }
    }
    CHECK(table && png && svg && code);
    cmd(s, "scriptorium exportar", {file});
    auto out = files::read(s.ws.project_path("tcc") + "/Scriptorium/Exportacoes/artigo.org");
    CHECK(out.find("SEGREDO") == std::string::npos);
    CHECK(out.find("#+TAGS") == std::string::npos);
    CHECK(out.find("../figuras/rede.png") != std::string::npos);
}
TEST(paginacao_persistencia_e_retomada) {
    Space s;
    seed(s);
    auto m = compile(s.ws, "tcc", file);
    auto pages = paginate(m, {"B5", 28, 4});
    CHECK(pages.size() > 1);
    for (auto& page : pages) {
        int total = 0;
        for (auto& b : page) total += b.weight;
        CHECK(total <= 28);
    }
    cmd(s, "scriptorium transcricao", {file}, {{"caderno", "B5"}});
    auto pr = progress(s.ws, "tcc", file);
    EQUAL(pr.format, std::string("B5"));
    cmd(s, "scriptorium transcricao", {file}, {{"acao", "avancar"}});
    pr = progress(s.ws, "tcc", file);
    CHECK(!pr.done.empty());
    EQUAL(pr.index, 1);
    Screen s1(s.ws, 120, 36, "tcc/transcricao/" + file);
    EQUAL(s1.code(), 144);
    CHECK(s1.shows("TRANSCRIÇÃO B5"));
    s1.press({"v"});
    CHECK(progress(s.ws, "tcc", file).done.size() >= pr.done.size());
    s1.press({"m"});
    EQUAL(progress(s.ws, "tcc", file).format, std::string("A4"));
    Screen s2(s.ws, 120, 36, "tcc/Scriptorium/artigo.org");
    EQUAL(s2.code(), 145);
    CHECK(s2.shows("Figura 01"));
    s2.press({"c"});
    EQUAL(s2.code(), 144);
}
TEST(ciclo_ausencia_e_retirada) {
    Space s;
    seed(s);
    auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/ciclo.org", "#+TRANSCLUIR: Scriptorium/ciclo.org\n");
    CHECK(compile(s.ws, "tcc", "Scriptorium/ciclo.org").error);
    THROWS(cmd(s, "scriptorium exportar", {"Scriptorium/ciclo.org"}));
    files::remove_file(root + "/Scriptorium/figuras/rede.png");
    CHECK(compile(s.ws, "tcc", file).error);
    THROWS(cmd(s, "scriptorium remover", {file}));
    cmd(s, "scriptorium remover", {file}, {{"confirmar", "sim"}});
    CHECK(files::is_file(root + "/Scriptorium/Retiradas/artigo.org"));
    cmd(s, "scriptorium restaurar", {file});
    CHECK(files::is_file(root + "/" + file));
}
TEST(formulario_ordem_e_ajuda) {
    Space s;
    seed(s);
    Screen screen(s.ws, 120, 36, "tcc/scriptorium");
    screen.press({"n"});
    EQUAL(screen.code(), 141);
    CHECK(screen.shows("Obra") && screen.shows("onde a forma do texto pede"));
    // From the texts, a new one goes into the main work, and the composition opens on it.
    screen.type("Nova seção").press({"ctrl+s"});
    EQUAL(screen.code(), 143);
    CHECK(files::is_file(s.ws.project_path("tcc") + "/Scriptorium/nova-secao.org"));
    CHECK(screen.shows("Nova seção") && screen.shows("Na obra: Scriptorium/nova-secao.org"));
    const auto in = [&](const std::string& path) {
        for (const auto& sec : work(s.ws, "tcc").sections)
            if (sec.path == path) return sec.included;
        return false;
    };
    CHECK(in("Scriptorium/nova-secao.org"));
    // "nenhuma" leaves it only in the Scriptorium, as the shell does without --obra; the reader opens it.
    screen.press({"F3"});  // the composition opens over the texts, as M does
    EQUAL(screen.code(), 140);
    screen.press({"n"}).type("Avulsa").press({"tab", "tab", "left", "ctrl+s"});
    EQUAL(screen.code(), 145);
    CHECK(files::is_file(s.ws.project_path("tcc") + "/Scriptorium/avulsa.org") && !in("Scriptorium/avulsa.org"));
    cmd(s, "scriptorium nova", {"Primeira"}, {{"posicao", "1"}});
    EQUAL(list(s.ws, "tcc").front().title, std::string("Primeira"));
    screen.press({"F1"});
    EQUAL(screen.code(), 91);  // the help of the screen; F1 again, the reference (STU090)
}
TEST(bloco_nomeado_longo_e_configuracao) {
    Space s;
    seed(s);
    auto root = s.ws.project_path("tcc");
    files::write_new(
        root + "/Notae/codigos.org",
        "#+NAME: codigo\n#+BEGIN_SRC python\n    a = 1\n\n    b = 2\n#+END_SRC\n\n#+NAME: outro\nNão incluir.\n");
    files::write_new(root + "/Scriptorium/codigo.org", "#+TRANSCLUIR: Notae/codigos.org#codigo\n");
    auto m = compile(s.ws, "tcc", "Scriptorium/codigo.org");
    CHECK(!m.error);
    EQUAL(m.blocks.size(), size_t{1});
    CHECK(m.blocks[0].content.find("    b = 2") != std::string::npos);
    CHECK(m.blocks[0].content.find("Não incluir") == std::string::npos);
    EQUAL(m.blocks[0].origin.line, 2);
    files::make_directories(root + "/.studium");
    files::write_new(root + "/.studium/config", "caderno=B5\nB5_palavras=300\nB5_linhas=25\n");
    auto f = format(s.ws, "tcc");
    EQUAL(f.name, std::string("B5"));
    EQUAL(f.words, 300);
    EQUAL(f.lines, 25);
    files::write_new(root + "/Notae/privada.org", "#+BEGIN_COMMENT\n#+NAME: secreto\nNÃO EXPOR\n#+END_COMMENT\n");
    files::write_new(root + "/Scriptorium/privada.org", "#+TRANSCLUIR: Notae/privada.org#secreto\n");
    m = compile(s.ws, "tcc", "Scriptorium/privada.org");
    CHECK(m.error);
    for (auto& b : m.blocks) CHECK(b.content.find("NÃO EXPOR") == std::string::npos);
}
TEST(formatos_de_texto) {
    using namespace studium::genres;
    // Every name a person may use finds its form; an unknown one finds none.
    EQUAL(std::string(find("capítulo de artigo")->key), std::string("secao"));
    EQUAL(std::string(find("abstract")->key), std::string("resumo"));
    EQUAL(std::string(find("Poesia")->key), std::string("poema"));
    CHECK(!find("romance"));
    const std::string raw = "# -*- org -*-\n#+TITLE: Canção\n#+ORDEM: 3\n\n#+BEGIN_VERSE\nverso\n#+END_VERSE\n";
    const Header h = read_header(raw);
    EQUAL(h.title, std::string("Canção"));
    EQUAL(h.title_line, 2);
    EQUAL(h.body_line, 4);  // the comment and the keywords are the header; the verse block is text
    // What a form counts beyond words: verses and stanzas inside VERSE blocks, or the whole body of a poem
    // written without the block; scenes are what the dashes separate.
    const Measure poem = measure("#+TITLE: P\n#+STUDIUM_FORMATO: poema\n\n#+BEGIN_VERSE\num\ndois\n\ntrês\n"
                                 "#+END_VERSE\n\nNota fora do poema.\n");
    EQUAL(poem.verses, 3L);
    EQUAL(poem.stanzas, 2L);
    const Measure bare = measure("#+STUDIUM_FORMATO: poema\n\num\ndois\n\n* Parte\ntrês\n");
    EQUAL(bare.verses, 3L);
    EQUAL(bare.stanzas, 2L);
    EQUAL(measure_text(*find("poema"), poem, 4), std::string("3 versos em 2 estrofes"));
    const Measure tale = measure("#+STUDIUM_FORMATO: conto\n\nUm.\n\n-----\n\nDois.\n\n-----\nTrês.\n");
    EQUAL(measure_text(*find("conto"), tale, 3), std::string("3 cenas"));
    EQUAL(measure_text(*find("ensaio"), tale, 3), std::string());
    // A keyword is changed in place, added after the title, removed when empty; nothing else moves.
    const std::string once = set_keyword(raw, "STUDIUM_FORMATO", "poema");
    EQUAL(
        once,
        std::string(
            "# -*- org -*-\n#+TITLE: Canção\n#+STUDIUM_FORMATO: poema\n#+ORDEM: 3\n\n#+BEGIN_VERSE\nverso\n#+END_VERSE\n"));
    EQUAL(set_keyword(once, "STUDIUM_FORMATO", "conto").find("#+STUDIUM_FORMATO: conto"),
          once.find("#+STUDIUM_FORMATO: poema"));
    EQUAL(set_keyword(once, "STUDIUM_FORMATO", ""), raw);
    // NBR 6028: the length by the kind of work, one paragraph, keywords separated by semicolons.
    EQUAL(abstract_range("artigo").high, 250);
    EQUAL(abstract_range("dissertacao").low, 150);
    std::string text = "#+TITLE: Resumo\n\n";
    for (int i = 0; i < 120; ++i) text += "palavra ";
    text += "\n\nOutro parágrafo.\n\nPalavras-chave: tempo. relógio. rede.\n";
    const auto findings = abstract_findings(text, "tcc");
    EQUAL(findings.size(), size_t{3});
    CHECK(findings[0].find("122 palavras") != std::string::npos);
    CHECK(findings[1].find("2 parágrafos") != std::string::npos);
    CHECK(findings[2].find("ponto e vírgula") != std::string::npos);
}

TEST(poema_conto_e_estado) {
    Space s;
    s.simple();
    cmd(s, "scriptorium nova", {"Canção do exílio"}, {{"formato", "poema"}});
    cmd(s, "scriptorium nova", {"A cartomante"}, {{"formato", "conto"}});
    THROWS(cmd(s, "scriptorium nova", {"Outro"}, {{"formato", "romance"}}));
    const auto root = s.ws.project_path("tcc");
    const std::string poem = root + "/Scriptorium/cancao-do-exilio.org";
    std::string raw = files::read(poem);
    CHECK(raw.find("#+STUDIUM_FORMATO: poema\n\n#+BEGIN_VERSE") != std::string::npos);
    files::write_atomic(poem, raw.substr(0, raw.find("#+BEGIN_VERSE")) +
                                  "Minha terra tem palmeiras\nonde canta o sabiá.\n\nAs aves que aqui gorjeiam\n"
                                  "não gorjeiam como lá.\n");
    // Without a verse block, each paragraph of a poem is a stanza that keeps its lines.
    auto m = compile(s.ws, "tcc", "Scriptorium/cancao-do-exilio.org");
    EQUAL(m.genre, std::string("poema"));
    EQUAL(m.verses, 4);
    EQUAL(m.stanzas, 2);
    CHECK(m.blocks.front().kind == Kind::Verse);
    CHECK(m.blocks.front().content.find("Minha terra tem palmeiras\nonde canta") != std::string::npos);
    const std::string story = root + "/Scriptorium/a-cartomante.org";
    files::write_atomic(story, files::read(story) + "Hamlet observa.\n\n-----\n\nRita entra.\n");
    m = compile(s.ws, "tcc", "Scriptorium/a-cartomante.org");
    EQUAL(m.rules, 1);  // two scenes
    cmd(s, "scriptorium estado", {"Scriptorium/a-cartomante.org", "pronto"});
    CHECK(files::read(story).find("#+STUDIUM_ESTADO: pronto") != std::string::npos);
    EQUAL(compile(s.ws, "tcc", "Scriptorium/a-cartomante.org").state, std::string("pronto"));
    cmd(s, "scriptorium estado", {"Scriptorium/a-cartomante.org", "rascunho"});
    CHECK(files::read(story).find("STUDIUM_ESTADO") == std::string::npos);
    cmd(s, "scriptorium formato", {"Scriptorium/a-cartomante.org", "ensaio"});
    EQUAL(compile(s.ws, "tcc", "Scriptorium/a-cartomante.org").genre, std::string("ensaio"));
    THROWS(cmd(s, "scriptorium estado", {"Scriptorium/a-cartomante.org", "quase"}));
}

TEST(composicao_final_de_chamadas) {
    Space s;
    s.simple();
    cmd(s, "scriptorium nova", {"Introdução"}, {{"formato", "capitulo"}});
    cmd(s, "scriptorium nova", {"Conclusão"}, {{"formato", "conclusao"}});
    cmd(s, "scriptorium nova", {"Resumo"}, {{"formato", "resumo"}});
    cmd(s, "scriptorium nova", {"Metodologia"}, {{"formato", "capitulo"}});
    // The form decides where a new text goes: the abstract opens the work, a chapter goes before the conclusion.
    std::vector<std::string> order;
    for (const Manuscript& m : list(s.ws, "tcc")) order.push_back(files::stem(m.path));
    CHECK((order == std::vector<std::string>{"resumo", "introducao", "metodologia", "conclusao"}));
    const auto root = s.ws.project_path("tcc");
    files::remove_file(root + "/Scriptorium/metodologia.org");
    // A composition of version 0.7: a list of links, still read.
    files::make_directories(root + "/Scriptorium/Estrutura");
    files::write_atomic(root + "/Scriptorium/Estrutura/manuscrito.org",
                        "#+TITLE: Composição do manuscrito principal\n\n- [[file:../introducao.org]]\n"
                        "- [[file:../resumo.org]]\n");
    Work w = work(s.ws, "tcc");
    CHECK(w.legacy);
    EQUAL(w.sections.size(), size_t{3});
    CHECK(w.sections[0].included && w.sections[1].included && !w.sections[2].included);
    auto findings = audit(s.ws, "tcc", w);
    const auto said = [&](std::string_view what) {
        return std::any_of(findings.begin(), findings.end(),
                           [&](const Finding& f) { return f.detail.find(what) != std::string::npos; });
    };
    CHECK(said("versão anterior"));
    CHECK(said("Resumo depois do corpo da obra"));
    CHECK(said("textos ainda não estão prontos"));
    // Ordering and inclusion rewrite the file as calls only: Emacs and Pandoc export it as it is.
    cmd(s, "scriptorium compoe", {"Scriptorium/resumo.org"}, {{"acao", "subir"}});
    cmd(s, "scriptorium compoe", {"Scriptorium/conclusao.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao intitula", {"Memórias do barramento"});
    const std::string text = files::read(root + "/Scriptorium/Estrutura/manuscrito.org");
    CHECK(text.find("#+TITLE: Memórias do barramento\n") == 0);
    // The abstract and the references are unnumbered, as NBR 14724 asks; the chapters are numbered.
    const size_t a =
        text.find("* Resumo\n:PROPERTIES:\n:UNNUMBERED: t\n:END:\n#+INCLUDE: \"../resumo.org\" :lines \"4-\"");
    const size_t b = text.find("* Introdução\n#+INCLUDE: \"../introducao.org\" :lines \"4-\" :minlevel 2");
    const size_t c = text.find("* Conclusão\n#+INCLUDE: \"../conclusao.org\"");
    CHECK(a != std::string::npos && b != std::string::npos && c != std::string::npos);
    CHECK(a < b && b < c);
    CHECK(text.find("[[file:") == std::string::npos);
    w = work(s.ws, "tcc");
    CHECK(w.written && w.current && !w.legacy);
    EQUAL(w.title, std::string("Memórias do barramento"));
    EQUAL(compile(s.ws, "tcc", "@principal").title, std::string("Memórias do barramento"));
    // A header that changes leaves the calls behind until they are written again.
    const std::string intro = root + "/Scriptorium/introducao.org";
    files::write_atomic(intro, "# capítulo\n" + files::read(intro));
    w = work(s.ws, "tcc");
    CHECK(!w.current);
    findings = audit(s.ws, "tcc", w);
    CHECK(said("Chamadas desatualizadas"));
    cmd(s, "scriptorium composicao grava");
    CHECK(files::read(root + "/Scriptorium/Estrutura/manuscrito.org").find("\"../introducao.org\" :lines \"5-\"") !=
          std::string::npos);
    CHECK(work(s.ws, "tcc").current);
}

TEST(varias_obras_dos_mesmos_textos) {
    Space s;
    s.simple_legacy();
    cmd(s, "scriptorium nova", {"Introdução"}, {{"formato", "capitulo"}});
    cmd(s, "scriptorium nova", {"Método"}, {{"formato", "secao"}});
    cmd(s, "scriptorium nova", {"Resumo"}, {{"formato", "resumo"}});
    cmd(s, "scriptorium composicao grava");
    // An article beside the book: the same texts, another file of calls, another order and another audit.
    const Result made =
        cmd(s, "scriptorium composicao nova", {"Ordem lógica em CAN FD"}, {{"tipo", "artigo"}, {"de", "manuscrito"}});
    CHECK(made.message.find("Scriptorium/Estrutura/ordem-logica-em-can-fd.org") != std::string::npos);
    const auto slugs = work_slugs(s.ws, "tcc");
    CHECK((slugs == std::vector<std::string>{"manuscrito", "ordem-logica-em-can-fd"}));
    Work article = work(s.ws, "tcc", "ordem-logica-em-can-fd");
    EQUAL(article.kind, std::string("artigo"));
    EQUAL(article.title, std::string("Ordem lógica em CAN FD"));
    const auto said = [](const std::vector<Finding>& all, std::string_view what) {
        return std::any_of(all.begin(), all.end(),
                           [&](const Finding& f) { return f.detail.find(what) != std::string::npos; });
    };
    CHECK(said(audit(s.ws, "tcc", article), "Capítulo de livro num artigo"));
    CHECK(!said(audit(s.ws, "tcc", work(s.ws, "tcc")), "num artigo"));
    // Leaving a text out of the article leaves the book as it was.
    cmd(s, "scriptorium compoe", {"Scriptorium/introducao.org"},
        {{"acao", "excluir"}, {"obra", "ordem-logica-em-can-fd"}});
    const auto included = [](const Work& w) {
        long n = 0;
        for (const Section& x : w.sections) n += x.included;
        return n;
    };
    EQUAL(included(work(s.ws, "tcc", "ordem-logica-em-can-fd")), 2L);
    EQUAL(included(work(s.ws, "tcc")), 3L);
    CHECK(!said(audit(s.ws, "tcc", work(s.ws, "tcc", "ordem-logica-em-can-fd")), "Capítulo de livro num artigo"));
    // Each work reads and exports as itself.
    EQUAL(compile(s.ws, "tcc", "@ordem-logica-em-can-fd").title, std::string("Ordem lógica em CAN FD"));
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"obra", "ordem-logica-em-can-fd"}});
    CHECK(files::is_file(s.ws.project_path("tcc") + "/Scriptorium/Exportacoes/ordem-logica-em-can-fd.org"));
    THROWS(cmd(s, "scriptorium composicao grava", {}, {{"obra", "nao-existe"}}));
    // The main work cannot be retired; another one goes to Retiradas, and the texts stay.
    THROWS(cmd(s, "scriptorium composicao retira", {}, {{"obra", "manuscrito"}, {"confirmar", "sim"}}));
    THROWS(cmd(s, "scriptorium composicao retira", {}, {{"obra", "ordem-logica-em-can-fd"}}));  // asks first
    cmd(s, "scriptorium composicao retira", {}, {{"obra", "ordem-logica-em-can-fd"}, {"confirmar", "sim"}});
    EQUAL(work_slugs(s.ws, "tcc").size(), size_t{1});
    CHECK(files::is_file(s.ws.project_path("tcc") + "/Scriptorium/introducao.org"));
    // The panel lists them, and Enter composes the one of the line.
    cmd(s, "scriptorium composicao nova", {"Versão curta"}, {{"tipo", "artigo"}});
    Screen sc(s.ws, 100, 30, "tcc");
    sc.app.go("obras");
    EQUAL(sc.code(), 147);
    CHECK(sc.shows("Versão curta"));
    sc.press({"j", "enter"});
    EQUAL(sc.code(), 143);
    CHECK(sc.shows("Versão curta · artigo"));
}

TEST(painel_da_composicao_final) {
    Space s;
    s.simple_legacy();
    cmd(s, "scriptorium nova", {"Introdução"}, {{"formato", "capitulo"}});
    cmd(s, "scriptorium nova", {"Apêndice"});
    cmd(s, "scriptorium compoe", {"Scriptorium/apendice.org"}, {{"acao", "excluir"}});
    Screen sc(s.ws, 100, 30, "tcc");
    sc.app.go("composicao");
    EQUAL(sc.code(), 143);
    CHECK(sc.shows("COMPOSIÇÃO FINAL"));
    CHECK(sc.shows("CHAMADAS"));
    CHECK(sc.shows("DISPONÍVEIS"));
    CHECK(sc.shows("Scriptorium/Estrutura/manuscrito.org"));
    sc.press({"tab", "tab"});
    CHECK(sc.shows("DISPONÍVEIS 1/1"));
    sc.press({"i"});
    CHECK(work(s.ws, "tcc").sections[1].included);
    sc.press({"tab"});
    CHECK(sc.shows("CHAMADAS"));
}

TEST(autoria_editorial_por_obra) {
    Space s;
    s.simple_legacy();
    cmd(s, "projeto coautoria", {"Joana Lima"});
    cmd(s, "scriptorium nova", {"Introdução"});
    const auto root = s.ws.project_path("tcc");
    const auto original = files::read(root + "/.studium/origem.json");
    EQUAL(work(s.ws, "tcc").authors.size(), size_t{2});
    cmd(s, "scriptorium composicao nova", {"Artigo"}, {{"de", "manuscrito"}, {"tipo", "artigo"}});
    cmd(s, "scriptorium autoria define", {"Joana Lima", "Marina Duarte"}, {{"obra", "artigo"}});
    auto article = work(s.ws, "tcc", "artigo");
    CHECK(article.current && article.authors_explicit);
    CHECK((article.authors == std::vector<std::string>{"Joana Lima", "Marina Duarte"}));
    CHECK((work(s.ws, "tcc").authors == std::vector<std::string>{"Marina Duarte", "Joana Lima"}));
    cmd(s, "scriptorium composicao intitula", {"Outro título"}, {{"obra", "artigo"}});
    CHECK(work(s.ws, "tcc", "artigo").authors == article.authors);
    THROWS(cmd(s, "scriptorium autoria define", {"Pessoa desconhecida"}, {{"obra", "artigo"}}));
    THROWS(cmd(s, "scriptorium autoria define", {"Joana Lima", "Joana Lima"}, {{"obra", "artigo"}}));
    THROWS(cmd(s, "scriptorium autoria define", {}, {{"obra", "artigo"}}));
    EQUAL(files::read(root + "/.studium/origem.json"), original);
    files::write_atomic(root + "/Scriptorium/introducao.org", "#+TITLE: Introdução\n\nTexto de teste.\n");
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"obra", "artigo"}, {"formato", "org"}});
    const auto org = files::read(root + "/Scriptorium/Exportacoes/artigo.org");
    CHECK(org.find("#+AUTHOR: Joana Lima\n#+AUTHOR: Marina Duarte") != org.npos);
    CHECK(org.find("STUDIUM_AUTOR") == org.npos);
    if (!process::which("pandoc").empty()) {
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"obra", "artigo"}, {"formato", "tex"}});
        const auto tex = files::read(root + "/Scriptorium/Exportacoes/artigo.tex");
        CHECK(tex.find("Joana Lima") < tex.find("Marina Duarte"));
        CHECK(tex.find("Marina Duarte") != tex.npos);
    }
    cmd(s, "scriptorium autoria define", {"Joana Lima"}, {{"obra", "artigo"}});
    CHECK((work(s.ws, "tcc", "artigo").authors == std::vector<std::string>{"Joana Lima"}));
    cmd(s, "scriptorium autoria herda", {}, {{"obra", "artigo"}});
    CHECK(!work(s.ws, "tcc", "artigo").authors_explicit);
    EQUAL(files::read(root + "/.studium/origem.json"), original);
    Screen sc(s.ws, 100, 30, "tcc/composicao/artigo");
    sc.press({"C"});
    EQUAL(sc.code(), 148);
    CHECK(sc.shows("Joana Lima"));
    sc.press({"j", "u"});
    CHECK((work(s.ws, "tcc", "artigo").authors == std::vector<std::string>{"Joana Lima", "Marina Duarte"}));
    sc.press({"r", "enter"});
    CHECK((work(s.ws, "tcc", "artigo").authors == std::vector<std::string>{"Marina Duarte"}));
    EQUAL(files::read(root + "/.studium/origem.json"), original);
}
TEST(rodapes_nativos_ordem_e_validacao) {
    Space s;
    s.simple_legacy();
    cmd(s, "scriptorium nova", {"Introdução"});
    cmd(s, "scriptorium nova", {"Método"});
    const auto root = s.ws.project_path("tcc");
    const auto a = root + "/Scriptorium/introducao.org";
    const auto b = root + "/Scriptorium/metodo.org";
    files::write_atomic(a, "#+TITLE: Introdução\n\nPrimeiro[fn:x]. Outro[fn:x].\n\n[fn:x] Nota original.\n");
    files::write_atomic(b, "#+TITLE: Método\n\nSegundo[fn:x]. ~[fn:literal]~\n\n[fn:x] Nota do método.\n");
    auto m = compile(s.ws, "tcc", "@principal");
    CHECK(!m.error);
    EQUAL(m.footnotes.size(), size_t{2});
    bool numbered = false;
    for (const auto& block : m.blocks)
        if (block.content.find("Primeiro") != block.content.npos)
            numbered = display_footnotes(m, block.content).find("Primeiro[1]. Outro[1]") != std::string::npos;
    CHECK(numbered);
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const auto exported = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(exported.find("Nota original.") != exported.npos && exported.find("Nota do método.") != exported.npos);
    CHECK(exported.find("[fn:stu-") != exported.npos);
    if (!process::which("pandoc").empty()) {
        THROWS(cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "tex"}}));
        files::write_atomic(a, "#+TITLE: Introdução\n\nPrimeiro[fn:x].\n\n[fn:x] Nota original.\n");
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "tex"}});
        const auto tex = files::read(root + "/Scriptorium/Exportacoes/manuscrito.tex");
        CHECK(tex.find("footnote") != tex.npos);
        CHECK(tex.find("Nota do método.") != tex.npos);
    }
    cmd(s, "scriptorium compoe", {"Scriptorium/metodo.org"}, {{"acao", "subir"}});
    m = compile(s.ws, "tcc", "@principal");
    CHECK(!m.error);
    for (const auto& block : m.blocks)
        if (block.content.find("Segundo") != block.content.npos)
            CHECK(display_footnotes(m, block.content).find("Segundo[1]") != std::string::npos);
    files::write_atomic(a, "#+TITLE: Introdução\n\nSem definição[fn:ausente].\n");
    CHECK(compile(s.ws, "tcc", "@principal").error);
    THROWS(cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"confirmar", "sim"}}));
    EQUAL(files::read(root + "/Scriptorium/Exportacoes/manuscrito.org"), exported);
    files::write_atomic(a, "#+TITLE: Introdução\n\nTexto[fn:x].\n\n[fn:x] A.\n[fn:x] B.\n");
    CHECK(compile(s.ws, "tcc", "Scriptorium/introducao.org").error);
}
TEST(rodape_inserido_sem_alterar_origem) {
    Space s;
    s.simple();
    cmd(s, "scriptorium nova", {"Introdução"});
    const auto root = s.ws.project_path("tcc");
    const auto path = "Scriptorium/introducao.org";
    files::write_atomic(root + "/" + path, "#+TITLE: Introdução\n\nTexto de teste.\n");
    const auto before = files::read(root + "/" + path);
    THROWS(cmd(s, "scriptorium rodape insere", {path, "nota", "Explicação"}, {{"linha", "1"}, {"coluna", "2"}}));
    EQUAL(files::read(root + "/" + path), before);
    cmd(s, "scriptorium rodape insere", {path, "nota", "Explicação"}, {{"linha", "3"}, {"coluna", "6"}});
    CHECK(!compile(s.ws, "tcc", path).error);
    CHECK(files::read(root + "/" + path).find("Texto[fn:nota] de teste.") != std::string::npos);
    THROWS(cmd(s, "scriptorium rodape insere", {path, "nota", "Outra"}, {{"linha", "3"}, {"coluna", "6"}}));
    cmd(s, "notae nova", {"Evidência"},
        {{"id", "evidencia"},
         {"texto", "Trecho público.\n\n* Interno :noexport:\nTrecho secreto.\n"},
         {"formato", "org"}});
    auto snapshot = files::read(root + "/" + path);
    THROWS(cmd(s, "scriptorium rodape insere", {path, "privado", "Trecho secreto."},
               {{"linha", "3"}, {"coluna", "7"}, {"nota", "evidencia"}}));
    EQUAL(files::read(root + "/" + path), snapshot);
    cmd(s, "scriptorium rodape insere", {path, "evidencia", "Trecho público."},
        {{"linha", "3"}, {"coluna", "24"}, {"nota", "evidencia"}});
    const auto updated = files::read(root + "/" + path);
    CHECK(updated.find("# STUDIUM_RODAPE evidencia evidencia SHA-256") != updated.npos);
    CHECK(updated.find("Trecho secreto.") == updated.npos);
    CHECK(!compile(s.ws, "tcc", path).error);
    cmd(s, "scriptorium exportar", {path});
    CHECK(files::read(root + "/Scriptorium/Exportacoes/introducao.org").find("STUDIUM_RODAPE") == std::string::npos);
}
TEST(elementos_editoriais_e_ordenacao) {
    Space s;
    s.simple_legacy();
    cmd(s, "scriptorium nova", {"Conclusão"}, {{"formato", "conclusao"}});
    cmd(s, "scriptorium nova", {"Apêndice"}, {{"formato", "apendice"}});
    cmd(s, "scriptorium nova", {"Introdução"}, {{"formato", "secao"}});
    cmd(s, "scriptorium nova", {"Agradecimentos"}, {{"formato", "agradecimentos"}});
    const auto docs = list(s.ws, "tcc");
    CHECK(docs.size() == 4);
    CHECK(docs[0].genre == "agradecimentos" && docs[1].genre == "secao" && docs[2].genre == "conclusao" &&
          docs[3].genre == "apendice");
    cmd(s, "scriptorium composicao grava");
    const auto m = compile(s.ws, "tcc", "@principal");
    bool post = false;
    for (const auto& block : m.blocks)
        if (block.kind == Kind::Heading && block.content == "Apêndice") post = block.unnumbered;
    CHECK(post);
}

TEST(compositio_papel_titulo_norma_por_obra) {
    Space s;
    s.simple_legacy();
    auto project = s.ws.project("tcc");
    project.nature = "tcc";
    project.citation = "ABNT";
    s.ws.save(project);
    const auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/metodo.org";
    files::write_new(root + "/" + path, "#+TITLE: Método original\n\nTexto científico.\n");
    const auto original = files::read(root + "/" + path);
    const auto before = files::read(root + "/project.json");
    cmd(s, "scriptorium composicao grava");
    cmd(s, "scriptorium composicao migra");
    EQUAL(work(s.ws, "tcc").kind, std::string("tcc"));
    CHECK(work(s.ws, "tcc").citation_explicit);
    EQUAL(work(s.ws, "tcc").citation, std::string("ABNT"));
    cmd(s, "scriptorium composicao tipo", {"livro"});
    cmd(s, "scriptorium composicao papel", {path, "capitulo"});
    cmd(s, "scriptorium composicao titulo-texto", {path, "Método do livro"});
    cmd(s, "scriptorium composicao norma", {"APA"});
    cmd(s, "scriptorium composicao nova", {"Artigo"}, {{"tipo", "artigo"}});
    cmd(s, "scriptorium compoe", {path}, {{"obra", "artigo"}, {"acao", "incluir"}});
    cmd(s, "scriptorium composicao papel", {path, "secao"}, {{"obra", "artigo"}});
    cmd(s, "scriptorium composicao titulo-texto", {path, "Método do artigo"}, {{"obra", "artigo"}});
    cmd(s, "scriptorium composicao norma", {"IEEE"}, {{"obra", "artigo"}});
    const auto book = work(s.ws, "tcc");
    const auto article = work(s.ws, "tcc", "artigo");
    CHECK(book.current && article.current);
    EQUAL(book.sections.front().editorial_role(), std::string("capitulo"));
    EQUAL(article.sections.front().editorial_role(), std::string("secao"));
    EQUAL(book.sections.front().display_title(), std::string("Método do livro"));
    EQUAL(article.sections.front().display_title(), std::string("Método do artigo"));
    EQUAL(book.citation, std::string("APA"));
    EQUAL(article.citation, std::string("IEEE"));
    EQUAL(compile(s.ws, "tcc", "@artigo").blocks.front().content, std::string("Método do artigo"));
    cmd(s, "scriptorium composicao norma", {"nenhuma"}, {{"obra", "artigo"}});
    CHECK(work(s.ws, "tcc", "artigo").citation_explicit);
    CHECK(work(s.ws, "tcc", "artigo").citation.empty());
    cmd(s, "scriptorium composicao norma", {"herdar"}, {{"obra", "artigo"}});
    EQUAL(work(s.ws, "tcc", "artigo").citation, std::string("ABNT"));
    THROWS(cmd(s, "scriptorium composicao norma", {"desconhecida"}));
    THROWS(cmd(s, "scriptorium composicao papel", {path, "poema"}));
    cmd(s, "scriptorium composicao titulo-texto", {path}, {{"herdar", ""}});
    EQUAL(work(s.ws, "tcc").sections.front().display_title(), std::string("Método original"));
    EQUAL(files::read(root + "/" + path), original);
    EQUAL(files::read(root + "/project.json"), before);
    Screen view(s.ws, 120, 36, "tcc/composicao/artigo");
    CHECK(view.shows("COMPOSITIO"));
    view.press({"F"});
    CHECK(view.shows("scriptorium composicao papel"));
    view.type("texto").press({"enter"});
    EQUAL(work(s.ws, "tcc", "artigo").sections.front().editorial_role(), std::string("texto"));
}

TEST(compositio_hierarquia_e_subarvores) {
    Space s;
    s.simple_legacy();
    const auto root = s.ws.project_path("tcc");
    for (const auto& id : {"a", "b", "c", "d"})
        files::write_new(root + "/Scriptorium/" + id + ".org",
                         "#+TITLE: " + std::string(id) + "\n\n** Interna\n*** Subinterna\n");
    cmd(s, "scriptorium composicao grava");
    const auto move = [&](const std::string& id, const std::string& action) {
        cmd(s, "scriptorium compoe", {"Scriptorium/" + id + ".org"}, {{"acao", action}});
    };
    move("b", "rebaixar");
    move("c", "rebaixar");
    auto w = work(s.ws, "tcc");
    CHECK(w.current && w.problems.empty());
    EQUAL(w.sections[0].level, 1);
    EQUAL(w.sections[1].level, 2);
    EQUAL(w.sections[2].level, 2);
    const auto compiled = compile(s.ws, "tcc", "@principal");
    CHECK(!compiled.error);
    bool nested = false;
    for (const auto& b : compiled.blocks)
        if (b.origin.path == "Scriptorium/b.org" && b.content == "Interna") nested = b.heading_level == 3;
    CHECK(nested);
    THROWS(move("a", "excluir"));
    move("a", "descer");
    w = work(s.ws, "tcc");
    EQUAL(w.sections[0].path, std::string("Scriptorium/d.org"));
    EQUAL(w.sections[1].path, std::string("Scriptorium/a.org"));
    EQUAL(w.sections[2].path, std::string("Scriptorium/b.org"));
    EQUAL(w.sections[3].path, std::string("Scriptorium/c.org"));
    move("b", "promover");
    w = work(s.ws, "tcc");
    EQUAL(w.sections[2].path, std::string("Scriptorium/c.org"));
    EQUAL(w.sections[2].level, 2);
    EQUAL(w.sections[3].path, std::string("Scriptorium/b.org"));
    EQUAL(w.sections[3].level, 1);
    CHECK(w.current && w.problems.empty());
    CHECK(files::read(root + "/Scriptorium/b.org").find("** Interna") != std::string::npos);
    Screen sc(s.ws, 100, 30, "tcc/composicao");
    CHECK(sc.shows("2.1"));
}

TEST(compositio_rejeita_chamadas_diretas_sem_perda) {
    Space s;
    s.simple_legacy();
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/a.org", "#+TITLE: A\n\nTexto.\n");
    cmd(s, "scriptorium composicao grava");
    const auto composition = root + "/Scriptorium/Estrutura/manuscrito.org";
    const auto original = files::read(composition);
    for (const std::string& bad : {"#+INCLUDE: \"../../Notae/privado.org\"\n", "#+TRANSCLUIR: Notae/privado.org\n",
                                   "#+INCLUDE: \"../a.org\"\n", "#+INCLUDE: \"../figuras/a.org\"\n"}) {
        files::write_atomic(composition, original + bad);
        auto w = work(s.ws, "tcc");
        CHECK(!w.problems.empty());
        CHECK(compile(s.ws, "tcc", "@principal").error);
        const auto found = audit(s.ws, "tcc", w, false);
        CHECK(std::any_of(found.begin(), found.end(), [](const Finding& f) { return f.critical; }));
        THROWS(cmd(s, "scriptorium composicao grava"));
        THROWS(cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}}));
        EQUAL(files::read(composition), original + bad);
    }
    auto gap = original;
    const auto at = gap.find("* A");
    CHECK(at != gap.npos);
    gap.replace(at, 3, "*** A");
    files::write_atomic(composition, gap);
    CHECK(!work(s.ws, "tcc").problems.empty());
    THROWS(cmd(s, "scriptorium composicao grava"));
    EQUAL(files::read(composition), gap);
}

TEST(compositio_novo_projeto_chamadas_explicitas_e_identidade) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string a = "Scriptorium/a.org", b = "Scriptorium/b.org", c = "Scriptorium/c.org";
    for (const auto& path : {a, b, c})
        files::write_new(root + "/" + path, "#+TITLE: " + files::stem(path) + "\n\nTexto científico.\n");
    const auto sec = [&](const std::string& path, const std::string& slug = "manuscrito") {
        for (const auto& entry : work(s.ws, "tcc", slug).sections)
            if (entry.path == path) return entry;
        throw Error("Chamada não encontrada: " + path);
    };
    auto current = work(s.ws, "tcc");
    CHECK(!current.written);
    CHECK(std::none_of(current.sections.begin(), current.sections.end(), [](const auto& x) { return x.included; }));
    CHECK(current.kind.empty() && current.citation_explicit && current.citation.empty());
    CHECK(!sec(a).included && sec(a).id.empty());
    const auto original = files::read(root + "/" + b);
    const auto move = [&](const std::string& key, const std::string& action) {
        cmd(s, "scriptorium compoe", {key}, {{"acao", action}});
    };
    move(a, "incluir");
    move(b, "incluir");
    const auto aid = sec(a).id, bid = sec(b).id;
    CHECK(!aid.empty() && !bid.empty() && aid != bid);
    move(bid, "rebaixar");
    cmd(s, "scriptorium composicao papel", {bid, "secao"});
    cmd(s, "scriptorium composicao titulo-texto", {bid, "Título editorial"});
    EQUAL(sec(b).level, 2);
    THROWS(move(aid, "excluir"));
    move(bid, "excluir");
    EQUAL(sec(b).id, bid);
    EQUAL(sec(b).parent_id, aid);
    EQUAL(sec(b).level, 2);
    EQUAL(sec(b).editorial_title, std::string("Título editorial"));
    CHECK(!sec(b).included);
    auto json = cmd(s, "scriptorium composicao lista").json;
    CHECK(std::any_of(json.items().begin(), json.items().end(), [&](const auto& j) {
        return j.str("id") == bid && j.flag("registrada") && !j.flag("incluido") && j.str("pai_anterior") == aid;
    }));
    move(aid, "excluir");
    THROWS(move(bid, "incluir"));
    move(c, "incluir");
    move(aid, "incluir");
    move(bid, "incluir");
    EQUAL(sec(b).id, bid);
    EQUAL(sec(b).level, 2);
    EQUAL(sec(b).editorial_role(), std::string("secao"));
    EQUAL(sec(b).display_title(), std::string("Título editorial"));
    EQUAL(files::read(root + "/" + b), original);
    CHECK(work(s.ws, "tcc").current && work(s.ws, "tcc").problems.empty());
    cmd(s, "scriptorium composicao elemento", {"sumario"});
    const auto toc = sec("elemento:sumario").id;
    move(toc, "excluir");
    CHECK(!sec("elemento:sumario").included);
    cmd(s, "scriptorium composicao elemento", {"sumario"});
    CHECK(sec("elemento:sumario").included);
    EQUAL(sec("elemento:sumario").id, toc);
    move(bid, "excluir");
    cmd(s, "scriptorium composicao nova", {"Artigo"}, {{"tipo", "artigo"}, {"de", "manuscrito"}});
    CHECK(sec(a, "artigo").id != aid && sec(b, "artigo").id != bid);
    EQUAL(sec(b, "artigo").parent_id, sec(a, "artigo").id);
    CHECK(!sec(b, "artigo").included);
    CHECK(work(s.ws, "tcc", "artigo").current);
    move(aid, "excluir");
    cmd(s, "scriptorium compoe", {bid}, {{"acao", "incluir"}, {"raiz", ""}});
    EQUAL(sec(b).level, 1);
    EQUAL(sec(b).id, bid);
    // A retired source blocks publication without dropping its call on unrelated writes.
    cmd(s, "scriptorium remover", {b}, {{"confirmar", ""}});
    CHECK(sec(b).included && sec(b).missing);
    CHECK(compile(s.ws, "tcc", "@principal").error);
    cmd(s, "scriptorium composicao intitula", {"Novo título"});
    EQUAL(sec(b).id, bid);
    cmd(s, "scriptorium restaurar", {b});
    CHECK(sec(b).included && !sec(b).missing);
    EQUAL(sec(b).id, bid);
    const auto comp = root + "/Scriptorium/Estrutura/manuscrito.org";
    files::rename_new(root + "/" + b, root + "/Scriptorium/renomeado.org");
    auto raw = files::read(comp);
    const auto pos = raw.find("../b.org");
    CHECK(pos != raw.npos);
    raw.replace(pos, std::string("../b.org").size(), "../renomeado.org");
    files::write_atomic(comp, raw);
    EQUAL(sec("Scriptorium/renomeado.org").id, bid);
    cmd(s, "scriptorium composicao grava");
    CHECK(work(s.ws, "tcc").current);
    for (const auto& block : compile(s.ws, "tcc", "@principal").blocks)
        CHECK(block.content.find("STUDIUM_RETIRADA:") == block.content.npos);
}

TEST(compositio_migracao_em_lote_transacional) {
    Space s;
    auto pr = s.simple_legacy();
    pr.nature = "tcc";
    pr.citation = "ABNT";
    s.ws.save(pr);
    const auto root = s.ws.project_path("tcc");
    const auto main = root + "/Scriptorium/Estrutura/manuscrito.org";
    const auto paper = root + "/Scriptorium/Estrutura/artigo.org";
    files::make_directories(files::parent(main));
    files::write_new(root + "/Scriptorium/a.org", "#+TITLE: A\n\nTexto.\n");
    files::write_new(main, "#+TITLE: Composição do manuscrito principal\n\n- [[file:../a.org]]\n");
    files::write_new(paper, "#+TITLE: Outra obra\n#+STUDIUM_COMPOSICAO: final\n#+STUDIUM_OBRA: artigo\n\n"
                            "* A\n#+INCLUDE: \"../a.org\" :lines \"3-\" :minlevel 2\n");
    const auto old_main = files::read(main), old_paper = files::read(paper);
    const auto project = files::read(root + "/project.json");
    const auto original = files::read(root + "/Scriptorium/a.org");
    const auto plan = cmd(s, "scriptorium composicao migra", {}, {{"todas", ""}});
    CHECK(!plan.changed);
    EQUAL(plan.rows.size(), size_t{2});
    for (const auto& row : plan.rows) EQUAL(row.back(), std::string("migrar"));
    for (const auto& item : plan.json.items()) CHECK(item.flag("alterar") && !item.flag("aplicada"));
    EQUAL(files::read(main), old_main);
    EQUAL(files::read(paper), old_paper);
    files::write_atomic(paper, old_paper + "#+INCLUDE: \"../../Notae/privado.org\"\n");
    THROWS(cmd(s, "scriptorium composicao migra", {}, {{"todas", ""}, {"confirmar", ""}}));
    EQUAL(files::read(main), old_main);
    EQUAL(files::read(paper), old_paper + "#+INCLUDE: \"../../Notae/privado.org\"\n");
    files::write_atomic(paper, old_paper);
    const auto applied = cmd(s, "scriptorium composicao migra", {}, {{"todas", ""}, {"confirmar", ""}});
    CHECK(applied.changed);
    for (const auto& row : applied.rows) EQUAL(row.back(), std::string("migrada"));
    for (const auto& item : applied.json.items()) CHECK(item.flag("aplicada"));
    const auto m = work(s.ws, "tcc"), a = work(s.ws, "tcc", "artigo");
    CHECK(m.current && a.current && m.problems.empty() && a.problems.empty());
    EQUAL(m.kind, std::string("tcc"));
    EQUAL(a.kind, std::string("artigo"));
    EQUAL(m.citation, std::string("ABNT"));
    EQUAL(a.citation, std::string("ABNT"));
    CHECK(!m.sections[0].id.empty() && m.sections[0].id != a.sections[0].id);
    EQUAL(files::read(root + "/project.json"), project);
    EQUAL(files::read(root + "/Scriptorium/a.org"), original);
    const auto migrated = files::read(main);
    CHECK(!cmd(s, "scriptorium composicao migra", {}, {{"todas", ""}, {"confirmar", ""}}).changed);
    EQUAL(files::read(main), migrated);
}

TEST(compositio_esquema_recusa_conteudo_nao_previsto) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const auto composition = root + "/Scriptorium/Estrutura/manuscrito.org";
    files::write_new(root + "/Scriptorium/a.org", "#+TITLE: A\n\nTexto.\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/a.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao elemento", {"sumario"});
    const auto original = files::read(composition);
    const auto blocked = [&](const std::string& raw) {
        files::write_atomic(composition, raw);
        CHECK(!work(s.ws, "tcc").problems.empty());
        CHECK(compile(s.ws, "tcc", "@principal").error);
        THROWS(cmd(s, "scriptorium composicao grava"));
        EQUAL(files::read(composition), raw);
    };
    for (const auto* bad :
         {"Texto não chamado\n", "#+OPTIONS: toc:nil\n", "#+LATEX: \\input{../../segredo}\n",
          "#+BEGIN_SRC sh\nls\n#+END_SRC\n", "#+BIBLIOGRAPHY: ../../outra.bib\n", "#+STUDIUM_TITULO: órfão\n",
          "* Cabeçalho sem texto\n", "#+STUDIUM_RETIRADA: {\"id\":\"inválido\"}\n", "#+STUDIUM_ESQUEMA: 99\n",
          "#+TITLE: Outro\n"})
        blocked(original + bad);
    auto replace = [&](const std::string& from, const std::string& to) {
        auto raw = original;
        const auto at = raw.find(from);
        CHECK(at != raw.npos);
        raw.replace(at, from.size(), to);
        blocked(raw);
    };
    replace(":minlevel 2", ":minlevel 2 :foo bar");
    replace(":minlevel 2", ":minlevel 7");
    replace("#+TOC: headlines 2", "#+TOC: headlines 99");
    replace("#+STUDIUM_ESQUEMA: 2", "#+STUDIUM_ESQUEMA: 6");
    blocked(original + "#+STUDIUM_FICHA: {\"idioma\":\"pt-BR\"}\n");
    const auto first = original.find("#+STUDIUM_CHAMADA: ");
    const auto second = original.find("#+STUDIUM_CHAMADA: ", first + 1);
    CHECK(first != original.npos && second != original.npos);
    replace(original.substr(second, original.find('\n', second) - second),
            original.substr(first, original.find('\n', first) - first));
    files::write_atomic(composition, original);
    CHECK(work(s.ws, "tcc").current);
}

TEST(compositio_tui_nova_pesquisa_e_retirada) {
    Space s;
    s.simple();
    cmd(s, "scriptorium nova", {"Texto"});
    const std::string path = "Scriptorium/texto.org";
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        for (const auto* symbols : {"auto", "ascii"}) {
            s.ws.configure({{"simbolos", symbols}});
            Screen sc(s.ws, w, h, "tcc/composicao");
            EQUAL(sc.code(), 143);
            CHECK(sc.shows("Obra vazia"));
            CHECK(sc.shows("DISPONÍVEIS 1/1"));  // an empty work opens on the texts that can go into it
            sc.press({"i"});
            auto wk = work(s.ws, "tcc");
            CHECK(wk.sections.front().included && !wk.sections.front().id.empty());
            const auto id = wk.sections.front().id;
            // A new panel instance must show the persisted state rather than an in-memory copy.
            Screen opened(s.ws, w, h, "tcc/composicao");
            opened.press({"r", "enter"});
            wk = work(s.ws, "tcc");
            CHECK(!wk.sections.front().included);
            EQUAL(wk.sections.front().id, id);
            CHECK(opened.shows("retirada"));
        }
    }
    s.ws.configure({{"simbolos", "auto"}});
    use_ascii_glyphs(false);
    CHECK(files::is_file(s.ws.project_path("tcc") + "/" + path));
}

TEST(compositio_grupos_e_subarvore) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string a = "Scriptorium/a.org", b = "Scriptorium/b.org";
    const auto raw_a = "#+TITLE: Método original\n\nTexto científico.\n* Parâmetros\nValor.\n\n#+LABEL: tab:a\n| A |\n";
    const auto raw_b = "#+TITLE: Resultados originais\n\nResultados.\n\n#+LABEL: tab:b\n| B |\n";
    files::write_new(root + "/" + a, raw_a);
    files::write_new(root + "/" + b, raw_b);
    const auto comp = root + "/Scriptorium/Estrutura/manuscrito.org";
    const auto read = [&] { return work(s.ws, "tcc"); };
    const auto section = [&](std::string_view key) {
        auto wk = read();
        for (const auto& row : wk.sections)
            if (row.path == key) return row;
        throw Error("Chamada não encontrada no teste.");
    };
    const auto group = [&](const std::string& name, const std::string& key, const std::string& role,
                           const std::string& parent = "") {
        std::map<std::string, std::string, std::less<>> opts{{"id", key}, {"papel", role}};
        if (!parent.empty()) opts["pai"] = parent;
        cmd(s, "scriptorium composicao grupo", {name}, opts);
    };
    const std::string part = "grupo:parte", chap = "grupo:metodo", sub = "grupo:subsecao";
    group("Parte experimental", "parte", "parte");
    group("Método", "metodo", "capitulo", part);
    group("Amostragem", "subsecao", "subsecao", chap);
    cmd(s, "scriptorium compoe", {a}, {{"acao", "incluir"}, {"pai", sub}});
    cmd(s, "scriptorium compoe", {b}, {{"acao", "incluir"}, {"pai", chap}});
    const auto wk = read();
    CHECK(wk.current && wk.problems.empty());
    EQUAL(wk.schema, 3);
    EQUAL(wk.sections.size(), size_t(5));
    EQUAL(section(a).level, 4);
    EQUAL(section(b).level, 3);
    EQUAL(section(part).composition_line > 0, true);
    const auto group_id = section(chap).id, text_id = section(a).id;
    CHECK(group_id != text_id && !group_id.empty());
    CHECK(files::read(comp).find("#+STUDIUM_GRUPO: metodo") != std::string::npos);
    CHECK(files::read(comp).find("#+INCLUDE: \"../grupo:") == std::string::npos);
    cmd(s, "scriptorium composicao tipo", {"livro"});
    const auto compiled = compile(s.ws, "tcc", "@principal");
    CHECK(!compiled.error);
    EQUAL(object_call(compiled, "tab:a"), std::string("Tabela 1.1"));
    EQUAL(object_call(compiled, "tab:b"), std::string("Tabela 1.2"));
    std::vector<std::string> headings;
    for (const auto& block : compiled.blocks)
        if (block.kind == Kind::Heading) {
            headings.push_back(block.content);
            if (block.content == "Método") {
                EQUAL(block.origin.path, wk.file);
                EQUAL(block.origin.line, section(chap).composition_line);
                EQUAL(block.heading_level, 2);
            }
            if (block.content == "Parâmetros") EQUAL(block.heading_level, 5);
        }
    EQUAL(text::join(headings, "|"),
          std::string("Parte experimental|Método|Amostragem|Método original|Parâmetros|Resultados originais"));
    const auto original = files::read(comp);
    THROWS(cmd(s, "scriptorium compoe", {part}, {{"acao", "mover"}, {"pai", sub}}));
    THROWS(cmd(s, "scriptorium compoe", {chap}, {{"acao", "excluir"}}));
    THROWS(cmd(s, "scriptorium composicao grupo", {"Grupo duplicado"}, {{"id", "metodo"}}));
    THROWS(cmd(s, "scriptorium composicao grupo", {"Subseção na raiz"}, {{"papel", "subsecao"}}));
    THROWS(cmd(s, "scriptorium composicao papel", {part, "herdar"}));
    THROWS(cmd(s, "scriptorium composicao titulo-texto", {part}, {{"herdar", ""}}));
    EQUAL(files::read(comp), original);
    cmd(s, "scriptorium compoe", {group_id}, {{"acao", "excluir"}, {"subarvore", ""}});
    CHECK(section(part).included && !section(chap).included && !section(a).included && !section(b).included);
    EQUAL(section(chap).parent_id, section(part).id);
    EQUAL(section(a).parent_id, section(sub).id);
    THROWS(cmd(s, "scriptorium compoe", {a}, {{"acao", "incluir"}}));
    const auto retired = files::read(comp);
    files::rename_new(root + "/" + a, root + "/Scriptorium/fora.org");
    THROWS(cmd(s, "scriptorium compoe", {group_id}, {{"acao", "incluir"}, {"subarvore", ""}}));
    EQUAL(files::read(comp), retired);
    files::rename_new(root + "/Scriptorium/fora.org", root + "/" + a);
    cmd(s, "scriptorium compoe", {group_id}, {{"acao", "incluir"}, {"subarvore", ""}});
    EQUAL(files::read(comp), original);
    EQUAL(section(a).id, text_id);
    cmd(s, "scriptorium compoe", {group_id}, {{"acao", "mover"}, {"raiz", ""}});
    EQUAL(section(chap).level, 1);
    EQUAL(section(a).level, 3);
    cmd(s, "scriptorium compoe", {group_id}, {{"acao", "mover"}, {"pai", part}});
    EQUAL(files::read(comp), original);
    cmd(s, "scriptorium composicao titulo-texto", {group_id, "Método revisado"});
    EQUAL(section(chap).id, group_id);
    EQUAL(section(chap).display_title(), std::string("Método revisado"));
    const auto listed = cmd(s, "scriptorium composicao lista");
    bool listed_group = false;
    for (const auto& item : listed.json.items())
        if (item.str("id") == group_id) {
            listed_group = true;
            EQUAL(item.str("tipo_chamada"), std::string("grupo"));
            EQUAL(item.str("arquivo"), std::string());
            EQUAL(item.str("chave"), chap);
        }
    CHECK(listed_group);
    cmd(s, "scriptorium composicao nova", {"Outra obra"}, {{"de", "manuscrito"}});
    const auto clone = work(s.ws, "tcc", "outra-obra");
    CHECK(clone.current && clone.schema == 3 && clone.sections.size() == 5);
    CHECK(clone.sections[1].id != group_id);
    cmd(s, "scriptorium composicao nova", {"Obra independente"});
    const auto fresh = work(s.ws, "tcc", "obra-independente");
    CHECK(fresh.current && fresh.schema == 2 && fresh.sections.size() == 2);
    EQUAL(files::read(root + "/" + a), std::string(raw_a));
    EQUAL(files::read(root + "/" + b), std::string(raw_b));
    const auto correct = files::read(comp);
    auto malformed = correct;
    const auto at = malformed.find("#+STUDIUM_GRUPO: metodo");
    CHECK(at != malformed.npos);
    malformed.replace(at, std::string("#+STUDIUM_GRUPO: metodo").size(), "#+STUDIUM_GRUPO: ../Notae");
    files::write_atomic(comp, malformed);
    CHECK(!read().problems.empty());
    THROWS(cmd(s, "scriptorium composicao grava"));
    EQUAL(files::read(comp), malformed);
    files::write_atomic(comp, correct);
    CHECK(read().current);
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const auto published = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(published.find("* Parte experimental") != published.npos);
    CHECK(published.find("** Método revisado") != published.npos);
    CHECK(published.find("*** Amostragem") != published.npos);
    CHECK(published.find("**** Método original") != published.npos);
    CHECK(published.find("***** Parâmetros") != published.npos);
    CHECK(published.find("#+STUDIUM_GRUPO:") == published.npos);
    CHECK(published.find("grupo:") == published.npos);
}

TEST(compositio_sumario_por_obra) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string a = "Scriptorium/a.org";
    const auto comp = root + "/Scriptorium/Estrutura/manuscrito.org";
    files::write_new(root + "/" + a, "#+TITLE: A\n\n* Interna\n** Mais profunda\nTexto.\n");
    cmd(s, "scriptorium compoe", {a}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao elemento", {"sumario"});
    auto wk = work(s.ws, "tcc");
    EQUAL(wk.schema, 2);
    EQUAL(wk.toc_depth, 2);
    const auto original = files::read(comp);
    for (const auto* invalid : {"0", "7", "02", "xx"}) THROWS(cmd(s, "scriptorium composicao sumario", {invalid}));
    EQUAL(files::read(comp), original);
    cmd(s, "scriptorium composicao sumario", {"3"});
    wk = work(s.ws, "tcc");
    CHECK(wk.current && wk.schema == 3);
    EQUAL(wk.toc_depth, 3);
    const auto valid = files::read(comp);
    CHECK(valid.find("#+STUDIUM_SUMARIO_NIVEL: 3") != valid.npos);
    CHECK(valid.find("#+TOC: headlines 3") != valid.npos);
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    CHECK(files::read(root + "/Scriptorium/Exportacoes/manuscrito.org").find("#+TOC: headlines 3") !=
          std::string::npos);
    cmd(s, "scriptorium composicao nova", {"Artigo"}, {{"de", "manuscrito"}});
    cmd(s, "scriptorium composicao sumario", {"1"}, {{"obra", "artigo"}});
    EQUAL(work(s.ws, "tcc", "artigo").toc_depth, 1);
    EQUAL(files::read(comp), valid);
    auto tampered = valid;
    const auto at = tampered.find("#+TOC: headlines 3");
    tampered.replace(at, std::string("#+TOC: headlines 3").size(), "#+TOC: headlines 6");
    files::write_atomic(comp, tampered);
    CHECK(!work(s.ws, "tcc").problems.empty());
    THROWS(cmd(s, "scriptorium composicao grava"));
    files::write_atomic(comp, valid);
    CHECK(work(s.ws, "tcc").current);
}

TEST(compositio_grupo_tui_e_restauracao) {
    Space s;
    s.simple();
    cmd(s, "scriptorium composicao grupo", {"Método"}, {{"id", "metodo"}});
    cmd(s, "scriptorium nova", {"Amostras"});
    cmd(s, "scriptorium compoe", {"Scriptorium/amostras.org"}, {{"acao", "incluir"}, {"pai", "grupo:metodo"}});
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        for (const auto* symbols : {"auto", "ascii"}) {
            s.ws.configure({{"simbolos", symbols}});
            Screen sc(s.ws, w, h, "tcc/composicao");
            CHECK(sc.shows("grupo"));
            CHECK(sc.shows("Método"));
            sc.press({"r", "esc"});
            CHECK(work(s.ws, "tcc").sections.front().included);
            sc.press({"home", "r", "enter"});
            CHECK(!work(s.ws, "tcc").sections.front().included);
            sc.press({"tab", "tab", "i"});
            CHECK(work(s.ws, "tcc").sections.front().included);
            CHECK(work(s.ws, "tcc").sections[1].included);
        }
    }
    s.ws.configure({{"simbolos", "auto"}});
    use_ascii_glyphs(false);
}

int main(int argc, char** argv) { return check::run(argc, argv); }

TEST(compositio_fragmentos_ancorados) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/fragmentos.org";
    const std::string first = path + "::#metodo";
    const std::string raw = "#+TITLE: Pesquisa ampla\n\nTexto fora da seleção.\n"
                            "* Método\n:PROPERTIES:\n:CUSTOM_ID: metodo\n:END:\nMétodo público.\n"
                            "** Medições\n:PROPERTIES:\n:CUSTOM_ID: medicoes\n:END:\nMedições públicas.\n"
                            "** Restrito :noexport:\n#+BEGIN_SRC text\n* Falso cabeçalho\n#+END_SRC\nSEGREDO\n"
                            "* Resultado\n:PROPERTIES:\n:CUSTOM_ID: resultado\n:END:\nResultado público.\n"
                            "* COMMENT Privado\n** Interno\n:PROPERTIES:\n:CUSTOM_ID: secreto\n:END:\nPRIVADO\n"
                            "* Outros\n#+BEGIN_SRC org\n* Falso\n:PROPERTIES:\n:CUSTOM_ID: falso\n:END:\n#+END_SRC\n";
    files::write_new(root + "/" + path, raw);
    cmd(s, "scriptorium composicao nova", {"Artigo"});
    const std::map<std::string, std::string, std::less<>> opts{{"obra", "artigo"}};
    const auto read = [&] { return work(s.ws, "tcc", "artigo"); };
    const auto comp = root + "/Scriptorium/Estrutura/artigo.org";
    const auto initial = files::read(comp);
    const auto section = [&](std::string_view address) {
        for (const auto& row : read().sections)
            if (row.path == address) return row;
        throw Error("Chamada ausente no teste.");
    };
    const auto catalogue = cmd(s, "scriptorium composicao fragmentos", {path});
    EQUAL(catalogue.json.items().size(), size_t(4));
    THROWS(cmd(s, "scriptorium composicao fragmento", {path, "secreto"}, opts));
    THROWS(cmd(s, "scriptorium composicao fragmento", {path, "falso"}, opts));
    THROWS(cmd(s, "scriptorium composicao fragmento", {"Notae/fragmentos.org", "metodo"}, opts));
    EQUAL(files::read(comp), initial);
    cmd(s, "scriptorium composicao grupo", {"Parte"}, {{"obra", "artigo"}, {"id", "parte"}, {"papel", "parte"}});
    cmd(s, "scriptorium composicao fragmento", {path, "metodo"},
        {{"obra", "artigo"}, {"pai", "grupo:parte"}, {"papel", "secao"}});
    cmd(s, "scriptorium composicao fragmento", {path, "resultado"}, opts);
    const auto wk = read();
    CHECK(wk.current && wk.problems.empty());
    EQUAL(wk.schema, 4);
    EQUAL(section(first).level, 2);
    EQUAL(section(first).title_line, 4);
    const auto stable = section(first).id;
    const auto before = files::read(comp);
    CHECK(before.find("../fragmentos.org::#metodo\" :only-contents t :minlevel 3") != before.npos);
    THROWS(cmd(s, "scriptorium composicao fragmento", {path, "medicoes"}, opts));
    THROWS(cmd(s, "scriptorium composicao fragmento", {path, "metodo"}, opts));
    THROWS(cmd(s, "scriptorium compoe", {path}, {{"obra", "artigo"}, {"acao", "incluir"}}));
    EQUAL(files::read(comp), before);
    EQUAL(files::read(root + "/" + path), raw);
    const auto m = compile(s.ws, "tcc", "@artigo");
    CHECK(!m.error);
    std::string body;
    int heading_count = 0;
    for (const auto& b : m.blocks) {
        body += b.content + "\n";
        if (b.kind == Kind::Heading && b.content == "Método") {
            ++heading_count;
            EQUAL(b.origin.path, path);
            EQUAL(b.origin.line, 4);
            EQUAL(b.heading_level, 2);
        }
        if (b.kind == Kind::Heading && b.content == "Medições") EQUAL(b.heading_level, 3);
    }
    EQUAL(heading_count, 1);
    CHECK(body.find("Método público.") != body.npos && body.find("Resultado público.") != body.npos);
    CHECK(body.find("SEGREDO") == body.npos && body.find("PRIVADO") == body.npos &&
          body.find("fora da seleção") == body.npos);
    CHECK(!compile(s.ws, "tcc", first).error);
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"obra", "artigo"}, {"formato", "org"}});
    const auto exported = files::read(root + "/Scriptorium/Exportacoes/artigo.org");
    CHECK(exported.find("Método público.") != exported.npos && exported.find("SEGREDO") == exported.npos);
    CHECK(exported.find("fora da seleção") == exported.npos);

    // Repositioning and renaming the source heading must not change the editorial call ID.
    auto renamed = "\n\n" + raw;
    renamed.replace(renamed.find("* Método"), std::string("* Método").size(), "* Método revisto");
    files::write_atomic(root + "/" + path, renamed);
    EQUAL(section(first).id, stable);
    EQUAL(section(first).title_line, 6);
    EQUAL(section(first).title, "Método revisto");
    cmd(s, "scriptorium composicao grava", {}, opts);
    CHECK(read().current);
    cmd(s, "scriptorium compoe", {stable}, {{"obra", "artigo"}, {"acao", "excluir"}});
    CHECK(!section(first).included);
    EQUAL(section(first).id, stable);
    cmd(s, "scriptorium compoe", {stable}, {{"obra", "artigo"}, {"acao", "incluir"}});
    EQUAL(section(first).id, stable);
    EQUAL(section(first).level, 2);
    CHECK(read().current);
    cmd(s, "scriptorium composicao sumario", {"3"}, opts);
    EQUAL(read().schema, 4);
    CHECK(read().current);

    // External changes can invalidate a call. Do not silently select a different heading.
    files::write_atomic(root + "/" + path, renamed + "\n* Duplicado\n:PROPERTIES:\n:CUSTOM_ID: metodo\n:END:\n");
    CHECK(section(first).missing);
    CHECK(compile(s.ws, "tcc", "@artigo").error);
    THROWS(cmd(s, "scriptorium exportar-manuscrito", {}, {{"obra", "artigo"}, {"formato", "org"}}));
    cmd(s, "scriptorium compoe", {stable}, {{"obra", "artigo"}, {"acao", "excluir"}});
    CHECK(!section(first).included);
    files::write_atomic(root + "/" + path, renamed);
    cmd(s, "scriptorium compoe", {stable}, {{"obra", "artigo"}, {"acao", "incluir"}});
    CHECK(!compile(s.ws, "tcc", "@artigo").error);
    auto nested = renamed;
    nested.replace(nested.find("* Resultado"), std::string("* Resultado").size(), "** Resultado");
    files::write_atomic(root + "/" + path, nested);
    CHECK(compile(s.ws, "tcc", "@artigo").error);
    THROWS(cmd(s, "scriptorium composicao grava", {}, opts));
    files::write_atomic(root + "/" + path, renamed);
    CHECK(!compile(s.ws, "tcc", "@artigo").error);
    // A second work may use the entire source, independently.
    cmd(s, "scriptorium composicao nova", {"Livro"});
    cmd(s, "scriptorium compoe", {path}, {{"obra", "livro"}, {"acao", "incluir"}});
    CHECK(!compile(s.ws, "tcc", "@livro").error);
    CHECK(!compile(s.ws, "tcc", "@artigo").error);
}

TEST(compositio_fragmento_tui) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/ficha.org";
    files::write_new(
        root + "/" + path,
        "#+TITLE: Ficha\nTexto geral.\n* Método\n:PROPERTIES:\n:CUSTOM_ID: met\n:END:\nCorpo selecionado.\n"
        "* Outro\nSem inclusão.\n");
    for (const auto& [width, height] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        for (const auto* symbols : {"auto", "ascii"}) {
            s.ws.configure({{"simbolos", symbols}});
            const auto name = "Obra " + std::to_string(width) + " " + symbols;
            cmd(s, "scriptorium composicao nova", {name});
            const auto slug = text::slug(name);
            Screen sc(s.ws, width, height, "tcc/composicao/" + slug);
            sc.press({"P"});  // an empty work opens on the texts that can go into it
            CHECK(sc.shows("FRAGMENTOS"));
            CHECK(sc.shows("#met"));
            sc.press({"i"});
            CHECK(!work(s.ws, "tcc", slug).sections.empty());
            CHECK(work(s.ws, "tcc", slug).sections.front().included);
            EQUAL(work(s.ws, "tcc", slug).sections.front().path, path + "::#met");
            sc.press({"P"});
            CHECK(sc.shows("DISPONÍVEIS"));
            sc.press({"tab", "home", "s"});
            EQUAL(sc.code(), 145);
            CHECK(sc.shows("Corpo selecionado."));
            CHECK(!sc.shows("Sem inclusão."));
        }
    }
    s.ws.configure({{"simbolos", "auto"}});
    use_ascii_glyphs(false);
}

TEST(compositio_fragmento_gaveta_invalida) {
    const auto raw = "* Incorreto\n:PROPERTIES:\n* Outro\n:PROPERTIES:\n:CUSTOM_ID: nao-vincular\n:END:\n";
    CHECK(!find_fragment(raw, "nao-vincular").problem.empty());
    CHECK(!find_fragment("* H\n:PROPERTIES:\n:CUSTOM_ID: sem-fim", "sem-fim").problem.empty());
    CHECK(!find_fragment("* A\n:PROPERTIES:\n:CUSTOM_ID: a\n:CUSTOM_ID: b\n:END:\n", "a").problem.empty());
    CHECK(fragment_address("Scriptorium/origem.org::#abc"));
    CHECK(!fragment_address("Notae/origem.org::#abc"));
    CHECK(!fragment_address("Scriptorium/origem.org::#../outro"));
}

TEST(compositio_previa_pdf_independente) {
    Space s;
    s.simple();
    const std::string p = "Scriptorium/introducao.org";
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/" + p, "#+TITLE: Introdução\n\nPrimeira redação.\n");
    cmd(s, "scriptorium compoe", {p}, {{"acao", "incluir"}});
    const auto preview = s.ws.root() + "/.studium/previas/tcc/manuscrito.pdf";
    const auto final = root + "/Scriptorium/Exportacoes/manuscrito.pdf";
    files::make_directories(files::parent(final));
    files::write_new(final, "publicação anterior");
    // The cache, viewer, overwrite protection and error paths are deterministic even without TeX.
    fixture::Programs programs(s.path);
    const std::string bin = s.path + "/programas";
    THROWS(cmd(s, "scriptorium composicao previa"));
    CHECK(!files::exists(preview));
    auto converter = [&](const std::string& body) {
        files::write_atomic(bin + "/pandoc",
                            "#!/bin/sh\nif [ \"$1\" = --version ]; then echo 'pandoc 3.1'; exit 0; fi\n" + body);
        ::chmod((bin + "/pandoc").c_str(), 0755);
    };
    files::write_new(bin + "/pdflatex", "#!/bin/sh\nexit 0\n");
    ::chmod((bin + "/pdflatex").c_str(), 0755);
    converter(
        "for a in \"$@\"; do case \"$a\" in --output=*) printf '%s\\n' '%PDF-1.4' '%%EOF' > \"${a#--output=}\";; esac; done\n");
    auto r = cmd(s, "scriptorium composicao previa");
    CHECK(!r.changed && r.view.empty());
    EQUAL(r.json.str("arquivo"), preview);
    CHECK(text::starts_with(files::read(preview), "%PDF-"));
    EQUAL(files::read(final), std::string("publicação anterior"));
    files::write_atomic(root + "/" + p, "#+TITLE: Introdução\n\nSegunda redação.\n");
    r = cmd(s, "scriptorium composicao previa", {}, {{"abrir", ""}});
    CHECK(!r.changed && r.view_background);
    EQUAL(r.view, preview);
    const auto previous = files::read(preview);
    converter("echo 'falha simulada' >&2\nexit 1\n");
    THROWS(cmd(s, "scriptorium composicao previa"));
    EQUAL(files::read(preview), previous);
    CHECK(files::read(s.ws.root() + "/.studium/previas/tcc/falhas/manuscrito.pdf/diagnostico.txt")
              .find("falha simulada") != std::string::npos);
    files::write_atomic(root + "/" + p, "#+TITLE: Introdução\n\n#+TRANSCLUIR: Notae/inexistente.org#dados\n");
    THROWS(cmd(s, "scriptorium composicao previa"));
    EQUAL(files::read(preview), previous);
    EQUAL(files::read(final), std::string("publicação anterior"));
}

TEST(compositio_previa_pdf_real) {
    Space s;
    s.simple();
    bool ready = !process::which("pandoc").empty() && !process::which("pdflatex").empty();
    if (ready) {
        files::Temporary probe;
        files::write_new(probe.file("texto.org"), "#+TITLE: Teste\n\nTexto.\n");
        const auto r =
            process::capture({"pandoc", "-f", "org", "--pdf-engine=pdflatex", "-o", "teste.pdf", "texto.org"}, {}, {},
                             30000, probe.path());
        ready = r.ok() && files::is_file(probe.file("teste.pdf"));
    }
    if (std::getenv("STUDIUM_REQUIRE_PDF")) CHECK(ready);
    if (!ready) {
        std::printf("        Prévia PDF real não verificada: Pandoc/LaTeX ausentes ou incompletos.\n");
        return;
    }
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/texto.org", "#+TITLE: Teste\n\nTexto científico.\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"acao", "incluir"}});
    const auto r = cmd(s, "scriptorium composicao previa");
    CHECK(text::starts_with(files::read(r.json.str("arquivo")), "%PDF-"));
    const auto edition = root + "/.studium/edicoes/manuscrito/pdf-real";
    const auto frozen =
        cmd(s, "scriptorium edicao congela", {"pdf-real"}, {{"formato", "pdf"}, {"norma", ""}, {"sem-isolamento", ""}});
    CHECK(text::starts_with(files::read(edition + "/manuscrito.pdf"), "%PDF-"));
    CHECK(frozen.json.find("ferramentas") != nullptr);
    CHECK(cmd(s, "scriptorium edicao confere", {"pdf-real"}).status == 0);
}

TEST(compositio_leitura_por_chamada) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/primeira.org", "#+TITLE: Primeira\n\nTexto inicial.\n");
    files::write_new(root + "/Scriptorium/segunda.org", "#+TITLE: Segunda\n\nTexto final.\n* Detalhe\nMais texto.\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/primeira.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium compoe", {"Scriptorium/segunda.org"}, {{"acao", "incluir"}});
    const auto wk = work(s.ws, "tcc");
    const auto m = compile(s.ws, "tcc", work_address("manuscrito"));
    CHECK(m.blocks.size() >= 5);
    EQUAL(m.blocks[0].key, wk.sections[0].id);
    EQUAL(m.blocks[2].key, wk.sections[1].id);
    const std::string total = "/" + std::to_string(m.blocks.size());
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        for (const auto* symbols : {"auto", "ascii"}) {
            s.ws.configure({{"simbolos", symbols}});
            Screen sc(s.ws, w, h, "tcc/composicao");
            sc.press({"home", "down", "enter"});
            EQUAL(sc.code(), 145);
            EQUAL(sc.app.panel().status(), "LEITURA 3" + total);
            sc.press({"]"});
            EQUAL(sc.app.panel().status(), "LEITURA 5" + total);
            sc.press({"["});
            EQUAL(sc.app.panel().status(), "LEITURA 3" + total);
            sc.press({"["});
            EQUAL(sc.app.panel().status(), "LEITURA 1" + total);
        }
    }
    s.ws.configure({{"simbolos", "auto"}});
    use_ascii_glyphs(false);
}
TEST(compositio_ficha_editorial_por_obra) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/texto.org", "#+TITLE: Texto\n\nPesquisa experimental.\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao nova", {"Artigo"});
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"obra", "artigo"}, {"acao", "incluir"}});
    cmd(s, "agenda nova", {"Entregar artigo", "2027-04-15"}, {{"marco", ""}});
    Agenda agenda(root);
    agenda.load();
    std::string id;
    for (const auto& item : agenda.entries())
        if (item.title == "Entregar artigo") id = item.id;
    CHECK(!id.empty());
    id = cmd(s, "agenda identifica", {id}).json.str("id");
    CHECK(!id.empty());
    cmd(s, "scriptorium composicao ficha", {},
        {{"obra", "artigo"},
         {"idioma", "en-US"},
         {"resumo", "A study of distributed systems."},
         {"palavras-chave", "CAN; networks"},
         {"objetivo", "SEGREDO-OBJETIVO"},
         {"meta", "2500"},
         {"prazo", id}});
    auto wk = work(s.ws, "tcc", "artigo");
    EQUAL(wk.schema, 5);
    EQUAL(wk.editorial.word_goal, 2500);
    EQUAL(wk.editorial.deadline_id, id);
    cmd(s, "scriptorium composicao nova", {"Derivada"}, {{"de", "artigo"}});
    const auto cloned = work(s.ws, "tcc", "derivada");
    CHECK(cloned.editorial.deadline_id.empty());
    EQUAL(cloned.editorial.abstract, wk.editorial.abstract);
    perfis::Profile profile;
    profile.rules = Json::parse(R"([{"id":"A","tipo":"secao","formato":"resumo-estrangeiro","obrigatoria":true},
                                   {"id":"B","tipo":"palavras-secao","formato":"resumo-estrangeiro","min":3,"max":20},
                                   {"id":"C","tipo":"palavras-chave","formato":"resumo-estrangeiro","min":2,"max":3}])");
    for (const auto& check : perfis::check(s.ws, "tcc", profile, "artigo")) EQUAL(check.result, "cumpre");
    CHECK(work(s.ws, "tcc").editorial.abstract.empty());
    cmd(s, "scriptorium composicao afiliacao", {"Marina Duarte"}, {{"obra", "artigo"}, {"valor", "Instituto QA"}});
    const auto read = cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}});
    EQUAL(read.json.str("prazo"), "2027-04-15");
    cmd(s, "agenda adia", {id, "2027-04-20"});
    EQUAL(cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}}).json.str("prazo"), "2027-04-20");
    const auto before = work(s.ws, "tcc", "artigo").composition_bytes;
    THROWS(cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}, {"idioma", "en--US"}}));
    THROWS(cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}, {"resumo", "#+INCLUDE: arquivo"}}));
    THROWS(cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}, {"meta", "-2"}}));
    THROWS(cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}, {"prazo", "inexistente"}}));
    THROWS(cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}, {"meta", "5"}, {"revisao", "stale"}}));
    EQUAL(work(s.ws, "tcc", "artigo").composition_bytes, before);
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"obra", "artigo"}, {"formato", "org"}});
    const auto out = files::read(root + "/Scriptorium/Exportacoes/artigo.org");
    CHECK(out.find("#+LANGUAGE: en-US") != std::string::npos);
    CHECK(out.find("A study of distributed systems.") != std::string::npos);
    CHECK(out.find("Keywords: CAN; networks") != std::string::npos);
    CHECK(out.find("Instituto QA") != std::string::npos);
    CHECK(out.find("SEGREDO-OBJETIVO") == std::string::npos);
    CHECK(out.find(id) == std::string::npos);
    CHECK(out.find("2500") == std::string::npos);
    CHECK(out.find("STUDIUM_FICHA") == std::string::npos);
    const auto work_path = root + "/Scriptorium/Estrutura/artigo.org";
    auto raw = files::read(work_path);
    const auto at = raw.find("#+STUDIUM_FICHA: ");
    CHECK(at != raw.npos);
    auto malformed = raw;
    malformed.replace(at, raw.find('\n', at) - at, "#+STUDIUM_FICHA: {\"meta_palavras\":-1}");
    files::write_atomic(work_path, malformed);
    CHECK(!work(s.ws, "tcc", "artigo").problems.empty());
    THROWS(cmd(s, "scriptorium composicao ficha", {}, {{"obra", "artigo"}, {"meta", "3000"}}));
    EQUAL(files::read(work_path), malformed);
    files::write_atomic(work_path, raw);
    Screen sc(s.ws, 100, 30, "tcc/composicao/artigo");
    sc.press({"D"});
    EQUAL(sc.code(), 149);
    CHECK(sc.shows("en-US"));
    sc.press({"F3"});
    EQUAL(sc.code(), 143);
}

TEST(compositio_promocao_editorial) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    cmd(s, "notae nova", {"Ensaio do método"}, {{"id", "metodo"}, {"tipo", "ensaio"}});
    const auto n = notae::get(s.ws, "tcc", "metodo");
    const auto source = root + "/" + n.path;
    const std::string raw = "#+TITLE: Ensaio do método\n#+TAGS: INTERNAS\n#+STUDIUM_VISIBILITY: private\n\n"
                            "* Método :can:\n:PROPERTIES:\n:ID: PRIVADO1\n:END:\n"
                            "A calibração precede as medidas. [[id:privado][Conferir método]].\n"
                            "# PRIVADO2\n#+BEGIN_COMMENT\nPRIVADO3\n#+END_COMMENT\n"
                            "* Revisão :noexport:\nPRIVADO4\n** Comentário :private:\nPRIVADO5\n"
                            "** Ainda privado\nPRIVADO6\n"
                            "* Resultado\nConclusão do ensaio.\n"
                            "#+BEGIN_QUOTE\nTexto de conferência.\n#+END_QUOTE\n";
    files::write_atomic(source, raw);
    const auto preview = cmd(s, "scriptorium promove", {"metodo"});
    const auto path = preview.json.str("arquivo");
    EQUAL(path, "Scriptorium/nota-metodo.org");
    EQUAL(preview.json.str("genero"), "ensaio");
    const auto body = preview.json.str("texto"), rev = preview.json.str("revisao");
    CHECK(body.find("A calibração") != body.npos);
    CHECK(body.find("Conclusão do ensaio") != body.npos);
    CHECK(body.find("Conferir método") != body.npos);
    CHECK(body.find("PRIVADO") == body.npos && body.find("INTERNAS") == body.npos);
    CHECK(body.find("id:privado") == body.npos && body.find(":can:") == body.npos);
    CHECK(!files::exists(root + "/" + path));
    THROWS(cmd(s, "scriptorium promove", {"metodo"}, {{"confirmar", ""}}));
    files::write_atomic(source, raw + "\nNovo texto.\n");
    THROWS(cmd(s, "scriptorium promove", {"metodo"}, {{"confirmar", ""}, {"revisao", rev}}));
    files::write_atomic(source, raw);
    cmd(s, "notae estado", {"metodo", "confirmado"});
    const auto confirmed = cmd(s, "scriptorium promove", {"metodo"}).json.str("revisao");
    auto r = cmd(s, "scriptorium promove", {"metodo"}, {{"confirmar", ""}, {"revisao", confirmed}});
    CHECK(r.changed);
    EQUAL(files::read(source), raw);
    const auto copy = files::read(root + "/" + path);
    const auto record = promotion_record(copy);
    CHECK(record.has_value());
    if (record) {
        EQUAL(record->note, "metodo");
        EQUAL(record->state, "confirmado");
        EQUAL(record->source_sha256, sha256(raw));
        EQUAL(record->body_sha256, sha256(body));
    }
    const auto listed = cmd(s, "scriptorium promocoes", {}, {{"nota", "metodo"}});
    CHECK(listed.json.items().size() == 1);
    EQUAL(listed.json.items().front().str("situacao"), "conferida");
    CHECK(!listed.json.items().front().flag("texto_editado"));
    const auto links = conhecimento::link_table(s.ws, "tcc", notae::get(s.ws, "tcc", "metodo"));
    CHECK(std::any_of(links.begin(), links.end(),
                      [&](const auto& l) { return l.kind == "promoção editorial" && l.open == "arquivo:" + path; }));
    const auto w = work(s.ws, "tcc");
    CHECK(std::any_of(w.sections.begin(), w.sections.end(),
                      [&](const auto& sec) { return sec.path == path && !sec.included && sec.state == "rascunho"; }));
    cmd(s, "scriptorium compoe", {path}, {{"acao", "incluir"}});
    const auto compiled = compile(s.ws, "tcc", path);
    CHECK(!compiled.error);
    for (const auto& b : compiled.blocks) CHECK(b.content.find("STUDIUM_PROMOCAO") == b.content.npos);
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const auto exported = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(exported.find("Conclusão do ensaio") != exported.npos);
    CHECK(exported.find("STUDIUM_PROMOCAO") == exported.npos && exported.find("PRIVADO") == exported.npos);
    files::write_atomic(source, raw + "\nFonte alterada.\n");
    EQUAL(files::read(root + "/" + path), copy);
    const auto findings = audit(s.ws, "tcc", work(s.ws, "tcc"), true);
    CHECK(std::any_of(findings.begin(), findings.end(),
                      [](const auto& f) { return f.category == "promoção editorial" && f.critical; }));
    files::write_atomic(root + "/" + path, copy + "\nRevisão independente.\n");
    CHECK(cmd(s, "scriptorium promocoes").json.items().front().flag("texto_editado"));
    THROWS(cmd(s, "scriptorium promove", {"metodo"}));
}

TEST(compositio_promocao_recusas_e_previa) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    cmd(s, "notae nova", {"Nota de método"}, {{"id", "metodo"}});
    const auto n = notae::get(s.ws, "tcc", "metodo");
    const auto source = root + "/" + n.path;
    for (const auto* body :
         {"#+INCLUDE: /etc/passwd\n", "[[file:privado.org]]\n", "#+BEGIN_SRC sh\nwhoami\n#+END_SRC\n",
          "#+BEGIN_COMMENT\nSem fechamento\n", "#+FILETAGS: :noexport:\nTexto\n", "* Revisão :noexport:\nTexto\n",
          "#+TRANSCLUIR: Notae/codigo.org#id\n"}) {
        files::write_atomic(source, std::string("#+TITLE: Nota\n\n") + body);
        THROWS(cmd(s, "scriptorium promove", {"metodo"}));
    }
    files::write_atomic(source, "#+TITLE: Nota\n\nProsa para revisão.\n");
    THROWS(cmd(s, "scriptorium promove", {"metodo"}, {{"id", "../fora"}}));
    cmd(s, "notae estado", {"metodo", "hipotese"});
    THROWS(cmd(s, "scriptorium promove", {"metodo"}));
    cmd(s, "notae estado", {"metodo", "nao-classificada"});
    const auto target = root + "/Scriptorium/nota-metodo.org";
    Screen screen(s.ws, 100, 30, "tcc/nota-ficha/metodo");
    screen.press({"U"});
    EQUAL(screen.code(), 128);
    CHECK(screen.shows("Prosa para revisão."));
    files::write_atomic(source, "#+TITLE: Nota\n\nTexto revisto.\n");
    screen.app.panel().refresh();
    CHECK(screen.shows("Prosa para revisão."));
    screen.press({"F2"});
    CHECK(!files::exists(target));
    EQUAL(screen.code(), 128);
    screen.press({"R"});
    CHECK(screen.shows("Texto revisto."));
    screen.press({"F2"});
    CHECK(files::exists(target));
    CHECK(files::read(target).find("Texto revisto.") != std::string::npos);
    THROWS(cmd(s, "scriptorium promove", {"metodo"}));
    cmd(s, "notae arquiva", {"metodo"});
    THROWS(cmd(s, "scriptorium promove", {"metodo"}, {{"id", "outra"}}));
}

TEST(compositio_edicao_congelada) {
    Space s;
    s.simple();
    auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/texto.org";
    files::make_directories(root + "/Scriptorium/figuras");
    files::write_new(root + "/Scriptorium/figuras/rede.svg", "<svg viewBox='0 0 100 100'></svg>");
    files::write_new(
        root + "/" + path,
        "#+TITLE: Pesquisa\n\nResultados iniciais [cite:@silva2024].\n\n#+LABEL: fig:rede\n[[file:figuras/rede.svg]]\n\n* Privado :noexport:\nSEGREDO\n");
    files::write_atomic(
        root + "/Bibliotheca/referencias.bib",
        "@article{silva2024, author={Silva, Ana}, title={Rede}, year={2024}, journal={Revista}, note={PRIVADO}, file={/home/segredo.pdf}}\n"
        "@book{naousada, title={EXCLUIR}, author={Outra}, year={2020}}\n");
    cmd(s, "scriptorium compoe", {path}, {{"acao", "incluir"}});
    const auto options = std::map<std::string, std::string, std::less<>>{{"norma", ""}};
    const auto edition = root + "/.studium/edicoes/manuscrito/entrega-01";
    const auto r = cmd(s, "scriptorium edicao congela", {"entrega-01"}, options);
    CHECK(r.changed);
    EQUAL(r.json.str("arquivo"), std::string("manuscrito.org"));
    CHECK(r.json.str("revisao").size() == 64);
    const auto content = files::read(edition + "/manuscrito.org");
    CHECK(content.find("Resultados iniciais") != std::string::npos);
    CHECK(content.find("SEGREDO") == std::string::npos);
    CHECK(content.find("materiais/figura-1.svg") != std::string::npos);
    const auto bib = files::read(edition + "/referencias.bib");
    CHECK(bib.find("silva2024") != std::string::npos);
    CHECK(bib.find("journal") != std::string::npos);
    CHECK(bib.find("PRIVADO") == std::string::npos && bib.find("EXCLUIR") == std::string::npos &&
          bib.find("/home/") == std::string::npos);
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-01"}).status == 0);
    EQUAL(cmd(s, "scriptorium edicao abre", {"entrega-01"}).view, edition + "/manuscrito.org");
    CHECK(cmd(s, "scriptorium edicoes").rows.size() == 1);
    files::write_atomic(root + "/" + path, "#+TITLE: Pesquisa\n\nResultados corrigidos.\n");
    files::write_atomic(root + "/Scriptorium/figuras/rede.svg", "alterado");
    THROWS(cmd(s, "scriptorium edicao congela", {"entrega-01"}, options));
    EQUAL(files::read(edition + "/manuscrito.org"), content);
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-01"}).status == 0);
    auto next = cmd(s, "scriptorium edicao congela", {"entrega-02"}, options);
    CHECK(next.json.str("revisao") != r.json.str("revisao"));
    files::write_new(edition + "/extra.txt", "extra");
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-01"}).findings);
    THROWS(cmd(s, "scriptorium edicao abre", {"entrega-01"}));
    files::remove_file(edition + "/extra.txt");
    files::rename(edition + "/materiais/figura-1.svg", edition + "/figura.svg");
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-01"}).findings);
    files::rename(edition + "/figura.svg", edition + "/materiais/figura-1.svg");
    const auto before = files::read(edition + "/manifesto.json");
    files::write_atomic(edition + "/manifesto.json", before + " ");
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-01"}).findings);
    files::write_atomic(edition + "/manifesto.json", before);
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-01"}).status == 0);
    files::write_atomic(edition + "/manuscrito.org", "adulterado");
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-01"}).findings);
    CHECK(cmd(s, "scriptorium edicao confere", {"entrega-02"}).status == 0);
    THROWS(cmd(s, "scriptorium edicao congela", {"../fora"}, options));
}
TEST(compositio_edicao_conversor) {
    Space s;
    s.simple();
    auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/texto.org";
    files::write_new(root + "/" + path, "#+TITLE: Pesquisa\n\nResultados.\n");
    cmd(s, "scriptorium compoe", {path}, {{"acao", "incluir"}});
    fixture::Programs programs(s.path);
    const auto bin = s.path + "/programas/pandoc";
    files::write_new(
        bin,
        "#!/bin/sh\nif [ \"$1\" = --version ]; then echo 'pandoc 3.1'; exit 0; fi\n"
        "for a in \"$@\"; do case \"$a\" in --output=*) printf '%s\\n' 'Resultado' > \"${a#--output=}\";; esac; done\n");
    ::chmod(bin.c_str(), 0755);
    THROWS(cmd(s, "scriptorium edicao congela", {"sem-isolamento"}, {{"formato", "txt"}}));
    auto r = cmd(s, "scriptorium edicao congela", {"texto-final"}, {{"formato", "txt"}, {"sem-isolamento", ""}});
    CHECK(r.json.find("conversao") != nullptr && r.json.find("ferramentas") != nullptr);
    auto edition = root + "/.studium/edicoes/manuscrito/texto-final";
    EQUAL(files::read(edition + "/manuscrito.txt"), std::string("Resultado\n"));
    CHECK(files::is_file(edition + "/autoria.json"));
    CHECK(cmd(s, "scriptorium edicao confere", {"texto-final"}).status == 0);
    files::write_atomic(bin, "#!/bin/sh\nexit 1\n");
    THROWS(cmd(s, "scriptorium edicao congela", {"falha"}, {{"formato", "txt"}, {"sem-isolamento", ""}}));
    CHECK(!files::exists(root + "/.studium/edicoes/manuscrito/falha"));
}

TEST(compositio_edicao_bibtex_restrito) {
    using edicoes::bibliography;
    const std::string raw = "% @article{usada, junk={ignorar}}\n@string{revista={Revista}}\n"
                            "@article(usada, title={Um {Título}}, author=\"Silva, Ana\", year=2024,"
                            " note={PRIVADO}, keywords={PRIVADO}, journal={Revista})\n"
                            "@book{outra, title={Não usada}, publisher=revista}";
    const auto clean = bibliography(raw, {"usada"});
    CHECK(clean.find("Um {Título}") != std::string::npos);
    CHECK(clean.find("Silva, Ana") != std::string::npos);
    CHECK(clean.find("PRIVADO") == std::string::npos && clean.find("Não usada") == std::string::npos);
    THROWS(bibliography(raw, {"outra"}));
    THROWS(bibliography(raw, {"inexistente"}));
    THROWS(bibliography(raw + "\n@article{usada,title={Duplicada}}", {"usada"}));
    THROWS(bibliography("@article{usada,title={Incompleta}", {"usada"}));
    THROWS(bibliography("@article{usada,crossref={pai}}", {"usada"}));
    THROWS(bibliography("@article{usada,url={file:///home/arquivo}}", {"usada"}));
}
TEST(compositio_edicao_pandoc_real) {
    if (process::which("pandoc").empty()) return;
    const auto probe = process::capture({"pandoc", "--print-default-data-file", "default.csl"});
    if (!probe.ok() || probe.out.find("<style") == std::string::npos) return;
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/texto.org", "#+TITLE: Pesquisa\n\nResultado de @silva2024.\n");
    files::write_atomic(
        root + "/Bibliotheca/referencias.bib",
        "@article{silva2024, title={Medição da rede}, author={Silva, Ana}, year={2024}, journal={Revista}}\n"
        "@article{oculta, title={Não publicada}, author={Outra}, year={2025}}\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"acao", "incluir"}});
    auto r = cmd(s, "scriptorium edicao congela", {"html-real"},
                 {{"formato", "html"}, {"norma", ""}, {"sem-isolamento", ""}});
    const auto folder = root + "/.studium/edicoes/manuscrito/html-real";
    CHECK(r.changed);
    EQUAL(files::read(folder + "/estilo.csl"), probe.out);
    const auto html = files::read(folder + "/manuscrito.html");
    CHECK(html.find("Silva") != std::string::npos && html.find("2024") != std::string::npos);
    CHECK(html.find("Não publicada") == std::string::npos);
    CHECK(cmd(s, "scriptorium edicao confere", {"html-real"}).status == 0);
}

TEST(compositio_auditoria_obras_independentes) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string a = "Scriptorium/metodo.org", b = "Scriptorium/resultado.org";
    const std::string original_a = "#+TITLE: Método\n\nMétodo @metodo24.\n\n* Medição\nDados.\n";
    const std::string original_b = "#+TITLE: Resultado\n\nResultado @resultado24.\n";
    files::write_new(root + "/" + a, original_a);
    files::write_new(root + "/" + b, original_b);
    files::write_new(s.path + "/fonte-a.txt", "Método original");
    files::write_new(s.path + "/fonte-b.txt", "Resultado original");
    cmd(s, "referencia nova", {"Fonte A"},
        {{"chave", "metodo24"}, {"arquivo", s.path + "/fonte-a.txt"}, {"author", "Silva, Ana"}, {"date", "2024"}});
    cmd(s, "referencia nova", {"Fonte B"},
        {{"chave", "resultado24"},
         {"arquivo", s.path + "/fonte-b.txt"},
         {"author", "Duarte, Marina"},
         {"date", "2024"}});
    cmd(s, "projeto coautoria", {"Joana Lima"});
    cmd(s, "scriptorium composicao tipo", {"monografia"});
    cmd(s, "scriptorium composicao norma", {"APA"});
    for (const auto& path : {a, b}) cmd(s, "scriptorium compoe", {path}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao nova", {"Artigo"}, {{"tipo", "artigo"}});
    cmd(s, "scriptorium composicao norma", {"IEEE"}, {{"obra", "artigo"}});
    cmd(s, "scriptorium autoria define", {"Joana Lima"}, {{"obra", "artigo"}});
    for (const auto& path : {b, a}) cmd(s, "scriptorium compoe", {path}, {{"acao", "incluir"}, {"obra", "artigo"}});
    for (const auto& obra : {"artigo", "manuscrito"}) {
        EQUAL(cmd(s, "scriptorium composicao audita", {}, {{"obra", obra}}).status, 0);
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"obra", obra}, {"formato", "org"}});
    }
    const auto mono = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    const auto article = files::read(root + "/Scriptorium/Exportacoes/artigo.org");
    CHECK(mono.find("Método [cite:@metodo24]") < mono.find("Resultado [cite:@resultado24]"));
    CHECK(article.find("Resultado [cite:@resultado24]") < article.find("Método [cite:@metodo24]"));
    CHECK(article.find("#+AUTHOR: Joana Lima") != article.npos &&
          article.find("#+AUTHOR: Marina Duarte") == article.npos);
    EQUAL(work(s.ws, "tcc").citation, std::string("APA"));
    EQUAL(work(s.ws, "tcc", "artigo").citation, std::string("IEEE"));
    EQUAL(files::read(root + "/" + a), original_a);
    EQUAL(files::read(root + "/" + b), original_b);
    // A failing citation/source in a text no longer included in the article only stops the monograph.
    cmd(s, "scriptorium compoe", {a}, {{"acao", "excluir"}, {"obra", "artigo"}});
    const auto rec = bib::get(s.ws, "tcc", "metodo24");
    files::write_atomic(root + "/" + rec.get("file"), "Fonte modificada");
    auto findings = audit(s.ws, "tcc", work(s.ws, "tcc"));
    CHECK(std::any_of(findings.begin(), findings.end(), [](const Finding& f) {
        return f.critical && f.category == "integridade da fonte" && f.detail.find("@metodo24") != f.detail.npos;
    }));
    THROWS(cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"confirmar", ""}}));
    EQUAL(files::read(root + "/Scriptorium/Exportacoes/manuscrito.org"), mono);
    EQUAL(cmd(s, "scriptorium composicao audita", {}, {{"obra", "artigo"}}).status, 0);
    files::make_directories(root + "/Bibliotheca/Estilos");
    files::write_new(root + "/Bibliotheca/Estilos/ieee.csl",
                     "<style xmlns='http://purl.org/net/xbiblio/csl' version='1.0'><info><title>IEEE</title>"
                     "<id>urn:studium:ieee-teste</id></info><citation><layout><text variable='title'/>"
                     "</layout></citation></style>");
    cmd(s, "scriptorium edicao congela", {"artigo-rev1"}, {{"obra", "artigo"}, {"formato", "org"}});
    const auto frozen = root + "/.studium/edicoes/artigo/artigo-rev1";
    const auto bib = files::read(frozen + "/referencias.bib");
    CHECK(bib.find("resultado24") != bib.npos && bib.find("metodo24") == bib.npos);
    EQUAL(cmd(s, "scriptorium edicao confere", {"artigo-rev1"}, {{"obra", "artigo"}}).status, 0);
    files::write_atomic(root + "/" + rec.get("file"), "Método original");
    CHECK(::unlink((root + "/" + rec.get("file")).c_str()) == 0);
    EQUAL(cmd(s, "scriptorium composicao audita").status, 1);
}

TEST(compositio_auditoria_canais_publicos) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/estudo.org";
    const std::string prefix = "#+TITLE: Estudo\n\n";
    files::write_new(root + "/" + path, prefix + "Texto publicável.\n");
    cmd(s, "scriptorium compoe", {path}, {{"acao", "incluir"}});
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const auto target = root + "/Scriptorium/Exportacoes/manuscrito.org";
    const auto previous = files::read(target);
    for (const std::string& body :
         {"Ver [[file:../Scriptorium/privado.org][anotações]].\n"s, "#+INCLUDE: /etc/passwd\n"s,
          "#+BEGIN_QUOTE\n#+SETUPFILE: ../privado.org\n#+END_QUOTE\n"s,
          "#+BEGIN_EXPORT latex\n\\input{segredo}\n#+END_EXPORT\n"s, "#+FILETAGS: :noexport:\nTexto reservado.\n"s,
          "#+CAPTION: Dados de @ausente.\n| medida | valor |\n| a | 2 |\n"s}) {
        files::write_atomic(root + "/" + path, prefix + body);
        const auto found = audit(s.ws, "tcc", work(s.ws, "tcc"));
        CHECK(std::any_of(found.begin(), found.end(),
                          [&](const Finding& f) { return f.critical && f.path == path && f.line >= 3; }));
        for (const auto& fmt : {"org", "html", "pdf"})
            THROWS(cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", fmt}, {"confirmar", ""}}));
        EQUAL(files::read(target), previous);
    }
    files::write_atomic(root + "/" + path, prefix + "Texto.\n\n#+BEGIN_COMMENT\nSEGREDO\n#+END_COMMENT\n"
                                                    "#+BEGIN_SRC sh\ncat /tmp/exemplo\n# @nao-e-citacao\n"
                                                    "#+END_SRC\n");
    cmd(s, "scriptorium composicao ficha", {}, {{"resumo", "Resultado @chaveausente."}});
    EQUAL(cmd(s, "scriptorium composicao audita").status, 1);
    cmd(s, "scriptorium composicao ficha", {}, {{"resumo", "Resultado sem citação."}});
    auto found = audit(s.ws, "tcc", work(s.ws, "tcc"));
    CHECK(std::none_of(found.begin(), found.end(), [](const Finding& f) { return f.critical; }));
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"confirmar", ""}});
    const auto out = files::read(target);
    CHECK(out.find("SEGREDO") == out.npos && out.find("cat /tmp/exemplo") != out.npos);
    std::string many = prefix + "Texto.\n";
    for (int i = 0; i < 2001; ++i) many += "#+PENDENTE: observação " + std::to_string(i) + "\n";
    files::write_atomic(root + "/" + path, many);
    found = audit(s.ws, "tcc", work(s.ws, "tcc"));
    CHECK(found.size() <= 2001 && std::any_of(found.begin(), found.end(), [](const Finding& f) {
              return f.critical && f.category == "auditoria incompleta";
          }));
    THROWS(cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"confirmar", ""}}));
    EQUAL(files::read(target), out);
}

TEST(compositio_publicacao_concorrente) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/texto.org", "#+TITLE: Estudo\n\nResultado @silva24.\n");
    files::write_atomic(root + "/Bibliotheca/referencias.bib",
                        "@article{silva24,title={Fonte},author={Silva},year={2024},note={PRIVADO}}\n"
                        "@article{oculta,title={NAO-CITADA},year={2024}}\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"acao", "incluir"}});
    const auto target = root + "/Scriptorium/Exportacoes/manuscrito.html";
    files::make_directories(files::parent(target));
    files::write_new(target, "Anterior");
    fixture::Programs programs(s.path);
    const auto tool = s.path + "/programas/pandoc";
    files::write_new(tool, "#!/bin/sh\nif [ \"$1\" = --version ]; then echo 'pandoc 3.1'; exit 0; fi\n"
                           "for a in \"$@\"; do case \"$a\" in\n"
                           "--bibliography=*) b=\"${a#--bibliography=}\";;\n"
                           "--output=*) o=\"${a#--output=}\";; esac; done\n"
                           "usada=nao\n"
                           "while IFS= read -r line; do case \"$line\" in\n"
                           "*PRIVADO*|*NAO-CITADA*) echo 'bibliografia não seletiva' >&2; exit 3;;\n"
                           "*silva24*) usada=sim;; esac; done < \"$b\"\n"
                           "[ \"$usada\" = sim ] || { echo 'chave ausente' >&2; exit 2; }\n"
                           "printf '<html>nova</html>' > \"$o\"\n"
                           "printf 'Outra publicação' > '" +
                               target + "'\n");
    ::chmod(tool.c_str(), 0755);
    // An unrelated converter error is not evidence of a publication conflict.
    std::string error;
    try {
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "html"}, {"confirmar", ""}, {"norma", ""}});
    } catch (const Error& e) {
        error = e.what();
    }
    if (error.find("O destino mudou durante a exportação") == std::string::npos)
        check::fail(__FILE__, __LINE__, "Conflito não detectado; diagnóstico: " + error);
    EQUAL(files::read(target), std::string("Outra publicação"));
    // Duplicate keys are found even without invoking a converter.
    files::write_atomic(root + "/Bibliotheca/referencias.bib",
                        "@article{silva24,title={A}}\n@article{silva24,title={B}}\n");
    EQUAL(cmd(s, "scriptorium composicao audita").status, 1);
}

TEST(compositio_auditoria_rigor_interface) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/redacao.org",
                     "#+TITLE: Redação\n\nTexto.\n#+PENDENTE: comprovar resultado\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/redacao.org"}, {{"acao", "incluir"}});
    for (const auto& [width, height] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen screen(s.ws, width, height, "tcc/composicao");
        CHECK(screen.code() == 143);
        screen.press({"tab", "R"});
        CHECK(screen.code() == 143 && screen.shows("AUDITORIA RIGOROSA"));
        CHECK(screen.shows("crítico"));
        screen.press({"R"});
        CHECK(screen.code() == 143 && !screen.shows("AUDITORIA RIGOROSA"));
    }
}
