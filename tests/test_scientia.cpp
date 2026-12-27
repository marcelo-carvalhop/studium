// Scientia (0.17.0): the Investigatio's runs recorded and checked (INV-001 to INV-012) and the Bibliotheca's
// sources, metadata and catalogue (BIB-001 to BIB-010). No network: what would come from outside comes from
// programs of the test, put in the PATH.
#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "base/files.hpp"
#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/tar.hpp"
#include "base/text.hpp"
#include "check.hpp"
#include "core/bibliotheca.hpp"
#include "core/bibliotheca_interno.hpp"
#include "core/notae.hpp"
#include "core/scriptorium.hpp"
#include "core/investigatio.hpp"
#include "core/isolamento.hpp"
#include "core/resultados.hpp"
#include "fixture.hpp"

using namespace studium;
using fixture::Screen;
using fixture::Space;

namespace {

using Options = std::map<std::string, std::string, std::less<>>;

Result cmd(Space& s, std::string_view name, std::vector<std::string> words = {}, Options opts = {}) {
    Context c{s.ws, "tcc", false};
    for (auto& x : commands())
        if (x.name == name) return x.run(c, Arguments{words, opts});
    throw Error("Comando ausente: " + std::string(name));
}
Options run_options(Options more = {}) {
    Options o = fixture::run_options();
    for (auto& [k, v] : more) o[k] = v;
    return o;
}
std::string root_of(Space& s) { return s.ws.project_path("tcc"); }
std::string exp_folder(Space& s) { return root_of(s) + "/Investigatio/experimentos/exp01"; }
bool python() { return !process::which("python3").empty(); }

// An experiment whose script writes one metric, the product of its parameters, with the run's seed.
void parametrized(Space& s) {
    s.simple();
    cmd(s, "investigatio hipotese nova", {"O produto cresce"});
    cmd(s, "investigatio experimento novo", {"Varredura"}, {{"hipotese", "H01"}, {"seed", "7"}});
    const std::string protocol = root_of(s) + "/Investigatio/experimentos/exp01.org";
    std::string body = files::read(protocol);
    const auto at = body.find("|----------+---------+---------+-------|\n");
    CHECK(at != std::string::npos);
    body.insert(at + 41, "| taxa | 500; 1000 | kbit/s | independente |\n| nos | 2; 3 | nós | controle |\n"
                         "| atraso | | ms | dependente |\n");
    body = "#+EXCLUI: taxa=1000 nos=2\n" + body;
    files::write_atomic(protocol, body);
    files::write_atomic(exp_folder(s) + "/experimento.py", R"PY(import json, os
p = json.loads(os.environ["STUDIUM_PARAMETROS"])
v = float(p["taxa"]) * float(p["nos"]) + int(os.environ["STUDIUM_SEED"])
doc = {"formato": "studium-resultados", "versao_formato": 1,
       "metricas": [{"metrica": "atraso", "unidade": "ms", "n": 1, "media": v, "mediana": v}]}
open("resultados.json", "w").write(json.dumps(doc))
)PY");
}

}  // namespace

// INV-008: the results are checked by their format: types, ranges, the test behind a p-value, n = 0 and n = 1.
TEST(inv_008_resultados_validados) {
    using resultados::parse_csv;
    using resultados::parse_json;
    const auto fails = [](auto parse, std::string_view text, std::string_view part) {
        try {
            parse(text, "arquivo");
        } catch (const Error& e) {
            if (std::string(e.what()).find(part) != std::string::npos) return true;
            std::printf("    mensagem: %s\n", e.what());
            return false;
        }
        return false;
    };
    const auto json = [](std::string_view t, std::string_view f) { return parse_json(t, f); };
    const auto csv = [](std::string_view t, std::string_view f) { return parse_csv(t, f); };
    const std::string head = R"({"formato":"studium-resultados","versao_formato":1,"metricas":[)";
    const auto r = parse_json(head + R"({"metrica":"t","unidade":"ms","n":4,"media":2.5,"desvio_padrao":1.29,)"
                                     R"("metodo":"t de Welch","p_valor":0.03,"distribuicao":[1,2,3,4]}]})");
    EQUAL(r.version, 1);
    EQUAL(r.metrics.size(), size_t{1});
    CHECK(*r.metrics[0].pvalue == 0.03 && r.metrics[0].method == "t de Welch" && *r.metrics[0].n == 4);
    CHECK(fails(json, head + R"({"metrica":"t","metodo":"t","p_valor":1.3}]})",
                "metricas[0].p_valor: 1,3 está fora de 0 a 1"));
    CHECK(fails(json, head + R"({"metrica":"t","p_valor":0.2}]})", "precisa do teste"));
    CHECK(fails(json, head + R"({"metrica":"t","n":0,"media":1}]})", "n = 0"));
    CHECK(fails(json, head + R"({"metrica":"t","n":1,"media":1,"desvio_padrao":0}]})", "n = 1"));
    CHECK(fails(json, head + R"({"metrica":"t","desvio_padrao":-1}]})", "negativo"));
    CHECK(fails(json, head + R"({"metrica":"t","media":"2.5"}]})", "sem aspas"));
    CHECK(fails(json, head + R"({"metrica":"t","n":2.5}]})", "inteiro"));
    CHECK(fails(json, head + R"({"metrica":"t"},{"metrica":"t"}]})", "repete"));
    CHECK(fails(json, R"({"metricas":[{"media":NaN}]})", "NaN"));
    CHECK(fails(json, R"({"formato":"studium-resultados","versao_formato":9,"metricas":[]})", "mais novo"));
    CHECK(fails(csv, "metrica,media\nt,nan\n", "não finito"));
    CHECK(fails(csv, "metrica,media\nt,\"2,5\"\n", "vírgula"));
    CHECK(fails(csv, "metrica,n,media\nt,0,1\n", "linha 2.media"));
    CHECK(fails(csv, "media\n1\n", "coluna metrica"));
    // The older format keeps working: a p-value without a test is kept and never shown.
    const auto old =
        parse_json(R"({"metricas":[{"metrica":"x","media":"2.5","p_valor":0.04,"distribuicao":[1,"a",2]}]})");
    EQUAL(old.version, 0);
    CHECK(old.metrics[0].p_without_method && !old.notes.empty());
    EQUAL(old.metrics[0].distribution.size(), size_t{2});
    const auto older_csv = parse_csv("metrica,media,desvio_padrao,mediana,iqr,p_valor\nx,1.5,,,,\n");
    EQUAL(older_csv.version, 0);
    CHECK(*older_csv.metrics[0].mean == 1.5 && !older_csv.metrics[0].deviation);
}

// INV-008: the statistics Studium computes, against values worked out by hand (and by R, type 7).
TEST(inv_008_estatistica_de_referencia) {
    const auto s = resultados::summarize({1.0, 2.0, 3.0, 4.0, std::nullopt});
    EQUAL(s.n, 4LL);
    EQUAL(s.missing, 1LL);
    CHECK(std::fabs(*s.mean - 2.5) < 1e-15);
    CHECK(std::fabs(*s.deviation - 1.2909944487358056) < 1e-15);
    CHECK(std::fabs(*s.median - 2.5) < 1e-15);
    CHECK(std::fabs(*s.q1 - 1.75) < 1e-15 && std::fabs(*s.q3 - 3.25) < 1e-15 && std::fabs(*s.iqr - 1.5) < 1e-15);
    const auto one = resultados::summarize({5.0});
    CHECK(one.n == 1 && !one.deviation && *one.median == 5.0 && *one.iqr == 0);
    const auto none = resultados::summarize({std::nullopt, std::nullopt});
    CHECK(none.n == 0 && none.missing == 2 && !none.mean);
    // A large offset does not swallow the small differences: compensated sums, two passes.
    std::vector<std::optional<double>> big;
    for (int i = 0; i < 1000; ++i) big.push_back(1e9 + (i % 2 ? 0.1 : -0.1));
    const auto b = resultados::summarize(big);
    CHECK(std::fabs(*b.mean - 1e9) < 1e-6);
    CHECK(std::fabs(*b.deviation - 0.10005003753127735) < 1e-6);
    EQUAL(resultados::shown(2.5), std::string("2,5"));
    EQUAL(resultados::shown(-0.0), std::string("0"));
    EQUAL(resultados::exact(0.1), std::string("0.1"));
}

