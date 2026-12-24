#include <sys/stat.h>
#include <unistd.h>

#include <set>

#include "app/session.hpp"
#include "app/editors.hpp"
#include "core/espaco.hpp"
#include "core/memoria.hpp"
#include "core/settings.hpp"
#include "base/text.hpp"
#include "check.hpp"
#include "fixture.hpp"

using namespace studium;
using fixture::Space;

// ---------------------------------------------------------------- the behaviour of v0.1.1

TEST(iniciar_preserva_modelos_e_autoria) {
    Space s;
    const std::string model = s.ws.root() + "/Templates/nota.org";
    files::write_atomic(model, "customizado");
    s.ws.init();
    EQUAL(files::read(model), std::string("customizado"));
    EQUAL(s.ws.config().str("author"), std::string("Marina Duarte"));
}

TEST(espaco_privado) {
    Space s;
    struct stat st {};
    ::stat(s.ws.root().c_str(), &st);
    EQUAL(st.st_mode & 0777, 0700u);
}

// Without login, the permissions of the system keep the workspace its owner's; what editors and interrupted
// work leave behind is listed, and only what holds nothing of the person goes.
TEST(protecao_e_restos_do_espaco) {
    Space s;
    s.simple();
    const std::string root = s.ws.root();
    const std::string notes = s.ws.project_path("tcc") + "/Notae";
    // What Studium makes is the owner's alone, whatever the umask of the shell that called it.
    const mode_t before = ::umask(022);
    files::write_atomic(notes + "/nova.org", "texto\n");
    files::make_directories(notes + "/Nova/Pasta");
    ::umask(before);
    struct stat st {};
    ::stat((notes + "/nova.org").c_str(), &st);
    EQUAL(st.st_mode & 0777, 0600u);
    ::stat((notes + "/Nova/Pasta").c_str(), &st);
    EQUAL(st.st_mode & 0777, 0700u);

    files::write_atomic(notes + "/ideia.org", "a ideia\n");
    files::write_atomic(notes + "/ideia.org~", "a ideia, antes\n");             // backup of an editor
    files::write_atomic(notes + "/#perdida.org#", "de um arquivo que saiu\n");  // auto-save of a file now gone
    files::write_atomic(notes + "/.ideia.org.swp", "b0VIM 9.0");                // swap of a Vim, maybe open
    files::make_directories(notes + "/.studium-tmp-999999-abcdef");             // a process that is gone
    files::write_atomic(notes + "/.studium-tmp-999999-abcdef/meio", "metade");
    files::make_directories(notes + "/.studium-tmp-" + std::to_string(::getpid()) + "-vivo");  // this one
    CHECK(::symlink("/etc/passwd", (notes + "/senhas").c_str()) == 0);
    ::chmod(root.c_str(), 0755);
    ::chmod((notes + "/ideia.org").c_str(), 0644);

    espaco::Report r = espaco::survey(s.ws);
    CHECK(r.exposed());
    CHECK(r.open >= 1);  // ideia.org; what Studium made is private already
    EQUAL(r.leftovers.size(), size_t{6});
    EQUAL(r.removable(), size_t{2});
    const auto kind_of = [&](const std::string& tail) {
        for (const espaco::Leftover& l : r.leftovers)
            if (l.path.size() >= tail.size() && l.path.substr(l.path.size() - tail.size()) == tail) return l;
        return espaco::Leftover{espaco::Kind::Link, "ausente"};
    };
    CHECK(kind_of("ideia.org~").kind == espaco::Kind::Backup && kind_of("ideia.org~").removable);
    CHECK(kind_of("#perdida.org#").kind == espaco::Kind::AutoSave && !kind_of("#perdida.org#").removable);
    CHECK(kind_of(".ideia.org.swp").kind == espaco::Kind::Swap && !kind_of(".ideia.org.swp").removable);
    CHECK(kind_of("-abcdef").kind == espaco::Kind::Temporary && kind_of("-abcdef").removable);
    CHECK(kind_of("-vivo").kind == espaco::Kind::Temporary && !kind_of("-vivo").removable);
    CHECK(kind_of("senhas").kind == espaco::Kind::Link);
    CHECK(kind_of("senhas").note.find("/etc/passwd") != std::string::npos);
    // The history keeps its own house: nothing in .git is a leftover.
    for (const espaco::Leftover& l : r.leftovers) CHECK(l.path.find(".git/") == std::string::npos);

    // Without --confirmar, nothing goes.
    Context c{s.ws, "", false};
    Result listed;
    for (const Command& cmd : commands())
        if (cmd.name == "espaco limpa") listed = cmd.run(c, Arguments{{}, {}});
    EQUAL(listed.rows.size(), size_t{2});
    CHECK(files::is_file(notes + "/ideia.org~"));

    const auto gone = espaco::clean(s.ws);
    EQUAL(gone.size(), size_t{2});
    CHECK(!files::exists(notes + "/ideia.org~"));
    CHECK(files::exists(notes + "/#perdida.org#"));
    CHECK(!files::exists(notes + "/.studium-tmp-999999-abcdef"));
    CHECK(files::is_file(notes + "/.ideia.org.swp"));
    CHECK(files::is_directory(notes + "/.studium-tmp-" + std::to_string(::getpid()) + "-vivo"));
    CHECK(files::is_file(notes + "/ideia.org"));
    CHECK(files::is_file("/etc/passwd"));  // a link is never followed, and never removed

    CHECK(espaco::protect(s.ws) >= 2);
    r = espaco::survey(s.ws);
    CHECK(!r.exposed());
    EQUAL(r.open, size_t{0});
    ::stat((notes + "/ideia.org").c_str(), &st);
    EQUAL(st.st_mode & 0777, 0600u);
    ::lstat("/etc/passwd", &st);
    CHECK((st.st_mode & 0004) != 0);  // what the link points to is not touched

    // A document that is retired takes the copies of its editor along.
    files::write_atomic(notes + "/sai.org", "x\n");
    files::write_atomic(notes + "/sai.org~", "x\n");
    files::write_atomic(notes + "/#sai.org#", "x\n");
    EQUAL(espaco::drop_companions(notes + "/sai.org"), size_t{2});
    CHECK(files::is_file(notes + "/sai.org"));
}

