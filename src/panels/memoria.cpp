// Memoria, consolidação e revisão espaçada: STU150 cartões, STU151 novo cartão, STU154 sessão de revisão,
// STU155 cartão. Os dados vêm de app.session().deck, lido em Session::reload(); nada aqui lê o disco em draw().
#include <algorithm>
#include <cstdio>
#include <set>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/memoria.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"

namespace studium::panels {

namespace {

using memoria::Card;
using memoria::State;

constexpr int kLabel = 16;

std::string first_line(const std::string& s) {
    const std::vector<std::string> lines = text::lines(s);
    return lines.empty() ? std::string() : text::trim(lines.front());
}

std::string decimal(double v) {  // 6,4
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", v);
    std::string s = b;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

// The text of a card as the reader shows it: Org, with formulas and fixed-width lines behind the │ margin.
std::vector<ui::Line> card_lines(const std::string& source, int width) {
    std::string org;
    enum { None, Dollars, Bracket, Environment, Fixed } open = None;
    for (const std::string& line : text::lines(source)) {
        const std::string t = text::trim(line);
        if (open == Fixed && !(text::starts_with(t, ": ") || t == ":")) {
            org += "#+end_example\n";
            open = None;
        }
        if (open == None) {
            if (text::starts_with(t, ": ") || t == ":") {
                org += "#+begin_example\n";
                open = Fixed;
            } else if (text::starts_with(t, "$$") || text::starts_with(t, "\\[") || text::starts_with(t, "\\begin{")) {
                open = t[0] == '$' ? Dollars : t[1] == '[' ? Bracket : Environment;
                org += "#+begin_example\n" + line + "\n";
                const bool closed = open == Dollars   ? t.size() >= 4 && t.ends_with("$$")
                                    : open == Bracket ? t.ends_with("\\]")
                                                      : t.find("\\end{") != std::string::npos;
                if (closed) {
                    org += "#+end_example\n";
                    open = None;
                }
                continue;
            }
        }
        if (open == Fixed) {
            org += (t.size() > 2 ? t.substr(2) : std::string()) + "\n";
            continue;
        }
        org += line + "\n";
        if ((open == Dollars && t.ends_with("$$")) || (open == Bracket && t.ends_with("\\]")) ||
            (open == Environment && text::starts_with(t, "\\end{"))) {
            org += "#+end_example\n";
            open = None;
        }
    }
    if (open != None) org += "#+end_example\n";
    return document_lines(org, ".org", width);
}

std::string where(const Card& c) { return c.path + ", linha " + std::to_string(c.line + 1); }

// What the card was learned from, as a project path or address; empty when it does not say.
std::string origin_of(const Card& c) { return !c.origin.empty() ? c.origin : c.inline_card ? c.path : ""; }

void open_origin(App& app, const Card& c) {
    const std::string target = origin_of(c);
    if (target.empty()) {
        app.say(Tone::Info, "O cartão não indica origem. Acrescente :ORIGEM: com e.");
        return;
    }
    const auto& documents = app.session().documents;
    if (std::any_of(documents.begin(), documents.end(), [&](const Document& d) { return d.path == target; })) {
        app.open(reader(app, target, c.inline_card && target == c.path ? c.line : 0));
        return;
    }
    app.attempt([&] { app.go(target); });
}

// "em 3 dias, 4 cartões": when nothing is due today.
std::string next_review(const memoria::Summary& r, Date today) {
    if (!r.next) return {};
    return relative(*r.next, today) + ", " + text::count(r.next_count, "cartão", "cartões");
}

// ------------------------------------------------------------------ STU150

class Catalogue : public Panel {
public:
    explicit Catalogue(App& a) : Panel(a) {
        // The question is what matters: the other columns leave before it gets narrower than 40 columns.
        table_.columns = {{"Pergunta", 0, false, 0, 40}, {"Tipo", 9, false, 2}, {"Origem", 22, false, 3},
                          {"Próxima", 10, false, 4},     {"Situação", 16},      {"Lapsos", 6, true, 1}};
        table_.operations = {{'s', "abrir"}, {'e', "editar"}, {'p', "suspender ou retomar"}, {'d', "remover", true}};
        table_.explain("Pergunta", "primeira linha da pergunta do cartão");
        table_.explain("Tipo", "cartão, questão ou exercício");
        table_.explain("Origem", "nota ou fichamento de onde o cartão veio");
        table_.explain("Próxima", "data da próxima revisão calculada pelo FSRS");
        table_.explain("Situação", "novo, hoje, atrasado, em N dias ou suspenso");
        table_.explain("Lapsos", "vezes em que a resposta foi esquecida depois de aprendida");
        table_.empty = "Nenhum cartão. Tecle n para criar, ou escreva #+MEMORIA: em uma nota.";
        refresh();
    }

    int code() const override { return 150; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table_.explained(); }
    std::string title() const override { return "Memoria"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F3", "q", "Voltar"},           {"r", "", "Revisar hoje"}, {"F2", "n", "Novo"},
                {"F4", "e", "Editar"}, {"Enter", "", "Revisar cartão"}, {"A", "", "Ajustar FSRS"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"r", "revisa os cartões de hoje: os vencidos e os novos do dia"},
                {"A", "ajusta os parâmetros do FSRS às suas revisões, de todos os projetos"},
                {"Enter", "revisa a partir do cartão da linha atual"},
                {"s", "abre o cartão e o histórico de revisões (STU155)"},
                {"e  F4", "edita o cartão no arquivo em que ele está escrito"},
                {"p", "suspende o cartão, que sai das sessões com o histórico; de novo, o retoma"},
                {"d", "remove o cartão de Memoria/; as revisões ficam no estado; Enter confirma"},
                {"n  F2", "cria um cartão (STU151)"},
                {"#+MEMORIA:", "em Notae, Investigatio ou Scriptorium, cria um cartão sem copiar a nota"},
                {"memoria ids", "escreve nos cartões o identificador que falta: a pergunta muda, as revisões ficam"},
                {"memoria estatistica", "revisões feitas, retenção observada, lapsos e previsão"},
                {"memoria plano --data", "o que uma data de avaliação pede"}};
    }

    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string status() const override { return "CARTÕES " + table_.position(); }

    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (const std::string column = table_.column_help(); !column.empty()) return column;
        const auto& problems = app.session().deck.problems;
        if (!problems.empty()) return "Aviso: " + problems.front();
        if (rows_.empty()) return "";
        const Card& c = rows_[static_cast<size_t>(table_.cursor)];
        const State& st = app.session().deck.state(c.id);
        if (st.suspended)
            return "Suspenso em " + st.suspended->br() + (st.suspend_reason.empty() ? "" : ": " + st.suspend_reason) +
                   "; p retoma.";
        if (memoria::forgotten(st, forgotten_))
            return text::count(st.lapses, "lapso", "lapsos") + ": reveja a formulação; " + where(c);
        const std::string origin = origin_of(c);
        // A card without an identifier written loses its reviews when its question is edited: memoria ids writes it,
        // said first so that a long path is what the width cuts.
        return (c.derived ? "Sem identificador escrito (memoria ids); " : "") + where(c) +
               (origin.empty() || origin == c.path ? "" : "; origem " + origin);
    }

