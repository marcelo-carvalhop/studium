// The interface driven by keys, without a terminal. The reference screens are in tests/telas;
// after an intended change, rewrite them with: ATUALIZAR=1 build/tests/test_panels referencia
#include <poll.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <set>
#include <thread>

#include "base/json.hpp"
#include "check.hpp"
#include "core/memoria.hpp"
#include "fixture.hpp"

using namespace studium;
using fixture::Screen;
using fixture::Space;

TEST(primeira_configuracao) {
    fixture::Temporary t;
    Screen s(Workspace(t.path + "/Novo"), 100, 30);
    EQUAL(s.code(), 21);
    s.type("Marina").press({"tab"}).type("Universidade").press({"ctrl+s"});
    EQUAL(s.code(), 0);
    const Workspace w(t.path + "/Novo");
    EQUAL(w.setting("author"), std::string("Marina"));
    EQUAL(w.setting("institution"), std::string("Universidade"));
}

TEST(inicio_e_novo_projeto) {
    Space space;
    Screen s(space.ws, 120, 38);
    EQUAL(s.code(), 0);
    s.press({"3", "a", "/"});  // project keys do nothing here
    EQUAL(s.code(), 0);
    s.press({"n"});
    EQUAL(s.code(), 1);
    s.press({"ctrl+s"});
    CHECK(s.shows("Título: obrigatório."));
    CHECK(!s.shows("Natureza") && !s.shows("Citação"));
    s.type("TCC — CAN FD");
    CHECK(s.shows("tcc-can-fd"));
    for (int i = 0; i < 12; ++i) s.press({"tab"});  // to the delivery, past institution, department and course
    s.type("30 set");
    CHECK(s.shows("30/09/2027, quinta-feira"));
    CHECK(s.shows("CRONOGRAMA PROPOSTO"));
    s.press({"ctrl+s"});
    EQUAL(s.code(), 100);
    EQUAL(s.app.session().id(), std::string("tcc-can-fd"));
    CHECK(s.app.session().delivery() == Date::from(2027, 9, 30));
    EQUAL(s.app.session().agenda.entries().size(), size_t{5});
    CHECK(s.app.session().history.active());
    CHECK(s.app.session().project.nature.empty() && s.app.session().project.citation.empty());
    s.press({"esc"});
    EQUAL(s.code(), 0);
    CHECK(!s.app.in_project());
}

TEST(modulos_e_novo_documento) {
    Space space;
    space.simple("alpha", "Alpha");
    Screen s(space.ws, 100, 30, "alpha");
    int code = 110;
    for (const char* key : {"1", "2", "3", "4", "5", "6", "7"}) {
        s.press({key});
        EQUAL(s.code(), code);
        code += 10;
    }
    s.press({"3", "n"});
    EQUAL(s.code(), 131);
    CHECK(s.shows("NOVO REGISTRO"));
    s.type("Teste CAN FD").press({"ctrl+s"});
    EQUAL(s.code(), 132);
    CHECK(files::is_file(space.ws.project_path("alpha") + "/Investigatio/experimentos/exp01.org"));
    s.press({"q"});
    EQUAL(s.code(), 130);
    s.press({"enter"});
    CHECK(s.shows("Teste CAN FD"));
    s.press({"q"});
    s.press({"0"});
    EQUAL(s.code(), 100);
}

TEST(busca_restrita_ao_projeto) {
    Space space;
    space.simple("alpha", "Alpha");
    space.simple("beta", "Beta");
    space.ws.new_document("alpha", "CAN FD");
    space.ws.new_document("beta", "CAN FD confidencial");
    Screen s(space.ws, 120, 38, "alpha");
    s.press({"/"}).type("can fd");
    CHECK(s.shows("Notae/can-fd.org"));
    CHECK(!s.shows("confidencial"));
    s.press({"enter", "enter"});
    EQUAL(s.code(), 125);
    s.press({"q", "q", "q"});
    EQUAL(s.code(), 0);
    s.app.go("beta");
    s.app.frame();
    EQUAL(s.app.session().id(), std::string("beta"));
}

TEST(caminhos_externos_recusados) {
    Space space;
    space.simple("alpha", "Alpha");
    space.simple("beta", "Beta");
    Screen s(space.ws, 100, 30, "alpha");
    for (const char* address : {"alpha/../beta/projeto.org", "alpha//etc/passwd", "alpha/project.json",
                                "alpha/.git/config", "../beta/projeto.org"})
        THROWS(s.app.go(address));
    EQUAL(s.app.session().id(), std::string("alpha"));
}

TEST(calendario_interativo) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc");
    CHECK(s.shows("CALENDÁRIO 22/03"));
    s.press({"l", "l"});
    CHECK(s.shows("24/03/2027, quarta-feira, em 2 dias.  14:00 Reunião de orientação."));
    s.press({"]", "]", "]"});
    CHECK(s.shows("JUNHO 2027"));
    s.press({"t"}).press({"j", "n"});
    EQUAL(s.code(), 161);
    s.type("Entregar resumo 10h").press({"ctrl+s"});
    EQUAL(s.code(), 100);
    CHECK(s.shows("Entregar resumo: 29/03/2027 às 10:00, em 7 dias."));
    s.press({"enter"});
    EQUAL(s.code(), 162);
    CHECK(s.shows("Entregar resumo"));
    // What was scheduled became a version, and the version appears on the calendar.
    EQUAL(s.app.session().history.versions()[0].summary, std::string("Agenda: tarefa, Entregar resumo (29/03/2027)"));
    CHECK(s.app.session().mark(Date::from(2027, 3, 22)).versions >= 1);
}

TEST(agendamento_acompanha_o_assunto) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc/novo-agendamento");
    const auto line = [&](const std::string& label) {
        for (const std::string& l : text::lines(s.text()))
            if (l.find(label) != std::string::npos) return l;
        return std::string();
    };
    s.type("Reunião com a banca 26/03 14h");
    CHECK(line("Tipo ").find("reunião") != std::string::npos);
    CHECK(line("Data ").find("26/03/2027") != std::string::npos);
    CHECK(line("Hora ").find("14:00") != std::string::npos);
    s.press({"ctrl+s"});
    CHECK(s.shows("Reunião com a banca: 26/03/2027 às 14:00, em 4 dias."));

    s.app.go("novo-agendamento");  // what was filled by hand is left alone, and then the subject stays as typed
    s.type("Relatório de 30/06")
        .press({"tab", "tab", "ctrl+u"})
        .type("12/04")
        .press({"tab", "tab", "tab"})
        .type("!")
        .press({"backspace", "ctrl+s"});
    CHECK(s.shows("Relatório de 30/06: 12/04/2027"));
}

TEST(agenda_operacao_pendente_preserva_identidade) {
    Space space;
    space.simple();
    const auto path = space.ws.project_path("tcc") + "/Agenda/agenda.org";
    const std::string alpha = "* TODO Alfa\nSCHEDULED: <2027-03-25 qui>\n:PROPERTIES:\n:ID: alfa\n:END:\n";
    const std::string beta = "* TODO Beta\nSCHEDULED: <2027-03-24 qua>\n:PROPERTIES:\n:ID: beta\n:END:\n";
    files::write_atomic(path, alpha);
    Screen s(space.ws, 100, 30, "tcc/agenda");
    s.press({"tab", "d"});
    CHECK(s.shows("operação pendente"));
    files::write_atomic(path, beta + alpha);
    s.app.refresh();
    s.press({"enter"});
    Agenda agenda(space.ws.project_path("tcc"));
    agenda.load();
    CHECK(!agenda.find("alfa") && agenda.find("beta"));
}

