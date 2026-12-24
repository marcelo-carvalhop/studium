// Diarium: personal writing outside the projects, the material of every project, and the personal agenda
// (STU030 to STU036).
#include <algorithm>
#include "check.hpp"
#include "core/diarium.hpp"
#include "core/notae.hpp"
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

// Two projects, each with a reference of its own, and a quotation note in the first.
void two_projects(Space& space) {
    space.simple("tcc", "TCC — CAN FD");
    space.simple("livro", "Livro de contos");
    files::write_atomic(space.ws.project_path("tcc") + "/Bibliotheca/referencias.bib",
                        "@article{lamport1978,\n  author = {Lamport, Leslie},\n  title = {Time, Clocks},\n"
                        "  year = {1978}\n}\n");
    files::write_atomic(space.ws.project_path("livro") + "/Bibliotheca/referencias.bib",
                        "@book{borges1944,\n  author = {Borges, Jorge Luis},\n  title = {Ficciones},\n"
                        "  year = {1944}\n}\n");
    Context c{space.ws, "tcc", false};
    run(c, "notae nova", {"O relógio lógico"}, {{"id", "relogio"}, {"tipo", "tecnica"}});
}

}  // namespace

TEST(pagina_do_dia_e_entradas) {
    Space space;
    Context c{space.ws, "", false};
    const Result first = run(c, "diario hoje", {});
    CHECK(first.message.find("Entrada criada: Diarium/2027/2027-03-22.org") != std::string::npos);
    const std::string page = space.ws.root() + "/Diarium/2027/2027-03-22.org";
    CHECK(files::is_file(page));
    CHECK(files::read(page).find("#+TITLE: Segunda-feira, 22 de março de 2027") != std::string::npos);
    CHECK(files::read(page).find("#+STUDIUM_FORMATO: diario") != std::string::npos);
    // The page of the day exists once: asking again opens the same file.
    EQUAL(run(c, "diario hoje", {}).message, std::string("Entrada do dia: Diarium/2027/2027-03-22.org"));
    run(c, "diario nova", {"Canção do exílio"}, {{"formato", "poema"}, {"etiquetas", "poesia, viagem"}});
    run(c, "diario nova", {}, {{"data", "ontem"}});
    const std::string poem = space.ws.root() + "/Diarium/2027/2027-03-22-cancao-do-exilio.org";
    CHECK(files::read(poem).find("#+BEGIN_VERSE") != std::string::npos);
    CHECK(files::read(poem).find("#+FILETAGS: :poesia:viagem:") != std::string::npos);
    // Org tags take no hyphen nor space: the words are kept, accents included, and nothing is repeated.
    run(c, "diario nova", {"Medições"}, {{"etiquetas", "CAN-FD método, método"}});
    CHECK(files::read(space.ws.root() + "/Diarium/2027/2027-03-22-medicoes.org").find("#+FILETAGS: :CAN_FD:método:") !=
          std::string::npos);
    files::remove_file(space.ws.root() + "/Diarium/2027/2027-03-22-medicoes.org");
    const auto all = diarium::entries(space.ws);
    EQUAL(all.size(), size_t{3});
    EQUAL(all[0].path, std::string("Diarium/2027/2027-03-22.org"));  // the page of the day before the others
    EQUAL(all[1].genre, std::string("poema"));
    EQUAL(all[2].date.iso(), std::string("2027-03-21"));
    CHECK(diarium::find(space.ws, "21/03")->day_page);
    CHECK(!diarium::find(space.ws, "2026-01-01"));
    // Nothing of the diary lives inside a project, and the folder is its author's alone.
    CHECK(files::stat(space.ws.root() + "/Diarium")->directory);
    CHECK(!diarium::entry_path("Diarium/2027/x.org"));
    CHECK(!diarium::entry_path("Diarium/2026/2027-03-22.org"));  // the year folder must be the date's
    CHECK(diarium::entry_path("Diarium/2027/2027-03-22-um-dia.org"));
}

