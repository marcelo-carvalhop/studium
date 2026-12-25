// Praesentatio: packages, selective composition, the audit that blocks leaks, frozen publications (STU170 to STU175).
#include <algorithm>
#include <sys/stat.h>

#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "check.hpp"
#include "core/agenda.hpp"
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
    // A name of the Praesentatio for a command of another module, as the command line finds it.
    const std::vector<std::string> said = text::split(name, ' ');
    size_t used = 0;
    if (const Command* cmd = find_command(said, used); cmd && used == said.size())
        return cmd->run(c, Arguments{std::move(words), std::move(options)});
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
    // A path left by an editor in a comment goes with the comment (PRE-003); one in the drawing itself stays.
    files::write_atomic(p.root + "/Investigatio/experimentos/exp01/grafico.svg",
                        "<svg><!-- /home/ana/plot.py --></svg>");
    run(p.c, "praesentatio inclui", {"relatorio", "exp01/grafico.svg"});
    const auto in_drawing = [&] {
        bool found = false;
        for (const auto& f : p.compiled().findings)
            found = found || (f.critical && f.detail.find("no próprio desenho") != std::string::npos);
        return found;
    };
    CHECK(!in_drawing());
    files::write_atomic(p.root + "/Investigatio/experimentos/exp01/grafico.svg",
                        "<svg><text>/home/ana/plot.py</text></svg>");
    CHECK(in_drawing());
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
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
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
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "html"}});
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "html"}, {"confirmar", ""}});
    const std::string html = files::read(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-2/relatorio.html");
    CHECK(text::starts_with(html, "<!DOCTYPE html>") && html.find("<figure>") != std::string::npos &&
          html.find("<table>") != std::string::npos && html.find("href=\"#ref-silva2024\"") != std::string::npos);
    CHECK(html.find("0,1924") != std::string::npos);
    if (!process::which("rsvg-convert").empty()) {
        run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "tex"}});
        run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "tex"}, {"confirmar", ""}});
        const std::string tex = files::read(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-3/relatorio.tex");
        CHECK(tex.find("\\begin{document}") != std::string::npos &&
              tex.find("\\includegraphics[width=0.9\\linewidth]{figuras/exp01-grafico.pdf}") != std::string::npos);
        CHECK(files::is_file(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-3/referencias.bib"));
        if (!process::which("latexmk").empty() || !process::which("pdflatex").empty()) {
            run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "pdf"}});
            run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "pdf"}, {"confirmar", ""}});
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

// UI-CMD-008: when a selected item disappears in another session, discard the pending action.
TEST(pacote_operacao_pendente_nao_muda_de_alvo) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"});
    run(p.c, "praesentatio inclui", {"relatorio", "O01"});
    run(p.c, "praesentatio inclui", {"relatorio", "H01"});
    Screen s(p.space.ws, 100, 30, "tcc/pacote/relatorio");
    EQUAL(s.code(), 172);
    const auto before = praesentatio::get(p.root, "relatorio").items;
    EQUAL(before.size(), size_t{2});
    s.press({"d"});
    CHECK(s.shows("operação pendente"));
    run(p.c, "praesentatio retira", {"relatorio", before[0].target});
    s.app.refresh();
    CHECK(s.shows("desfeita"));
    s.press({"enter"});
    const auto after = praesentatio::get(p.root, "relatorio").items;
    CHECK(after.size() == 1 && after[0].target == before[1].target);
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

