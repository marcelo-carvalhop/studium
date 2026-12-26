#include <algorithm>
#include "base/process.hpp"
#include "check.hpp"
#include "core/dicionario.hpp"
#include "core/bibliotheca.hpp"
#include "core/notae.hpp"
#include "fixture.hpp"
using namespace studium;
using namespace studium::dicionario;
using fixture::Space;
namespace {
Result run(Space& s, std::string_view name, Arguments args = {}) {
    Context c{s.ws, "tcc", false};
    for (const auto& cmd : studium::commands())
        if (cmd.name == name) return cmd.run(c, args);
    throw Error("Comando ausente.");
}
const dicionario::Item* find(const Catalogue& cat, std::string_view id) {
    for (const auto& i : cat.items)
        if (i.id == id) return &i;
    return nullptr;
}
void note(Space& s, std::string id, std::string type, std::string body) {
    run(s, "notae nova",
        Arguments{{id}, {{"id", id}, {"tipo", type}, {"texto", body}, {"etiquetas", "rede, análise"}}});
}
}  // namespace
TEST(dicionario_metadados_frescura_e_duplicatas) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const auto b = root + "/Bibliotheca/referencias.bib";
    files::write_atomic(b, "@article{silva2024, title={Medição lógica}, author={Silva, João}, year={2024}}\n"
                           "@article{dup, title={A}}\n@article{dup, title={B}}\n");
    auto cat = catalogue(s.ws, "tcc", "chaves");
    auto i = find(cat, "cite:silva2024");
    CHECK(i && i->usable && matches(*i, "medicao silva 2024", "Citações"));
    CHECK(i && i->insertion == "[cite:@silva2024]");
    CHECK(find(cat, "cite:dup") && !find(cat, "cite:dup")->usable);
    files::write_atomic(b, "@article{nova, title={Nova}}\n");
    cat = catalogue(s.ws, "tcc", "chaves");
    CHECK(!find(cat, "cite:silva2024") && find(cat, "cite:nova"));
    auto result = run(s, "scriptorium dicionario", Arguments{{"nova"}, {{"api", "1"}, {"tipo", "chaves"}}});
    CHECK(result.json.num("api") == 1);
    CHECK(result.json.find("itens") && result.json.find("itens")->items().size() == 1);
    THROWS(run(s, "scriptorium dicionario", Arguments{{}, {{"api", "2"}}}));
}
TEST(dicionario_privacidade_e_identidade) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    note(s, "ensaio", "ensaio", "Texto público.\n");
    note(s, "interna", "ensaio", "* Interno :noexport:\nSEGREDO\n");
    note(s, "post", "post-it", "SEGREDO\n");
    files::write_new(root + "/Scriptorium/texto.org", "#+TITLE: Manuscrito\n\n#+LABEL: tab:medidas\n| A | B |\n"
                                                      "* Privado :noexport:\n#+LABEL: tab:segredo\n| A |\n");
    files::make_directories(root + "/Scriptorium/figuras/a");
    files::make_directories(root + "/Scriptorium/figuras/b");
    for (const auto& folder : {"a", "b"})
        files::write_new(root + "/Scriptorium/figuras/" + folder + "/figura com espaço.svg",
                         "<svg viewBox='0 0 20 20'></svg>");
    const auto cat = catalogue(s.ws, "tcc");
    CHECK(find(cat, "nota:ensaio") && find(cat, "rodape:ensaio"));
    CHECK(!find(cat, "nota:interna") && !find(cat, "rodape:interna") && !find(cat, "rodape:post"));
    CHECK(find(cat, "objeto:tab:medidas") && !find(cat, "objeto:tab:segredo"));
    const auto a = find(cat, "figura:Scriptorium/figuras/a/figura com espaço.svg");
    const auto b = find(cat, "figura:Scriptorium/figuras/b/figura com espaço.svg");
    CHECK(a && b && a->key != b->key && a->insertion.find("figura com espaço.svg") != std::string::npos);
}
TEST(dicionario_validacao_buffer_e_usos) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/texto.org";
    const std::string saved = "#+TITLE: Manuscrito\n\n@silva2024\n";
    files::write_new(root + "/" + path, saved);
    files::write_atomic(root + "/Bibliotheca/referencias.bib",
                        "@article{silva2024,title={A}}\n@article{outra,title={B}}\n");
    auto cat = catalogue(s.ws, "tcc");
    const std::string raw = "É [cite:@silva2024, p. 2; @outra]\n"
                            "Contato nome@example.org; ~@literal~.\n"
                            "[[tab:nova]] [[fig:ausente]] [fn:nota]\n"
                            "#+LABEL: tab:nova\n| A |\n"
                            "[fn:nota] Definição\n"
                            "#+BEGIN_SRC text\n@secreto\n#+END_SRC\n"
                            "* Interno :noexport:\n@secreto\n";
    auto found = inspect(cat, path, raw);
    EQUAL(found.size(), size_t(5));
    if (found.size() == 5) {
        EQUAL(found[0].id, "cite:silva2024");
        EQUAL(found[0].column, 10);
        EQUAL(found[1].id, "cite:outra");
        EQUAL(found[2].state, "disponível no buffer");
        EQUAL(found[3].state, "ausente");
        EQUAL(found[4].state, "disponível no buffer");
    }
    const auto uses = usages(s.ws, "tcc", cat, "cite:silva2024");
    CHECK(uses.size() == 1 && uses.front().line == 3);
    EQUAL(files::read(root + "/" + path), saved);
}
TEST(dicionario_fonte_alterada_e_retirada) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    files::write_new(s.path + "/fonte.txt", "Fonte sintética.");
    run(s, "referencia nova", Arguments{{"Estudo"}, {{"chave", "teste"}, {"arquivo", s.path + "/fonte.txt"}}});
    auto cat = catalogue(s.ws, "tcc", "chaves");
    CHECK(find(cat, "cite:teste") && find(cat, "cite:teste")->usable);
    const auto rec = bib::get(s.ws, "tcc", "teste");
    files::write_atomic(root + "/" + rec.get("file"), "Fonte alterada.");
    cat = catalogue(s.ws, "tcc", "chaves");
    CHECK(find(cat, "cite:teste") && !find(cat, "cite:teste")->usable);
    run(s, "referencia retira", Arguments{{"teste"}, {}});
    cat = catalogue(s.ws, "tcc", "chaves");
    CHECK(find(cat, "cite:teste") && find(cat, "cite:teste")->state.find("retirada") != std::string::npos);
}
TEST(dicionario_rodape_cli_sem_gravacao) {
    Space s;
    s.simple();
    note(s, "ensaio", "ensaio", "Trecho autorizado para o rodapé.\n\n* Privado :noexport:\nSEGREDO\n");
    const auto n = notae::get(s.ws, "tcc", "ensaio");
    const auto path = s.ws.project_path("tcc") + "/" + n.path;
    const auto before = files::read(path);
    const std::vector<std::string> args = {STUDIUM_BINARY, "--root",     s.ws.root(), "-p",     "tcc",
                                           "scriptorium",  "dicionario", "rodape",    "ensaio", "observacao",
                                           "--api",        "1",          "--json"};
    const auto good = process::capture(args, {}, "Trecho autorizado para o rodapé.");
    CHECK(good.ok());
    if (good.ok()) {
        const auto result = Json::parse(good.out);
        EQUAL(result.str("insercao"), "[fn:observacao]");
        CHECK(result.str("definicao").find("SHA-256") != std::string::npos);
        CHECK(result.str("definicao").find("SEGREDO") == std::string::npos);
    }
    CHECK(!process::capture(args, {}, "SEGREDO").ok());
    EQUAL(files::read(path), before);
}
TEST(dicionario_ancoras_e_obras) {
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    const std::string path = "Scriptorium/fragmentos.org";
    files::write_new(root + "/" + path, "#+TITLE: Texto\n* Método\n:PROPERTIES:\n:CUSTOM_ID: metodo\n:END:\n"
                                        "@silva2024\n* Resultado\n:PROPERTIES:\n:CUSTOM_ID: resultado\n:END:\n"
                                        "@silva2024\n* COMMENT Privado\n:PROPERTIES:\n:CUSTOM_ID: secreto\n:END:\n"
                                        "@silva2024\n");
    run(s, "scriptorium composicao nova", Arguments{{"Artigo"}, {}});
    run(s, "scriptorium composicao fragmento", Arguments{{path, "metodo"}, {{"obra", "artigo"}}});
    auto cat = catalogue(s.ws, "tcc");
    const auto method = find(cat, "transclusao:" + path + "#metodo");
    const auto result = find(cat, "transclusao:" + path + "#resultado");
    CHECK(method && matches(*method, "", "Âncoras", "artigo"));
    CHECK(result && !matches(*result, "", "Âncoras", "artigo"));
    CHECK(!find(cat, "transclusao:" + path + "#secreto"));
    const auto uses = usages(s.ws, "tcc", cat, "cite:silva2024");
    EQUAL(uses.size(), size_t(2));
    if (uses.size() == 2) {
        CHECK(uses[0].works == std::vector<std::string>{"artigo"});
        CHECK(uses[1].works.empty());
    }
}
int main(int argc, char** argv) { return check::run(argc, argv); }