TEST(materiais_de_todos_os_projetos) {
    Space space;
    two_projects(space);
    Context c{space.ws, "", false};
    run(c, "diario hoje", {});
    const auto all = diarium::materials(space.ws);
    const auto has = [&](std::string_view id) {
        return std::any_of(all.begin(), all.end(), [&](const diarium::Material& m) { return m.id == id; });
    };
    CHECK(has("tcc/@lamport1978"));
    CHECK(has("livro/@borges1944"));
    CHECK(has("tcc/nota/relogio"));
    run(c, "diario insere", {"22/03", "tcc/@lamport1978"});
    run(c, "diario insere", {"22/03", "livro/@borges1944"});
    run(c, "diario insere", {"22/03", "tcc/@lamport1978"});  // the bibliography line is written once
    run(c, "diario insere", {"22/03", "tcc/nota/relogio"});
    const std::string text = files::read(space.ws.root() + "/Diarium/2027/2027-03-22.org");
    CHECK(text.find("#+BIBLIOGRAPHY: ../../Proiecta/tcc/Bibliotheca/referencias.bib") != std::string::npos);
    CHECK(text.find("#+BIBLIOGRAPHY: ../../Proiecta/livro/Bibliotheca/referencias.bib") != std::string::npos);
    EQUAL(text.find("Proiecta/tcc/Bibliotheca"), text.rfind("Proiecta/tcc/Bibliotheca"));
    CHECK(text.find("[cite:@borges1944]") != std::string::npos);
    CHECK(text.find("[[file:../../Proiecta/tcc/Notae/") != std::string::npos);
    // The header stays a header: the keyword lines come before the text.
    CHECK(text.find("#+BIBLIOGRAPHY") < text.find("[cite:"));
    const diarium::Citations cite(space.ws, "Diarium/2027/2027-03-22.org");
    EQUAL(cite("@lamport1978, p. 559"), std::string("(LAMPORT, 1978, p. 559)"));
    EQUAL(cite("@lamport1978; @borges1944"), std::string("(LAMPORT, 1978; BORGES, 1944)"));
    EQUAL(cite.borrowed(), size_t{0});
    THROWS(run(c, "diario insere", {"22/03", "tcc/@inexistente"}));
}

TEST(citacao_escrita_a_mao) {
    Space space;
    two_projects(space);
    Context c{space.ws, "", false};
    run(c, "diario hoje", {});
    const std::string page = space.ws.root() + "/Diarium/2027/2027-03-22.org";
    files::write_atomic(page, files::read(page) + "Li [cite:@borges1944] no trem.\n");
    // Read right, and counted: Emacs still needs the line in the header.
    const diarium::Citations before(space.ws, "Diarium/2027/2027-03-22.org");
    EQUAL(before("@borges1944"), std::string("(BORGES, 1944)"));
    EQUAL(before.borrowed(), size_t{1});
    CHECK(run(c, "diario completa", {"22/03"}).message.find("1 bibliografia acrescentada") != std::string::npos);
    CHECK(run(c, "diario completa", {"22/03"}).message.find("nenhuma") != std::string::npos);
    const diarium::Citations after(space.ws, "Diarium/2027/2027-03-22.org");
    after("@borges1944");
    EQUAL(after.borrowed(), size_t{0});
}

TEST(retirada_e_agenda_pessoal) {
    Space space;
    Context c{space.ws, "", false};
    run(c, "diario nova", {"Sobre o tempo"}, {{"formato", "ensaio"}});
    THROWS(run(c, "diario retira", {"2027-03-22-sobre-o-tempo.org"}));  // asks for confirmation
    run(c, "diario retira", {"2027-03-22-sobre-o-tempo.org"}, {{"confirmar", "sim"}});
    CHECK(diarium::entries(space.ws).empty());
    CHECK(files::is_file(space.ws.root() + "/Diarium/Retiradas/2027/2027-03-22-sobre-o-tempo.org"));
    run(c, "diario restaura", {"2027-03-22-sobre-o-tempo.org"});
    EQUAL(diarium::entries(space.ws).size(), size_t{1});
    run(c, "diario nota nova", {"Ligar para a editora", "25/03", "14h"});
    run(c, "diario nota nova", {"Devolver o livro", "30/03"});
    const Agenda agenda = diarium::agenda(space.ws);
    EQUAL(agenda.entries().size(), size_t{2});
    CHECK(agenda.entries()[0].kind == EntryKind::Note);
    CHECK(agenda.entries()[0].time == 14 * 60);
    run(c, "diario nota adia", {agenda.entries()[1].id, "+2d"});
    EQUAL(diarium::agenda(space.ws).entries()[1].date.iso(), std::string("2027-04-01"));
    run(c, "diario nota remove", {agenda.entries()[0].id});
    EQUAL(diarium::agenda(space.ws).entries().size(), size_t{1});
    CHECK(files::read(space.ws.root() + "/Diarium/Agenda/agenda.org").find("#+TITLE: Agenda pessoal") !=
          std::string::npos);
}

