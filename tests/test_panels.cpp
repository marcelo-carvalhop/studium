// The interface driven by keys, without a terminal. The reference screens are in tests/telas;
// after an intended change, rewrite them with: ATUALIZAR=1 build/tests/test_panels referencia
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstring>

#include "check.hpp"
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
    s.type("TCC — CAN FD");
    CHECK(s.shows("tcc-can-fd"));
    for (int i = 0; i < 13; ++i) s.press({"tab"});
    s.type("30 set");
    CHECK(s.shows("30/09/2027, quinta-feira"));
    CHECK(s.shows("CRONOGRAMA PROPOSTO"));
    s.press({"ctrl+s"});
    EQUAL(s.code(), 100);
    EQUAL(s.app.session().id(), std::string("tcc-can-fd"));
    CHECK(s.app.session().delivery() == Date::from(2027, 9, 30));
    EQUAL(s.app.session().agenda.entries().size(), size_t{6});
    CHECK(s.app.session().history.active());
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
    for (const char* address : {"alpha/../beta/projeto.org", "alpha//etc/passwd", "alpha/project.json", "alpha/.git/config", "../beta/projeto.org"}) THROWS(s.app.go(address));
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
        for (const std::string& l : text::lines(s.text())) if (l.find(label) != std::string::npos) return l;
        return std::string();
    };
    s.type("Reunião com a banca 26/03 14h");
    CHECK(line("Tipo ").find("reunião") != std::string::npos);
    CHECK(line("Data ").find("26/03/2027") != std::string::npos);
    CHECK(line("Hora ").find("14:00") != std::string::npos);
    s.press({"ctrl+s"});
    CHECK(s.shows("Reunião com a banca: 26/03/2027 às 14:00, em 4 dias."));

    s.app.go("novo-agendamento");  // what was filled by hand is left alone, and then the subject stays as typed
    s.type("Relatório de 30/06").press({"tab", "tab", "ctrl+u"}).type("12/04").press({"tab", "tab", "tab"}).type("!").press({"backspace", "ctrl+s"});
    CHECK(s.shows("Relatório de 30/06: 12/04/2027"));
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
    s.press({"g", "space", "space", "c"});  // the first one is a note: the reason must not be hidden by the other success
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
    files::write_new(editor, "#!/bin/sh\nfor last; do :; done\necho 'Linha nova.' >> \"$last\"\necho \"$STUDIUM_PROJETO\" > \"" + space.path + "/projeto\"\n");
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
    EQUAL(s.code(), 90);
    CHECK(s.shows("NA TELA STU000"));
}

