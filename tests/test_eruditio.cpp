// 0.18.0 Eruditio: Notae, Memoria, Agenda and Diarium (docs/requisitos/ERUDITIO.md). One test, or a few, per
// requirement; the name says which.
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <string>

#include "base/diff.hpp"
#include "base/files.hpp"
#include "base/fuso.hpp"
#include "base/json.hpp"
#include "base/text.hpp"
#include "check.hpp"
#include "core/fsrs.hpp"
#include "core/backup.hpp"
#include "core/diarium.hpp"
#include "core/agenda.hpp"
#include "core/notae.hpp"
#include "core/planejamento.hpp"
#include "base/process.hpp"
#include "core/memoria.hpp"
#include "fixture.hpp"
#include "core/fundacao.hpp"
#include "core/conhecimento.hpp"

using namespace studium;
using fixture::Screen;
using fixture::Space;

namespace {

using Options = std::map<std::string, std::string, std::less<>>;

Result cmd(Space& s, std::string_view name, std::vector<std::string> words = {}, Options opts = {}) {
    Context c{s.ws, "tcc", false};
    for (auto& x : commands())
        if (x.name == name) return x.run(c, Arguments{words, opts});
    throw Error("Comando ausente: " + std::string(name));
}
Result diary(Space& s, std::string_view name, std::vector<std::string> words = {}, Options opts = {}) {
    Context c{s.ws, "", false};
    for (auto& x : commands())
        if (x.name == name) return x.run(c, Arguments{words, opts});
    throw Error("Comando ausente: " + std::string(name));
}
void at(const char* moment) { ::setenv("STUDIUM_AGORA", moment, 1); }
std::string root_of(Space& s) { return s.ws.project_path("tcc"); }
std::string replaced(std::string text, std::string_view from, std::string_view to) {
    const size_t at = text.find(from);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}
Json state_of(Space& s) { return Json::parse(files::read(root_of(s) + "/" + std::string(memoria::kStateFile))); }

const memoria::Card* card_by(const memoria::Deck& deck, std::string_view start) {
    for (const memoria::Card& c : deck.cards)
        if (text::starts_with(c.question, start)) return &c;
    return nullptr;
}

// Reviews of a person whose memory follows `truth`, scheduled by the published parameters; from `switch_day` on,
// the memory follows `later` (a person who changed: what the past teaches does not hold any more).
std::vector<fsrs::History> simulate(const fsrs::Weights& truth, int cards, unsigned seed, int switch_day = INT_MAX,
                                    const fsrs::Weights& later = fsrs::defaults()) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> u(0, 1);
    const fsrs::Weights& w = fsrs::defaults();
    std::vector<fsrs::History> out;
    for (int k = 0; k < cards; ++k) {
        int day = k % 90, g = 3;
        double st = fsrs::initial_stability(truth, g), dt = fsrs::initial_difficulty(truth, g);
        double ss = fsrs::initial_stability(w, g), ds = fsrs::initial_difficulty(w, g);
        fsrs::History h{{day, g}};
        for (int i = 0; i < 8; ++i) {
            const int last = day;
            day = last + (g == 1 ? 1 : fsrs::interval(w, ss, 0.9));
            const fsrs::Weights& now = day >= switch_day ? later : truth;
            const double rt = fsrs::retrievability(now, day - last, st), rs = fsrs::retrievability(w, day - last, ss);
            g = u(rng) < rt ? (u(rng) < 0.15 ? 2 : u(rng) < 0.85 ? 3 : 4) : 1;
            st = std::max(fsrs::kStabilityMin, g == 1 ? fsrs::forget_stability(now, dt, st, rt)
                                                      : fsrs::recall_stability(now, dt, st, rt, g));
            ss = std::max(fsrs::kStabilityMin,
                          g == 1 ? fsrs::forget_stability(w, ds, ss, rs) : fsrs::recall_stability(w, ds, ss, rs, g));
            dt = fsrs::next_difficulty(now, dt, g);
            ds = fsrs::next_difficulty(w, ds, g);
            h.push_back({day, g});
        }
        out.push_back(std::move(h));
    }
    return out;
}

double number(const Json& j, std::string_view key) {
    const Json* x = j.find(key);
    return x && x->kind() == Json::Kind::Number ? std::strtod(x->text().c_str(), nullptr) : NAN;
}

// Relative, with an absolute floor for values near zero: the two implementations compute the same formulas in
// double precision, in a different order of operations.
bool close(double ours, double theirs) {
    return std::isfinite(ours) && std::fabs(ours - theirs) <= 1e-9 * std::max(1.0, std::fabs(theirs));
}

}  // namespace

// MEM-001: FSRS-6 against the reference implementation, py-fsrs 6.3.4 (tools/fsrs_referencia.py), with the
// published, the lowest, the highest and a fitted set of parameters, three retentions, same-day reviews down to the
// floor, lapses, years without review and the longest interval. The interval of a card not remembered is not
// compared: the Studium schedules it for the same day, as the reference's relearning step does.
TEST(mem_001_fsrs6_contra_a_referencia) {
    const Json ref =
        Json::parse_strict(files::read(std::string(STUDIUM_SOURCE) + "/tests/fixtures/fsrs/referencia-fsrs6.json"));
    EQUAL(ref.str("formato"), std::string("studium-fsrs-referencia"));
    CHECK(text::starts_with(ref.str("referencia"), "py-fsrs 6.3.4"));
    int reviews = 0, failures = 0;
    for (const Json& c : ref.find("casos")->items()) {
        memoria::Parameters p;
        size_t i = 0;
        for (const Json& x : c.find("w")->items()) p.w[i++] = std::strtod(x.text().c_str(), nullptr);
        EQUAL(i, size_t{fsrs::kCount});
        p.retention = number(c, "retencao");
        memoria::State s;
        const Date start = Date::from(2027, 1, 1);
        for (const Json& r : c.find("revisoes")->items()) {
            const Date today = start + static_cast<int>(r.num("dia"));
            const int grade = static_cast<int>(r.num("nota"));
            bool ok = true;
            if (!s.fresh()) ok = close(memoria::retrievability(s, today, p), number(r, "r_antes"));
            s = memoria::schedule(s, grade, today, p);
            ok = ok && close(s.stability, number(r, "estabilidade")) && close(s.difficulty, number(r, "dificuldade"));
            if (grade > 1) ok = ok && s.due && s.due->days - today.days == r.num("intervalo");
            ++reviews;
            if (!ok && ++failures <= 5)
                std::fprintf(stderr, "    %s, %s, %.2f, dia %lld: S %.12g/%.12g D %.12g/%.12g intervalo %d/%lld\n",
                             c.str("cenario").c_str(), c.str("parametros").c_str(), p.retention, r.num("dia"),
                             s.stability, number(r, "estabilidade"), s.difficulty, number(r, "dificuldade"),
                             s.due ? s.due->days - today.days : -1, r.num("intervalo"));
        }
    }
    EQUAL(failures, 0);
    CHECK(reviews > 300);
}

// MEM-001: a state written to the file and read back schedules as the one kept in memory: the numbers are kept
// whole, and a grade given through the file follows the reference.
TEST(mem_001_estado_gravado_sem_arredondar) {
    Space s;
    s.simple();
    const std::string id = cmd(s, "memoria novo", {"Qual a taxa do CAN FD?"}, {{"resposta", "8 Mbit/s"}}).message;
    const memoria::Deck deck = memoria::load(root_of(s));
    const memoria::Card* card = card_by(deck, "Qual a taxa");
    CHECK(card);
    memoria::State mem;
    const Date start = Date::from(2027, 1, 1);
    const int days[] = {0, 2, 10, 40, 41, 120}, grades[] = {3, 3, 2, 1, 3, 4};
    for (int i = 0; i < 6; ++i) {
        memoria::grade(root_of(s), *card, grades[i], start + days[i]);
        mem = memoria::schedule(mem, grades[i], start + days[i]);
    }
    const memoria::State file = memoria::load(root_of(s)).state(card->id);
    EQUAL(file.stability, mem.stability);
    EQUAL(file.difficulty, mem.difficulty);
    CHECK(file.due && mem.due && *file.due == *mem.due);
    (void)id;
}

// MEM-002: the identity of a card is the one written in it: editing the question, moving the card to another file
// and changing the answer keep the reviews; a card copied on purpose, with the same identifier, is refused and said;
// removing a card keeps its reviews; a card that became another one starts afresh by decision, with the history
// left to the old identifier. Each review says what scheduled it.
TEST(mem_002_identidade_e_historico) {
    Space s;
    s.simple();
    cmd(s, "memoria novo", {"Quem define a prioridade no CAN?"}, {{"resposta", "O identificador"}});
    const std::string root = root_of(s);
    memoria::Deck deck = memoria::load(root);
    const std::string id = card_by(deck, "Quem define")->id;
    cmd(s, "memoria avalia", {id, "3"});
    // Reviews carry their context.
    const Json first = state_of(s).find("cartoes")->find(id)->find("historico")->items().front();
    EQUAL(first.str("parametros"), std::string("publicados"));
    CHECK(first.has("estabilidade") && first.has("retencao") && !first.has("recordacao"));
    // Edit the question and the answer, and move the card to another file: the reviews stay.
    std::string text = files::read(root + "/Memoria/cartoes.org");
    files::remove_file(root + "/Memoria/cartoes.org");
    text = replaced(text, "Quem define a prioridade no CAN?", "O que decide a arbitragem do CAN?");
    text = replaced(text, "O identificador", "O identificador da mensagem; o menor vence");
    files::write_atomic(root + "/Memoria/redes.org", text);
    deck = memoria::load(root);
    const memoria::Card* moved = deck.find(id);
    CHECK(moved && moved->path == "Memoria/redes.org" && text::starts_with(moved->question, "O que decide"));
    EQUAL(deck.state(id).reviews, 1);
    // A copy with the same identifier is refused and said; the first keeps the reviews.
    files::write_atomic(root + "/Memoria/copia.org", text);
    deck = memoria::load(root);
    bool said = false;
    for (const std::string& p : deck.problems)
        said = said || p.find("identificador repetido, " + id) != std::string::npos;
    CHECK(said);
    EQUAL(deck.find(id)->path, std::string("Memoria/copia.org") < std::string("Memoria/redes.org")
                                   ? std::string("Memoria/copia.org")
                                   : std::string("Memoria/redes.org"));
    files::remove_file(root + "/Memoria/copia.org");
    // The card became another one: the person restarts it; the old reviews stay with the old identifier.
    THROWS(cmd(s, "memoria recomeca", {id}));  // asks first
    cmd(s, "memoria recomeca", {id}, {{"confirmar", ""}});
    deck = memoria::load(root);
    const memoria::Card* again = card_by(deck, "O que decide");
    CHECK(again && again->id != id && deck.state(again->id).fresh());
    const Json old = *state_of(s).find("cartoes")->find(id);
    EQUAL(old.str("substituido_por"), again->id);
    EQUAL(old.num("revisoes"), 1LL);
    // Removed: the reviews stay, marked.
    cmd(s, "memoria avalia", {again->id, "4"});
    cmd(s, "memoria remove", {again->id}, {{"confirmar", ""}});
    const Json removed = *state_of(s).find("cartoes")->find(again->id);
    CHECK(!removed.str("removido").empty() && removed.num("revisoes") == 1);
    EQUAL(memoria::id_plan(memoria::load(root)).orphans, 0);  // accounted for, not orphans
}