// One table of settings: the screen, config define and config mostra read the same thing.
TEST(configuracao_geral_numa_tabela) {
    Space s;
    Context c{s.ws, "", false};
    const auto run = [&](std::string_view name, std::vector<std::string> words) {
        for (const Command& cmd : commands())
            if (cmd.name == name) return cmd.run(c, Arguments{std::move(words), {}});
        throw Error("Comando ausente");
    };
    // Every setting has a name, a place and a help line that fits a screen of 80 columns.
    std::set<std::string_view> names;
    for (const settings::Setting& st : settings::all()) {
        CHECK(names.insert(st.name).second);
        CHECK(!st.label.empty() && !st.section.empty());
        CHECK(text::width(st.help) <= 76);
        CHECK(st.kind == settings::Kind::Text || !st.options.empty());
    }
    // Choices take what people type: accents, case, "95 %" and "95%".
    run("config define", {"retencao", "95%"});
    EQUAL(s.ws.setting("retencao"), std::string("95"));
    run("config define", {"Retenção da Memoria", "85 %"});
    EQUAL(s.ws.setting("retencao"), std::string("85"));
    run("config define", {"cor", "Monocromático"});
    EQUAL(s.ws.setting("cor"), std::string("mono"));
    run("config define", {"mouse", "nao"});
    EQUAL(s.ws.setting("mouse"), std::string("não"));
    bool refused = false;
    try {
        run("config define", {"cor", "rosa"});
    } catch (const Error& e) {
        refused = std::string(e.what()).find("use auto, 24bit") != std::string::npos;
    }
    CHECK(refused);
    refused = false;
    try {
        run("config define", {"email", "marina"});
    } catch (const Error&) {
        refused = true;
    }
    CHECK(refused);
    run("config define", {"email", "marina@ufsc.br"});
    EQUAL(s.ws.setting("email"), std::string("marina@ufsc.br"));
    refused = false;
    try {
        run("config define", {"chave", s.path + "/nao-existe"});
    } catch (const Error& e) {
        refused = std::string(e.what()).find("não há uma chave SSH") != std::string::npos;
    }
    CHECK(refused);
    run("config define", {"chave", "nenhuma"});
    EQUAL(s.ws.setting("chave"), std::string("nenhuma"));
    run("config define", {"chave", "automática"});
    EQUAL(s.ws.setting("chave"), std::string(""));
    // config mostra lists them all, in the order of the screen.
    const Result shown = run("config mostra", {});
    EQUAL(shown.rows.size(), settings::all().size());
    EQUAL(shown.rows.front()[0], std::string("autor"));
    // The retention changes the interval Memoria gives: a higher chance of recall, sooner reviews.
    const auto second_interval = [](const memoria::Parameters& p) {
        const memoria::State first = memoria::schedule(memoria::State{}, 3, Date::from(2027, 3, 22), p);
        const memoria::State second = memoria::schedule(first, 3, *first.due, p);
        return *second.due - *first.due;
    };
    run("config define", {"retencao", "90"});
    const int at90 = second_interval(memoria::parameters(s.ws.root()));
    run("config define", {"retencao", "95"});
    const memoria::Parameters p95 = memoria::parameters(s.ws.root());
    EQUAL(p95.retention, 0.95);
    CHECK(second_interval(p95) < at90);
}

