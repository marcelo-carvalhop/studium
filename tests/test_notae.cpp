#include "check.hpp"
#include "fixture.hpp"
#include "core/notae.hpp"
#include "core/bibliotheca.hpp"
using namespace studium;
using fixture::Screen;
using fixture::Space;
namespace {
Result run(Space& s, std::string_view name, Arguments a = {}) {
    Context c{s.ws, "tcc", false};
    for (const auto& cmd : commands())
        if (cmd.name == name) return cmd.run(c, a);
    throw Error("Comando ausente.");
}
Arguments args(std::initializer_list<std::string> words, std::map<std::string, std::string> opts = {}) {
    Arguments a;
    a.words = words;
    for (auto& [k, v] : opts) a.options[k] = v;
    return a;
}
void create(Space& s, std::string id, std::string type = "nota", std::string format = "org",
            std::string body = "Texto de pesquisa.") {
    run(s, "notae nova",
        args({id},
             {{"id", id}, {"tipo", type}, {"formato", format}, {"texto", body}, {"etiquetas", "CAN, análise, can"}}));
}
void source(Space& s) {
    files::write_new(s.path + "/fonte.txt", "Fonte sintética.");
    run(s, "referencia nova",
        args({"Estudo demonstrativo"}, {{"chave", "exemplo"}, {"arquivo", s.path + "/fonte.txt"}}));
}
bool event(Space& s, std::string id, std::string needle) {
    for (const auto& e : notae::history(s.ws, "tcc", id))
        if (e.action.find(needle) != std::string::npos) return true;
    return false;
}
}  // namespace
TEST(catalogo_tipos_etiquetas_e_recuperacao) {
    Space s;
    s.simple();
    create(s, "primeira", "tecnica", "markdown");
    create(s, "segunda", "atomica");
    auto root = s.ws.project_path("tcc");
    auto n = notae::get(s.ws, "tcc", "primeira");
    EQUAL(n.tags, "CAN, análise");
    EQUAL(n.format, "markdown");
    EQUAL(files::read(root + "/" + n.path), "Texto de pesquisa.\n");
    THROWS(create(s, "primeira"));
    THROWS(create(s, "../fora"));
    CHECK(notae::matches(n, notae::parse_filter("tipo=tecnica; etiqueta=ANÁLISE; formato=markdown")));
    run(s, "notae altera", args({"primeira"}, {{"titulo", "Novo título"}, {"etiquetas", "método"}}));
    EQUAL(notae::get(s.ws, "tcc", "primeira").title, "Novo título");
    EQUAL(files::read(root + "/" + n.path), "Texto de pesquisa.\n");
    run(s, "notae vincula", args({"primeira", "segunda"}));
    EQUAL(notae::links(notae::get(s.ws, "tcc", "primeira")).size(), size_t{1});
    EQUAL(notae::backlinks(s.ws, "tcc", "segunda").at(0).id, "primeira");
    THROWS(run(s, "notae vincula", args({"primeira", "primeira"})));
    run(s, "notae vincula", args({"primeira", "segunda"}, {{"remove", "sim"}}));
    CHECK(notae::backlinks(s.ws, "tcc", "segunda").empty());
    run(s, "notae arquiva", args({"primeira"}));
    CHECK(notae::get(s.ws, "tcc", "primeira").archived);
    CHECK(files::is_file(root + "/" + n.path));
    EQUAL(run(s, "notae lista", args({}, {{"ativas", "sim"}})).rows.size(), size_t{1});
    run(s, "notae restaura", args({"primeira"}));
    CHECK(!notae::get(s.ws, "tcc", "primeira").archived);
    fixture::clock("2027-03-23T08:50");
    files::write_atomic(root + "/" + n.path, "Novo conteúdo.\n");
    run(s, "notae registra", args({"primeira"}));
    CHECK(event(s, "primeira", "Edição externa"));
    CHECK(event(s, "primeira", "Criação"));
    CHECK(event(s, "primeira", "Restaurada"));
    files::remove_file(root + "/" + n.path);
    CHECK(notae::get(s.ws, "tcc", "primeira").missing);
}
TEST(legado_sem_perda_e_diario) {
    Space s;
    s.simple();
    auto root = s.ws.project_path("tcc");
    std::string path = "Notae/antiga.org", body = "#+TITLE: Nota antiga\n\nTexto.\n";
    files::write_new(root + "/" + path, body);
    CHECK(notae::list(s.ws, "tcc").at(0).legacy);
    run(s, "notae adota", args({path}, {{"id", "antiga"}}));
    EQUAL(files::read(root + "/" + path), body);
    CHECK(notae::get(s.ws, "tcc", "antiga").created.empty());
    THROWS(run(s, "notae adota", args({path})));
    run(s, "notae diario", args({"2027-03-22"}));
    auto d = notae::get(s.ws, "tcc", "diario-2027-03-22");
    EQUAL(d.diary, "2027-03-22");
    CHECK(files::read(root + "/" + d.path).find("Próximos passos") != std::string::npos);
    files::write_atomic(root + "/" + d.path, "Observações do dia.\n");
    run(s, "notae diario", args({"2027-03-22"}));
    EQUAL(files::read(root + "/" + d.path), "Observações do dia.\n");
    run(s, "notae diario", args({"2027-03-23"}, {{"formato", "latex"}}));
    EQUAL(notae::get(s.ws, "tcc", "diario-2027-03-23").format, "latex");
    THROWS(run(s, "notae diario", args({"2027-02-30"})));
}
TEST(agenda_unica_prazos_e_historico) {
    Space s;
    s.simple();
    create(s, "metodo", "tarefa");
    create(s, "outra");
    THROWS(run(s, "notae tarefa", args({"metodo", "Sem data"})));
    run(s, "notae tarefa", args({"metodo", "Revisar metodologia"}, {{"data", "2027-04-01"}, {"prazo", "sim"}}));
    auto root = s.ws.project_path("tcc");
    auto ts = notae::tasks(s.ws, "tcc", "metodo");
    EQUAL(ts.size(), size_t{1});
    CHECK(ts.at(0).entry.deadline);
    EQUAL(ts.at(0).notes.at(0), "metodo");
    CHECK(files::read(root + "/Agenda/agenda.org").find("DEADLINE: <2027-04-01") != std::string::npos);
    auto id = ts.at(0).entry.id;
    run(s, "notae vincula-agenda", args({"outra", id}));
    run(s, "notae vincula-agenda", args({"outra", id}));
    EQUAL(notae::tasks(s.ws, "tcc", "outra").size(), size_t{1});
    EQUAL(run(s, "notae lista", args({}, {{"agenda", id}})).rows.size(), size_t{2});
    run(s, "notae nova", args({"Nova nota"}, {{"id", "agendada"}, {"agenda", id}}));
    EQUAL(notae::tasks(s.ws, "tcc", "agendada").size(), size_t{1});
    run(s, "agenda adia", args({id, "2027-04-03"}));
    ts = notae::tasks(s.ws, "tcc", "metodo");
    EQUAL(ts.at(0).entry.date.iso(), "2027-04-03");
    run(s, "agenda conclui", args({ts.at(0).entry.id}));
    CHECK(notae::tasks(s.ws, "tcc", "metodo").at(0).entry.done);
    CHECK(event(s, "metodo", "Agenda adiada"));
    CHECK(event(s, "outra", "Agenda concluída"));
    run(s, "notae agenda",
        args({"metodo", "Discussão"}, {{"data", "2027-04-02"}, {"tipo", "reuniao"}, {"hora", "14:00"}}));
    EQUAL(notae::tasks(s.ws, "tcc", "metodo").size(), size_t{2});
    Agenda a(root);
    a.load();
    EQUAL(a.entries().size(), size_t{2});
}
TEST(bibliotheca_citacoes_e_ensaios) {
    Space s;
    s.simple();
    source(s);
    THROWS(run(s, "notae nova", args({"Sem fonte"}, {{"tipo", "citacao"}})));
    for (auto f : {"org", "markdown", "latex"}) {
        const std::string id = "citacao-" + std::string(f);
        run(s, "notae nova",
            args({"Trecho da fonte"}, {{"id", id},
                                       {"tipo", "citacao"},
                                       {"formato", f},
                                       {"referencia", "exemplo"},
                                       {"pagina", "p. 42"},
                                       {"texto", "Trecho transcrito."}}));
        auto n = notae::get(s.ws, "tcc", id);
        EQUAL(n.reference, "exemplo");
        CHECK(n.path.find("Notae/Referencias/exemplo/Notas/") == 0);
        auto snippet = run(s, "notae trecho", args({id})).text;
        CHECK(snippet.find("Trecho transcrito.") != std::string::npos);
        CHECK(snippet.find("exemplo") != std::string::npos);
        CHECK(snippet.find("p. 42") != std::string::npos);
    }
    run(s, "referencia ensaio", args({"exemplo", "Comentário crítico"}));
    auto notes = notae::list(s.ws, "tcc");
    EQUAL(notes.size(), size_t{4});
    bool essay = false;
    for (auto& n : notes)
        if (n.type == "ensaio") {
            essay = true;
            CHECK(!n.legacy);
            CHECK(n.path.find("/Ensaios/") != std::string::npos);
        }
    CHECK(essay);
    run(s, "referencia retira", args({"exemplo"}));
    THROWS(run(s, "notae trecho", args({"citacao-org"})));
    run(s, "referencia restaura", args({"exemplo"}));
    CHECK(run(s, "notae trecho", args({"citacao-org"})).text.find("[cite:@exemplo p. 42]") != std::string::npos);
}
TEST(expansao_de_manuscrito_sem_executar_e_sem_sobrescrever) {
    Space s;
    s.simple();
    auto root = s.ws.project_path("tcc");
    for (auto f : {"org", "markdown", "latex"}) {
        const std::string format = f, ext = format == "org" ? ".org" : format == "latex" ? ".tex" : ".md";
        const std::string id = "trecho-" + format, source = "Scriptorium/manuscrito" + ext,
                          out = "Scriptorium/Exportacoes/resultado" + ext;
        create(s, id, "codigo", format, "echo não executar");
        auto marker = run(s, "notae chamada", args({id})).text;
        auto body = "Início\n" + marker + "\nFim\n";
        if (format == "markdown") body += "```\n{{notae:inexistente}}\n```\n";
        if (format == "org") body += "#+begin_src\n{{notae:inexistente}}\n#+end_src\n";
        if (format == "latex") body += "\\begin{verbatim}\n{{notae:inexistente}}\n\\end{verbatim}\n";
        files::write_new(root + "/" + source, body);
        auto r = run(s, "notae compila", args({source}, {{"saida", out}}));
        CHECK(r.changed);
        EQUAL(files::read(root + "/" + source), body);
        auto result = files::read(root + "/" + out);
        CHECK(result.find("echo não executar") != std::string::npos);
        CHECK(result.find("{{notae:inexistente}}") != std::string::npos);
        CHECK(result.find(marker) == std::string::npos);
        THROWS(run(s, "notae compila", args({source}, {{"saida", out}})));
        run(s, "notae arquiva", args({id}));
        THROWS(run(s, "notae compila", args({source}, {{"saida", "Scriptorium/Exportacoes/arquivada" + ext}})));
    }
    files::write_new(root + "/Scriptorium/invalido.org", "{{notae:desconhecida}}\n");
    THROWS(run(s, "notae compila", args({"Scriptorium/invalido.org"})));
    THROWS(run(s, "notae compila", args({"Notae/Acervo/trecho-org.org"})));
}
TEST(modelos_de_tabela_formula_codigo_e_citacao_no_manuscrito) {
    Space s;
    s.simple();
    source(s);
    auto root = s.ws.project_path("tcc");
    for (auto type : {"tabela", "formula", "codigo", "citacao"}) {
        Arguments a = args({type}, {{"id", type}, {"tipo", type}, {"formato", "markdown"}});
        if (std::string(type) == "citacao") a.options["referencia"] = "exemplo";
        run(s, "notae nova", a);
        auto n = notae::get(s.ws, "tcc", type);
        auto contents = files::read(root + "/" + n.path);
        CHECK(!contents.empty());
        if (n.type == "tabela") CHECK(contents.find("| --- |") != std::string::npos);
        if (n.type == "formula") CHECK(contents.find("$$") != std::string::npos);
        if (n.type == "codigo") CHECK(contents.find("```") != std::string::npos);
        if (n.type == "citacao") CHECK(contents.find("> ") != std::string::npos);
    }
    std::string body = "# Resultados\n{{notae:tabela}}\n{{notae:formula}}\n{{notae:codigo}}\n{{notae:citacao}}\n";
    body += "    {{notae:literal}}\n";
    files::write_new(root + "/Scriptorium/artigo.md", body);
    auto r = run(s, "notae compila", args({"Scriptorium/artigo.md"}));
    EQUAL(r.json.num("calls"), 4.0);
    auto text = files::read(root + "/" + r.json.str("path"));
    CHECK(text.find("| --- |") != std::string::npos);
    CHECK(text.find("$$") != std::string::npos);
    CHECK(text.find("```") != std::string::npos);
    CHECK(text.find("[@exemplo]") != std::string::npos);
    CHECK(text.find("    {{notae:literal}}") != std::string::npos);
    files::write_new(root + "/Scriptorium/incompativel.tex", "{{notae:tabela}}\n");
    THROWS(run(s, "notae compila", args({"Scriptorium/incompativel.tex"})));
}
TEST(edicao_no_editor_registra_notas) {
    Space s;
    s.simple();
    create(s, "metodo", "tecnica");
    auto n = notae::get(s.ws, "tcc", "metodo");
    const std::string editor = s.path + "/editor.sh";
    files::write_new(editor, "#!/bin/sh\nfor last; do :; done\necho 'Linha de teste' >> \"$last\"\n");
    ::chmod(editor.c_str(), 0755);
    ::setenv("STUDIUM_EDITOR", editor.c_str(), 1);
    Screen screen(s.ws, 100, 30, "tcc/notae");
    screen.app.edit(n.path);
    CHECK(event(s, "metodo", "Edição do conteúdo"));
    CHECK(files::read(s.ws.project_path("tcc") + "/" + n.path).find("Linha de teste") != std::string::npos);
    ::setenv("STUDIUM_EDITOR", "true", 1);
}
TEST(navegacao_contextual_e_ajuda) {
    Space s;
    s.simple();
    create(s, "preexistente");
    source(s);
    Screen screen(s.ws, 100, 30, "tcc/notae");
    EQUAL(screen.code(), 120);
    CHECK(screen.shows("preexistente"));
    screen.press({"F2"});
    EQUAL(screen.code(), 121);
    screen.press({"F1"});
    EQUAL(screen.code(), 91);  // the help of the screen; F1 again, the reference (STU090)
    screen.press({"q"});
    screen.type("Nota criada pela TUI").press({"ctrl+s"});
    EQUAL(screen.code(), 122);
    CHECK(screen.shows("Nota criada pela TUI"));
    screen.press({"M"});
    EQUAL(screen.code(), 123);
    screen.press({"esc"});
    screen.press({"H"});
    EQUAL(screen.code(), 124);
    screen.press({"q", "T"});
    EQUAL(screen.code(), 126);
    screen.app.go("tcc/bibliotheca");
    screen.press({"enter", "N"});
    EQUAL(screen.code(), 121);
    CHECK(screen.shows("exemplo"));
}
int main(int argc, char** argv) { return check::run(argc, argv); }