    void refresh() override {
        const Session& s = app.session();
        const Date today = app.today();
        forgotten_ = memoria::forgotten_threshold(app.workspace().root());
        // Today's work first, in the order of the session; then the rest, by the date of the next review.
        rows_.clear();
        const std::vector<std::string> today_queue = memoria::queue(s.deck, today);
        const std::set<std::string> queued(today_queue.begin(), today_queue.end());
        for (const std::string& id : today_queue)
            if (const Card* c = s.deck.find(id)) rows_.push_back(*c);
        for (const Card* c : memoria::by_due(s.deck))
            if (!queued.count(c->id)) rows_.push_back(*c);

        table_.rows.clear();
        for (const Card& c : rows_) {
            const State& st = s.deck.state(c.id);
            const bool late = !st.fresh() && st.due && *st.due < today;
            const bool now = !st.fresh() && (!st.due || *st.due == today);
            const std::string origin = origin_of(c);
            table_.rows.push_back(
                {{{first_line(c.question), Ink::Text},
                  {std::string(memoria::kind_label(c.kind)), Ink::Label},
                  origin.empty() ? ui::Value{std::string(glyphs().dash), Ink::Faint}
                                 : ui::Value{files::stem(origin), Ink::Link},
                  {st.due && !st.fresh() ? st.due->br() : "", Ink::Label},
                  {memoria::situation(st, today), st.suspended ? Ink::Faint
                                                  : late       ? Ink::Warn
                                                  : now        ? Ink::Focus
                                                               : Ink::Label},
                  {st.lapses ? std::to_string(st.lapses) : "", st.lapses >= 2 ? Ink::Text : Ink::Label}}});
            table_.rows.back().key = c.id;
        }
        table_.clamp();
    }