TEST(estrutura_do_projeto) {
    Space s;
    const Project p = s.simple();
    EQUAL(p.visibility, std::string("private"));
    const std::string root = s.ws.project_path("tcc");
    for (const Module& m : kModules) CHECK(files::is_directory(files::join(root, m.name)));
    CHECK(files::read(root + "/projeto.org").find("Rede heterogênea") != std::string::npos);
    EQUAL(s.ws.projects().size(), size_t{1});
}

TEST(projeto_repetido_preserva_dados) {
    Space s;
    s.simple();
    const std::string file = s.ws.project_path("tcc") + "/projeto.org";
    files::write_atomic(file, "dado original");
    THROWS(s.simple());
    EQUAL(files::read(file), std::string("dado original"));
}

TEST(modelos_cobrem_os_modulos) {
    Space s;
    s.simple();
    for (const Template& t : kTemplates) {
        const Document d = s.ws.new_document("tcc", "Estudo " + std::string(t.key), t.key);
        const std::string content = files::read(s.ws.document_path("tcc", d.path));
        CHECK(text::starts_with(d.path, t.folder));
        CHECK(content.find("#+STUDIUM_VISIBILITY: private") != std::string::npos);
        CHECK(content.find("#+AUTHOR: Marina Duarte") != std::string::npos);
        CHECK(content.find("{{title}}") == std::string::npos);
    }
    const Document trick = s.ws.new_document("tcc", "{{author}} no título", "nota");
    CHECK(files::read(s.ws.document_path("tcc", trick.path)).find("#+TITLE: {{author}} no título") !=
          std::string::npos);
}

TEST(documento_repetido_preserva_dados) {
    Space s;
    s.simple();
    const Document d = s.ws.new_document("tcc", "Análise");
    files::write_atomic(s.ws.document_path("tcc", d.path), "dados");
    THROWS(s.ws.new_document("tcc", "Analise"));
    EQUAL(files::read(s.ws.document_path("tcc", d.path)), std::string("dados"));
}

TEST(busca_literal) {
    Space s;
    s.simple();
    const Document d = s.ws.new_document("tcc", "Análise de CAN");
    files::write_atomic(s.ws.document_path("tcc", d.path), "primeira\nSincronização [CAN]\nSINCRONIZAÇÃO [CAN]\n");
    const auto found = s.ws.search("sincronização [can]");
    EQUAL(found.size(), size_t{2});
    if (found.size() == 2) {
        EQUAL(found[0].line, 2);
        EQUAL(found[1].line, 3);
    }
    EQUAL(s.ws.search("[CAN]", "tcc", 1).size(), size_t{1});
    CHECK(s.ws.search("sincronizacao").empty());
    THROWS(s.ws.search(""));
    THROWS(s.ws.search("x", "", 0));
}