// MEM-003: a suspended card leaves the sessions, keeps its history and says it; resuming tells the interval it had
// and what the time did; the cards forgotten again and again are found by the threshold of the configuration, and
// changing the threshold changes no review.
TEST(mem_003_suspensao_e_esquecidos) {
    Space s;
    s.simple();
    cmd(s, "memoria novo", {"Taxa do CAN clássico?"}, {{"resposta", "1 Mbit/s"}});
    cmd(s, "memoria novo", {"Taxa do CAN FD?"}, {{"resposta", "8 Mbit/s"}});
    const std::string root = root_of(s);
    memoria::Deck deck = memoria::load(root);
    const std::string a = card_by(deck, "Taxa do CAN clássico")->id, b = card_by(deck, "Taxa do CAN FD")->id;
    ::setenv("STUDIUM_AGORA", "2027-03-01T10:00", 1);
    cmd(s, "memoria avalia", {a, "3"});
    cmd(s, "memoria suspende", {a}, {{"motivo", "Reescrever a pergunta"}});
    THROWS(cmd(s, "memoria suspende", {a}));
    THROWS(cmd(s, "memoria avalia", {a, "3"}));
    ::setenv("STUDIUM_AGORA", "2027-03-22T13:42", 1);
    deck = memoria::load(root);
    const std::vector<std::string> q = memoria::queue(deck, Date::from(2027, 3, 22));
    CHECK(std::find(q.begin(), q.end(), a) == q.end() && std::find(q.begin(), q.end(), b) != q.end());
    EQUAL(memoria::summarize(deck, Date::from(2027, 3, 22)).suspended, 1);
    EQUAL(memoria::situation(deck.state(a), Date::from(2027, 3, 22)), std::string("suspenso"));
    EQUAL(deck.state(a).reviews, 1);
    EQUAL(cmd(s, "memoria lista", {}, {{"situacao", "suspenso"}}).rows.size(), size_t{1});
    const Result back = cmd(s, "memoria retoma", {a});
    CHECK(back.message.find("suspenso em 01/03/2027") != std::string::npos);
    CHECK(back.message.find("intervalo anterior era de 2 dias") != std::string::npos);
    CHECK(back.message.find("atrasada 19 dias") != std::string::npos);
    CHECK(!memoria::load(root).state(a).suspended);
    // Forgotten again and again: four lapses by default, then three by the configuration.
    ::setenv("STUDIUM_AGORA", "2027-03-01T10:00", 1);
    cmd(s, "memoria avalia", {b, "3"});
    for (const char* day : {"2027-03-03", "2027-03-04", "2027-03-05"}) {
        ::setenv("STUDIUM_AGORA", (std::string(day) + "T10:00").c_str(), 1);
        cmd(s, "memoria avalia", {b, "1"});
    }
    ::setenv("STUDIUM_AGORA", "2027-03-22T13:42", 1);
    const Json before = state_of(s);
    EQUAL(cmd(s, "memoria lista", {}, {{"esquecidos", ""}}).rows.size(), size_t{0});
    cmd(s, "config define", {"lapsos", "3"});
    const Result listed = cmd(s, "memoria lista", {}, {{"esquecidos", ""}});
    EQUAL(listed.rows.size(), size_t{1});
    EQUAL(listed.rows[0][0], b);
    CHECK(listed.message.find("reveja a formulação") != std::string::npos);
    EQUAL(state_of(s).dump(), before.dump());  // the threshold changed no review
    THROWS(cmd(s, "memoria lista", {}, {{"situacao", "esquecida demais"}}));
}

// MEM-004: a cloze text with two gaps is two cards, each with its own reviews, hidden where it appears; editing and
// moving the text keeps them; marks that cannot be read are said, and the session does not stop.
TEST(mem_004_lacunas) {
    const std::vector<memoria::Gap> g =
        memoria::gaps("O {{c1::identificador}} decide; {{c2::0::bit}} vence; \\{{c3::x}}");
    EQUAL(g.size(), size_t{2});
    EQUAL(g[1].hint, std::string("bit"));
    EQUAL(memoria::cloze_question("O {{c1::id}} e o {{c1::id}} de {{c2::CAN}}", 1),
          std::string("O […] e o […] de CAN"));
    EQUAL(memoria::cloze_answer("O {{c1::id}} de {{c2::CAN}}, \\{{c3::x}}", 2),
          std::string("O id de [CAN], {{c3::x}}"));
    THROWS(memoria::gaps("sem fim {{c1::resposta"));
    THROWS(memoria::gaps("sem número {{c::resposta}}"));
    Space s;
    s.simple();
    const std::string root = root_of(s);
    files::make_directories(root + "/Memoria");
    files::write_atomic(root + "/Memoria/lacunas.org",
                        "#+FILETAGS: :can:\n"
                        "* Arbitragem :lacunas:rede:\n:PROPERTIES:\n:ID:       arb00001\n:END:\n"
                        "No CAN, o {{c1::identificador}} decide a arbitragem; o bit {{c2::dominante::0 ou 1}} vence.\n"
                        "* Quebrado :lacunas:\nUm texto {{c1::sem fim\n");
    memoria::Deck deck = memoria::load(root);
    const memoria::Card* c1 = deck.find("arb00001-c1");
    const memoria::Card* c2 = deck.find("arb00001-c2");
    CHECK(c1 && c2);
    EQUAL(c1->question, std::string("No CAN, o […] decide a arbitragem; o bit dominante vence."));
    EQUAL(c2->question, std::string("No CAN, o identificador decide a arbitragem; o bit [0 ou 1] vence."));
    EQUAL(c2->answer, std::string("No CAN, o identificador decide a arbitragem; o bit [dominante] vence."));
    CHECK(c1->tags.size() == 2);  // can, from the file, and rede, from the heading
    bool said = false;
    for (const std::string& p : deck.problems) said = said || p.find("lacuna c1 sem fechamento") != std::string::npos;
    CHECK(said);
    cmd(s, "memoria avalia", {"arb00001-c1", "3"});
    // Edited and moved: the gaps keep their reviews.
    std::string text = files::read(root + "/Memoria/lacunas.org");
    text = replaced(text, "No CAN, o", "Num barramento CAN, o");
    files::remove_file(root + "/Memoria/lacunas.org");
    files::write_atomic(root + "/Memoria/redes.org", text);
    deck = memoria::load(root);
    EQUAL(deck.state("arb00001-c1").reviews, 1);
    CHECK(deck.state("arb00001-c2").fresh());
    // The session goes over both gaps and the broken text gives no card.
    const std::vector<std::string> q = memoria::queue(deck, Date::from(2027, 3, 22));
    CHECK(std::find(q.begin(), q.end(), "arb00001-c2") != q.end());
    Screen review(s.ws, 80, 24, "tcc/revisao");
    CHECK(review.shows("o bit [0 ou 1]") && review.shows("lacunas"));
    // Written in a note, with an identifier.
    files::write_atomic(root + "/Notae/rede.org",
                        "#+MEMORIA[nota0001]: O {{c1::CAN FD}} muda a taxa na fase de dados.\n");
    deck = memoria::load(root);
    CHECK(deck.find("nota0001-c1") && deck.find("nota0001-c1")->inline_card);
}

// MEM-005: cards go to Anki and come back as text, with accents, tags, kinds and line breaks; what does not cross
// is said; an import shows first, skips what exists and never touches the reviews.
TEST(mem_005_anki_ida_e_volta) {
    Space s;
    s.simple();
    const std::string root = root_of(s);
    files::make_directories(root + "/Memoria");
    files::write_atomic(root + "/Memoria/cartoes.org",
                        "* Qual é a função do campo “DLC”? :cartao:can:\n:PROPERTIES:\n:ID:       dlc00001\n:END:\n"
                        "Diz o tamanho dos dados;\nem CAN FD, até 64 bytes & mais <nada>.\n"
                        "* Arbitragem :lacunas:\n:PROPERTIES:\n:ID:       arb00002\n:END:\n"
                        "O {{c1::identificador}} decide; o bit {{c2::dominante}} vence.\n");
    cmd(s, "memoria avalia", {"dlc00001", "3"});
    const Result out = cmd(s, "memoria exporta anki");
    CHECK(out.message.find("1 nota básica e 1 de lacunas") != std::string::npos);
    CHECK(out.message.find("agendamento") != std::string::npos);
    const std::string file = files::read(root + "/Memoria/Exportacoes/anki-tcc.txt");
    CHECK(text::starts_with(file, "#separator:tab\n#html:true\n"));
    CHECK(file.find("dlc00001\tBasic\tStudium::tcc\t") != std::string::npos);
    CHECK(file.find("Diz o tamanho dos dados;<br>em CAN FD, até 64 bytes &amp; mais &lt;nada&gt;.") !=
          std::string::npos);
    CHECK(file.find("arb00002\tCloze") != std::string::npos);
    CHECK(file.find("studium can") != std::string::npos);
    // Into another project: shown first, then imported, the identifiers kept.
    Space other;
    other.simple();
    Context c{other.ws, "tcc", false};
    const auto run = [&](std::vector<std::string> words, Options o) {
        for (auto& x : commands())
            if (x.name == "memoria importa") return x.run(c, Arguments{words, o});
        throw Error("sem o comando");
    };
    const std::string copy = other.path + "/anki.txt";
    files::write_new(copy, file + "nova0001\tBasic\tPadrão\t\"Com imagem <img src=\"\"a.png\"\">\"\tVerso\tx\n");
    const Result preview = run({copy}, {});
    EQUAL(preview.rows.size(), size_t{3});
    CHECK(preview.message.find("3 notas entram") != std::string::npos);
    CHECK(preview.message.find("1 imagem ou som não vem") != std::string::npos);
    CHECK(!files::exists(other.ws.project_path("tcc") + "/Memoria/importados.org"));
    run({copy}, {{"confirmar", ""}});
    const memoria::Deck back = memoria::load(other.ws.project_path("tcc"));
    const memoria::Card* dlc = back.find("dlc00001");
    CHECK(dlc && dlc->question == "Qual é a função do campo “DLC”?");
    EQUAL(dlc->answer, std::string("Diz o tamanho dos dados;\nem CAN FD, até 64 bytes & mais <nada>."));
    CHECK(std::find(dlc->tags.begin(), dlc->tags.end(), "can") != dlc->tags.end());
    CHECK(back.find("arb00002-c1") && back.find("arb00002-c2"));
    CHECK(back.state("dlc00001").fresh());  // the reviews do not cross
    // Again: nothing doubles.
    const Result again = run({copy}, {});
    CHECK(again.message.find("0 notas entram") != std::string::npos);
    THROWS(run({copy}, {{"confirmar", ""}}));
    // A plain CSV, with the columns named.
    const std::string csv = other.path + "/plano.csv";
    files::write_new(csv, "Pergunta nova;ignorada;Resposta nova\n");
    const Result plain = run({csv}, {{"campos", "frente,ignora,verso"}});
    EQUAL(plain.rows.size(), size_t{1});
    EQUAL(plain.rows[0][4], std::string("entra"));
}