TEST(leitura_rapida) {
    Space space;
    space.complete();
    Screen s(space.ws, 160, 40, "tcc/notae");
    CHECK(s.shows("LEITURA RÁPIDA"));
    CHECK(!s.shows("#+"));  // the text, as the reader shows it, without the header of the file
    files::write_new(space.ws.project_path("tcc") + "/Notae/a-vazia.org", "#+TITLE: A vazia\n");
    files::write_new(space.ws.project_path("tcc") + "/Notae/b-cheia.org", "#+TITLE: B cheia\n\nUm parágrafo.\n");
    s.app.refresh();
    s.press({"g"});
    CHECK(s.shows("Documento sem texto."));
    s.press({"G"});
    CHECK(s.shows("Um parágrafo."));  // follows the selection
}

TEST(leitor_texto_simples_e_markdown) {
    Space space;
    space.simple();
    const auto root = space.ws.project_path("tcc");
    const std::string body = "Texto com *destaque* e acentuação.\n\nSegundo parágrafo.\n";
    files::write_new(root + "/Notae/literal.txt", body);
    files::write_new(root + "/Notae/marcado.md", "# Título de teste\n\n" + body);
    for (const auto& [width, height] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen plain(space.ws, width, height, "tcc/Notae/literal.txt");
        EQUAL(plain.code(), 125);
        CHECK(plain.shows("Texto com *destaque* e acentuação."));
        CHECK(plain.shows("Segundo parágrafo."));
        Screen marked(space.ws, width, height, "tcc/Notae/marcado.md");
        EQUAL(marked.code(), 125);
        CHECK(marked.shows("Texto com destaque e acentuação."));
        CHECK(!marked.shows("*destaque*"));
        CHECK(marked.shows("Segundo parágrafo."));
    }
}

TEST(coluna_de_operacoes) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc");
    s.press({"tab"});
    CHECK(s.shows("AGENDA 1/9"));
    s.press({"d"});  // removal waits on the row
    CHECK(s.shows("d_"));
    CHECK(s.shows("1 operação pendente. Enter executa, Esc desfaz."));
    EQUAL(s.app.session().agenda.entries().size(), size_t{9});
    s.press({"esc"});
    CHECK(!s.shows("d_"));
    EQUAL(s.code(), 100);
    s.press({"g", "d", "enter"});
    EQUAL(s.app.session().agenda.entries().size(), size_t{8});
    CHECK(s.shows("Removida: Revisão bibliográfica."));
    s.press({"g", "c"});
    CHECK(s.shows("Concluída: Comprar transceptores."));
    s.press({"g", "j", "space", "space", "c"});
    CHECK(s.shows("2 operações executadas."));
    s.press(
        {"g", "space", "space", "c"});  // the first one is a note: the reason must not be hidden by the other success
    CHECK(s.shows("Usar o carimbo do controlador: uma nota não tem estado de conclusão."));
}

TEST(linha_de_comando) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc");
    s.press({":"}).type("agenda n");
    CHECK(s.shows("agenda nova <assunto> <data> [hora]"));
    s.press({"tab"}).type("Banca 28/06 14h").press({"enter"});
    CHECK(s.shows("Agendado para 28/06/2027 às 14:00: Banca."));
    EQUAL(s.code(), 162);
    s.press({"="}).type("180").press({"enter"});
    EQUAL(s.code(), 180);
    s.press({":"}).type("arbitr").press({"enter"});
    EQUAL(s.code(), 125);
    s.press({":"}).type("agenda conclui transcep").press({"enter"});  // by name, not by id
    CHECK(s.shows("Concluída: Comprar transceptores."));
    s.press({":"}).type("agenda nova Copo d'água \"para 02/04").press({"enter"});
    CHECK(s.shows("Agendado para 02/04/2027: Copo d'água \"para."));
    s.press({":"}).type("agenda conclui carimbo").press({"enter"});
    CHECK(s.shows("uma nota não tem estado de conclusão."));
    s.press({":"}).type("qualquer coisa inexistente").press({"enter"});
    CHECK(s.shows("Nada encontrado"));
    s.press({"alt+x"}).type("sair").press({"enter"});
    s.press({":"}).press({"esc"});
}

TEST(edicao_externa_vira_versao) {
    Space space;
    space.complete();
    const std::string editor = space.path + "/editor.sh";
    files::write_new(
        editor, "#!/bin/sh\nfor last; do :; done\necho 'Linha nova.' >> \"$last\"\necho \"$STUDIUM_PROJETO\" > \"" +
                    space.path + "/projeto\"\n");
    ::chmod(editor.c_str(), 0755);
    ::setenv("STUDIUM_EDITOR", editor.c_str(), 1);
    Screen s(space.ws, 120, 36, "tcc");
    const size_t before = s.app.session().history.versions().size();
    s.app.edit("Scriptorium/fundamentacao-teorica.org");
    s.app.frame();
    EQUAL(files::read(space.path + "/projeto"), std::string("tcc\n"));
    EQUAL(s.app.session().history.versions().size(), before + 1);
    EQUAL(s.app.session().history.versions()[0].files.size(), size_t{1});
    EQUAL(s.app.session().history.pending().size(), size_t{1});  // what was already waiting keeps waiting
    ::setenv("STUDIUM_EDITOR", "true", 1);
    s.app.edit("Scriptorium/fundamentacao-teorica.org");
    EQUAL(s.app.session().history.versions().size(), before + 1);
}

// A text created a moment ago has nothing to show; e opens the file itself, and the edit becomes a version.
TEST(secao_vazia_abre_no_editor) {
    Space space;
    space.complete();
    const std::string editor = space.path + "/editor.sh";
    files::write_new(editor, "#!/bin/sh\nfor last; do :; done\necho 'Primeira linha.' >> \"$last\"\n");
    ::chmod(editor.c_str(), 0755);
    ::setenv("STUDIUM_EDITOR", editor.c_str(), 1);
    Context c{space.ws, "tcc", false};
    for (const Command& k : commands())
        if (k.name == "scriptorium nova") k.run(c, Arguments{{"Considerações finais"}, {}});
    Screen s(space.ws, 100, 30, "tcc");
    s.app.go("Scriptorium/consideracoes-finais.org");
    EQUAL(s.code(), 145);
    CHECK(s.shows("Nenhum conteúdo"));
    s.press({"e"});
    ::setenv("STUDIUM_EDITOR", "true", 1);
    CHECK(files::read(space.ws.project_path("tcc") + "/Scriptorium/consideracoes-finais.org").find("Primeira linha.") !=
          std::string::npos);
    CHECK(s.app.session().history.versions()[0].summary.find("edição de") != std::string::npos);
}

// Institutional metadata stays in the ficha; the overview prioritizes the research and deadline.
TEST(ficha_com_departamento_e_curso) {
    Space space;
    space.complete();
    Screen s(space.ws, 100, 30, "tcc");
    s.press({"f"});
    EQUAL(s.code(), 103);
    for (int i = 0; i < 3; ++i) s.press({"tab"});  // from the title to the department
    s.type("Departamento de Eletrônica").press({"ctrl+s"});
    EQUAL(s.code(), 100);
    EQUAL(space.ws.project("tcc").department, std::string("Departamento de Eletrônica"));
    CHECK(files::read(space.ws.project_path("tcc") + "/project.json").find("\"department\"") != std::string::npos);
    CHECK(!s.shows("Departamento de Eletrônica"));
    CHECK(!s.shows("Natureza") && s.shows("Prazo"));
    s.press({"f"});
    EQUAL(s.code(), 103);
    CHECK(s.shows("Departamento de Eletrônica"));
    CHECK(s.shows("Curso"));
    EQUAL(space.ws.project("tcc").nature, std::string("tcc"));
    EQUAL(space.ws.project("tcc").citation, std::string("ABNT"));
}

