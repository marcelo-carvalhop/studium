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
    for (const auto* choice : {"generico/1/padrao", "artigo/1/padrao", "academico/1/padrao", "laboratorio/1/revisao"}) {
        a.words[0] = choice;
        a.options["pacote"] = std::string(choice).substr(0, std::string(choice).find('/')) + "-pdf";
        const auto r = run(s, "scriptorium exemplaria exporta", a);
        CHECK(files::read(r.json.str("arquivo")).starts_with("%PDF-"));
        CHECK(files::is_file(r.json.str("pacote") + "/compilacao.log"));
    }
}
int main(int argc, char** argv) { return check::run(argc, argv); }