// PRE-004: the preview is what goes out, byte by byte; a change in between asks for a new preview.
TEST(pre_004_previa_aprovada_e_publicacao_identica) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"}, {{"data", "05/04/2027"}});
    for (const char* item : {"Scriptorium/metodo.org::Medição", "@silva2024"})
        run(p.c, "praesentatio inclui", {"relatorio", item});
    run(p.c, "praesentatio promove", {"relatorio"});
    const std::string preview = p.root + "/Praesentatio/previas/relatorio";
    const Result first = run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}});  // without --confirmar
    CHECK(first.message.find("Prévia em") != std::string::npos && files::is_file(preview + "/relatorio.md"));
    const Json listed = Json::parse(files::read(preview + "/manifesto.json"));
    bool text_listed = false;
    for (const Json& f : listed.find("fontes")->items())
        text_listed = text_listed || (f.str("arquivo") == "Scriptorium/metodo.org" && f.str("sha256").size() == 64);
    CHECK(text_listed);
    CHECK(!files::exists(p.root + "/Praesentatio/publicados"));
    // A source that changes after the preview: refused.
    const std::string text = p.root + "/Scriptorium/metodo.org";
    const std::string before = files::read(text);
    files::write_atomic(text, before + "Linha acrescentada depois da prévia.\n");
    const std::string why =
        refused([&] { run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}}); });
    CHECK(why.find("mudou desde a prévia") != std::string::npos);
    // A preview altered by hand: refused.
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    ::chmod((preview + "/relatorio.md").c_str(), 0600);
    files::write_atomic(preview + "/relatorio.md", files::read(preview + "/relatorio.md") + "\nacréscimo\n");
    CHECK(refused([&] {
              run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
          }).find("prévia foi alterada") != std::string::npos);
    // Prepared again and confirmed: every file of the publication is the one the preview listed.
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    const Json approved = Json::parse(files::read(preview + "/manifesto.json"));
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
    const std::string folder = p.root + "/Praesentatio/publicados/2027-03-22-relatorio";
    for (const Json& f : approved.find("arquivos")->items())
        EQUAL(sha256(files::read(folder + "/" + f.str("arquivo"))), f.str("sha256"));
    const Json published = Json::parse(files::read(folder + "/manifesto.json"));
    CHECK(published.find("aprovado") && !published.find("fontes")->items().empty());
    CHECK(!files::exists(preview));
}

// REG-PRE-004: a private note called by an included text, directly or through another, blocks the preview.
TEST(reg_pre_004_nota_privada_transcluida) {
    Sample p;
    for (auto& x : commands())
        if (x.name == "notae nova")
            x.run(p.c, Arguments{{"Nota privada"}, {{"id", "segredo"}, {"texto", "Só minha."}}});
    files::write_atomic(p.root + "/Scriptorium/indireto.org", "#+TITLE: Indireto\n\n* Parte\n{{notae:segredo}}\n");
    run(p.c, "praesentatio novo", {"Relatório"}, {{"data", "05/04/2027"}});
    run(p.c, "praesentatio inclui", {"relatorio", "Scriptorium/indireto.org::Parte"});
    CHECK(p.compiled().critical() > 0);
    CHECK(!refused([&] { run(p.c, "praesentatio promove", {"relatorio"}); }).empty());
    CHECK(!files::exists(p.root + "/Praesentatio/previas"));
}

// PRE-005: v1 stays as it was, v2 is compared with it, and a change made outside the Studium is found.
TEST(pre_005_edicoes_congeladas_e_comparadas) {
    Sample p;
    run(p.c, "praesentatio novo", {"Relatório"}, {{"data", "05/04/2027"}});
    run(p.c, "praesentatio inclui", {"relatorio", "Scriptorium/metodo.org::Medição"});
    run(p.c, "praesentatio promove", {"relatorio"});
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
    const std::string text = p.root + "/Scriptorium/metodo.org";
    std::string changed = files::read(text);
    changed.replace(changed.find("mede o instante"), 15, "registra o instante");
    files::write_atomic(text, changed);
    run(p.c, "praesentatio reabre", {"relatorio"});
    run(p.c, "praesentatio inclui", {"relatorio", "@silva2024"});
    run(p.c, "praesentatio promove", {"relatorio"});
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
    const Result diff = run(p.c, "praesentatio compara", {"relatorio"});
    bool item = false, file = false;
    for (const auto& row : diff.rows) {
        item = item || (row[0] == "entrou" && row[1] == "item" && row[2] == "@silva2024");
        file = file || (row[0] == "mudou" && row[2] == "relatorio.md");
    }
    CHECK(item && file && diff.text.find("+") != std::string::npos &&
          diff.text.find("registra o instante") != std::string::npos);
    EQUAL(run(p.c, "praesentatio verifica", {"relatorio"}).status, 0);
    // v1 changed outside: said.
    const std::string v1 = p.root + "/Praesentatio/publicados/2027-03-22-relatorio/relatorio.md";
    ::chmod(v1.c_str(), 0600);
    files::write_atomic(v1, files::read(v1) + "mudado por fora\n");
    const Result checked = run(p.c, "praesentatio verifica", {"relatorio"});
    CHECK(checked.status == 1 && checked.rows[0][2].find("alterado relatorio.md") != std::string::npos);
    CHECK(files::is_file(p.root + "/Praesentatio/publicados/2027-03-22-relatorio-2/relatorio.md"));
}

