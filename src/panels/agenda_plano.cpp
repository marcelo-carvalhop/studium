// STU164, the schedule of the project (AGE-003): each activity on a line of days or weeks, planned and done, with
// its state in words; and STU165, the week (AGE-005): what is planned, met, due, blocked and late, and the reviews
// of the Memoria. Both read in refresh(); nothing here writes.

#include <algorithm>

#include "base/text.hpp"
#include "core/planejamento.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

class Schedule : public Panel {
public:
    explicit Schedule(App& a) : Panel(a) { refresh(); }

    int code() const override { return 164; }
    std::string title() const override { return "Cronograma"; }

    void refresh() override {
        // The rows point into the entries: the panel keeps its own copy, changed only here.
        agenda_ = app.session().agenda;
        rows_ = planejamento::schedule(agenda_, app.today());
        // What has neither a planned start nor a date shown goes to the end; the rest by start.
        std::stable_sort(rows_.begin(), rows_.end(), [](const planejamento::Row& x, const planejamento::Row& y) {
            return x.plan.start.value_or(x.entry->date) < y.plan.start.value_or(y.entry->date);
        });
        cursor_ = std::clamp(cursor_, 0, std::max(0, static_cast<int>(rows_.size()) - 1));
        if (!from_) from_ = app.today() - app.today().weekday() - (month_ ? 28 : 7);
    }

    void draw(Area a) override {
        const int label = std::min(34, std::max(18, a.w() / 3));
        const int state_w = a.w() >= 100 ? 20 : 11;  // always in words: NO_COLOR
        const int chart = a.w() - label - state_w - 2;
        planejamento_model_.from = *from_;
        planejamento_model_.today = app.today();
        planejamento_model_.days = month_ ? 7 : 1;
        const Date until = *from_ + chart * planejamento_model_.days - 1;
        a.put(0, 0,
              "De " + from_->br() + " a " + until.br() + (month_ ? ", uma coluna por semana" : ", uma coluna por dia"),
              {Ink::Label});
        ui::gantt_ruler(a.sub(label + 1, 1, chart, ui::kGanttRulerHeight), planejamento_model_);
        a.put(0, 2, "Atividade", {Ink::Label});
        a.put(a.w() - state_w, 2, "Situação", {Ink::Label});
        const int top = 3, height = a.h() - top;
        if (rows_.empty()) {
            a.put(0, top, "Nenhuma atividade com data. agenda nova cria uma; agenda planeja dá início e duração.",
                  {Ink::Muted});
            return;
        }
        if (cursor_ < first_) first_ = cursor_;
        if (cursor_ >= first_ + height) first_ = cursor_ - height + 1;
        for (int i = 0; i < height && first_ + i < static_cast<int>(rows_.size()); ++i) {
            const planejamento::Row& r = rows_[static_cast<size_t>(first_ + i)];
            const bool here = first_ + i == cursor_;
            const Ink ink = r.state == "concluída"  ? Ink::Good
                            : r.state == "atrasada" ? Ink::Alert
                            : r.critical            ? Ink::Warn
                            : r.milestone           ? Ink::Strong
                                                    : Ink::Link;
            if (here) a.fill(0, top + i, a.w(), 1, Ink::Selected);
            std::string name = r.entry->title;
            if (text::width(name) > label) name = text::clip(name, static_cast<size_t>(label));
            a.put(0, top + i, name, {here ? Ink::Strong : Ink::Text, here ? Ink::Selected : Ink::Canvas});
            ui::GanttBar bar{
                r.plan.start, r.entry->date,
                r.done.start, r.done.end ? r.done.end : (r.done.start ? std::optional(app.today()) : std::nullopt),
                r.milestone,  ink};
            ui::gantt_bar(a.sub(label + 1, top + i, chart, 1), 0, planejamento_model_, bar);
            a.put(a.w() - state_w, top + i,
                  r.state + (state_w > 11 && r.critical && r.state != "concluída" ? ", crítica" : ""),
                  {ink == Ink::Link ? Ink::Muted : ink});
        }
    }

    bool key(const Key& k) override {
        const int count = static_cast<int>(rows_.size());
        if (k.is(U'j') || k.code == Key::Down)
            cursor_ = std::min(count - 1, cursor_ + 1);
        else if (k.is(U'k') || k.code == Key::Up)
            cursor_ = std::max(0, cursor_ - 1);
        else if (k.is(U'h') || k.code == Key::Left)
            from_ = *from_ - (month_ ? 28 : 7);
        else if (k.is(U'l') || k.code == Key::Right)
            from_ = *from_ + (month_ ? 28 : 7);
        else if (k.is(U'z')) {
            month_ = !month_;
            from_ = app.today() - app.today().weekday() - (month_ ? 28 : 7);
        } else if (k.is(U't'))
            from_ = app.today() - app.today().weekday() - (month_ ? 28 : 7);
        else if (k.code == Key::Enter && count) {
            const Date d = rows_[static_cast<size_t>(cursor_)].entry->date;
            app.attempt([&] { app.open(day(app, d)); });
        } else
            return false;
        return true;
    }

