// The statistics of the reviews and the plan for a date (MEM-006). What was observed comes from the history of each
// card; what is predicted, from FSRS-6 with the parameters in use, and is said to be a prediction.
// docs/requisitos/ERUDITIO.md has every definition, denominators included.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/memoria.hpp"

namespace studium::memoria {

namespace {

std::string percent(int part, int whole) {
    if (!whole) return "sem dados";
    char b[32];
    std::snprintf(b, sizeof b, "%.1f %%", 100.0 * part / whole);
    std::string s = b;
    std::replace(s.begin(), s.end(), '.', ',');
    return s + " (" + std::to_string(part) + " de " + std::to_string(whole) + ")";
}

std::string decimal1(double x) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", x);
    std::string s = b;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

Date parse_day(const Arguments& a, std::string_view key, Date fallback) {
    if (!a.has(key)) return fallback;
    const std::optional<Date> d = Date::parse(a.get(key), Moment::now().date);
    if (!d) throw UsageError("Data não reconhecida: " + a.get(key) + ". Exemplos: 2027-03-01, 01/03/2027.");
    return *d;
}

// One review of the history, in the period, with what came before it.
struct Seen {
    const Card* card;
    Review review;
    bool counted;  // a day or more after the previous review of the card: the model predicted it
};

struct Figures {
    int reviews = 0, counted = 0, recalled = 0, lapses = 0;
    std::set<int> days;
    std::map<int, int> per_day;
};

Figures figures(const std::vector<Seen>& seen) {
    Figures f;
    for (const Seen& s : seen) {
        ++f.reviews;
        f.days.insert(s.review.date.days);
        ++f.per_day[s.review.date.days];
        if (!s.counted) continue;
        ++f.counted;
        f.recalled += s.review.grade > 1;
        f.lapses += s.review.grade == 1;
    }
    return f;
}

// The cards of the deck that are in the scope, with their reviews between two dates.
std::vector<Seen> reviews_between(const Deck& deck, Date from, Date to, const std::string& subject) {
    std::vector<Seen> out;
    for (const Card& c : deck.cards) {
        if (!subject.empty() && std::none_of(c.tags.begin(), c.tags.end(), [&](const std::string& t) {
                return text::plain(t) == text::plain(subject);
            }))
            continue;
        const State& s = deck.state(c.id);
        for (size_t i = 0; i < s.history.size(); ++i) {
            const Review& r = s.history[i];
            if (r.date < from || r.date > to) continue;
            const bool counted = i > 0 && r.date > s.history[i - 1].date;
            out.push_back({&c, r, counted});
        }
    }
    return out;
}

Result statistics_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Deck deck = load(root);
    const Date today = Moment::now().date;
    const Date to = parse_day(a, "ate", today), from = parse_day(a, "de", to - 29);
    if (from > to) throw UsageError("--de vem antes de --ate.");
    const std::string subject = a.get("assunto");
    const Parameters p = parameters_of(root);
    const int threshold = forgotten_threshold(c.workspace.root());

    const std::vector<Seen> seen = reviews_between(deck, from, to, subject);
    const Figures f = figures(seen);
    int cards = 0, fresh = 0, suspended = 0, due = 0, late = 0, forgotten_cards = 0, week = 0, month = 0;
    double recall_sum = 0;
    int recall_n = 0;
    for (const Card& card : deck.cards) {
        if (!subject.empty() && std::none_of(card.tags.begin(), card.tags.end(), [&](const std::string& t) {
                return text::plain(t) == text::plain(subject);
            }))
            continue;
        ++cards;
        const State& s = deck.state(card.id);
        if (s.suspended) {
            ++suspended;
            continue;
        }
        if (s.fresh()) {
            ++fresh;
            continue;
        }
        forgotten_cards += forgotten(s, threshold);
        if (s.due) {
            if (*s.due <= today) ++due;
            if (*s.due < today) ++late;
            if (*s.due > today && *s.due <= today + 7) ++week;
            if (*s.due > today && *s.due <= today + 30) ++month;
        }
        recall_sum += retrievability(s, today, p);
        ++recall_n;
    }
    Result r;
    r.heads = {"Medida", "Valor", "Tipo"};
    const auto row = [&](std::string what, std::string value, std::string kind) {
        r.rows.push_back({std::move(what), std::move(value), std::move(kind)});
    };
    const std::string period = from.br() + " a " + to.br();
    row("Período", period, "");
    if (!subject.empty()) row("Assunto", subject, "");
    row("Cartões", std::to_string(cards), "situação");
    row("Novos, nunca revisados", std::to_string(fresh), "situação");
    row("Suspensos", std::to_string(suspended), "situação");
    row("Para hoje", std::to_string(due), "situação");
    row("Atrasados", std::to_string(late), "situação");
    row("Esquecidos " + std::to_string(threshold) + " vezes ou mais", std::to_string(forgotten_cards), "situação");
    row("Revisões no período", std::to_string(f.reviews), "observado");
    row("Retenção observada", percent(f.recalled, f.counted), "observado");
    row("Lapsos no período", f.counted ? std::to_string(f.lapses) : "sem dados", "observado");
    row("Dias com revisão",
        f.reviews ? std::to_string(f.days.size()) + " de " + std::to_string(to - from + 1) : "sem dados", "observado");
    if (f.reviews) {
        int most = 0;
        for (const auto& [day, n] : f.per_day) most = std::max(most, n);
        row("Revisões por dia com revisão",
            decimal1(double(f.reviews) / double(f.days.size())) + " em média, " + std::to_string(most) + " no máximo",
            "observado");
    } else {
        row("Revisões por dia com revisão", "sem dados", "observado");
    }
    row("Revisões marcadas, próximos 7 dias", std::to_string(week), "previsão");
    row("Revisões marcadas, próximos 30 dias", std::to_string(month), "previsão");
    row("Chance média de lembrar hoje", recall_n ? decimal1(100 * recall_sum / recall_n) + " %" : "sem dados",
        "previsão");