// MEM-006: known reviews give known counts and percentages; no review says "sem dados"; the period and the subject
// choose; the plan for a date is a prediction and writes nothing.
TEST(mem_006_estatistica_e_plano) {
    Space s;
    s.simple();
    const std::string root = root_of(s);
    files::make_directories(root + "/Memoria");
    files::write_atomic(root + "/Memoria/cartoes.org",
                        "* A? :cartao:rede:\n:PROPERTIES:\n:ID:       aaaa0001\n:END:\na\n"
                        "* B? :cartao:\n:PROPERTIES:\n:ID:       bbbb0001\n:END:\nb\n");
    const Result empty = cmd(s, "memoria estatistica");
    std::map<std::string, std::string> v;
    for (const auto& row : empty.rows) v[row[0]] = row[1];
    EQUAL(v["Retenção observada"], std::string("sem dados"));
    EQUAL(v["Novos, nunca revisados"], std::string("2"));
    const auto grade = [&](const char* id, const char* day, const char* g) {
        ::setenv("STUDIUM_AGORA", (std::string(day) + "T10:00").c_str(), 1);
        cmd(s, "memoria avalia", {id, g});
    };
    grade("aaaa0001", "2027-03-01", "3");  // first: does not count for retention
    grade("aaaa0001", "2027-03-03", "3");  // counts, remembered
    grade("aaaa0001", "2027-03-10", "1");  // counts, a lapse
    grade("aaaa0001", "2027-03-10", "3");  // the same day: does not count
    grade("bbbb0001", "2027-03-05", "4");
    grade("bbbb0001", "2027-03-13", "2");  // counts, remembered
    ::setenv("STUDIUM_AGORA", "2027-03-22T13:42", 1);
    const Result stats = cmd(s, "memoria estatistica", {}, {{"de", "2027-03-01"}, {"ate", "2027-03-22"}});
    v.clear();
    for (const auto& row : stats.rows) v[row[0]] = row[1];
    EQUAL(v["Revisões no período"], std::string("6"));
    EQUAL(v["Retenção observada"], std::string("66,7 % (2 de 3)"));
    EQUAL(v["Lapsos no período"], std::string("1"));
    EQUAL(v["Dias com revisão"], std::string("5 de 22"));
    CHECK(text::starts_with(v["Revisões por dia com revisão"], "1,2 em média, 2 no máximo"));
    CHECK(v.count("Assunto rede"));
    const Result rede = cmd(s, "memoria estatistica", {}, {{"de", "2027-03-01"}, {"assunto", "rede"}});
    v.clear();
    for (const auto& row : rede.rows) v[row[0]] = row[1];
    EQUAL(v["Retenção observada"], std::string("50,0 % (1 de 2)"));
    // Outside the period: no data.
    v.clear();
    for (const auto& row : cmd(s, "memoria estatistica", {}, {{"de", "2026-01-01"}, {"ate", "2026-01-31"}}).rows)
        v[row[0]] = row[1];
    EQUAL(v["Retenção observada"], std::string("sem dados"));
    // The plan: a prediction, nothing written.
    const std::string state = files::read(root + "/" + std::string(memoria::kStateFile));
    const Result plan = cmd(s, "memoria plano", {}, {{"data", "2027-06-30"}});
    CHECK(plan.message.find("Previsão") != std::string::npos);
    bool marked = false;
    for (const auto& row : plan.rows) marked = marked || (row[0] == "Revisões marcadas até a data" && row[1] == "2");
    CHECK(marked);
    EQUAL(files::read(root + "/" + std::string(memoria::kStateFile)), state);
    THROWS(cmd(s, "memoria plano", {}, {{"data", "2027-01-01"}}));
}

// MEM-007: the fit is judged on later reviews it did not see. Enough data of a person unlike the average: adopted,
// and the same data give the same parameters. Too little: the baseline stays. A person who changed (the past
// teaches what no longer holds): the training improves and the validation worsens, and the baseline stays. Extreme
// parameters stay finite and within bounds. Reviews dated after today are left out.
TEST(mem_007_ajuste_validado) {
    fsrs::Weights unlike = fsrs::defaults();
    unlike[0] = 0.08, unlike[2] = 1.1, unlike[8] = 1.4, unlike[20] = 0.3;
    const auto data = simulate(unlike, 600, 7);
    const fsrs::Report good = fsrs::fit(data);
    CHECK(good.improved);
    CHECK(good.validation > 0 && good.train > good.validation);
    CHECK(good.after.loss < good.before.loss && good.after.brier < good.before.brier);
    EQUAL(fsrs::fit(data).weights == good.weights, true);
    // UI-CMD-011: the optimizer counts its steps, up to the total it announced, and gives the same parameters.
    int reached = 0, steps = 0;
    const fsrs::Report heard = fsrs::fit(data, fsrs::defaults(), INT_MAX, {}, [&](int done, int total) {
        CHECK(done > reached && done <= total);
        reached = done;
        steps = total;
    });
    CHECK(steps > 0 && reached == steps && heard.weights == good.weights);
    // Too little.
    const fsrs::Report few = fsrs::fit(simulate(unlike, 1, 3));
    EQUAL(few.mode, std::string("insuficiente"));
    CHECK(few.weights == fsrs::defaults());
    // A person who changed: someone who forgot quickly, and from day 200 on remembers like the published average.
    const auto changed = simulate(unlike, 600, 11, 200, fsrs::defaults());
    const fsrs::Report worse = fsrs::fit(changed);
    CHECK(!worse.improved);
    CHECK(worse.weights == fsrs::defaults());
    CHECK(worse.train_after.loss < worse.train_before.loss);
    CHECK(worse.decision.find("sobreajuste") != std::string::npos);
    // Extremes.
    fsrs::Weights high;
    for (int i = 0; i < fsrs::kCount; ++i) high[size_t(i)] = fsrs::bounds()[size_t(i)].high;
    const fsrs::Report extreme = fsrs::fit(simulate(high, 300, 5));
    for (int i = 0; i < fsrs::kCount; ++i) {
        CHECK(std::isfinite(extreme.weights[size_t(i)]));
        CHECK(extreme.weights[size_t(i)] >= fsrs::bounds()[size_t(i)].low &&
              extreme.weights[size_t(i)] <= fsrs::bounds()[size_t(i)].high);
    }
    CHECK(std::isfinite(extreme.after.loss) && std::isfinite(extreme.before.loss));
    // The future is left out.
    int last = 0;
    for (const auto& h : data) last = std::max(last, h.back().day);
    std::vector<fsrs::History> ahead = data;
    ahead.push_back({{last + 1, 3}, {last + 5, 3}, {last + 20, 1}});
    const fsrs::Report today = fsrs::fit(ahead, fsrs::defaults(), last);
    EQUAL(today.future, 3);
    CHECK(today.weights == good.weights);  // what was left out changed nothing
    // A fit asked to stop stops, and nothing is returned.
    THROWS(fsrs::fit(data, fsrs::defaults(), INT_MAX, [] { return true; }));
}

// DIA-001: entries in two months and two years, on the edges of the periods; the list of a week, a month and a year
// with its count and its last entry; an empty period says so; a review is made once, with what the period had, and
// its synthesis is left to the person.
TEST(dia_001_periodos_e_revisoes) {
    Space s;
    for (const char* d : {"2026-12-31", "2027-01-01", "2027-03-01", "2027-03-07", "2027-03-08"}) {
        at((std::string(d) + "T09:00").c_str());
        diary(s, "diario hoje");
    }
    at("2027-03-22T13:42");
    const auto count = [&](Options o) { return diary(s, "diario lista", {}, o).rows.size(); };
    EQUAL(count({{"periodo", "ano"}, {"data", "2026-06-01"}}), size_t{1});
    EQUAL(count({{"periodo", "ano"}, {"data", "2027-06-01"}}), size_t{4});
    EQUAL(count({{"periodo", "mes"}, {"data", "2027-03-15"}}), size_t{3});
    EQUAL(count({{"periodo", "semana"}, {"data", "2027-03-07"}}), size_t{2});  // Monday 1 to Sunday 7 of March
    EQUAL(count({{"periodo", "semana"}, {"data", "2027-01-01"}}), size_t{2});  // the week crosses the year
    EQUAL(count({{"de", "2027-03-07"}, {"ate", "2027-03-08"}}), size_t{2});
    const Result march = diary(s, "diario lista", {}, {{"periodo", "mes"}, {"data", "2027-03-15"}});
    CHECK(march.message.find("3 entradas") == 0 && march.message.find("a última em 08/03/2027") != std::string::npos);
    const Result none = diary(s, "diario lista", {}, {{"periodo", "mes"}, {"data", "2027-02-10"}});
    EQUAL(none.rows.size(), size_t{0});
    CHECK(none.message.find("Nenhuma entrada de 01/02/2027 a 28/02/2027") == 0);
    THROWS(diary(s, "diario lista", {}, {{"periodo", "quinzena"}}));
    // The review of March: the list of the month, a heading for the synthesis, and never twice.
    const Result review = diary(s, "diario revisao", {"mes"}, {{"data", "2027-03-10"}});
    const std::string path = review.json.str("arquivo");
    EQUAL(path, std::string("Diarium/2027/2027-03-22-revisao-de-marco-de-2027.org"));
    const std::string text = files::read(s.ws.root() + "/" + path);
    CHECK(text.find("#+STUDIUM_REVISAO: mes 2027-03") != std::string::npos);
    CHECK(text.find("01/03/2027 a 31/03/2027: 3 entradas") != std::string::npos);
    CHECK(text.find("[[file:../2027/2027-03-08.org]") != std::string::npos);
    CHECK(text.find("* Síntese\n") != std::string::npos);
    files::write_atomic(s.ws.root() + "/" + path, text + "O mês foi de leitura.\n");
    const Result again = diary(s, "diario revisao", {"mes"}, {{"data", "2027-03-31"}});
    CHECK(again.message.find("já existe") != std::string::npos);
    CHECK(files::read(s.ws.root() + "/" + path).find("O mês foi de leitura.") != std::string::npos);
    // The week of the year's turn is named by ISO 8601: week 53 of 2026.
    EQUAL(diary(s, "diario revisao", {"semana"}, {{"data", "2027-01-02"}}).json.str("arquivo"),
          std::string("Diarium/2027/2027-01-03-revisao-da-semana-53-de-2026.org"));
    // In the list, the collection field of the filter is known.
    CHECK(diarium::parse_filter("colecao=poemas", Date::from(2027, 3, 22)).collection == "poemas");
}