    void draw(Area a) override {
        const memoria::Summary& r = app.session().review;
        const Date today = app.today();
        if (r.today() || !r.next)
            ui::field(a, 0, 0, kLabel, a.w(), "Para hoje",
                      text::tally({{r.due, "revisão", "revisões"}, {r.fresh_today, "cartão novo", "cartões novos"}}) +
                          (r.suspended ? "; " + text::count(r.suspended, "suspenso", "suspensos") + " fora" : ""));
        else
            ui::field(a, 0, 0, kLabel, a.w(), "Próxima revisão", next_review(r, today), Ink::Label);
        ui::field(a, 0, 1, kLabel, a.w(), "Consolidados",
                  r.consolidated ? text::count(r.consolidated, "cartão", "cartões") + ", estabilidade de " +
                                       std::to_string(memoria::kConsolidated) + " dias ou mais"
                                 : "");
        ui::field(a, 0, 2, kLabel, a.w(), "Difíceis",
                  r.difficult ? text::count(r.difficult, "cartão", "cartões") + " com lapsos recorrentes" : "",
                  r.difficult ? Ink::Text : Ink::Label);
        const memoria::Parameters& p = app.session().parameters;
        ui::field(a, 0, 3, kLabel, a.w(), "Parâmetros",
                  p.fitted ? std::string(p.mode == "completo" ? "ajustados" : "estabilidades iniciais ajustadas") +
                                 " em " + Date::parse(p.date, today).value_or(today).br() + " a " +
                                 text::count(p.reviews, "revisão", "revisões")
                           : "padrão do FSRS-6; A os ajusta às suas revisões",
                  p.fitted ? Ink::Text : Ink::Muted);
        ui::section(a, 0, 5, a.w(), "CARTÕES",
                    rows_.empty() ? "" : text::count(static_cast<long>(rows_.size()), "cartão", "cartões"), true);
        table_.draw(a.sub(0, 6, a.w(), a.h() - 6), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(memoria_card_form(app));
            return true;
        }
        if (k.is(U'r')) {
            start({});
            return true;
        }
        if (k.is(U'A')) {
            run_command(app, "memoria ajusta");
            return true;
        }
        const auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (r.activated && !rows_.empty()) start(rows_[static_cast<size_t>(table_.cursor)].id);
        // The rows change after the first removal: the cards are named before anything runs.
        std::vector<std::pair<char, Card>> chosen;
        for (const auto& [row, operation] : r.run) chosen.emplace_back(operation, rows_[static_cast<size_t>(row)]);
        for (const auto& [operation, card] : chosen) {
            if (operation == 's') {
                app.open(memoria_card(app, card.id));
                break;
            }
            if (operation == 'e') {
                app.edit(card.path, card.line);
                break;
            }
            if (operation == 'p')
                run_command(app, app.session().deck.state(card.id).suspended ? "memoria retoma" : "memoria suspende",
                            {card.id});
            if (operation == 'd') run_command(app, "memoria remove", {card.id});
        }
        return r.handled;
    }

private:
    void start(const std::string& first) {
        const memoria::Summary& r = app.session().review;
        if (first.empty() && !r.today()) {
            app.say(Tone::Info, r.next ? "Nada para revisar hoje. Próxima revisão " + next_review(r, app.today()) + "."
                                       : "Nada para revisar. Tecle n para criar um cartão.");
            return;
        }
        app.open(memoria_review(app, first));
    }

