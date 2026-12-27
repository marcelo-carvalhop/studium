#include "check.hpp"
#include "fixture.hpp"
#include "core/bibliotheca.hpp"
#include "base/csv.hpp"
#include "base/process.hpp"
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <utime.h>
#include "core/history.hpp"
#include "core/notae.hpp"
using namespace studium;
using fixture::Screen;
using fixture::Space;

namespace {
Result run(Space& s, std::string_view name, Arguments a = {}) {
    Context c{s.ws, "tcc", false};
    for (const auto& k : commands())
        if (k.name == name) return k.run(c, a);
    throw Error("Comando ausente.");
}
Arguments reference(Space& s, std::string key = "can2027") {
    Arguments a;
    a.words = {"Estudo experimental de CAN"};
    a.options = {{"chave", key},
                 {"arquivo", s.path + "/source.txt"},
                 {"author", "Pereira, Marcelo and Duarte, Marina"},
                 {"date", "2027-03-02"},
                 {"doi", "10.1234/example"},
                 {"tags", "CAN FD, metodologia"},
                 {"publisher", "Universidade"}};
    return a;
}
void fixture_source(Space& s) {
    s.simple();
    files::write_new(s.path + "/source.txt", "Fonte sintética para testes, não uma publicação real.\n");
}
Arguments key(std::string k = "can2027") {
    Arguments a;
    a.words = {k};
    return a;
}
}  // namespace
TEST(cadastro_fonte_obrigatoria_duplicata_e_integridade) {
    Space s;
    fixture_source(s);
    auto a = reference(s);
    auto no = a;
    no.options.erase("arquivo");
    THROWS(run(s, "referencia nova", no));
    CHECK(bib::list(s.ws, "tcc").empty());
    run(s, "referencia nova", a);
    auto r = bib::get(s.ws, "tcc", "can2027");
    CHECK(!r.legacy);
    CHECK(!r.retired());
    EQUAL(r.get("sha256").size(), size_t{64});
    EQUAL(files::read(s.ws.project_path("tcc") + "/" + r.get("file")), files::read(s.path + "/source.txt"));
    THROWS(run(s, "referencia nova", reference(s, "outra")));
    auto b = reference(s, "outra");
    b.options["duplicata"] = "sim";
    run(s, "referencia nova", b);
    EQUAL(bib::list(s.ws, "tcc").size(), size_t{2});
    EQUAL(s.ws.references("tcc").size(), size_t{2});
    auto broken = reference(s, "invalida");
    broken.options["date"] = "2027-02-30";
    THROWS(run(s, "referencia nova", broken));
    auto link = s.path + "/link.txt";
    CHECK(::symlink((s.path + "/source.txt").c_str(), link.c_str()) == 0);
    broken = reference(s, "invalida");
    broken.options["arquivo"] = link;
    broken.options["duplicata"] = "sim";
    THROWS(run(s, "referencia nova", broken));
}
TEST(retirada_restauracao_exportacao_e_versoes) {
    Space s;
    fixture_source(s);
    run(s, "referencia nova", reference(s));
    auto root = s.ws.project_path("tcc");
    auto original = bib::get(s.ws, "tcc", "can2027").get("file");
    files::write_new(s.path + "/new.txt", "Nova versão.");
    auto a = key();
    a.options["arquivo"] = s.path + "/new.txt";
    run(s, "referencia atualiza", a);
    CHECK(files::is_file(root + "/" + original));
    EQUAL(files::read(root + "/" + original), files::read(s.path + "/source.txt"));
    run(s, "referencia retira", key());
    CHECK(bib::get(s.ws, "tcc", "can2027").retired());
    CHECK(s.ws.references("tcc").empty());
    run(s, "referencia restaura", key());
    EQUAL(s.ws.references("tcc").size(), size_t{1});
    auto edit = key();
    edit.options["publisher"] = "Outro";
    run(s, "referencia altera", edit);
    CHECK(files::read(root + "/Bibliotheca/referencias.bib").find("Outro") != std::string::npos);
    for (auto format : {"bibtex", "biblatex", "ris", "csl-json"}) {
        Arguments exp;
        exp.words = {format};
        std::string path = "Bibliotheca/Exportacoes/" + std::string(format) + ".out";
        exp.options["saida"] = path;
        run(s, "referencia exporta", exp);
        CHECK(files::read(root + "/" + path).find("can2027") != std::string::npos);
        THROWS(run(s, "referencia exporta", exp));
    }
    auto tag = key();
    tag.words.push_back("Resultados");
    run(s, "referencia etiqueta", tag);
    CHECK(bib::get(s.ws, "tcc", "can2027").get("tags").find("Resultados") != std::string::npos);
    tag.options["remove"] = "sim";
    run(s, "referencia etiqueta", tag);
    CHECK(bib::get(s.ws, "tcc", "can2027").get("tags").find("Resultados") == std::string::npos);
    auto h = files::read(root + "/" + bib::timeline("can2027"));
    CHECK(h.find("retirada") != std::string::npos);
    CHECK(h.find("restaurada") != std::string::npos);
}
TEST(legado_incorporado_sem_perda) {
    Space s;
    fixture_source(s);
    auto r = s.ws.project_path("tcc");
    const std::string original =
        "% meu comentário\n@article{legado,\n title={Artigo anterior},\n author={Silva, Ana},\n year={2020},\n doi={10.1234/legacy},\n unknown={preservar}\n}\n@book{outro, title={Livro}}\n";
    files::write_atomic(r + "/Bibliotheca/referencias.bib", original);
    CHECK(bib::get(s.ws, "tcc", "legado").legacy);
    auto a = key("legado");
    a.options["arquivo"] = s.path + "/source.txt";
    run(s, "referencia adota", a);
    auto rec = bib::get(s.ws, "tcc", "legado");
    CHECK(!rec.legacy);
    EQUAL(rec.get("doi"), "10.1234/legacy");
    CHECK(files::read(r + "/" + bib::directory("legado") + "/legado.bib").find("unknown={preservar}") !=
          std::string::npos);
    CHECK(files::read(r + "/Bibliotheca/referencias.bib").find("@book{outro, title={Livro}}") != std::string::npos);
    EQUAL(s.ws.references("tcc").size(), size_t{2});
    run(s, "referencia retira", key("legado"));
    EQUAL(s.ws.references("tcc").size(), size_t{1});
}
TEST(notas_ensaios_estilos_e_telas) {
    Space s;
    fixture_source(s);
    run(s, "referencia nova", reference(s));
    auto a = key();
    a.words.push_back("Comentário");
    run(s, "referencia nota", a);
    run(s, "referencia ensaio", a);
    auto r = s.ws.project_path("tcc");
    const std::string n = "Notae/Referencias/can2027/Notas/comentario.org",
                      e = "Notae/Referencias/can2027/Ensaios/comentario.org";
    CHECK(files::is_file(r + "/" + n));
    CHECK(files::read(r + "/" + e).find("* Argumentação") != std::string::npos);
    EQUAL(bib::note_edited(r, n).size(), size_t{1});
    auto hist = files::read(r + "/" + bib::timeline("can2027"));
    CHECK(hist.find("nota editada") != std::string::npos);
    CHECK(hist.find("ensaio criado") != std::string::npos);
    Screen screen(s.ws, 100, 30, "tcc/bibliotheca");
    CHECK(screen.shows("can2027"));
    screen.press({"d", "enter"});
    CHECK(screen.shows("retirada"));
    screen.press({"h"});
    CHECK(!screen.shows("can2027"));
    screen.press({"h", "r", "enter"});
    CHECK(screen.shows("can2027"));
    screen.press({"enter"});
    EQUAL(screen.code(), 112);
    screen.press({"h"});
    EQUAL(screen.code(), 114);
    screen.press({"q", "e"});
    EQUAL(screen.code(), 113);
    screen.press({"esc", "q", "c"});
    EQUAL(screen.code(), 116);
    CHECK(screen.shows("ABNT"));
    const std::string style =
        "<?xml version=\"1.0\"?><style xmlns=\"http://purl.org/net/xbiblio/csl\" version=\"1.0\" class=\"in-text\"><info><title>Teste local</title><id>https://example.invalid/teste</id><updated>2027-03-22T00:00:00+00:00</updated></info><citation><layout><text variable=\"title\"/></layout></citation><bibliography><layout><text variable=\"title\"/></layout></bibliography></style>";
    files::write_new(s.path + "/teste.csl", style);
    Arguments st;
    st.words = {"teste"};
    st.options["arquivo"] = s.path + "/teste.csl";
    run(s, "referencia estilo instala", st);
    CHECK(files::is_file(r + "/Bibliotheca/Estilos/teste.csl"));
    if (!process::which("pandoc").empty()) {
        Arguments exp;
        exp.words = {"csl"};
        exp.options["estilo"] = "teste";
        exp.options["saida"] = "Bibliotheca/Exportacoes/teste.txt";
        run(s, "referencia exporta", exp);
        CHECK(files::read(r + "/Bibliotheca/Exportacoes/teste.txt").find("Estudo experimental") != std::string::npos);
    }
}
TEST(captura_web_com_curl_simulado) {
    Space s;
    fixture_source(s);
    auto bin = s.path + "/bin";
    files::make_directory(bin);
    files::write_new(
        bin + "/curl",
        "#!/bin/sh\nwhile [ $# -gt 0 ]; do\n if [ \"$1\" = '--output' ]; then shift; printf '<html>Fonte sintética</html>' > \"$1\"; fi\n if [ \"$1\" = 'https://example.invalid/falha' ]; then exit 22; fi\n shift\ndone\nprintf 'text/html'\n");
    ::chmod((bin + "/curl").c_str(), 0755);
    std::string old = ::getenv("PATH");
    ::setenv("PATH", (bin + ":" + old).c_str(), 1);
    try {
        auto a = reference(s);
        a.options.erase("arquivo");
        a.options["captura"] = "https://example.invalid/teste";
        run(s, "referencia nova", a);
        auto rec = bib::get(s.ws, "tcc", "can2027");
        EQUAL(rec.get("accessed"), "2027-03-22");
        fixture::clock("2027-03-23T11:00");
        run(s, "referencia atualiza", key());
        auto updated = bib::get(s.ws, "tcc", "can2027");
        EQUAL(updated.get("accessed"), "2027-03-23");
        CHECK(updated.get("file") != rec.get("file"));
        fixture::clock("2027-03-24T11:00");
        auto fail = key();
        fail.options["captura"] = "https://example.invalid/falha";
        THROWS(run(s, "referencia atualiza", fail));
        EQUAL(bib::get(s.ws, "tcc", "can2027").get("accessed"), "2027-03-23");
    } catch (...) {
        ::setenv("PATH", old.c_str(), 1);
        throw;
    }
    ::setenv("PATH", old.c_str(), 1);
}
TEST(importacao_bibliotecas_pendentes_e_filtros) {
    Space s;
    fixture_source(s);
    auto source = s.path + "/acervo.json";
    files::write_new(
        source,
        R"([{"id":"lamport1978","type":"article-journal","title":"Time and clocks","author":[{"family":"Lamport","given":"Leslie"}],"issued":{"date-parts":[[1978,7]]},"container-title":"Communications of the ACM","DOI":"10.1145/359545.359563"},{"id":"same-doi","type":"article-journal","title":"Duplicate","DOI":"10.1145/359545.359563"},{"id":"tese","type":"thesis","title":"Pesquisa experimental","author":[{"family":"Silva","given":"Ana"}],"issued":{"date-parts":[[2023]]}}])");
    Arguments a;
    a.words = {source};
    a.options["prever"] = "sim";
    auto preview = run(s, "referencia importa", a);
    CHECK(preview.message.find("2 candidatas") != std::string::npos);
    CHECK(bib::list(s.ws, "tcc").empty());
    a.options.clear();
    auto imported = run(s, "referencia importa", a);
    CHECK(imported.message.find("2 importadas") != std::string::npos);
    auto rec = bib::get(s.ws, "tcc", "lamport1978");
    CHECK(rec.missing);
    EQUAL(rec.get("date"), "1978-07");
    EQUAL(rec.get("journal"), "Communications of the ACM");
    CHECK(rec.data.has("provenance"));
    CHECK(files::is_file(s.ws.project_path("tcc") + "/" + rec.get("import_archive")));
    CHECK(s.ws.references("tcc").empty());
    CHECK(bib::matches(
        rec,
        bib::parse_filter("autor=lamport; periodico=ACM; tipo=artigo; de=1970; ate=1980; sem-fonte; nao-consultadas")));
    CHECK(!bib::matches(rec, bib::parse_filter("ano=2020")));
    Arguments filter;
    filter.options = {{"tipo", "thesis"}, {"autor", "Silva"}};
    auto result = run(s, "referencia lista", filter);
    EQUAL(result.rows.size(), size_t{1});
    EQUAL(result.rows.front().front(), "tese");
    Arguments attach = key("lamport1978");
    attach.options["arquivo"] = s.path + "/source.txt";
    run(s, "referencia atualiza", attach);
    CHECK(!bib::get(s.ws, "tcc", "lamport1978").missing);
    EQUAL(s.ws.references("tcc").size(), size_t{1});
    Arguments exp;
    exp.words = {"bibtex"};
    exp.options["saida"] = "Bibliotheca/Exportacoes/pendentes.bib";
    CHECK(run(s, "referencia exporta", exp).message.find("1 sem fonte") != std::string::npos);
    exp.options["saida"] = "Bibliotheca/Exportacoes/todas.bib";
    exp.options["sem-fonte"] = "sim";
    run(s, "referencia exporta", exp);
    CHECK(files::read(s.ws.project_path("tcc") + "/Bibliotheca/Exportacoes/todas.bib").find("tese") !=
          std::string::npos);
    auto open = run(s, "referencia fonte", key("lamport1978"));
    CHECK(!open.view.empty());
    EQUAL(bib::get(s.ws, "tcc", "lamport1978").consultations, 0);
    Context ctx{s.ws, "tcc", false};
    bib::record_access(ctx, open.view_reference, open.view);
    auto visited = bib::get(s.ws, "tcc", "lamport1978");
    EQUAL(visited.consultations, 1);
    CHECK(!visited.last_consulted.empty());
    CHECK(!bib::matches(visited, bib::parse_filter("nao-consultadas")));
    fixture::clock("2027-03-24T09:10");
    bib::record_access(ctx, open.view_reference, open.view);
    visited = bib::get(s.ws, "tcc", "lamport1978");
    EQUAL(visited.consultations, 2);
    CHECK(visited.last_consulted.find("2027-03-24") != std::string::npos);
    CHECK(visited.get("accessed").empty());
    auto imported_again = run(s, "referencia importa", a);
    CHECK(imported_again.message.find("0 importadas") != std::string::npos);
    Screen screen(s.ws, 120, 36, "tcc/bibliotheca");
    screen.press({"b"}).type("tipo=thesis; sem-fonte").press({"enter"});
    CHECK(screen.shows("tese"));
    CHECK(!screen.shows("lamport1978"));
    screen.press({"b", "esc"});
    CHECK(screen.shows("lamport1978"));
    // UX-004: without the filter the cursor stays on the reference chosen with it; g goes to the first one.
    CHECK(screen.app.panel().place() == "tese");
    screen.press({"g", "s"});  // first reference in sort order, source is a local text file
    EQUAL(bib::get(s.ws, "tcc", "lamport1978").consultations, 3);
}
TEST(importacao_pandoc_bibtex_e_ris) {
    if (process::which("pandoc").empty()) return;
    Space s;
    fixture_source(s);
    auto file = s.path + "/acervo.bib";
    files::write_new(
        file,
        "@article{chave, title={Artigo de teste}, author={Silva, Ana}, year={2020}, journal={Revista}, file={:/tmp/never-open.pdf:PDF}}");
    Arguments a;
    a.words = {file};
    run(s, "referencia importa", a);
    auto rec = bib::get(s.ws, "tcc", "chave");
    CHECK(rec.missing);
    EQUAL(rec.get("journal"), "Revista");
    EQUAL(rec.get("author"), "Silva, Ana");
    file = s.path + "/acervo.ris";
    files::write_new(file, "TY  - THES\nID  - outra\nTI  - Tese de teste\nAU  - Souza, Bia\nPY  - 2021\nER  - \n");
    a.words = {file};
    run(s, "referencia importa", a);
    rec = bib::get(s.ws, "tcc", "outra");
    CHECK(rec.missing);
    EQUAL(rec.get("type"), "thesis");
    EQUAL(rec.get("date"), "2021");
}
TEST(doi_extracao_proveniencia_e_falha) {
    Space s;
    fixture_source(s);
    auto bin = s.path + "/bin";
    files::make_directory(bin);
    files::write_new(bin + "/curl", R"SH(#!/bin/sh
case "$*" in
 *api.crossref.org/works/10.1234/lookup*) printf '%s' '{"message":{"DOI":"10.1234/lookup","title":["Título registrado"],"type":"journal-article","author":[{"family":"Silva","given":"Ana"}],"container-title":["Revista"],"issued":{"date-parts":[[2021,5,2]]},"publisher":"Publicador"}}';;
 *doi.org/10.1234/fallback*) printf '%s' '{"DOI":"10.1234/fallback","title":"Outra fonte","type":"dataset"}';;
 *) exit 22;;