// DIA-002: two entries linked to a theme and a person of the personal index; the person renamed keeps the links; a
// link to what left the index is said as broken; relations between entries both ways; nothing of it reaches a project.
TEST(dia_002_indice_pessoal_e_relacoes) {
    Space s;
    s.simple();
    at("2027-03-20T09:00");
    diary(s, "diario hoje");
    at("2027-03-21T09:00");
    diary(s, "diario hoje");
    at("2027-03-22T13:42");
    const Result made = diary(s, "diario indice novo", {"pessoa", "Maria Duarte"});
    EQUAL(made.json.str("id"), std::string("maria-duarte"));
    diary(s, "diario indice novo", {"tema", "Tempo"});
    diary(s, "diario indice novo", {"lugar", "Biblioteca"}, {{"id", "bib"}});
    THROWS(diary(s, "diario indice novo", {"tema", "Tempo"}));  // the same identifier
    THROWS(diary(s, "diario indice novo", {"bicho", "Gato"}));  // not a kind of the index
    const std::string d20 = s.ws.root() + "/Diarium/2027/2027-03-20.org",
                      d21 = s.ws.root() + "/Diarium/2027/2027-03-21.org";
    files::write_atomic(d20,
                        files::read(d20) + "Conversa com [[id:maria-duarte][Maria]] sobre o [[id:tempo][tempo]].\n");
    files::write_atomic(d21, files::read(d21) + "O [[id:tempo][tempo]] de novo, na [[id:bib][biblioteca]].\n");
    std::map<std::string, std::string> mentions;
    for (const auto& row : diary(s, "diario indice lista").rows) mentions[row[0]] = row[3];
    EQUAL(mentions["tempo"], std::string("2"));
    EQUAL(mentions["maria-duarte"], std::string("1"));
    EQUAL(diary(s, "diario indice mostra", {"tempo"}).rows.size(), size_t{2});
    // Renamed: the heading changes, the links keep pointing to the identifier.
    diary(s, "diario indice renomeia", {"maria-duarte", "Maria D."});
    CHECK(files::read(s.ws.root() + "/Diarium/Indice/indice.org").find("* Maria D. :pessoa:") != std::string::npos);
    EQUAL(diary(s, "diario indice mostra", {"maria-duarte"}).rows.size(), size_t{1});
    EQUAL(diary(s, "diario indice confere").status, 0);
    // Out of the index: the link is broken, and said where.
    std::string index = files::read(s.ws.root() + "/Diarium/Indice/indice.org");
    index = replaced(index, ":ID:       bib", ":ID:       biblioteca-central");
    files::write_atomic(s.ws.root() + "/Diarium/Indice/indice.org", index);
    const Result broken = diary(s, "diario indice confere");
    EQUAL(broken.status, 1);
    EQUAL(broken.rows.size(), size_t{1});
    CHECK(broken.rows[0][0] == "Diarium/2027/2027-03-21.org" && broken.rows[0][2].find("bib") != std::string::npos);
    // Relations, both ways.
    diary(s, "diario relaciona", {"2027-03-21.org", "2027-03-20.org"}, {{"como", "continua"}});
    const Result from = diary(s, "diario relacoes", {"2027-03-20.org"});
    EQUAL(from.rows.size(), size_t{1});
    CHECK(from.rows[0][0] == "de" && from.rows[0][2] == "continua");
    Screen screen(s.ws, 100, 30);
    screen.app.go("diario-entrada/2027/2027-03-20.org");
    CHECK(screen.shows("Relações"));
    CHECK(screen.shows("de 2027"));  // "de <título> (21/03/2027), continua"
    diary(s, "diario relaciona", {"2027-03-21.org", "2027-03-20.org"}, {{"remove", ""}});
    EQUAL(diary(s, "diario relacoes", {"2027-03-20.org"}).rows.size(), size_t{0});
    // Private: the project's search finds nothing of the index nor of the entries.
    const std::string project = s.ws.project_path("tcc");
    CHECK(!files::exists(project + "/Diarium"));
    EQUAL(files::read(project + "/.gitignore").find("Diarium"), std::string::npos);
}

// DIA-003: a collection is made, takes entries in an order, moves one to another collection without copying the
// text, is renamed keeping its identifier; nothing of a project is asked for.
TEST(dia_003_colecoes) {
    Space s;
    for (const char* d : {"2027-03-20", "2027-03-21", "2027-03-22"}) {
        at((std::string(d) + "T09:00").c_str());
        diary(s, "diario hoje");
    }
    at("2027-03-22T13:42");
    diary(s, "diario colecao nova", {"Poemas"}, {{"descricao", "o que escrevi em verso"}});
    diary(s, "diario colecao nova", {"Estudos de idioma"}, {{"id", "idiomas"}});
    diary(s, "diario colecao inclui", {"poemas", "2027-03-21.org"});
    diary(s, "diario colecao inclui", {"poemas", "2027-03-22.org"});
    diary(s, "diario colecao inclui", {"poemas", "2027-03-20.org"}, {{"posicao", "1"}});
    THROWS(diary(s, "diario colecao inclui", {"poemas", "2027-03-20.org"}));
    Result shown = diary(s, "diario colecao mostra", {"poemas"});
    EQUAL(shown.rows.size(), size_t{3});
    EQUAL(shown.rows[0][1], std::string("2027-03-20"));
    diary(s, "diario colecao ordena", {"poemas", "2027-03-22.org", "1"});
    EQUAL(diary(s, "diario colecao mostra", {"poemas"}).rows[0][1], std::string("2027-03-22"));
    // Moved: one place only, and the entry itself untouched.
    const std::string entry = s.ws.root() + "/Diarium/2027/2027-03-21.org";
    const std::string before = files::read(entry);
    diary(s, "diario colecao move", {"2027-03-21.org", "poemas", "idiomas"});
    EQUAL(diary(s, "diario colecao mostra", {"poemas"}).rows.size(), size_t{2});
    EQUAL(diary(s, "diario colecao mostra", {"idiomas"}).rows.size(), size_t{1});
    EQUAL(files::read(entry), before);
    const std::vector<std::string> holding = diarium::collections_of(s.ws, "Diarium/2027/2027-03-21.org");
    CHECK(holding.size() == 1 && holding[0] == "Estudos de idioma");
    // The list filters by collection.
    EQUAL(diary(s, "diario lista", {}, {{"colecao", "poemas"}}).rows.size(), size_t{2});
    diarium::Filter f = diarium::parse_filter("colecao=idiomas", Date::from(2027, 3, 22));
    EQUAL(diarium::search(s.ws, f).size(), size_t{1});
    // Renamed: the title changes, the identifier stays.
    diary(s, "diario colecao renomeia", {"poemas", "Versos"});
    std::map<std::string, std::string> titles;
    for (const auto& row : diary(s, "diario colecao lista").rows) titles[row[0]] = row[1];
    EQUAL(titles["poemas"], std::string("Versos"));
    // The file is Org, read without the Studium.
    const std::string file = files::read(s.ws.root() + "/Diarium/Colecoes/poemas.org");
    CHECK(file.find("#+TITLE: Versos") == 0 && file.find("- [[file:../2027/2027-03-22.org][") != std::string::npos);
    THROWS(diary(s, "diario colecao mostra", {"inexistente"}));
}

// DIA-004: one entry exported out of three, with the fields chosen, outside the workspace only, shown first; a
// backup of the diary alone, encrypted when age is there, restored into a new folder; taking a part to a project
// asks first, and keeps the way back only when asked; the project's copy carries nothing of the diary.
TEST(dia_004_exportacao_e_backup_do_diario) {
    Space s;
    s.simple();
    for (const char* d : {"2027-03-20", "2027-03-21", "2027-03-22"}) {
        at((std::string(d) + "T09:00").c_str());
        diary(s, "diario hoje");
    }
    at("2027-03-22T13:42");
    const std::string d21 = s.ws.root() + "/Diarium/2027/2027-03-21.org";
    files::write_atomic(d21, files::read(d21) +
                                 "Segredo do dia 21, com [[file:../../Proiecta/tcc/Notae/x.org][uma nota]].\n");
    const std::string d20 = s.ws.root() + "/Diarium/2027/2027-03-20.org";
    files::write_atomic(d20, files::read(d20) + "Só do dia 20.\n");
    const fixture::Temporary out;
    THROWS(diary(s, "diario exporta", {out.path}));  // nothing chosen
    THROWS(diary(s, "diario exporta", {s.ws.root()}, {{"entradas", "2027-03-21.org"}, {"confirmar", ""}}));  // inside
    const Result preview = diary(s, "diario exporta", {out.path}, {{"entradas", "2027-03-21.org"}});
    EQUAL(preview.rows.size(), size_t{1});
    for (const files::Entry& e : files::list(out.path)) CHECK(!text::starts_with(e.name, "diario-"));  // shown only
    const Result done =
        diary(s, "diario exporta", {out.path},
              {{"entradas", "2027-03-21.org"}, {"campos", "data,texto"}, {"como", "md"}, {"confirmar", ""}});
    const std::string exported = files::read(done.json.str("arquivo"));
    CHECK(exported.find("Segredo do dia 21, com uma nota.") != std::string::npos);  // the path of the workspace is gone
    CHECK(exported.find("Proiecta") == std::string::npos && exported.find("Só do dia 20") == std::string::npos);
    CHECK(exported.find("#+") == std::string::npos);  // no header line leaves
    // The backup of the diary alone: a backup like the others, named apart, checked and restored into a new folder.
    const fixture::Temporary disk;
    const Result saved = diary(s, "diario backup", {disk.path});
    const std::string file = saved.json.str("arquivo");
    CHECK(text::starts_with(files::name(file), "studium-diario-"));
    for (auto& x : commands())
        if (x.name == "backup verifica") {
            Context c{s.ws, "", false};
            CHECK(x.run(c, Arguments{{file}, {}}).message.find("confere") != std::string::npos ||
                  x.run(c, Arguments{{file}, {}}).status == 0);
        }
    const std::string target = disk.path + "/restaurado";
    const backup::Restored back = backup::restore(file, target);
    CHECK(files::is_file(target + "/Diarium/2027/2027-03-21.org"));
    CHECK(!files::exists(target + "/Proiecta"));
    CHECK(back.files >= 3);
    EQUAL(backup::list(disk.path).size(), size_t{0});  // not a backup of the workspace: the pruning never takes it
    if (!process::which("age").empty() && !process::which("age-keygen").empty()) {
        const fixture::Temporary keys;
        const std::string identity = keys.path + "/chave.txt";
        CHECK(process::capture({"age-keygen", "-o", identity}).ok());
        std::string recipient;
        for (const std::string& line : text::lines(files::read(identity)))
            if (text::starts_with(line, "# public key: ")) recipient = line.substr(14);
        const Result locked = diary(s, "diario backup", {disk.path}, {{"para", recipient}});
        CHECK(locked.json.flag("cifrado"));
        const backup::Restored opened = backup::restore(locked.json.str("arquivo"), disk.path + "/aberto", identity);
        CHECK(files::is_file(disk.path + "/aberto/Diarium/2027/2027-03-20.org"));
    }
    // Taking a part to a project: first said, then done; no link unless asked.
    THROWS(diary(s, "diario leva", {"2027-03-20.org", "tcc"}));
    EQUAL(notae::list(s.ws, "tcc").size(), size_t{0});
    diary(s, "diario leva", {"2027-03-20.org", "tcc"}, {{"confirmar", ""}});
    EQUAL(notae::list(s.ws, "tcc").size(), size_t{1});
    CHECK(files::read(d20).find("#+STUDIUM_LEVADO") == std::string::npos);
    // The project's copy: the note that came from the diary, and nothing else of it.
    const fixture::Temporary copies;
    for (auto& x : commands())
        if (x.name == "projeto exporta") {
            Context c{s.ws, "tcc", false};
            x.run(c, Arguments{{}, {{"destino", copies.path}}});
        }
    std::string copy;
    for (const files::Entry& e : files::list(copies.path))
        if (files::extension(e.name) == ".studium") copy = copies.path + "/" + e.name;
    CHECK(!copy.empty());
    const process::Output listed = process::capture({"tar", "-tzf", copy});
    CHECK(listed.ok() && listed.out.find("Notae/Acervo/") != std::string::npos);
    CHECK(listed.out.find("Diarium") == std::string::npos);
}