// F6 opens the versions, over the screen where it was pressed; there, F6 registers a version. R, the documents
// changed last.
TEST(f6_abre_as_versoes) {
    Space space;
    space.complete();
    Screen s(space.ws, 100, 30, "tcc");
    s.press({"1", "F6"});
    EQUAL(s.code(), 180);
    CHECK(s.shows("a cada mudança feita pelo Studium"));
    s.press({"F6"});
    CHECK(s.shows("versao registra"));
    s.press({"esc", "R"});
    EQUAL(s.code(), 186);
    CHECK(s.shows("ALTERADOS POR ÚLTIMO"));
    s.press({"q", "q"});
    EQUAL(s.code(), 110);  // back where F6 was pressed
    s.press({"q", "R"});
    EQUAL(s.code(), 186);
}

TEST(configuracao_preserva_documentos) {
    Space space;
    space.simple();
    const std::string file = space.ws.project_path("tcc") + "/projeto.org";
    const std::string content = files::read(file);
    Screen s(space.ws, 100, 30);
    s.press({"c", "ctrl+u"}).type("Nova autora").press({"ctrl+s"});
    EQUAL(s.code(), 0);
    EQUAL(space.ws.setting("author"), std::string("Nova autora"));
    EQUAL(files::read(file), content);
    s.press({"?"});
    EQUAL(s.code(), 91);
    s.press({"?"});
    EQUAL(s.code(), 90);
    CHECK(s.shows("NA TELA STU000"));
}

TEST(ficha_altera_a_entrega_na_agenda) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc");
    s.press({"f"});
    EQUAL(s.code(), 103);
    for (int i = 0; i < 10; ++i) s.press({"tab"});  // from the title to the delivery, past the department
    s.press({"ctrl+u"}).type("15/07/2027").press({"ctrl+s"});
    CHECK(s.app.session().delivery() == Date::from(2027, 7, 15));
    CHECK(files::read(space.ws.project_path("tcc") + "/Agenda/agenda.org")
              .find("** TODO Entrega do TCC :entrega:\nDEADLINE: <2027-07-15 qui>") != std::string::npos);
}

TEST(clique_do_mouse) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc");
    const std::vector<std::string> lines = text::lines(s.text());
    for (size_t y = 0; y < lines.size(); ++y) {
        if (lines[y].find("S13") == std::string::npos) continue;
        Key click = Key::of(Key::Click);
        click.x = 2 + 4 + 5 + 1;  // Tuesday of that week
        click.y = static_cast<int>(y);
        s.app.press(click);
    }
    s.app.frame();
    CHECK(s.shows("CALENDÁRIO 30/03"));
}

// Random keys in windows of any size. Nothing may crash, and the frame must always be there.
// A name that the index knows but whose screen cannot open (a card in a project without cards) says why, once:
// found by the random keys of 0.9.0, it used to send the search after itself until the stack ran out.
TEST(nome_que_nao_abre_nao_volta_a_busca) {
    Space space;
    space.simple("tcc", "Projeto sem cartões");
    Screen s(space.ws, 100, 30, "tcc");
    s.press({":"}).type("cartao").press({"enter"});
    CHECK(s.app.depth() > 0);
    CHECK(s.code() == 100 || s.code() == 150);
    s.press({":"}).type("cartao").press({"enter"});  // and again: nothing is left half done
    CHECK(s.app.depth() > 0);
}

// STU025: the leftovers listed, P closes the workspace, L puts the cleaning on the command line and Enter runs it.
TEST(protecao_do_espaco_na_tela) {
    Space space;
    space.complete();
    const std::string notes = space.ws.project_path("tcc") + "/Notae";
    files::write_atomic(notes + "/velha.org~", "texto antigo\n");
    ::chmod(space.ws.root().c_str(), 0750);
    Screen s(space.ws, 100, 30);
    CHECK(s.shows("aberta a outros usuários"));  // said once, at the start
    s.press({"P"});
    EQUAL(s.code(), 25);
    CHECK(s.shows("0750, aberto a outros usuários"));
    CHECK(s.shows("velha.org~"));
    CHECK(s.shows("removível"));
    s.press({"P"});
    CHECK(s.shows("0700, só do dono"));
    s.press({"L"});
    CHECK(s.shows("espaco limpa --confirmar"));
    CHECK(files::is_file(notes + "/velha.org~"));  // nothing goes before Enter
    s.press({"enter"});
    CHECK(!files::exists(notes + "/velha.org~"));
    CHECK(s.shows("Nada sobrou"));
}

// Days of moving by address without a step back keep a bounded stack, and F3 still walks it down to the start.
TEST(pilha_limitada) {
    Space space;
    space.complete();
    Screen s(space.ws, 100, 30, "tcc");
    for (int i = 0; i < 400; ++i) s.app.go(i % 2 ? "=110" : "=120");
    CHECK(s.app.depth() <= 48);
    for (int i = 0; i < 60 && s.app.depth() > 1; ++i) s.press({"F3"});
    EQUAL(s.code(), 0);
}

// A longer run: TECLAS=200000 SEMENTE=7 build/tests/test_panels acaso
TEST(teclas_ao_acaso) {
    Space space;
    space.complete();
    {  // a card due today and a package, so that the keys also reach Memoria and Praesentatio with data
        Context c{space.ws, "tcc", false};
        for (const auto& cmd : commands()) {
            if (cmd.name == "memoria novo") cmd.run(c, {{"Pergunta de teste"}, {{"resposta", "Resposta"}}});
            if (cmd.name == "praesentatio novo") cmd.run(c, {{"Relatório de teste"}, {{"data", "05/04/2027"}}});
            if (cmd.name == "scriptorium nova") cmd.run(c, {{"Resumo"}, {{"formato", "resumo"}}});
        }
        // The Diarium too, outside the project: a page of the day with a citation, a poem and a note.
        Context personal{space.ws, "", false};
        for (const auto& cmd : commands()) {
            if (cmd.name == "diario hoje") cmd.run(personal, {});
            if (cmd.name == "diario nova") cmd.run(personal, {{"Barramento"}, {{"formato", "poema"}}});
            if (cmd.name == "diario nota nova") cmd.run(personal, {{"Ligar para a editora", "25/03"}, {}});
        }
        // An entry taken to the project, so that both ways of the link are on screens the keys reach.
        for (const auto& cmd : commands())
            if (cmd.name == "diario leva")
                cmd.run(personal, {{"2027-03-22-barramento.org", "tcc"}, {{"confirmar", ""}, {"vinculo", ""}}});
    }
    const char* names[] = {"up",      "down",      "left",   "right",  "enter",  "enter",  "esc",      "tab",
                           "backtab", "backspace", "delete", "home",   "end",    "pageup", "pagedown", "F1",
                           "F2",      "F3",        "F4",     "F5",     "F6",     "F7",     "F8",       "F9",
                           "F10",     "ctrl+s",    "ctrl+a", "ctrl+e", "ctrl+k", "ctrl+u", "ctrl+w",   "ctrl+n",
                           "ctrl+p",  "ctrl+g",    "alt+x",  "alt+b",  "alt+f",  "space",  ":",        "/",
                           "=",       "?",         "[",      "]",      "{",      "}"};
    unsigned state = std::getenv("SEMENTE") ? static_cast<unsigned>(std::atoi(std::getenv("SEMENTE"))) : 42;
    const auto random = [&](unsigned n) {
        state = state * 1664525u + 1013904223u;
        return (state >> 12) % n;
    };
    const int total = std::getenv("TECLAS") ? std::atoi(std::getenv("TECLAS")) : 6000;
    Screen s(space.ws, 120, 36, "tcc");
    std::set<int> visited;
    for (int i = 0; i < total; ++i) {
        if (random(60) == 0) s.app.resize(static_cast<int>(20 + random(200)), static_cast<int>(5 + random(70)));
        if (random(3) == 0) {
            const auto all = text::split(
                "a b c d e f g h i j k l m n o p q r s t u v w x y z G N D A E M S F T C B L P X I O H ç ã 0 1 2 3 4 5 6 "
                "7 8 9 + - . /",
                ' ');
            s.app.press(Key::parse(all[random(static_cast<unsigned>(all.size()))]));
        } else if (random(25) == 0) {
            Key click = Key::of(Key::Click);
            click.x = static_cast<int>(random(200));
            click.y = static_cast<int>(random(60));
            s.app.press(click);
        } else {
            s.app.press(Key::parse(names[random(std::size(names))]));
        }
        const Canvas& frame = s.app.frame();
        if (frame.width() >= 72 && frame.height() >= 20 && frame.at(2, frame.height() - 3).text() != "C") {
            check::fail("teclas_ao_acaso", i, "a linha de comando sumiu");
            break;
        }
        if (s.app.depth() == 0) {
            check::fail("teclas_ao_acaso", i, "nenhum painel");
            break;
        }
        visited.insert(s.code());
    }
    std::string codes;
    for (const int code : visited) codes += " " + std::to_string(code);
    std::printf("        %zu painéis visitados:%s\n", visited.size(), codes.c_str());
}