esac
)SH");
    files::write_new(bin + "/pdfinfo",
                     "#!/bin/sh\nprintf 'Title: Documento\nAuthor: Almeida, Rui\nCreationDate: 2020\n'\n");
    files::write_new(bin + "/pdftotext", "#!/bin/sh\nprintf 'doi: 10.1234/lookup\n'\n");
    for (auto f : {"curl", "pdfinfo", "pdftotext"}) ::chmod((bin + "/" + f).c_str(), 0755);
    std::string old = ::getenv("PATH");
    ::setenv("PATH", (bin + ":" + old).c_str(), 1);
    try {
        auto a = key("https://doi.org/10.1234/lookup");
        auto preview = run(s, "referencia consulta-doi", a);
        EQUAL(preview.json.str("date"), "2021-05-02");
        CHECK(bib::list(s.ws, "tcc").empty());
        a.options["chave"] = "doi";
        run(s, "referencia importa-doi", a);
        auto rec = bib::get(s.ws, "tcc", "doi");
        CHECK(rec.missing);
        EQUAL(rec.get("journal"), "Revista");
        EQUAL(rec.get("doi"), "10.1234/lookup");
        THROWS(run(s, "referencia importa-doi", a));
        auto fallback = key("10.1234/fallback");
        fallback.options["chave"] = "fallback";
        run(s, "referencia importa-doi", fallback);
        EQUAL(bib::get(s.ws, "tcc", "fallback").get("type"), "dataset");
        THROWS(run(s, "referencia importa-doi", key("10.1234/failure")));
        auto a2 = reference(s, "pdf");
        a2.words = {"Título manual"};
        a2.options.erase("doi");
        a2.options.erase("author");
        a2.options.erase("date");
        a2.options.erase("publisher");
        files::write_new(s.path + "/source.pdf", "PDF sintético");
        a2.options["arquivo"] = s.path + "/source.pdf";
        run(s, "referencia nova", a2);
        auto extract = key("pdf");
        extract.options["online"] = "sim";
        extract.options["duplicata"] = "sim";
        run(s, "referencia extrai", extract);
        rec = bib::get(s.ws, "tcc", "pdf");
        EQUAL(rec.get("title"), "Título manual");
        EQUAL(rec.get("author"), "Almeida, Rui");
        EQUAL(rec.get("doi"), "10.1234/lookup");
        EQUAL(rec.get("date"), "2021-05-02");
        auto p = rec.data.find("provenance");
        CHECK(p && p->find("date") && p->find("date")->str("source") == "Crossref");
        auto edit = key("pdf");
        edit.options["date"] = "2022";
        edit.options["duplicata"] = "sim";
        run(s, "referencia altera", edit);
        run(s, "referencia completa", extract);
        EQUAL(bib::get(s.ws, "tcc", "pdf").get("date"), "2022");
        files::write_new(s.path + "/new.pdf", "Outro PDF sintético");
        auto imp = key(s.path + "/new.pdf");
        imp.options = {{"chave", "novo"}, {"online", "sim"}, {"duplicata", "sim"}, {"titulo", "Título informado"}};
        run(s, "referencia importa-pdf", imp);
        auto novo = bib::get(s.ws, "tcc", "novo");
        CHECK(!novo.missing);
        EQUAL(novo.get("title"), "Título informado");
        EQUAL(novo.get("date"), "2021-05-02");
        EQUAL(novo.get("type"), "article");
    } catch (...) {
        ::setenv("PATH", old.c_str(), 1);
        throw;
    }
    ::setenv("PATH", old.c_str(), 1);
}