// PRE-003: a photo with EXIF and GPS, an SVG that fetches from outside and a PDF with an author. The derivatives are
// what goes out, with their fingerprints; the originals stay as they were; the PDF waits for a decision.
TEST(pre_003_ativos_limpos_e_decisao) {
    Sample p;
    const std::string folder = p.root + "/Investigatio/experimentos/exp01/";
    const std::string exif = std::string("Exif\0\0II*\0\x08\0\0\0\x01\0\x25\x88\x04\0\x01\0\0\0\x1a\0\0\0\0\0\0\0", 32);
    const std::string photo = std::string("\xFF\xD8\xFF\xE1\0\x22", 6) + exif +
                              std::string("\xFF\xDA\0\x08\x01\x01\0\0\x3F\0\x12\x34\xFF\xD9", 14);
    files::write_atomic(folder + "foto.jpg", photo);
    const std::string before = sha256(photo);
    files::write_atomic(folder + "remota.svg", "<svg><image href='http://example.org/x.png'/></svg>");
    files::write_atomic(folder + "curva.pdf", "%PDF-1.4\n<< /Author (Marina Duarte) >>\n%%EOF\n");
    run(p.c, "praesentatio novo", {"Relatório"});
    run(p.c, "praesentatio inclui", {"relatorio", "exp01/foto.jpg"});
    run(p.c, "praesentatio inclui", {"relatorio", "exp01/remota.svg"});
    CHECK(has(p.compiled(), "conteúdo ativo", true));
    CHECK(!refused([&] { run(p.c, "praesentatio promove", {"relatorio"}); }).empty());
    run(p.c, "praesentatio retira", {"relatorio", "exp01/remota.svg"});
    run(p.c, "praesentatio inclui", {"relatorio", "exp01/curva.pdf"});
    const auto compiled = p.compiled();
    CHECK(compiled.decisions() == 1 && compiled.critical() == 0);
    run(p.c, "praesentatio promove", {"relatorio"});
    CHECK(refused([&] { run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}}); }).find("decisão") !=
          std::string::npos);
    const Result prepared =
        run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}, {"aceitar-sem-limpeza", ""}});
    CHECK(prepared.message.find("metadados retirados de 1 figura") != std::string::npos);
    const std::string preview = p.root + "/Praesentatio/previas/relatorio/";
    const Json m = Json::parse(files::read(preview + "manifesto.json"));
    bool photo_ok = false, pdf_ok = false;
    for (const Json& x : m.find("limpeza")->items()) {
        const std::string out = files::read(preview + x.str("arquivo"));
        if (x.str("origem") == "Investigatio/experimentos/exp01/foto.jpg")
            photo_ok = x.flag("verificavel") && x.str("sha256_origem") == before && x.str("sha256") == sha256(out) &&
                       out.find("Exif") == std::string::npos && x.find("retirado")->items()[0].text() == "EXIF com GPS";
        if (x.str("origem") == "Investigatio/experimentos/exp01/curva.pdf")
            pdf_ok = !x.flag("verificavel") && x.find("decisao") && x.find("decisao")->str("por") == "Marina Duarte";
    }
    CHECK(photo_ok && pdf_ok);
    EQUAL(sha256(files::read(folder + "foto.jpg")), before);  // the original is the person's
    // The decision goes with the approved preview into the publication.
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
    const Json published =
        Json::parse(files::read(p.root + "/Praesentatio/publicados/2027-03-22-relatorio/manifesto.json"));
    bool decided = false;
    for (const Json& x : published.find("limpeza")->items()) decided = decided || x.find("decisao");
    CHECK(decided);
}