    std::vector<Card> rows_;
    ui::Table table_;
    int forgotten_ = memoria::kForgotten;
};

// ------------------------------------------------------------------ STU151

class CardForm : public Panel {
public:
    explicit CardForm(App& a) : Panel(a) {
        form_.label_width = kFormLabel;
        const auto add = [&](std::string key, std::string label, std::string help, int width = 60) {
            ui::FormField f;
            f.key = std::move(key);
            f.label = std::move(label);
            f.help = std::move(help);
            f.width = width;
            form_.fields.push_back(std::move(f));
        };
        add("tipo", "Tipo", "Setas alternam: cartão, questão ou exercício.", 12);
        form_.fields.back().kind = ui::FormField::Choice;
        form_.fields.back().options = {{"cartao", "cartão"}, {"questao", "questão"}, {"exercicio", "exercício"}};
        add("pergunta", "Pergunta ou enunciado", "Obrigatório. A frente do cartão, ou o enunciado da questão.");
        add("resposta", "Resposta ou gabarito", "Uma linha. Uma resposta longa se completa depois no editor, com e.");
        add("modulo", "Módulo de origem", "Setas alternam o módulo de onde vem o conceito. Opcional.", 14);
        form_.fields.back().kind = ui::FormField::Choice;
        form_.fields.back().options = {{"", "nenhum"},
                                       {"Notae", "Notae"},
                                       {"Investigatio", "Investigatio"},
                                       {"Bibliotheca", "Bibliotheca"},
                                       {"Scriptorium", "Scriptorium"}};
        add("documento", "Documento de origem", "Caminho dentro do módulo: can.org, experimentos/exp01.org. Opcional.",
            40);
        form_.fields.back().echo = [this](const ui::Form& f) -> std::pair<std::string, Ink> {
            const std::string path = origin(f);
            if (text::trim(f.value("documento")).empty()) return {};
            return documents_.count(path) ? std::pair<std::string, Ink>{"encontrado", Ink::Good}
                                          : std::pair<std::string, Ink>{"não encontrado: " + path, Ink::Warn};
        };
        add("ref", "Referência", "Chave da Bibliotheca, com ou sem @. Opcional.", 30);
        form_.fields.back().echo = [this](const ui::Form& f) -> std::pair<std::string, Ink> {
            std::string key = text::trim(f.value("ref"));
            if (key.empty()) return {};
            if (key[0] == '@') key.erase(0, 1);
            const auto it = references_.find(key);
            return it != references_.end() ? std::pair<std::string, Ink>{it->second, Ink::Cite}
                                           : std::pair<std::string, Ink>{"não está na Bibliotheca", Ink::Warn};
        };
        refresh();
    }

    int code() const override { return 151; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form_.explained(); }
    std::string title() const override { return "Novo cartão de revisão"; }
    bool typing() const override { return true; }
    std::string status() const override { return "NOVO CARTÃO"; }
    std::string help() const override { return form_.error().empty() ? form_.help() : form_.error(); }
    std::vector<KeyHint> hints() const override { return form_hints("Criar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("criar o cartão em Memoria/cartoes.org",
                          {{"Tipo", "cartão: evocação; questão: resposta conferida; exercício: solução"},
                           {"Origem", "o que a sessão abre com o, para estudar de novo"}});
    }

    void refresh() override {
        documents_.clear();
        for (const Document& d : app.session().documents) documents_.insert(d.path);
        references_.clear();
        for (const Reference& r : app.workspace().references(app.session().id()))
            references_[r.key] = r.title.empty() ? r.key : text::clip(r.title, 40);
    }

    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "CARTÃO", {}, true);
        form_.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }

    bool key(const Key& k) override {
        const auto e = form_.handle(k);
        if (e == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (e == ui::Form::Event::Submit) {
            if (text::trim(form_.value("pergunta")).empty()) {
                form_.fail("pergunta", "Informe a pergunta ou o enunciado.");
                return true;
            }
            std::map<std::string, std::string, std::less<>> options{{"tipo", form_.value("tipo")}};
            if (const std::string answer = text::trim(form_.value("resposta")); !answer.empty())
                options["resposta"] = answer;
            if (const std::string from = origin(form_); !from.empty()) options["origem"] = from;
            if (const std::string ref = text::trim(form_.value("ref")); !ref.empty()) options["ref"] = ref;
            run_command(app, "memoria novo", {text::trim(form_.value("pergunta"))}, std::move(options));
            return true;
        }
        return e != ui::Form::Event::Ignored;
    }

private:
    // "Notae" and "can.org" make "Notae/can.org"; a path that already names its module is kept.
    static std::string origin(const ui::Form& f) {
        const std::string module = f.value("modulo"), document = text::trim(f.value("documento"));
        if (document.empty()) return module;
        if (module.empty() || text::starts_with(document, module + "/")) return document;
        return module + "/" + document;
    }

    ui::Form form_;
    std::set<std::string> documents_;
    std::map<std::string, std::string> references_;
};