// A file chosen in Downloads comes into the project and leaves where it was: a short name in the folder, the long
// one kept in the ficha. The sources stay out of the history, which keeps their SHA-256 in the ficha; a project of an
// older version learns it at its first change in the Bibliotheca, in a version of its own.
TEST(fonte_movida_para_o_projeto_e_fora_do_historico) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History(root).start("Marina Duarte");
    CHECK(files::read(root + "/.gitignore").find(std::string(History::kSources)) != std::string::npos);
    // As an older version left it: no rule, and a source in the history.
    files::write_atomic(root + "/.gitignore", "*~\n");
    files::make_directories(root + "/Bibliotheca/Referencias/antiga/Fontes");
    files::write_new(root + "/Bibliotheca/Referencias/antiga/Fontes/0001.txt", "Fonte antiga.\n");
    History(root).record("Projeto de uma versão anterior", "Marina Duarte");
    bool ok = false;
    CHECK(History(root).ask({"ls-files"}, &ok).find("antiga/Fontes/0001.txt") != std::string::npos);

    const std::string downloads = files::home() + "/Downloads";
    files::make_directories(downloads);
    const std::string original = "Um nome muito longo vindo da internet - Davis et al 2007 (1).txt";
    files::write_new(downloads + "/" + original, "Fonte baixada.\n");
    Arguments a;
    a.words = {"Fonte baixada"};
    a.options = {{"arquivo", downloads + "/" + original}, {"mover", "sim"}, {"chave", "baixada"}};
    const Result r = run(s, "referencia nova", a);
    CHECK(r.message.find("saiu de ~/Downloads") != std::string::npos);
    CHECK(!files::exists(downloads + "/" + original));
    const auto rec = bib::get(s.ws, "tcc", "baixada");
    EQUAL(rec.get("file"), std::string("Bibliotheca/Referencias/baixada/Fontes/0001.txt"));
    EQUAL(files::read(root + "/" + rec.get("file")), std::string("Fonte baixada.\n"));
    const Json* sources = rec.data.find("sources");
    CHECK(sources && !sources->items().empty() && sources->items().back().str("original") == original);

    const std::string tracked = History(root).ask({"ls-files"}, &ok);
    CHECK(tracked.find("Fontes/") == std::string::npos);  // the old source too, which stays in the folder
    CHECK(tracked.find("baixada/registro.json") != std::string::npos);
    CHECK(files::is_file(root + "/Bibliotheca/Referencias/antiga/Fontes/0001.txt"));
    CHECK(files::read(root + "/.gitignore").find("*~\n") == 0);  // the lines of the person stay first
    CHECK(History(root).ask({"log", "--format=%s"}, &ok).find("fontes fora do histórico") != std::string::npos);
    EQUAL(History(root).ask({"status", "--porcelain"}, &ok), std::string());
    CHECK(History(root).size() > 0);

    // Without --mover, the file is copied and stays where it was.
    files::write_new(downloads + "/outra.txt", "Outra fonte.\n");
    Arguments b;
    b.words = {"Outra fonte"};
    b.options = {{"arquivo", downloads + "/outra.txt"}, {"chave", "outra"}};
    run(s, "referencia nova", b);
    CHECK(files::exists(downloads + "/outra.txt"));

    // An old version of a source, restored, comes back to the folder and stays out of the history.
    const std::string added = text::trim(History(root).ask(
        {"log", "--format=%h", "--diff-filter=A", "--", "Bibliotheca/Referencias/antiga/Fontes/0001.txt"}, &ok));
    History h(root);
    h.load();
    h.restore(added, "Bibliotheca/Referencias/antiga/Fontes/0001.txt", "Marina Duarte");
    CHECK(History(root).ask({"ls-files"}, &ok).find("Fontes/") == std::string::npos);
}

