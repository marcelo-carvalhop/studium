#include <sys/stat.h>
#include <unistd.h>

#include "app/session.hpp"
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
    struct stat st{};
    ::stat(s.ws.root().c_str(), &st);
    EQUAL(st.st_mode & 0777, 0700u);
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
    CHECK(files::read(s.ws.document_path("tcc", trick.path)).find("#+TITLE: {{author}} no título") != std::string::npos);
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
    if (found.size() == 2) { EQUAL(found[0].line, 2); EQUAL(found[1].line, 3); }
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
    files::write_atomic(file, "{\n  \"id\": \"tcc\",\n  \"title\": \"Antigo\",\n  \"description\": \"\",\n  \"created\": \"2026-01-05T10:00:00-03:00\",\n"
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
    files::write_atomic(s.ws.project_path("tcc") + "/Bibliotheca/referencias.bib",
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
    EQUAL(count_words("#+TITLE: Não conta\n* Um título\nDuas palavras.\n#+begin_src c\nint x;\n#+end_src\nmais — três-hifens aqui\n"), 7L);
}

// ---------------------------------------------------------------- agenda

TEST(agenda_reconhece_org) {
    const auto e = parse_org_entries(
        "#+TODO: FAZER ESPERA | FEITO\n* Plano\n** FAZER [#A] Entregar :entrega:\nDEADLINE: <2027-06-30 qua> SCHEDULED: <2027-06-01>\n"
        "** FEITO Ler\n   SCHEDULED: <2027-01-05 ter 09:00-10:30 +1w>\n** Congresso <2027-05-14 sex>\n** Sem data\ntexto\n"
        "#+begin_example\n** TODO Exemplo\n<2027-01-01>\n#+end_example\n", "Agenda/agenda.org");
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
    const std::string original = "#+TITLE: Agenda\n# comentário meu\n\n* Planejamento\n** TODO Ler artigo   :leitura:\n   SCHEDULED: <2027-04-01 qui 14:00 +1w>\n"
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
    CHECK(files::read(root + "/Agenda/agenda.org").find("** DONE Ler artigo   :leitura:\n   CLOSED: [2027-03-22 seg 13:42] SCHEDULED:") != std::string::npos);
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
