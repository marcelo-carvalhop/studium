// Ordinatio (0.16.0): the search index and the filters (ORD-005, ORD-006), the session (ORD-007), the commands and
// their exit codes (ORD-010), the keys (UX-001 to UX-003), undo (UX-006) and the plain output (UX-008).
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <set>
#include <thread>

#include "app/app.hpp"
#include "app/launcher.hpp"
#include "app/manutencao.hpp"
#include "app/retomada.hpp"
#include "app/teclas.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/process.hpp"
#include "app/cli.hpp"
#include "check.hpp"
#include "core/history.hpp"
#include "core/indice.hpp"
#include "core/memoria.hpp"
#include "core/notae.hpp"
#include "fixture.hpp"
#include "ui/table.hpp"
#include "ui/theme.hpp"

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
Result run_named(Context& c, std::string_view name, std::vector<std::string> words,
                 std::map<std::string, std::string, std::less<>> options = {}) {
    return run(c, name, std::move(words), std::move(options));
}

std::vector<std::string> where(const indice::Page& p) {
    std::vector<std::string> out;
    for (const indice::Hit& h : p.hits) out.push_back(h.path + ":" + std::to_string(h.line));
    return out;
}

indice::Page find(const Workspace& w, std::string_view expression, std::vector<std::string> scopes = {"tcc"},
                  int limit = 100, int page = 1, bool accents = true) {
    indice::Query q = indice::parse(expression, Date::from(2027, 3, 22));
    q.accents = accents;
    return indice::search(w, scopes, q, limit, page);
}

bool has(const std::vector<std::string>& v, std::string_view s) { return std::find(v.begin(), v.end(), s) != v.end(); }

std::string swapped(std::string text, std::string_view from, std::string_view to) {
    const size_t at = text.find(from);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}

// A project with documents for every filter, a copy that must not be found and a second project.
struct Corpus {
    Space s;
    std::string root;
    Corpus() {
        s.simple();
        root = s.ws.project_path("tcc");
        files::write_new(root + "/Notae/arbitragem.org",
                         "#+TITLE: Arbitragem\n#+AUTHOR: Marina Duarte\n#+DATE: 2027-03-01\n#+FILETAGS: :can:rede:\n\n"
                         "A prioridade é do identificador.\n");
        files::make_directories(root + "/Notae/Versoes");
        files::write_new(root + "/Notae/Versoes/arbitragem.org", "A prioridade é do identificador.\n");
        files::write_new(
            root + "/Scriptorium/cap1.org",
            "#+TITLE: Capítulo 1\n#+DATE: 2027-03-10\n\nAção e reação no barramento CAN-FD.\n中文 também.\n");
        files::write_new(root + "/Notae/acao.md", "# Sem acento\n\nA acao, escrita sem acento.\n");
    }
};

}  // namespace