// Compares a screen with its reference in tests/telas, or writes the reference with ATUALIZAR=1. A difference is
// reported with the file, the line and both texts, so a failure on another machine says what changed.
void reference(const std::string& name, std::string shown, const std::string& temporary) {
    for (size_t at; !temporary.empty() && (at = shown.find(temporary)) != std::string::npos;)
        shown.replace(at, temporary.size(), "/tmp/studium-teste-XXXXXX");
    const std::string file = std::string(STUDIUM_SOURCE) + "/tests/telas/" + name + ".txt";
    if (std::getenv("ATUALIZAR")) {
        files::make_directories(files::parent(file));
        files::write_atomic(file, shown);
        return;
    }
    const std::string expected = files::read(file);
    if (shown == expected) return;
    const auto got = text::lines(shown), want = text::lines(expected);
    for (size_t i = 0; i < std::max(got.size(), want.size()); ++i) {
        const std::string g = i < got.size() ? got[i] : "", w = i < want.size() ? want[i] : "";
        if (g != w) {
            check::fail(file.c_str(), static_cast<int>(i + 1),
                        "a tela mudou\n        esperado: " + w + "\n        obtido:   " + g);
            return;
        }
    }
}

// F1: the keys, fields and commands of the screen (STU091); Enter takes a command to the command line of that
// screen, nothing runs; F1 again is the whole reference.
TEST(ajuda_da_tela_e_colunas_explicadas) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc");
    s.app.go("tcc/exemplaria");
    EQUAL(s.code(), 185);
    s.press({"right"});
    CHECK(s.shows("Exemplar: id/versão/adaptador"));
    s.press({"left", "F1"});
    EQUAL(s.code(), 91);
    CHECK(s.shows("COMANDOS DESTA TELA") && s.shows("scriptorium exemplaria lista"));
    s.press({"tab", "F8"});  // the keys and fields scroll in their own zone
    CHECK(s.shows("CAMPOS E COLUNAS") && s.shows("última prova sintética"));
    s.press({"tab", "j", "enter"});
    EQUAL(s.code(), 185);
    CHECK(s.shows("scriptorium exemplaria instala"));
    s.press({"esc"});
    s.app.go("tcc/ficha");
    s.press({"F1"});
    CHECK(s.code() == 91 && s.shows("CAMPOS E COLUNAS"));
    s.press({"F1"});
    EQUAL(s.code(), 90);
    CHECK(s.shows("NA TELA STU103"));
    s.press({"F3", "F3"});
    EQUAL(s.code(), 103);
}

TEST(referencia_das_telas) {
    Space space;
    const fixture::Programs programs(space.path);
    space.complete();
    const struct {
        const char* name;
        const char* address;
        int w, h;
        std::vector<const char*> keys;
    } screens[] = {
        {"000", "=000", 100, 30, {}},
        {"001", "=001", 100, 30, {}},
        {"020", "=020", 100, 30, {}},
        {"090", "=090", 120, 36, {}},
        {"091-80", "tcc/exemplaria", 80, 24, {"F1"}},
        {"091-100", "tcc/composicao", 100, 30, {"F1"}},
        {"091-120", "tcc/composicao", 120, 36, {"F1"}},
        {"100", "tcc", 100, 30, {}},
        {"100-pequena", "tcc", 80, 24, {}},
        {"100-grande", "tcc", 160, 48, {"tab"}},
        {"102", "tcc/contribuicoes", 100, 30, {}},
        {"103", "tcc/ficha", 100, 30, {}},
        {"108", "tcc/papeis", 80, 24, {}},
        {"110", "tcc/bibliotheca", 100, 30, {}},
        {"140", "tcc/scriptorium", 100, 30, {}},
        {"141", "tcc/secao-nova", 100, 30, {}},
        {"144", "tcc/transcricao/Scriptorium/fundamentacao-teorica.org", 100, 30, {}},
        {"145", "tcc/Scriptorium/fundamentacao-teorica.org", 100, 30, {}},
        {"160", "tcc/agenda", 120, 36, {}},
        {"161", "tcc/novo-agendamento", 100, 30, {}},
        {"162", "tcc/dia/2027-03-19", 100, 30, {}},
        {"164", "tcc/cronograma", 100, 30, {}},
        {"165", "tcc/semana", 100, 30, {}},
        {"180", "tcc/versoes", 100, 30, {}},
        {"190", "tcc/busca/prioridade", 100, 30, {}},
        {"comando", "tcc", 100, 30, {":", "a", "g", "e"}},
    };
    for (const auto& item : screens) {
        Screen s(space.ws, item.w, item.h);
        if (text::starts_with(item.address, "tcc")) s.app.go("tcc");
        s.app.go(item.address);
        s.app.frame();
        for (const char* k : item.keys) s.press({k});
        reference(item.name, s.text(), space.path);
    }
}

TEST(referencia_bibliotheca) {
    Space space;
    const fixture::Programs programs(space.path);
    space.simple();
    files::write_new(space.path + "/fonte.txt", "Fonte sintética de teste.");
    Context c{space.ws, "tcc", false};
    Arguments a;
    a.words = {"Estudo experimental de CAN FD"};
    a.options = {{"chave", "exemplo"},   {"arquivo", space.path + "/fonte.txt"}, {"autor", "Duarte, Marina"},
                 {"data", "2027-03-22"}, {"etiquetas", "metodologia, CAN FD"},   {"doi", "10.0000/exemplo"}};
    for (const auto& cmd : commands())
        if (cmd.name == "referencia nova") {
            cmd.run(c, a);
            break;
        }
    const std::vector<std::pair<std::string, std::string>> screens = {
        {"110-bibliotheca", "tcc/bibliotheca"},      {"111", "tcc/referencia-nova"},
        {"112", "tcc/referencia/exemplo"},           {"113", "tcc/referencia-alterar/exemplo"},
        {"114", "tcc/referencia-historico/exemplo"}, {"116", "tcc/referencia-estilos"},
        {"117", "tcc/referencia-auditoria"}};
    for (const auto& [name, address] : screens) {
        Screen screen(space.ws, 100, 30, address);
        reference(name, screen.text(), space.path);
    }
}