// ------------------------------------------------------------------ STU154

class Review : public Panel {
public:
    Review(App& a, const std::string& first) : Panel(a) {
        const memoria::Deck& deck = app.session().deck;
        queue_ = memoria::queue(deck, app.today());
        if (const Card* c = first.empty() ? nullptr : deck.find(first)) {
            queue_.erase(std::remove(queue_.begin(), queue_.end(), c->id), queue_.end());
            queue_.insert(queue_.begin(), c->id);
        }
        refresh();
    }

    int code() const override { return 154; }
    std::string title() const override { return "Sessão de revisão"; }

    std::vector<KeyHint> hints() const override {
        if (finished()) return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}};
        if (!revealed_)
            return {{"F1", "?", "Ajuda"},
                    {"F3", "q", "Encerrar"},
                    {"Espaço", "", "Resposta"},
                    {"o", "", "Origem"},
                    {"F4", "e", "Editar"}};
        // The four grades are on the screen, with what each one does; the footer only points at them.
        return {{"F1", "?", "Ajuda"},
                {"F3", "q", "Encerrar"},
                {"1 a 4", "", "Avaliar"},
                {"o", "", "Origem"},
                {"F4", "e", "Editar"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Espaço", "mostra a resposta e a fonte"},
                {"1", "não lembrado: o cartão volta ao fim desta sessão"},
                {"2  3  4", "difícil, bom, fácil: o intervalo até a próxima revisão cresce"},
                {"o", "abre a nota, o experimento ou o texto de origem"},
                {"e  F4", "edita o cartão no arquivo em que ele está escrito"},
                {"F7  F8", "rolam a pergunta ou a resposta"},
                {"q  F3", "encerra; o que foi avaliado fica registrado em uma versão"}};
    }

    std::string status() const override {
        if (finished()) return "REVISÃO CONCLUÍDA";
        return "REVISÃO " + std::to_string(position_ + 1) + "/" + std::to_string(queue_.size());
    }

    std::string help() const override {
        if (finished()) return graded_ ? "Revisão registrada em " + std::string(memoria::kStateFile) + "." : "";
        if (!card_) return "O cartão saiu do arquivo durante a sessão. Tecle 3 para seguir ou q para encerrar.";
        return revealed_ ? "1 não lembrado, 2 difícil, 3 bom, 4 fácil." : where(*card_);
    }

    void refresh() override {
        const memoria::Deck& deck = app.session().deck;
        card_.reset();
        if (finished()) return;
        if (const Card* c = deck.find(queue_[position_])) card_ = *c;
        state_ = card_ ? deck.state(card_->id) : State{};
        // What each grade would do, computed here and only drawn in draw().
        const Date today = app.today();
        for (int g = 1; g <= 4; ++g)
            forecast_[g - 1] =
                g == 1 ? "de novo nesta sessão"
                       : relative(*memoria::schedule(state_, g, today, app.session().parameters).due, today);
        width_ = 0;  // compose again
    }

    void draw(Area a) override {
        if (finished()) {
            draw_summary(a);
            return;
        }
        const Date today = app.today();
        const int half = a.w() >= 96 ? a.w() / 2 - 2 : a.w();
        const bool two = half != a.w();
        const std::string kind = card_ ? std::string(memoria::kind_label(card_->kind)) : "";
        ui::field(a, 0, 0, kLabel, half, "Cartão",
                  std::to_string(position_ + 1) + " de " + std::to_string(queue_.size()) +
                      (kind.empty() ? "" : ", " + kind));
        const std::string reviews =
            state_.fresh() ? "nenhuma, cartão novo"
                           : std::to_string(state_.reviews) + ", " +
                                 (state_.lapses ? text::count(state_.lapses, "lapso", "lapsos") : "nenhum lapso");
        const std::string origin = card_ ? origin_of(*card_) : "";
        if (two) {
            ui::field(a, a.w() - half, 0, kLabel, half, "Origem", origin, Ink::Link);
            ui::field(a, 0, 1, kLabel, half, "Revisões", reviews, state_.fresh() ? Ink::Label : Ink::Text);
            ui::field(a, a.w() - half, 1, kLabel, half, "Última revisão",
                      state_.last ? state_.last->br() + ", " + relative(*state_.last, today) : "");
        } else {
            ui::field(a, 0, 1, kLabel, half, "Revisões", reviews, state_.fresh() ? Ink::Label : Ink::Text);
        }

        const int width = std::min(a.w(), ui::kReadingWidth);
        if (width != width_) compose(width);
        const int below = 3;
        const int answer_lines = revealed_ ? static_cast<int>(answer_.lines.size()) : 1;
        const auto heights = ui::distribute(a.h() - below, {
                                                               {2, 1 + static_cast<int>(question_.lines.size()), 0},
                                                               {2, 2 + answer_lines, 1},
                                                               {revealed_ ? 5 : 0, revealed_ ? 6 : 0, 0, 2},
                                                           });
        int y = below;
        ui::section(a, 0, y, a.w(), "PERGUNTA", {}, !revealed_);
        question_.draw(a.sub(0, y + 1, width, heights[0] - 1));
        y += heights[0];
        if (heights[1] >= 2) {
            ui::section(a, 0, y + 1, a.w(), "RESPOSTA");  // the keys act on the question, then on the evaluation
            if (revealed_)
                answer_.draw(a.sub(0, y + 2, width, heights[1] - 2));
            else
                a.put(0, y + 2, "Espaço mostra a resposta.", {Ink::Muted});
        }
        y += heights[1];
        if (revealed_ && heights[2] >= 5) draw_grades(a, y + heights[2] - 5);
    }

    bool key(const Key& k) override {
        if (k.is(Key::F3) || k.is(U'q') || k.is(Key::Escape) || k.with_ctrl('g')) {
            close();
            return true;
        }
        if (finished()) return false;
        if ((k.is(U'e') || k.is(Key::F4)) && card_) {
            app.edit(card_->path, card_->line);
            return true;
        }
        if (k.is(U'o') && card_) {
            open_origin(app, *card_);
            return true;
        }
        const int grade = k.code == Key::Char && !k.ctrl && !k.alt && k.ch >= '1' && k.ch <= '4' ? int(k.ch - '0') : 0;
        if (!revealed_) {
            if (k.is(U' ') || k.is(Key::Enter)) {
                revealed_ = true;
                return true;
            }
            if (grade) {
                app.say(Tone::Info, "Espaço mostra a resposta; a avaliação vem depois.");
                return true;
            }
            return question_.handle(k);
        }
        if (grade) {
            evaluate(grade);
            return true;
        }
        return answer_.handle(k);
    }

