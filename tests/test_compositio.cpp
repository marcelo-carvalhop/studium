// The Compositio made simpler (1.5): a text goes into the work where it is created, a group receives the text that
// opens it, the actions of scriptorium compoe have words of their own, a work starts from the skeleton of its kind,
// and STU140 and STU143 say where each text is. Nothing here changes the format of a work or of a text.
#include <algorithm>

#include "check.hpp"
#include "fixture.hpp"
#include "core/scriptorium.hpp"

using namespace studium;
using namespace studium::scriptorium;
using fixture::Screen;
using fixture::Space;

namespace {

Result cmd(Space& s, std::string_view name, std::vector<std::string> words = {},
           std::map<std::string, std::string, std::less<>> options = {}) {
    Context c{s.ws, "tcc", false};
    for (auto& x : studium::commands())
        if (x.name == name) return x.run(c, Arguments{words, options});
    throw Error("Comando não encontrado: " + std::string(name));
}

const Section* call(const Work& w, std::string_view path) {
    for (const Section& s : w.sections)
        if (s.path == path) return &s;
    return nullptr;
}

// The included calls, in order, as "level:path".
std::string tree(Space& s, std::string_view slug = kMainWork) {
    std::vector<std::string> out;
    for (const Section& sec : work(s.ws, "tcc", slug).sections)
        if (sec.included) out.push_back(std::to_string(sec.level) + ":" + sec.path);
    return text::join(out, " ");
}

std::string root(Space& s) { return s.ws.project_path("tcc"); }

}  // namespace

// scriptorium nova --obra: the text is written and put into the work in one change; --depois places it right after
// a call, at its level; no other text is renumbered, and a place that does not exist leaves nothing behind.
TEST(texto_novo_entra_na_obra) {
    Space s;
    s.simple();
    cmd(s, "scriptorium nova", {"Introdução"}, {{"obra", "manuscrito"}});
    cmd(s, "scriptorium nova", {"Conclusão"}, {{"obra", "manuscrito"}, {"formato", "conclusao"}});
    const Result between =
        cmd(s, "scriptorium nova", {"Método"}, {{"obra", "manuscrito"}, {"depois", "Scriptorium/introducao.org"}});
    CHECK(between.changed && between.message.find("Scriptorium/metodo.org") != std::string::npos);
    EQUAL(between.open, std::string("tcc/composicao/manuscrito/Scriptorium/metodo.org"));
    EQUAL(tree(s), std::string("1:Scriptorium/introducao.org 1:Scriptorium/metodo.org 1:Scriptorium/conclusao.org"));
    // In a work, the order is the work's: the texts carry no #+ORDEM, and none was rewritten.
    for (const char* name : {"introducao", "metodo", "conclusao"})
        CHECK(files::read(root(s) + "/Scriptorium/" + name + ".org").find("#+ORDEM") == std::string::npos);
    // After a call with calls under it: after all of them, at its level.
    cmd(s, "scriptorium nova", {"Amostras"}, {{"obra", "manuscrito"}, {"depois", "Scriptorium/metodo.org"}});
    cmd(s, "scriptorium composicao rebaixa", {"Scriptorium/amostras.org"});
    cmd(s, "scriptorium nova", {"Resultados"}, {{"obra", "manuscrito"}, {"depois", "Scriptorium/metodo.org"}});
    EQUAL(tree(s), std::string("1:Scriptorium/introducao.org 1:Scriptorium/metodo.org 2:Scriptorium/amostras.org "
                               "1:Scriptorium/resultados.org 1:Scriptorium/conclusao.org"));
    // What cannot be done is refused before anything stays on disk.
    THROWS(cmd(s, "scriptorium nova", {"Solta"}, {{"depois", "Scriptorium/metodo.org"}}));
    THROWS(cmd(s, "scriptorium nova", {"Solta"}, {{"obra", "manuscrito"}, {"posicao", "1"}}));
    THROWS(cmd(s, "scriptorium nova", {"Solta"}, {{"obra", "manuscrito"}, {"depois", "Scriptorium/nada.org"}}));
    THROWS(cmd(s, "scriptorium nova", {"Solta"}, {{"obra", "nenhuma-obra"}}));
    CHECK(!files::exists(root(s) + "/Scriptorium/solta.org"));
    // Without --obra, as always: the text stays out of every work.
    cmd(s, "scriptorium nova", {"Rascunho"});
    const Work w = work(s.ws, "tcc");
    CHECK(call(w, "Scriptorium/rascunho.org") && !call(w, "Scriptorium/rascunho.org")->included);
}