// The short key of an imported reference, as citation keys are usually written, even for a long title.
TEST(chave_curta_na_importacao) {
    Space s;
    fixture_source(s);
    const std::string bin = s.path + "/bin";
    files::make_directories(bin);
    files::write_new(bin + "/pdfinfo",
                     "#!/bin/sh\nprintf 'Title: Controller Area Network (CAN) schedulability analysis: Refuted, "
                     "revisited and revised\\nAuthor: Davis, Robert I. and Burns, Alan\\n'\n");
    files::write_new(bin + "/pdftotext", "#!/bin/sh\nexit 0\n");
    for (auto f : {"pdfinfo", "pdftotext"}) ::chmod((bin + "/" + f).c_str(), 0755);
    const std::string old = ::getenv("PATH");
    ::setenv("PATH", (bin + ":" + old).c_str(), 1);
    files::write_new(s.path + "/artigo.pdf", "PDF sintético");
    Arguments a;
    a.words = {s.path + "/artigo.pdf"};
    run(s, "referencia importa-pdf", a);
    CHECK(bib::get(s.ws, "tcc", "daviscontroller").get("title").find("Refuted") != std::string::npos);

    // Without an author: the first words of the title that say something.
    files::write_atomic(bin + "/pdfinfo",
                        "#!/bin/sh\nprintf 'Title: Trends in the Automotive Communication Systems\\n'\n");
    ::chmod((bin + "/pdfinfo").c_str(), 0755);
    files::write_new(s.path + "/outro.pdf", "Outro PDF sintético");
    a.words = {s.path + "/outro.pdf"};
    run(s, "referencia importa-pdf", a);
    ::setenv("PATH", old.c_str(), 1);
    EQUAL(bib::get(s.ws, "tcc", "trends-automotive-communication-systems").get("title"),
          std::string("Trends in the Automotive Communication Systems"));
}