    std::vector<KeyHint> hints() const override {
        return {
            {"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"z", "", month_ ? "Semanas" : "Meses"}, {"t", "", "Hoje"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"j k", "atividade seguinte, anterior"},
                {"h l", "volta, avança no tempo"},
                {"z", "uma coluna por dia (semana) ou por semana (mês)"},
                {"t", "volta para hoje"},
                {"Enter", "abre o dia da atividade"}};
    }
    std::string status() const override {
        return "CRONOGRAMA " +
               (rows_.empty() ? std::string("0/0") : std::to_string(cursor_ + 1) + "/" + std::to_string(rows_.size()));
    }
    std::string help() const override {
        if (rows_.empty()) return "";
        const planejamento::Row& r = rows_[static_cast<size_t>(cursor_)];
        std::string out = r.entry->title + ": " + (r.plan.start ? r.plan.start->br() + " a " : "até ") +
                          r.entry->date.br() + ", " + r.state;
        if (r.base.end && *r.base.end != r.entry->date) out += "; base " + r.base.end->br();
        if (!r.blocked.empty()) out += "; " + r.blocked;
        return out + ".";
    }
    std::string place() const override { return rows_.empty() ? "" : rows_[static_cast<size_t>(cursor_)].entry->id; }
    bool restore(std::string_view id) override {
        for (size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].entry->id == id) {
                cursor_ = static_cast<int>(i);
                return true;
            }
        return false;
    }

private:
    Agenda agenda_{""};
    std::vector<planejamento::Row> rows_;
    ui::GanttModel planejamento_model_;
    std::optional<Date> from_;
    bool month_ = false;
    int cursor_ = 0, first_ = 0;
};

class Week : public Panel {
public:
    explicit Week(App& a) : Panel(a), monday_(a.today() - a.today().weekday()) {
        table_.columns = {{"Quando", 12}, {"Assunto", 0}, {"Situação", 24, false, 1}};
        table_.empty = "Nada nesta semana. l mostra a seguinte; h, a anterior.";
        refresh();
    }

    int code() const override { return 165; }
    std::string title() const override { return "Semana"; }

    void refresh() override {
        items_ = planejamento::week(app.workspace(), app.session().id(), app.session().agenda, monday_);
        // By group, in the order a week is read: what matters first, then what is set, then what remains.
        static const std::vector<std::string> order = {
            "Prioridades", "Atrasadas",           "Bloqueios",    "Entregas e marcos",   "Reuniões e eventos",
            "Tarefas",     "Revisões da Memoria", "Notas do dia", "Concluídas na semana"};
        std::stable_sort(
            items_.begin(), items_.end(), [&](const planejamento::WeekItem& x, const planejamento::WeekItem& y) {
                return std::find(order.begin(), order.end(), x.group) < std::find(order.begin(), order.end(), y.group);
            });
        table_.rows.clear();
        std::string last;
        done_ = planned_ = 0;
        for (const planejamento::WeekItem& i : items_) {
            if (i.group != last) {
                table_.rows.push_back(
                    {{{"", Ink::Text}, {text::upper(i.group), Ink::Label}, {"", Ink::Text}}, "grupo:" + i.group});
                last = i.group;
            }
            const Ink ink = i.done                                    ? Ink::Good
                            : i.late                                  ? Ink::Alert
                            : text::starts_with(i.state, "bloqueada") ? Ink::Warn
                                                                      : Ink::Text;
            table_.rows.push_back(
                {{{i.when, Ink::Muted}, {i.title, Ink::Text, i.done ? kStrike : kPlain}, {i.state, ink}},
                 i.group + "|" + i.id + "|" + i.when});
            if (i.group == "Tarefas" || i.group == "Entregas e marcos" || i.group == "Bloqueios")
                ++planned_, done_ += i.done;
            if (i.group == "Concluídas na semana") ++done_;
        }
        table_.clamp();
    }

    void draw(Area a) override {
        ui::field(a, 0, 0, 12, a.w(), "Semana", monday_.br() + " a " + (monday_ + 6).br());
        ui::field(a, 0, 1, 12, a.w(), "Concluídas",
                  std::to_string(done_) + " de " + std::to_string(planned_) + " atividades previstas");
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(U'h') || k.code == Key::Left) {
            monday_ = monday_ - 7;
            refresh();
            return true;
        }
        if (k.is(U'l') || k.code == Key::Right) {
            monday_ = monday_ + 7;
            refresh();
            return true;
        }
        if (k.is(U't')) {
            monday_ = app.today() - app.today().weekday();
            refresh();
            return true;
        }
        const auto r = table_.handle(k);
        return r.handled;
    }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"h", "", "Anterior"}, {"l", "", "Seguinte"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"h l", "semana anterior, seguinte"},
                {"t", "volta para esta semana"},
                {"agenda semana", "a mesma semana no shell, também em JSON"}};
    }
    std::string status() const override { return "SEMANA " + table_.position(); }
    std::string help() const override { return "Contagens, não notas: previsto e concluído. Riscado é concluído."; }

private:
    Date monday_;
    std::vector<planejamento::WeekItem> items_;
    ui::Table table_;
    int done_ = 0, planned_ = 0;
};

}  // namespace

Made agenda_schedule(App& app) { return std::make_unique<Schedule>(app); }
Made agenda_week(App& app) { return std::make_unique<Week>(app); }

}  // namespace studium::panels