// The actions of scriptorium compoe as words: the same change, and a message that says where the call is now.
TEST(acoes_da_composicao_com_nome_proprio) {
    Space s;
    s.simple();
    for (const char* t : {"Um", "Dois", "Três"}) cmd(s, "scriptorium nova", {t});
    const std::string um = "Scriptorium/um.org", dois = "Scriptorium/dois.org", tres = "Scriptorium/tres.org";
    EQUAL(cmd(s, "scriptorium composicao inclui", {um}).message, std::string("Na obra, em 1: Um."));
    cmd(s, "scriptorium composicao inclui", {dois});
    cmd(s, "scriptorium composicao inclui", {tres});
    EQUAL(tree(s), "1:" + um + " 1:" + dois + " 1:" + tres);
    EQUAL(cmd(s, "scriptorium composicao rebaixa", {dois}).message, std::string("Dois em 1.1."));
    cmd(s, "scriptorium composicao rebaixa", {tres});
    EQUAL(tree(s), "1:" + um + " 2:" + dois + " 2:" + tres);
    cmd(s, "scriptorium composicao sobe", {tres});
    EQUAL(tree(s), "1:" + um + " 2:" + tres + " 2:" + dois);
    cmd(s, "scriptorium composicao desce", {tres});
    cmd(s, "scriptorium composicao promove", {tres});
    EQUAL(tree(s), "1:" + um + " 2:" + dois + " 1:" + tres);
    cmd(s, "scriptorium composicao move", {dois}, {{"raiz", ""}});
    EQUAL(tree(s), "1:" + um + " 1:" + tres + " 1:" + dois);
    cmd(s, "scriptorium composicao move", {tres}, {{"pai", dois}});
    EQUAL(tree(s), "1:" + um + " 1:" + dois + " 2:" + tres);
    const Result out = cmd(s, "scriptorium composicao exclui", {dois}, {{"subarvore", ""}});
    CHECK(out.message.find("Fora da obra: Dois") == 0);
    EQUAL(tree(s), "1:" + um);
    CHECK(files::is_file(root(s) + "/" + dois));  // only the call left
    cmd(s, "scriptorium composicao inclui", {dois}, {{"subarvore", ""}});
    EQUAL(tree(s), "1:" + um + " 1:" + dois + " 2:" + tres);
    // The old form and the word say the same thing.
    cmd(s, "scriptorium compoe", {tres}, {{"acao", "promover"}});
    EQUAL(tree(s), "1:" + um + " 1:" + dois + " 1:" + tres);
    THROWS(cmd(s, "scriptorium composicao promove", {tres}));  // already at the root
}

// A group receives the text that opens it: the same call, level and calls under it; the text comes before them.
TEST(grupo_recebe_texto_de_introducao) {
    Space s;
    s.simple();
    cmd(s, "scriptorium composicao tipo", {"monografia"});
    cmd(s, "scriptorium composicao grupo", {"Parte experimental"}, {{"id", "parte"}, {"papel", "parte"}});
    cmd(s, "scriptorium composicao grupo", {"Método"},
        {{"id", "metodo"}, {"papel", "capitulo"}, {"pai", "grupo:parte"}});
    files::write_new(root(s) + "/Scriptorium/amostras.org", "#+TITLE: Amostras\n\nAs amostras.\n");
    cmd(s, "scriptorium composicao inclui", {"Scriptorium/amostras.org"}, {{"pai", "grupo:metodo"}});
    const std::string before = tree(s);
    EQUAL(before, std::string("1:grupo:parte 2:grupo:metodo 3:Scriptorium/amostras.org"));
    const std::string id = call(work(s.ws, "tcc"), "grupo:metodo")->id;
    // Refused: a text, and a file that already exists; nothing changes.
    THROWS(cmd(s, "scriptorium composicao introducao", {"Scriptorium/amostras.org"}));
    files::write_new(root(s) + "/Scriptorium/metodo.org", "#+TITLE: Outro\n\n");
    THROWS(cmd(s, "scriptorium composicao introducao", {"grupo:metodo"}));
    EQUAL(tree(s), before);
    const Result r =
        cmd(s, "scriptorium composicao introducao", {"grupo:metodo"}, {{"id", "metodo-intro"}, {"abrir", ""}});
    CHECK(r.changed && r.edit.ends_with("/Scriptorium/metodo-intro.org"));
    EQUAL(files::read(root(s) + "/Scriptorium/metodo-intro.org"), std::string("#+TITLE: Método\n\n"));
    const Work w = work(s.ws, "tcc");
    const Section* text = call(w, "Scriptorium/metodo-intro.org");
    CHECK(text && text->included && text->id == id && text->level == 2 && text->role == "capitulo");
    EQUAL(tree(s), std::string("1:grupo:parte 2:Scriptorium/metodo-intro.org 3:Scriptorium/amostras.org"));
    // A part has no role of a text: it is said by its level.
    cmd(s, "scriptorium composicao introducao", {"grupo:parte"});
    const Work after = work(s.ws, "tcc");  // the sections live as long as their work
    const Section* part = call(after, "Scriptorium/parte.org");
    CHECK(part && part->level == 1 && part->role.empty());
    // What is written in the introduction comes before the sections, and the composition is valid.
    files::write_atomic(root(s) + "/Scriptorium/metodo-intro.org",
                        "#+TITLE: Método\n\nEste capítulo apresenta o método.\n");
    const Manuscript m = compile(s.ws, "tcc", "@principal");
    CHECK(!m.error);
    std::vector<std::string> seen;
    for (const auto& b : m.blocks)
        if (b.kind == Kind::Heading || b.kind == Kind::Text) seen.push_back(b.content);
    const auto at = [&](std::string_view what) { return std::find(seen.begin(), seen.end(), what) - seen.begin(); };
    CHECK(at("Método") < at("Este capítulo apresenta o método.") &&
          at("Este capítulo apresenta o método.") < at("Amostras"));
    CHECK(work(s.ws, "tcc").current && work(s.ws, "tcc").problems.empty());
}