// PRE-002: authorship, the institution in the text, a figure named after the author and a PDF with the author
// inside. The anonymous edition has no structured field that names them; the text is listed to be looked at.
TEST(pre_002_edicao_anonima) {
    Sample p;
    Project project = p.space.ws.project("tcc");
    project.institution = "Universidade Federal de Exemplo (UFEX)";
    project.advisor = "Heitor Valadares";
    p.space.ws.save(project);
    files::write_atomic(p.root + "/Scriptorium/cega.org",
                        "#+TITLE: Cega\n\n* Método\nMedido no laboratório da UFEX; contato marina@ufex.br.\n"
                        "* Agradecimentos\nA Heitor Valadares.\n");
    const std::string figure = p.root + "/Investigatio/experimentos/exp01/grafico-duarte.svg";
    files::write_atomic(figure, "<svg xmlns='http://www.w3.org/2000/svg'><metadata>Marina Duarte</metadata>"
                                "<rect width='1' height='1'/></svg>");
    run(p.c, "praesentatio novo", {"Avaliação"}, {{"anonimo", ""}});
    run(p.c, "praesentatio inclui", {"avaliacao", "Scriptorium/cega.org::Método"});
    run(p.c, "praesentatio inclui", {"avaliacao", "Scriptorium/cega.org::Agradecimentos"});
    run(p.c, "praesentatio inclui", {"avaliacao", "exp01/grafico-duarte.svg"});
    run(p.c, "praesentatio promove", {"avaliacao"});
    const Result r = run(p.c, "praesentatio prepara", {"avaliacao"}, {{"formato", "md"}});
    std::string listed;
    for (const auto& row : r.rows) listed += row[0] + ":" + row[1] + " " + row[2] + "\n";
    for (const char* wanted : {"instituição: UFEX", "e-mail: marina@ufex.br", "agradecimentos",
                               "orientação: Heitor Valadares", "nome da autoria: Duarte"})
        CHECK(listed.find(wanted) != std::string::npos);
    CHECK(r.message.find("Nenhum anonimato é absoluto") != std::string::npos);
    const std::string base = p.root + "/Praesentatio/previas/avaliacao/";
    const std::string md = files::read(base + "envio/avaliacao.md");
    CHECK(md.find("Marina Duarte") == std::string::npos && md.find("grafico-duarte") == std::string::npos);
    CHECK(md.find("figuras/figura-1.svg") != std::string::npos);
    CHECK(files::read(base + "envio/figuras/figura-1.svg").find("Marina") == std::string::npos);
    CHECK(files::read(figure).find("Marina Duarte") != std::string::npos);  // the original keeps its authorship
    // The audit of the package says the same list.
    const Result audit = run(p.c, "praesentatio audita", {"avaliacao"});
    bool listed_in_audit = false;
    for (const auto& row : audit.rows) listed_in_audit = listed_in_audit || row[1] == "identificador";
    CHECK(listed_in_audit);
    // A PDF with the author inside: the Studium cannot clean it, so the anonymous edition does not go.
    files::write_atomic(p.root + "/Investigatio/experimentos/exp01/curva.pdf",
                        "%PDF-1.4\n<< /Author (Marina Duarte) >>\n%%EOF\n");
    run(p.c, "praesentatio reabre", {"avaliacao"});
    run(p.c, "praesentatio inclui", {"avaliacao", "exp01/curva.pdf"});
    run(p.c, "praesentatio promove", {"avaliacao"});
    CHECK(refused([&] {
              run(p.c, "praesentatio prepara", {"avaliacao"}, {{"formato", "md"}, {"aceitar-sem-limpeza", ""}});
          }).find("Marina Duarte") != std::string::npos);
    run(p.c, "praesentatio reabre", {"avaliacao"});
    run(p.c, "praesentatio retira", {"avaliacao", "exp01/curva.pdf"});
    run(p.c, "praesentatio promove", {"avaliacao"});
    run(p.c, "praesentatio prepara", {"avaliacao"}, {{"formato", "md"}});
    const Result published = run(p.c, "praesentatio publica", {"avaliacao"}, {{"formato", "md"}, {"confirmar", ""}});
    CHECK(published.message.find("/envio") != std::string::npos);
    const std::string out = p.root + "/Praesentatio/publicados/2027-03-22-avaliacao/";
    CHECK(files::is_file(out + "envio/avaliacao.md") && files::is_file(out + "manifesto.json"));
    EQUAL(run(p.c, "praesentatio verifica", {"avaliacao"}).status, 0);
    // The manifest stays with the person and keeps the authorship of the project.
    CHECK(Json::parse(files::read(out + "manifesto.json")).find("aprovado")->str("autoria") == "Marina Duarte");
}