    // By subject: the tags of the cards; a card without one counts under "sem assunto".
    if (subject.empty()) {
        std::map<std::string, std::vector<const Card*>> by_subject;
        for (const Card& card : deck.cards) {
            if (card.tags.empty()) by_subject["sem assunto"].push_back(&card);
            for (const std::string& t : card.tags) by_subject[t].push_back(&card);
        }
        if (by_subject.size() > 1 || (by_subject.size() == 1 && by_subject.begin()->first != "sem assunto"))
            for (const auto& [name, list] : by_subject) {
                int recalled = 0, counted = 0;
                for (const Seen& s : seen)
                    if (s.counted && std::find(list.begin(), list.end(), s.card) != list.end()) {
                        ++counted;
                        recalled += s.review.grade > 1;
                    }
                row("Assunto " + name,
                    text::count(static_cast<long>(list.size()), "cartão", "cartões") + "; retenção observada " +
                        percent(recalled, counted),
                    "observado");
            }
    }
    r.json = Json::object();
    r.json.set("formato", "studium-memoria-estatistica").set("versao_formato", 1);
    r.json.set("de", from.iso()).set("ate", to.iso()).set("cartoes", cards).set("novos", fresh);
    r.json.set("suspensos", suspended).set("para_hoje", due).set("atrasados", late);
    r.json.set("revisoes", f.reviews).set("revisoes_que_contam", f.counted).set("lembradas", f.recalled);
    r.json.set("lapsos", f.lapses).set("dias_com_revisao", static_cast<long long>(f.days.size()));
    r.message = f.counted ? "Retenção observada: lembradas entre as revisões feitas um dia ou mais depois da anterior, "
                            "no período. Previsão: pelo agendamento e pelo FSRS-6 com os parâmetros em uso."
                          : "Sem revisões que contem no período: a retenção observada fica sem dados.";
    return r;
}

// What a date of evaluation asks: the reviews already marked before it, the cards that would arrive there below the
// desired retention if nothing were done, and the new cards to see (MEM-006). A prediction, said as such; nothing
// is written.
Result plan_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    if (!a.has("data")) throw UsageError("Diga a data da avaliação: memoria plano --data 2027-06-30.");
    const Date today = Moment::now().date;
    const Date exam = parse_day(a, "data", today);
    if (exam <= today) throw Error("A data da avaliação já passou ou é hoje: " + exam.br() + ".");
    const Deck deck = load(root);
    const Parameters p = parameters_of(root);
    const std::string subject = a.get("assunto");
    int reviewed = 0, fresh = 0, before = 0, weak = 0;
    std::map<int, int> per_week;  // weeks from today: reviews marked
    for (const Card& card : deck.cards) {
        if (!subject.empty() && std::none_of(card.tags.begin(), card.tags.end(), [&](const std::string& t) {
                return text::plain(t) == text::plain(subject);
            }))
            continue;
        const State& s = deck.state(card.id);
        if (s.suspended) continue;
        if (s.fresh()) {
            ++fresh;
            continue;
        }
        ++reviewed;
        if (s.due && *s.due <= exam) {
            ++before;
            ++per_week[std::max(0, *s.due - today) / 7];
        }
        if (retrievability(s, exam, p) < p.retention) ++weak;
    }
    Result r;
    r.heads = {"Medida", "Valor", "Tipo"};
    const auto row = [&](std::string what, std::string value, std::string kind) {
        r.rows.push_back({std::move(what), std::move(value), std::move(kind)});
    };
    const int days = exam - today;
    row("Avaliação", exam.br() + ", em " + text::count(days, "dia", "dias"), "");
    if (!reviewed && !fresh) {
        r.message = "Sem cartões: nada a planejar.";
        return r;
    }
    row("Cartões já revisados", std::to_string(reviewed), "situação");
    row("Revisões marcadas até a data", std::to_string(before), "previsão");
    for (const auto& [w, n] : per_week)
        row("Semana " + std::to_string(w + 1), text::count(n, "revisão", "revisões") + " marcadas", "previsão");
    row("Abaixo de " + std::to_string(static_cast<int>(std::lround(p.retention * 100))) + " % na data, sem revisar",
        reviewed ? std::to_string(weak) + " de " + std::to_string(reviewed) : "sem dados", "previsão");
    row("Novos por ver", std::to_string(fresh), "situação");
    if (fresh) row("Novos por dia para vê-los antes da data", std::to_string((fresh + days - 1) / days), "cálculo");
    r.message = "Previsão pelo FSRS-6, com os parâmetros " + p.id() +
                ": cada revisão feita muda o que vem depois. Nada foi gravado.";
    return r;
}

}  // namespace

std::vector<Command> statistics_commands() {
    return {
        {"memoria estatistica",
         "memoria estatisticas",
         "",
         "Revisões feitas, retenção observada, lapsos, intensidade e previsão",
         {{"de", "", "<data>", "início do período; 30 dias antes de --ate se omitido"},
          {"ate", "", "<data>", "fim do período; hoje se omitido"},
          {"assunto", "", "<etiqueta>", "só os cartões com esta etiqueta"},
          {"json", "", "", "saída em JSON"}},
         Scope::Everywhere,
         statistics_command},
        {"memoria plano",
         "",
         "",
         "O que uma data de avaliação pede: revisões marcadas, cartões fracos e novos",
         {{"data", "", "<data>", "a data da avaliação"},
          {"assunto", "", "<etiqueta>", "só os cartões com esta etiqueta"}},
         Scope::Everywhere,
         plan_command},
    };
}

}  // namespace studium::memoria
