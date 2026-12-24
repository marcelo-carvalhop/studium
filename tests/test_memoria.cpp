// Memoria: cards written in Org, FSRS-6 scheduling, the state in JSON and the review session (STU150 to STU155).
#include <algorithm>
#include <cmath>
#include <set>

#include "base/json.hpp"
#include "check.hpp"
#include "core/fsrs.hpp"
#include "core/history.hpp"
#include "core/memoria.hpp"
#include "fixture.hpp"

#include <random>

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

bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

std::string swapped(std::string text, std::string_view from, std::string_view to) {
    const size_t at = text.find(from);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}

const memoria::Card* by_question(const memoria::Deck& deck, std::string_view start) {
    for (const memoria::Card& c : deck.cards)
        if (text::starts_with(c.question, start)) return &c;
    return nullptr;
}

}  // namespace

// The values below are those of the published algorithm, computed by hand from the default parameters.
TEST(fsrs_parametros_publicados) {
    using memoria::schedule;
    using memoria::State;
    const Date d0 = Date::from(2027, 3, 22);
    const double first[] = {0.212, 1.2931, 2.3065, 8.2956};
    for (int g = 1; g <= 4; ++g) {
        const State s = schedule(State{}, g, d0);
        CHECK(near(s.stability, first[g - 1], 1e-4));
        CHECK(near(s.difficulty, std::clamp(6.4133 - std::exp(0.8334 * (g - 1)) + 1, 1.0, 10.0), 1e-3));
        CHECK(s.reviews == 1 && s.lapses == 0);
    }
    EQUAL(*schedule(State{}, 1, d0).due - d0, 0);  // não lembrado: volta nesta sessão
    EQUAL(*schedule(State{}, 3, d0).due - d0, 2);
    EQUAL(*schedule(State{}, 4, d0).due - d0, 8);

    const State good = schedule(State{}, 3, d0);
    CHECK(near(memoria::retrievability(good, d0 + 2), 0.9095, 5e-4));
    const State second = schedule(good, 3, d0 + 2);
    CHECK(near(second.stability, 10.964, 0.01));
    EQUAL(*second.due - (d0 + 2), 11);
    // At the scheduled day the probability of recall is the desired retention.
    CHECK(near(memoria::retrievability(second, *second.due), 0.9, 0.01));

    const State lapse = schedule(second, 1, d0 + 30);
    CHECK(lapse.stability < second.stability);
    EQUAL(lapse.lapses, 1);
    EQUAL(*lapse.due - (d0 + 30), 0);
    const State again = schedule(lapse, 3, d0 + 30);  // the same day: never less stable
    CHECK(again.stability >= lapse.stability);
    EQUAL(again.lapses, 1);
    EQUAL(static_cast<int>(again.history.size()), 4);

    bool refused = false;
    try {
        schedule(State{}, 5, d0);
    } catch (const Error&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(cartoes_escritos_em_org) {
    Space space;
    space.simple();
    const std::string root = space.ws.project_path("tcc");
    files::write_atomic(root + "/Memoria/redes.org",
                        "#+TITLE: Redes\n\n"
                        "* Qual a taxa do CAN clássico? :cartao:\n:PROPERTIES:\n:ID:       can00001\n"
                        ":ORIGEM:   Notae/can.org\n:REF:      @davis2007\n:END:\nAté 1 Mbit/s.\n\n"
                        "* Prova de atraso :exercicio:\nDemonstre que o atraso é limitado.\n** Resposta\n"
                        "Pela análise de pior caso.\n\n"
                        "* Não é cartão\nTexto livre.\n\n"
                        "* Pergunta curta :flashcard:\nResposta curta.\n");
    files::write_atomic(root + "/Notae/can.org",
                        "#+TITLE: CAN\n\n#+MEMORIA: Quem define a prioridade? :: O identificador.\n\nTexto.\n"
                        "#+MEMORIA: Qual bit comuta a taxa?\nO bit BRS,\nna fase de dados.\n\nFim.\n");
    files::make_directories(root + "/Notae/Versoes");
    files::write_atomic(root + "/Notae/Versoes/can.org", "#+MEMORIA: cópia antiga :: não conta\n");

    const memoria::Deck deck = memoria::load(root);
    EQUAL(deck.cards.size(), 5u);
    CHECK(deck.problems.empty());
    const memoria::Card* can = deck.find("can00001");
    CHECK(can && can->origin == "Notae/can.org" && can->reference == "davis2007" && can->answer == "Até 1 Mbit/s.");
    const memoria::Card* proof = by_question(deck, "Prova de atraso");
    CHECK(proof && proof->kind == memoria::Kind::Exercise);
    CHECK(proof && proof->question == "Prova de atraso\nDemonstre que o atraso é limitado.");
    CHECK(proof && proof->answer == "Pela análise de pior caso.");
    const memoria::Card* flash = by_question(deck, "Pergunta curta");
    CHECK(flash && flash->kind == memoria::Kind::Card && flash->answer == "Resposta curta.");
    const memoria::Card* priority = by_question(deck, "Quem define");
    CHECK(priority && priority->inline_card && priority->answer == "O identificador." &&
          priority->origin == "Notae/can.org");
    const memoria::Card* brs = by_question(deck, "Qual bit");
    CHECK(brs && brs->answer == "O bit BRS,\nna fase de dados." && brs->line == 5);
    // A card written in a note keeps its identifier from one reading to the next.
    CHECK(brs && memoria::load(root).find(brs->id) != nullptr);

    files::write_atomic(root + "/Memoria/redes.org", files::read(root + "/Memoria/redes.org") +
                                                         "\n* Outra :cartao:\n:PROPERTIES:\n:ID: can00001\n:END:\nx\n");
    const memoria::Deck repeated = memoria::load(root);
    CHECK(!repeated.problems.empty());
    std::set<std::string> ids;
    for (const memoria::Card& c : repeated.cards) ids.insert(c.id);
    EQUAL(ids.size(), repeated.cards.size());
}

TEST(fila_do_dia) {
    Space space;
    space.simple();
    Context c{space.ws, "tcc", false};
    const std::string root = space.ws.project_path("tcc");
    for (int i = 0; i < 25; ++i) run(c, "memoria novo", {"Pergunta " + std::to_string(i)}, {{"resposta", "r"}});
    const Date today = Moment::now().date;
    memoria::Deck deck = memoria::load(root);
    EQUAL(memoria::queue(deck, today).size(), size_t(memoria::kNewPerDay));

    // Two cards reviewed earlier come before the new ones, the oldest first.
    fixture::clock("2027-03-10T10:00");
    memoria::grade(root, *by_question(deck, "Pergunta 3"), 3, Moment::now().date);
    fixture::clock("2027-03-15T10:00");
    memoria::grade(root, *by_question(deck, "Pergunta 7"), 3, Moment::now().date);
    fixture::clock("2027-03-22T13:42");
    deck = memoria::load(root);
    std::vector<std::string> q = memoria::queue(deck, today);
    CHECK(q.size() >= 2 && q[0] == by_question(deck, "Pergunta 3")->id && q[1] == by_question(deck, "Pergunta 7")->id);
    const memoria::Summary late = memoria::summarize(deck, today);
    EQUAL(late.due, 2);
    EQUAL(late.late, 2);
    EQUAL(late.fresh_today, memoria::kNewPerDay);
    CHECK(memoria::situation(deck.state(q[0]), today) == "atrasado 10 dias");

    // A new card seen today uses up the day's allowance of new cards.
    memoria::grade(root, *by_question(deck, "Pergunta 0"), 3, today);
    deck = memoria::load(root);
    EQUAL(memoria::summarize(deck, today).fresh_today, memoria::kNewPerDay - 1);
}

TEST(estado_em_json) {
    Space space;
    space.simple();
    Context c{space.ws, "tcc", false};
    const std::string root = space.ws.project_path("tcc");
    run(c, "memoria novo", {"Qual a taxa do CAN FD?"},
        {{"resposta", "Até 8 Mbit/s na fase de dados."}, {"tipo", "questao"}, {"ref", "@davis2007"}});
    const std::string cards = files::read(root + "/Memoria/cartoes.org");
    CHECK(cards.find("* Qual a taxa do CAN FD? :questao:") != std::string::npos);
    CHECK(cards.find(":REF:      davis2007") != std::string::npos);
    CHECK(cards.find("#+STUDIUM_VISIBILITY: private") != std::string::npos);
    const std::string id = memoria::load(root).cards.at(0).id;

    run(c, "memoria avalia", {id, "bom"});
    const Json state = Json::parse(files::read(root + "/" + std::string(memoria::kStateFile)));
    EQUAL(state.str("algoritmo"), std::string("FSRS-6"));
    const Json* card = state.find("cartoes")->find(id);
    CHECK(card && card->str("proxima") == "2027-03-24" && card->num("revisoes") == 1);
    CHECK(card && card->find("historico")->items().size() == 1);

    const Result listed = run(c, "memoria lista", {}, {{"json", ""}});
    CHECK(listed.json.items().size() == 1 && listed.json.items()[0].str("situacao") == "em 2 dias");

    // A state file that cannot be read is never overwritten.
    files::write_atomic(root + "/" + std::string(memoria::kStateFile), "{ quebrado");
    bool refused = false;
    try {
        run(c, "memoria avalia", {id, "3"});
    } catch (const Error& e) {
        refused = std::string(e.what()).find("não pôde ser lido") != std::string::npos;
    }
    CHECK(refused);
    EQUAL(files::read(root + "/" + std::string(memoria::kStateFile)), std::string("{ quebrado"));
    files::remove_file(root + "/" + std::string(memoria::kStateFile));

    // A card written in a note is changed in the note; one of Memoria/ leaves the file, and its reviews stay in the
    // state, marked as removed (MEM-002, 0.18.0; until 0.17 they went with it).
    files::write_atomic(root + "/Notae/x.org", "#+MEMORIA: Pergunta da nota :: resposta\n");
    const memoria::Deck deck = memoria::load(root);
    refused = false;
    try {
        run(c, "memoria remove", {by_question(deck, "Pergunta da nota")->id}, {{"confirmar", ""}});
    } catch (const Error& e) {
        refused = std::string(e.what()).find("Notae/x.org") != std::string::npos;
    }
    CHECK(refused);
    run(c, "memoria avalia", {id, "4"});
    run(c, "memoria remove", {id}, {{"confirmar", ""}});
    CHECK(files::read(root + "/Memoria/cartoes.org").find("CAN FD") == std::string::npos);
    const Json kept =
        *Json::parse(files::read(root + "/" + std::string(memoria::kStateFile))).find("cartoes")->find(id);
    CHECK(!kept.str("removido").empty() && kept.num("revisoes") >= 1);
}

TEST(sessao_de_revisao) {
    Space space;
    space.complete();
    Context c{space.ws, "tcc", false};
    const std::string root = space.ws.project_path("tcc");
    run(c, "memoria novo", {"Primeira pergunta"}, {{"resposta", "Primeira resposta"}});
    run(c, "memoria novo", {"Segunda pergunta"},
        {{"resposta", "Segunda resposta"}, {"origem", "Notae/arbitragem.org"}});
    History before(root);
    before.load();
    const size_t versions = before.versions().size();

    Screen s(space.ws, 100, 30, "tcc/revisao");
    EQUAL(s.code(), 154);
    CHECK(s.shows("Primeira pergunta") && s.shows("Espaço mostra a resposta.") && !s.shows("Primeira resposta"));
    s.press({"3"});  // no grade before the answer
    CHECK(memoria::load(root).states.empty());
    s.press({"space"});
    CHECK(s.shows("Primeira resposta") && s.shows("AVALIAÇÃO") && s.shows("Não lembrado") && s.shows("em 2 dias"));
    s.press({"1"});  // forgotten: again at the end of the session
    EQUAL(s.app.panel().status(), std::string("REVISÃO 2/3"));
    CHECK(s.shows("Segunda pergunta"));
    s.press({"space"});
    CHECK(s.shows("Notae/arbitragem.org"));
    s.press({"3"}).press({"space"}).press({"3"});
    CHECK(s.shows("SESSÃO CONCLUÍDA") && s.shows("2 cartões, 3 avaliações"));
    const memoria::Deck deck = memoria::load(root);
    EQUAL(deck.state(by_question(deck, "Primeira")->id).reviews, 2);
    // One version for the whole session.
    History after(root);
    after.load();
    EQUAL(after.versions().size(), versions + 1);
    EQUAL(after.versions().front().summary, std::string("Memoria: revisão de 2 cartões"));
    s.press({"q"});
    EQUAL(s.code(), 150);
}

TEST(painel_e_formulario) {
    Space space;
    space.complete();
    Screen s(space.ws, 100, 30, "tcc/memoria");
    EQUAL(s.code(), 150);
    CHECK(s.shows("MEMORIA · CONSOLIDAÇÃO E REVISÃO ESPAÇADA") && s.shows("Nenhum cartão."));
    s.press({"n"});
    EQUAL(s.code(), 151);
    s.press({"tab"}).type("Quem define a prioridade no CAN?").press({"tab"}).type("O identificador.").press({"ctrl+s"});
    EQUAL(s.code(), 150);
    CHECK(s.shows("Quem define a prioridade no CAN?") && s.shows("1 cartão novo"));
    s.press({"s"});
    EQUAL(s.code(), 155);
    CHECK(s.shows("PERGUNTA") && s.shows("HISTÓRICO") && s.shows("Nenhuma avaliação."));
    s.press({"q"}).press({"r"});
    EQUAL(s.code(), 154);
    // The overview says how many cards wait for today, as a fact.
    Screen overview(space.ws, 100, 30, "tcc");
    CHECK(overview.shows("Memoria: 1 cartão para hoje."));
}

namespace {

// A person whose memory follows `truth`, reviewed when the defaults say: what "memoria ajusta" learns from.
std::vector<fsrs::History> simulate(const fsrs::Weights& truth, int cards, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> u(0, 1);
    const fsrs::Weights& w = fsrs::defaults();
    std::vector<fsrs::History> out;
    for (int c = 0; c < cards; ++c) {
        int day = c % 30, g = u(rng) < 0.25 ? 1 : 3;
        double st = fsrs::initial_stability(truth, g), dt = fsrs::initial_difficulty(truth, g);
        double ss = fsrs::initial_stability(w, g), ds = fsrs::initial_difficulty(w, g);
        fsrs::History h{{day, g}};
        for (int last = day;;) {
            day = last + (g == 1 ? 1 : fsrs::interval(w, ss, 0.9));
            if (day > 365) break;
            const double rt = fsrs::retrievability(truth, day - last, st), rs = fsrs::retrievability(w, day - last, ss);
            g = u(rng) < rt ? 3 : 1;
            st = std::max(0.01, g == 1 ? fsrs::forget_stability(truth, dt, st, rt)
                                       : fsrs::recall_stability(truth, dt, st, rt, g));
            ss = std::max(0.01,
                          g == 1 ? fsrs::forget_stability(w, ds, ss, rs) : fsrs::recall_stability(w, ds, ss, rs, g));
            dt = fsrs::next_difficulty(truth, dt, g);
            ds = fsrs::next_difficulty(w, ds, g);
            h.push_back({day, g});
            last = day;
        }
        out.push_back(std::move(h));
    }
    return out;
}

}  // namespace

TEST(ajuste_do_fsrs) {
    fsrs::Weights truth = fsrs::defaults();
    truth[0] = 0.08, truth[2] = 1.1, truth[8] = 1.4, truth[20] = 0.3;  // forgets sooner than the average person
    // Too few reviews: the defaults stay.
    const fsrs::Report few = fsrs::fit(simulate(truth, 1, 3));
    CHECK(few.mode == "insuficiente" || few.reviews >= fsrs::kPretrain);
    const fsrs::Report some = fsrs::fit({{{0, 3}, {2, 3}}, {{0, 3}, {2, 1}}, {{0, 1}, {1, 3}}});
    EQUAL(some.mode, std::string("insuficiente"));
    CHECK(some.weights == fsrs::defaults());
    // Enough reviews: every parameter is fitted, within its bounds, and the fit predicts better.
    const auto many = simulate(truth, 600, 7);
    const fsrs::Report r = fsrs::fit(many);
    EQUAL(r.mode, std::string("completo"));
    CHECK(r.reviews > 1000);
    CHECK(r.improved);
    CHECK(r.after.loss < r.before.loss);
    CHECK(r.after.rmse < r.before.rmse);
    for (int i = 0; i < fsrs::kCount; ++i)
        CHECK(r.weights[size_t(i)] >= fsrs::bounds()[size_t(i)].low &&
              r.weights[size_t(i)] <= fsrs::bounds()[size_t(i)].high);
    CHECK(r.weights[2] < fsrs::defaults()[2]);    // the initial stability of "bom" moved towards the truth
    CHECK(r.weights[20] > fsrs::defaults()[20]);  // and so did the decay
    // The same reviews give the same parameters.
    CHECK(fsrs::fit(many).weights == r.weights);
}

TEST(parametros_da_pessoa) {
    Space space;
    space.simple("tcc", "TCC");
    space.simple("livro", "Livro");
    Context c{space.ws, "tcc", false};
    CHECK(text::starts_with(run(c, "memoria ajusta", {}).message, "Ainda não"));
    // The reviews of every project are one person's: they are fitted together. Someone who forgets much sooner than
    // the average person, so that what the fit learns also holds for the later reviews it is judged on (MEM-007),
    // and all of it before today.
    fsrs::Weights truth = fsrs::defaults();
    truth[0] = 0.08, truth[2] = 1.1, truth[8] = 1.4, truth[20] = 0.3;
    const auto many = simulate(truth, 300, 11);
    int last = 0;
    for (const auto& h : many) last = std::max(last, h.back().day);
    const int first = Date::from(2027, 3, 21).days - last;
    for (const char* project : {"tcc", "livro"}) {
        Json cards = Json::object();
        for (size_t i = 0; i < many.size(); i += 2) {
            Json history = Json::array();
            for (const fsrs::Review& r : many[i + (project[0] == 'l')])
                history.push(
                    Json::object().set("data", Date{r.day + first}.iso()).set("nota", r.grade).set("intervalo", 1));
            cards.set("c" + std::to_string(i), Json::object()
                                                   .set("estabilidade", 1)
                                                   .set("dificuldade", 5)
                                                   .set("revisoes", 1)
                                                   .set("historico", std::move(history)));
        }
        const std::string state = space.ws.project_path(project) + "/.studium/memoria_estado.json";
        files::make_directories(files::parent(state));
        files::write_atomic(state, Json::object().set("formato", 1).set("cartoes", std::move(cards)).dump());
    }
    const Result fitted = run(c, "memoria ajusta", {});
    CHECK(fitted.message.find("Parâmetros ajustados a") == 0);
    CHECK(fitted.message.find("de validação a partir de") != std::string::npos);
    const memoria::Parameters p = memoria::parameters(space.ws.root());
    CHECK(p.fitted);
    EQUAL(p.mode, std::string("completo"));
    CHECK(p.loss_after < p.loss_before);
    CHECK(memoria::parameters_of(space.ws.project_path("livro")).w == p.w);
    // Scheduling uses them: the same grade gives another interval than the defaults.
    const memoria::State s = memoria::schedule(memoria::State{}, 3, Date::from(2027, 3, 22), p);
    CHECK(s.stability == p.w[2]);
    CHECK(run(c, "memoria parametros", {}).rows.size() == size_t{21});
    run(c, "memoria ajusta", {}, {{"padrao", "sim"}});
    CHECK(!memoria::parameters(space.ws.root()).fitted);
}

TEST(cartoes_de_fichamento) {
    Space space;
    space.simple("tcc", "TCC");
    const std::string root = space.ws.project_path("tcc");
    files::write_atomic(
        root + "/Bibliotheca/referencias.bib",
        "@article{lamport1978,\n  author = {Lamport, Leslie},\n  title = {Time, Clocks},\n  year = {1978}\n}\n");
    files::make_directories(root + "/Bibliotheca/Fichamentos");
    const std::string sheet = "Bibliotheca/Fichamentos/lamport.org";
    files::write_atomic(
        root + "/" + sheet,
        "#+TITLE: Fichamento\n\n* Referência\n[cite:@lamport1978]\n\n* Problema investigado\n"
        "Ordenar eventos sem relógio global.\n\n* Metodologia\nRelação aconteceu antes.\n\n"
        "- relógio lógico :: contador que respeita a ordem causal\n\n* Limitações\n\n"
        "* Questões em aberto :noexport:\nPrivado.\n\n#+MEMORIA: O que é concorrência? :: Eventos sem ordem.\n");
    Context c{space.ws, "tcc", false};
    CHECK(run(c, "memoria gera", {sheet}).message.find("3 cartões criados") == 0);
    const memoria::Deck deck = memoria::load(root);
    const auto* problem = by_question(deck, "Que problema Lamport (1978) investiga?");
    CHECK(problem);
    EQUAL(problem->reference, std::string("lamport1978"));
    EQUAL(problem->origin, sheet);
    CHECK(problem->kind == memoria::Kind::Question);
    CHECK(by_question(deck, "Qual é o método de Lamport (1978)?"));
    CHECK(by_question(deck, "Relógio lógico, segundo Lamport (1978)"));
    CHECK(!by_question(deck, "Quais são as limitações"));  // a section without text gives no card
    CHECK(!by_question(deck, "Que questões"));             // nor a private one
    // A line written in the fichamento is a card too, and it knows its reference.
    const auto* inline_card = by_question(deck, "O que é concorrência?");
    CHECK(inline_card && inline_card->inline_card);
    EQUAL(inline_card->reference, std::string("lamport1978"));
    // Asking again creates nothing twice; by the reference, the same fichamento is found.
    CHECK(run(c, "memoria gera", {}, {{"ref", "lamport1978"}}).message.find("Nenhum cartão novo") == 0);
    THROWS(run(c, "memoria gera", {}, {{"ref", "inexistente"}}));
}

// ORD-004: the identifiers made from the questions are written in the cards, after a preview; a question asked
// twice with reviews, and an identifier written twice, are left to the person; nothing else of the files changes.
TEST(ord_004_identificadores_escritos) {
    Space space;
    space.simple();
    Context c{space.ws, "tcc", false};
    const std::string root = space.ws.project_path("tcc");
    if (History::available()) History(root).start("Marina Duarte");
    const std::string a = root + "/Notae/a.org", b = root + "/Notae/b.org", crlf = root + "/Notae/crlf.org",
                      manual = root + "/Memoria/manual.org";
    files::write_atomic(a, "#+TITLE: A\n\n#+MEMORIA: Quem define a prioridade? :: O identificador.\nTexto.\n"
                           "  #+memoria: Pergunta repetida :: primeira\n");
    files::write_atomic(b, "#+MEMORIA: Pergunta repetida :: segunda");  // no final line break
    files::write_atomic(crlf, "#+TITLE: Windows\r\n#+MEMORIA: Linha CRLF :: sim\r\nfim\r\n");
    files::write_atomic(manual, "* Cartão à mão :cartao:\nSCHEDULED: <2027-03-25>\nResposta.\n\n"
                                "* Com gaveta :cartao:\n:PROPERTIES:\n:ORIGEM:   Notae/a.org\n:END:\nResposta 2.\n");
    const memoria::Deck first = memoria::load(root);
    EQUAL(first.cards.size(), 6u);
    for (const memoria::Card& card : first.cards) CHECK(card.derived);
    const std::string who = by_question(first, "Quem define")->id, hand = by_question(first, "Cartão à mão")->id,
                      drawer = by_question(first, "Com gaveta")->id, windows = by_question(first, "Linha CRLF")->id;
    run(c, "memoria avalia", {who, "3"});
    run(c, "memoria avalia", {hand, "4"});
    const std::string repeated = by_question(first, "Pergunta repetida")->id;  // the first one read: a.org
    run(c, "memoria avalia", {repeated, "2"});
    const std::string state_before = files::read(root + "/" + std::string(memoria::kStateFile));
    const auto all_files = [&] {
        return files::read(a) + "|" + files::read(b) + "|" + files::read(crlf) + "|" + files::read(manual);
    };
    const std::string untouched = all_files();
    // An old link, before: the identifier made from the question.
    CHECK(run(c, "memoria mostra", {who}).text.find("Quem define") == 0);

    // The preview writes nothing.
    const Result preview = run(c, "memoria ids", {}, {{"json", ""}});
    EQUAL(all_files(), untouched);
    EQUAL(preview.json.str("formato"), std::string("studium-memoria-ids"));
    EQUAL(preview.json.find("itens")->items().size(), size_t{6});
    int decide = 0;
    for (const Json& item : preview.json.find("itens")->items()) decide += item.str("acao") == "decidir";
    EQUAL(decide, 2);
    CHECK(preview.message.find("6 cartões sem identificador escrito; 4 com --confirmar.") == 0);

    // A file changed between the reading and the writing stops everything: nothing is written in any file.
    {
        const memoria::IdPlan plan = memoria::id_plan(memoria::load(root));
        files::write_atomic(manual, "\n" + files::read(manual));
        THROWS(memoria::write_ids(root, plan));
        CHECK(files::read(a) == untouched.substr(0, files::read(a).size()));
        files::write_atomic(manual, files::read(manual).substr(1));
        EQUAL(all_files(), untouched);
    }
    // A disk that fails while the files are prepared leaves them as they were.
    files::faults::arm(files::faults::Call::write, ENOSPC, 1);
    THROWS(run(c, "memoria ids", {}, {{"confirmar", ""}}));
    files::faults::disarm();
    EQUAL(all_files(), untouched);

    const Result done = run(c, "memoria ids", {}, {{"confirmar", ""}});
    CHECK(done.changed && done.message.find("Identificadores escritos em 4 cartões") == 0);
    EQUAL(files::read(a), "#+TITLE: A\n\n#+MEMORIA[" + who +
                              "]: Quem define a prioridade? :: O identificador.\nTexto.\n"
                              "  #+memoria: Pergunta repetida :: primeira\n");
    EQUAL(files::read(b), std::string("#+MEMORIA: Pergunta repetida :: segunda"));
    EQUAL(files::read(crlf), "#+TITLE: Windows\r\n#+MEMORIA[" + windows + "]: Linha CRLF :: sim\r\nfim\r\n");
    EQUAL(files::read(manual), "* Cartão à mão :cartao:\nSCHEDULED: <2027-03-25>\n:PROPERTIES:\n:ID:       " + hand +
                                   "\n:END:\nResposta.\n\n* Com gaveta :cartao:\n:PROPERTIES:\n:ID:       " + drawer +
                                   "\n:ORIGEM:   Notae/a.org\n:END:\nResposta 2.\n");
    EQUAL(files::read(root + "/" + std::string(memoria::kStateFile)), state_before);  // the reviews, untouched
    if (History::available()) {
        History h(root);
        h.load();
        CHECK(!h.versions().empty() &&
              h.versions().front().summary == "Memoria: identificadores escritos em 4 cartões");
    }
    const memoria::Deck written = memoria::load(root);
    CHECK(!by_question(written, "Quem define")->derived && by_question(written, "Quem define")->id == who);
    CHECK(by_question(written, "Pergunta repetida")->derived);
    // The same link, after.
    CHECK(run(c, "memoria mostra", {who}).text.find("Quem define") == 0);

    // The question edited and the note moved: the same card, with its review.
    files::write_atomic(a, swapped(files::read(a), "Quem define a prioridade?", "Quem define a prioridade no CAN?"));
    files::make_directories(root + "/Notae/sub");
    files::rename(a, root + "/Notae/sub/a2.org");
    const memoria::Deck moved = memoria::load(root);
    const memoria::Card* again = by_question(moved, "Quem define a prioridade no CAN?");
    CHECK(again && again->id == who && again->path == "Notae/sub/a2.org" && moved.state(who).reviews == 1);
    files::write_atomic(manual, swapped(files::read(manual), "Cartão à mão", "Cartão à mão, revisto"));
    EQUAL(memoria::load(root).state(hand).reviews, 1);

    // The repeated question: the reviews stay where they were, with no card taken for the other.
    const memoria::Deck still = memoria::load(root);
    EQUAL(still.state(repeated).reviews, 1);
    int with_reviews = 0;
    for (const memoria::Card& card : still.cards)
        if (text::starts_with(card.question, "Pergunta repetida")) with_reviews += still.state(card.id).reviews;
    EQUAL(with_reviews, 1);
    // The person says whose they are, by hand, in b.org; the other one can then be written.
    files::write_atomic(b, "#+MEMORIA[" + repeated + "]: Pergunta repetida :: segunda");
    const memoria::Deck said = memoria::load(root);
    CHECK(said.problems.empty());
    const memoria::Card* in_b = nullptr;
    for (const memoria::Card& card : said.cards)
        if (card.path == "Notae/b.org") in_b = &card;
    CHECK(in_b && in_b->id == repeated && !in_b->derived && said.state(repeated).reviews == 1);
    EQUAL(memoria::id_plan(said).writable(), 1);

    // An identifier written twice (a card copied with it): refused in the second, left to the person.
    files::write_atomic(root + "/Notae/d.org", "#+MEMORIA[" + hand + "]: Outra pergunta :: copiada\n");
    const memoria::Deck twice = memoria::load(root);
    bool told = false;
    for (const std::string& p : twice.problems)
        told = told || p.find("identificador repetido, " + hand) != std::string::npos;
    CHECK(told);
    const memoria::Card* copy = by_question(twice, "Outra pergunta");
    CHECK(copy && copy->derived && copy->refused == "repetido" && twice.state(hand).reviews == 1);
    CHECK(by_question(twice, "Cartão à mão")->id == hand);
    run(c, "memoria ids", {}, {{"confirmar", ""}});
    EQUAL(files::read(root + "/Notae/d.org"), "#+MEMORIA[" + hand + "]: Outra pergunta :: copiada\n");
    EQUAL(memoria::id_plan(memoria::load(root)).writable(), 0);
    // An invalid one is said, not used.
    files::write_atomic(root + "/Notae/e.org", "#+MEMORIA[X]: Inválido :: sim\n");
    const memoria::Deck bad = memoria::load(root);
    CHECK(by_question(bad, "Inválido") && by_question(bad, "Inválido")->refused == "inválido");
}

int main(int argc, char** argv) { return check::run(argc, argv); }