TEST(referencia_notae) {
    Space space;
    const fixture::Programs programs(space.path);
    space.simple();
    Context c{space.ws, "tcc", false};
    Arguments a;
    a.words = {"Nota de método"};
    a.options = {{"id", "metodo"}, {"tipo", "tecnica"}, {"etiquetas", "CAN, método"}};
    for (const auto& cmd : commands())
        if (cmd.name == "notae nova") {
            cmd.run(c, a);
            break;
        }
    space.touch("Proiecta/tcc/Notae/Acervo/metodo.org", "2027-03-22T13:42");
    a.words = {"metodo", "Revisar método"};
    a.options = {{"data", "2027-04-01"}, {"prazo", "sim"}};
    for (const auto& cmd : commands())
        if (cmd.name == "notae tarefa") {
            cmd.run(c, a);
            break;
        }
    const std::vector<std::pair<std::string, std::string>> screens = {{"120", "tcc/notae"},
                                                                      {"121", "tcc/nota-nova"},
                                                                      {"122", "tcc/nota-ficha/metodo"},
                                                                      {"123", "tcc/nota-alterar/metodo"},
                                                                      {"124", "tcc/nota-historico"},
                                                                      {"126", "tcc/nota-tarefas"},
                                                                      {"127", "tcc/nota-vinculos/metodo"}};
    for (const auto& [name, address] : screens) {
        Screen screen(space.ws, 100, 30, address);
        reference(name, screen.text(), space.path);
    }
    files::write_atomic(space.ws.project_path("tcc") + "/Notae/Acervo/metodo.org",
                        "#+TITLE: Nota de método\n\nA calibração precede as medidas.\n");
    for (int width : {80, 100, 120}) {
        Screen screen(space.ws, width, width == 80 ? 24 : width == 100 ? 30 : 36, "tcc/nota-promocao/metodo");
        reference("128-" + std::to_string(width), screen.text(), space.path);
    }
}

TEST(referencia_edicoes_congeladas) {
    Space space;
    space.simple();
    const auto root = space.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/introducao.org", "#+TITLE: Introdução\n\nTexto conferido.\n");
    Context c{space.ws, "tcc", false};
    for (const auto& cmd : commands()) {
        if (cmd.name == "scriptorium compoe")
            cmd.run(c, Arguments{{"Scriptorium/introducao.org"}, {{"acao", "incluir"}}});
    }
    for (const auto& cmd : commands()) {
        if (cmd.name == "scriptorium edicao congela") {
            cmd.run(c, Arguments{{"entrega-01"}, {{"formato", "org"}}});
            break;
        }
    }
    for (int width : {80, 100, 120}) {
        Screen screen(space.ws, width, width == 80 ? 24 : width == 100 ? 30 : 36, "tcc/composicao");
        screen.press({"Z"});
        EQUAL(screen.code(), 184);
        CHECK(screen.shows("entrega-01"));
        reference("184-" + std::to_string(width), screen.text(), space.path);
        screen.press({"n"});
        CHECK(screen.shows("scriptorium edicao congela"));
        screen.press({"esc"});
    }
}

TEST(referencia_exemplaria) {
    Space space;
    space.simple();
    Context c{space.ws, "tcc", false};
    for (const auto& cmd : commands())
        if (cmd.name == "scriptorium exemplaria instala") cmd.run(c, Arguments{{"generico"}, {}});
    for (int width : {80, 100, 120}) {
        Screen screen(space.ws, width, width == 80 ? 24 : width == 100 ? 30 : 36, "tcc/composicao");
        screen.press({"Y"});
        EQUAL(screen.code(), 185);
        CHECK(screen.shows("generico/1/padrao"));
        reference("185-" + std::to_string(width), screen.text(), space.path);
    }
}

TEST(referencia_investigatio_scriptorium) {
    Space space;
    const fixture::Programs programs(space.path);
    space.simple();
    Context c{space.ws, "tcc", false};
    auto run = [&](std::string_view name, Arguments a) {
        for (auto& cmd : commands())
            if (cmd.name == name) {
                cmd.run(c, a);
                return;
            }
        throw Error("Comando ausente.");
    };
    run("investigatio objetivo novo", {{"Caracterizar desvio"}, {}});
    run("investigatio hipotese nova", {{"O desvio permanece limitado"}, {{"objetivo", "O01"}}});
    run("investigatio experimento novo", {{"Medição CAN FD"}, {{"hipotese", "H01"}, {"prazo", "2027-04-15"}}});
    run("investigatio diario registra",
        {{"Revisar a calibração do instrumento"}, {{"experimento", "EXP01"}, {"anomalia", "sim"}}});
    auto root = space.ws.project_path("tcc");
    files::write_new(
        root + "/Investigatio/experimentos/exp01/resultados.json",
        R"JSON({"metricas":[{"metrica":"desvio (ms)","media":2.4,"desvio_padrao":0.3,"mediana":2.3,"iqr":0.4,"p_valor":0.08,"distribuicao":[1,2,4,7,6,4,2,1]}]})JSON");
    files::write_new(root + "/Investigatio/experimentos/exp01/grafico.svg", "<svg viewBox='0 0 900 600'></svg>");
    files::write_new(space.path + "/fonte.txt", "Fonte sintética.");
    run("referencia nova",
        {{"Relógios lógicos"},
         {{"chave", "silva2024"}, {"arquivo", space.path + "/fonte.txt"}, {"author", "Silva, Ana"}, {"date", "2024"}}});
    run("scriptorium novas", {{"Introdução", "Resultados"}, {}});
    run("scriptorium compoe", {{"Scriptorium/resultados.org"}, {{"acao", "incluir"}}});
    const std::vector<std::pair<std::string, std::string>> screens = {
        {"130", "tcc/investigatio"},         {"131", "tcc/experimento-novo"},    {"132", "tcc/experimento/EXP01"},
        {"135", "tcc/diario-cientifico"},    {"142", "tcc/bibliotecas-redacao"}, {"143", "tcc/composicao"},
        {"146", "tcc/exportacao-manuscrito"}};
    for (auto& [name, address] : screens)
        for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
            ::setenv("NO_COLOR", "1", 1);
            Screen s(space.ws, w, h, address);
            auto shown = s.text();
            ::unsetenv("NO_COLOR");
            reference(name + "-" + std::to_string(w), shown, space.path);
        }
    run("projeto coautoria", {{"Joana Lima"}, {}});
    run("projeto coautoria", {{"Pedro Azevedo"}, {}});
    run("scriptorium autoria define", {{"Joana Lima", "Marina Duarte"}, {}});
    for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        ::setenv("NO_COLOR", "1", 1);
        Screen s(space.ws, w, h, "tcc/autoria-editorial");
        auto shown = s.text();
        ::unsetenv("NO_COLOR");
        reference("148-" + std::to_string(w), shown, space.path);
    }
    run("scriptorium composicao ficha", {{},
                                         {{"idioma", "pt-BR"},
                                          {"resumo", "Estudo de redes distribuídas."},
                                          {"palavras-chave", "CAN FD; sincronização"},
                                          {"objetivo", "Preparar artigo"},
                                          {"meta", "4200"}}});
    for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen s(space.ws, w, h, "tcc/ficha-editorial");
        reference("149-" + std::to_string(w), s.text(), space.path);
    }
}