// STU118: the folder of downloads, the newest file first, its long name cut in the middle; Enter brings it in and
// the file leaves Downloads. A PDF without a title is named after the file, to be confirmed in the ficha.
TEST(importacao_pela_tela) {
    Space s;
    fixture_source(s);
    run(s, "referencia nova", reference(s));
    const std::string bin = s.path + "/bin";
    files::make_directories(bin);
    files::write_new(bin + "/pdfinfo", "#!/bin/sh\nprintf 'Producer: teste\\n'\n");
    files::write_new(bin + "/pdftotext", "#!/bin/sh\nexit 0\n");
    for (auto f : {"pdfinfo", "pdftotext"}) ::chmod((bin + "/" + f).c_str(), 0755);
    const std::string old = ::getenv("PATH");
    ::setenv("PATH", (bin + ":" + old).c_str(), 1);
    const std::string downloads = files::home() + "/Downloads";
    files::make_directories(downloads + "/Artigos");
    const std::string name = "Davis_2007_Controller_Area_Network_(CAN)_schedulability_analysis_revised (1).pdf";
    files::write_new(downloads + "/" + name, "PDF sintético sem título");
    files::write_new(downloads + "/anotacoes.txt", "Anotações.");
    struct ::utimbuf older {
        1600000000, 1600000000
    };
    ::utime((downloads + "/anotacoes.txt").c_str(), &older);

    Screen screen(s.ws, 100, 30, "tcc/bibliotheca");
    screen.press({"i"});
    EQUAL(screen.code(), 118);
    CHECK(screen.shows("~/Downloads"));
    CHECK(screen.shows("Artigos/"));
    CHECK(screen.shows("Davis_2007_Controller"));
    CHECK(screen.shows("(1).pdf"));  // the middle went, the end stayed
    CHECK(screen.shows(name));       // the whole name on the message line
    screen.press({"u"});
    CHECK(screen.shows("Downloads/"));
    screen.press({"enter"});
    CHECK(screen.shows("Artigos/"));

    screen.press({"i"});  // the newest file: the PDF
    EQUAL(screen.code(), 112);
    CHECK(!files::exists(downloads + "/" + name));
    CHECK(screen.shows("Davis 2007 Controller Area Network (CAN) schedulability analysis revised"));
    CHECK(screen.shows("veio do nome do arquivo"));

    // Any other file opens the new reference, with the file as its source and a title to confirm.
    screen.press({"q"});
    EQUAL(screen.code(), 110);  // the ficha opened over the catalogue
    screen.press({"i"});
    EQUAL(screen.code(), 118);
    screen.press({"G", "i"});
    EQUAL(screen.code(), 111);
    CHECK(screen.shows("anotacoes.txt"));
    screen.press({"ctrl+s"});
    CHECK(!files::exists(downloads + "/anotacoes.txt"));

    // In the ficha, u brings a new source of the same reference.
    files::write_new(downloads + "/nova-versao.txt", "Segunda versão.");
    struct ::utimbuf newer {
        1900000000, 1900000000
    };
    ::utime((downloads + "/nova-versao.txt").c_str(), &newer);
    Screen detail(s.ws, 100, 30, "tcc/referencia/can2027");
    detail.press({"u"});
    EQUAL(detail.code(), 118);
    CHECK(detail.shows("nova fonte de can2027"));
    detail.press({"i"});
    EQUAL(detail.code(), 112);
    CHECK(!files::exists(downloads + "/nova-versao.txt"));
    EQUAL(bib::get(s.ws, "tcc", "can2027").get("file"), std::string("Bibliotheca/Referencias/can2027/Fontes/0002.txt"));

    // An empty folder says so, and the way back.
    Screen empty(s.ws, 100, 30, "tcc/referencia-importar");
    EQUAL(empty.code(), 118);
    empty.press({"enter"});  // only Artigos/ is left in Downloads, and the cursor is on it
    CHECK(empty.shows("pasta vazia"));
    CHECK(empty.shows("Nenhum arquivo nesta pasta. Enter sobe para ~/Downloads."));
    ::setenv("PATH", old.c_str(), 1);
}