// INV-004 and INV-009: each run has a manifest; the results of the experiment are those of one run, the active one,
// replaced together with the pointer in the protocol; a failed run keeps them; a changed input makes them stale.
TEST(inv_004_009_manifesto_e_execucao_ativa) {
    if (!python()) return;
    Space s;
    s.simple();
    cmd(s, "investigatio experimento novo", {"Medição"});
    const std::string folder = exp_folder(s);
    files::write_new(folder + "/entrada.csv", "valor\n1\n2\n3\n4\n");
    files::write_new(folder + "/requirements.txt", "numpy>=1.20\n");
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()).status, 0);
    investigatio::Experiment e = investigatio::get(s.ws, "tcc", "EXP01");
    EQUAL(e.active, std::string("run01"));
    const std::string raw = files::read(folder + "/execucoes/run01/manifesto.json");
    const Json j = Json::parse_strict(raw);
    EQUAL(j.str("formato"), std::string("studium-execucao"));
    EQUAL(j.num("versao_formato"), 1LL);
    CHECK(raw.find(s.path + "/casa") == std::string::npos);  // the home folder is never written out
    const auto m = investigatio::manifest(s.ws, "tcc", e, "run01");
    CHECK(m.has_value());
    CHECK(m->state == "executado" && m->published && !m->interpreter_version.empty() && m->seed == "42");
    CHECK(!m->protocol_sha256.empty() && !m->system.empty() && m->analysis == "exploratória");
    bool input = false;
    for (const auto& f : m->inputs)
        input = input || (f.path == "entrada.csv" && f.sha256 == sha256("valor\n1\n2\n3\n4\n") && f.size == 14);
    CHECK(input);
    EQUAL(m->dependencies.size(), size_t{1});
    CHECK(!m->outputs.empty());
    CHECK(!investigatio::currency(s.ws, "tcc", e).stale());
    // An input changed afterwards: the results are still run01's, and they are said to be stale.
    files::write_atomic(folder + "/entrada.csv", "valor\n10\n20\n");
    const auto stale = investigatio::currency(s.ws, "tcc", e);
    CHECK(stale.stale() && stale.changed.front().find("entrada.csv mudou") != std::string::npos);
    // A run that fails publishes nothing and changes nothing of the active results.
    const std::string before = files::read(folder + "/estatisticas.csv");
    files::write_atomic(folder + "/experimento.py", "raise RuntimeError('teste')\n");
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()).status, 1);
    e = investigatio::get(s.ws, "tcc", "EXP01");
    CHECK(e.status == "falhou" && e.active == "run01");
    EQUAL(files::read(folder + "/estatisticas.csv"), before);
    const auto failed = investigatio::manifest(s.ws, "tcc", e, "run02");
    CHECK(failed && failed->state == "falhou" && !failed->published && !failed->error.empty());
    // A script that writes an impossible result fails its run: nothing is published.
    files::write_atomic(folder + "/experimento.py",
                        "import json\nopen('resultados.json','w').write(json.dumps({'formato':'studium-resultados',"
                        "'versao_formato':1,'metricas':[{'metrica':'x','metodo':'t','p_valor':2}]}))\n");
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()).status, 1);
    CHECK(files::read(folder + "/execucoes/run03/execucao.log").find("p_valor") != std::string::npos);
    EQUAL(investigatio::get(s.ws, "tcc", "EXP01").active, std::string("run01"));
    // A good run takes over; the earlier one can be made active again, with its own outputs, verified.
    files::write_atomic(folder + "/experimento.py", files::read(folder + "/execucoes/run01/experimento.py"));
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()).status, 0);
    e = investigatio::get(s.ws, "tcc", "EXP01");
    EQUAL(e.active, std::string("run04"));
    CHECK(files::read(folder + "/estatisticas.csv") != before);
    CHECK(cmd(s, "investigatio execucao ativa", {"EXP01", "run01"}).message.find("--confirmar") != std::string::npos);
    cmd(s, "investigatio execucao ativa", {"EXP01", "run01"}, {{"confirmar", "sim"}});
    EQUAL(investigatio::get(s.ws, "tcc", "EXP01").active, std::string("run01"));
    EQUAL(files::read(folder + "/estatisticas.csv"), before);
    THROWS(cmd(s, "investigatio execucao ativa", {"EXP01", "run02"}, {{"confirmar", "sim"}}));  // it failed
    // A run's folder changed by hand cannot be activated, nor packed.
    ::chmod((folder + "/execucoes/run04/estatisticas.csv").c_str(), 0644);
    files::write_atomic(folder + "/execucoes/run04/estatisticas.csv", "metrica,media\nx,9\n");
    THROWS(cmd(s, "investigatio execucao ativa", {"EXP01", "run04"}, {{"confirmar", "sim"}}));
    const Result list = cmd(s, "investigatio execucao lista", {"EXP01"});
    EQUAL(list.rows.size(), size_t{4});
    CHECK(list.rows[0][1].find("ativa") != std::string::npos);
}