// Memoria and Praesentatio, as the person meets them: cards waiting, a session, a package with its audit.
TEST(referencia_memoria_praesentatio) {
    Space space;
    const fixture::Programs programs(space.path);
    space.simple();
    Context c{space.ws, "tcc", false};
    auto run = [&](std::string_view name, Arguments a) {
        for (auto& cmd : commands())
            if (cmd.name == name) {
                cmd.run(c, a);
                return;
            }
        throw Error("Comando ausente.");
    };
    const std::string root = space.ws.project_path("tcc");
    run("investigatio objetivo novo", {{"Caracterizar o desvio"}, {}});
    run("investigatio hipotese nova", {{"O desvio permanece limitado"}, {{"objetivo", "O01"}}});
    run("memoria novo", {{"Qual a taxa nominal do CAN clássico?"},
                         {{"resposta", "Até 1 Mbit/s, em redes de até 40 m."}, {"origem", "Notae/can.org"}}});
    run("memoria novo", {{"Derive o atraso de propagação"}, {{"resposta", "t = d / v"}, {"tipo", "exercicio"}}});
    run("memoria novo", {{"O que define a prioridade no barramento?"}, {{"resposta", "O identificador."}}});
    fixture::clock("2027-03-15T10:00");
    for (const memoria::Card& card : memoria::load(root).cards)
        if (card.kind == memoria::Kind::Exercise) memoria::grade(root, card, 3, Moment::now().date);
    fixture::clock("2027-03-22T13:42");
    run("praesentatio novo", {{"Relatório parcial"}, {{"destino", "orientador"}, {"data", "05/04/2027"}}});
    run("praesentatio inclui", {{"relatorio-parcial", "H01"}, {}});
    const std::vector<std::pair<std::string, std::string>> screens = {
        {"150", "tcc/memoria"},      {"151", "tcc/cartao-novo"}, {"154", "tcc/revisao"}, {"155", "tcc/cartao"},
        {"170", "tcc/praesentatio"}, {"171", "tcc/pacote-novo"}, {"172", "tcc/pacote"},  {"175", "tcc/previa"}};
    for (auto& [name, address] : screens)
        for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
            ::setenv("NO_COLOR", "1", 1);
            Screen s(space.ws, w, h, address);
            auto shown = s.text();
            ::unsetenv("NO_COLOR");
            reference(name + "-" + std::to_string(w), shown, space.path);
        }
}

// Tutela: the operations (an orphan run, an interrupted operation, the runs that ended, the backups) and the
// diagnosis of a machine with only Git and gzip, then with the audit of the space. What depends on
// the machine itself (the compiler, the free space) is masked; the rest is the same everywhere.
TEST(referencia_tutela) {
    Space space;
    const fixture::Programs programs(space.path);
    space.simple();
    Context c{space.ws, "tcc", false};
    auto run = [&](std::string_view name, Arguments a) {
        for (auto& cmd : commands())
            if (cmd.name == name) {
                cmd.run(c, a);
                return;
            }
        throw Error("Comando ausente.");
    };
    run("investigatio objetivo novo", {{"Caracterizar desvio"}, {}});
    run("investigatio hipotese nova", {{"O desvio permanece limitado"}, {{"objetivo", "O01"}}});
    run("investigatio experimento novo", {{"Medição CAN FD"}, {{"hipotese", "H01"}}});
    run("investigatio experimento novo", {{"Calibração do instrumento"}, {{"hipotese", "H01"}}});
    const std::string root = space.ws.project_path("tcc");
    const auto plant = [&](const std::string& experiment, const std::string& token, Json state, bool reserved) {
        const std::string folder = root + "/Investigatio/experimentos/" + experiment;
        files::make_directories(folder + "/execucoes/" + token);
        files::write_new(folder + "/execucoes/" + token + "/estado.json", state.dump() + "\n");
        if (!reserved) files::write_new(folder + "/execucoes/" + token + "/execucao.log", "saída\n");
        if (reserved) files::write_atomic(folder + "/.execucao", token + "\n");
    };
    plant("exp01", "run01",
          Json::object()
              .set("estado", "executado")
              .set("perfil", "isolado")
              .set("inicio", "2027-03-19T10:02:11-03:00")
              .set("fim", "2027-03-19T10:03:40-03:00")
              .set("codigo", 0),
          false);
    plant("exp01", "run02",
          Json::object()
              .set("estado", "falhou")
              .set("perfil", "isolado")
              .set("inicio", "2027-03-21T16:20:00-03:00")
              .set("fim", "2027-03-21T16:20:09-03:00")
              .set("codigo", 2),
          false);
    const pid_t child = ::fork();
    if (child == 0) ::_exit(0);
    ::waitpid(child, nullptr, 0);
    plant("exp02", "run01",
          Json::object()
              .set("estado", "executando")
              .set("perfil", "local")
              .set("inicio", "2027-03-22T09:15:00-03:00")
              .set("processo", static_cast<long long>(child))
              .set("inicio_processo", "1"),
          true);
    // An operation interrupted before it moved anything, with an identifier that does not change.
    files::make_directories(space.ws.root() + "/.studium/transacoes");
    files::write_new(space.ws.root() + "/.studium/transacoes/20270321-221500-4242-1.json",
                     "{\"formato\": 1, \"id\": \"20270321-221500-4242-1\", \"operacao\": \"Bibliotheca: importação de "
                     "2 referências\", \"escopo\": \"tcc\", \"estado\": \"preparando\", \"inicio\": "
                     "\"2027-03-21T22:15:00\", \"alvos\": []}\n");
    // Two backups: one where it was written, one that left its disk.
    files::make_directories(space.path + "/disco");
    const std::string kept = space.path + "/disco/studium-backup-20270318-221500.tar.gz";
    files::write_new(kept, std::string(4096, 'b'));
    Json made = Json::array();
    made.push(Json::object()
                  .set("arquivo", kept)
                  .set("criado", "2027-03-18T22:15:00-03:00")
                  .set("bytes", 4096)
                  .set("sha256", "0")
                  .set("cifrado", true));
    made.push(Json::object()
                  .set("arquivo", space.path + "/pendrive/studium-backup-20270301-090000.tar.gz")
                  .set("criado", "2027-03-01T09:00:00-03:00")
                  .set("bytes", 2048)
                  .set("sha256", "0")
                  .set("cifrado", false));
    files::write_new(
        space.ws.root() + "/.studium/backups.json",
        Json::object().set("formato", "studium-backups").set("versao_formato", 1).set("backups", made).dump());
    for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        ::setenv("NO_COLOR", "1", 1);
        Screen s(space.ws, w, h, "operacoes");
        const std::string shown = s.text();
        ::unsetenv("NO_COLOR");
        reference("010-" + std::to_string(w), shown, space.path);
    }
    // The diagnosis: a terminal and a PATH chosen here, and the two lines that only the machine knows, masked.
    const auto mask = [](const std::string& screen) {
        std::vector<std::string> lines = text::lines(screen);
        for (std::string& l : lines)
            for (const std::string name : {"Compilado com", "Espaço livre"})
                if (const size_t at = l.find(name); at != std::string::npos)
                    if (const size_t value = l.find_first_not_of(' ', at + name.size()); value != std::string::npos)
                        l = l.substr(0, value) + "(varia com a máquina)";
        return text::join(lines, "\n") + "\n";
    };
    const fixture::OnlyPrograms only(space.path + "/programas-fixos",
                                     {{"git", "git version 2.43.0"}, {"gzip", "gzip 1.12"}});
    ::setenv("TERM", "xterm-256color", 1);
    ::setenv("LANG", "C.UTF-8", 1);
    ::unsetenv("LC_ALL");
    ::unsetenv("LC_CTYPE");
    for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        ::setenv("NO_COLOR", "1", 1);
        Screen s(space.ws, w, h, "diagnostico");
        const std::string first = mask(s.text());
        s.press({"i"});
        const std::string audited = mask(s.text());
        ::unsetenv("NO_COLOR");
        reference("027-" + std::to_string(w), first, space.path);
        reference("027-integridade-" + std::to_string(w), audited, space.path);
    }
}