// ---------------------------------------------------------------- Notae

namespace {

bool has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }
notae::Note note_of(Space& s, const std::string& id) { return notae::get(s.ws, "tcc", id); }
std::string body_of(Space& s, const std::string& id) { return files::read(root_of(s) + "/" + note_of(s, id).path); }
void write_body(Space& s, const std::string& id, const std::string& text) {
    files::write_atomic(root_of(s) + "/" + note_of(s, id).path, text);
}
const notae::Link* link_in(const std::vector<notae::Link>& rows, std::string_view way, std::string_view kind,
                           std::string_view target) {
    for (const notae::Link& l : rows)
        if (l.way == way && l.kind == kind && l.target == target) return &l;
    return nullptr;
}
void two_notes(Space& s) {
    s.simple();
    cmd(s, "notae nova", {"Nota A"}, {{"id", "a"}});
    cmd(s, "notae nova", {"Nota B"}, {{"id", "b"}});
}

}  // namespace

TEST(not_001_vinculos_nos_dois_sentidos_e_mover) {
    Space s;
    two_notes(s);
    cmd(s, "notae vincula", {"a", "b"});
    cmd(s, "notae relaciona", {"a", "b"}, {{"tipo", "fundamenta"}, {"motivo", "A medição sustenta B"}});
    write_body(s, "a", "Ver [[file:b.org][a outra]] e [cite:@inexistente].\n");
    files::write_atomic(root_of(s) + "/Scriptorium/capitulo.org", "* Capítulo\n\n{{notae:b}}\n");
    // Renamed and moved: the identifier stays, every link follows.
    cmd(s, "notae altera", {"b"}, {{"titulo", "Nota B renomeada"}});
    const Result preview = cmd(s, "notae move", {"b", "Notae/Temas/b.org"});
    CHECK(!preview.changed && files::exists(root_of(s) + "/Notae/Acervo/b.org"));
    CHECK(has(preview.message, "Repita com --confirmar"));
    cmd(s, "notae move", {"b", "Notae/Temas/b.org"}, {{"confirmar", ""}});
    CHECK(!files::exists(root_of(s) + "/Notae/Acervo/b.org") && files::exists(root_of(s) + "/Notae/Temas/b.org"));
    EQUAL(note_of(s, "b").path, std::string("Notae/Temas/b.org"));
    CHECK(has(body_of(s, "a"), "[[file:../Temas/b.org][a outra]]"));
    const std::vector<notae::Link> into_b = conhecimento::link_table(s.ws, "tcc", note_of(s, "b"));
    CHECK(link_in(into_b, "entrada", "vínculo", "a") && link_in(into_b, "entrada", "fundamentada por", "a"));
    CHECK(link_in(into_b, "entrada", "link", "a") && link_in(into_b, "entrada", "chamada", "Scriptorium/capitulo.org"));
    const std::vector<notae::Link> out_of_a = conhecimento::link_table(s.ws, "tcc", note_of(s, "a"));
    const notae::Link* cited = link_in(out_of_a, "saída", "citação", "@inexistente");
    CHECK(cited && cited->broken && cited->state == "ausente");
    CHECK(link_in(out_of_a, "saída", "vínculo", "b") && !link_in(out_of_a, "saída", "vínculo", "b")->broken);
    // A destination that is not in Notae, or that exists, is refused before anything changes.
    THROWS(cmd(s, "notae move", {"b", "Scriptorium/b.org"}, {{"confirmar", ""}}));
    THROWS(cmd(s, "notae move", {"b", "Notae/Acervo/a.org"}, {{"confirmar", ""}}));
    Screen screen(s.ws, 100, 30, "tcc/nota-vinculos/b");
    CHECK(screen.code() == 127 && screen.shows("VÍNCULOS DA NOTA") && screen.shows("fundamentada por"));
}

TEST(not_002_auditoria_de_vinculos) {
    Space s;
    two_notes(s);
    cmd(s, "notae nova", {"Nota C"}, {{"id", "c"}, {"etiquetas", "Método"}});
    cmd(s, "notae nova", {"Nota D"}, {{"id", "d"}, {"etiquetas", "metodo"}});
    // Orphans are said, not errors.
    Result r = cmd(s, "notae vinculos confere");
    EQUAL(r.status, 1);  // the tag written two ways is a problem
    bool orphan = false, tag = false;
    for (const auto& row : r.rows) {
        orphan = orphan || (row[0] == "c" && has(row[1], "órfã"));
        tag = tag || has(row[1], "dois modos");
    }
    CHECK(orphan && tag);
    cmd(s, "notae independente", {"c"});
    r = cmd(s, "notae vinculos confere");
    for (const auto& row : r.rows)
        if (row[0] == "c") CHECK(has(row[1], "independente"));
    // A broken link, a call inside a note and a cycle.
    const std::string original = "Primeira linha.\nVer [[file:sumiu.org][algo]].\n{{notae:b}}\nÚltima linha.\n";
    write_body(s, "a", original);
    write_body(s, "b", "{{notae:a}}\n");
    r = cmd(s, "notae vinculos confere");
    std::string all;
    for (const auto& row : r.rows) all += row[1] + "\n";
    CHECK(has(all, "link quebrado: Notae/Acervo/sumiu.org"));
    CHECK(has(all, "chamada dentro de uma nota") && has(all, "ciclo de chamadas"));
    // The correction shows first and then changes only that line.
    files::write_atomic(root_of(s) + "/Notae/Acervo/achado.org", "* achado\n");
    const Result shown = cmd(s, "notae vinculos corrige", {"a", "Notae/Acervo/sumiu.org", "Notae/Acervo/achado.org"});
    CHECK(!shown.changed && body_of(s, "a") == original);
    cmd(s, "notae vinculos corrige", {"a", "Notae/Acervo/sumiu.org", "Notae/Acervo/achado.org"}, {{"confirmar", ""}});
    EQUAL(body_of(s, "a"), replaced(original, "sumiu.org", "achado.org"));
    // A link of the record to a note that left is corrected to another note.
    cmd(s, "notae vincula", {"c", "d"});
    const std::string record = root_of(s) + "/" + std::string("Notae/Registros/c.json");
    files::write_atomic(record, replaced(files::read(record), "\"d\"", "\"sumida\""));
    THROWS(cmd(s, "notae vinculos corrige", {"c", "sumida", "inexistente"}, {{"confirmar", ""}}));
    cmd(s, "notae vinculos corrige", {"c", "sumida", "d"}, {{"confirmar", ""}});
    CHECK(notae::links(note_of(s, "c")) == std::vector<std::string>{"d"});
}

TEST(not_003_relacoes_tipadas) {
    Space s;
    two_notes(s);
    THROWS(cmd(s, "notae relaciona", {"a", "b"}, {{"tipo", "contradiz"}}));  // the reason is required
    cmd(s, "notae relaciona", {"a", "b"},
        {{"tipo", "contradiz"}, {"motivo", "Amostras diferentes"}, {"ancora", "p. 12"}});
    cmd(s, "notae relaciona", {"b", "a"}, {{"tipo", "é contraexemplo de"}, {"motivo", "Caso de borda"}});
    THROWS(cmd(s, "notae relaciona", {"a", "b"}, {{"tipo", "contradiz"}, {"motivo", "de novo"}}));
    THROWS(cmd(s, "notae relaciona", {"a", "a"}, {{"tipo", "fundamenta"}, {"motivo", "x"}}));
    const std::vector<notae::Relation> of_b = notae::relations(s.ws, "tcc", note_of(s, "b"));
    bool reverse = false, own = false;
    for (const notae::Relation& r : of_b) {
        reverse = reverse || (r.incoming && r.label == "contradita por" && r.other == "a" && r.anchor == "p. 12" &&
                              r.reason == "Amostras diferentes" && !r.author.empty() && !r.date.empty());
        own = own || (!r.incoming && r.label == "é contraexemplo de");
    }
    CHECK(reverse && own);
    const Result filtered = cmd(s, "notae relacoes", {"b"}, {{"tipo", "contradiz"}});
    EQUAL(filtered.rows.size(), size_t(1));
    // Another project only when chosen; seen from there with --todos.
    Draft d;
    d.title = "Outro";
    d.id = "outro";
    d.nature = "tcc";
    fundacao::create(s.ws, d);
    Context other{s.ws, "outro", false};
    for (auto& x : commands())
        if (x.name == "notae nova") x.run(other, Arguments{{"Nota de fora"}, {{"id", "fora"}}});
    THROWS(cmd(s, "notae relaciona", {"a", "fora"}, {{"tipo", "complementa"}, {"motivo", "x"}}));
    for (auto& x : commands())
        if (x.name == "notae relaciona")
            x.run(other, Arguments{{"fora", "a"},
                                   {{"tipo", "complementa"}, {"motivo", "Mesmo método"}, {"projeto-alvo", "tcc"}}});
    CHECK(!link_in(conhecimento::link_table(s.ws, "tcc", note_of(s, "a")), "entrada", "complementada por", "fora"));
    CHECK(
        link_in(conhecimento::link_table(s.ws, "tcc", note_of(s, "a"), true), "entrada", "complementada por", "fora"));
    cmd(s, "notae relaciona", {"a", "b"}, {{"tipo", "contradiz"}, {"remove", ""}});
    EQUAL(cmd(s, "notae relacoes", {"a"}, {{"tipo", "contradiz"}}).rows.size(), size_t(0));
}

