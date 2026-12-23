// Praesentatio: packages, selective composition, the audit that blocks leaks, frozen publications (STU170 to STU175).
#include <algorithm>
#include <sys/stat.h>

#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "check.hpp"
#include "core/praesentatio.hpp"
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

std::string refused(const std::function<void()>& f) {
    try {
        f();
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}

bool has(const praesentatio::Compiled& c, std::string_view category, bool critical) {
    for (const auto& f : c.findings)
        if (f.category == category && f.critical == critical) return true;
    return false;
}

// A project with an executed experiment, a hypothesis, a reference and a text: what a report is made of.
struct Sample {
    Space space;
    std::string root;
    Context c{space.ws, "tcc", false};
    Sample() {
        space.simple();
        root = space.ws.project_path("tcc");
        run(c, "investigatio objetivo novo", {"Caracterizar o desvio"});
        run(c, "investigatio hipotese nova", {"O desvio permanece limitado"}, {{"objetivo", "O01"}});
        run(c, "investigatio experimento novo", {"Medição CAN FD"}, {{"hipotese", "H01"}});
        const std::string protocol = root + "/Investigatio/experimentos/exp01.org";
        std::string text = files::read(protocol);
        text.replace(text.find("#+SITUACAO: planejado"), 21, "#+SITUACAO: executado");
        files::write_atomic(protocol, text);
        files::write_atomic(
            root + "/Investigatio/experimentos/exp01/grafico.svg",
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10'><rect width='10' height='10'/></svg>\n");
        files::write_atomic(root + "/Investigatio/experimentos/exp01/estatisticas.csv",
                            "metrica,media,desvio_padrao\ndesvio (us),1.32,0.19235384\n");
        files::write_new(space.path + "/fonte.txt", "Fonte sintética.");
        run(c, "referencia nova", {"Relógios lógicos"},
            {{"chave", "silva2024"},
             {"arquivo", space.path + "/fonte.txt"},
             {"author", "Silva, Ana Maria"},
             {"date", "2024"}});
        files::write_atomic(
            root + "/Scriptorium/metodo.org",
            "#+TITLE: Método\n\n* Medição\nO carimbo do controlador mede o instante [cite:@silva2024 p. 3].\n"
            "# comentário interno, nunca publicado\n"
            "#+BEGIN_COMMENT\nRascunho em /home/ana/tcc/rascunho.txt\n#+END_COMMENT\n"
            "#+BEGIN_STUDIUM_PRIVATE\nDúvida pessoal.\n#+END_STUDIUM_PRIVATE\n"
            "Ver também https://example.org/home/manual.\n"
            "* Cálculo :noexport:\nConta provisória.\n");
    }
    praesentatio::Compiled compiled(std::string_view slug = "relatorio") {
        return praesentatio::compile(space.ws, "tcc", praesentatio::get(root, slug));
    }
};

}  // namespace

TEST(sha256_conhecido) {
    EQUAL(sha256(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    EQUAL(sha256("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    EQUAL(sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
          std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    EQUAL(sha256(std::string(1000000, 'a')),
          std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    // Every length around the block boundaries, against the system's program when there is one.
    if (!process::which("sha256sum").empty())
        for (size_t n : {55u, 56u, 63u, 64u, 65u, 119u, 120u, 128u}) {
            const std::string data(n, 'x');
            const auto o = process::capture({"sha256sum"}, {}, data);
            EQUAL(sha256(data), o.out.substr(0, 64));
        }
}

TEST(pacote_pauta_e_agenda) {
    Sample p;
    const Result r =
        run(p.c, "praesentatio novo", {"Relatório parcial"}, {{"destino", "orientador"}, {"data", "05/04/2027"}});
    CHECK(r.message.find("relatorio-parcial") != std::string::npos);
    const std::string outline = files::read(p.root + "/Praesentatio/relatorio-parcial.org");
    CHECK(outline.find("#+STUDIUM_VISIBILITY: private") != std::string::npos);
    CHECK(outline.find("* TODO Entregar: Relatório parcial :praesentatio:\nDEADLINE: <2027-04-05 seg>") !=
          std::string::npos);
    CHECK(outline.find("* Objetivos e progresso") != std::string::npos);
    CHECK(outline.find("* Revisão de divulgação :noexport:") != std::string::npos);
    const Json manifest = Json::parse(files::read(p.root + "/Praesentatio/relatorio-parcial.json"));
    EQUAL(manifest.str("estado"), std::string("privado"));
    EQUAL(manifest.str("destino"), std::string("orientador"));
    // The date lives in the outline; the agenda reads it from there and moves it there.
    Agenda agenda(p.root);
    agenda.load();
    const Entry* entry = nullptr;
    for (const Entry& e : agenda.entries())
        if (e.title == "Entregar: Relatório parcial") entry = &e;
    CHECK(entry && entry->date == Date::from(2027, 4, 5) && entry->path == "Praesentatio/relatorio-parcial.org");
    run(p.c, "praesentatio altera", {"relatorio"}, {{"data", "12/04/2027"}, {"formato", "html"}});
    const praesentatio::Package pkg = praesentatio::get(p.root, "relatorio");
    CHECK(pkg.due && *pkg.due == Date::from(2027, 4, 12) && pkg.layout == "html-estatico");
    // A second package with the same title does not overwrite the first.
    run(p.c, "praesentatio novo", {"Relatório parcial"});
    CHECK(files::is_file(p.root + "/Praesentatio/relatorio-parcial-2.org"));
    EQUAL(praesentatio::list(p.root).size(), 2u);
}

TEST(inclusao_seletiva) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"}, {{"destino", "orientador"}});
    for (const char* item : {"H01", "O01", "exp01/grafico.svg", "Investigatio/experimentos/exp01/estatisticas.csv",
                             "Scriptorium/metodo.org::Medição", "@silva2024"})
        run(p.c, "praesentatio inclui", {"relatorio", item});
    const praesentatio::Package pkg = praesentatio::get(p.root, "relatorio");
    EQUAL(pkg.items.size(), 6u);
    CHECK(pkg.items[2].kind == praesentatio::ItemKind::Figure &&
          pkg.items[2].target == "Investigatio/experimentos/exp01/grafico.svg");
    // Each item gets its line under the section that names its kind.
    const std::string outline = files::read(p.root + "/" + pkg.path);
    const size_t objectives = outline.find("* Objetivos e progresso"),
                 results = outline.find("* Resultados selecionados");
    const size_t references = outline.find("* Referências");
    const size_t h01 = outline.find("#+INCLUIR: Investigatio/hipoteses.org::H01");
    const size_t figure = outline.find("#+INCLUIR: Investigatio/experimentos/exp01/grafico.svg");
    const size_t key = outline.find("#+INCLUIR: @silva2024");
    CHECK(objectives < h01 && h01 < results && results < figure && figure < references && references < key);
    // Never a folder, nothing outside the project, no package inside another.
    CHECK(refused([&] { run(p.c, "praesentatio inclui", {"relatorio", "Scriptorium"}); }).find("nunca uma pasta") !=
          std::string::npos);
    CHECK(!refused([&] { run(p.c, "praesentatio inclui", {"relatorio", "/etc/passwd"}); }).empty());
    CHECK(!refused([&] { run(p.c, "praesentatio inclui", {"relatorio", "../../segredo.org"}); }).empty());
    CHECK(!refused([&] { run(p.c, "praesentatio inclui", {"relatorio", "Praesentatio/relatorio.org"}); }).empty());
    CHECK(!refused([&] { run(p.c, "praesentatio inclui", {"relatorio", "project.json"}); }).empty());
    EQUAL(run(p.c, "praesentatio inclui", {"relatorio", "H01"}).message,
          std::string("Já está no pacote: Investigatio/hipoteses.org::H01."));
    // Without an item: what can still be included, the chosen ones left out.
    const Result available = run(p.c, "praesentatio inclui", {"relatorio"}, {{"json", ""}});
    bool chosen_listed = false, scriptorium = false;
    for (const Json& j : available.json.items()) {
        chosen_listed = chosen_listed || j.str("alvo") == "Investigatio/hipoteses.org::H01";
        scriptorium = scriptorium || j.str("alvo") == "Scriptorium/metodo.org";
    }
    CHECK(!chosen_listed && scriptorium);
    run(p.c, "praesentatio retira", {"relatorio", "O01"});
    CHECK(files::read(p.root + "/" + pkg.path).find("::O01") == std::string::npos);
    EQUAL(praesentatio::get(p.root, "relatorio").items.size(), 5u);
}

TEST(texto_limpo) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"}, {{"data", "05/04/2027"}});
    run(p.c, "investigatio hipotese estado", {"H01", "corroborada"});
    for (const char* item : {"H01", "exp01/grafico.svg", "Scriptorium/metodo.org", "@silva2024"})
        run(p.c, "praesentatio inclui", {"relatorio", item});
    const std::string path = p.root + "/Praesentatio/relatorio.org";
    std::string outline = files::read(path);
    outline.replace(outline.find("* Destinatário e finalidade\n"), 28,
                    "* Destinatário e finalidade\nOrientação do trabalho.\n# nota para mim\n"
                    ":PROPERTIES:\n:INTERNO: sim\n:END:\n");
    files::write_atomic(path, outline);
    const praesentatio::Compiled c = p.compiled();
    EQUAL(c.critical(), 0);
    const praesentatio::Package pkg = praesentatio::get(p.root, "relatorio");
    const std::string md = praesentatio::render(p.space.ws, "tcc", pkg, c, "md");
    for (const char* hidden : {"comentário interno", "/home/ana", "Dúvida pessoal", "Conta provisória", "nota para mim",
                               "INTERNO", "Entregar:", "Revisão de divulgação", "#+INCLUIR", "STUDIUM"})
        if (md.find(hidden) != std::string::npos) check::fail("texto_limpo", 0, std::string("publicado: ") + hidden);
    CHECK(md.find("(SILVA, 2024, p. 3)") != std::string::npos);
    CHECK(md.find("SILVA, A. M. **Relógios lógicos**. 2024.") != std::string::npos);
    CHECK(md.find("![Grafico](figuras/exp01-grafico.svg)") != std::string::npos);
    CHECK(md.find("**H01.** O desvio permanece limitado. Situação: corroborada.") != std::string::npos);
    CHECK(md.find("https://example.org/home/manual") != std::string::npos);  // an address of the web is not a path
}

TEST(auditoria_bloqueia) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"});
    run(p.c, "praesentatio inclui", {"relatorio", "Scriptorium/metodo.org::Medição"});
    files::write_atomic(
        p.root + "/Scriptorium/metodo.org",
        "* Medição\nMedido em /home/ana/dados.csv e em C:\\Users\\ana\\dados.csv; contato: ana@usp.br.\n"
        "#+ANOMALIA: o sensor 3 saturou\nFIXME conferir.\nVer [cite:@inexistente].\n"
        "[[file:figuras/ausente.png]]\nComo diz a nota em Notae/segredo.org.\n");
    praesentatio::Compiled c = p.compiled();
    CHECK(has(c, "caminho local", true));
    CHECK(has(c, "anomalia", true));
    CHECK(has(c, "comentário interno", true));
    CHECK(has(c, "citação sem referência", true));
    CHECK(has(c, "ausente", true));
    CHECK(has(c, "nota privada", true));
    CHECK(has(c, "dado pessoal", false));
    CHECK(c.findings.front().critical);
    const Result audit = run(p.c, "praesentatio audita", {"relatorio"});
    EQUAL(audit.status, 1);
    CHECK(refused([&] { run(p.c, "praesentatio promove", {"relatorio"}); }).find("Revisão bloqueada") !=
          std::string::npos);

    // A private note and a speculation, chosen as items.
    run(p.c, "notae nova", {"Ideia"}, {{"id", "ideia"}, {"tipo", "atomica"}});
    run(p.c, "notae estado", {"ideia", "especulacao"}, {{"motivo", "sem dados"}});
    run(p.c, "praesentatio inclui", {"relatorio", "Notae/Acervo/ideia.org"});
    c = p.compiled();
    CHECK(has(c, "nota privada", true) && has(c, "especulação", true));

    // A result of an experiment that did not run.
    run(p.c, "investigatio experimento novo", {"Segunda medição"});
    files::write_atomic(p.root + "/Investigatio/experimentos/exp02/grafico.png", "\x89PNG...");
    run(p.c, "praesentatio inclui", {"relatorio", "exp02/grafico.png"});
    CHECK(has(p.compiled(), "resultado não validado", true));
    // Paths left by an editor inside a figure.
    files::write_atomic(p.root + "/Investigatio/experimentos/exp01/grafico.svg",
                        "<svg><!-- /home/ana/plot.py --></svg>");
    run(p.c, "praesentatio inclui", {"relatorio", "exp01/grafico.svg"});
    bool metadata = false;
    for (const auto& f : p.compiled().findings)
        metadata = metadata || (f.critical && f.detail.find("Metadados") != std::string::npos);
    CHECK(metadata);
}

TEST(figuras_binarias_e_manifesto) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"});
    // Compressed bytes that happen to look like "~/" or "C:\x" are not paths; a text chunk with one is.
    std::string noise = "\x89PNG\r\n\x1a\n";
    for (int i = 0; i < 4000; ++i) noise += i % 7 ? std::string(" ~/a C:\\x ") : std::string(1, char(i % 251));
    files::write_atomic(p.root + "/Investigatio/experimentos/exp01/ruido.png", noise);
    run(p.c, "praesentatio inclui", {"relatorio", "exp01/ruido.png"});
    CHECK(!has(p.compiled(), "caminho local", true));
    files::write_atomic(p.root + "/Investigatio/experimentos/exp01/marcado.png",
                        std::string("\x89PNG\r\n\x1a\n\0\0\0\x1btEXtSoftware\0/home/ana/tcc/plot.py\0\0", 48));
    run(p.c, "praesentatio inclui", {"relatorio", "exp01/marcado.png"});
    CHECK(has(p.compiled(), "caminho local", true));
    // A manifest that cannot be read is reported, and never written over.
    files::write_atomic(p.root + "/Praesentatio/relatorio.json", "{ quebrado");
    EQUAL(praesentatio::list(p.root).size(), 1u);
    CHECK(has(p.compiled(), "manifesto", true));
    CHECK(!refused([&] { run(p.c, "praesentatio inclui", {"relatorio", "H01"}); }).empty());
    EQUAL(files::read(p.root + "/Praesentatio/relatorio.json"), std::string("{ quebrado"));
}

TEST(publicacao_congelada) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"}, {{"data", "05/04/2027"}});
    run(p.c, "investigatio hipotese estado", {"H01", "corroborada"});
    for (const char* item : {"H01", "exp01/grafico.svg", "Investigatio/experimentos/exp01/estatisticas.csv",
                             "Scriptorium/metodo.org::Medição", "@silva2024"})
        run(p.c, "praesentatio inclui", {"relatorio", item});
    CHECK(refused([&] { run(p.c, "praesentatio publica", {"relatorio"}); }).find("privado") != std::string::npos);
    run(p.c, "praesentatio promove", {"relatorio"});
    CHECK(praesentatio::get(p.root, "relatorio").stage == praesentatio::Stage::Review);
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}});
    const std::string folder = p.root + "/Praesentatio/publicados/2027-03-22-relatorio";
    CHECK(files::is_file(folder + "/relatorio.md") && files::is_file(folder + "/figuras/exp01-grafico.svg"));
    // Read-only, and each file listed with its fingerprint.
    struct stat st {};
    CHECK(::stat((folder + "/relatorio.md").c_str(), &st) == 0 && (st.st_mode & 0222) == 0);
    const Json manifest = Json::parse(files::read(folder + "/manifesto.json"));
    EQUAL(manifest.find("auditoria")->num("criticos"), 0);
    int checked = 0;
    for (const Json& f : manifest.find("arquivos")->items()) {
        EQUAL(f.str("sha256"), sha256(files::read(folder + "/" + f.str("arquivo"))));
        ++checked;
    }
    EQUAL(checked, 2);
    const praesentatio::Package published = praesentatio::get(p.root, "relatorio");
    CHECK(published.stage == praesentatio::Stage::Published && published.due_done &&
          published.publications.size() == 1);
    // Another format is another frozen folder; nothing is rewritten.
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "html"}});
    const std::string html = files::read(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-2/relatorio.html");
    CHECK(text::starts_with(html, "<!DOCTYPE html>") && html.find("<figure>") != std::string::npos &&
          html.find("<table>") != std::string::npos && html.find("href=\"#ref-silva2024\"") != std::string::npos);
    CHECK(html.find("0,1924") != std::string::npos);
    if (!process::which("rsvg-convert").empty()) {
        run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "tex"}});
        const std::string tex = files::read(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-3/relatorio.tex");
        CHECK(tex.find("\\begin{document}") != std::string::npos &&
              tex.find("\\includegraphics[width=0.9\\linewidth]{figuras/exp01-grafico.pdf}") != std::string::npos);
        CHECK(files::is_file(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-3/referencias.bib"));
        if (!process::which("latexmk").empty() || !process::which("pdflatex").empty()) {
            run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "pdf"}});
            const std::string pdf =
                files::read(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-4/relatorio.pdf", 1 << 24);
            CHECK(text::starts_with(pdf, "%PDF"));
            CHECK(!files::exists(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-4/.compilacao"));
        }
    }
    // A new edition starts private again; the publications stay.
    run(p.c, "praesentatio reabre", {"relatorio"});
    CHECK(praesentatio::get(p.root, "relatorio").stage == praesentatio::Stage::Private);
    CHECK(files::is_file(folder + "/relatorio.md"));
    run(p.c, "praesentatio remove", {"relatorio"}, {{"confirmar", ""}});
    CHECK(praesentatio::list(p.root).empty() && files::is_file(folder + "/relatorio.md"));
}

TEST(paineis) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"}, {{"data", "05/04/2027"}});
    run(p.c, "investigatio hipotese estado", {"H01", "corroborada"});
    Screen s(p.space.ws, 100, 30, "tcc/praesentatio");
    EQUAL(s.code(), 170);
    CHECK(s.shows("PRAESENTATIO · COMUNICAÇÃO CIENTÍFICA") && s.shows("Relatório") && s.shows("privado"));
    s.press({"enter"});
    EQUAL(s.code(), 172);
    CHECK(s.shows("ITENS DO PACOTE") && s.shows("AUDITORIA") && s.shows("DISPONÍVEIS"));
    s.press({"tab"}).press({"tab"});
    CHECK(text::starts_with(s.app.panel().status(), "DISPONÍVEIS"));
    s.press({"i"});  // the first candidate: the objective
    EQUAL(praesentatio::get(p.root, "relatorio").items.size(), 1u);
    s.press({"tab"});
    s.press({"d"}).press({"enter"});
    EQUAL(praesentatio::get(p.root, "relatorio").items.size(), 0u);
    s.press({"p"});
    EQUAL(s.code(), 175);
    CHECK(s.shows("TEXTO FINAL") && s.shows("Relatório"));
    s.press({"q"}).press({"q"}).press({"n"});
    EQUAL(s.code(), 171);
    s.type("Pauta da reunião").press({"tab"}).press({"right"}).press({"ctrl+s"});
    EQUAL(s.code(), 172);
    EQUAL(praesentatio::get(p.root, "pauta-da-reuniao").destination, std::string("reuniao"));
}