// PRE-007: a review of v1, v2 with the passage moved; answered and closed; the link to the original stays, and the
// answer goes out without the internal note.
TEST(pre_007_pareceres_de_terceiros) {
    Sample p;
    // The help of the Praesentatio names its review commands, which are those of the Scriptorium.
    const std::string help = run(p.c, "ajuda", {"praesentatio"}).text;
    CHECK(help.find("praesentatio parecer importa <alvo> <arquivo.csv>") != std::string::npos &&
          help.find("o mesmo que scriptorium comentario importa") != std::string::npos);
    run(p.c, "praesentatio novo", {"Relatório"});
    run(p.c, "praesentatio inclui", {"relatorio", "Scriptorium/metodo.org::Medição"});
    run(p.c, "praesentatio promove", {"relatorio"});
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
    const std::string v1 = "Praesentatio/publicados/2027-03-22-relatorio";
    const std::string v1_text = files::read(p.root + "/" + v1 + "/relatorio.md");
    int line = 0, n = 0;
    for (const std::string& l : text::lines(v1_text)) {
        ++n;
        if (l.find("mede o instante") != std::string::npos) line = n;
    }
    CHECK(line > 0);
    const std::string review = p.space.path + "/parecer.csv";
    files::write_new(review, "linha,trecho,comentario,categoria\n" + std::to_string(line) +
                                 ",mede o instante,Qual a resolução do carimbo?,método\n");
    run(p.c, "praesentatio parecer importa", {v1, review}, {{"autor", "Revisora anônima"}});
    // v2: a sentence comes before the passage.
    const std::string text = p.root + "/Scriptorium/metodo.org";
    std::string changed = files::read(text);
    changed.replace(changed.find("O carimbo"), 0, "Antes de tudo, o banco foi calibrado.\n\n");
    files::write_atomic(text, changed);
    run(p.c, "praesentatio reabre", {"relatorio"});
    run(p.c, "praesentatio promove", {"relatorio"});
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
    const std::string v2 = "Praesentatio/publicados/2027-03-22-relatorio-2";
    const Result against = run(p.c, "praesentatio pareceres", {v1}, {{"contra", v2}});
    CHECK(against.rows.size() == 1 && against.rows[0][2] == "movido" &&
          against.rows[0][3] == v2 + "/relatorio.md:" + std::to_string(line + 2));
    EQUAL(run(p.c, "praesentatio pareceres", {v1}).rows[0][2], std::string("no lugar"));  // v1 is as it was
    run(p.c, "praesentatio parecer responde", {"c0001"}, {{"texto", "Um microssegundo, pelo cristal."}});
    run(p.c, "scriptorium comentario nota", {"c0001"}, {{"texto", "Pedir a folha de dados ao laboratório."}});
    run(p.c, "praesentatio parecer resolve", {"c0001"});
    run(p.c, "praesentatio parecer exporta", {v1}, {{"estado", "resolvido"}});
    std::string answers;
    for (const files::Entry& e : files::list(p.root + "/Scriptorium/Exportacoes"))
        if (text::starts_with(e.name, "respostas-"))
            answers = files::read(p.root + "/Scriptorium/Exportacoes/" + e.name);
    CHECK(answers.find("Um microssegundo") != std::string::npos &&
          answers.find("Revisora anônima") != std::string::npos);
    CHECK(answers.find("laboratório") == std::string::npos);
    EQUAL(files::read(p.root + "/" + v1 + "/relatorio.md"), v1_text);
}