TEST(not_004_versoes_comparadas_e_espelhos) {
    Space s;
    two_notes(s);
    write_body(s, "a", "linha um\nlinha dois\nlinha três\n");
    cmd(s, "notae versao salva", {"a", "Primeira redação"}, {{"motivo", "Antes da revisão do orientador"}});
    const notae::Note saved = note_of(s, "a");
    const Json* v = saved.data.find("snapshots");
    CHECK(v && v->items().size() == 1 && v->items()[0].str("reason") == "Antes da revisão do orientador");
    files::write_atomic(root_of(s) + "/Scriptorium/capitulo.org", "* Capítulo\n\n{{notae:a}}\n");
    cmd(s, "notae espelha", {"Scriptorium/capitulo.org"});
    write_body(s, "a", "linha um\nlinha 2\nlinha três\nlinha quatro\n");
    const Result d = cmd(s, "notae versao compara", {"a", "v0001"});
    CHECK(has(d.text, "-linha dois\n+linha 2\n") && has(d.text, "+linha quatro\n"));
    CHECK(has(d.message, "1 linha saiu e 2 linhas entraram"));
    // The mirror knows which text of the note it used; the version list and the check say it.
    const Result list = cmd(s, "notae versao lista", {"a"});
    CHECK(list.rows.size() == 2 && has(list.rows[0][5], "Scriptorium/Exportacoes"));
    const Result checked = cmd(s, "notae verifica", {"Scriptorium/capitulo.org"});
    CHECK(!checked.rows.empty() && has(checked.rows[0].back(), "a (o espelho tem v0001)"));
    // A version that does not match its SHA-256 is not compared.
    const std::string version = root_of(s) + "/Notae/Versoes/a/v0001.org";
    files::write_atomic(version, "adulterada\n");
    THROWS(cmd(s, "notae versao compara", {"a", "v0001"}));
}

TEST(not_004_diferenca_de_linhas) {
    // Whatever the two texts, the lines kept and removed give the first, the kept and added give the second.
    std::mt19937 rng(7);
    for (int t = 0; t < 3000; ++t) {
        std::string a, b;
        for (int i = 0, n = int(rng() % 14); i < n; ++i) a += std::string(1, char('a' + rng() % 4)) + "\n";
        for (int i = 0, n = int(rng() % 14); i < n; ++i) b += std::string(1, char('a' + rng() % 4)) + "\n";
        std::string first, second;
        int before = 0, after = 0;
        for (const diff::Line& l : diff::lines(a, b)) {
            if (l.op != '+') {
                first += l.text + "\n";
                CHECK(l.before == ++before);
            }
            if (l.op != '-') {
                second += l.text + "\n";
                CHECK(l.after == ++after);
            }
        }
        EQUAL(first, a);
        EQUAL(second, b);
    }
    EQUAL(diff::unified(diff::lines("a\nb\nc\n", "a\nx\nc\n"), 1), std::string("@@ -1,3 +1,3 @@\n a\n-b\n+x\n c\n"));
    // Past the limit of changes, the texts differ whole, and memory stays small.
    std::string big_a, big_b;
    for (int i = 0; i < 5000; ++i) {
        big_a += "a" + std::to_string(i) + "\n";
        big_b += "b" + std::to_string(i) + "\n";
    }
    EQUAL(diff::lines(big_a, big_b, 100).size(), size_t(10000));
}

TEST(not_005_modelos_da_pessoa) {
    Space s;
    s.simple();
    const std::string models = s.ws.root() + "/Templates/Notae";
    cmd(s, "notae modelo copia", {"ensaio"});
    CHECK(files::exists(models + "/ensaio.org"));
    files::write_atomic(models + "/ensaio.org", "#+TITLE: {{titulo}}\n\n* Tese\n");
    cmd(s, "notae nova", {"Primeiro ensaio"}, {{"id", "e1"}, {"tipo", "ensaio"}});
    EQUAL(body_of(s, "e1"), std::string("#+TITLE: Primeiro ensaio\n\n* Tese\n"));
    const notae::Note first = note_of(s, "e1");
    const Json* model = first.data.find("model");
    CHECK(model && model->str("name") == "ensaio" && model->str("sha256").size() == 64);
    // A new text of the model changes the notes made afterwards, not those made before.
    files::write_atomic(models + "/ensaio.org", "#+TITLE: {{titulo}}\n\n* Tese, segunda forma\n");
    cmd(s, "notae nova", {"Segundo ensaio"}, {{"id", "e2"}, {"tipo", "ensaio"}});
    CHECK(has(body_of(s, "e2"), "segunda forma") && !has(body_of(s, "e1"), "segunda forma"));
    // A model that cannot be used is refused, and nothing is written.
    files::write_atomic(models + "/ensaio.org", "#+TITLE: {{titulo}}\n{{inexistente}}\n");
    THROWS(cmd(s, "notae nova", {"Terceiro ensaio"}, {{"id", "e3"}, {"tipo", "ensaio"}}));
    CHECK(!files::exists(root_of(s) + "/" + std::string("Notae/Registros/e3.json")) &&
          !files::exists(root_of(s) + "/Notae/Acervo/e3.org"));
    // A model of the person's own, with a base type; LaTeX values are escaped; nothing in a model runs.
    cmd(s, "notae modelo copia", {"tecnica"}, {{"como", "entrevista"}, {"formato", "latex"}});
    files::write_atomic(models + "/entrevista.tex",
                        "% STUDIUM_MODELO_TIPO: tecnica\n\\section{ {{titulo}} }\n$(date)\n");
    cmd(s, "notae nova", {"P&D 50%"}, {{"id", "ent"}, {"modelo", "entrevista"}});
    EQUAL(note_of(s, "ent").type, std::string("tecnica"));
    EQUAL(body_of(s, "ent"), std::string("\\section{ P\\&D 50\\% }\n$(date)\n"));
    THROWS(cmd(s, "notae nova", {"Outra"}, {{"modelo", "entrevista"}, {"tipo", "ensaio"}}));
    THROWS(cmd(s, "notae nova", {"Outra"}, {{"modelo", "nao-existe"}}));
    // A link in the folder of models is said, not followed.
    files::write_atomic(s.ws.root() + "/Templates/fora-de-lugar.org", "* fora\n");
    CHECK(::symlink((s.ws.root() + "/Templates/fora-de-lugar.org").c_str(), (models + "/fora.org").c_str()) == 0);
    bool said = false;
    for (const auto& row : cmd(s, "notae modelos").rows) said = said || (row[0] == "fora" && has(row[4], "simbólico"));
    CHECK(said);
    THROWS(cmd(s, "notae nova", {"Outra"}, {{"modelo", "fora"}}));
}

TEST(not_006_fila_de_revisao_epistemica) {
    Space s;
    two_notes(s);
    cmd(s, "notae nova", {"Nota C"}, {{"id", "c"}, {"etiquetas", "cap1"}});
    at("2027-01-10T10:00");
    cmd(s, "notae estado", {"a", "hipotese"}, {{"motivo", "Ainda sem medição"}});
    cmd(s, "notae estado", {"c", "hipotese"}, {{"motivo", "Ainda sem medição"}});
    write_body(s, "b", "Afirmação.\n");
    cmd(s, "notae estado", {"b", "confirmado"}, {{"motivo", "Medido"}});
    at("2027-03-22T13:42");
    Result r = cmd(s, "notae revisao");
    std::map<std::string, std::string> why;
    for (const auto& row : r.rows) why[row[0]] = row[5];
    CHECK(why.count("a") && why.count("c") && !why.count("b"));
    EQUAL(cmd(s, "notae revisao", {}, {{"dias", "90"}}).rows.size(), size_t(0));
    EQUAL(cmd(s, "notae revisao", {}, {{"etiqueta", "cap1"}}).rows.size(), size_t(1));
    files::write_atomic(root_of(s) + "/Scriptorium/capitulo.org", "{{notae:a}}\n");
    r = cmd(s, "notae revisao", {}, {{"capitulo", "Scriptorium/capitulo.org"}});
    CHECK(r.rows.size() == 1 && r.rows[0][0] == "a");
    // A confirmation whose text changed comes back, by the rule of before; nothing is classified by itself.
    write_body(s, "b", "Afirmação mudada.\n");
    r = cmd(s, "notae revisao");
    bool back = false;
    for (const auto& row : r.rows) back = back || (row[0] == "b" && has(row[5], "texto mudou"));
    CHECK(back && note_of(s, "b").data.str("epistemic") == "confirmado");
    // The state stays in the audit listing and leaves the scientific text alone.
    const Result listed = cmd(s, "notae lista", {}, {{"estado", "hipotese"}});
    EQUAL(listed.rows.size(), size_t(2));
    THROWS(cmd(s, "notae espelha", {"Scriptorium/capitulo.org"}));  // a hypothesis does not go out unasked
    cmd(s, "notae espelha", {"Scriptorium/capitulo.org"}, {{"provisorias", ""}});
    std::string mirror;
    for (const files::Entry& e : files::list(root_of(s) + "/Scriptorium/Exportacoes"))
        if (!text::ends_with(e.name, ".json")) mirror = files::read(root_of(s) + "/Scriptorium/Exportacoes/" + e.name);
    CHECK(!mirror.empty() && !has(mirror, "hipotese") && !has(mirror, "STUDIUM"));
    // A live index grouped.
    cmd(s, "notae indice", {"Tudo"}, {{"id", "tudo"}, {"filtro", "tipo=nota"}});
    const Result groups = cmd(s, "notae indice grupos", {"tudo"}, {{"agrupar", "etiqueta"}});
    bool tagged = false;
    for (const auto& row : groups.rows) tagged = tagged || (row[0] == "cap1" && row[1] == "c");
    CHECK(tagged);
}