TEST(leitura_manual_e_compatibilidade) {
    Space s;
    fixture_source(s);
    run(s, "referencia nova", reference(s));
    auto rec = bib::get(s.ws, "tcc", "can2027");
    EQUAL(rec.reading(), "nao-lido");
    auto meta = s.ws.project_path("tcc") + "/" + bib::directory(rec.key) + "/registro.json";
    auto previous = Json::parse(files::read(meta));
    previous.erase("reading");
    files::write_atomic(meta, previous.dump());
    EQUAL(bib::get(s.ws, "tcc", "can2027").reading(), "nao-informado");
    auto a = key();
    a.words.push_back("Em leitura");
    run(s, "referencia leitura", a);
    rec = bib::get(s.ws, "tcc", "can2027");
    EQUAL(rec.reading(), "em-leitura");
    CHECK(!rec.get("reading_changed").empty());
    auto opened = run(s, "referencia fonte", key());
    Context c{s.ws, "tcc", false};
    bib::record_access(c, opened.view_reference, opened.view);
    rec = bib::get(s.ws, "tcc", "can2027");
    EQUAL(rec.reading(), "em-leitura");
    EQUAL(rec.consultations, 1);
    CHECK(bib::matches(rec, bib::parse_filter("leitura=em-leitura")));
    CHECK(!bib::matches(rec, bib::parse_filter("leitura=lido")));
    a.words.back() = "analisado";
    run(s, "referencia leitura", a);
    a.words.back() = "inválido";
    THROWS(run(s, "referencia leitura", a));
    run(s, "referencia retira", key());
    run(s, "referencia restaura", key());
    EQUAL(bib::get(s.ws, "tcc", "can2027").reading(), "analisado");
    auto hist = files::read(s.ws.project_path("tcc") + "/" + bib::timeline(rec.key));
    CHECK(hist.find("leitura: em leitura para analisado") != std::string::npos);
    Screen screen(s.ws, 120, 36, "tcc/bibliotheca");
    CHECK(screen.shows("analisado"));
    screen.press({"b"}).type("leitura=lido").press({"enter"});
    CHECK(!screen.shows("can2027"));
    screen.press({"b", "esc", "L"});
    CHECK(screen.shows("referencia leitura can2027"));
    screen.press({"esc", "A"});
    EQUAL(screen.code(), 117);
    screen.press({"F1"});
    EQUAL(screen.code(), 91);  // the help of the screen; F1 again, the reference (STU090)
}
TEST(identificadores_e_unpaywall_simulados) {
    Space s;
    fixture_source(s);
    auto bin = s.path + "/bin";
    files::make_directory(bin);
    files::write_new(bin + "/curl", R"SH(#!/bin/sh
case "$*" in
 *esummary.fcgi*id=12345*) printf '%s' '{"result":{"uids":["12345"],"12345":{"uid":"12345","title":"Estudo biomédico","authors":[{"name":"Silva A"}],"fulljournalname":"Revista de teste","pubdate":"2021 May","articleids":[{"idtype":"doi","value":"10.1234/pubmed"},{"idtype":"pmc","value":"PMC123"}]}}}';;
 *esummary.fcgi*id=99999*) printf '%s' '{"result":{"99999":{"uid":"12345","title":"Resposta incorreta"}}}';;
 *openlibrary.org/api/books*bibkeys=ISBN:0306406152*) printf '%s' '{"ISBN:0306406152":{"title":"Livro teste","authors":[{"name":"Autor"}],"publishers":[{"name":"Editora"}],"publish_date":"1980","identifiers":{"isbn_13":["9780306406157"]}}}';;
 *openlibrary.org/api/books*bibkeys=ISBN:9780306406157*) printf '%s' '{"ISBN:9780306406157":{"title":"Livro teste","identifiers":{"isbn_10":["0306406152"]}}}';;
 *doi.org/10.48550/arXiv.2401.00001*) printf '%s' '{"DOI":"10.48550/arXiv.2401.00001","title":"Preprint teste","type":"article","issued":{"date-parts":[[2024,1,1]]}}';;
 *api.unpaywall.org/v2/10.1234/pubmed*email=*) printf '%s' '{"doi":"10.1234/pubmed","is_oa":true,"oa_status":"green","best_oa_location":{"url":"https://example.invalid/preprint.html","url_for_pdf":"https://example.invalid/test.pdf","version":"acceptedVersion","license":"cc-by"}}';;
 *) exit 22;;