// PRE-001: the same project, two recipient profiles: each package takes its own subset, audited; a profile changed
// later leaves the earlier publication as it was; a summary takes of each text its first paragraph.
TEST(pre_001_perfis_de_destinatario) {
    Sample p;
    run(p.c, "notae nova", {"Observação de bancada"}, {{"id", "bancada"}, {"tipo", "atomica"}});
    const std::string note = p.root + "/Notae/Acervo/bancada.org";
    files::write_atomic(note, "#+TITLE: Observação de bancada\n#+STUDIUM_VISIBILITY: publica\n\nO cristal aqueceu.\n");
    const auto items = [&](const std::string& slug) {
        run(p.c, "praesentatio inclui", {slug, "Scriptorium/metodo.org::Medição"});
        run(p.c, "praesentatio inclui", {slug, "exp01/grafico.svg"});
        run(p.c, "praesentatio inclui", {slug, "Notae/Acervo/bancada.org"});
    };
    run(p.c, "praesentatio novo", {"Para a banca"}, {{"perfil", "banca"}});
    run(p.c, "praesentatio novo", {"Para a coautoria"}, {{"perfil", "coautoria"}});
    items("para-a-banca");
    items("para-a-coautoria");
    CHECK(has(p.compiled("para-a-banca"), "fora do perfil", true));  // the board takes no working notes
    CHECK(!has(p.compiled("para-a-coautoria"), "fora do perfil", true));
    run(p.c, "praesentatio retira", {"para-a-banca", "Notae/Acervo/bancada.org"});
    CHECK(!has(p.compiled("para-a-banca"), "fora do perfil", true));
    for (const char* slug : {"para-a-banca", "para-a-coautoria"}) {
        run(p.c, "praesentatio promove", {slug});
        run(p.c, "praesentatio prepara", {slug}, {{"formato", "md"}});
        run(p.c, "praesentatio publica", {slug}, {{"formato", "md"}, {"confirmar", ""}});
    }
    const std::string board = p.root + "/Praesentatio/publicados/2027-03-22-para-a-banca/para-a-banca.md";
    const std::string authors = p.root + "/Praesentatio/publicados/2027-03-22-para-a-coautoria/para-a-coautoria.md";
    CHECK(files::read(board).find("O cristal aqueceu") == std::string::npos);
    CHECK(files::read(authors).find("O cristal aqueceu") != std::string::npos);
    // The profile of the second changes now: its publication does not.
    const std::string before = files::read(authors);
    const std::string manifest =
        files::read(p.root + "/Praesentatio/publicados/2027-03-22-para-a-coautoria/manifesto.json");
    run(p.c, "praesentatio perfil", {"para-a-coautoria", "banca"});
    CHECK(has(p.compiled("para-a-coautoria"), "fora do perfil", true));
    EQUAL(files::read(authors), before);
    EQUAL(files::read(p.root + "/Praesentatio/publicados/2027-03-22-para-a-coautoria/manifesto.json"), manifest);
    // A summary: of each text, its headings and the first paragraph under each.
    std::string text = files::read(p.root + "/Scriptorium/metodo.org");
    text.replace(text.find("# comentário interno"), 0, "\nUm segundo parágrafo, que o resumo deixa de fora.\n\n");
    files::write_atomic(p.root + "/Scriptorium/metodo.org", text);
    run(p.c, "praesentatio novo", {"Técnico"}, {{"perfil", "relatorio-tecnico"}});
    run(p.c, "praesentatio inclui", {"tecnico", "Scriptorium/metodo.org::Medição"});
    std::string body;
    for (const auto& n : p.compiled("tecnico").nodes) body += n.text + "\n";
    CHECK(body.find("O carimbo do controlador") != std::string::npos);
    CHECK(body.find("segundo parágrafo") == std::string::npos);
    const Result listed = run(p.c, "praesentatio destinatarios", {});
    CHECK(listed.rows.size() >= 6);
}