TEST(modelos_de_pauta) {
    Sample s;
    // Built in, then the person's own: a copy with the same name replaces the built-in one.
    const auto names = [&] {
        std::vector<std::string> out;
        for (const praesentatio::Model& m : praesentatio::models(s.space.ws)) out.push_back(m.slug);
        return out;
    };
    const auto all = names();
    CHECK(std::find(all.begin(), all.end(), "banca") != all.end());
    CHECK(std::find(all.begin(), all.end(), "qualificacao") != all.end());
    run(s.c, "praesentatio modelo novo", {"Defesa PPGEE"}, {{"instituicao", "UFSC"}, {"formato", "beamer"}});
    const std::string own = s.space.ws.root() + "/Templates/Praesentatio/defesa-ppgee.org";
    CHECK(files::read(own).find("#+STUDIUM_INSTITUICAO: UFSC") != std::string::npos);
    THROWS(run(s.c, "praesentatio modelo novo", {"Defesa PPGEE"}));
    const auto models = praesentatio::models(s.space.ws);
    EQUAL(models.front().slug, std::string("defesa-ppgee"));  // the models of an institution come first
    EQUAL(praesentatio::model_for(models, "ufsc"), std::string("defesa-ppgee"));
    EQUAL(praesentatio::model_for(models, "USP"), std::string());
    files::write_atomic(own, files::read(own) + "* Agradecimentos à banca\n{{orientacao}}, {{autor}}.\n");
    // A package from a model: its sections, its fields filled, its destination and format.
    run(s.c, "praesentatio novo", {"Defesa"}, {{"modelo", "defesa-ppgee"}, {"data", "05/04/2027"}});
    const praesentatio::Package p = praesentatio::get(s.root, "defesa");
    EQUAL(p.layout, std::string("slides-beamer"));
    EQUAL(p.destination, std::string("relatorio"));
    const std::string outline = files::read(s.root + "/" + p.path);
    CHECK(outline.find("#+STUDIUM_MODELO: defesa-ppgee") != std::string::npos);
    CHECK(outline.find("* Agradecimentos à banca\n, Marina Duarte.") != std::string::npos);
    CHECK(outline.find("DEADLINE: <2027-04-05") != std::string::npos);
    CHECK(outline.find("{{") == std::string::npos);
    CHECK(outline.find("* Revisão de divulgação :noexport:") != std::string::npos);
    CHECK(outline.find("STUDIUM_INSTITUICAO") == std::string::npos);  // what describes the model stays in it
    THROWS(run(s.c, "praesentatio novo", {"Outro"}, {{"modelo", "inexistente"}}));
    // A model from the sections of a package that worked.
    run(s.c, "praesentatio modelo novo", {"Como a defesa"}, {{"de", "defesa"}});
    CHECK(
        files::read(s.space.ws.root() + "/Templates/Praesentatio/como-a-defesa.org").find("* Agradecimentos à banca") !=
        std::string::npos);
}