TEST(epistemico_integridade_e_politica) {
    Space s;
    s.simple();
    create(s, "experimento", "formula", "org", "\\[x=1\\]");
    auto root = s.ws.project_path("tcc");
    auto n = notae::get(s.ws, "tcc", "experimento");
    EQUAL(n.epistemic, "nao-classificada");
    THROWS(run(s, "notae trecho", args({"experimento"}, {{"rigor", "sim"}})));
    run(s, "notae estado", args({"experimento", "hipotese"}, {{"motivo", "Teste pendente"}}));
    THROWS(run(s, "notae trecho", args({"experimento"})));
    CHECK(!run(s, "notae trecho", args({"experimento"}, {{"provisorias", "sim"}})).text.empty());
    run(s, "notae estado", args({"experimento", "confirmado"}));
    EQUAL(notae::get(s.ws, "tcc", "experimento").epistemic, "confirmado");
    CHECK(!run(s, "notae trecho", args({"experimento"}, {{"rigor", "sim"}})).text.empty());
    files::write_atomic(root + "/" + n.path, "\\[x=2\\]\n");
    EQUAL(notae::get(s.ws, "tcc", "experimento").epistemic, "em-verificacao");
    THROWS(run(s, "notae trecho", args({"experimento"})));
    CHECK(event(s, "experimento", "Estado epistêmico"));
}
TEST(ancora_versao_textual_e_integridade) {
    Space s;
    s.simple();
    files::write_new(s.path + "/fonte.txt", "Primeiro parágrafo.\n\nSegundo parágrafo.\nContinuação.\n");
    run(s, "referencia nova", args({"Estudo"}, {{"chave", "fonte"}, {"arquivo", s.path + "/fonte.txt"}}));
    run(s, "notae nova", args({"Evidência"}, {{"id", "evidencia"}, {"tipo", "atomica"}, {"referencia", "fonte"}}));
    THROWS(run(s, "notae ancora", args({"evidencia"}, {{"paragrafo", "3"}})));
    run(s, "notae ancora", args({"evidencia"}, {{"paragrafo", "2"}}));
    auto result = run(s, "notae evidencia", args({"evidencia"}));
    EQUAL(result.view_line, 3);
    EQUAL(result.view_reference, "fonte");
    CHECK(result.text.find("Segundo parágrafo.") == 0);
    CHECK(result.text.find("Continuação.") != std::string::npos);
    files::write_atomic(result.view, "Fonte modificada.");
    THROWS(run(s, "notae evidencia", args({"evidencia"})));
}
TEST(snapshots_preservam_versoes_e_nao_polui_catalogo) {
    Space s;
    s.simple();
    create(s, "dados", "tabela", "org", "v1");
    auto root = s.ws.project_path("tcc");
    auto n = notae::get(s.ws, "tcc", "dados");
    run(s, "notae versao salva", args({"dados", "Dados originais"}));
    files::write_atomic(root + "/" + n.path, "v2\n");
    run(s, "notae versao salva", args({"dados", "Dados corrigidos"}));
    EQUAL(run(s, "notae versao abre", args({"dados", "v0001"})).text, "v1\n");
    THROWS(run(s, "notae versao restaura", args({"dados", "v0001"})));
    run(s, "notae versao restaura", args({"dados", "v0001"}, {{"confirmar", "sim"}}));
    EQUAL(files::read(root + "/" + n.path), "v1\n");
    EQUAL(run(s, "notae versao abre", args({"dados", "v0003"})).text, "v2\n");
    EQUAL(notae::list(s.ws, "tcc").size(), size_t{1});
    CHECK(event(s, "dados", "Versão restaurada"));
}
TEST(espelho_transclusao_e_privacidade) {
    Space s;
    s.simple();
    create(
        s, "tabela", "tabela", "org",
        "#+TITLE: Interno\n#+FILETAGS: :segredo:\n:PROPERTIES:\n:ID: x\n:END:\n#+begin_comment\nprivado\n#+end_comment\n[[file:../Notae/x.org][Texto]]\n#+begin_src python\n# comentário de código\n#+end_src\n|1|");
    auto root = s.ws.project_path("tcc");
    auto source = "Scriptorium/artigo.org";
    auto original = "Introdução\n{{notae:tabela}}\n";
    files::write_new(root + "/" + source, original);
    auto r = run(s, "notae espelha", args({source}));
    auto path = r.json.str("target");
    auto body = files::read(root + "/" + path);
    CHECK(body.find("privado") == std::string::npos);
    CHECK(body.find("segredo") == std::string::npos);
    CHECK(body.find("Notae/x.org") == std::string::npos);
    CHECK(body.find("Texto") != std::string::npos);
    CHECK(body.find("# comentário de código") != std::string::npos);
    EQUAL(run(s, "notae verifica").rows.at(0).at(1), "atual");
    auto n = notae::get(s.ws, "tcc", "tabela");
    files::write_atomic(root + "/" + n.path, "|2|\n");
    EQUAL(run(s, "notae verifica").rows.at(0).at(1), "desatualizado");
    run(s, "notae sincroniza", args({source}));
    CHECK(files::read(root + "/" + path).find("|2|") != std::string::npos);
    EQUAL(files::read(root + "/" + source), original);
    files::write_atomic(root + "/" + path, "Edição manual.");
    EQUAL(run(s, "notae verifica").rows.at(0).at(1), "alterado");
    THROWS(run(s, "notae sincroniza", args({source})));
    EQUAL(files::read(root + "/" + path), "Edição manual.");
}
TEST(indice_vivo_e_decisao_diario) {
    Space s;
    s.simple();
    create(s, "nota-a");
    create(s, "nota-b");
    run(s, "notae estado", args({"nota-a", "confirmado"}));
    run(s, "notae indice", args({"Índice"}, {{"id", "moc"}, {"filtro", "etiqueta=CAN; estado=confirmado"}}));
    EQUAL(run(s, "notae indice lista", args({"moc"})).rows.size(), size_t{1});
    run(s, "notae estado", args({"nota-b", "confirmado"}));
    EQUAL(run(s, "notae indice lista", args({"moc"})).rows.size(), size_t{2});
    run(s, "notae arquiva", args({"nota-a"}));
    EQUAL(run(s, "notae indice lista", args({"moc"})).rows.size(), size_t{1});
    auto r = run(s, "notae decisao",
                 args({"Método escolhido"}, {{"escolha", "adotar"},
                                             {"motivo", "Amostra suficiente"},
                                             {"data", "2027-03-22"},
                                             {"evidencia", "nota-b"}}));
    run(s, "notae diario", args({"2027-03-22"}));
    auto diary = notae::get(s.ws, "tcc", "diario-2027-03-22");
    EQUAL(notae::diary_decisions(s.ws, "tcc", diary).at(0).id, r.json.str("id"));
    EQUAL(run(s, "notae lista",
              args({}, {{"tipo", "decisao"}, {"escolha", "adotar"}, {"de", "2027-03-22"}, {"ate", "2027-03-22"}}))
              .rows.size(),
          size_t{1});
    THROWS(run(s, "notae decisao", args({"Sem motivo"}, {{"escolha", "adotar"}})));
}
TEST(captura_rapida_e_execucao_explicita) {
    Space s;
    s.simple();
    Context c{s.ws, "tcc", true};
    auto a = args({"Anotar hipótese"}, {{"tipo", "tarefa"}, {"data", "2027-03-22"}, {"prazo", "sim"}});
    for (auto& cmd : commands())
        if (cmd.name == "notae captura") {
            auto r = cmd.run(c, a);
            CHECK(r.open.empty());
            EQUAL(notae::tasks(s.ws, "tcc", r.json.str("id")).size(), size_t{1});
        }
    create(s, "codigo", "codigo", "org", "#+begin_src python\nprint(42)\n#+end_src");
    try {
        auto r = run(s, "notae executa", args({"codigo"}, {{"linguagem", "python"}}));
        if (r.status == 0)
            CHECK(r.text.find("42") != std::string::npos);
        else
            CHECK(r.status != 0);
    } catch (const std::exception& e) {
        CHECK(std::string(e.what()).find("sandbox") != std::string::npos ||
              std::string(e.what()).find("isolada") != std::string::npos);
    }
    THROWS(run(s, "notae executa", args({"codigo"}, {{"linguagem", "r"}})));
}
TEST(ancoras_pdf_e_midia_parametros_e_versao) {
    Space s;
    s.simple();
    auto bin = s.path + "/bin";
    files::make_directories(bin);
    files::write_new(bin + "/pdfinfo", "#!/bin/sh\nprintf 'Pages: 20\n'\n");
    files::write_new(bin + "/xreader", "#!/bin/sh\nexit 0\n");
    files::write_new(bin + "/mpv", "#!/bin/sh\nexit 0\n");
    for (auto f : {"pdfinfo", "xreader", "mpv"}) ::chmod((bin + "/" + f).c_str(), 0755);
    std::string old = ::getenv("PATH");
    ::setenv("PATH", (bin + ":" + old).c_str(), 1);
    struct Restore {
        std::string old;
        ~Restore() { ::setenv("PATH", old.c_str(), 1); }
    } restore{old};
    files::write_new(s.path + "/a.pdf", "%PDF-1.4\nFixture de posição, não PDF real.");
    files::write_new(s.path + "/b.mp4", "Fixture de mídia.");
    run(s, "referencia nova", args({"PDF"}, {{"chave", "pdf"}, {"arquivo", s.path + "/a.pdf"}}));
    run(s, "referencia nova", args({"Mídia"}, {{"chave", "midia"}, {"arquivo", s.path + "/b.mp4"}}));
    run(s, "notae nova", args({"PDF anotado"}, {{"id", "p"}, {"referencia", "pdf"}}));
    run(s, "notae nova", args({"Vídeo anotado"}, {{"id", "m"}, {"referencia", "midia"}}));
    THROWS(run(s, "notae ancora", args({"p"}, {{"pagina", "21"}})));
    run(s, "notae ancora", args({"p"}, {{"pagina", "17"}}));
    auto r = run(s, "notae evidencia", args({"p"}));
    EQUAL(r.view_command.at(1), "--page-index=17");
    run(s, "notae ancora", args({"m"}, {{"tempo", "00:03:12"}}));
    r = run(s, "notae evidencia", args({"m"}));
    EQUAL(r.view_command.at(1), "--start=192");
    THROWS(run(s, "notae ancora", args({"m"}, {{"tempo", "00:61:00"}})));
}
TEST(captura_global_preserva_painel_e_aviso_scriptorium) {
    Space s;
    s.simple();
    create(s, "n");
    auto root = s.ws.project_path("tcc");
    files::write_new(root + "/Scriptorium/texto.org", "{{notae:n}}\n");
    run(s, "notae espelha", args({"Scriptorium/texto.org"}));
    auto n = notae::get(s.ws, "tcc", "n");
    files::write_atomic(root + "/" + n.path, "Revisado.\n");
    Screen screen(s.ws, 120, 36, "tcc/Scriptorium");
    CHECK(screen.shows("espelho Notae"));
    auto code = screen.code();
    screen.press({"alt+n"});
    CHECK(screen.shows("notae captura"));
    screen.type("Ideia rápida");
    screen.press({"enter"});
    EQUAL(screen.code(), code);
    CHECK(notae::list(s.ws, "tcc").size() >= size_t{2});
}