// INV-003, INV-006 and INV-007: parameters declared in the protocol, given to each run explicitly and checked; a
// batch over their combinations, minus the excluded ones; runs compared side by side.
TEST(inv_003_006_007_parametros_lote_e_comparacao) {
    if (!python()) return;
    Space s;
    parametrized(s);
    const std::string folder = exp_folder(s);
    const std::string protocol = files::read(root_of(s) + "/Investigatio/experimentos/exp01.org");
    // Before anything is reserved: a value outside the list, a name not declared, a choice left open, an exclusion.
    THROWS(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options({{"parametros", "taxa=700;nos=2"}})));
    THROWS(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options({{"parametros", "taxa=500;nos=2;x=1"}})));
    THROWS(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options({{"parametros", "nos=2"}})));
    THROWS(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options({{"parametros", "taxa=1000;nos=2"}})));
    CHECK(!files::exists(folder + "/execucoes/run01"));
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options({{"parametros", "taxa=500;nos=3"}})).status,
          0);
    auto e = investigatio::get(s.ws, "tcc", "EXP01");
    auto m = investigatio::manifest(s.ws, "tcc", e, "run01");
    CHECK(m && m->parameters.size() == 2 &&
          m->parameters[0] == std::make_pair(std::string("taxa"), std::string("500")));
    EQUAL(Json::parse_strict(files::read(folder + "/execucoes/run01/parametros.json")).str("nos"), std::string("3"));
    // The batch: 2 × 2 combinations, one excluded, times two seeds.
    const Result preview = cmd(s, "investigatio lote prever", {"EXP01"}, {{"sementes", "1,2"}});
    EQUAL(preview.rows.size(), size_t{6});
    CHECK(preview.message.find("1 combinação excluída") != std::string::npos);
    // The preview says what each run copies and the space it may take, by the inputs and the last run's outputs.
    CHECK(preview.message.find("Entradas: experimento.py") != std::string::npos);
    CHECK(preview.message.find("Espaço estimado: ") != std::string::npos &&
          preview.message.find("pelas saídas de run01") != std::string::npos);
    // A big batch starts only when confirmed, and nothing is reserved before.
    const Options big = {{"grade", "nos=3"}, {"repeticoes", "30"}};
    CHECK(cmd(s, "investigatio lote prever", {"EXP01"}, big).message.find("e --confirmar.") != std::string::npos);
    THROWS(cmd(s, "investigatio lote inicia", {"EXP01"}, run_options(big)));
    CHECK(!files::exists(folder + "/lotes"));
    EQUAL(cmd(s, "investigatio lote prever", {"EXP01"}, {{"grade", "taxa=500"}, {"repeticoes", "3"}}).rows.size(),
          size_t{6});
    THROWS(cmd(s, "investigatio lote prever", {"EXP01"}, {{"grade", "taxa=600"}}));
    const Result done = cmd(s, "investigatio lote inicia", {"EXP01"}, run_options({{"grade", "nos=3"}}));
    EQUAL(done.status, 0);
    const Result state = cmd(s, "investigatio lote situacao", {"EXP01", "lote01"});
    EQUAL(state.rows.size(), size_t{2});
    for (const auto& row : state.rows) EQUAL(row[3], std::string("executado"));
    CHECK(state.message.find("concluído") != std::string::npos);
    THROWS(cmd(s, "investigatio lote retoma", {"EXP01", "lote01"}));
    // The batch did not replace the experiment's results: they stay those of run01.
    EQUAL(investigatio::get(s.ws, "tcc", "EXP01").active, std::string("run01"));
    m = investigatio::manifest(s.ws, "tcc", e, "run03");
    CHECK(m && m->batch == "lote01" && !m->published && m->seed == "7");
    // Side by side, with the metric and its unit.
    const Result cmp = cmd(s, "investigatio execucao compara", {"EXP01", "run02", "run03"});
    bool params = false, metric = false;
    for (const auto& row : cmp.rows) {
        params = params || (row[0] == "Parâmetros" && row[3] == "difere");
        metric = metric || (row[0] == "atraso, média" && row[1] == "1507 ms" && row[2] == "3007 ms");
    }
    CHECK(params && metric);
    cmd(s, "investigatio execucao compara", {"EXP01", "run02", "run03"}, {{"formato", "csv"}});
    CHECK(files::read(root_of(s) + "/Investigatio/Exportacoes/exp01-run02-run03.csv").find("atraso, média") !=
          std::string::npos);
    // Fixtures for the statistics side by side: what is missing is said, never filled in; units and tests that
    // differ are not compared; a different n is said.
    const auto results = [&](const std::string& run, const std::string& metrics) {
        const std::string file = folder + "/execucoes/" + run + "/resultados.json";
        ::chmod(file.c_str(), 0644);
        files::write_atomic(file,
                            R"({"formato": "studium-resultados", "versao_formato": 1, "metricas": [)" + metrics + "]}");
    };
    results("run02", R"({"metrica": "atraso", "unidade": "ms", "n": 8, "media": 10.5, "mediana": 10, "iqr": 2,)"
                     R"( "metodo": "teste t de Welch", "p_valor": 0.01, "distribuicao": [9, 10, 11, 12]},)"
                     R"({"metrica": "perda", "unidade": "%", "n": 8, "media": 1.5, "metodo": "teste t de Welch",)"
                     R"( "p_valor": 0.04}, {"metrica": "vazao", "unidade": "Mbit/s", "media": 100})");
    results("run03", R"({"metrica": "atraso", "unidade": "ms", "n": 6, "media": 12.25, "mediana": 12,)"
                     R"( "distribuicao": [11, 12, 13]},)"
                     R"({"metrica": "perda", "unidade": "%", "n": 8, "media": 1.5, "metodo": "teste de Mann-Whitney",)"
                     R"( "p_valor": 0.2}, {"metrica": "vazao", "unidade": "kbit/s", "media": 100000})");
    std::map<std::string, std::vector<std::string>> side;
    for (const auto& row : cmd(s, "investigatio execucao compara", {"EXP01", "run02", "run03"}).rows)
        side[row[0]] = row;
    const auto said = [&](const std::string& item, const std::vector<std::string>& expected) {
        const bool ok =
            side.count(item) && std::vector<std::string>(side[item].begin() + 1, side[item].end()) == expected;
        if (!ok)
            std::fprintf(stderr, "    %s: %s\n", item.c_str(),
                         side.count(item) ? text::join(side[item], " | ").c_str() : "—");
        return ok;
    };
    CHECK(said("atraso, n", {"8", "6", "difere"}));
    CHECK(said("atraso, média", {"10,5 ms", "12,25 ms", "difere, com n diferente"}));
    CHECK(said("atraso, IQR", {"2 ms", "indefinido", "incompleto"}));
    CHECK(said("atraso, p", {"0,01 (teste t de Welch)", "indefinido", "incompleto"}));
    CHECK(said("atraso, distribuição",
               {"4 valores, de 9 ms a 12 ms", "3 valores, de 11 ms a 13 ms", "difere, com n diferente"}));
    CHECK(said("perda, média", {"1,5 %", "1,5 %", "igual"}));
    CHECK(said("perda, p",
               {"0,04 (teste t de Welch)", "0,2 (teste de Mann-Whitney)", "não comparável: testes diferentes"}));
    CHECK(said("vazao, média", {"100 Mbit/s", "100000 kbit/s", "não comparável: unidades diferentes"}));
    CHECK(!side.count("perda, IQR"));  // no run has it: no row
    // Results that cannot be read are said, not shown as absent.
    results("run01", R"({"metrica": "atraso", "p_valor": 1.3, "metodo": "teste t"})");
    const Result unread = cmd(s, "investigatio execucao compara", {"EXP01", "run01", "run02"});
    CHECK(unread.message.find("Resultados ilegíveis: resultados.json, metricas[0].p_valor") != std::string::npos);
    (void)protocol;
}

// INV-001 and INV-002: protocols by kind of investigation, with the sections that kind needs; the analysis plan
// frozen before the results, amendments with their reason and moment, the frozen files checked.
TEST(inv_001_002_protocolo_e_preregistro) {
    Space s;
    s.simple();
    cmd(s, "investigatio experimento novo", {"Entrevistas"}, {{"tipo", "qualitativo"}});
    const std::string folder = exp_folder(s), path = root_of(s) + "/Investigatio/experimentos/exp01.org";
    CHECK(!files::exists(folder + "/experimento.py"));
    const auto e = investigatio::get(s.ws, "tcc", "EXP01");
    CHECK(e.kind == "qualitativo" && e.entry == "nenhuma");
    THROWS(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()));
    THROWS(cmd(s, "investigatio experimento novo", {"X"}, {{"tipo", "astrologia"}}));
    Result check = cmd(s, "investigatio protocolo confere", {"EXP01"});
    EQUAL(check.status, 1);
    bool no_variables = true;
    for (const auto& row : check.rows) no_variables = no_variables && row[0] != "Variáveis e parâmetros";
    CHECK(no_variables);  // a qualitative study is not asked for a table of variables
    // Freezing needs the analysis plan and the criteria.
    THROWS(cmd(s, "investigatio protocolo congela", {"EXP01"}));
    std::string body = files::read(path);
    for (const auto& [title, text] : std::vector<std::pair<std::string, std::string>>{
             {"* Plano de análise\n", "Codificação temática em duas rodadas.\n"},
             {"* Pergunta\n", "Como as equipes decidem?\n"}}) {
        const auto at = body.find(title);
        CHECK(at != std::string::npos);
        body.insert(body.find('\n', at + title.size()) + 1, text);
    }
    files::write_atomic(path, body);
    cmd(s, "investigatio protocolo congela", {"EXP01"});  // a qualitative study has no decision criteria to write
    EQUAL(investigatio::get(s.ws, "tcc", "EXP01").preregistration, std::string("p01"));
    cmd(s, "investigatio experimento novo", {"Bancada"});
    // An experiment at the bench does: without them, nothing is frozen.
    std::string half = files::read(root_of(s) + "/Investigatio/experimentos/exp02.org");
    half.insert(half.find('\n', half.find("* Plano de análise\n") + 19) + 1, "Só o plano.\n");
    files::write_atomic(root_of(s) + "/Investigatio/experimentos/exp02.org", half);
    THROWS(cmd(s, "investigatio protocolo congela", {"EXP02"}));
    files::write_atomic(
        root_of(s) + "/Investigatio/experimentos/exp02.org",
        files::read(root_of(s) + "/Investigatio/experimentos/exp02.org")
            .replace(files::read(root_of(s) + "/Investigatio/experimentos/exp02.org").find("Só o plano.\n"), 12, ""));
    std::string bench = files::read(root_of(s) + "/Investigatio/experimentos/exp02.org");
    for (const char* title : {"* Plano de análise\n", "* Critérios de decisão\n"}) {
        const auto at = bench.find(title);
        bench.insert(bench.find('\n', at + std::strlen(title)) + 1, "Escrito antes dos resultados.\n");
    }
    files::write_atomic(root_of(s) + "/Investigatio/experimentos/exp02.org", bench);
    cmd(s, "investigatio protocolo congela", {"EXP02"});
    const auto b = investigatio::get(s.ws, "tcc", "EXP02");
    EQUAL(b.preregistration, std::string("p01"));
    const std::string frozen = root_of(s) + "/Investigatio/experimentos/exp02/preregistros/p01.org";
    struct stat st {};
    CHECK(::stat(frozen.c_str(), &st) == 0 && (st.st_mode & 0222) == 0);
    THROWS(cmd(s, "investigatio protocolo congela", {"EXP02"}));                // nothing changed since p01
    THROWS(cmd(s, "investigatio protocolo emenda", {"EXP02", "Outro teste"}));  // when it was decided is required
    cmd(s, "investigatio protocolo emenda", {"EXP02", "O", "teste", "mudou"}, {{"momento", "depois"}});
    Result history = cmd(s, "investigatio protocolo historico", {"EXP02"});
    EQUAL(history.rows.size(), size_t{2});
    EQUAL(history.rows[1][4], std::string("O teste mudou"));
    EQUAL(history.status, 0);
    ::chmod(frozen.c_str(), 0644);
    files::write_atomic(frozen, "alterado\n");
    history = cmd(s, "investigatio protocolo historico", {"EXP02"});
    EQUAL(history.status, 1);
    CHECK(history.rows[0][5].find("mudou") != std::string::npos);
}