TEST(not_007_captura_e_decisoes) {
    Space s;
    two_notes(s);
    files::write_atomic(root_of(s) + "/Scriptorium/capitulo.org", "* Capítulo\n");
    cmd(s, "notae captura", {"Ideia do capítulo"}, {{"tipo", "fichamento"}, {"origem", "Scriptorium/capitulo.org"}});
    const notae::Note captured = note_of(s, "ideia-do-capitulo");
    EQUAL(captured.type, std::string("fichamento"));
    CHECK(link_in(conhecimento::link_table(s.ws, "tcc", captured), "saída", "captura", "Scriptorium/capitulo.org"));
    THROWS(cmd(s, "notae captura", {"Fora"}, {{"origem", "../../etc/passwd"}}));
    // From the Scriptorium and the Bibliotheca, the capture begins with where it came from.
    Screen texts(s.ws, 100, 30, "tcc/scriptorium");
    texts.press({"alt+n"});
    CHECK(texts.shows("notae captura --tipo post-it --origem Scriptorium/"));
    // A decision with alternatives, what it bears on and a date to look again: one task, moved, never twice.
    cmd(s, "notae decisao", {"Usar cristal de 20 ppm"},
        {{"escolha", "adotar"},
         {"motivo", "Margem para 5 Mbit/s"},
         {"alternativas", "Oscilador MEMS"},
         {"hipotese", "h01"},
         {"experimento", "exp01"},
         {"prazo", "2027-04-05"}});
    const std::string id = "usar-cristal-de-20-ppm";
    const auto reviews = [&] {
        Agenda agenda(root_of(s));
        agenda.load();
        int n = 0;
        for (const Entry& e : agenda.entries()) n += text::starts_with(e.title, "Rever a decisão:");
        return n;
    };
    EQUAL(reviews(), 1);
    cmd(s, "notae decisao altera", {id}, {{"prazo", "2027-04-12"}, {"motivo", "Margem confirmada"}});
    EQUAL(reviews(), 1);
    CHECK(has(body_of(s, id), "Motivo: Margem confirmada") && has(body_of(s, id), "Rever em: 12/04/2027"));
    Agenda agenda(root_of(s));
    agenda.load();
    bool moved = false;
    for (const Entry& e : agenda.entries())
        moved = moved || (text::starts_with(e.title, "Rever a decisão:") && e.date.iso() == "2027-04-12");
    CHECK(moved);
    // A line the person rewrote is left as it is, and the record still changes.
    write_body(s, id, replaced(body_of(s, id), "Motivo: Margem confirmada", "Motivo, nas minhas palavras: margem"));
    const Result kept = cmd(s, "notae decisao altera", {id}, {{"motivo", "Terceiro motivo"}});
    CHECK(has(kept.message, "ficou como está") && has(body_of(s, id), "nas minhas palavras"));
    const notae::Note decided = note_of(s, id);
    EQUAL(decided.data.find("decision")->str("reason"), std::string("Terceiro motivo"));
    // Filtered by hypothesis, and in a line of time.
    EQUAL(cmd(s, "notae lista", {}, {{"hipotese", "H01"}}).rows.size(), size_t(1));
    EQUAL(cmd(s, "notae decisoes", {}, {{"hipotese", "H02"}}).rows.size(), size_t(0));
    const Result line = cmd(s, "notae decisoes", {}, {{"experimento", "EXP01"}});
    CHECK(line.rows.size() == 1 && line.rows[0][4] == "H01, EXP01" && line.rows[0][5] == "12/04/2027");
}

// ---------------------------------------------------------------- Agenda

namespace {

Agenda agenda_of(Space& s) {
    Agenda a(root_of(s));
    a.load();
    return a;
}
const Entry* titled(const Agenda& a, std::string_view title) {
    for (const Entry& e : a.entries())
        if (e.title == title) return &e;
    return nullptr;
}
std::string id_of(Space& s, std::string_view title) {
    const Agenda a = agenda_of(s);
    const Entry* e = titled(a, title);
    return e ? e->id : "";
}
void task(Space& s, const std::string& title, const std::string& date, Options extra = {}) {
    cmd(s, "agenda nova", {title, date}, std::move(extra));
}

}  // namespace

TEST(age_001_series_excecoes_e_fins_de_mes) {
    Space s;
    s.simple();
    cmd(s, "agenda nova", {"Seminário", "24/03/2027", "10h"},
        {{"reuniao", ""}, {"repete", "semanal"}, {"ate", "2027-05-31"}});
    const std::string id = id_of(s, "Seminário");
    CHECK(!id.empty() && agenda_of(s).find(id)->written_id);
    cmd(s, "agenda excecao", {id, "07/04/2027"});
    std::vector<Date> dates = series_dates(*agenda_of(s).find(id), Date::from(2027, 3, 24), Date::from(2027, 4, 30));
    CHECK(std::find(dates.begin(), dates.end(), Date::from(2027, 4, 7)) == dates.end() &&
          dates.front() == Date::from(2027, 3, 31));
    // Reading twice gives the same occurrences: nothing is written for them.
    EQUAL(agenda_of(s).occurrences(Date::from(2027, 3, 1), Date::from(2027, 6, 30)).size(),
          agenda_of(s).occurrences(Date::from(2027, 3, 1), Date::from(2027, 6, 30)).size());
    // Concluding asks which; one occurrence goes to the next date and the series stays.
    THROWS(cmd(s, "agenda conclui", {id}));
    cmd(s, "agenda conclui", {id}, {{"ocorrencia", ""}});
    const Entry after = *agenda_of(s).find(id);
    CHECK(!after.done && after.date == Date::from(2027, 3, 31) && !after.prop("LAST_REPEAT").empty());
    // Only one occurrence moves: an exception in the series, an entry of its own on the new date.
    THROWS(cmd(s, "agenda adia", {id + "@2027-04-14", "15/04/2027"}));
    cmd(s, "agenda adia", {id + "@2027-04-14", "15/04/2027"}, {{"ocorrencia", ""}});
    const Agenda moved = agenda_of(s);
    CHECK(has(moved.find(id)->prop("EXCECOES"), "2027-04-14"));
    bool single = false;
    for (const Entry& e : moved.entries())
        single = single || (e.prop("SERIE") == id && e.date == Date::from(2027, 4, 15));
    CHECK(single);
    cmd(s, "agenda conclui", {id}, {{"serie", ""}});
    const Entry ended = *agenda_of(s).find(id);
    CHECK(ended.done && ended.repeat.empty() && ended.prop("REPETE_ATE") == "2027-03-31");
    // The 31st of each month falls on the last day of shorter months, and keeps the 31st after them.
    cmd(s, "agenda nova", {"Relatório", "31/01/2027"}, {{"repete", "mensal"}});
    const std::string monthly = id_of(s, "Relatório");
    cmd(s, "agenda conclui", {monthly}, {{"ocorrencia", ""}});
    EQUAL(agenda_of(s).find(monthly)->date.iso(), std::string("2027-02-28"));
    cmd(s, "agenda conclui", {monthly}, {{"ocorrencia", ""}});
    EQUAL(agenda_of(s).find(monthly)->date.iso(), std::string("2027-03-31"));
    // A yearly series on 29/02 has 28/02 in the years without it.
    cmd(s, "agenda nova", {"Aniversário", "29/02/2028"}, {{"repete", "anual"}});
    const std::vector<Date> years =
        series_dates(*agenda_of(s).find(id_of(s, "Aniversário")), Date::from(2028, 2, 29), Date::from(2032, 3, 1));
    CHECK(years.size() == 4 && years[0] == Date::from(2029, 2, 28) && years[3] == Date::from(2032, 2, 29));
}

TEST(age_002_dependencias_e_ciclos) {
    Space s;
    s.simple();
    task(s, "A", "01/04/2027");
    task(s, "B", "05/04/2027");
    task(s, "C", "09/04/2027");
    const std::string a = id_of(s, "A"), b = id_of(s, "B"), c = id_of(s, "C");
    cmd(s, "agenda depende", {b, a}, {{"motivo", "B usa o resultado de A"}});
    cmd(s, "agenda depende", {c, b});
    CHECK(text::starts_with(planejamento::blocking(agenda_of(s), *agenda_of(s).find(c)), "bloqueada por B"));
    THROWS(cmd(s, "agenda depende", {a, c}));  // C→A would close a cycle
    cmd(s, "agenda conclui", {a});
    EQUAL(planejamento::blocking(agenda_of(s), *agenda_of(s).find(b)), std::string("livre"));
    // A task taken away: the dependency is said missing, never erased.
    cmd(s, "agenda remove", {b});
    const Agenda left = agenda_of(s);
    CHECK(has(planejamento::blocking(left, *left.find(c)), "dependência ausente") &&
          left.find(c)->prop("BLOCKER") == b);
    const Result impact = cmd(s, "agenda impacto", {a}, {{"data", "2027-04-20"}});
    (void)impact;
}

TEST(age_003_cronograma_em_tres_tamanhos) {
    Space s;
    s.simple();
    task(s, "Coleta", "10/04/2027", {{"inicio", "2027-03-15"}});
    task(s, "Atrasada", "20/03/2027");
    cmd(s, "agenda nova", {"Qualificação", "30/04/2027"}, {{"marco", ""}});
    cmd(s, "agenda real", {id_of(s, "Coleta")}, {{"inicio", "2027-03-16"}});
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen screen(s.ws, w, h, "tcc/cronograma");
        CHECK(screen.code() == 164 && screen.shows("CRONOGRAMA"));
        CHECK(screen.shows("atrasada") && screen.shows("em curso") && screen.shows("marco"));
        CHECK(screen.shows("━") && screen.shows("─"));  // done and planned, told apart without colour
        screen.press({"z"});
        CHECK(screen.shows("uma coluna por semana") && screen.shows("◆"));
    }
}

TEST(age_004_sessoes_de_trabalho) {
    Space s;
    s.simple();
    task(s, "Escrever", "25/03/2027");
    const std::string id = id_of(s, "Escrever");
    at("2027-03-22T10:00");
    cmd(s, "agenda tempo inicia", {id});
    THROWS(cmd(s, "agenda tempo inicia", {id}));  // two at once: said
    at("2027-03-22T11:00");
    cmd(s, "agenda tempo pausa");
    at("2027-03-22T11:30");
    cmd(s, "agenda tempo retoma");
    cmd(s, "agenda tempo encerra", {}, {{"em", "12:15"}});
    cmd(s, "agenda tempo lanca", {id}, {{"de", "22/03/2027 23:00"}, {"ate", "23/03/2027 01:30"}});
    cmd(s, "agenda tempo lanca", {},
        {{"modulo", "Scriptorium"}, {"de", "23/03/2027 09:00"}, {"ate", "23/03/2027 10:00"}, {"descricao", "Revisão"}});
    at("2027-03-23T15:00");
    Result r = cmd(s, "agenda tempo relatorio", {}, {{"por", "dia"}});
    std::map<std::string, std::string> per_day;
    for (const auto& row : r.rows) per_day[row[0]] = row[1];
    EQUAL(per_day["22/03/2027"], std::string("2:45"));  // 1:00 + 0:45 + 1:00 before midnight
    EQUAL(per_day["23/03/2027"], std::string("2:30"));  // 1:30 after midnight + 1:00 in the Scriptorium
    // A correction keeps what it was; an open session counts only when closed; overlaps are said.
    cmd(s, "agenda tempo corrige", {id, "1"}, {{"ate", "22/03/2027 10:50"}, {"motivo", "Parei antes"}});
    CHECK(has(files::read(root_of(s) + "/Agenda/agenda.org"), "- Sessão corrigida"));
    cmd(s, "agenda tempo inicia", {}, {{"modulo", "Notae"}});
    cmd(s, "agenda tempo lanca", {id}, {{"de", "23/03/2027 09:30"}, {"ate", "23/03/2027 09:45"}});
    r = cmd(s, "agenda tempo relatorio", {}, {{"por", "modulo"}});
    CHECK(has(r.message, "Aberta, fora da soma") && has(r.message, "Sessões sobrepostas"));
    at("2027-03-22T13:42");
}