TEST(links_e_caminhos_recusados) {
    Space s;
    s.simple();
    const std::string outside = s.path + "/fora.org";
    files::write_new(outside, "SEGREDO");
    CHECK(::symlink(outside.c_str(), (s.ws.project_path("tcc") + "/Notae/escape.org").c_str()) == 0);
    THROWS(s.ws.document_path("tcc", "Notae/escape.org"));
    THROWS(s.ws.document_path("tcc", "../../fora.org"));
    THROWS(s.simple("../escape"));
    CHECK(s.ws.search("SEGREDO").empty());
}

TEST(fifo_e_arquivo_grande_nao_sao_lidos) {
    Space s;
    s.simple();
    const std::string folder = s.ws.project_path("tcc") + "/Notae";
    ::mkfifo((folder + "/pipe.org").c_str(), 0600);
    files::write_new(folder + "/grande.org", "SEGREDO" + std::string(2'000'001, 'x'));
    CHECK(s.ws.search("SEGREDO").empty());
    for (const Document& d : s.ws.documents("tcc")) CHECK(d.path != "Notae/pipe.org");
}

TEST(listagem_sem_ocultos_nem_metadados) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::write_new(root + "/.oculto", "x");
    files::write_new(root + "/Notae/arquivo.pdf", "%PDF");
    const auto items = s.ws.list("tcc");
    EQUAL(items.size(), kModules.size() + 1);
    const auto pdf = s.ws.list("tcc", "Notae");
    CHECK(pdf.size() == 1 && !pdf[0].readable);
    THROWS(s.ws.list("tcc", ".."));
}

TEST(projeto_da_versao_0_1_1) {
    Space s;
    s.simple();
    const std::string file = s.ws.project_path("tcc") + "/project.json";
    files::write_atomic(
        file,
        "{\n  \"id\": \"tcc\",\n  \"title\": \"Antigo\",\n  \"description\": \"\",\n  \"created\": \"2026-01-05T10:00:00-03:00\",\n"
        "  \"status\": \"ativo\",\n  \"visibility\": \"private\",\n  \"schema_version\": 1\n}\n");
    Project p = s.ws.project("tcc");
    EQUAL(p.schema, 1);
    EQUAL(p.start_date().iso(), std::string("2026-01-05"));
    p.advisor = "Profa. Lima";
    s.ws.save(p);
    EQUAL(s.ws.project("tcc").schema, 2);
    EQUAL(s.ws.project("tcc").advisor, std::string("Profa. Lima"));
    files::write_atomic(file, "{\"id\":\"tcc\",\"title\":\"Futuro\",\"description\":\"\",\"schema_version\":9}");
    THROWS(s.ws.project("tcc"));
}

TEST(referencias_bibtex) {
    Space s;
    s.simple();
    files::write_atomic(
        s.ws.project_path("tcc") + "/Bibliotheca/referencias.bib",
        "% comentário com e@mail\n@string{acm = {ACM}}\n@article{lamport1978time,\n  author = {Leslie Lamport},\n"
        "  booktitle = {Errado},\n  title = {Time, {Clocks} and\n   Ordering},\n  year = 1978\n}\n@book{sem-ano, title=\"Outro\"}\n");
    const auto refs = s.ws.references("tcc");
    EQUAL(refs.size(), size_t{2});
    if (refs.size() == 2) {
        EQUAL(refs[0].key, std::string("lamport1978time"));
        EQUAL(refs[0].title, std::string("Time, Clocks and Ordering"));
        EQUAL(refs[0].year, std::string("1978"));
        EQUAL(refs[1].title, std::string("Outro"));
    }
}

TEST(contagem_de_palavras) {
    EQUAL(
        count_words(
            "#+TITLE: Não conta\n* Um título\nDuas palavras.\n#+begin_src c\nint x;\n#+end_src\nmais — três-hifens aqui\n"),
        7L);
}

// ---------------------------------------------------------------- agenda