// INV-010: what the diary records is said by its kind; a hypothesis can be "não corroborada".
TEST(inv_010_resultados_negativos_e_limitacoes) {
    Space s;
    s.simple();
    cmd(s, "investigatio hipotese nova", {"Efeito existe"});
    cmd(s, "investigatio experimento novo", {"Teste"}, {{"hipotese", "H01"}});
    cmd(s, "investigatio diario registra", {"Sem diferença entre os grupos"},
        {{"experimento", "EXP01"}, {"tipo", "negativo"}});
    cmd(s, "investigatio diario registra", {"Amostra pequena"}, {{"experimento", "EXP01"}, {"tipo", "limitacao"}});
    cmd(s, "investigatio diario registra", {"Sensor desligou"}, {{"experimento", "EXP01"}, {"tipo", "falha"}});
    cmd(s, "investigatio diario registra", {"Desvio"}, {{"anomalia", "sim"}});
    THROWS(cmd(s, "investigatio diario registra", {"x"}, {{"tipo", "palpite"}}));
    const auto d = investigatio::diary(s.ws, "tcc");
    EQUAL(d.size(), size_t{4});
    EQUAL(d[0].kind, std::string("resultado-negativo"));
    EQUAL(d[1].kind, std::string("limitação"));
    EQUAL(d[2].kind, std::string("falha-de-procedimento"));
    CHECK(d[3].anomaly);
    cmd(s, "investigatio hipotese estado", {"H01", "não corroborada"});
    EQUAL(investigatio::hypotheses(s.ws, "tcc").front().status, std::string("não corroborada"));
    Screen screen(s.ws, 100, 30, "tcc/diario-cientifico");
    CHECK(screen.shows("resultado negativo") && screen.shows("limitação") && screen.shows("falha de procedimento"));
}

// INV-011: the package of a run has what repeats it and the sums of every file; data stays out when asked or
// when the protocol restricts it; the log of the run never goes.
TEST(inv_011_pacote_reproduzivel) {
    if (!python()) return;
    Space s;
    s.simple();
    cmd(s, "investigatio experimento novo", {"Medição"});
    const std::string folder = exp_folder(s);
    files::write_new(folder + "/entrada.csv", "valor\n1\n2\n3\n");
    files::write_new(folder + "/sigiloso.csv", "nome\nAna\n");
    const std::string path = root_of(s) + "/Investigatio/experimentos/exp01.org";
    files::write_atomic(path, "#+DADOS_RESTRITOS: sigiloso.csv\n" + files::read(path));
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()).status, 0);
    const Result preview = cmd(s, "investigatio pacote", {"EXP01"});
    bool restricted = false;
    for (const auto& row : preview.rows)
        restricted = restricted || row[0].find("sigiloso.csv: restrito") != std::string::npos;
    CHECK(restricted);
    CHECK(!files::exists(root_of(s) + "/Investigatio/Pacotes"));
    cmd(s, "investigatio pacote", {"EXP01"}, {{"confirmar", "sim"}});
    const auto entries = [](const std::string& file) {
        std::map<std::string, std::string> inside;
        std::string current;
        tar::Reader reader({[](const std::string&) {},
                            [&](const std::string& p, std::uint64_t, long long) {
                                current = p;
                                inside[p];
                            },
                            [&](std::string_view piece) { inside[current] += piece; }, [] {}});
        reader.feed(files::read(file, 64u << 20));
        reader.finish();
        return inside;
    };
    std::map<std::string, std::string> inside = entries(root_of(s) + "/Investigatio/Pacotes/exp01-run01.tar");
    for (const char* name : {"protocolo.org", "execucao/manifesto.json", "entradas/entrada.csv",
                             "entradas/experimento.py", "saidas/estatisticas.csv", "LEIA-ME.txt", "SHA256SUMS"})
        CHECK(inside.count(std::string("exp01-run01/") + name));
    CHECK(!inside.count("exp01-run01/entradas/sigiloso.csv"));
    CHECK(!inside.count("exp01-run01/execucao/execucao.log"));
    for (const std::string& line : text::lines(inside["exp01-run01/SHA256SUMS"])) {
        const std::string name = line.substr(66);
        EQUAL(sha256(inside["exp01-run01/" + name]), line.substr(0, 64));
    }
    CHECK(inside["exp01-run01/LEIA-ME.txt"].find("STUDIUM_SEED=42") != std::string::npos);
    cmd(s, "investigatio pacote", {"EXP01"}, {{"sem-dados", "sim"}, {"confirmar", "sim"}});
    const auto light = entries(root_of(s) + "/Investigatio/Pacotes/exp01-run01-sem-dados.tar");
    CHECK(!light.count("exp01-run01/entradas/entrada.csv") && light.count("exp01-run01/entradas/experimento.py"));
    CHECK(light.at("exp01-run01/LEIA-ME.txt").find("deixado de fora com --sem-dados") != std::string::npos);
    THROWS(cmd(s, "investigatio pacote", {"EXP01"}, {{"confirmar", "sim"}}));  // it is never written over
}

// INV-012: hypotheses linked to their evidence; texts that take results live or pinned to a run.
TEST(inv_012_vinculos_entre_modulos) {
    if (!python()) return;
    Space s;
    s.simple();
    files::write_new(s.path + "/fonte.txt", "Fonte sintética para testes, não uma publicação real.\n");
    cmd(s, "referencia nova", {"Estudo de CAN"},
        {{"chave", "can2027"}, {"arquivo", s.path + "/fonte.txt"}, {"author", "Duarte, Marina"}, {"date", "2027"}});
    cmd(s, "investigatio hipotese nova", {"Desvio limitado"});
    const std::string key = "can2027";
    cmd(s, "investigatio hipotese evidencia", {"H01", "@" + key});
    THROWS(cmd(s, "investigatio hipotese evidencia", {"H01", "@inexistente2099"}));
    THROWS(cmd(s, "investigatio hipotese evidencia", {"H01", "@" + key}));  // already there
    cmd(s, "investigatio experimento novo", {"Medição"}, {{"hipotese", "H01"}});
    const std::string folder = exp_folder(s);
    files::write_new(folder + "/entrada.csv", "valor\n1\n2\n");
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()).status, 0);
    EQUAL(cmd(s, "investigatio experimento roda", {"EXP01"}, run_options()).status, 0);
    files::write_new(
        root_of(s) + "/Scriptorium/resultados.org",
        "#+TITLE: Resultados\n#+TRANSCLUIR: Investigatio/experimentos/exp01/execucoes/run01/estatisticas.csv\n"
        "#+TRANSCLUIR: Investigatio/experimentos/exp01/estatisticas.csv\n");
    const Result r = cmd(s, "investigatio vinculos confere");
    EQUAL(r.status, 0);
    bool pinned = false, live = false, evidence = false;
    for (const auto& row : r.rows) {
        pinned = pinned || row[2] == "fixado em run01; a ativa é run02";
        live = live || row[2] == "vivo, de run02";
        evidence = evidence || (row[0] == "H01" && row[1] == "@" + key && row[2] == "viva");
    }
    CHECK(pinned && live && evidence);
    cmd(s, "investigatio hipotese evidencia", {"H01", "@" + key}, {{"remove", "sim"}});
}

// INV-005: the environment is checked without installing anything: a declared package that is missing is said.
TEST(inv_005_ambiente_conferido) {
    if (!python()) return;
    Space s;
    s.simple();
    cmd(s, "investigatio experimento novo", {"Medição"});
    files::write_new(exp_folder(s) + "/requirements.txt", "pacote-que-nao-existe-zz==1.0\n# comentário\n");
    const Result r = cmd(s, "investigatio ambiente confere", {"EXP01"});
    EQUAL(r.status, 1);
    bool missing = false, version = false;
    for (const auto& row : r.rows) {
        missing = missing || (row[0] == "Pacote pacote-que-nao-existe-zz" && row[1] == "falta");
        version = version || (row[0] == "Versão" && text::starts_with(row[1], "Python 3"));
    }
    CHECK(missing && version);
}

// --- Bibliotheca ---