TEST(ficha_altera_a_entrega_na_agenda) {
    Space space;
    space.complete();
    Screen s(space.ws, 120, 36, "tcc");
    s.press({"f"});
    EQUAL(s.code(), 103);
    for (int i = 0; i < 10; ++i) s.press({"tab"});
    s.press({"ctrl+u"}).type("15/07/2027").press({"ctrl+s"});
    CHECK(s.app.session().delivery() == Date::from(2027, 7, 15));
    CHECK(files::read(space.ws.project_path("tcc") + "/Agenda/agenda.org").find("** TODO Entrega do TCC :entrega:\nDEADLINE: <2027-07-15 qui>") != std::string::npos);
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
// A longer run: TECLAS=200000 SEMENTE=7 build/tests/test_panels acaso
TEST(teclas_ao_acaso) {
    Space space;
    space.complete();
    const char* names[] = {"up", "down", "left", "right", "enter", "enter", "esc", "tab", "backtab", "backspace", "delete", "home", "end", "pageup", "pagedown",
                           "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "ctrl+s", "ctrl+a", "ctrl+e", "ctrl+k", "ctrl+u", "ctrl+w", "ctrl+n",
                           "ctrl+p", "ctrl+g", "alt+x", "alt+b", "alt+f", "space", ":", "/", "=", "?", "[", "]", "{", "}"};
    unsigned state = std::getenv("SEMENTE") ? static_cast<unsigned>(std::atoi(std::getenv("SEMENTE"))) : 42;
    const auto random = [&](unsigned n) { state = state * 1664525u + 1013904223u; return (state >> 12) % n; };
    const int total = std::getenv("TECLAS") ? std::atoi(std::getenv("TECLAS")) : 6000;
    Screen s(space.ws, 120, 36, "tcc");
    for (int i = 0; i < total; ++i) {
        if (random(60) == 0) s.app.resize(static_cast<int>(20 + random(200)), static_cast<int>(5 + random(70)));
        if (random(3) == 0) {
            const auto all = text::split("a b c d e f g h i j k l m n o p q r s t u v w x y z G N ç ã 0 1 2 3 4 5 6 7 8 9 + - . /", ' ');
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
        if (s.app.depth() == 0) { check::fail("teclas_ao_acaso", i, "nenhum painel"); break; }
    }
}

TEST(referencia_das_telas) {
    Space space;
    space.complete();
    const struct { const char* name; const char* address; int w, h; std::vector<const char*> keys; } screens[] = {
        {"000", "=000", 100, 30, {}}, {"001", "=001", 100, 30, {}}, {"020", "=020", 100, 30, {}}, {"090", "=090", 120, 36, {}},
        {"100", "tcc", 100, 30, {}}, {"100-pequena", "tcc", 80, 24, {}}, {"100-grande", "tcc", 160, 48, {"tab"}},
        {"103", "tcc/ficha", 100, 30, {}}, {"110", "tcc/bibliotheca", 100, 30, {}}, {"140", "tcc/scriptorium", 100, 30, {}},
        {"141", "tcc/secao-nova", 100, 30, {}}, {"144", "tcc/transcricao/Scriptorium/fundamentacao-teorica.org", 100, 30, {}},
        {"145", "tcc/Scriptorium/fundamentacao-teorica.org", 100, 30, {}}, {"160", "tcc/agenda", 120, 36, {}},
        {"161", "tcc/novo-agendamento", 100, 30, {}}, {"162", "tcc/dia/2027-03-19", 100, 30, {}}, {"180", "tcc/versoes", 100, 30, {}},
        {"190", "tcc/busca/prioridade", 100, 30, {}}, {"comando", "tcc", 100, 30, {":", "a", "g", "e"}},
    };
    const bool update = std::getenv("ATUALIZAR") != nullptr;
    for (const auto& item : screens) {
        Screen s(space.ws, item.w, item.h);
        if (text::starts_with(item.address, "tcc")) s.app.go("tcc");
        s.app.go(item.address);
        s.app.frame();
        for (const char* k : item.keys) s.press({k});
        std::string shown = s.text();
        for (size_t at; (at = shown.find(space.path)) != std::string::npos;) shown.replace(at, space.path.size(), "/tmp/studium-teste-XXXXXX");
        const std::string file = std::string(STUDIUM_SOURCE) + "/tests/telas/" + item.name + ".txt";
        if (update) { files::make_directories(files::parent(file)); files::write_atomic(file, shown); continue; }
        const std::string expected = files::read(file);
        if (shown == expected) continue;
        const auto got = text::lines(shown), want = text::lines(expected);
        for (size_t i = 0; i < std::max(got.size(), want.size()); ++i) {
            const std::string g = i < got.size() ? got[i] : "", w = i < want.size() ? want[i] : "";
            if (g != w) { check::fail(file.c_str(), static_cast<int>(i + 1), "a tela mudou\n        esperado: " + w + "\n        obtido:   " + g); break; }
        }
    }
}

TEST(referencia_bibliotheca) {
    Space space; space.simple();
    files::write_new(space.path+"/fonte.txt","Fonte sintética de teste.");
    Context c{space.ws,"tcc",false};Arguments a;a.words={"Estudo experimental de CAN FD"};
    a.options={{"chave","exemplo"},{"arquivo",space.path+"/fonte.txt"},{"autor","Duarte, Marina"},{"data","2027-03-22"},{"etiquetas","metodologia, CAN FD"},{"doi","10.0000/exemplo"}};
    for(const auto& cmd:commands())if(cmd.name=="referencia nova"){cmd.run(c,a);break;}
    const std::vector<std::pair<std::string,std::string>> screens={{"110-bibliotheca","tcc/bibliotheca"},{"111","tcc/referencia-nova"},{"112","tcc/referencia/exemplo"},{"113","tcc/referencia-alterar/exemplo"},{"114","tcc/referencia-historico/exemplo"},{"116","tcc/referencia-estilos"},{"117","tcc/referencia-auditoria"}};
    for(const auto& [name,address]:screens) {
        Screen screen(space.ws,100,30,address);auto shown=screen.text();
        const std::string file=std::string(STUDIUM_SOURCE)+"/tests/telas/"+name+".txt";
        if(std::getenv("ATUALIZAR"))files::write_atomic(file,shown);
        else CHECK(shown==files::read(file));
    }
}

TEST(referencia_notae) {
    Space space;space.simple();
    Context c{space.ws,"tcc",false};Arguments a;a.words={"Nota de método"};a.options={{"id","metodo"},{"tipo","tecnica"},{"etiquetas","CAN, método"}};
    for(const auto& cmd:commands())if(cmd.name=="notae nova"){cmd.run(c,a);break;}
    space.touch("Proiecta/tcc/Notae/Acervo/metodo.org","2027-03-22T13:42");
    a.words={"metodo","Revisar método"};a.options={{"data","2027-04-01"},{"prazo","sim"}};
    for(const auto& cmd:commands())if(cmd.name=="notae tarefa"){cmd.run(c,a);break;}
    const std::vector<std::pair<std::string,std::string>> screens={
        {"120","tcc/notae"},{"121","tcc/nota-nova"},{"122","tcc/nota-ficha/metodo"},{"123","tcc/nota-alterar/metodo"},{"124","tcc/nota-historico"},{"126","tcc/nota-tarefas"}};
    for(const auto& [name,address]:screens){
        Screen screen(space.ws,100,30,address);auto shown=screen.text();
        const std::string file=std::string(STUDIUM_SOURCE)+"/tests/telas/"+name+".txt";
        if(std::getenv("ATUALIZAR"))files::write_atomic(file,shown);else CHECK(shown==files::read(file));
    }
}

TEST(referencia_investigatio_scriptorium) {
    Space space;space.simple();Context c{space.ws,"tcc",false};
    auto run=[&](std::string_view name,Arguments a){for(auto& cmd:commands())if(cmd.name==name){cmd.run(c,a);return;}throw Error("Comando ausente.");};
    run("investigatio objetivo novo",{{"Caracterizar desvio"},{}});
    run("investigatio hipotese nova",{{"O desvio permanece limitado"},{{"objetivo","O01"}}});
    run("investigatio experimento novo",{{"Medição CAN FD"},{{"hipotese","H01"},{"prazo","2027-04-15"}}});
    run("investigatio diario registra",{{"Revisar a calibração do instrumento"},{{"experimento","EXP01"},{"anomalia","sim"}}});
    auto root=space.ws.project_path("tcc");
    files::write_new(root+"/Investigatio/experimentos/exp01/resultados.json",R"JSON({"metricas":[{"metrica":"desvio (ms)","media":2.4,"desvio_padrao":0.3,"mediana":2.3,"iqr":0.4,"p_valor":0.08,"distribuicao":[1,2,4,7,6,4,2,1]}]})JSON");
    files::write_new(root+"/Investigatio/experimentos/exp01/grafico.svg","<svg viewBox='0 0 900 600'></svg>");
    files::write_new(space.path+"/fonte.txt","Fonte sintética.");
    run("referencia nova",{{"Relógios lógicos"},{{"chave","silva2024"},{"arquivo",space.path+"/fonte.txt"},{"author","Silva, Ana"},{"date","2024"}}});
    run("scriptorium novas",{{"Introdução","Resultados"},{}});
    run("scriptorium compoe",{{"Scriptorium/resultados.org"},{{"acao","incluir"}}});
    const std::vector<std::pair<std::string,std::string>> screens={{"130","tcc/investigatio"},{"131","tcc/experimento-novo"},{"132","tcc/experimento/EXP01"},{"135","tcc/diario-cientifico"},{"142","tcc/bibliotecas-redacao"},{"143","tcc/composicao"},{"146","tcc/exportacao-manuscrito"}};
    for(auto& [name,address]:screens)for(auto [w,h]:{std::pair{80,24},std::pair{100,30},std::pair{120,36}}){
        ::setenv("NO_COLOR","1",1);Screen s(space.ws,w,h,address);auto shown=s.text();::unsetenv("NO_COLOR");
        auto file=std::string(STUDIUM_SOURCE)+"/tests/telas/"+name+"-"+std::to_string(w)+".txt";
        if(std::getenv("ATUALIZAR"))files::write_atomic(file,shown);else CHECK(shown==files::read(file));
    }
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
            while (out.find(wanted) == std::string::npos && std::chrono::steady_clock::now() - start < std::chrono::seconds(5)) {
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
    visit("tcc", "MÓDULOS", "qq");         // "studium tcc" opens the project
    visit("tcc/agenda", "EM ABERTO", "qqq");
}

int main(int argc, char** argv) { return check::run(argc, argv); }