TEST(agenda_reconhece_org) {
    const auto e = parse_org_entries(
        "#+TODO: FAZER ESPERA | FEITO\n* Plano\n** FAZER [#A] Entregar :entrega:\nDEADLINE: <2027-06-30 qua> SCHEDULED: <2027-06-01>\n"
        "** FEITO Ler\n   SCHEDULED: <2027-01-05 ter 09:00-10:30 +1w>\n** Congresso <2027-05-14 sex>\n** Sem data\ntexto\n"
        "#+begin_example\n** TODO Exemplo\n<2027-01-01>\n#+end_example\n",
        "Agenda/agenda.org");
    EQUAL(e.size(), size_t{3});
    if (e.size() != 3) return;
    EQUAL(e[0].title, std::string("Entregar"));
    CHECK(e[0].kind == EntryKind::Delivery && e[0].open());
    EQUAL(e[0].date.iso(), std::string("2027-06-30"));  // DEADLINE prevails
    CHECK(e[1].done);
    EQUAL(e[1].time.value_or(-1), 540);
    CHECK(e[2].kind == EntryKind::Event);
    EQUAL(e[2].title, std::string("Congresso"));
}

TEST(agenda_altera_somente_o_necessario) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    const std::string original =
        "#+TITLE: Agenda\n# comentário meu\n\n* Planejamento\n** TODO Ler artigo   :leitura:\n   SCHEDULED: <2027-04-01 qui 14:00 +1w>\n"
        "   :PROPERTIES:\n   :EFFORT: 2h\n   :END:\n   Uma observação minha.\n* Atividades\nTexto livre.\n";
    files::write_atomic(root + "/Agenda/agenda.org", original);
    Agenda a(root);
    a.load();
    EQUAL(a.entries().size(), size_t{1});
    EQUAL(a.entries()[0].note, std::string("Uma observação minha."));

    a.move(a.entries()[0], Date::from(2027, 4, 5));
    std::string expected = original;
    expected.replace(expected.find("2027-04-01 qui"), 14, "2027-04-05 seg");
    EQUAL(files::read(root + "/Agenda/agenda.org"), expected);

    a.toggle_done(a.entries()[0]);
    CHECK(files::read(root + "/Agenda/agenda.org")
              .find("** DONE Ler artigo   :leitura:\n   CLOSED: [2027-03-22 seg 13:42] SCHEDULED:") !=
          std::string::npos);
    a.toggle_done(a.entries()[0]);
    EQUAL(files::read(root + "/Agenda/agenda.org"), expected);

    a.add({EntryKind::Milestone, "Qualificação", Date::from(2027, 5, 3), {}, {}});
    a.remove(*a.find(a.entries()[1].id));
    EQUAL(files::read(root + "/Agenda/agenda.org"), expected);
}

TEST(agenda_percebe_mudanca_externa) {
    Space s;
    s.simple();
    Agenda a(s.ws.project_path("tcc"));
    a.add({EntryKind::Task, "Escrever", Date::from(2027, 4, 1), {}, {}});
    const Entry old = a.entries()[0];
    const std::string file = s.ws.project_path("tcc") + "/Agenda/agenda.org";
    files::write_atomic(file, "linha nova\n" + files::read(file));
    a.move(old, Date::from(2027, 4, 2));  // the heading moved, but is still unique
    EQUAL(a.entries()[0].date.iso(), std::string("2027-04-02"));
    std::string changed = files::read(file);
    changed.replace(changed.find("Escrever"), 8, "Reescrever");
    files::write_atomic(file, changed);
    THROWS(a.toggle_done(old));
}

// ORD-003: a heading with ":ID:" (org-id) is the same entry after its title, date and file change; the same
// ":ID:" copied to another heading names only the first, and the copy goes by its hash.
TEST(ord_003_compromisso_com_identificador) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::write_atomic(
        root + "/Agenda/agenda.org",
        "* TODO Qualificação\nDEADLINE: <2027-05-03 seg>\n:PROPERTIES:\n:ID:       qualificacao-1\n:END:\n"
        "* TODO Sem identificador\nSCHEDULED: <2027-05-04 ter>\n");
    Agenda a(root);
    a.load();
    EQUAL(a.entries().size(), size_t{2});
    CHECK(a.find("qualificacao-1") && a.find("qualificacao-1")->written_id);
    const std::string hashed = a.entries()[1].id;
    CHECK(!a.entries()[1].written_id && hashed.size() == 5);
    files::write_atomic(root + "/Agenda/agenda.org", "* TODO Sem identificador\nSCHEDULED: <2027-05-04 ter>\n");
    files::write_atomic(root + "/Notae/banca.org",
                        "* TODO Qualificação da banca\nDEADLINE: <2027-06-01 ter>\n:PROPERTIES:\n:ID: qualificacao-1\n"
                        ":END:\n* Cópia\n<2027-06-02 qua>\n:PROPERTIES:\n:ID: qualificacao-1\n:END:\n");
    a.load();
    const Entry* moved = a.find("qualificacao-1");
    CHECK(moved && moved->path == "Notae/banca.org" && moved->title == "Qualificação da banca" &&
          moved->date.iso() == "2027-06-01");
    int copies = 0;
    for (const Entry& e : a.entries()) copies += e.title == "Cópia" && !e.written_id && e.id != "qualificacao-1";
    EQUAL(copies, 1);
    CHECK(a.find(hashed) && a.find(hashed)->title == "Sem identificador");
}

