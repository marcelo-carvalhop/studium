#include "check.hpp"
#include "core/exemplaria.hpp"
#include "core/isolamento.hpp"
#include "fixture.hpp"

using namespace studium;
using fixture::Space;

namespace {
Result run(Space& s, std::string_view name, Arguments args = {}) {
    Context c{s.ws, "tcc", false};
    for (const auto& cmd : commands())
        if (cmd.name == name) return cmd.run(c, args);
    throw Error("Comando ausente.");
}
void manuscript(Space& s) {
    s.simple();
    files::write_new(s.ws.project_path("tcc") + "/Scriptorium/texto.org",
                     "#+TITLE: Método\n\nO texto científico.\n\n* Privado :noexport:\nSEGREDO_TESTE\n");
    run(s, "scriptorium compoe", {{"Scriptorium/texto.org"}, {{"acao", "incluir"}}});
}
Arguments import_args(const std::string& dir) {
    return {{"laboratorio/1", dir},
            {{"licenca", "GPL-3.0-or-later"}, {"origem", "Fixture"}, {"principal", "base.tex"}}};
}
const std::string adapted =
    "\\documentclass{laboratorio}\n\\title{@@TITULO@@}\n\\author{@@AUTORES@@}\n"
    "\\begin{document}\n\\maketitle\n\\instituicao{@@AFILIACOES@@}\n@@RESUMO@@\n@@CORPO@@\n\\end{document}\n";
void import_lab(Space& s) {
    const auto dir = s.path + "/modelo";
    files::make_directories(dir + "/recursos");
    files::write_new(dir + "/base.tex", "\\documentclass[11pt]{laboratorio}\n\\begin{document}Teste\\end{document}\n");
    files::write_new(dir + "/laboratorio.cls",
                     "\\ProvidesClass{laboratorio}\n\\LoadClass{article}\n\\RequirePackage{amsmath}\n"
                     "\\newcommand{\\instituicao}[1]{#1}\n");
    files::write_new(dir + "/recursos/LEIA-ME.txt", "Licença GPL-3.0-or-later\n");
    run(s, "scriptorium exemplaria importa", import_args(dir));
}
void adapt_lab(Space& s) {
    const auto path = s.path + "/adaptado.tex";
    files::write_new(path, adapted);
    Arguments a{{"laboratorio/1/revisao", path}, {{"licenca", "GPL-3.0-or-later"}, {"origem", "Fixture"}}};
    const auto plan = run(s, "scriptorium exemplaria adapta", a).json;
    CHECK(plan.str("plano_sha256").size() == 64);
    CHECK(!files::exists(s.ws.root() + "/Templates/Exemplaria/laboratorio/1/adaptadores/revisao"));
    a.options["confirmar"] = "sim";
    a.options["sha256"] = "errado";
    THROWS(run(s, "scriptorium exemplaria adapta", a));
    a.options["sha256"] = plan.str("plano_sha256");
    run(s, "scriptorium exemplaria adapta", a);
    THROWS(run(s, "scriptorium exemplaria adapta", a));
}
bool available() {
    return !process::which("pandoc").empty() && (process::pandoc_sandbox() || isolamento::missing().empty());
}
bool pdf_available() { return available() && isolamento::missing().empty() && !process::which("pdflatex").empty(); }
void register_adapter(Space& s, const std::string& selector, const std::string& tex,
                      std::map<std::string, std::string> extra = {}) {
    const auto path = s.path + "/" + selector.substr(selector.rfind('/') + 1) + ".tex";
    files::write_new(path, tex);
    Arguments a{{selector, path}, {{"licenca", "GPL-3.0-or-later"}, {"origem", "Fixture"}}};
    for (const auto& [k, v] : extra) a.options[k] = v;
    const auto plan = run(s, "scriptorium exemplaria adapta", a).json;
    a.options["confirmar"] = "sim";
    a.options["sha256"] = plan.str("plano_sha256");
    run(s, "scriptorium exemplaria adapta", a);
}
std::string failure(Space& s, std::string_view name, const Arguments& a) {
    try {
        run(s, name, a);
    } catch (const Error& e) {
        return e.what();
    }
    return {};
}
// What Pandoc writes beyond plain paragraphs: list with checkboxes, table, link and note.
const char* rich = "#+TITLE: Resultados\n\nLista de conferência:\n\n- [ ] pendente\n- [X] feito\n\n"
                   "| Grandeza | Valor |\n|----------+-------|\n| A        | 1     |\n\n"
                   "Endereço: [[https://example.org/a_b][exemplo]] e nota[fn:1].\n\n[fn:1] Nota de rodapé.\n";
}  // namespace
TEST(exemplaria_catalogo_e_adaptador) {
    Space s;
    manuscript(s);
    import_lab(s);
    THROWS(run(s, "scriptorium exemplaria importa", import_args(s.path + "/modelo")));
    auto inspect = run(s, "scriptorium exemplaria inspeciona", {{"laboratorio/1"}, {}}).json;
    CHECK(inspect.find("inspecao") && inspect.find("inspecao")->str("classe") == "laboratorio");
    adapt_lab(s);
    auto q = exemplaria::choice(s.ws, "laboratorio/1/revisao");
    CHECK(q.maps("AFILIACOES") && !q.maps("ANEXOS"));
    EQUAL(exemplaria::list(s.ws).size(), size_t(1));
    run(s, "scriptorium composicao ficha", {{}, {{"exemplar", q.selector}}});
    EQUAL(scriptorium::work(s.ws, "tcc", "manuscrito").editorial.exemplar, q.selector);
    files::write_atomic(q.folder + "/originais/base.tex", "Alterado");
    THROWS(exemplaria::choice(s.ws, q.selector));
}
TEST(exemplaria_importacao_recusa_links_e_zip) {
    Space s;
    const auto dir = s.path + "/modelo";
    files::make_directories(dir);
    files::write_new(dir + "/base.tex", adapted);
    CHECK(::symlink("base.tex", (dir + "/link.tex").c_str()) == 0);
    THROWS(run(s, "scriptorium exemplaria importa", import_args(dir)));
    CHECK(!files::exists(s.ws.root() + "/Templates/Exemplaria/laboratorio/1"));
    const auto python = process::which("python3");
    CHECK(!python.empty());
    const auto zip = s.path + "/modelo.zip";
    auto make = [&](const std::string& entry) {
        return process::run(
                   {python, "-I", "-c",
                    "import sys,zipfile\nwith zipfile.ZipFile(sys.argv[1],'w') as z:\n z.writestr(sys.argv[2],'x')\n",
                    zip, entry},
                   {})
            .ok();
    };
    CHECK(make("../evasao.tex"));
    THROWS(run(s, "scriptorium exemplaria importa", import_args(zip)));
    CHECK(!files::exists(s.path + "/evasao.tex"));
    CHECK(make("/base.tex"));
    THROWS(run(s, "scriptorium exemplaria importa", import_args(zip)));
    CHECK(make("base.tex"));
    run(s, "scriptorium exemplaria importa", import_args(zip));
    CHECK(exemplaria::list(s.ws).size() == 1);
}
TEST(exemplaria_manifesto_comunitario) {
    Space s;
    const auto dir = s.path + "/comunitario";
    files::make_directories(dir);
    files::write_new(dir + "/base.tex", adapted);
    files::write_new(
        dir + "/exemplaria.json",
        R"({"schema":1,"id":"laboratorio","versao":"1","nome":"Laboratório","tipo":"texto","idioma":"pt-BR","motor":"pdflatex","licenca":"GPL-3.0-or-later","origem":"Fixture","principal":"base.tex"})");
    run(s, "scriptorium exemplaria importa", {{"laboratorio/1", dir}, {{"manifesto", "sim"}}});
    EQUAL(exemplaria::list(s.ws).front().name, std::string("Laboratório"));
}
TEST(exemplaria_fontes_e_edicao) {
    Space s;
    manuscript(s);
    import_lab(s);
    adapt_lab(s);
    for (const auto* family : {"generico", "artigo", "academico"})
        run(s, "scriptorium exemplaria instala", {{family}, {}});
    const auto project = s.ws.project_path("tcc");
    const auto source = files::read(project + "/Scriptorium/texto.org");
    if (!available()) {
        std::puts("        Pandoc seguro indisponível; teste de fontes não executado.");
        CHECK(!std::getenv("STUDIUM_REQUIRE_EXEMPLARIA_PDF"));
        return;
    }
    for (const auto* choice : {"generico/1/padrao", "artigo/1/padrao", "academico/1/padrao", "laboratorio/1/revisao"}) {
        Arguments a{{choice},
                    {{"formato", "tex"}, {"pacote", std::string(choice).substr(0, std::string(choice).find('/'))}}};
        THROWS(run(s, "scriptorium exemplaria exporta", a));
        a.options["autorizar-modelo"] = "sim";
        const auto result = run(s, "scriptorium exemplaria exporta", a);
        const auto dir = result.json.str("pacote");
        CHECK(!result.failed() && files::is_file(dir + "/SHA256SUMS"));
        const auto tex = files::read(dir + "/manuscrito.tex");
        CHECK(tex.find("Texto") != std::string::npos || tex.find("texto científico") != std::string::npos);
        CHECK(tex.find("SEGREDO_TESTE") == std::string::npos && tex.find("@@CORPO@@") == std::string::npos);
        // Pandoc's macros reach a model that lacks them only as fallbacks.
        CHECK(tex.find("\\hypertarget{") == std::string::npos ||
              tex.find("\\@ifundefined{hypertarget}") != std::string::npos);
        process::Options o;
        o.directory = dir;
        CHECK(process::run({"sha256sum", "-c", "SHA256SUMS"}, o).ok());
        THROWS(run(s, "scriptorium exemplaria exporta", a));
    }
    EQUAL(files::read(project + "/Scriptorium/texto.org"), source);
    run(s, "scriptorium edicao congela",
        {{"com-modelo"}, {{"formato", "tex"}, {"exemplar", "laboratorio/1/revisao"}, {"autorizar-modelo", "sim"}}});
    CHECK(!run(s, "scriptorium edicao confere", {{"com-modelo"}, {}}).failed());
}
TEST(exemplaria_csl_biblatex_e_anexos) {
    Space s;
    manuscript(s);
    const auto root = s.ws.project_path("tcc");
    files::write_atomic(root + "/Scriptorium/texto.org", "#+TITLE: Método\n\nResultado [cite:@silva].\n");
    files::write_atomic(root + "/Bibliotheca/referencias.bib",
                        "@article{silva, author={Silva, Ana}, title={Rede}, year={2024}, journal={Revista}}\n"
                        "@article{privada, title={EXCLUIR}}\n");
    if (!available()) return;
    run(s, "scriptorium exemplaria instala", {{"generico"}, {}});
    run(s, "scriptorium composicao elemento", {{"referencias"}, {}});
    auto result = run(
        s, "scriptorium exemplaria exporta",
        {{"generico/1/padrao"}, {{"formato", "tex"}, {"norma", ""}, {"autorizar-modelo", "sim"}, {"pacote", "csl"}}});
    const auto tex = files::read(result.json.str("arquivo"));
    CHECK(tex.find("Silva") != std::string::npos);
    CHECK(tex.find(R"(\begin{CSLReferences})") != std::string::npos);
    CHECK(tex.find("EXCLUIR") == std::string::npos);
    CHECK(files::is_file(result.json.str("pacote") + "/estilo.csl"));

    import_lab(s);
    files::write_new(s.path + "/biblatex.tex", R"TEX(\documentclass{laboratorio}
\usepackage{biblatex}
\addbibresource{referencias.bib}
\title{@@TITULO@@}\author{@@AUTORES@@}
\begin{document}
@@CORPO@@
@@BIBLIOGRAFIA@@
@@ANEXOS@@
\end{document}
)TEX");
    Arguments a{{"laboratorio/1/biblatex", s.path + "/biblatex.tex"},
                {{"licenca", "GPL-3.0-or-later"}, {"origem", "Fixture"}, {"bibliografia", "biblatex"}}};
    const auto plan = run(s, "scriptorium exemplaria adapta", a).json;
    a.options["confirmar"] = "sim";
    a.options["sha256"] = plan.str("plano_sha256");
    run(s, "scriptorium exemplaria adapta", a);
    Arguments export_args{{"laboratorio/1/biblatex"},
                          {{"formato", "tex"}, {"norma", ""}, {"autorizar-modelo", "sim"}, {"pacote", "biblatex"}}};
    THROWS(run(s, "scriptorium exemplaria exporta", export_args));
    run(s, "scriptorium compoe", {{"elemento:referencias"}, {{"acao", "excluir"}}});
    files::write_new(root + "/Scriptorium/anexo.org", "#+TITLE: Anexo\n\nMaterial anexo.\n");
    run(s, "scriptorium compoe", {{"Scriptorium/anexo.org"}, {{"acao", "incluir"}}});
    run(s, "scriptorium composicao papel", {{"Scriptorium/anexo.org", "anexo"}, {}});
    result = run(s, "scriptorium exemplaria exporta", export_args);
    const auto exported = files::read(result.json.str("arquivo"));
    CHECK(exported.find(R"(\autocite{silva})") != std::string::npos ||
          exported.find(R"(\cite{silva})") != std::string::npos);
    const auto bib = exported.find(R"(\printbibliography)"), annex = exported.find("Material anexo.");
    CHECK(bib != std::string::npos && annex != std::string::npos && bib < annex);
    CHECK(exported.find("studiumannexboundary") == std::string::npos);
}
TEST(exemplaria_pdf_isolado) {
    Space s;
    manuscript(s);
    run(s, "scriptorium exemplaria instala", {{"generico"}, {}});
    Arguments a{{"generico/1/padrao"}, {{"formato", "pdf"}, {"pacote", "pdf-teste"}, {"autorizar-modelo", "sim"}}};
    if (!available() || !isolamento::missing().empty() || process::which("pdflatex").empty()) {
        THROWS(run(s, "scriptorium exemplaria exporta", a));
        CHECK(!files::exists(s.ws.project_path("tcc") + "/Scriptorium/Exportacoes/pdf-teste"));
        std::puts("        PDF isolado indisponível; recusa segura conferida.");
        CHECK(!std::getenv("STUDIUM_REQUIRE_EXEMPLARIA_PDF"));
        return;
    }
    for (const auto* family : {"artigo", "academico"}) run(s, "scriptorium exemplaria instala", {{family}, {}});
    import_lab(s);
    adapt_lab(s);
    // The lab class loads neither hyperref, amssymb nor booktabs: the fallbacks supply them.
    files::write_new(s.ws.project_path("tcc") + "/Scriptorium/rico.org", rich);
    run(s, "scriptorium compoe", {{"Scriptorium/rico.org"}, {{"acao", "incluir"}}});
    for (const auto* choice : {"generico/1/padrao", "academico/1/padrao", "laboratorio/1/revisao"}) {
        a.words[0] = choice;
        a.options["pacote"] = std::string(choice).substr(0, std::string(choice).find('/')) + "-pdf";
        const auto r = run(s, "scriptorium exemplaria exporta", a);
        CHECK(files::read(r.json.str("arquivo")).starts_with("%PDF-"));
        CHECK(files::is_file(r.json.str("pacote") + "/compilacao.log"));
    }
    // Two columns and a long table cannot be combined; the refusal names the cause.
    a.words[0] = "artigo/1/padrao";
    a.options["pacote"] = "artigo-pdf";
    CHECK(failure(s, "scriptorium exemplaria exporta", a).find("duas colunas") != std::string::npos);
    CHECK(!files::exists(s.ws.project_path("tcc") + "/Scriptorium/Exportacoes/artigo-pdf"));
    a.options["formato"] = "tex";
    a.options["pacote"] = "artigo-tex";
    CHECK(run(s, "scriptorium exemplaria exporta", a).message.find("duas colunas") != std::string::npos);
}
TEST(exemplaria_bibtex_natbib) {
    Space s;
    manuscript(s);
    const auto root = s.ws.project_path("tcc");
    files::write_atomic(root + "/Scriptorium/texto.org", "#+TITLE: Método\n\nResultado [cite:@silva].\n");
    files::write_atomic(root + "/Bibliotheca/referencias.bib",
                        "@article{silva, author={Silva, Ana}, title={Rede}, year={2024}, journal={Revista}}\n");
    import_lab(s);
    const std::string head = "\\documentclass{laboratorio}\n\\usepackage{natbib}\n";
    const std::string body = "\\title{@@TITULO@@}\\author{@@AUTORES@@}\n\\begin{document}\n@@CORPO@@\n";
    // BibTeX needs a place for \bibliography.
    THROWS(register_adapter(s, "laboratorio/1/sem-lugar", head + body + "\\end{document}\n",
                            {{"bibliografia", "bibtex"}}));
    register_adapter(s, "laboratorio/1/sem-estilo", head + body + "@@BIBLIOGRAFIA@@\n\\end{document}\n",
                     {{"bibliografia", "bibtex"}});
    register_adapter(s, "laboratorio/1/natbib",
                     head + "\\bibliographystyle{plainnat}\n" + body + "@@BIBLIOGRAFIA@@\n\\end{document}\n",
                     {{"bibliografia", "bibtex"}});
    EQUAL(exemplaria::choice(s.ws, "laboratorio/1/natbib").bibliography, std::string("bibtex"));
    if (!available()) return;
    Arguments e{{"laboratorio/1/sem-estilo"},
                {{"formato", "tex"}, {"norma", ""}, {"autorizar-modelo", "sim"}, {"pacote", "sem-estilo"}}};
    CHECK(failure(s, "scriptorium exemplaria exporta", e).find("bibliographystyle") != std::string::npos);
    e.words[0] = "laboratorio/1/natbib";
    e.options["pacote"] = "natbib";
    const auto tex = files::read(run(s, "scriptorium exemplaria exporta", e).json.str("arquivo"));
    CHECK(tex.find("\\citep{silva}") != std::string::npos);
    CHECK(tex.find("\\bibliography{referencias}") != std::string::npos);
    run(s, "scriptorium composicao elemento", {{"referencias"}, {}});
    e.options["pacote"] = "natbib-referencias";
    CHECK(failure(s, "scriptorium exemplaria exporta", e).find("BibTeX não combina") != std::string::npos);
    run(s, "scriptorium compoe", {{"elemento:referencias"}, {{"acao", "excluir"}}});
    if (!pdf_available() || process::which("bibtex").empty()) return;
    e.options["formato"] = "pdf";
    e.options["pacote"] = "natbib-pdf";
    const auto r = run(s, "scriptorium exemplaria exporta", e);
    CHECK(files::read(r.json.str("arquivo")).starts_with("%PDF-"));
    CHECK(files::read(r.json.str("pacote") + "/compilacao.log").find("plainnat.bst") != std::string::npos);
}
TEST(exemplaria_validacao_sintetica_e_estado) {
    Space s;
    for (const auto* family : {"generico", "artigo"}) run(s, "scriptorium exemplaria instala", {{family}, {}});
    EQUAL(exemplaria::list(s.ws).front().state, std::string("não conferido"));
    const auto r = run(s, "scriptorium exemplaria confere", {{"artigo/1/padrao"}, {{"compilar", "sim"}}});
    bool named = false;
    for (const auto& row : r.rows) named = named || row.front() == "Duas colunas";
    CHECK(named && r.json.find("validacao"));
    const auto state = exemplaria::list(s.ws).front().state;
    if (pdf_available()) {
        CHECK(!r.failed() && !r.findings);
        CHECK(state == "parcial 22/03/2027");
    } else {
        CHECK(r.findings && !r.failed());
        CHECK(state == "falhou 22/03/2027");
        std::puts("        PDF isolado indisponível; estado de falha conferido.");
        CHECK(!std::getenv("STUDIUM_REQUIRE_EXEMPLARIA_PDF"));
    }
    // A record counts only for the adapter and model it compiled.
    const auto record = s.ws.root() + "/Templates/Exemplaria/artigo/1/validacoes/padrao.json";
    auto json = Json::parse_strict(files::read(record));
    json.set("adaptador_sha256", std::string(64, '0'));
    files::write_atomic(record, json.dump());
    EQUAL(exemplaria::list(s.ws).front().state, std::string("não conferido"));
}
TEST(exemplaria_metadados_selados) {
    Space s;
    run(s, "scriptorium exemplaria instala", {{"generico"}, {}});
    const auto path = s.ws.root() + "/Templates/Exemplaria/generico/1/manifesto.json";
    const auto original = files::read(path);
    CHECK(original.find("metadados_sha256") != std::string::npos);
    exemplaria::choice(s.ws, "generico/1/padrao");
    auto json = Json::parse_strict(original);
    json.set("licenca", "CC0-1.0");
    files::write_atomic(path, json.dump());
    THROWS(exemplaria::choice(s.ws, "generico/1/padrao"));
    // A manifest written before the seal is still read, and the check says so.
    json = Json::parse_strict(original);
    json.erase("metadados_sha256");
    files::write_atomic(path, json.dump());
    const auto r = run(s, "scriptorium exemplaria confere", {{"generico/1/padrao"}, {}});
    bool unsealed = false;
    for (const auto& row : r.rows) unsealed = unsealed || row.back().find("sem selo") != std::string::npos;
    CHECK(unsealed);
}
TEST(exemplaria_conflitos_com_a_composicao) {
    Space s;
    manuscript(s);
    const auto dir = s.path + "/duas";
    files::make_directories(dir);
    files::write_new(dir + "/base.tex", "\\documentclass[twocolumn]{article}\n\\begin{document}x\\end{document}\n");
    run(s, "scriptorium exemplaria importa",
        {{"duas/1", dir}, {{"licenca", "GPL-3.0-or-later"}, {"origem", "Fixture"}, {"principal", "base.tex"}}});
    register_adapter(s, "duas/1/cheio",
                     "\\documentclass[twocolumn]{article}\n\\title{@@TITULO@@}\\author{@@AUTORES@@}\n"
                     "\\begin{document}\n\\maketitle\n\\tableofcontents\n\\begin{abstract}Modelo.\\end{abstract}\n"
                     "@@CORPO@@\n\\bibliography{amostra}\n\\end{document}\n",
                     {{"divisao", "chapter"}});
    const auto q = exemplaria::choice(s.ws, "duas/1/cheio");
    const auto all =
        text::join(exemplaria::conflicts(q, "#+LATEX: \\tableofcontents\n| a | b |\n", true, true, false), "\n");
    for (const auto* expected : {"o sumário", "página de título", "resumo próprio", "comandos bibliográficos",
                                 "não tem \\chapter", "duas colunas"})
        CHECK(all.find(expected) != std::string::npos);
    EQUAL(exemplaria::conflicts(q, "Texto.\n", false, false, false).size(), size_t(2));
    if (!available()) return;
    run(s, "scriptorium composicao elemento", {{"sumario"}, {}});
    const auto r =
        run(s, "scriptorium exemplaria exporta",
            {{"duas/1/cheio"}, {{"formato", "tex"}, {"norma", ""}, {"autorizar-modelo", "sim"}, {"pacote", "cheio"}}});
    CHECK(r.message.find("o sumário") != std::string::npos);
    // EXM-017: with a profile on the work, its rules are still counted under a model.
    run(s, "scriptorium composicao ficha", {{}, {{"perfil", "abnt"}}});
    const auto ruled =
        run(s, "scriptorium exemplaria exporta",
            {{"duas/1/cheio"}, {{"formato", "tex"}, {"norma", ""}, {"autorizar-modelo", "sim"}, {"pacote", "perfil"}}});
    CHECK(ruled.message.find("perfil abnt: ") != std::string::npos);
}
int main(int argc, char** argv) { return check::run(argc, argv); }