// PRE-006: a meeting with an agenda and two commitments, a new deadline, feedback and the minutes published; the
// commitments are never copied, and the private feedback never leaves the file.
TEST(pre_006_reunioes_de_orientacao) {
    Sample p;
    run(p.c, "praesentatio reuniao nova", {"Orientação de março"},
        {{"data", "24/03/2027"},
         {"hora", "14:00"},
         {"participantes", "Marina Duarte; Heitor Valadares"},
         {"pauta", "Medições do banco; Prazo da qualificação"}});
    const std::string id = "2027-03-24-orientacao-de-marco";
    run(p.c, "praesentatio reuniao compromisso", {id, "Repetir", "a", "medição"}, {{"prazo", "02/04/2027"}});
    run(p.c, "praesentatio reuniao compromisso", {id, "Escrever", "os", "resultados"},
        {{"prazo", "10/04/2027"}, {"responsavel", "Marina Duarte"}});
    const std::string file = p.root + "/Praesentatio/Reunioes/" + id + ".org";
    std::string text = files::read(file);
    text.replace(text.find("** Compromissos"), 0,
                 "O método está claro; falta a calibração.\n*** Impressões :privado:\nAchei a orientação apressada.\n");
    text.replace(text.find("** Notas privadas :privado:\n") + 28, 0, "Preocupada com o prazo.\n");
    files::write_atomic(file, text);
    const auto tasks = [&] {
        Agenda agenda(p.root);
        agenda.load();
        std::vector<Entry> out;
        for (const Entry& e : agenda.entries())
            if (e.path == "Praesentatio/Reunioes/" + id + ".org") out.push_back(e);
        return out;
    };
    const auto before = tasks();
    EQUAL(before.size(), size_t{3});  // the meeting and its two commitments, where they are written
    std::string first;
    for (const Entry& e : before)
        if (e.title == "Repetir a medição") first = e.id;
    CHECK(!first.empty());
    // A new deadline: the same commitment, one line changed, nothing copied.
    run(p.c, "agenda adia", {first, "09/04/2027"}, {{"motivo", "o cristal novo atrasou"}});
    const auto after = tasks();
    EQUAL(after.size(), size_t{3});
    for (const Entry& e : after)
        if (e.title == "Repetir a medição") EQUAL(e.date.iso(), std::string("2027-04-09"));
    EQUAL(run(p.c, "praesentatio reunioes", {}).rows[0][4], std::string("2 de 2 em aberto"));
    // The minutes: everything that is not private; and an agenda alone, when only that is asked.
    run(p.c, "praesentatio reuniao ata", {id});
    const std::string minutes = files::read(p.root + "/Praesentatio/publicados/2027-03-22-ata-" + id + "/ata.md");
    CHECK(minutes.find("Medições do banco") != std::string::npos &&
          minutes.find("falta a calibração") != std::string::npos);
    CHECK(minutes.find("- [ ] Repetir a medição (até 09/04/2027)") != std::string::npos);
    CHECK(minutes.find("apressada") == std::string::npos && minutes.find("Preocupada") == std::string::npos);
    run(p.c, "praesentatio reuniao ata", {id}, {{"so", "pauta"}});
    const std::string agenda_only = files::read(p.root + "/Praesentatio/publicados/2027-03-22-ata-" + id + "-2/ata.md");
    CHECK(agenda_only.find("Medições do banco") != std::string::npos &&
          agenda_only.find("Repetir") == std::string::npos);
    EQUAL(run(p.c, "praesentatio verifica", {}).status, 0);
}