namespace {

Options source_options(Space& s, const std::string& key, const std::string& file) {
    return {{"chave", key}, {"arquivo", file}, {"author", "Duarte, Marina"}, {"date", "2027"}, {"tags", "can"}};
}
std::string fonte(Space& s, const std::string& name, const std::string& body) {
    const std::string f = s.path + "/" + name;
    files::write_new(f, body);
    return f;
}
// A curl of the test: answers by the address, writes down each call, never reaches the network.
struct FakeCurl {
    std::string bin, log, old_path;
    FakeCurl(Space& s, const std::string& script) {
        bin = s.path + "/bin";
        log = s.path + "/curl.log";
        files::make_directories(bin);
        files::write_new(bin + "/curl", "#!/bin/sh\necho \"$*\" >> '" + log + "'\n" + script);
        ::chmod((bin + "/curl").c_str(), 0755);
        old_path = ::getenv("PATH");
        ::setenv("PATH", (bin + ":" + old_path).c_str(), 1);
    }
    ~FakeCurl() { ::setenv("PATH", old_path.c_str(), 1); }
    // Each call writes its arguments, which hold a line break of their own: counted by the status it asks for.
    size_t calls() const {
        const std::string all = files::read(log);
        size_t n = 0;
        for (size_t at = all.find("%{http_code}"); at != std::string::npos; at = all.find("%{http_code}", at + 1)) ++n;
        return n;
    }
};

}  // namespace

// BIB-006: every version of a source is checked against its SHA-256; nothing updates it; a changed or missing one is
// said at the audit and when it opens; an anchor to a version that changed is broken; a backup brings it back.
TEST(bib_006_fontes_conferidas) {
    Space s;
    s.simple();
    const std::string first = fonte(s, "a.txt", "Primeira versão da fonte.\n");
    cmd(s, "referencia nova", {"Estudo"}, source_options(s, "est2027", first));
    EQUAL(cmd(s, "referencia fontes confere", {"est2027"}).status, 0);
    const std::string folder = root_of(s) + "/Bibliotheca/Referencias/est2027/Fontes";
    const bib::Record before = bib::get(s.ws, "tcc", "est2027");
    // A note anchored to the first version, by its paragraph.
    cmd(s, "notae nova", {"Leitura"}, {{"referencia", "est2027"}, {"tipo", "fichamento"}});
    const std::string note = notae::list(s.ws, "tcc").front().id;
    cmd(s, "notae ancora", {note}, {{"paragrafo", "1"}});
    // The file changes on disk: the record keeps its SHA-256, the check and the audit say it, the anchor breaks.
    ::chmod((folder + "/0001.txt").c_str(), 0644);
    files::write_atomic(folder + "/0001.txt", "Outro texto.\n");
    Result check = cmd(s, "referencia fontes confere", {"est2027"});
    EQUAL(check.status, 1);
    CHECK(check.rows[0][3] == "alterada");
    EQUAL(bib::get(s.ws, "tcc", "est2027").get("sha256"), before.get("sha256"));
    bool audit_source = false, audit_anchor = false;
    for (const auto& i : bib::audit(s.ws, "tcc", notae::broken_anchors(s.ws, "tcc")).issues) {
        audit_source = audit_source || (i.category == "Fonte" && i.detail.find("alterada") != std::string::npos);
        audit_anchor = audit_anchor || (i.category == "Âncora" && i.detail.find(note) != std::string::npos);
    }
    CHECK(audit_source && audit_anchor);
    CHECK(cmd(s, "referencia fonte", {"est2027"}).message.find("alterada") != std::string::npos);
    {  // On the screen, the warning stays on the line after the source opens, with the access recorded.
        Screen screen(s.ws, 100, 30, "tcc/referencia/est2027");
        screen.press({"s"});
        CHECK(screen.shows("Fonte alterada desde a incorporação: referencia fontes confere est2027."));
        CHECK(files::read(root_of(s) + "/Bibliotheca/Referencias/est2027/historico.org").find("consulta local") !=
              std::string::npos);
    }
    // A backup made while the source was right brings it back, checked; what was in its place stays beside it.
    files::write_atomic(folder + "/0001.txt", "Primeira versão da fonte.\n");
    CHECK(notae::broken_anchors(s.ws, "tcc").empty());
    const fixture::Temporary disk;
    cmd(s, "backup cria", {disk.path});
    std::string backup;
    for (const auto& e : files::list(disk.path))
        if (text::starts_with(e.name, "studium-backup-") && !text::ends_with(e.name, ".sha256"))
            backup = disk.path + "/" + e.name;
    CHECK(!backup.empty());
    files::write_atomic(folder + "/0001.txt", "Estragado.\n");
    THROWS(cmd(s, "referencia recupera", {"est2027"}));  // which backup is not said
    cmd(s, "referencia recupera", {"est2027"}, {{"copia", backup}});
    EQUAL(files::read(folder + "/0001.txt"), std::string("Primeira versão da fonte.\n"));
    CHECK(files::is_file(folder + "/0001.txt.alterada-2027-03-22"));
    EQUAL(cmd(s, "referencia fontes confere", {"est2027"}).status, 0);
    // A new version comes in explicitly; the earlier one is still checked.
    cmd(s, "referencia atualiza", {"est2027"}, {{"arquivo", fonte(s, "b.txt", "Segunda versão.\n")}});
    files::remove_file(folder + "/0001.txt");
    check = cmd(s, "referencia fontes confere", {"est2027"});
    EQUAL(check.status, 1);
    bool old_missing = false, new_fine = false;
    for (const auto& row : check.rows) {
        old_missing = old_missing || (row[1] == "0001.txt" && row[3] == "ausente");
        new_fine = new_fine || (row[1] == "0002.txt *" && row[3] == "íntegra");
    }
    CHECK(old_missing && new_fine);
    CHECK(files::read(root_of(s) + "/Bibliotheca/Referencias/est2027/historico.org").find("recuperada") !=
          std::string::npos);
}

// BIB-010: a lookup is kept, reused while valid, used offline with its age, renewed only when asked; failures are
// told apart; nothing reaches the network by itself.
TEST(bib_010_cache_e_erros) {
    Space s;
    s.simple();
    FakeCurl curl(s, R"SH(case "$*" in
 *works/10.1234/cache*) printf '%s\n200' '{"message":{"DOI":"10.1234/cache","title":["Título do serviço"],"type":"journal-article","author":[{"family":"Silva","given":"Ana"}],"issued":{"date-parts":[[2021]]}}}';;
 *works/10.1234/limite*) printf '%s\n429' '{"erro":"muitas"}';;
 *doi.org/10.1234/limite*) printf '%s\n429' '{}';;
 *works/10.1234/demora*|*doi.org/10.1234/demora*) exit 28;;
 *works/10.1234/quebrado*|*doi.org/10.1234/quebrado*) printf '<html>\n200';;
 *works/10.1234/semrede*|*doi.org/10.1234/semrede*) exit 6;;
 *) printf '%s\n404' '{"status":"not found"}';;