esac
)SH");
    ::chmod((bin + "/curl").c_str(), 0755);
    std::string old = ::getenv("PATH");
    ::setenv("PATH", (bin + ":" + old).c_str(), 1);
    struct Restore {
        std::string value;
        ~Restore() { ::setenv("PATH", value.c_str(), 1); }
    } restore{old};
    auto id = [](std::string kind, std::string value) {
        Arguments a;
        a.words = {kind, value};
        return a;
    };
    auto pm = id("pmid", "12345");
    auto preview = run(s, "referencia consulta-id", pm);
    EQUAL(preview.json.str("date"), "2021");
    EQUAL(preview.json.str("pmid"), "12345");
    CHECK(bib::list(s.ws, "tcc").empty());
    pm.options["chave"] = "pubmed";
    run(s, "referencia importa-id", pm);
    auto rec = bib::get(s.ws, "tcc", "pubmed");
    CHECK(rec.missing);
    EQUAL(rec.get("doi"), "10.1234/pubmed");
    EQUAL(rec.get("journal"), "Revista de teste");
    THROWS(run(s, "referencia consulta-id", id("pmid", "99999")));
    THROWS(run(s, "referencia consulta-id", id("pmid", "abc")));
    auto book = id("isbn", "0-306-40615-2");
    book.options["chave"] = "livro";
    run(s, "referencia importa-id", book);
    EQUAL(bib::get(s.ws, "tcc", "livro").get("publisher"), "Editora");
    THROWS(run(s, "referencia importa-id", id("isbn", "9780306406157")));
    THROWS(run(s, "referencia consulta-id", id("isbn", "9780306406158")));
    auto ar = id("arxiv", "https://arxiv.org/abs/2401.00001");
    ar.options["chave"] = "preprint";
    run(s, "referencia importa-id", ar);
    EQUAL(bib::get(s.ws, "tcc", "preprint").get("arxiv"), "2401.00001");
    THROWS(run(s, "referencia consulta-id", id("arxiv", "2401.00001v2")));
    auto manual = reference(s, "manual");
    manual.options.erase("doi");
    manual.options.erase("author");
    manual.options.erase("date");
    run(s, "referencia nova", manual);
    auto complete = key("manual");
    complete.options = {{"pmid", "12345"}, {"duplicata", "sim"}};
    run(s, "referencia completa", complete);
    rec = bib::get(s.ws, "tcc", "manual");
    EQUAL(rec.get("title"), "Estudo experimental de CAN");
    EQUAL(rec.get("author"), "Silva A");
    auto oa = key("pubmed");
    oa.options["email"] = "invalid";
    THROWS(run(s, "referencia acesso-aberto", oa));
    oa.options["email"] = "pesquisa@example.invalid";
    run(s, "referencia acesso-aberto", oa);
    rec = bib::get(s.ws, "tcc", "pubmed");
    CHECK(rec.missing);
    CHECK(rec.get("accessed").empty());
    EQUAL(rec.consultations, 0);
    CHECK(bib::current_open_access(rec));
    CHECK(rec.data.dump().find("pesquisa@example.invalid") == std::string::npos);
    auto location = run(s, "referencia abre-acesso-aberto", key("pubmed"));
    EQUAL(location.view, "https://example.invalid/test.pdf");
    CHECK(location.view_reference.empty());
    auto edit = key("pubmed");
    edit.options["doi"] = "10.1234/outro";
    edit.options["duplicata"] = "sim";
    run(s, "referencia altera", edit);
    CHECK(!bib::current_open_access(bib::get(s.ws, "tcc", "pubmed")));
    THROWS(run(s, "referencia abre-acesso-aberto", key("pubmed")));
}
TEST(auditoria_somente_leitura) {
    Space s;
    fixture_source(s);
    run(s, "referencia nova", reference(s));
    auto r = s.ws.project_path("tcc");
    auto dup = reference(s, "retirada");
    dup.options["duplicata"] = "sim";
    run(s, "referencia nova", dup);
    run(s, "referencia retira", key("retirada"));
    files::write_new(s.path + "/pendente.json",
                     R"([{"id":"pendente","title":"Referência sem arquivo","type":"article-journal"}])");
    auto a = key(s.path + "/pendente.json");
    run(s, "referencia importa", a);
    files::write_new(r + "/Scriptorium/auditoria.org",
                     "* Citações\n[cite:@can2027; @retirada; @pendente; @inexistente]\n");
    files::write_new(r + "/Scriptorium/auditoria.tex", R"(Texto \cite{can2027, outra-chave}.)");
    files::write_new(r + "/Scriptorium/auditoria.md", "[@can2027] e contato exemplo@site.org.");
    auto before = files::read(r + "/Bibliotheca/referencias.bib");
    auto hist = files::read(r + "/" + bib::timeline("can2027"));
    auto audit = bib::audit(s.ws, "tcc", notae::broken_anchors(s.ws, "tcc"));
    CHECK(audit.documents >= 3);
    CHECK(audit.citations >= 7);
    CHECK(audit.complete);
    auto has = [&](std::string key, std::string category) {
        for (const auto& x : audit.issues)
            if (x.key == key && x.category == category) return true;
        return false;
    };
    CHECK(has("can2027", "Duplicata"));
    CHECK(has("retirada", "Citação"));
    CHECK(has("pendente", "Fonte"));
    CHECK(has("pendente", "Citação"));
    CHECK(has("inexistente", "Citação"));
    CHECK(has("outra-chave", "Citação"));
    CHECK(!has("can2027", "Uso"));
    auto report = run(s, "referencia auditoria");
    CHECK(report.json.has("findings"));
    EQUAL(files::read(r + "/Bibliotheca/referencias.bib"), before);
    EQUAL(files::read(r + "/" + bib::timeline("can2027")), hist);
}
// ORD-012: the catalog as CSV, raw (values exact, the risk said) or for a spreadsheet (formula-like text
// neutralized, the number of fields said); read back with the same reader, every value where it was.
TEST(ord_012_catalogo_em_csv) {
    Space s;
    fixture_source(s);
    auto a = reference(s);
    a.words = {"=HYPERLINK(\"http://exemplo.invalid\";\"x\"), um título hostil"};
    a.options["tags"] = "-negativo, @menção";
    run(s, "referencia nova", a);
    const std::string root = s.ws.project_path("tcc");
    Arguments raw;
    raw.words = {"csv"};
    raw.options["saida"] = "Bibliotheca/Exportacoes/bruto.csv";
    const Result plain = run(s, "referencia exporta", raw);
    CHECK(plain.message.find("2 campos começam com =, +, - ou @: para abrir numa planilha, use --planilha.") !=
          std::string::npos);
    const csv::Rows rows = csv::parse(files::read(root + "/Bibliotheca/Exportacoes/bruto.csv"));
    EQUAL(rows.size(), size_t{2});
    EQUAL(rows[0][0], std::string("chave"));
    const auto col = [&](std::string_view name) {
        for (size_t i = 0; i < rows[0].size(); ++i)
            if (rows[0][i] == name) return rows[1][i];
        return std::string("(ausente)");
    };
    EQUAL(col("chave"), std::string("can2027"));
    EQUAL(col("titulo"), a.words[0]);
    EQUAL(col("autoria"), std::string("Pereira, Marcelo and Duarte, Marina"));
    EQUAL(col("etiquetas"), std::string("-negativo, @menção"));
    EQUAL(col("doi"), std::string("10.1234/example"));
    EQUAL(col("no_de_patente"), std::string(""));
    Arguments sheet = raw;
    sheet.options["saida"] = "Bibliotheca/Exportacoes/planilha.csv";
    sheet.options["planilha"] = "";
    sheet.options["separador"] = ";";
    CHECK(run(s, "referencia exporta", sheet).message.find("2 campos receberam ' na frente") != std::string::npos);
    const std::string written = files::read(root + "/Bibliotheca/Exportacoes/planilha.csv");
    CHECK(text::starts_with(written, "\xef\xbb\xbf"
                                     "chave;"));
    const csv::Rows neutral = csv::parse(written);
    CHECK(neutral[1][2].front() == '\'' && neutral[1][2].substr(1) == a.words[0]);
    Arguments bad = raw;
    bad.options["saida"] = "Bibliotheca/Exportacoes/outro.csv";
    bad.options["separador"] = "|";
    THROWS(run(s, "referencia exporta", bad));
}

