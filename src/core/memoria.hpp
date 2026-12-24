// Memoria: consolidation of knowledge by spaced review.
//
// Cards are Org text the person can read and edit without the Studium:
//   - headings of the files in Memoria/ tagged :cartao:, :questao: or :exercicio:
//     (the heading is the question, the body is the answer, or the subheading "Resposta");
//   - lines "#+MEMORIA: pergunta" written inside Notae/, Investigatio/ and Scriptorium/, answered by the
//     paragraph that follows or after " :: " on the same line.
// The identifier of a card is written with it: ":ID:" in the drawer of a heading, "{#id}" at the end of a
// "#+MEMORIA:" line. Editing the question or moving the card keeps it, and the reviews with it. A card written
// without one (by hand, or in a file of the 0.15 and before) has one made from its question, until
// "memoria ids" writes it in place (ORD-004).
// The memory state of each card is the only thing kept in JSON: <projeto>/.studium/memoria_estado.json.
// Scheduling follows FSRS-6 with a desired retention of 90 %: the published default parameters, until
// "memoria ajusta" fits them to the reviews of the person (core/fsrs.hpp).
#pragma once
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "base/date.hpp"
#include "core/fsrs.hpp"

namespace studium::memoria {

// A card asks a question and shows its answer. A cloze card ("lacunas", MEM-004) is a text with gaps written
// {{c1::resposta}} or {{c1::resposta::dica}}: each number is a card of its own, with its own reviews, hidden in all
// the places it appears; the other gaps show their answers. "\{{" is written as "{{" and is no gap.
enum class Kind { Card, Question, Exercise, Definition, Formula, Cloze };
std::string_view kind_label(Kind kind);              // cartão, questão, exercício, definição, fórmula, lacunas
std::string_view kind_tag(Kind kind);                // cartao, questao, exercicio, definicao, formula, lacunas
std::optional<Kind> parse_kind(std::string_view s);  // also "flashcard" and "cloze", with or without accents

// The gaps of a cloze text, in order. Throws Error with the reason when the marks are not closed or not numbered.
struct Gap {
    int number = 0;
    std::string answer, hint;
};
std::vector<Gap> gaps(std::string_view text);
std::string cloze_question(std::string_view text, int number);  // the gap hidden: "[…]", or "[dica]"
std::string cloze_answer(std::string_view text, int number);    // the gap shown between brackets

struct Card {
    std::string id;  // written in the file (4 to 16 of a-z, 0-9, "-"), or made from the question (8 hexadecimal)
    Kind kind = Kind::Card;
    std::string question;
    std::string answer;
    std::string path;               // file that holds it, relative to the project
    int line = 0;                   // its heading or "#+MEMORIA:" line, zero based
    std::string origin;             // what it was learned from: "Notae/x.org", "Investigatio/experimentos/exp01.org"
    std::string reference;          // citation key, without "@"
    std::vector<std::string> tags;  // the subjects: the heading's tags but the kind, and the file's #+FILETAGS
    bool inline_card = false;
    // A gap of a cloze text: `base` is the identifier written in the text, `id` is base + "-c" + the number, and
    // `text` the text with its marks, as written.
    std::string base, text;
    int gap = 0;
    // No identifier written in the file that can be used: the one in `id` was made from the question, and editing
    // the question changes it. `refused` says why a written one was not used: "repetido" or "inválido".
    bool derived = false;
    std::string refused;
};

// One grade given to a card, with what scheduled it (MEM-002): the parameters, the retention and the state that
// resulted. Reviews written before the 0.18.0 have only the first three.
struct Review {
    Date date;
    int grade = 0;                         // 1 não lembrado, 2 difícil, 3 bom, 4 fácil
    int interval = 0;                      // days until the next review, as scheduled then
    std::string parameters;                // "publicados", or "ajuste de 2027-03-20"
    double retention = 0;                  // the desired retention then
    double stability = 0, difficulty = 0;  // after the grade
    std::optional<double> recall;          // the predicted chance of recall on that day, from the second review on
};

// Memory state, as FSRS models it.
struct State {
    double stability = 0;   // days until the probability of recall falls to 90 %
    double difficulty = 0;  // 1 (easy) to 10 (hard)
    std::optional<Date> due;
    std::optional<Date> last;
    int reviews = 0;
    int lapses = 0;  // grades "não lembrado" after the first review
    std::vector<Review> history;
    // Out of the sessions until resumed, with its history and its date of review kept (MEM-003).
    std::optional<Date> suspended;
    std::string suspend_reason;
    // The card was rewritten as another one by the person's decision (memoria recomeca): its reviews stay here,
    // under this identifier, and the new one starts afresh (MEM-002).
    std::string replaced_by;
    std::optional<Date> removed;  // the card was removed: its reviews stay
    bool fresh() const { return reviews == 0; }
};

struct Deck {
    std::vector<Card> cards;
    std::map<std::string, State> states;              // by card id; cards without state are new
    std::vector<std::string> problems;                // what could not be read: file, line and reason
    const Card* find(std::string_view id) const;      // accepts a unique prefix
    const State& state(const std::string& id) const;  // an empty state for new cards
};

inline constexpr std::string_view kStateFile = ".studium/memoria_estado.json";
inline constexpr std::string_view kCardsFile = "Memoria/cartoes.org";
inline constexpr int kNewPerDay = 20;      // new cards a day enter the queue
inline constexpr double kRetention = 0.9;  // desired probability of recall
inline constexpr int kConsolidated = 21;   // days of stability from which a card counts as consolidated

Deck load(const std::string& project_root);

// --- Scheduling (FSRS-6, core/fsrs.hpp) ---
// The parameters of the person, fitted to the reviews of every project by "memoria ajusta" and kept in
// <workspace>/.studium/memoria_parametros.json. Without that file, or when it cannot be read, the defaults.
struct Parameters {
    fsrs::Weights w = fsrs::defaults();
    double retention = kRetention;  // the configuration of the workspace: 0.85, 0.90 or 0.95
    bool fitted = false;
    std::string mode;  // "iniciais" or "completo"
    std::string date;  // of the fitting
    int reviews = 0, cards = 0;
    double loss_before = 0, loss_after = 0, rmse_before = 0, rmse_after = 0;
    // The validation of the fit (MEM-007): the scores above are on the validation reviews.
    double brier_before = 0, brier_after = 0;
    int train = 0, validation = 0;
    std::string cutoff, baseline;
    std::string id() const { return fitted ? "ajuste de " + date : "publicados"; }  // written with each review
};
inline constexpr std::string_view kParametersFile = ".studium/memoria_parametros.json";
Parameters parameters(const std::string& workspace_root);
Parameters parameters_of(const std::string& project_root);  // of the workspace that holds the project
void save_parameters(const std::string& workspace_root, const Parameters& p);

std::string_view grade_label(int grade);  // não lembrado, difícil, bom, fácil
double retrievability(const State& state, Date today, const Parameters& p = {});
State schedule(const State& state, int grade, Date today, const Parameters& p = {});  // the state after the grade
bool difficult(const State& state);     // two lapses or more, or difficulty 7 or more
bool consolidated(const State& state);  // stability of kConsolidated days or more
// Forgotten again and again: as many lapses as the configuration "lapsos" (4 when not chosen). The formulation is
// what to look at; nothing changes the grades by itself (MEM-003).
inline constexpr int kForgotten = 4;
int forgotten_threshold(const std::string& workspace_root);
bool forgotten(const State& state, int threshold = kForgotten);

// Every card: reviewed ones by the date of the next review, then the new ones in the order of the files.
std::vector<const Card*> by_due(const Deck& deck);

// Today's session: reviews due (the oldest first), then new cards up to the daily limit.
std::vector<std::string> queue(const Deck& deck, Date today, int new_per_day = kNewPerDay);

// "novo", "hoje", "atrasado 3 dias", "em 5 dias".
std::string situation(const State& state, Date today);

struct Summary {
    int cards = 0;
    int due = 0;  // reviews for today, including the late ones
    int late = 0;
    int suspended = 0;    // out of every count above and below
    int fresh_today = 0;  // new cards that enter today's queue
    int difficult = 0;
    int consolidated = 0;
    std::optional<Date> next;  // next day with reviews, when nothing is due today
    int next_count = 0;
    int today() const { return due + fresh_today; }
};
Summary summarize(const Deck& deck, Date today);

// --- Changes. Each one rewrites only what it must. ---
std::string add(const std::string& project_root, Kind kind, const std::string& question, const std::string& answer,
                const std::string& origin, const std::string& reference);  // returns the id
struct Draft {
    Kind kind = Kind::Card;
    std::string question, answer, origin, reference;  // a cloze card: the text with its gaps in `question`
    std::vector<std::string> tags;                    // Org tags: letters, digits, _, @, # and %
    std::string id;  // the identifier to write, when it is valid and free (an import keeps the one it had)
};
// One write, at the end of `file` (Memoria/cartoes.org when empty).
std::vector<std::string> add_many(const std::string& project_root, const std::vector<Draft>& drafts,
                                  const std::string& file = {});
// An Org tag from any text: what Org does not accept in a tag becomes "_"; empty when nothing is left.
std::string org_tag(std::string_view text);

// The commands of the other files of the module: statistics and plan (memoria_estatistica.cpp), the exchange
// with Anki (memoria_anki.cpp).
std::vector<Command> statistics_commands();
std::vector<Command> anki_commands();

// --- Cards from a fichamento of the Bibliotheca ---
// The reference a file is about: its folder (Bibliotheca/Referencias/<chave>/, Notae/Referencias/<chave>/), a
// line "#+STUDIUM_REFERENCIA: chave", or the first key it cites that the bibliography of the project has.
std::string reference_of(const std::string& path, std::string_view content, const std::set<std::string>& known);
// The cards a fichamento suggests: one question for each section with text ("Metodologia" becomes
// "Qual é o método de Lamport (1978)?") and one card for each definition "- termo :: definição".
// `who` names the reference in the questions; the title of the file when it is empty.
std::vector<Draft> drafts(const std::string& path, std::string_view content, const std::string& reference,
                          const std::string& who);
void grade(const std::string& project_root, const Card& card, int grade, Date today);  // the person's parameters
void remove(const std::string& project_root, const Card& card);  // cards written inline are kept: edit the note
// MEM-003: a suspended card keeps its state and leaves the sessions; resuming says what time did meanwhile.
void suspend(const std::string& project_root, const Card& card, const std::string& reason, Date today);
struct Resumed {
    State state;                                    // as it was kept
    std::optional<double> recall_then, recall_now;  // on the date it was due, and today
};
Resumed resume(const std::string& project_root, const Card& card, Date today);
// MEM-002: the card becomes another one by the person's decision: a new identifier is written in its place, and the
// reviews stay with the old one, marked as replaced. Returns the new identifier.
std::string restart(const std::string& project_root, const Card& card);

// --- Identifiers written in place (ORD-004) ---
// For each card without an identifier written: the one it has now, so that its reviews stay with it. Never a
// guess: a question repeated in cards without one, when any of them has reviews, cannot say whose the reviews
// are; those, and the identifiers written but repeated or invalid, are listed with the reason and left to the
// person, who writes the identifier by hand in the card it belongs to.
struct IdPlan {
    struct Item {
        std::string id, path, question;  // question: the whole of it, to recognize the card when writing
        int line = 0;                    // zero based
        bool inline_card = false;
        int reviews = 0;      // grades kept under `id`
        std::string problem;  // empty: written by write_ids; otherwise why it is left to the person
    };
    std::vector<Item> items;
    int orphans = 0;  // states of no card: removed cards, or questions edited before having an identifier
    int writable() const;
};
IdPlan id_plan(const Deck& deck);
// Writes the identifiers of the plan that have no problem, all files or none (a transaction). Each card is
// recognized again in the file as it is now, by its line and its question; one that changed stops everything,
// and nothing is written. Returns the files changed, relative to the project.
std::vector<std::string> write_ids(const std::string& project_root, const IdPlan& plan);

std::vector<Command> commands();

}  // namespace studium::memoria