// PRE-009: two publications; an item in, an item out, a text changed, a run that failed, a public note changed and
// a private one changed too. The report says the first five, and never the private note.
TEST(pre_009_relatorio_de_mudancas) {
    Sample p;
    run(p.c, "notae nova", {"Observação de bancada"}, {{"id", "bancada"}, {"tipo", "atomica"}});
    run(p.c, "notae nova", {"Segredo"}, {{"id", "segredo"}, {"tipo", "atomica"}});
    const std::string note = p.root + "/Notae/Acervo/bancada.org";
    files::write_atomic(note, "#+TITLE: Observação de bancada\n#+STUDIUM_VISIBILITY: publica\n\nO cristal aqueceu.\n");
    run(p.c, "praesentatio novo", {"Relatório"});
    for (const char* item : {"Scriptorium/metodo.org::Medição", "exp01/grafico.svg", "H01", "Notae/Acervo/bancada.org"})
        run(p.c, "praesentatio inclui", {"relatorio", item});
    run(p.c, "praesentatio promove", {"relatorio"});
    run(p.c, "praesentatio prepara", {"relatorio"}, {{"formato", "md"}});
    run(p.c, "praesentatio publica", {"relatorio"}, {{"formato", "md"}, {"confirmar", ""}});
    // What happens after the first publication.
    run(p.c, "praesentatio reabre", {"relatorio"});
    run(p.c, "praesentatio inclui", {"relatorio", "@silva2024"});
    run(p.c, "praesentatio retira", {"relatorio", "Investigatio/hipoteses.org::H01"});
    const std::string text = p.root + "/Scriptorium/metodo.org";
    std::string changed = files::read(text);
    changed.replace(changed.find("mede o instante"), 15, "registra o instante");
    changed.replace(changed.find("#+TITLE: Método\n"), 16, "#+TITLE: Método\n#+STUDIUM_ESTADO: pronto\n");
    files::write_atomic(text, changed);
    files::write_atomic(note, "#+TITLE: Observação de bancada\n#+STUDIUM_VISIBILITY: publica\n\nO cristal esfriou.\n");
    files::write_atomic(p.root + "/Notae/Acervo/segredo.org", "#+TITLE: Segredo\n\nNinguém deve saber disto.\n");
    files::make_directories(p.root + "/Investigatio/experimentos/exp01/execucoes/run02");
    files::write_atomic(
        p.root + "/Investigatio/experimentos/exp01/execucoes/run02/manifesto.json",
        "{\"formato\": \"studium-execucao\", \"versao_formato\": 1, \"execucao\": \"run02\", "
        "\"situacao\": \"falhou\", \"inicio\": \"2027-03-22T15:00:00-03:00\", \"erro\": \"o sensor caiu\"}\n");
    const Result report =
        run(p.c, "praesentatio mudancas", {"relatorio"}, {{"grava", ""}, {"contexto", "Medições refeitas."}});
    std::string all;
    for (const auto& row : report.rows) all += row[0] + " | " + row[1] + " | " + row[2] + "\n";
    for (const char* wanted : {"itens | entrou | @silva2024", "itens | saiu | Investigatio/hipoteses.org::H01",
                               "fontes | mudou | Scriptorium/metodo.org", "experimentos | falhou | ",
                               "notas | mudou | Notae/Acervo/bancada.org",
                               "manuscritos | de em redação para pronto | Scriptorium/metodo.org"})
        CHECK(all.find(wanted) != std::string::npos);
    CHECK(all.find("segredo") == std::string::npos && report.text.find("registra o instante") != std::string::npos);
    std::string written;
    for (const files::Entry& e : files::list(p.root + "/Praesentatio/relatorios"))
        written = files::read(p.root + "/Praesentatio/relatorios/" + e.name);
    CHECK(written.find("Medições refeitas.") != std::string::npos &&
          written.find("Ninguém deve saber") == std::string::npos);
    CHECK(written.find("segredo") == std::string::npos);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