// The skeleton of a kind of work: what it lacks, in the order of the norm; what it has, and texts outside it, are
// used; again, nothing more.
TEST(esqueleto_pelo_tipo_da_obra) {
    Space s;
    s.simple();
    THROWS(cmd(s, "scriptorium composicao esqueleto"));  // no kind yet
    cmd(s, "scriptorium composicao tipo", {"monografia"});
    files::write_new(root(s) + "/Scriptorium/introducao.org", "#+TITLE: Introdução\n\nJá escrita.\n");
    cmd(s, "scriptorium nova", {"Desenvolvimento"}, {{"obra", "manuscrito"}});
    const Result r = cmd(s, "scriptorium composicao esqueleto");
    CHECK(r.changed);
    EQUAL(tree(s), std::string("1:elemento:capa 1:elemento:folha-de-rosto 1:Scriptorium/resumo.org "
                               "1:elemento:sumario 1:Scriptorium/introducao.org 1:Scriptorium/desenvolvimento.org "
                               "1:Scriptorium/conclusao.org 1:elemento:referencias"));
    EQUAL(files::read(root(s) + "/Scriptorium/introducao.org"), std::string("#+TITLE: Introdução\n\nJá escrita.\n"));
    CHECK(files::is_file(root(s) + "/Scriptorium/resumo.org") &&
          files::is_file(root(s) + "/Scriptorium/conclusao.org"));
    const Work w = work(s.ws, "tcc");
    EQUAL(call(w, "Scriptorium/resumo.org")->role, std::string("resumo"));
    EQUAL(call(w, "Scriptorium/introducao.org")->role, std::string("introducao"));
    EQUAL(r.json.find("criados")->items().size(), size_t(2));
    const std::string once = files::read(root(s) + "/Scriptorium/Estrutura/manuscrito.org");
    const Result again = cmd(s, "scriptorium composicao esqueleto");
    CHECK(!again.changed && again.message.find("já tem") != std::string::npos);
    EQUAL(files::read(root(s) + "/Scriptorium/Estrutura/manuscrito.org"), once);
    // An article asks for less, and takes the texts the project already has.
    cmd(s, "scriptorium composicao nova", {"Artigo"}, {{"tipo", "artigo"}});
    cmd(s, "scriptorium composicao esqueleto", {}, {{"obra", "artigo"}});
    EQUAL(tree(s, "artigo"), std::string("1:Scriptorium/resumo.org 1:Scriptorium/introducao.org "
                                         "1:Scriptorium/conclusao.org 1:elemento:referencias"));
}

// The numbers of the tree and the names of the levels, as the screens say them.
TEST(numeros_e_niveis_da_obra) {
    Space s;
    s.simple();
    for (const char* t : {"Um", "Dois", "Três"}) cmd(s, "scriptorium nova", {t}, {{"obra", "manuscrito"}});
    cmd(s, "scriptorium composicao rebaixa", {"Scriptorium/dois.org"});
    cmd(s, "scriptorium composicao rebaixa", {"Scriptorium/tres.org"});
    cmd(s, "scriptorium composicao rebaixa", {"Scriptorium/tres.org"});
    const auto numbers = call_numbers(work(s.ws, "tcc"));
    EQUAL(numbers.at("Scriptorium/um.org"), std::string("1"));
    EQUAL(numbers.at("Scriptorium/dois.org"), std::string("1.1"));
    EQUAL(numbers.at("Scriptorium/tres.org"), std::string("1.1.1"));
    EQUAL(structural_name("monografia", 1), std::string("capítulo"));
    EQUAL(structural_name("tese", 2), std::string("seção"));
    EQUAL(structural_name("livro", 3), std::string("subseção"));
    EQUAL(structural_name("artigo", 1), std::string("seção"));
    EQUAL(structural_name("artigo", 2), std::string("subseção"));
    EQUAL(structural_name("", 4), std::string("nível 4"));
}