// Synthetic catalogue scale: no network, no imported papers, no external tools.
TEST(acervo_100_1000_10000_registros) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    int created = 0;
    for (const int size : {100, 1000, 10000}) {
        for (; created < size; ++created) {
            const std::string key = "sintetica" + std::to_string(100000 + created);
            const std::string dir = root + "/" + bib::directory(key);
            std::filesystem::create_directories(dir);
            std::ofstream file(dir + "/registro.json");
            file << Json::object()
                        .set("schema", 1)
                        .set("title", "Referência " + key)
                        .set("author", "Silva, Ana")
                        .set("type", "article")
                        .set("date", "2024")
                        .dump();
            CHECK(file.good());
        }
        auto start = std::chrono::steady_clock::now();
        const auto all = bib::list(s.ws, "tcc");
        const auto load_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        EQUAL(all.size(), static_cast<size_t>(size));
        CHECK(std::all_of(all.begin(), all.end(),
                          [](const bib::Record& r) { return !r.legacy && r.problem.empty() && r.missing; }));
        start = std::chrono::steady_clock::now();
        Screen screen(s.ws, 120, 36, "tcc/bibliotheca");
        const auto open_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        EQUAL(screen.code(), 110);
        std::vector<double> frames;
        for (int n = 0; n < 60; ++n) {
            start = std::chrono::steady_clock::now();
            screen.app.frame();
            frames.push_back(
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        std::sort(frames.begin(), frames.end());
        std::printf("        %5d registros: lista %.2f ms; abertura %.2f ms; draw p50 %.3f ms, p95 %.3f ms\n", size,
                    load_ms, open_ms, frames[29], frames[56]);
        // Apply the existing drawing budget to ordinary Release runs (instrumentation is necessarily slower).
        if (!std::getenv("STUDIUM_INSTRUMENTED")) CHECK(frames[56] < 4.0);
        CHECK(screen.shows("sintetica"));
    }
}

int main(int argc, char** argv) { return check::run(argc, argv); }