TEST(paineis_fora_do_projeto) {
    Space space;
    two_projects(space);
    Context c{space.ws, "", false};
    run(c, "diario hoje", {});
    run(c, "diario insere", {"22/03", "tcc/@lamport1978"});
    run(c, "diario nota nova", {"Ligar para a editora", "25/03"});
    Screen s(space.ws, 100, 30);
    s.press({"D"});
    EQUAL(s.code(), 30);
    CHECK(s.shows("DIARIUM"));
    CHECK(s.shows("página do dia"));
    CHECK(s.shows("LEITURA RÁPIDA"));
    CHECK(s.shows("(LAMPORT, 1978)"));  // the quick reading writes the citation out, as the reading does
    s.press({"enter"});
    EQUAL(s.code(), 35);
    CHECK(s.shows("(LAMPORT, 1978)"));
    s.press({"M"});
    EQUAL(s.code(), 32);
    CHECK(s.shows("Time, Clocks"));
    s.press({"tab", "tab"});
    CHECK(s.shows("O relógio lógico"));
    s.press({"q", "q", "A"});
    EQUAL(s.code(), 36);
    CHECK(s.shows("Ligar para a editora"));
    s.press({"q", "q"});
    EQUAL(s.code(), 0);

    // Over a project: no project in the frame, and the keys of the project do nothing.
    Screen p(space.ws, 100, 30, "tcc");
    p.app.go("=030");
    EQUAL(p.code(), 30);
    const std::string first = text::lines(p.text())[0];
    CHECK(first.find("tcc") == std::string::npos);
    p.press({"1", "v", "F5"});
    EQUAL(p.code(), 30);
    p.press({"q"});
    EQUAL(p.code(), 100);
    EQUAL(p.app.session().id(), std::string("tcc"));
}

TEST(nova_entrada_pelo_formulario) {
    Space space;
    Screen s(space.ws, 100, 30);
    s.app.go("diario-nova");
    EQUAL(s.code(), 31);
    s.press({"tab"}).type("Um conto de estrada").press({"tab", "right", "right"});
    CHECK(s.shows("Conto"));
    s.press({"ctrl+s"});
    EQUAL(s.code(), 0);  // the editor ran ("true" in the tests) and the form closed
    const auto e = diarium::find(space.ws, "2027-03-22-um-conto-de-estrada.org");
    CHECK(e.has_value());
    EQUAL(e->genre, std::string("conto"));
}

TEST(busca_no_diario) {
    Space space;
    Context c{space.ws, "", false};
    run(c, "diario hoje", {});
    const std::string page = space.ws.root() + "/Diarium/2027/2027-03-22.org";
    files::write_atomic(page, files::read(page) + "A dúvida sobre o Cristal continua.\n");
    run(c, "diario nova", {"Sobre o tempo"},
        {{"formato", "ensaio"}, {"etiquetas", "leitura, tempo"}, {"data", "ontem"}});
    const std::string essay = space.ws.root() + "/Diarium/2027/2027-03-21-sobre-o-tempo.org";
    files::write_atomic(essay, files::read(essay) + "O relógio lógico ordena o que pôde causar o quê.\n");

    // Words without accents nor case, and fields after a semicolon.
    const diarium::Filter f = diarium::parse_filter("cristal; formato=diario", Moment::now().date);
    EQUAL(f.words.size(), size_t{1});
    EQUAL(f.genre, std::string("diario"));
    auto hits = diarium::search(space.ws, f);
    EQUAL(hits.size(), size_t{1});
    CHECK(hits[0].line.find("Cristal") != std::string::npos);
    EQUAL(diarium::search(space.ws, diarium::parse_filter("relogio", Moment::now().date)).size(), size_t{1});
    EQUAL(diarium::search(space.ws, diarium::parse_filter("relogio; formato=diario", Moment::now().date)).size(),
          size_t{0});
    EQUAL(diarium::search(space.ws, diarium::parse_filter("etiqueta=leitura", Moment::now().date)).size(), size_t{1});
    EQUAL(diarium::search(space.ws, diarium::parse_filter("ano=2026", Moment::now().date)).size(), size_t{0});
    bool refused = false;
    try {
        diarium::parse_filter("cor=azul", Moment::now().date);
    } catch (const Error& e) {
        refused = std::string(e.what()).find("cor") != std::string::npos;
    }
    CHECK(refused);
    EQUAL(run(c, "diario busca", {}, {{"etiqueta", "tempo"}}).rows.size(), size_t{1});
    CHECK(run(c, "diario busca", {"inexistente"}).message.find("Nada no diário") != std::string::npos);

    // The list of the panel, filtered, and the quick reading at the first word found.
    Screen s(space.ws, 100, 30);
    s.app.go("=030");
    s.press({"b"}).type("relogio").press({"enter"});
    CHECK(s.shows("ENCONTRADAS"));
    CHECK(s.shows("Sobre o tempo"));
    CHECK(!s.shows("página do dia"));
    s.press({"esc"});
    CHECK(s.shows("página do dia"));
}