// ORD-005 and ORD-006: the text as written, the filters, Unicode and accents; copies never found; the scope of
// each search; the current text always, after edits, moves and removals.
TEST(ord_005_006_busca_com_indice) {
    Corpus k;
    const Workspace& w = k.s.ws;
    CHECK(where(find(w, "prioridade")) == std::vector<std::string>{"Notae/arbitragem.org:6"});
    CHECK(where(find(w, "tipo:notae etiqueta:can")) == std::vector<std::string>{"Notae/arbitragem.org:0"});
    CHECK(where(find(w, "autor:duarte prioridade")) == std::vector<std::string>{"Notae/arbitragem.org:6"});
    CHECK(where(find(w, "tipo:texto")) == std::vector<std::string>{"Scriptorium/cap1.org:0"});
    CHECK(where(find(w, "desde:2027-03-05 tipo:scriptorium")) == std::vector<std::string>{"Scriptorium/cap1.org:0"});
    CHECK(where(find(w, "ate:01/03/2027 etiqueta:rede")) == std::vector<std::string>{"Notae/arbitragem.org:0"});
    CHECK(find(w, "ate:2027-02-28 etiqueta:rede").hits.empty());
    CHECK(where(find(w, "em:Scriptorium ação")) == std::vector<std::string>{"Scriptorium/cap1.org:4"});
    // Upper and lower case alike; accents count, unless the person says otherwise.
    CHECK(where(find(w, "AÇÃO E")) == std::vector<std::string>{"Scriptorium/cap1.org:4"});
    CHECK(where(find(w, "acao")) == std::vector<std::string>{"Notae/acao.md:3"});
    const auto loose = where(find(w, "acao", {"tcc"}, 100, 1, false));
    CHECK(has(loose, "Notae/acao.md:3") && has(loose, "Scriptorium/cap1.org:4"));
    CHECK(where(find(w, "中文")) == std::vector<std::string>{"Scriptorium/cap1.org:5"});
    CHECK(where(find(w, "can-fd")) == std::vector<std::string>{"Scriptorium/cap1.org:4"});
    CHECK(find(w, "nada disso existe").hits.empty());
    // An unknown filter is text, as before the filters existed; a filter without value or a bad date is refused.
    CHECK(find(w, "hora:certa").hits.empty());
    THROWS(indice::parse("tipo:", Date::from(2027, 3, 22)));
    THROWS(indice::parse("desde:31/02/2027", Date::from(2027, 3, 22)));
    THROWS(find(w, ""));

    // Edited, renamed, moved and removed: the search sees the files as they are.
    files::write_atomic(k.root + "/Notae/arbitragem.org", swapped(files::read(k.root + "/Notae/arbitragem.org"),
                                                                  "#+TITLE: Arbitragem", "#+TITLE: Arbitragem no CAN"));
    const indice::Page renamed = find(w, "prioridade");
    CHECK(renamed.hits.size() == 1 && renamed.hits[0].title == "Arbitragem no CAN");
    files::make_directories(k.root + "/Notae/Acervo");
    files::rename(k.root + "/Notae/arbitragem.org", k.root + "/Notae/Acervo/arbitragem.org");
    CHECK(where(find(w, "prioridade")) == std::vector<std::string>{"Notae/Acervo/arbitragem.org:6"});
    files::write_atomic(k.root + "/Notae/Acervo/arbitragem.org", "#+TITLE: Outra\n\nSem a palavra.\n");
    CHECK(find(w, "prioridade").hits.empty());
    files::remove_file(k.root + "/Notae/Acervo/arbitragem.org");
    CHECK(find(w, "palavra").hits.empty());
}