private:
    bool finished() const { return position_ >= queue_.size(); }

    void compose(int width) {
        width_ = width;
        question_ = {};
        answer_ = {};
        if (!card_) return;
        question_.lines = card_lines(card_->question, width);
        answer_.lines = card_lines(card_->answer.empty() ? "—" : card_->answer, width);
        // The source of the answer: the reference and the document it was learned from.
        ui::Line source;
        if (!card_->reference.empty()) source.push_back({"@" + card_->reference, {Ink::Cite}});
        if (const std::string origin = origin_of(*card_); !origin.empty()) {
            if (!source.empty()) source.push_back({"  " + std::string(glyphs().dot) + "  ", {Ink::Muted}});
            source.push_back({origin, {Ink::Link}});
        }
        if (!source.empty()) {
            source.insert(source.begin(), {"Fonte: ", {Ink::Label}});
            answer_.lines.push_back({});
            answer_.lines.push_back(std::move(source));
        }
    }

    void draw_grades(Area& a, int y) {
        ui::section(a, 0, y, a.w(), "AVALIAÇÃO", {}, true);
        for (int g = 1; g <= 4; ++g) {
            const std::string& when = forecast_[g - 1];
            const int row = y + g;
            a.put(0, row, std::to_string(g), {Ink::Strong, Ink::Canvas, kBold});
            const std::string label(memoria::grade_label(g));
            a.put(3, row, text::upper(label.substr(0, 1)) + label.substr(1), {Ink::Text});
            a.put(19, row, when, {Ink::Label});
            a.hit(0, row, a.w(), 1, [this, g] { evaluate(g); });
        }
    }

    void draw_summary(Area& a) {
        const memoria::Summary& r = app.session().review;
        ui::section(a, 0, 0, a.w(), "SESSÃO CONCLUÍDA", {}, true);
        ui::field(a, 0, 1, kLabel, a.w(), "Revisados",
                  graded_ ? text::count(cards_, "cartão", "cartões") + ", " +
                                text::count(graded_, "avaliação", "avaliações")
                          : "");
        ui::field(a, 0, 2, kLabel, a.w(), "Não lembrados", forgotten_ ? text::count(forgotten_, "vez", "vezes") : "");
        ui::field(a, 0, 3, kLabel, a.w(), "Próxima revisão",
                  r.today() ? text::count(r.today(), "cartão", "cartões") + " ainda hoje"
                            : next_review(r, app.today()));
    }

    void evaluate(int grade) {
        if (!card_) {  // the card left its file: skip it
            ++position_;
            revealed_ = false;
            refresh();
            return;
        }
        const std::string id = card_->id;
        if (!run_command(app, "memoria avalia", {id, std::to_string(grade)}, {{"sessao", ""}})) return;
        if (!reviewed_.count(id)) {
            reviewed_.insert(id);
            ++cards_;
        }
        ++graded_;
        if (grade == 1) {
            ++forgotten_;
            queue_.push_back(id);  // again, at the end of this session
        }
        ++position_;
        revealed_ = false;
        app.session().reload_memoria();
        refresh();
        if (finished()) record();
    }

    void record() {
        if (!graded_ || recorded_) return;
        recorded_ = true;
        app.record("Memoria: revisão de " + text::count(cards_, "cartão", "cartões"),
                   {std::string(memoria::kStateFile)});
    }

    void close() {
        record();
        app.back();
    }

    std::vector<std::string> queue_;
    std::string forecast_[4];
    size_t position_ = 0;
    std::optional<Card> card_;
    State state_;
    bool revealed_ = false;
    int width_ = 0;
    ui::Pager question_, answer_;
    std::set<std::string> reviewed_;
    int cards_ = 0, graded_ = 0, forgotten_ = 0;
    bool recorded_ = false;
};