esac
)SH");
    Result r = cmd(s, "referencia consulta-doi", {"10.1234/cache"});
    CHECK(r.message.find("Título do serviço") != std::string::npos);
    EQUAL(curl.calls(), size_t{1});
    r = cmd(s, "referencia consulta-doi", {"10.1234/cache"});
    EQUAL(curl.calls(), size_t{1});  // kept, and still valid
    CHECK(r.message.find("guardada") != std::string::npos);
    cmd(s, "referencia consulta-doi", {"10.1234/cache"}, {{"atualiza", "sim"}});
    EQUAL(curl.calls(), size_t{2});  // asked for again
    // Past its days: offline it is used with its age; with the network it is asked again.
    ::setenv("STUDIUM_AGORA", "2027-08-01T10:00", 1);
    r = cmd(s, "referencia consulta-doi", {"10.1234/cache"}, {{"sem-rede", "sim"}});
    EQUAL(curl.calls(), size_t{2});
    CHECK(r.message.find("além da validade") != std::string::npos &&
          r.message.find("há 132 dias") != std::string::npos);
    cmd(s, "referencia consulta-doi", {"10.1234/cache"});
    EQUAL(curl.calls(), size_t{3});
    ::setenv("STUDIUM_AGORA", "2027-03-22T13:42", 1);
    THROWS(cmd(s, "referencia consulta-doi", {"10.1234/nunca"}, {{"sem-rede", "sim"}}));
    const auto reason = [&](const std::string& doi) {
        try {
            cmd(s, "referencia consulta-doi", {doi});
        } catch (const Error& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(reason("10.1234/naoexiste").find("HTTP 404") != std::string::npos);
    CHECK(reason("10.1234/limite").find("HTTP 429") != std::string::npos);
    CHECK(reason("10.1234/demora").find("não respondeu") != std::string::npos);
    CHECK(reason("10.1234/quebrado").find("não é JSON válido") != std::string::npos);
    CHECK(reason("10.1234/semrede").find("sem rede") != std::string::npos);
    // A record made from it, then the screens: none of them asks anything.
    cmd(s, "referencia importa-doi", {"10.1234/cache"}, {{"chave", "silva2021"}});
    const size_t before = curl.calls();
    for (const char* address : {"tcc/bibliotheca", "tcc/referencia/silva2021", "tcc", "=000"})
        Screen screen(s.ws, 100, 30, address);
    EQUAL(curl.calls(), before);
    EQUAL(cmd(s, "referencia cache situacao").rows.size(), size_t{1});
    CHECK(cmd(s, "referencia cache limpa").message.find("--confirmar") != std::string::npos);
    cmd(s, "referencia cache limpa", {}, {{"confirmar", "sim"}});
    CHECK(!files::exists(files::cache_root() + "/bibliografia"));
    EQUAL(bib::get(s.ws, "tcc", "silva2021").get("title"), std::string("Título do serviço"));  // the catalogue stays
}

// BIB-003: what the person wrote stays; what a lookup says otherwise is kept beside it until the person decides.
TEST(bib_003_proveniencia_e_divergencias) {
    Space s;
    s.simple();
    FakeCurl curl(s, R"SH(case "$*" in
 *works/10.1234/cache*) printf '%s\n200' '{"message":{"DOI":"10.1234/cache","title":["Título do serviço"],"type":"journal-article","container-title":["Revista"],"issued":{"date-parts":[[2021]]}}}';;
 *) printf '%s\n404' '{}';;
esac
)SH");
    Options o = source_options(s, "est2027", fonte(s, "a.txt", "Fonte.\n"));
    o["doi"] = "10.1234/cache";
    cmd(s, "referencia nova", {"Título escrito à mão"}, o);
    const Result done = cmd(s, "referencia completa", {"est2027"});
    CHECK(done.message.find("diferem") != std::string::npos || done.message.find("difere") != std::string::npos);
    bib::Record r = bib::get(s.ws, "tcc", "est2027");
    EQUAL(r.get("title"), std::string("Título escrito à mão"));
    EQUAL(r.get("journal"), std::string("Revista"));  // the empty field was filled
    std::map<std::string, std::string> state;
    for (const auto& row : cmd(s, "referencia proveniencia", {"est2027"}).rows) state[row[0]] = row[3];
    CHECK(text::starts_with(state["Título"], "divergente: Título do serviço"));
    EQUAL(state["Periódico"], std::string("extraído, a conferir"));
    {  // The record screen says the same, with the dates as the screen writes them.
        Screen screen(s.ws, 120, 36, "tcc/referencia/est2027");
        screen.press({"pagedown"});
        CHECK(screen.shows("ORIGEM DOS METADADOS"));
        CHECK(screen.shows("divergente: Crossref diz “Título do serviço”, em 22/03/2027"));
        CHECK(screen.shows("extraído, a conferir: Crossref (doi:10.1234/cache), em 22/03/2027"));
    }
    cmd(s, "referencia confirma", {"est2027", "periódico"});
    THROWS(cmd(s, "referencia aceita", {"est2027", "periódico"}));  // nothing divergent there
    cmd(s, "referencia aceita", {"est2027", "título"});
    r = bib::get(s.ws, "tcc", "est2027");
    EQUAL(r.get("title"), std::string("Título do serviço"));
    CHECK(!r.data.find("divergencias") || !r.data.find("divergencias")->find("title"));
    CHECK(r.data.find("provenance")->find("title")->str("identificador") == "doi:10.1234/cache");
    // The person changes it again: it is the person's now, and the bibliography says what was chosen.
    cmd(s, "referencia altera", {"est2027"}, {{"title", "Título final"}});
    EQUAL(bib::get(s.ws, "tcc", "est2027").data.find("provenance")->find("title")->str("source"),
          std::string("manual"));
    CHECK(files::read(root_of(s) + "/Bibliotheca/referencias.bib").find("Título final") != std::string::npos);
    CHECK(files::read(root_of(s) + "/Bibliotheca/Referencias/est2027/historico.org").find("valor da consulta aceito") !=
          std::string::npos);
}

// BIB-002: two records of one work are merged by the person, field by field; the old key is still cited; the fusion
// is undone with what each one had.
TEST(bib_002_fusao_e_reversao) {
    Space s;
    s.simple();
    Options a = source_options(s, "lamport1978", fonte(s, "a.txt", "Uma.\n"));
    a["doi"] = "10.1145/359545.359563";
    cmd(s, "referencia nova", {"Time, clocks and the ordering"}, a);
    Options b = source_options(s, "lamport78", fonte(s, "b.txt", "Outra.\n"));
    b["doi"] = "10.1145/359545.359563";
    b["journal"] = "Communications of the ACM";
    b["duplicata"] = "sim";
    cmd(s, "referencia nova", {"Time, Clocks, and the Ordering of Events"}, b);
    const Result pairs = cmd(s, "referencia duplicatas");
    EQUAL(pairs.rows.size(), size_t{1});
    EQUAL(pairs.rows[0][2], std::string("doi"));
    const Result preview = cmd(s, "referencia funde", {"lamport1978", "lamport78"}, {{"campos", "título"}});
    CHECK(preview.message.find("--confirmar") != std::string::npos);
    EQUAL(bib::get(s.ws, "tcc", "lamport1978").get("journal"), std::string(""));
    cmd(s, "referencia funde", {"lamport1978", "lamport78"}, {{"campos", "título"}, {"confirmar", "sim"}});
    const bib::Record main = bib::get(s.ws, "tcc", "lamport1978");
    EQUAL(main.get("journal"), std::string("Communications of the ACM"));
    EQUAL(main.get("title"), std::string("Time, Clocks, and the Ordering of Events"));
    EQUAL(bib::get(s.ws, "tcc", "lamport78").data.str("fundida_em"), std::string("lamport1978"));
    const std::string bibfile = files::read(root_of(s) + "/Bibliotheca/referencias.bib");
    CHECK(bibfile.find("@article{lamport78,") != std::string::npos || bibfile.find("{lamport78,") != std::string::npos);
    CHECK(bibfile.find("% lamport78: incorporada em lamport1978") != std::string::npos);
    EQUAL(cmd(s, "referencia duplicatas").rows.size(), size_t{0});
    // A text that cites the old key is told, not broken.
    files::write_new(root_of(s) + "/Scriptorium/cap.org", "#+TITLE: Cap\n\nComo em [cite:@lamport78].\n");
    bool told = false;
    for (const auto& i : bib::audit(s.ws, "tcc", notae::broken_anchors(s.ws, "tcc")).issues)
        told = told || i.detail.find("incorporada em lamport1978") != std::string::npos;
    CHECK(told);
    THROWS(cmd(s, "referencia funde", {"lamport1978", "lamport78"}, {{"confirmar", "sim"}}));  // already merged
    cmd(s, "referencia separa", {"lamport78"}, {{"confirmar", "sim"}});
    const bib::Record back = bib::get(s.ws, "tcc", "lamport1978");
    EQUAL(back.get("journal"), std::string(""));
    EQUAL(back.get("title"), std::string("Time, clocks and the ordering"));
    CHECK(bib::get(s.ws, "tcc", "lamport78").data.str("fundida_em").empty());
    CHECK(files::read(root_of(s) + "/Bibliotheca/Referencias/lamport78/historico.org").find("separada") !=
          std::string::npos);
}

// BIB-008: a retraction recorded with its source is said wherever the reference is cited, and changes nothing else.
TEST(bib_008_situacao_editorial) {
    Space s;
    s.simple_legacy();
    FakeCurl curl(s, R"SH(case "$*" in
 *works/10.1234/retratado*) printf '%s\n200' '{"message":{"DOI":"10.1234/retratado","title":["Artigo"],"type":"journal-article","updated-by":[{"type":"correction","DOI":"10.1234/corr","updated":{"date-time":"2026-01-02T00:00:00Z"},"source":"publisher"},{"type":"retraction","DOI":"10.1234/ret","updated":{"date-time":"2026-05-02T00:00:00Z"},"source":"retraction-watch"}]}}';;
 *) printf '%s\n404' '{}';;