TEST(referencia_diarium_e_composicao_final) {
    Space space;
    const fixture::Programs programs(space.path);
    space.simple_legacy();
    Context c{space.ws, "tcc", false};
    auto run = [&](std::string_view name, Arguments a) {
        for (auto& cmd : commands())
            if (cmd.name == name) {
                cmd.run(c, a);
                return;
            }
        throw Error("Comando ausente.");
    };
    const std::string root = space.ws.project_path("tcc");
    files::write_atomic(root + "/Bibliotheca/referencias.bib",
                        "@article{lamport1978,\n  author = {Lamport, Leslie},\n  title = {Time, Clocks, and the "
                        "Ordering of Events in a Distributed System},\n  year = {1978}\n}\n");
    run("diario nova", {{}, {{"data", "ontem"}}});
    run("diario hoje", {});
    files::write_atomic(space.ws.root() + "/Diarium/2027/2027-03-22.org",
                        files::read(space.ws.root() + "/Diarium/2027/2027-03-22.org") +
                            "Reli Lamport no trem e pensei no relógio do barramento.\n\n* Ideias soltas\n"
                            "- O tempo lógico serve ao capítulo dois.\n");
    run("diario insere", {{"22/03/2027", "tcc/@lamport1978"}, {}});
    run("diario nova", {{"Canção do exílio"}, {{"formato", "poema"}, {"etiquetas", "poesia"}}});
    run("diario nota nova", {{"Ligar para a editora", "25/03", "14h"}, {}});
    run("scriptorium nova", {{"Resumo"}, {{"formato", "resumo"}}});
    run("scriptorium nova", {{"Introdução"}, {{"formato", "capitulo"}}});
    run("scriptorium nova", {{"Conclusão"}, {{"formato", "conclusao"}}});
    run("scriptorium estado", {{"Scriptorium/introducao.org", "pronto"}, {}});
    run("scriptorium compoe", {{"Scriptorium/conclusao.org"}, {{"acao", "excluir"}}});
    const std::vector<std::pair<std::string, std::string>> screens = {{"030", "diario"},
                                                                      {"031", "diario-nova"},
                                                                      {"032", "diario-materiais/22/03/2027"},
                                                                      {"035", "diario-entrada"},
                                                                      {"036", "agenda-pessoal"},
                                                                      {"140-formatos", "tcc/scriptorium"},
                                                                      {"143-final", "tcc/composicao"}};
    for (auto& [name, address] : screens)
        for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
            ::setenv("NO_COLOR", "1", 1);
            Screen s(space.ws, w, h);
            s.app.go(address);
            auto shown = s.text();
            ::unsetenv("NO_COLOR");
            reference(name + "-" + std::to_string(w), shown, space.path);
        }
}