// ------------------------------------------------------------------ STU155

class Detail : public Panel {
public:
    Detail(App& a, std::string id) : Panel(a), id_(std::move(id)) { refresh(); }

    int code() const override { return 155; }
    std::string title() const override { return "Cartão de revisão"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"r", "", "Revisar"}, {"F4", "e", "Editar"},
                {"o", "", "Origem"},  {"F7", "", "Acima"},   {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"r", "revisa este cartão agora, antes dos de hoje"},
                {"o", "abre a nota, o experimento ou o texto de origem"},
                {"e  F4", "edita o cartão no arquivo em que ele está escrito"},
                {"F7  F8", "rolam o texto"}};
    }
    std::string status() const override { return "CARTÃO " + pager_.position(); }
    std::string help() const override { return card_ ? where(*card_) : "Cartão não encontrado: " + id_ + "."; }

    void refresh() override {
        const memoria::Deck& deck = app.session().deck;
        card_.reset();
        const Card* c = deck.find(id_);
        if (!c && id_.empty()) {  // =155: the card reviewed last
            for (const Card& candidate : deck.cards) {
                const State& s = deck.state(candidate.id);
                if (s.last && (!c || !deck.state(c->id).last || *s.last > *deck.state(c->id).last)) c = &candidate;
            }
            if (!c && !deck.cards.empty()) c = &deck.cards.front();
        }
        if (c) {
            card_ = *c;
            id_ = c->id;
            state_ = deck.state(c->id);
            const Date today = app.today();
            retention_ =
                state_.fresh()
                    ? -1
                    : static_cast<int>(memoria::retrievability(state_, today, app.session().parameters) * 100 + 0.5);
            next_ = state_.fresh() ? "na próxima sessão, como cartão novo"
                                   : state_.due->br() + ", " + memoria::situation(state_, today);
        }
        width_ = 0;
    }

    void draw(Area a) override {
        const int width = std::min(a.w(), ui::kReadingWidth);
        if (width != width_) compose(width);
        pager_.draw(a.sub(0, 0, width, a.h()));
    }

    bool key(const Key& k) override {
        if (!card_) return false;
        if (k.is(Key::F4) || k.is(U'e')) {
            app.edit(card_->path, card_->line);
            return true;
        }
        if (k.is(U'o')) {
            open_origin(app, *card_);
            return true;
        }
        if (k.is(U'r')) {
            app.open(memoria_review(app, card_->id));
            return true;
        }
        return pager_.handle(k);
    }

