#include "check.hpp"
#include "fixture.hpp"
#include "core/investigatio.hpp"
#include "core/scriptorium.hpp"
#include "base/process.hpp"
#include <thread>
using namespace studium;
using fixture::Screen;
using fixture::Space;
namespace {
Result cmd(Space& s, std::string_view name, std::vector<std::string> words = {},
           std::map<std::string, std::string, std::less<>> opts = {}) {
    Context c{s.ws, "tcc", false};
    for (auto& x : commands())
        if (x.name == name) return x.run(c, Arguments{words, opts});
    throw Error("Comando ausente.");
}
void seed(Space& s) {
    s.simple();
    cmd(s, "investigatio objetivo novo", {"Medir desvio"});
    cmd(s, "investigatio hipotese nova", {"Desvio limitado"}, {{"objetivo", "O01"}});
    cmd(s, "investigatio experimento novo", {"Medição"}, {{"hipotese", "H01"}, {"prazo", "2027-04-15"}});
}
}  // namespace
TEST(protocolo_e_agenda) {
    Space s;
    seed(s);
    auto root = s.ws.project_path("tcc");
    auto e = investigatio::get(s.ws, "tcc", "EXP01");
    EQUAL(e.hypothesis, std::string("H01"));
    CHECK(files::is_file(root + "/" + e.folder + "/" + e.entry));
    auto hs = investigatio::hypotheses(s.ws, "tcc");
    EQUAL(hs.size(), size_t(2));
    cmd(s, "investigatio hipotese estado", {"H01", "corroborada"});
    Context c{s.ws, "tcc", false};
    CHECK(!investigatio::synchronize(c));
    Agenda a(root);
    a.load();
    int n = 0;
    for (auto& x : a.entries())
        if (x.title.starts_with("Investigatio: EXP01")) ++n;
    EQUAL(n, 1);
    cmd(s, "investigatio experimento prazo", {"EXP01", "2027-04-17"});
    a.load();
    for (auto& x : a.entries())
        if (x.title.starts_with("Investigatio: EXP01")) CHECK(x.date == Date::from(2027, 4, 17));
    cmd(s, "investigatio diario registra", {"Desvio instrumental"}, {{"experimento", "EXP01"}, {"anomalia", "sim"}});
    CHECK(investigatio::diary(s.ws, "tcc").front().anomaly);
    cmd(s, "investigatio experimento retira", {"EXP01"}, {{"confirmar", "sim"}});
    CHECK(investigatio::get(s.ws, "tcc", "EXP01").retired);
    cmd(s, "investigatio experimento restaura", {"EXP01"}, {{"confirmar", "sim"}});
    CHECK(!investigatio::get(s.ws, "tcc", "EXP01").retired);
    cmd(s, "investigatio experimento novo", {"Notebook"}, {{"jupyter", "sim"}});
    CHECK(files::is_file(root + "/Investigatio/experimentos/exp02/experimento.ipynb"));
}
TEST(execucao_e_transclusao) {
    Space s;
    seed(s);
    auto root = s.ws.project_path("tcc"), folder = root + "/Investigatio/experimentos/exp01";
    if (process::which("python3").empty()) return;
    files::write_new(folder + "/entrada.csv", "valor\n1\n2\n3\n4\n");
    auto result = cmd(s, "investigatio experimento roda", {"EXP01"}, fixture::run_options());
    EQUAL(result.status, 0);
    auto e = investigatio::get(s.ws, "tcc", "EXP01");
    EQUAL(e.status, std::string("executado"));
    auto metrics = investigatio::metrics(s.ws, "tcc", e);
    CHECK(!metrics.empty());
    EQUAL(metrics.front().mean, std::string("2,5"));  // the screens use the decimal comma (docs/DESIGN.md, 4)
    CHECK(files::read(root + "/" + e.path).find("SHA-256") != std::string::npos);
    files::write_new(root + "/Scriptorium/resultados.org",
                     "#+TITLE: Resultados\n#+TRANSCLUIR: Investigatio/experimentos/exp01/estatisticas.csv\n");
    auto m = scriptorium::compile(s.ws, "tcc", "Scriptorium/resultados.org");
    CHECK(!m.error);
    CHECK(!m.blocks.empty());
    CHECK(m.blocks.front().kind == scriptorium::Kind::Table);
    files::write_atomic(folder + "/experimento.py", "raise RuntimeError('teste')\n");
    result = cmd(s, "investigatio experimento roda", {"EXP01"}, fixture::run_options());
    EQUAL(result.status, 1);
    CHECK(files::is_file(folder + "/estatisticas.csv"));
    EQUAL(investigatio::get(s.ws, "tcc", "EXP01").status, std::string("falhou"));
}
TEST(execucao_assincrona_real) {
    Space s;
    seed(s);
    if (process::which("python3").empty()) return;
    auto root = s.ws.project_path("tcc"), folder = root + "/Investigatio/experimentos/exp01";
    files::write_new(folder + "/entrada.csv", "valor\n1\n2\n3\n4\n");
    std::vector<std::string> argv = {STUDIUM_BINARY, "--root",      s.ws.root(), "-p",   "tcc",
                                     "investigatio", "experimento", "roda",      "EXP01"};
    if (fixture::run_options().count("local")) argv.emplace_back("--local");
    auto out = process::capture(argv);
    CHECK(out.ok());
    // The run goes on in the background: up to 30 s, because a loaded machine (the PDF tests beside it under ctest -j)
    // can hold the isolated Python for more than the usual second; the loop leaves as soon as it is done.
    bool complete = false;
    for (int i = 0; i < 600; ++i) {
        if (investigatio::get(s.ws, "tcc", "EXP01").status == "executado") {
            complete = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    CHECK(complete);
    CHECK(files::is_file(folder + "/estatisticas.csv"));
}
TEST(composicao_biblioteca_exportacao) {
    Space s;
    s.simple();
    auto root = s.ws.project_path("tcc");
    cmd(s, "scriptorium novas", {"Introdução", "Método", "Anexo"});
    cmd(s, "scriptorium compoe", {"Scriptorium/metodo.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium compoe", {"Scriptorium/introducao.org"}, {{"acao", "incluir"}});
    files::write_atomic(root + "/Scriptorium/metodo.org", "#+TITLE: Método\n\nTexto experimental.\n");
    files::write_atomic(root + "/Scriptorium/introducao.org", "#+TITLE: Introdução\n\nContexto.\n");
    auto sections = scriptorium::composition(s.ws, "tcc");
    EQUAL(sections.front().path, std::string("Scriptorium/metodo.org"));
    CHECK(!sections.back().included);
    cmd(s, "scriptorium compoe", {"Scriptorium/introducao.org"}, {{"acao", "subir"}});
    auto m = scriptorium::compile(s.ws, "tcc", "@principal");
    CHECK(!m.error);
    EQUAL(m.blocks.front().content, std::string("Introdução"));
    cmd(s, "scriptorium exportar-manuscrito");
    CHECK(files::is_file(root + "/Scriptorium/Exportacoes/manuscrito.org"));
    if (!process::which("pandoc").empty()) {
        for (auto fmt : {"txt", "tex", "odt", "docx", "html"}) {
            cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", fmt}});
            CHECK(files::is_file(root + "/Scriptorium/Exportacoes/manuscrito." + fmt));
        }
        if (!process::which("pdflatex").empty() && process::capture({"kpsewhich", "pdflatex.fmt"}).ok()) {
            cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "pdf"}});
            CHECK(files::is_file(root + "/Scriptorium/Exportacoes/manuscrito.pdf"));
        }
    }
    files::make_directories(root + "/Scriptorium/figuras");
    files::write_new(root + "/Scriptorium/figuras/rede.svg", "<svg viewBox='0 0 20 20'></svg>");
    auto lib = scriptorium::library(s.ws, "tcc");
    CHECK(!lib.empty());
    cmd(s, "scriptorium inserir", {"Scriptorium/metodo.org", lib.front().id}, {{"linha", "fim"}});
    CHECK(files::read(root + "/Scriptorium/metodo.org").find("[[file:Scriptorium/figuras/rede.svg]]") !=
          std::string::npos);
}
TEST(exportacao_csl_citacao) {
    if (process::which("pandoc").empty()) return;
    auto csl = process::capture({"pandoc", "--print-default-data-file", "default.csl"});
    if (!csl.ok() || csl.out.empty()) return;
    Space s;
    s.simple();
    auto root = s.ws.project_path("tcc");
    files::write_new(s.path + "/fonte.txt", "Fonte sintética.");
    cmd(s, "referencia nova", {"Relógios lógicos"},
        {{"chave", "silva2024"}, {"arquivo", s.path + "/fonte.txt"}, {"author", "Silva, Ana"}, {"date", "2024"}});
    files::write_new(s.path + "/teste.csl", csl.out);
    cmd(s, "referencia estilo instala", {"teste"}, {{"arquivo", s.path + "/teste.csl"}});
    cmd(s, "scriptorium novas", {"Introdução"});
    cmd(s, "scriptorium compoe", {"Scriptorium/introducao.org"}, {{"acao", "incluir"}});
    files::write_atomic(root + "/Scriptorium/introducao.org", "#+TITLE: Introdução\n\nVer @silva2024.\n");
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "txt"}, {"norma", "teste"}});
    auto out = files::read(root + "/Scriptorium/Exportacoes/manuscrito.txt");
    CHECK(out.find("Silva") != out.npos);
    CHECK(out.find("2024") != out.npos);
    CHECK(out.find("@silva2024") == out.npos);
}
int main(int argc, char** argv) { return check::run(argc, argv); }