TEST(age_005_semana_com_serie_marco_e_entrega) {
    Space s;
    s.simple();
    cmd(s, "agenda nova", {"Reunião", "23/03/2027", "14h"}, {{"reuniao", ""}, {"repete", "semanal"}});
    cmd(s, "agenda nova", {"Qualificação", "25/03/2027"}, {{"marco", ""}});
    task(s, "Atrasada", "15/03/2027");
    task(s, "Feita", "24/03/2027");
    cmd(s, "agenda conclui", {id_of(s, "Feita")});
    const Result r = cmd(s, "agenda semana", {}, {{"data", "2027-03-24"}});
    std::map<std::string, std::string> group;
    for (const auto& row : r.rows) group[row[2]] = row[0] + "|" + row[3];
    CHECK(text::starts_with(group["Reunião (série)"], "Reuniões e eventos"));
    CHECK(text::starts_with(group["Qualificação"], "Entregas e marcos"));
    EQUAL(group["Atrasada"], std::string("Atrasadas|atrasada"));
    EQUAL(group["Feita"], std::string("Tarefas|concluída"));
    Screen screen(s.ws, 80, 24, "tcc/semana");
    CHECK(screen.code() == 165 && screen.shows("ATRASADAS") && screen.shows("concluída"));
}

TEST(age_006_linha_de_base_e_desvios) {
    Space s;
    s.simple();
    task(s, "Análise", "10/04/2027");
    std::string id = id_of(s, "Análise");
    cmd(s, "agenda adia", {id, "17/04/2027"}, {{"motivo", "Equipamento atrasou"}});
    id = id_of(s, "Análise");
    cmd(s, "agenda adia", {id, "24/04/2027"});
    const Entry e = *titled(agenda_of(s), "Análise");
    CHECK(e.prop("BASE_DATA") == "2027-04-10" && e.replans == 2);
    at("2027-04-28T10:00");
    cmd(s, "agenda conclui", {e.id});
    const Result r = cmd(s, "agenda desvios");
    CHECK(r.rows.size() == 1 && r.rows[0][1] == "10/04/2027" && r.rows[0][2] == "24/04/2027" &&
          r.rows[0][3] == "28/04/2027");
    EQUAL(r.rows[0][4], std::string("+18 dias"));
    CHECK(has(files::read(root_of(s) + "/Agenda/agenda.org"), "Equipamento atrasou"));
    at("2027-03-22T13:42");
}

TEST(age_007_icalendar_ida_e_volta) {
    Space s;
    s.simple();
    cmd(s, "agenda nova", {"Banca", "01/07/2027", "15h"}, {{"reuniao", ""}});
    task(s, "Enviar texto", "15/04/2027");
    cmd(s, "agenda nova", {"Grupo", "05/04/2027", "13h"},
        {{"reuniao", ""}, {"repete", "semanal"}, {"ate", "2027-05-31"}});
    cmd(s, "agenda excecao", {id_of(s, "Grupo"), "12/04/2027"});
    const std::string file = s.path + "/agenda.ics";
    THROWS(cmd(s, "agenda exporta ics", {file}, {{"confirmar", ""}, {"de", "nunca"}}));
    cmd(s, "agenda exporta ics", {file}, {{"confirmar", ""}});
    const std::string ics = files::read(file);
    CHECK(has(ics, "DTSTART:20270701T150000") && has(ics, "DUE;VALUE=DATE:20270415") &&
          has(ics, "RRULE:FREQ=WEEKLY;UNTIL=") && has(ics, "EXDATE:20270412T130000"));
    // Into another project, twice: nothing is doubled.
    Draft d;
    d.title = "Outro";
    d.id = "outro";
    d.nature = "tcc";
    fundacao::create(s.ws, d);
    Context other{s.ws, "outro", false};
    const auto run = [&](Options o) {
        for (auto& x : commands())
            if (x.name == "agenda importa ics") return x.run(other, Arguments{{file}, o});
        throw Error("ausente");
    };
    run({{"confirmar", ""}});
    run({{"confirmar", ""}});
    Agenda there(s.ws.project_path("outro"));
    there.load();
    int banca = 0;
    for (const Entry& e : there.entries()) banca += e.title == "Banca";
    EQUAL(banca, 1);
    const Entry* grupo = titled(there, "Grupo");
    CHECK(grupo && grupo->repeat == "+1w" && grupo->prop("EXCECOES") == "2027-04-12" &&
          grupo->prop("REPETE_ATE") == "2027-05-31");
    CHECK(titled(there, "Banca")->time == std::optional<int>(15 * 60));
    // A foreign file: a zone of the system, what is not supported said in the preview.
    files::write_atomic(
        s.path + "/fora.ics",
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:x1@fora\r\nSUMMARY:Em UTC\r\nDTSTART:20270701T150000Z\r\n"
        "LOCATION:Sala 3\r\nBEGIN:VALARM\r\nACTION:DISPLAY\r\nEND:VALARM\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
    for (auto& x : commands())
        if (x.name == "agenda importa ics") {
            const Result r = x.run(other, Arguments{{s.path + "/fora.ics"}, {}});
            CHECK(r.rows.size() == 1 && r.rows[0][0] == "nova" && has(r.rows[0][3], "LOCATION") &&
                  has(r.rows[0][3], "VALARM"));
            CHECK(r.rows[0][1] == "01/07/2027 12:00");  // 15:00 UTC is 12:00 at UTC-3, the zone of the tests
        }
    // The rule of a zone with daylight time, and a zone file when the system has it.
    EQUAL(fuso::posix_offset("CET-1CEST,M3.5.0,M10.5.0/3", 1814515200).value_or(0), 7200L);  // 2027-07-01
    EQUAL(fuso::posix_offset("CET-1CEST,M3.5.0,M10.5.0/3", 1800000000).value_or(0), 3600L);  // 2027-01-15
    EQUAL(fuso::posix_offset("CET-1CEST,M3.5.0,M10.5.0/3", 1806195599).value_or(0), 3600L);  // 2027-03-28 00:59:59Z
    EQUAL(fuso::posix_offset("CET-1CEST,M3.5.0,M10.5.0/3", 1806195600).value_or(0), 7200L);  // 01:00Z, the change
    EQUAL(fuso::posix_offset("<-03>3", 1814515200).value_or(0), -10800L);
    if (files::exists("/usr/share/zoneinfo/Europe/Berlin"))
        EQUAL(fuso::offset("Europe/Berlin", 1814515200).value_or(0), 7200L);
    CHECK(!fuso::offset("../etc/passwd", 0));
    // What the fuzzer found (fuzz_agenda): a time that is not digits, counts below zero, numbers without end.
    EQUAL(planejamento::ics_read("BEGIN:VCALENDAR\nBEGIN:VEVENT\nDTSTART:20270101TAB:C:D\nEND:VEVENT\nEND:VCALENDAR\n"),
          size_t(0));
    std::string damaged = "TZif2" + std::string(15, '\0') + std::string(24, '\xff') + std::string(64, '\0');
    CHECK(!fuso::tzif_offset(damaged, 0));
    CHECK(!fuso::posix_offset("AAA44444444444444444444", 0) &&
          !fuso::posix_offset("AAA3BBB,M3.99999999999.0,M10.5.0", 0));
}

TEST(age_008_caminho_critico_e_replanejamento) {
    Space s;
    s.simple();
    task(s, "A", "03/05/2027", {{"inicio", "2027-05-01"}});  // 3 days
    task(s, "B", "05/05/2027", {{"duracao", "2"}});
    task(s, "C", "04/05/2027", {{"duracao", "1"}});
    task(s, "D", "06/05/2027", {{"duracao", "1"}});
    task(s, "E", "06/05/2027");  // no duration
    const std::string a = id_of(s, "A"), b = id_of(s, "B"), c = id_of(s, "C"), d = id_of(s, "D"), e = id_of(s, "E");
    cmd(s, "agenda depende", {b, a});
    cmd(s, "agenda depende", {c, a});
    cmd(s, "agenda depende", {d, id_of(s, "B")});
    cmd(s, "agenda depende", {d, id_of(s, "C")});
    cmd(s, "agenda depende", {id_of(s, "E"), id_of(s, "A")});
    const Agenda network = agenda_of(s);  // the path points into it
    const planejamento::Path p = planejamento::critical_path(network, false);
    std::map<std::string, const planejamento::Path::Node*> by;
    for (const auto& n : p.nodes) by[n.entry->title] = &n;
    CHECK(by["A"]->critical && by["B"]->critical && by["D"]->critical && !by["C"]->critical);
    EQUAL(by["C"]->slack, 1);
    EQUAL(by["D"]->ef.iso(), std::string("2027-05-06"));
    CHECK(p.routes.size() == 1 && !p.incomplete.empty() && has(p.incomplete[0], "sem duração"));
    // C as long as B: two critical routes.
    cmd(s, "agenda planeja", {id_of(s, "C")}, {{"duracao", "2"}});
    CHECK(planejamento::critical_path(agenda_of(s), false).routes.size() == 2);
    // B grows: D would end later. The preview writes nothing; the confirmation writes all, with a reason.
    cmd(s, "agenda planeja", {id_of(s, "B")}, {{"duracao", "4"}});
    const std::string before = files::read(root_of(s) + "/Agenda/agenda.org");
    const Result preview = cmd(s, "agenda replaneja");
    CHECK(!preview.rows.empty() && files::read(root_of(s) + "/Agenda/agenda.org") == before);
    THROWS(cmd(s, "agenda replaneja", {}, {{"confirmar", ""}}));  // the reason is required
    cmd(s, "agenda replaneja", {}, {{"confirmar", ""}, {"motivo", "B mais longa"}});
    const Agenda after = agenda_of(s);
    const Entry* dd = titled(after, "D");
    CHECK(dd->date > Date::from(2027, 5, 6) && dd->prop("BASE_DATA") == "2027-05-06" && dd->replans == 1);
    // A cycle leaves no path.
    files::write_atomic(root_of(s) + "/Agenda/agenda.org",
                        replaced(files::read(root_of(s) + "/Agenda/agenda.org"), ":ID: " + a + "\n",
                                 ":ID: " + a + "\n:BLOCKER: " + titled(after, "D")->id + "\n"));
    CHECK(!planejamento::critical_path(agenda_of(s), false).cycle.empty());
    THROWS(cmd(s, "agenda caminho"));
    (void)b, (void)c, (void)d, (void)e;
}

int main(int argc, char** argv) { return check::run(argc, argv); }