TEST(referencia_compositio_grupos) {
    Space space;
    space.simple();
    Context c{space.ws, "tcc", false};
    const auto run = [&](std::string_view name, Arguments a) {
        for (const auto& command : commands())
            if (command.name == name) {
                command.run(c, a);
                return;
            }
        throw Error("Comando ausente.");
    };
    const auto root = space.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/estimativa.org", "#+TITLE: Estimativa de latência\n\nMedidas da bancada.\n");
    files::write_new(root + "/Scriptorium/limites.org", "#+TITLE: Limites experimentais\n\nHipóteses de teste.\n");
    run("scriptorium composicao tipo", {{"monografia"}, {}});
    run("scriptorium composicao grupo", {{"Método experimental"}, {{"id", "metodo"}, {"papel", "capitulo"}}});
    run("scriptorium compoe", {{"Scriptorium/estimativa.org"}, {{"acao", "incluir"}, {"pai", "grupo:metodo"}}});
    run("scriptorium estado", {{"Scriptorium/estimativa.org", "pronto"}, {}});
    for (const auto* symbols : {"auto", "ascii"}) {
        space.ws.configure({{"simbolos", symbols}});
        for (auto [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
            ::setenv("NO_COLOR", "1", 1);
            Screen sc(space.ws, w, h, "tcc/composicao");
            const auto shown = sc.text();
            ::unsetenv("NO_COLOR");
            reference("143-grupos-" + std::string(symbols) + "-" + std::to_string(w), shown, space.path);
        }
    }
    use_ascii_glyphs(false);
}

TEST(terminal_real) {
    // First frame, one key, exit: the terminal must come back exactly as it was.
    Space space;
    space.simple();
    const auto visit = [&](const char* address, const char* mark, const char* keys) {
        winsize size{36, 120, 0, 0};
        int fd = -1;
        const pid_t pid = ::forkpty(&fd, nullptr, nullptr, &size);
        if (pid == 0) {
            ::setenv("TERM", "xterm-256color", 1);
            ::setenv("LANG", "C.UTF-8", 1);
            ::execl(STUDIUM_BINARY, "studium", "--root", space.ws.root().c_str(), address, static_cast<char*>(nullptr));
            ::_exit(127);
        }
        std::string out;
        const auto until = [&](std::string_view wanted) {
            const auto start = std::chrono::steady_clock::now();
            while (out.find(wanted) == std::string::npos &&
                   std::chrono::steady_clock::now() - start < std::chrono::seconds(5)) {
                pollfd p{fd, POLLIN, 0};
                if (::poll(&p, 1, 200) <= 0) continue;
                char b[65536];
                const ssize_t n = ::read(fd, b, sizeof b);
                if (n <= 0) break;
                out.append(b, static_cast<size_t>(n));
            }
            return out.find(wanted) != std::string::npos;
        };
        CHECK(until(mark));
        (void)!::write(fd, keys, std::strlen(keys));
        CHECK(until("\x1b[?1049l"));
        CHECK(out.find("\x1b[?25h") != std::string::npos);
        int status = 0;
        ::waitpid(pid, &status, 0);
        ::close(fd);
        CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    };
    visit(nullptr, "PROJETOS", "q");
    visit("tcc", "MÓDULOS", "qq");  // "studium tcc" opens the project
    visit("tcc/agenda", "EM ABERTO", "qqq");
}

// A small terminal must never confirm or cancel a hidden destructive operation.
TEST(ux_010_operacao_oculta_nao_executa) {
    Space space;
    space.simple();
    Screen s(space.ws, 100, 30, "=000");
    s.press({"d"});
    CHECK(s.shows("1 operação pendente. Enter executa, Esc desfaz."));
    s.app.resize(40, 12);
    CHECK(s.shows("Amplie a janela"));
    s.press({"Enter"});
    s.app.resize(200, 50);
    EQUAL(s.code(), 0);
    CHECK(s.shows("1 operação pendente. Enter executa, Esc desfaz."));
    CHECK(space.ws.has_project("tcc"));
    s.press({"esc"});
    CHECK(!s.shows("1 operação pendente"));
    CHECK(space.ws.has_project("tcc"));
}

TEST(auditoria_com_achados_abre_relatorio_sem_erro_de_execucao) {
    Space space;
    space.simple();
    const std::string folder = space.ws.project_path("tcc") + "/Bibliotheca/Referencias/ruim";
    files::make_directories(folder);
    files::write_new(folder + "/registro.json", "{");
    Screen s(space.ws, 120, 36);
    CHECK(s.app.execute("integridade verifica"));
    EQUAL(s.code(), 27);
    CHECK(s.shows("Aviso:"));
    CHECK(s.shows("INTEGRIDADE"));
    CHECK(s.app.last_error().empty());

    // A true failure must not follow a returned navigation request.
    Command failed{"teste falha", "", "", "", {}, Scope::Everywhere, [](Context&, const Arguments&) {
                       Result r;
                       r.status = 1;
                       r.message = "Falha de teste.";
                       r.open = "tcc";
                       return r;
                   }};
    CHECK(!s.app.execute(failed, Arguments{}));
    EQUAL(s.code(), 27);
    CHECK(s.shows("Erro: Falha de teste."));
}

// UX-010: the terminal comes back as it was whatever ends the interface: a key, SIGTERM, an editor that fails;
// Ctrl+C only says how to leave; a new size is drawn at once; a closed pipe ends a command without a crash.
TEST(ux_010_ciclo_de_vida_do_terminal) {
    Space space;
    space.simple();
    struct Session {
        int fd = -1;
        pid_t pid = -1;
        std::string out;
        bool until(std::string_view wanted, int seconds = 5) {
            const auto start = std::chrono::steady_clock::now();
            while (out.find(wanted) == std::string::npos &&
                   std::chrono::steady_clock::now() - start < std::chrono::seconds(seconds)) {
                pollfd p{fd, POLLIN, 0};
                if (::poll(&p, 1, 100) <= 0) continue;
                char b[65536];
                const ssize_t n = ::read(fd, b, sizeof b);
                if (n <= 0) break;
                out.append(b, static_cast<size_t>(n));
            }
            return out.find(wanted) != std::string::npos;
        }
        int end() {
            int status = 0;
            const auto start = std::chrono::steady_clock::now();
            pid_t waited = 0;
            while ((waited = ::waitpid(pid, &status, WNOHANG)) == 0 &&
                   std::chrono::steady_clock::now() - start < std::chrono::seconds(5)) {
                pollfd p{fd, POLLIN, 0};
                if (::poll(&p, 1, 20) > 0) {
                    char buffer[4096];
                    (void)!::read(fd, buffer, sizeof buffer);
                }
            }
            if (waited == 0) {
                ::kill(pid, SIGKILL);
                ::waitpid(pid, &status, 0);
                ::close(fd);
                return 124;
            }
            ::close(fd);
            return waited < 0 ? 125 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        }
        void type(std::string_view keys) const { (void)!::write(fd, keys.data(), keys.size()); }
    };
    const auto open = [&](const char* address, const char* editor = "true") {
        Session s;
        winsize size{30, 100, 0, 0};
        s.pid = ::forkpty(&s.fd, nullptr, nullptr, &size);
        if (s.pid == 0) {
            ::setenv("TERM", "xterm-256color", 1);
            ::setenv("LANG", "C.UTF-8", 1);
            ::setenv("STUDIUM_EDITOR", editor, 1);
            ::execl(STUDIUM_BINARY, "studium", "--root", space.ws.root().c_str(), address, static_cast<char*>(nullptr));
            ::_exit(127);
        }
        return s;
    };
    {  // SIGTERM: the screen and the cursor come back, and the program ends cleanly.
        Session s = open("tcc");
        CHECK(s.until("MÓDULOS"));
        ::kill(s.pid, SIGTERM);
        CHECK(s.until("\x1b[?1049l"));
        CHECK(s.out.find("\x1b[?25h") != std::string::npos);
        EQUAL(s.end(), 0);
    }
    {  // Ctrl+C says how to leave; a new size is drawn; q leaves.
        Session s = open("tcc");
        CHECK(s.until("MÓDULOS"));
        s.type("\x03");
        CHECK(s.until("Para encerrar"));
        winsize bigger{36, 120, 0, 0};
        ::ioctl(s.fd, TIOCSWINSZ, &bigger);
        ::kill(s.pid, SIGWINCH);
        s.out.clear();
        CHECK(s.until("MÓDULOS"));  // drawn again, at the new size
        s.type("qq");
        CHECK(s.until("\x1b[?1049l"));
        EQUAL(s.end(), 0);
    }
    {  // Hidden operations cannot execute during a resize, even with a pending removal.
        Session s = open("=000");
        CHECK(s.until("PROJETOS"));
        s.out.clear();
        // A differential frame may omit unchanged characters inside this phrase.
        // Ctrl+L forces a complete repaint, so the assertion can read the raw PTY.
        s.type("d\x0c");
        CHECK(s.until("1 operação pendente. Enter executa, Esc desfaz."));
        winsize small{12, 40, 0, 0};
        ::ioctl(s.fd, TIOCSWINSZ, &small);
        ::kill(s.pid, SIGWINCH);
        s.out.clear();
        CHECK(s.until("Amplie a janela"));
        s.type("\r");  // try to confirm the pending removal, not toggle it off
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        winsize big{50, 200, 0, 0};
        ::ioctl(s.fd, TIOCSWINSZ, &big);
        ::kill(s.pid, SIGWINCH);
        s.out.clear();
        CHECK(s.until("PROJETOS"));
        CHECK(s.until("1 operação pendente. Enter executa, Esc desfaz."));
        CHECK(space.ws.has_project("tcc"));
        s.type("\x1b");
        std::this_thread::sleep_for(std::chrono::milliseconds(75));
        s.type("q");
        CHECK(s.until("\x1b[?1049l"));
        EQUAL(s.end(), 0);
    }
    {  // An editor that fails: the screen comes back with the reason, and the program goes on.
        files::write_new(space.ws.project_path("tcc") + "/Notae/x.org", "#+TITLE: X\n\ntexto\n");
        Session s = open("tcc/Notae/x.org", "false");
        CHECK(s.until("texto"));
        s.type("e");
        CHECK(s.until("terminou com o código"));
        s.type("qqq");
        CHECK(s.until("\x1b[?1049l"));
        EQUAL(s.end(), 0);
    }
    {  // The editor must receive real terminal input and return control after saving.
        const std::string document = space.ws.project_path("tcc") + "/Notae/entrada.org";
        files::write_new(document, "#+TITLE: Entrada\n\nConteúdo anterior\n");
        const std::string editor = space.path + "/editor-interativo";
        files::write_new(editor, "#!/bin/sh\n"
                                 "test -t 0 && test -t 1 || exit 91\n"
                                 "printf 'EDITOR PRONTO\\n'\n"
                                 "IFS= read -r entrada || exit 92\n"
                                 "printf '%s\\n' \"$entrada\" >> \"$1\"\n");
        CHECK(::chmod(editor.c_str(), 0700) == 0);
        Session s = open("tcc/Notae/entrada.org", editor.c_str());
        CHECK(s.until("Conteúdo anterior"));
        s.out.clear();
        s.type("e");
        CHECK(s.until("EDITOR PRONTO"));
        s.out.clear();
        s.type("Texto escrito pelo teclado\r");
        CHECK(s.until("STU125"));  // the complete reader screen returns, not just the editor's echo
        CHECK(files::read(document).find("Texto escrito pelo teclado\n") != std::string::npos);
        s.type("qqq");
        EQUAL(s.end(), 0);
    }
    // A pipe closed early: the command ends with an error, never a crash, and nothing is drawn.
    int pipefd[2];
    CHECK(::pipe(pipefd) == 0);
    ::close(pipefd[0]);
    const pid_t pid = ::fork();
    if (pid == 0) {
        ::dup2(pipefd[1], STDOUT_FILENO);
        ::execl(STUDIUM_BINARY, "studium", "--root", space.ws.root().c_str(), "ajuda", static_cast<char*>(nullptr));
        ::_exit(127);
    }
    ::close(pipefd[1]);
    int status = 0;
    ::waitpid(pid, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) <= 1);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