// STU140 says where each text is in the main work and puts one there with i; M opens the composition on it.
TEST(textos_dizem_onde_estao_na_obra) {
    Space s;
    s.simple();
    cmd(s, "scriptorium nova", {"Dentro"}, {{"obra", "manuscrito"}});
    cmd(s, "scriptorium nova", {"Fora"});
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen sc(s.ws, w, h, "tcc/scriptorium");
        CHECK(sc.shows("TEXTOS DE REDAÇÃO") && sc.shows("2 textos, 1 na obra") && sc.shows("fora"));
    }
    Screen sc(s.ws, 100, 30, "tcc/scriptorium");
    sc.press({"j"});
    CHECK(sc.shows("fora da obra: i o põe nela"));
    sc.press({"i"});
    CHECK(sc.shows("Na obra, em 2: Fora.") && sc.shows("todos na obra"));
    sc.press({"i"});
    CHECK(sc.shows("Já está na obra, em 2."));
    sc.press({"M"});
    EQUAL(sc.code(), 143);
    CHECK(sc.shows("CHAMADAS 2/2"));
}

// STU143: n creates a text right after the call chosen; F4 on a group prepares its introduction; an empty work says
// where the texts are.
TEST(composicao_cria_no_lugar_e_ensina) {
    Space s;
    s.simple();
    cmd(s, "scriptorium nova", {"Avulso"});
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen sc(s.ws, w, h, "tcc/composicao");
        // An empty work opens on the texts outside it, with i at hand.
        CHECK(sc.shows("Obra vazia") && sc.shows("DISPONÍVEIS 1/1") && sc.shows("i=Incluir"));
    }
    cmd(s, "scriptorium composicao inclui", {"Scriptorium/avulso.org"});
    cmd(s, "scriptorium composicao grupo", {"Resultados"}, {{"id", "resultados"}, {"papel", "capitulo"}});
    Screen sc(s.ws, 120, 36, "tcc/composicao");
    sc.press({"n"});
    EQUAL(sc.code(), 141);
    CHECK(sc.shows("depois de Avulso, no mesmo nível"));
    sc.type("Logo depois").press({"ctrl+s"});
    EQUAL(sc.code(), 143);
    EQUAL(tree(s), std::string("1:Scriptorium/avulso.org 1:Scriptorium/logo-depois.org 1:grupo:resultados"));
    CHECK(sc.shows("CHAMADAS 2/3"));
    sc.press({"j", "F4"});  // the group: its introduction, prepared on the command line
    CHECK(sc.shows("scriptorium composicao introducao \"grupo:resultados\" --abrir"));
    EQUAL(tree(s), std::string("1:Scriptorium/avulso.org 1:Scriptorium/logo-depois.org 1:grupo:resultados"));
}
// h in STU143: the outline, the calls and, under each text, the headings inside it, numbered and named by the level
// they will have; in it the work does not change, and h goes back to the calls (t is "today" on every screen).
TEST(sumario_com_os_titulos_de_dentro) {
    Space s;
    s.simple();
    cmd(s, "scriptorium composicao tipo", {"monografia"});
    files::write_new(
        root(s) + "/Scriptorium/metodo.org",
        "#+TITLE: Método\n\nO método.\n* Amostras\nAs amostras.\n** Coleta\nA coleta.\n* Análise\nA análise.\n");
    cmd(s, "scriptorium composicao inclui", {"Scriptorium/metodo.org"});
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen sc(s.ws, w, h, "tcc/composicao");
        CHECK(sc.shows("CHAMADAS") && !sc.shows("Amostras"));
        sc.press({"h"});
        CHECK(sc.shows("SUMÁRIO 1/4") && sc.shows("1.1") && sc.shows("Amostras") && sc.shows("1.1.1") &&
              sc.shows("Coleta") && sc.shows("1.2") && sc.shows("subseção") && sc.shows("h=Só chamadas"));
        const std::string before = files::read(root(s) + "/Scriptorium/Estrutura/manuscrito.org");
        sc.press({"j", "u"});
        CHECK(sc.shows("No sumário, a obra não muda"));
        EQUAL(files::read(root(s) + "/Scriptorium/Estrutura/manuscrito.org"), before);
        sc.press({"h"});
        CHECK(sc.shows("CHAMADAS 1/1") && !sc.shows("Coleta"));
    }
}

int main(int argc, char** argv) { return check::run(argc, argv); }