// ORD-005: an index removed or broken is made again, the same as one kept up to date; one that cannot be written
// leaves the search working.
TEST(ord_005_indice_descartavel) {
    Corpus k;
    indice::Index kept(k.s.ws, "tcc");
    const int all = kept.refresh();
    CHECK(all >= 3);
    for (const indice::Doc& d : kept.docs()) CHECK(!text::starts_with(d.path, "Notae/Versoes"));  // a copy
    CHECK(files::is_file(kept.cache()));
    struct stat st {};
    CHECK(::stat(kept.cache().c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
    CHECK(text::starts_with(kept.cache(), k.s.path + "/casa/.cache/studium/indice/"));
    indice::Index again(k.s.ws, "tcc");
    CHECK(again.from_cache());
    EQUAL(again.refresh(), 0);  // nothing changed: nothing read
    files::write_atomic(k.root + "/Notae/nova.org", "Uma nota nova.\n");
    EQUAL(again.refresh(), 1);  // only what changed
    // Broken: thrown away and made again.
    files::write_replacing(again.cache(), "studium-indice 1\nraiz\tisto não é a pasta\nD\tquebrado\n");
    indice::Index broken(k.s.ws, "tcc");
    CHECK(!broken.from_cache() && broken.problem().find("refeito") != std::string::npos);
    EQUAL(broken.refresh(), all + 1);
    // Made from nothing: the same documents and words as the one kept up to date.
    indice::Index fresh(k.s.ws, "tcc");
    fresh.rebuild();
    indice::Index incremental(k.s.ws, "tcc");
    incremental.refresh();
    EQUAL(fresh.docs().size(), incremental.docs().size());
    for (size_t i = 0; i < fresh.docs().size(); ++i) {
        CHECK(fresh.docs()[i].path == incremental.docs()[i].path);
        CHECK(fresh.docs()[i].words == incremental.docs()[i].words);
        CHECK(fresh.docs()[i].tags == incremental.docs()[i].tags);
    }
    // A cache that cannot be written: the search still answers.
    files::remove_file(fresh.cache());
    files::make_directories(fresh.cache());  // a folder where the file would go
    CHECK(where(find(k.s.ws, "prioridade")) == std::vector<std::string>{"Notae/arbitragem.org:6"});
    indice::Index blocked(k.s.ws, "tcc");
    blocked.refresh();
    CHECK(blocked.problem().find("não gravado") != std::string::npos);
    files::remove_tree(fresh.cache());
}

// ORD-006: many results come in pages; a project's search has only that project, the Diarium only when asked and
// the two together only when both are asked.
TEST(ord_006_paginas_e_escopos) {
    Corpus k;
    std::string many;
    for (int i = 1; i <= 12; ++i) many += "linha repetida " + std::to_string(i) + "\n";
    files::write_new(k.root + "/Notae/muitas.org", many);
    const indice::Page first = find(k.s.ws, "repetida", {"tcc"}, 5, 1);
    CHECK(first.hits.size() == 5 && first.more && first.hits[0].line == 1);
    const indice::Page third = find(k.s.ws, "repetida", {"tcc"}, 5, 3);
    CHECK(third.hits.size() == 2 && !third.more && third.hits[1].line == 12);
    CHECK(find(k.s.ws, "repetida", {"tcc"}, 5, 4).hits.empty());

    Context c{k.s.ws, "tcc", false};
    run(c, "projeto novo", {"Outro"}, {{"id", "outro"}});
    files::write_new(k.s.ws.project_path("outro") + "/Notae/privada.org", "#+TITLE: Privada\n\nsegredo do outro\n");
    files::make_directories(k.s.ws.root() + "/Diarium/2027");
    files::write_new(k.s.ws.root() + "/Diarium/2027/2027-03-01.org", "#+TITLE: Diário\n\nsegredo do diário\n");
    CHECK(run(c, "busca", {"segredo"}).rows.empty());
    const Result everywhere = run(c, "busca", {"segredo"}, {{"todos", ""}});
    EQUAL(everywhere.rows.size(), size_t{1});
    CHECK(everywhere.rows[0][0] == "outro/Notae/privada.org:3");
    const Result diary = run(c, "busca", {"segredo"}, {{"diario", ""}});
    CHECK(diary.rows.size() == 1 && diary.rows[0][0] == "Diarium/2027/2027-03-01.org:3");
    CHECK(diary.json.items()[0].str("scope") == "diario" && diary.json.items()[0].str("project").empty());
    EQUAL(run(c, "busca", {"segredo"}, {{"diario", ""}, {"todos", ""}}).rows.size(), size_t{2});
    // The fields the editors read, as in 0.15.
    const Result json = run(c, "busca", {"prioridade"});
    const Json& item = json.json.items().at(0);
    CHECK(item.str("project") == "tcc" && item.str("relative") == "Notae/arbitragem.org" && item.num("line") == 6 &&
          item.str("excerpt") == "A prioridade é do identificador.");
    CHECK(run(c, "busca", {"repetida"}, {{"limite", "5"}}).message == "Há mais: --pagina 2.");
}

// ORD-006: the panel shows what the shell finds, with the same grammar.
TEST(ord_006_painel_igual_ao_shell) {
    Corpus k;
    Screen s(k.s.ws, 100, 30, "tcc/busca/ação tipo:scriptorium");
    EQUAL(s.code(), 190);
    CHECK(s.shows("Scriptorium/cap1.org") && !s.shows("Notae/acao.md"));
    Screen bad(k.s.ws, 100, 30, "tcc/busca");
    bad.type("tipo:");
    CHECK(bad.shows("Filtro sem valor: tipo:"));
}

// UX-003: only the command lines made of names the Studium gave are kept; nothing of the research, of the diary or
// of the configuration. The session recalls everything; the file, only what may stay; clearing it touches nothing
// else, and "desligado" keeps nothing.
TEST(ux_003_historico_de_comandos) {
    for (const char* kept : {"memoria mostra 1619f880", "referencia ficha lamport1978", "versao lista --limite 5",
                             "memoria lista --json", "tarefas lista", "ir tcc/memoria", "agenda conclui 363fb"})
        if (!keep_in_history(kept)) check::fail(kept, 0, "deveria ficar no histórico");
    for (const char* dropped :
         {"busca segredo", "diario nova Um dia difícil", "nota nova Meu título", "agenda nova Reunião 23/12",
          "config define email pessoa@exemplo.org", "memoria novo Qual é a pergunta?",
          "referencia exporta csv --saida Bibliotheca/Exportacoes/x.csv", "comando-que-nao-existe",
          "notae captura uma ideia --tipo post-it"})
        if (keep_in_history(dropped)) check::fail(dropped, 0, "não deveria ficar no histórico");

    Space s;
    s.complete();
    const std::string file = s.ws.root() + "/.studium/historico";
    {
        Screen screen(s.ws, 100, 30, "tcc");
        screen.press({":"}).type("busca segredo").press({"enter"});
        screen.press({":"}).type("memoria lista").press({"enter"});
        CHECK(files::read(file).find("memoria lista") != std::string::npos);
        CHECK(files::read(file).find("segredo") == std::string::npos);
        screen.press({":", "up", "up"});
        CHECK(screen.shows("busca segredo"));  // recalled while the interface runs
        screen.press({"esc"});
    }
    {
        Screen again(s.ws, 100, 30, "tcc");
        again.press({":", "up"});
        CHECK(again.shows("memoria lista") && !again.shows("segredo"));
        again.press({"esc"});
    }
    Context c{s.ws, "tcc", false};
    CHECK(run(c, "comandos lista", {}).rows.size() == 1);
    const std::string research = files::read(s.ws.project_path("tcc") + "/Agenda/agenda.org");
    run(c, "comandos limpa", {});
    CHECK(!files::exists(file));
    EQUAL(files::read(s.ws.project_path("tcc") + "/Agenda/agenda.org"), research);
    run(c, "config define", {"historico", "desligado"});
    {
        Screen off(s.ws, 100, 30, "tcc");
        off.press({":"}).type("memoria lista").press({"enter"});
    }
    CHECK(!files::exists(file));
}

// UX-004: the cursor and the pending operations follow the row's key when the rows are made again; a row that left
// is said, never replaced in silence by its neighbour; a cursor the panel moved itself is kept.
TEST(ux_004_selecao_pela_chave) {
    ui::Table t;
    t.operations = {{'d', "remover", true}};
    const auto rows = [&](std::initializer_list<const char*> keys) {
        t.rows.clear();
        for (const char* k : keys) t.rows.push_back({{{k}}, k});
        t.clamp();
    };
    rows({"a", "b", "c", "d"});
    t.handle(Key::of(U'j'));
    t.handle(Key::of(U'j'));
    EQUAL(t.selected_key(), std::string("c"));
    rows({"novo", "a", "b", "c", "d"});  // a row before it: the cursor goes with "c"
    EQUAL(t.selected_key(), std::string("c"));
    EQUAL(t.cursor, 3);
    t.handle(Key::of(U'd'));  // pending on "c"; the cursor goes on to "d"
    EQUAL(t.selected_key(), std::string("d"));
    rows({"d", "c", "b"});  // reordered: the pending operation stays on "c"
    const auto run = t.handle(Key::of(Key::Enter)).run;
    CHECK(run.size() == 1 && t.rows[size_t(run[0].first)].key == "c");
    t.handle(Key::of(U'd'));  // on "d", which is where the cursor was kept
    rows({"b", "c"});         // "d" left with its pending operation: undone and said
    CHECK(t.pending_text().find("saiu da lista") != std::string::npos);
    CHECK(t.handle(Key::of(Key::Enter)).run.empty());
    t.cursor = 0;  // moved by the panel itself
    t.clamp();
    EQUAL(t.selected_key(), std::string("b"));
    CHECK(t.select("c") && t.cursor == 1 && !t.select("z"));
    // The list can become empty (filter/refresh), then repopulate with an unrelated target.
    t.handle(Key::of(U'd'));
    rows({});
    CHECK(t.pending_text().find("desfeita") != std::string::npos);
    rows({"outro"});
    CHECK(t.handle(Key::of(Key::Enter)).run.empty());
    // A keyed selection must never degrade to an unkeyed positional action.
    t.handle(Key::of(U'd'));
    t.rows = {{{{"sem chave"}}}};
    t.clamp();
    CHECK(t.handle(Key::of(Key::Enter)).run.empty());

    // Ambiguous identifiers cannot redirect an existing operation or receive a new one.
    rows({"unique", "other"});
    t.select("unique");
    t.handle(Key::of(U'd'));
    rows({"unique", "unique"});
    CHECK(t.handle(Key::of(Key::Enter)).run.empty());
    t.handle(Key::of(U'd'));
    CHECK(t.handle(Key::of(Key::Enter)).run.empty());

    // In a panel: a card created before the one chosen does not move the cursor to another card.
    Space s;
    s.simple();
    Context c{s.ws, "tcc", false};
    run_named(c, "memoria novo", {"Pergunta B"}, {{"resposta", "b"}});
    run_named(c, "memoria novo", {"Pergunta C"}, {{"resposta", "c"}});
    Screen screen(s.ws, 100, 30, "tcc/memoria");
    screen.press({"j"});
    const std::string chosen = screen.app.panel().place();
    CHECK(!chosen.empty());
    run_named(c, "memoria novo", {"Pergunta A"}, {{"resposta", "a"}});
    screen.app.refresh();
    (void)screen.text();
    EQUAL(screen.app.panel().place(), chosen);
}

// ORD-007: the screen and the row where one stopped come back; a row, a project or a file gone gives the start,
// said; nothing of the research is in the state, and no file of the research changes.
TEST(ord_007_sessao_retomada) {
    Space s;
    s.simple();
    Context c{s.ws, "tcc", false};
    for (const char* q : {"Primeira", "Segunda", "Terceira"}) run_named(c, "memoria novo", {q}, {{"resposta", "r"}});
    const std::string cards = files::read(s.ws.project_path("tcc") + "/Memoria/cartoes.org");
    std::string chosen;
    {
        App a(s.ws);
        a.resize(100, 30);
        a.start("tcc/memoria");
        a.press(Key::of(U'j'));
        a.frame();
        chosen = a.panel().place();
        a.save_session();
    }
    const std::string state = files::read(retomada::file());
    CHECK(text::starts_with(retomada::file(), s.path + "/casa/.local/state/studium/"));
    CHECK(state.find("Segunda") == std::string::npos && state.find(s.ws.root()) == std::string::npos);
    struct stat st {};
    CHECK(::stat(retomada::file().c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
    {
        App b(s.ws);
        b.resize(100, 30);
        b.start();
        b.resume();
        EQUAL(b.panel().code(), 150);
        EQUAL(b.panel().place(), chosen);
    }
    // The card gone: the screen, at the start of the list, and the reason.
    memoria::remove(s.ws.project_path("tcc"), *memoria::load(s.ws.project_path("tcc")).find(chosen));
    {
        App b(s.ws);
        b.resize(100, 30);
        b.start();
        b.resume();
        EQUAL(b.panel().code(), 150);
        CHECK(b.frame().text().find("não existe mais") != std::string::npos);
    }
    // A project that is no longer there, and a state that cannot be read: the start, said.
    retomada::save(s.ws, {"inexistente", 150, ""});
    {
        App b(s.ws);
        b.resize(100, 30);
        b.start();
        b.resume();
        EQUAL(b.panel().code(), 0);
        CHECK(b.frame().text().find("não está mais aqui") != std::string::npos);
    }
    files::write_replacing(retomada::file(), "{ quebrado");
    {
        App b(s.ws);
        b.resize(100, 30);
        b.start();
        b.resume();
        EQUAL(b.panel().code(), 0);
        CHECK(b.frame().text().find("não pôde ser lida") != std::string::npos);
    }
    CHECK(files::read(s.ws.project_path("tcc") + "/Memoria/cartoes.org") != cards);  // only the removal changed it
}

// ORD-011: the packing waits for no key: one job per repository, never twice within the pause, cancelled when the
// interface closes; Git is told never to prune nor expire, and every version stays.
TEST(ord_011_manutencao_do_historico) {
    std::atomic<int> started{0};
    std::atomic<bool> saw_cancel{false};
    {
        Maintenance m([&](const std::string&, const std::atomic<bool>& cancel) {
            ++started;
            for (int i = 0; i < 30 && !cancel; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            return true;
        });
        const auto t0 = std::chrono::steady_clock::now();
        CHECK(m.request("/um"));
        CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(50));  // returns at once
        CHECK(!m.request("/um"));                                                      // already there
        CHECK(m.request("/dois"));
        m.wait();
        EQUAL(m.done(), 2);
        CHECK(!m.request("/um"));  // packed less than a minute ago: no loop
    }
    EQUAL(started.load(), 2);
    {
        Maintenance m([&](const std::string&, const std::atomic<bool>& cancel) {
            while (!cancel) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            saw_cancel = true;
            return false;
        });
        m.request("/longo");
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }  // closing waits for the job, which was told to stop
    CHECK(saw_cancel.load());

    if (!History::available()) return;
    Space s;
    s.complete();
    const std::string root = s.ws.project_path("tcc");
    History h(root);
    h.load();
    const size_t versions = h.versions().size();
    // An object no version holds, a month old: the gc of Git would prune it; this packing keeps it.
    const std::string git = process::which("git");
    const auto lone = process::capture({git, "-C", root, "hash-object", "-w", "--stdin"}, {}, "objeto sem versão\n");
    const std::string sha = text::trim(lone.out);
    CHECK(lone.ok() && sha.size() == 40);
    const std::string object = root + "/.git/objects/" + sha.substr(0, 2) + "/" + sha.substr(2);
    const timeval old[2] = {{std::time(nullptr) - 40L * 86400, 0}, {std::time(nullptr) - 40L * 86400, 0}};
    CHECK(::utimes(object.c_str(), old) == 0);
    CHECK(h.loose() > 0);
    CHECK(h.pack(true));
    EQUAL(h.loose(), 0L);
    CHECK(process::capture({git, "-C", root, "cat-file", "-e", sha}).ok());
    h.load();
    EQUAL(h.versions().size(), versions);
    // While the interface lives, a version leaves the packing to it.
    {
        App a(s.ws);
        CHECK(static_cast<bool>(History::deferred));
    }
    CHECK(!History::deferred);
}

// UX-006: the last version undone in a version of its own, after a preview that writes nothing; refused when a file
// changed since, when the version made files or touched the origin, and for the first one.
TEST(ux_006_desfaz_a_ultima_versao) {
    if (!History::available()) return;
    Space s;
    s.complete();
    Context c{s.ws, "tcc", false};
    const std::string root = s.ws.project_path("tcc");
    const std::string note = root + "/Notae/desfazer.org";
    files::write_new(note, "versão um\n");
    History h(root);
    h.record("Nota criada", "Marina Duarte", {"Notae/desfazer.org"});
    THROWS(run_named(c, "versao desfaz", {}));  // the last version made the file: removing is the person's
    files::write_atomic(note, "versão dois\n");
    const std::string second = h.record("Nota alterada", "Marina Duarte", {"Notae/desfazer.org"});
    h.load();
    const size_t before = h.versions().size();
    const Result preview = run_named(c, "versao desfaz", {});
    CHECK(preview.rows.size() == 1 && preview.rows[0][0] == "Notae/desfazer.org");
    CHECK(preview.message.find("--confirmar") != std::string::npos);
    EQUAL(files::read(note), std::string("versão dois\n"));
    files::write_atomic(note, "mudada depois\n");
    THROWS(run_named(c, "versao desfaz", {}, {{"confirmar", ""}}));  // changed since the version
    EQUAL(files::read(note), std::string("mudada depois\n"));
    files::write_atomic(note, "versão dois\n");
    const Result done = run_named(c, "versao desfaz", {}, {{"confirmar", ""}});
    CHECK(done.changed && done.message.find("desfeita") != std::string::npos);
    EQUAL(files::read(note), std::string("versão um\n"));
    h.load();
    EQUAL(h.versions().size(), before + 1);
    CHECK(text::starts_with(h.versions().front().summary, "Desfeita a versão " + second.substr(0, 7)) ||
          h.versions().front().summary.find("Nota alterada") != std::string::npos);
    bool kept = false;
    for (const Version& v : h.versions()) kept = kept || v.summary == "Nota alterada";
    CHECK(kept);  // the undone version stays in the history
}

// ORD-010: one exit status for each kind of ending, errors on the error stream only, JSON that parses, and every
// option of every command in its help; the aliases name the same command.
TEST(ord_010_comandos_estaveis) {
    Space s;
    s.complete();
    const auto studium = [&](std::vector<std::string> words) {
        std::vector<std::string> argv = {STUDIUM_BINARY, "--root", s.ws.root()};
        argv.insert(argv.end(), words.begin(), words.end());
        return process::capture(argv);
    };
    const auto unknown = studium({"comando-inexistente"});
    CHECK(unknown.code == 2 && unknown.out.empty() && text::starts_with(unknown.err, "studium: Comando desconhecido"));
    CHECK(studium({"-p", "tcc", "memoria", "lista", "--opcao-que-nao-existe"}).code == 2);
    CHECK(studium({"-p", "tcc", "busca", "x", "--limite"}).code == 2);  // the value missing
    CHECK(studium({"-p", "tcc", "memoria", "mostra"}).code == 2);       // the argument missing
    const auto failed = studium({"-p", "tcc", "memoria", "mostra", "inexistente"});
    CHECK(failed.code == 1 && failed.out.empty() && failed.err.find("Cartão não encontrado") != std::string::npos);
    const auto listed = studium({"-p", "tcc", "busca", "CAN", "--json"});
    CHECK(listed.code == 0 && listed.out.find('\x1b') == std::string::npos);
    bool parsed = true;
    try {
        (void)Json::parse_strict(listed.out);
    } catch (const std::exception&) {
        parsed = false;
    }
    CHECK(parsed);
    // Every option in the help of its command, and every alias the same command.
    Context c{s.ws, "tcc", false};
    for (const Command& k : commands()) {
        if (k.scope == Scope::Interface || k.name.front() == '_') continue;
        const std::string help = run_named(c, "ajuda", text::split(k.name, ' ')).text;
        for (const Option& o : k.options)
            if (help.find("--" + std::string(o.name)) == std::string::npos)
                check::fail(std::string(k.name).c_str(), 0, "opção fora da ajuda: --" + std::string(o.name));
        if (!k.aliases.empty())
            for (const std::string& alias : text::split(k.aliases, ';')) {
                size_t used = 0;
                const Command* found = find_command(text::split(alias, ' '), used);
                if (!found || found->name != k.name) check::fail(alias.c_str(), 0, "o apelido não leva ao comando");
            }
    }
    CHECK(run_named(c, "ajuda", {"=150"}).text.find("memoria ids") != std::string::npos);
    CHECK(run_named(c, "ajuda", {"planilha"}).text.find("referencia exporta") != std::string::npos);
}

// UX-001 and UX-002: a key of one's own does what the function key does, and the footer shows it; a key that is
// the screen's or the terminal's is refused; another action's key moves only when the person says so.
TEST(ux_001_teclas_proprias) {
    Space s;
    s.complete();
    Context c{s.ws, "tcc", false};
    THROWS(run_named(c, "teclas define", {"novo", "n"}));       // a letter is the screen's
    THROWS(run_named(c, "teclas define", {"novo", "ctrl+c"}));  // the terminal's
    THROWS(run_named(c, "teclas define", {"inexistente", "f12"}));
    THROWS(run_named(c, "teclas define", {"novo", "F3"}));  // voltar's
    run_named(c, "teclas define", {"ajuda", "ctrl+o"});
    THROWS(run_named(c, "teclas define", {"novo", "ctrl+o"}));  // ajuda's now
    run_named(c, "teclas define", {"novo", "ctrl+o"}, {{"substitui", ""}});
    run_named(c, "teclas define", {"ajuda", "f12"});
    const teclas::Map m = teclas::Map::load(s.ws.root(), "");
    CHECK(m.chosen().at("novo") == "ctrl+o" && m.chosen().at("ajuda") == "f12");
    Key ctrl_o = Key::of(U'o');
    ctrl_o.ctrl = true;
    CHECK(m.translate(ctrl_o).is(Key::F2) && m.translate(Key::of(Key::F12)).is(Key::F1));
    CHECK(m.shown(Key::F2) == "Ctrl+O" && m.shown(Key::F4).empty());
    Screen screen(s.ws, 100, 30, "tcc/memoria");
    CHECK(screen.shows("Ctrl+O=Novo"));
    screen.press({"ctrl+o"});
    EQUAL(screen.code(), 151);  // the new card form, as F2
    screen.press({"esc"}).press({"F12"});
    EQUAL(screen.code(), 91);
    run_named(c, "teclas padrao", {});
    CHECK(teclas::Map::load(s.ws.root(), "").chosen().empty());
    // A file that cannot be read gives the standard keys, and says it.
    files::write_replacing(s.ws.root() + "/.studium/teclas.json", "{ quebrado");
    CHECK(!teclas::Map::load(s.ws.root(), "").problem().empty());
    THROWS(run_named(c, "teclas define", {"novo", "f12"}));
    EQUAL(files::read(s.ws.root() + "/.studium/teclas.json"), std::string("{ quebrado"));
}

// UX-008: a terminal that cannot draw is told how to have the same in text; the high contrast changes no meaning.
TEST(ux_008_terminal_e_contraste) {
    CHECK(!interface_refusal(false, "xterm-256color").empty());
    CHECK(interface_refusal(true, "dumb").find("TERM=dumb") != std::string::npos);
    CHECK(!interface_refusal(true, "").empty());
    CHECK(interface_refusal(true, "xterm-256color").empty());
    Space s;
    s.simple();
    Context c{s.ws, "tcc", false};
    run_named(c, "config define", {"contraste", "alto"});
    {
        Screen screen(s.ws, 80, 24, "tcc");
        CHECK(high_contrast());
    }
    run_named(c, "config define", {"contraste", "normal"});
    {
        Screen screen(s.ws, 80, 24, "tcc");
        CHECK(!high_contrast());
    }
}

// UX-007: going from module to module and back keeps the way; a file that is not there leaves the screen where it
// was, with the reason; the Diarium opens over the project and gives it back; another project only when named.
TEST(ux_007_navegacao_entre_materiais) {
    Space s;
    s.complete();
    Context c{s.ws, "tcc", false};
    run_named(c, "projeto novo", {"Outro"}, {{"id", "outro"}});
    files::write_new(s.ws.project_path("tcc") + "/Notae/existe.org", "#+TITLE: Existe\n\nTexto.\n");
    Screen screen(s.ws, 100, 30, "tcc");
    // The modules are siblings under the overview: F3 from any of them goes to it (docs/DESIGN.md, 8.2).
    for (const char* address : {"=110", "=140", "=160"}) {
        screen.app.go(address);
        screen.press({"F3"});
        EQUAL(screen.code(), 100);
    }
    // What opens from a module comes back to it.
    run_named(c, "notae nova", {"Nota de passagem"}, {{"id", "passagem"}, {"texto", "Texto da passagem."}});
    screen.app.go("=120");
    screen.app.refresh();
    CHECK(screen.app.panel().restore("passagem"));
    screen.press({"enter"});
    CHECK(screen.code() != 120);
    screen.press({"F3"});
    EQUAL(screen.code(), 120);
    EQUAL(screen.app.panel().place(), std::string("passagem"));  // and on the same row
    // A file that is not there: the screen stays, and says why.
    CHECK(!screen.app.attempt([&] { screen.app.go("tcc/Notae/nao-existe.org"); }));
    EQUAL(screen.code(), 120);
    CHECK(screen.shows("não encontrado"));
    // The Diarium over the project, and back to it: the project stays the same.
    screen.app.go("=030");
    EQUAL(screen.code(), 30);
    CHECK(screen.app.in_project() && screen.app.session().id() == "tcc");
    screen.press({"F3"});
    EQUAL(screen.code(), 120);
    // Another project only when its name is said.
    screen.app.go("outro/memoria");
    CHECK(screen.app.session().id() == "outro" && screen.code() == 150);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