TEST(trecho_levado_ao_projeto) {
    Space space;
    two_projects(space);
    Context c{space.ws, "", false};
    run(c, "diario hoje", {});
    const std::string page = space.ws.root() + "/Diarium/2027/2027-03-22.org";
    files::write_atomic(page, files::read(page) +
                                  "Reunião na quarta.\n\n* Para lembrar\nO relógio de [cite:@lamport1978] ordena.\n\n"
                                  "* Poema\n#+BEGIN_VERSE\nQuem fala primeiro\nno fio\n#+END_VERSE\n");
    // A section: the note is born private in the Acervo, reading the bibliography of the project. Since 0.18.0 the
    // person confirms, and the way back between the two exists because it was asked for (DIA-004).
    const Result r = run(c, "diario leva", {"2027-03-22.org", "tcc"},
                         {{"secao", "para lembrar"}, {"confirmar", ""}, {"vinculo", ""}});
    EQUAL(r.json.str("nota"), std::string("para-lembrar"));
    const std::string note = files::read(space.ws.project_path("tcc") + "/Notae/Acervo/para-lembrar.org");
    CHECK(note.find("#+TITLE: Para lembrar\n#+STUDIUM_DIARIO: 2027/2027-03-22.org\n") != std::string::npos);
    CHECK(note.find("#+BIBLIOGRAPHY: ../../Bibliotheca/referencias.bib") != std::string::npos);
    CHECK(note.find("#+STUDIUM_VISIBILITY: private") != std::string::npos);
    CHECK(note.find("[cite:@lamport1978]") != std::string::npos);
    CHECK(note.find("Reunião") == std::string::npos);
    CHECK(note.find("#+STUDIUM_FORMATO") == std::string::npos);  // the diary's own lines stay in the diary
    // The way back: a line of the header of the entry, before the text, which stays as it was.
    const std::string after = files::read(page);
    CHECK(after.find("#+STUDIUM_LEVADO: tcc/para-lembrar\n\nReunião") != std::string::npos);
    EQUAL(diarium::taken(after).size(), size_t{1});
    EQUAL(diarium::taken(after)[0], std::string("tcc/para-lembrar"));

    // Lines cut from the middle of a poem: the note gets the block whole.
    const auto lines = text::lines(after);
    int verse = 0;
    for (size_t i = 0; i < lines.size(); ++i)
        if (lines[i] == "#+BEGIN_VERSE") verse = static_cast<int>(i) + 1;
    CHECK(verse > 0);
    run(c, "diario leva", {"2027-03-22.org", "livro"},
        {{"linhas", std::to_string(verse) + "-" + std::to_string(verse + 1)},
         {"titulo", "Fio"},
         {"tipo", "ensaio"},
         {"confirmar", ""}});
    const std::string poem = files::read(space.ws.project_path("livro") + "/Notae/Acervo/fio.org");
    CHECK(poem.find("#+BEGIN_VERSE\nQuem fala primeiro\n#+END_VERSE\n") != std::string::npos);
    CHECK(poem.find("#+BIBLIOGRAPHY") == std::string::npos);    // no citation, no bibliography
    CHECK(poem.find("#+STUDIUM_DIARIO") == std::string::npos);  // no link asked: none written
    EQUAL(diarium::taken(files::read(page)).size(), size_t{1});

    // What cannot be done says why, and changes nothing.
    const std::string before = files::read(page);
    for (const auto& [words, options] :
         std::vector<std::pair<std::vector<std::string>, std::map<std::string, std::string, std::less<>>>>{
             {{"2027-03-22.org", "nenhum"}, {}},
             {{"2027-03-22.org", "tcc"}, {{"secao", "Inexistente"}}},
             {{"2027-03-22.org", "tcc"}, {{"linhas", "0-3"}}},
             {{"2027-03-22.org", "tcc"}, {{"linhas", "9-2"}}},
             {{"2027-03-23.org", "tcc"}, {}}}) {
        bool failed = false;
        try {
            run(c, "diario leva", words, options);
        } catch (const Error&) {
            failed = true;
        }
        CHECK(failed);
    }
    EQUAL(files::read(page), before);

    // Both ways on the screens: the entry names the note, the note names the entry.
    Screen s(space.ws, 100, 30);
    s.app.go("diario-entrada/2027/2027-03-22.org");
    EQUAL(s.code(), 35);
    CHECK(s.shows("Levada para"));
    CHECK(s.shows("tcc: Para lembrar"));
    s.press({"N"});
    EQUAL(s.code(), 122);
    CHECK(s.shows("Do Diarium"));
    CHECK(s.shows("22/03/2027"));
    s.press({"D"});
    EQUAL(s.code(), 35);
    s.press({"L"});
    EQUAL(s.code(), 33);
    CHECK(s.shows("LEVAR AO PROJETO"));
    CHECK(s.shows("entrada inteira"));
    s.press({"tab", "right"});
    CHECK(s.shows("Para lembrar"));
    s.press({"esc"});
    EQUAL(s.code(), 35);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