TEST(estilo_csl_do_projeto) {
    Sample s;
    run(s.c, "praesentatio novo", {"Relatório"}, {{"destino", "relatorio"}});
    run(s.c, "praesentatio inclui", {"relatorio", "Scriptorium/metodo.org"});
    const praesentatio::Compiled c = s.compiled();
    // Without the style installed, the internal ABNT form, and the preview says why.
    const std::string internal =
        praesentatio::render(s.space.ws, "tcc", praesentatio::get(s.root, "relatorio"), c, "md");
    CHECK(internal.find("(SILVA, 2024, p. 3)") != std::string::npos);
    CHECK(praesentatio::citation_style(s.space.ws, "tcc").find("forma interna") != std::string::npos);
    if (process::which("pandoc").empty()) return;  // the rest needs Pandoc, as publishing with CSL does
    Project project = s.space.ws.project("tcc");
    project.citation = "IEEE";
    s.space.ws.save(project);
    files::make_directories(s.root + "/Bibliotheca/Estilos");
    files::write_atomic(
        s.root + "/Bibliotheca/Estilos/ieee.csl",
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<style xmlns=\"http://purl.org/net/xbiblio/csl\" class=\"in-text\" "
        "version=\"1.0\" default-locale=\"pt-BR\"><info><title>Numérico de teste</title><id>teste</id>"
        "<updated>2026-01-01T00:00:00+00:00</updated></info><citation><sort><key variable=\"citation-number\"/></sort>"
        "<layout prefix=\"[\" suffix=\"]\" delimiter=\", \"><text variable=\"citation-number\"/></layout></citation>"
        "<bibliography second-field-align=\"flush\"><layout><text variable=\"citation-number\" prefix=\"[\" suffix=\"]\"/>"
        "<names variable=\"author\"><name initialize-with=\". \"/></names><text variable=\"title\" prefix=\", \" "
        "font-style=\"italic\"/></layout></bibliography></style>\n");
    CHECK(praesentatio::citation_style(s.space.ws, "tcc").find("estilo CSL do projeto") != std::string::npos);
    const praesentatio::Compiled styled = s.compiled();
    const praesentatio::Package p = praesentatio::get(s.root, "relatorio");
    const std::string md = praesentatio::render(s.space.ws, "tcc", p, styled, "md");
    CHECK(md.find("instante \\[1\\]") != std::string::npos);  // brackets escaped, as Markdown asks
    CHECK(md.find("\\[1\\] A. M. Silva, *Relógios lógicos*") != std::string::npos);
    const std::string tex = praesentatio::render(s.space.ws, "tcc", p, styled, "tex");
    CHECK(tex.find("\\emph{Relógios lógicos}") != std::string::npos);
    const std::string html = praesentatio::render(s.space.ws, "tcc", p, styled, "html");
    CHECK(html.find("<em>Relógios lógicos</em>") != std::string::npos);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