esac
)SH");
    Options o = source_options(s, "ret2026", fonte(s, "a.txt", "Fonte.\n"));
    o["doi"] = "10.1234/retratado";
    cmd(s, "referencia nova", {"Artigo"}, o);
    THROWS(cmd(s, "referencia editorial", {"ret2026", "retratacao"}));  // where it comes from is required
    Result look = cmd(s, "referencia editorial consulta", {"ret2026"});
    EQUAL(look.rows.size(), size_t{2});
    CHECK(look.message.find("retratação") != std::string::npos);
    CHECK(!bib::get(s.ws, "tcc", "ret2026").data.find("editorial"));  // only with --registra
    cmd(s, "referencia editorial consulta", {"ret2026"}, {{"registra", "sim"}});
    EQUAL(bib::get(s.ws, "tcc", "ret2026").data.find("editorial")->str("situacao"), std::string("retratacao"));
    cmd(s, "scriptorium nova", {"Cap"});
    files::write_atomic(root_of(s) + "/Scriptorium/cap.org", "#+TITLE: Cap\n\nComo em [cite:@ret2026].\n");
    bool audit = false;
    for (const auto& i : bib::audit(s.ws, "tcc", notae::broken_anchors(s.ws, "tcc")).issues)
        audit = audit || i.detail.find("retratação citada") != std::string::npos;
    CHECK(audit);
    bool composition = false;
    for (const auto& f : scriptorium::audit(s.ws, "tcc", scriptorium::work(s.ws, "tcc")))
        composition =
            composition || f.detail.find("@ret2026: retratação em 02/05/2026. Diga-o ao citar.") != std::string::npos;
    CHECK(composition);
    CHECK(files::is_file(root_of(s) + "/Scriptorium/cap.org"));
    // Without an answer, nothing is said to be clean.
    Options other = source_options(s, "sem2026", fonte(s, "b.txt", "Outra.\n"));
    other["doi"] = "10.1234/desconhecido";
    cmd(s, "referencia nova", {"Outro"}, other);
    THROWS(cmd(s, "referencia editorial consulta", {"sem2026"}));
    cmd(s, "referencia editorial", {"sem2026", "errata"},
        {{"fonte", "https://example.invalid/errata"}, {"data", "2026-02-01"}});
    EQUAL(bib::get(s.ws, "tcc", "sem2026").data.find("editorial")->str("origem"), std::string("manual"));
    bool dated = false;  // a sentence writes the date as the screen does (docs/DESIGN.md, 7.2)
    for (const auto& i : bib::audit(s.ws, "tcc", notae::broken_anchors(s.ws, "tcc")).issues)
        dated = dated ||
                i.detail == "errata registrada em 01/02/2026 (https://example.invalid/errata): confira antes de citar.";
    CHECK(dated);
}

// BIB-007: an export takes what is asked: the cited ones, a tag, some keys; what it leaves out is said, and what a
// format does not keep too; it reads back.
TEST(bib_007_exportacao_seletiva) {
    Space s;
    s.simple();
    Options a = source_options(s, "inst2027", fonte(s, "a.txt", "A.\n"));
    a["author"] = "{Instituto Nacional de Metrologia}";
    a["series"] = "Relatórios técnicos";
    cmd(s, "referencia nova", {"Medição de tempo em redes"}, a);
    cmd(s, "referencia nova", {"Ações e reações"}, source_options(s, "acao2026", fonte(s, "b.txt", "B.\n")));
    cmd(s, "referencia nova", {"Retirada"}, source_options(s, "velha2001", fonte(s, "c.txt", "C.\n")));
    cmd(s, "referencia retira", {"velha2001"});
    files::write_new(root_of(s) + "/Scriptorium/cap.org", "#+TITLE: Cap\n\n[cite:@inst2027] e [cite:@velha2001].\n");
    Result r = cmd(s, "referencia exporta", {"bibtex"},
                   {{"citadas", "sim"}, {"saida", "Bibliotheca/Exportacoes/citadas.bib"}});
    CHECK(r.message.find("retirada omitida") != std::string::npos);
    const std::string exported = files::read(root_of(s) + "/Bibliotheca/Exportacoes/citadas.bib");
    CHECK(exported.find("inst2027") != std::string::npos && exported.find("acao2026") == std::string::npos &&
          exported.find("velha2001") == std::string::npos);
    CHECK(exported.find("{Instituto Nacional de Metrologia}") != std::string::npos);
    r = cmd(s, "referencia exporta", {"ris"}, {{"chaves", "inst2027"}, {"saida", "Bibliotheca/Exportacoes/um.ris"}});
    CHECK(r.message.find("não guarda: Série (1)") != std::string::npos);
    r = cmd(s, "referencia exporta", {"bibtex"},
            {{"etiqueta", "can"}, {"saida", "Bibliotheca/Exportacoes/etiqueta.bib"}});
    CHECK(files::read(root_of(s) + "/Bibliotheca/Exportacoes/etiqueta.bib").find("acao2026") != std::string::npos);
    CHECK(exported.find(s.path) == std::string::npos && exported.find("Fontes/") == std::string::npos);
    // An editorial fragment exports only the citations in its compiled public subtree.
    const std::string fragments = "Scriptorium/fragmentos.org";
    files::write_new(root_of(s) + "/" + fragments,
                     "#+TITLE: Fragmentos\n[cite:@acao2026]\n* Seleção\n:PROPERTIES:\n:CUSTOM_ID: secao\n:END:\n"
                     "[cite:@inst2027]\n** Privado :noexport:\n[cite:@acao2026]\n* Outro\n[cite:@acao2026]\n");
    cmd(s, "scriptorium composicao nova", {"Recorte"});
    cmd(s, "scriptorium composicao fragmento", {fragments, "secao"}, {{"obra", "recorte"}});
    cmd(s, "referencia exporta", {"bibtex"}, {{"obra", "recorte"}, {"saida", "Bibliotheca/Exportacoes/recorte.bib"}});
    const auto recorte = files::read(root_of(s) + "/Bibliotheca/Exportacoes/recorte.bib");
    CHECK(recorte.find("inst2027") != recorte.npos);
    CHECK(recorte.find("acao2026") == recorte.npos);
    // Avoid changing the original whole-project citation-export test below.
    files::remove_file(root_of(s) + "/" + fragments);
    // Read back into another project: the cited one comes in with its essential fields. CSL JSON is read by the
    // Studium itself; BibTeX would need Pandoc, which a machine may not have.
    cmd(s, "referencia exporta", {"csl-json"}, {{"citadas", "sim"}, {"saida", "Bibliotheca/Exportacoes/citadas.json"}});
    Space other;
    other.simple();
    const std::string copy = other.path + "/citadas.json";
    files::write_new(copy, files::read(root_of(s) + "/Bibliotheca/Exportacoes/citadas.json"));
    cmd(other, "referencia importa", {copy});
    const std::vector<bib::Record> back = bib::list(other.ws, "tcc");
    EQUAL(back.size(), size_t{1});
    EQUAL(back.front().key, std::string("inst2027"));
    EQUAL(back.front().get("title"), std::string("Medição de tempo em redes"));
    CHECK(back.front().get("author").find("Instituto Nacional de Metrologia") != std::string::npos);
    EQUAL(back.front().get("date").substr(0, 4), bib::get(s.ws, "tcc", "inst2027").get("date").substr(0, 4));
}