TEST(marcos_propostos) {
    for (const Nature& n : natures()) {
        const Date start = Date::from(2027, 2, 1), end = Date::from(2027, 11, 30);
        Date previous = start;
        const auto plan = suggested_milestones(n, start, end);
        EQUAL(plan.size(), n.plan.size());
        for (const auto& [title, date] : plan) {
            CHECK(date > previous && date < end);
            CHECK(date.weekday() < 5);
            previous = date;
        }
    }
    CHECK(suggested_milestones(natures()[0], Date::from(2027, 2, 1), Date::from(2027, 2, 5)).empty());
}

TEST(entrada_em_uma_linha) {
    const Date today = Date::from(2026, 12, 21);
    const auto q = parse_quick_entry("Reunião com a orientação 23/12 às 14h", today);
    EQUAL(q.title, std::string("Reunião com a orientação"));
    CHECK(q.date && q.date->iso() == "2026-12-23");
    EQUAL(q.time.value_or(-1), 840);
    const auto r = parse_quick_entry("Entregar capítulo 3 em 30 de junho de 2027", today);
    EQUAL(r.title, std::string("Entregar capítulo 3"));
    CHECK(r.date && r.date->iso() == "2027-06-30");
    const auto n = parse_quick_entry("Ler capítulo 3", today);
    CHECK(!n.date && !n.time);
    EQUAL(n.title, std::string("Ler capítulo 3"));
}

// ---------------------------------------------------------------- versions

TEST(versoes_no_git_local) {
    Space s;
    s.complete();
    Session session(s.ws, "tcc");
    History h(session.root);
    h.load();
    EQUAL(h.versions().size(), size_t{4});
    EQUAL(h.branch(), std::string("main"));
    EQUAL(h.versions()[0].summary, std::string("Agenda: compromissos de março"));
    EQUAL(h.versions()[0].author, std::string("Marina Duarte"));
    EQUAL(h.pending().size(), size_t{1});
    EQUAL(h.state("Notae/arbitragem.org"), 'M');
    EQUAL(h.state("Notae"), 'M');
    EQUAL(int(h.state("Memoria")), 0);
    session.adopt(h);
    CHECK(session.mark(Date::from(2027, 3, 18)).lines > 60);
    CHECK(session.mark(Date::from(2027, 6, 30)).kind == EntryKind::Delivery);
    CHECK(session.mark(Date::from(2027, 3, 19)).late);
}

TEST(restaurar_nao_perde_nada) {
    Space s;
    s.complete();
    const std::string root = s.ws.project_path("tcc"), file = root + "/Notae/arbitragem.org";
    History h(root);
    h.load();
    const std::string id = h.versions()[1].id;
    const std::string current = files::read(file);
    h.restore(id, "Notae/arbitragem.org", "Marina Duarte");
    CHECK(files::read(file) != current);
    EQUAL(h.versions()[0].summary, "Restaurado Notae/arbitragem.org da versão " + id);
    h.restore(h.versions()[1].id, "Notae/arbitragem.org", "Marina Duarte");
    EQUAL(files::read(file), current);
    THROWS(h.restore("--exec", "x", "a"));
    THROWS(h.restore(id, "../fora", "a"));
}