private:
    void compose(int width) {
        width_ = width;
        pager_.lines.clear();
        if (!card_) {
            pager_.lines.push_back({{"Cartão não encontrado. Consulte a lista em =150.", {Ink::Muted}}});
            return;
        }
        const auto row = [&](std::string_view label, const std::string& value) {
            const auto lines =
                ui::field_lines(label, value.empty() ? std::string(glyphs().dash) : value, width, kLabel);
            pager_.lines.insert(pager_.lines.end(), lines.begin(), lines.end());
        };
        const State& s = state_;
        row("Tipo", std::string(memoria::kind_label(card_->kind)) +
                        (card_->gap ? ", lacuna c" + std::to_string(card_->gap) + " do texto " + card_->base : ""));
        if (s.suspended)
            row("Suspenso", "desde " + s.suspended->br() + (s.suspend_reason.empty() ? "" : ": " + s.suspend_reason));
        if (!card_->tags.empty()) row("Assuntos", text::join(card_->tags, ", "));
        row("Origem", origin_of(*card_));
        row("Referência", card_->reference.empty() ? "" : "@" + card_->reference);
        row("Próxima revisão", next_);
        row("Estabilidade", s.fresh() ? "" : decimal(s.stability) + " dias");
        row("Dificuldade", s.fresh() ? "" : decimal(s.difficulty) + " de 10");
        row("Retenção hoje", retention_ < 0 ? "" : std::to_string(retention_) + " %");
        row("Revisões", s.fresh() ? ""
                                  : std::to_string(s.reviews) + ", " +
                                        (s.lapses ? text::count(s.lapses, "lapso", "lapsos") : "nenhum lapso"));

        pager_.lines.push_back({});
        pager_.lines.push_back(ui::section_line("PERGUNTA", {}, width));
        for (ui::Line& l : card_lines(card_->question, width)) pager_.lines.push_back(std::move(l));
        pager_.lines.push_back({});
        pager_.lines.push_back(ui::section_line("RESPOSTA", {}, width));
        for (ui::Line& l : card_lines(card_->answer.empty() ? "—" : card_->answer, width))
            pager_.lines.push_back(std::move(l));
        pager_.lines.push_back({});
        pager_.lines.push_back(ui::section_line(
            "HISTÓRICO",
            s.history.empty() ? "" : text::count(static_cast<long>(s.history.size()), "avaliação", "avaliações"),
            width));
        if (s.history.empty()) pager_.lines.push_back({{"Nenhuma avaliação.", {Ink::Muted}}});
        for (const memoria::Review& h : s.history) {
            const std::string label(memoria::grade_label(h.grade));
            // What scheduled it, when the review says (MEM-002): the parameters and the retention then.
            std::string by = h.parameters == "publicados" ? "parâmetros publicados" : h.parameters;
            if (text::starts_with(by, "ajuste de "))
                if (const std::optional<Date> d = Date::parse(by.substr(10), app.today())) by = "ajuste de " + d->br();
            const std::string context =
                h.parameters.empty()
                    ? ""
                    : ", " + by + ", " + std::to_string(static_cast<int>(h.retention * 100 + 0.5)) + " %";
            pager_.lines.push_back(
                {{h.date.br() + "  ", {Ink::Text}},
                 {text::pad(label, 14), {h.grade == 1 ? Ink::Warn : Ink::Label}},
                 {(h.interval ? "intervalo de " + text::count(h.interval, "dia", "dias") : "de novo no mesmo dia") +
                      context,
                  {Ink::Label}}});
        }
    }

    std::string id_;
    std::optional<Card> card_;
    State state_;
    int retention_ = -1;  // percent; -1 for a new card
    std::string next_;
    int width_ = 0;
    ui::Pager pager_;
};

}  // namespace

Made memoria_catalogue(App& app) { return std::make_unique<Catalogue>(app); }
Made memoria_card_form(App& app) { return std::make_unique<CardForm>(app); }
Made memoria_review(App& app, std::string first) { return std::make_unique<Review>(app, first); }
Made memoria_card(App& app, std::string id) { return std::make_unique<Detail>(app, std::move(id)); }

}  // namespace studium::panels