// BIB-001: a matrix of three references, two dimensions written by hand, a note as evidence, a filter, the exports,
// read back in the same order; a reference retired from the catalogue keeps its analysis.
TEST(bib_001_matriz_de_literatura) {
    Space s;
    s.simple();
    for (const char* k : {"a2020", "b2021", "c2022"})
        cmd(s, "referencia nova", {std::string("Estudo ") + k},
            source_options(s, k, fonte(s, std::string(k) + ".txt", k)));
    cmd(s, "matriz nova", {"Revisão CAN"}, {{"colunas", "Tema;Método"}});
    THROWS(cmd(s, "matriz nova", {"Revisão CAN"}, {{"colunas", "Tema"}}));
    cmd(s, "matriz inclui", {"revisao-can", "c2022", "a2020", "b2021"});
    THROWS(cmd(s, "matriz inclui", {"revisao-can", "a2020"}));
    cmd(s, "matriz define", {"revisao-can", "a2020", "tema", "Sincronização", "de", "relógios"});
    cmd(s, "matriz define", {"revisao-can", "b2021", "Tema", "Barramento"});
    cmd(s, "matriz define", {"revisao-can", "c2022", "método", "Simulação"});
    cmd(s, "notae nova", {"Ficha de a2020"}, {{"referencia", "a2020"}, {"tipo", "fichamento"}});
    const std::string note = notae::list(s.ws, "tcc").front().id;
    cmd(s, "matriz define", {"revisao-can", "a2020", "método"}, {{"nota", note}});
    THROWS(cmd(s, "matriz define", {"revisao-can", "a2020", "resultado", "x"}));  // no such column
    Result shown = cmd(s, "matriz mostra", {"revisao-can"});
    EQUAL(shown.rows.size(), size_t{3});
    EQUAL(shown.rows[0][0], std::string("c2022"));  // the order the person included them
    EQUAL(shown.rows[1][2], std::string("Sincronização de relógios"));
    CHECK(shown.rows[1][3].find("[nota:" + note) != std::string::npos);
    EQUAL(cmd(s, "matriz mostra", {"revisao-can"}, {{"filtro", "tema=relógio"}}).rows.size(), size_t{1});
    EQUAL(cmd(s, "matriz mostra", {"revisao-can"}, {{"ordem", "tema"}}).rows[1][0], std::string("a2020"));
    for (const char* f : {"csv", "org", "latex"}) cmd(s, "matriz exporta", {"revisao-can", f});
    CHECK(
        files::read(root_of(s) + "/Bibliotheca/Exportacoes/matriz-revisao-can.tex").find("Sincronização de relógios") !=
        std::string::npos);
    const std::string csvtext = files::read(root_of(s) + "/Bibliotheca/Exportacoes/matriz-revisao-can.csv");
    CHECK(csvtext.find("c2022") < csvtext.find("a2020"));
    // Retired from the catalogue, or taken out of the matrix: what was written stays.
    cmd(s, "referencia retira", {"a2020"});
    shown = cmd(s, "matriz mostra", {"revisao-can"});
    CHECK(shown.rows[1][1].find("retirada do catálogo") != std::string::npos &&
          shown.rows[1][2] == "Sincronização de relógios");
    cmd(s, "matriz retira", {"revisao-can", "a2020"});
    EQUAL(cmd(s, "matriz mostra", {"revisao-can"}).rows.size(), size_t{2});
    cmd(s, "matriz restaura", {"revisao-can", "a2020"});
    EQUAL(cmd(s, "matriz mostra", {"revisao-can"}).rows[1][2], std::string("Sincronização de relógios"));
}

// BIB-005: a page comes with the resources it shows, under a policy that keeps the copy offline; what could not be
// brought is listed, and the capture is said to be partial; scripts are never fetched.
TEST(bib_005_captura_com_recursos) {
    Space s;
    s.simple();
    FakeCurl curl(s, R"SH(out=""; prev=""
for a in "$@"; do [ "$prev" = "--output" ] && out="$a"; prev="$a"; done
case "$*" in
 *https://site.invalid/artigo*) printf '<html><head><link rel="stylesheet" href="estilo.css"><script src="app.js"></script></head><body><img src="/img/a.png"><img src="https://outro.invalid/falta.png"><a href="https://site.invalid/outra">x</a></body></html>' > "$out"; printf 'text/html\nhttps://site.invalid/artigo\n200';;
 *https://site.invalid/estilo.css*) printf 'body{color:black}' > "$out"; printf 'text/css\nhttps://site.invalid/estilo.css\n200';;
 *https://site.invalid/img/a.png*) printf 'PNG' > "$out"; printf 'image/png\nhttps://site.invalid/img/a.png\n200';;
 *) exit 7;;
esac
)SH");
    Options o = source_options(s, "web2027", "");
    o.erase("arquivo");
    o["captura"] = "https://site.invalid/artigo";
    cmd(s, "referencia nova", {"Página"}, o);
    const bib::Record r = bib::get(s.ws, "tcc", "web2027");
    const Json& v = r.data.find("sources")->items().back();
    EQUAL(v.find("recursos")->items().size(), size_t{2});
    EQUAL(v.find("ausentes")->items().size(), size_t{1});
    CHECK(v.flag("parcial"));
    EQUAL(v.str("url_final"), std::string("https://site.invalid/artigo"));
    const std::string copy = files::read(root_of(s) + "/" + v.str("copia_local"));
    CHECK(copy.find("Content-Security-Policy") != std::string::npos &&
          copy.find("default-src 'none'") != std::string::npos);
    CHECK(copy.find("href=\"r01.css\"") != std::string::npos && copy.find("src=\"r02.png\"") != std::string::npos);
    CHECK(files::read(curl.log).find("app.js") == std::string::npos);  // never fetched
    CHECK(files::read(curl.log).find("/outra") == std::string::npos);  // a link is not a resource
    // What the record keeps is the page as it came.
    CHECK(files::read(root_of(s) + "/" + r.get("file")).find("estilo.css") != std::string::npos);
    EQUAL(cmd(s, "referencia fonte", {"web2027"}).view, root_of(s) + "/" + v.str("copia_local"));
}

// BIB-009: the queue of what needs a look, and the catalogue in pages, ordered, with combined filters.
TEST(bib_009_curadoria_e_catalogo) {
    Space s;
    s.simple();
    for (int i = 0; i < 12; ++i) {
        Options o =
            source_options(s, "r" + std::to_string(100 + i), fonte(s, "f" + std::to_string(i), std::to_string(i)));
        o["date"] = std::to_string(2010 + i);
        cmd(s, "referencia nova", {"Título " + std::to_string(i)}, o);
    }
    // Imported without a file, and without its author: pending, and incomplete. CSL JSON needs no Pandoc.
    const std::string listfile = s.path + "/pendente.json";
    files::write_new(listfile, R"([{"id": "pend2027", "type": "article-journal", "title": "Sem fonte nem autoria",)"
                               R"( "issued": {"date-parts": [[2000]]}}])");
    cmd(s, "referencia importa", {listfile});
    const Result queue = cmd(s, "referencia curadoria");
    bool source = false, metadata = false;
    for (const auto& row : queue.rows) {
        source = source || (row[0] == "pend2027" && row[1] == "fonte");
        metadata = metadata || (row[0] == "pend2027" && row[1] == "metadados");
    }
    CHECK(source && metadata);
    EQUAL(cmd(s, "referencia curadoria", {}, {{"tipo", "metadados"}}).rows.size(), size_t{1});
    Result page =
        cmd(s, "referencia lista", {}, {{"ordem", "ano"}, {"decrescente", "sim"}, {"limite", "5"}, {"pagina", "1"}});
    EQUAL(page.rows.size(), size_t{5});
    EQUAL(page.rows[0][0], std::string("r111"));
    CHECK(page.message.find("--pagina 2") != std::string::npos);
    EQUAL(cmd(s, "referencia lista", {}, {{"limite", "5"}, {"pagina", "3"}}).rows.size(), size_t{3});
    EQUAL(cmd(s, "referencia lista", {}, {{"de", "2015"}, {"ate", "2017"}, {"autor", "duarte"}}).rows.size(),
          size_t{3});
    EQUAL(cmd(s, "referencia lista", {}, {{"incompletas", "sim"}}).rows.size(), size_t{1});
    // The export and the audit keep to the scope chosen; --sem-fonte adds the pending ones, as in 0.16.
    int exports = 0;
    const auto exported = [&](const Options& o) {
        Options with = o;
        const std::string rel = "Bibliotheca/Exportacoes/escopo" + std::to_string(++exports) + ".json";
        with["saida"] = rel;
        cmd(s, "referencia exporta", {"csl-json"}, with);
        return files::read(root_of(s) + "/" + rel);
    };
    std::string out = exported({});
    CHECK(out.find("\"r100\"") != std::string::npos && out.find("pend2027") == std::string::npos);
    out = exported({{"sem-fonte", "sim"}});
    CHECK(out.find("\"r100\"") != std::string::npos && out.find("pend2027") != std::string::npos);
    out = exported({{"ano", "2015"}});
    CHECK(out.find("\"r105\"") != std::string::npos && out.find("\"r100\"") == std::string::npos);
    const Result scoped = cmd(s, "referencia auditoria", {}, {{"chaves", "pend2027"}});
    CHECK(!scoped.rows.empty());
    for (const auto& row : scoped.rows) EQUAL(row[0], std::string("pend2027"));
    CHECK(scoped.message.find("escopo: 1 referência") != std::string::npos);
    CHECK(cmd(s, "referencia auditoria").rows.size() > scoped.rows.size());
}

int main(int argc, char** argv) { return check::run(argc, argv); }