TEST(versao_parcial_e_arquivo_grande) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.start("Marina Duarte");
    files::write_new(root + "/Notae/a b.org", "um\n");
    files::write_new(root + "/Notae/ção.org", "dois\n");
    CHECK(!h.record("Só um", "M", {"Notae/a b.org"}).empty());
    EQUAL(h.pending().size(), size_t{1});
    EQUAL(h.pending()[0].path, std::string("Notae/ção.org"));
    {
        std::string big(1 << 20, 'x');
        for (int i = 0; i < 21; ++i) {
            FILE* f = std::fopen((root + "/Investigatio/Dados/medicao.csv").c_str(), "a");
            std::fwrite(big.data(), 1, big.size(), f);
            std::fclose(f);
        }
    }
    h.record("Com dado grande", "M");
    EQUAL(h.skipped().size(), size_t{1});
    EQUAL(h.versions()[0].files.size(), size_t{1});
    CHECK(h.record("Nada", "M").empty());
}

int main(int argc, char** argv) { return check::run(argc, argv); }

TEST(tutorial_espaco_isolado) {
    fixture::Temporary tmp;
    Workspace real(tmp.path + "/real");
    Context ctx{real, "", false};
    Result r;
    for (const Command& cmd : commands())
        if (cmd.name == "tutorial iniciar") r = cmd.run(ctx, Arguments{});
    CHECK(!files::exists(real.root()));
    const auto start = r.message.find(files::state_root() + "/tutoriais/studium-tutorial-");
    CHECK(start != std::string::npos);
    const auto stop = r.message.find("/Studium", start);
    CHECK(stop != std::string::npos);
    const std::string parent = r.message.substr(start, stop - start);
    Workspace example(parent + "/Studium");
    CHECK(example.initialized() && example.has_project("exemplo"));
    CHECK(files::is_file(parent + "/GUIA.txt") && files::is_file(parent + "/fonte.txt"));
    CHECK(r.text.find("referencia nova") != std::string::npos);
    files::remove_tree(parent);
}

// Run the actual editor when installed; the CI Release job requires all three.
TEST(editores_reais_linha_e_integracao) {
    Space space;
    space.simple();
    const std::string path = space.ws.project_path("tcc") + "/Notae/edição de teste.org";
    files::write_new(path, "#+TITLE: Teste\n\nTerceira linha.\nQuarta linha.\n");
    for (const std::string name : {"emacs", "vim", "nvim"}) {
        const std::string bin = process::which(name);
        if (bin.empty()) {
            std::printf("        %s indisponível; integração real não executada.\n", name.c_str());
            CHECK(!std::getenv("STUDIUM_REQUIRE_EDITORS"));
            continue;
        }
        std::vector<std::string> editor{bin};
        if (name == "emacs")
            editor.insert(editor.end(), {"-Q", "--batch"});
        else if (name == "vim")
            editor.insert(editor.end(), {"-N", "-u", "NORC", "-i", "NONE", "-n", "--not-a-term"});
        else
            editor.insert(editor.end(), {"--headless", "-u", "NORC", "-i", "NONE", "-n"});
        auto argv = editors::open_command(editor, path, 3);
        const std::string result = space.path + "/editor-" + name;
        if (name == "emacs") argv.insert(argv.end(), {"--eval", ""});
        // Vim executes -c commands in order after reading a file; +3 precedes these.
        else
            argv.insert(argv.end(),
                        {"-c", "call writefile([string(line('.')), string(exists(':Studium'))], $STUDIUM_TEST_RESULT)",
                         "-c", "qa!"});
        if (name == "emacs") {
            // Evaluate in the selected document buffer, before opening the auxiliary output.
            argv.back() =
                "(let ((state (format \"%d\\n%s\\n\" (line-number-at-pos) (if (featurep 'studium) 2 0)))) (with-temp-file (getenv \"STUDIUM_TEST_RESULT\") (insert state)))";
        }
        process::Options options;
        options.timeout = std::chrono::seconds(30);
        options.directory = space.ws.project_path("tcc");
        options.extra = {{"STUDIUM_BIN", STUDIUM_BINARY}, {"STUDIUM_TEST_RESULT", result}};
        std::printf("        editor: %s (%s)\n", name.c_str(), bin.c_str());
        const auto out = process::run(argv, options);
        if (!out.ok()) check::fail(__FILE__, __LINE__, name + ": " + out.reason() + " " + out.err);
        EQUAL(files::read(result), std::string("3\n2\n"));
    }
}
