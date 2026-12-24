// STU160: the whole schedule. STU162: one day, with what was planned and what was recorded.
#include <algorithm>

#include "base/files.hpp"
#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

class AgendaPanel : public Panel {
public:
    explicit AgendaPanel(App& a) : Panel(a), day_(a.today()), table_(entry_table()) { refresh(); }

    int code() const override { return 160; }
    std::string title() const override { return "Agenda"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},       {"F2", "n", "Agendar"},
                {"F3", "q", "Voltar"},      {"F4", "e", "Editar"},
                {"Enter", "", "Abrir dia"}, {"F6", "v", "Versões"},
                {"F7", "", "Acima"},        {"F8", "", "Abaixo"},
                {"Tab", "", "Zona"},        {"o", "o", all_ ? "Só abertas" : "Todas"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"n  F2", "agenda na data selecionada"},
                {"c", "conclui ou reabre"},
                {"e  F4", "altera a entrada; no calendário, edita agenda.org"},
                {"a", "adia: +7d, +2s ou uma data"},
                {"N", "cria nota ligada à entrada selecionada"},
                {"V", "abre notas vinculadas à entrada selecionada"},
                {"d", "remove; Enter confirma"},
                {"Espaço", "marca linhas para a próxima operação"},
                {"o", "mostra também as concluídas"},
                {"G", "o cronograma das atividades (STU164)"},
                {"S", "a semana: prioridades, reuniões, entregas, bloqueios, atrasos (STU165)"},
                {"[ ]", "mês anterior, próximo mês"},
                {"t", "volta para hoje"}};
    }

    std::string status() const override {
        return zone_ == 0 ? "CALENDÁRIO " + day_.br_short() : "ENTRADAS " + table_.position();
    }

    std::string help() const override {
        if (zone_ == 0) return day_summary(app.session(), day_, app.today());
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (entries_.empty()) return "";
        const Entry& e = entries_[static_cast<size_t>(table_.cursor)];
        return (e.note.empty() ? "" : e.note + "  ") + e.path + ":" + std::to_string(e.line + 1);
    }

    void refresh() override {
        const Agenda& agenda = app.session().agenda;
        entries_ = all_ ? agenda.entries() : agenda.upcoming(app.today());
        fill_entries(table_, entries_, app.today(), 100);
    }

    void draw(Area a) override {
        const Session& s = app.session();
        const Date today = app.today();
        const bool planned = s.delivery() && *s.delivery() > s.start();
        int y = 0;
        if (planned && a.h() >= 18) {
            auto model = s.ruler(today);
            model.cursor = day_;
            ui::ruler(a.sub(0, y, a.w(), ui::kRulerHeight), model, [this](Date d) {
                day_ = d;
                zone_ = 0;
            });
            y += ui::kRulerHeight + 1;
        }
        const bool wide = a.w() >= 96;
        const int left = ui::kCalendarWidth;
        const int right = left + (wide ? 5 : 3);
        const int stacked = std::clamp((a.h() - y - 1) / 9, 1, 3);
        auto model = calendar_model(app, day_, zone_ == 0);
        model.on_click = [this](Date d) {
            day_ = d;
            zone_ = 0;
        };
        for (int i = 0; i < stacked; ++i) {
            const Date shown = day_.first_of_month().add_months(i);
            const int top = y + i * 9;
            ui::section(a, 0, top, left, ui::calendar_title(shown.year(), shown.month()), "", zone_ == 0 && i == 0);
            model.year = shown.year();
            model.month = shown.month();
            ui::calendar(a.sub(0, top + 1, left, ui::kCalendarHeight), model);
        }
        if (a.h() - (y + stacked * 9) >= 1) draw_legend(a, a.h() - 1);

        const std::string count = !all_ ? agenda_count(s.agenda, today)
                                  : entries_.empty()
                                      ? ""
                                      : text::count(static_cast<long>(entries_.size()), "entrada", "entradas");
        ui::section(a, right, y, a.w() - right, all_ ? "TODAS AS ENTRADAS" : "EM ABERTO", count, zone_ == 1);
        fill_entries(table_, entries_, today, a.w() - right);
        table_.draw(a.sub(right, y + 1, a.w() - right, a.h() - y - 1), zone_ == 1, [this](int row) {
            zone_ = 1;
            table_.cursor = row;
            follow();
        });
    }

    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = 1 - zone_;
            return true;
        }
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(entry(app, {}, day_));
            return true;
        }
        if (k.is(U'o')) {
            all_ = !all_;
            table_.cursor = 0;
            refresh();
            return true;
        }
        if (k.is(U'G')) {
            app.open(agenda_schedule(app));
            return true;
        }
        if (k.is(U'S')) {
            app.open(agenda_week(app));
            return true;
        }
        if (zone_ == 0) {
            if (const auto next = ui::calendar_move(k, day_, app.today())) {
                day_ = *next;
                return true;
            }
            if (k.is(Key::PageDown) || k.is(Key::F8)) {
                day_ = day_.add_months(1);
                return true;
            }
            if (k.is(Key::PageUp) || k.is(Key::F7)) {
                day_ = day_.add_months(-1);
                return true;
            }
            if (k.is(Key::Enter)) {
                app.open(day(app, day_));
                return true;
            }
            if (k.is(Key::F4) || k.is(U'e')) {
                app.edit(std::string(Agenda::kFile));
                return true;
            }
            return false;
        }
        if (k.is(U'N') && !entries_.empty()) {
            app.open(note_form(app, "", "", entries_[table_.cursor].id));
            return true;
        }
        if (k.is(U'V') && !entries_.empty()) {
            Arguments a;
            a.options["agenda"] = entries_[table_.cursor].id;
            app.open(notae_catalogue(app, a));
            return true;
        }
        const Key translated = k.is(Key::F4) ? Key::of(U'e') : k;
        const auto r = table_.handle(translated);
        if (!r.run.empty())
            run_entry_operations(app, entries_, r.run);
        else if (r.activated)
            app.open(day(app, entries_[static_cast<size_t>(table_.cursor)].date));
        else if (r.handled)
            follow();
        return r.handled;
    }

private:
    // The calendar accompanies the selected row.
    void follow() {
        if (!entries_.empty()) day_ = entries_[static_cast<size_t>(table_.cursor)].date;
    }

    static void draw_legend(Area& a, int y) {
        int x = 0;
        for (const auto& [kind, name] : {std::pair{EntryKind::Delivery, "entrega"},
                                         {EntryKind::Milestone, "marco"},
                                         {EntryKind::Task, "tarefa"},
                                         {EntryKind::Note, "nota"}}) {
            x = a.put(x, y, ui::kind_glyph(kind), {ui::kind_ink(kind)});
            x = a.put(x + 1, y, name, {Ink::Muted}) + 2;
        }
        x = a.put(x, y, glyphs().volume[4], {Ink::Record});
        a.put(x + 1, y, "versões", {Ink::Muted});
    }

    int zone_ = 0;
    Date day_;
    bool all_ = false;
    std::vector<Entry> entries_;
    ui::Table table_;
};

class DayPanel : public Panel {
public:
    DayPanel(App& a, Date date) : Panel(a), day_(date), table_(entry_table()), versions_(version_table()) {
        table_.columns[1].hidden = true;  // the date is the title of the panel
        versions_.columns[1] = {"Hora", 5};
        table_.empty = "Nada agendado para este dia. Tecle n para agendar.";
        versions_.empty = "Nenhuma versão registrada neste dia.";
        refresh();
    }

    int code() const override { return 162; }
    std::string title() const override {
        return std::to_string(day_.day()) + " de " + std::string(month_name(day_.month())) + " de " +
               std::to_string(day_.year());
    }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},        {"F2", "n", "Agendar"},     {"F3", "q", "Voltar"}, {"F4", "e", "Editar"},
                {"F7", "[", "Dia anterior"}, {"F8", "]", "Próximo dia"}, {"Tab", "", "Zona"},   {"Enter", "", "Abrir"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {
            {"[ ]  F7 F8", "dia anterior, próximo dia"},         {"n  F2", "agenda neste dia"},
            {"c e a d", "conclui, altera, adia, remove"},        {"Enter", "abre o documento de origem ou a versão"},
            {"Tab", "alterna entre agenda e versões"},           {"N", "cria nota ligada à entrada selecionada"},
            {"V", "abre notas vinculadas à entrada selecionada"}};
    }

    std::string status() const override {
        return zone_ == 0 ? "AGENDA " + table_.position() : "VERSÕES " + versions_.position();
    }

    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (zone_ == 0 && !entries_.empty()) {
            const Entry& e = entries_[static_cast<size_t>(table_.cursor)];
            return (e.note.empty() ? "" : e.note + "  ") + e.path + ":" + std::to_string(e.line + 1);
        }
        return "";
    }

    void refresh() override {
        entries_ = app.session().agenda.on(day_);
        recorded_ = app.session().history.on(day_);
        fill_entries(table_, entries_, app.today(), 100);
        fill_versions(versions_, recorded_, app.today());
        for (size_t i = 0; i < recorded_.size(); ++i) versions_.rows[i].values[1].text = recorded_[i].when.clock();
        if (zone_ == 1 && recorded_.empty()) zone_ = 0;
    }

    void draw(Area a) override {
        const Session& s = app.session();
        const Date today = app.today();
        const int label = 16;
        const int half = a.w() / 2 - 2;
        ui::field(a, 0, 0, label, half, "Dia",
                  std::string(weekday_name(day_.weekday())) + ", semana " + std::to_string(day_.iso_week()));
        ui::field(a, a.w() - half, 0, label, half, "Distância", relative(day_, today),
                  day_ == today ? Ink::Focus : Ink::Text);
        const auto delivery = s.delivery();
        ui::field(a, 0, 1, label, half, "Até a entrega",
                  !delivery           ? ""
                  : day_ > *delivery  ? "depois da entrega"
                  : day_ == *delivery ? "é o dia da entrega"
                                      : text::count(*delivery - day_, "dia", "dias"),
                  delivery && day_ == *delivery ? Ink::Alert : Ink::Text);
        const ui::DayMark mark = s.mark(day_);
        ui::field(a, a.w() - half, 1, label, half, "Registro",
                  mark.versions ? text::count(mark.lines, "linha alterada", "linhas alteradas") : "", Ink::Record);
        const int room = a.h() - 3;
        const int upper = std::clamp(static_cast<int>(entries_.size()) + 3, 4, std::max(4, room - 5));
        ui::section(a, 0, 3, a.w(), "PLANEJADO",
                    entries_.empty() ? "" : text::count(static_cast<long>(entries_.size()), "entrada", "entradas"),
                    zone_ == 0);
        fill_entries(table_, entries_, today, a.w());
        table_.draw(a.sub(0, 4, a.w(), upper - 2), zone_ == 0, [this](int row) {
            zone_ = 0;
            table_.cursor = row;
        });
        const int lower = 3 + upper;
        ui::section(a, 0, lower, a.w(), "REALIZADO",
                    recorded_.empty() ? "" : text::count(static_cast<long>(recorded_.size()), "versão", "versões"),
                    zone_ == 1);
        versions_.draw(a.sub(0, lower + 1, a.w(), a.h() - lower - 1), zone_ == 1, [this](int row) {
            zone_ = 1;
            versions_.cursor = row;
        });
    }

    bool key(const Key& k) override {
        if (k.is(U'[') || k.is(Key::F7) || k.is(Key::Left) || k.is(U'h')) {
            shift(-1);
            return true;
        }
        if (k.is(U']') || k.is(Key::F8) || k.is(Key::Right) || k.is(U'l')) {
            shift(1);
            return true;
        }
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = 1 - zone_;
            return true;
        }
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(entry(app, {}, day_));
            return true;
        }
        if (zone_ == 1) {
            const auto r = versions_.handle(k);
            if (r.activated) app.open(version(app, recorded_[static_cast<size_t>(versions_.cursor)].id));
            return r.handled;
        }
        if (k.is(U'N') && !entries_.empty()) {
            app.open(note_form(app, "", "", entries_[table_.cursor].id));
            return true;
        }
        if (k.is(U'V') && !entries_.empty()) {
            Arguments a;
            a.options["agenda"] = entries_[table_.cursor].id;
            app.open(notae_catalogue(app, a));
            return true;
        }
        const Key translated = k.is(Key::F4) ? Key::of(U'e') : k;
        const auto r = table_.handle(translated);
        if (!r.run.empty())
            run_entry_operations(app, entries_, r.run);
        else if (r.activated) {
            const Entry& e = entries_[static_cast<size_t>(table_.cursor)];
            app.open(reader(app, e.path, e.line));
        }
        return r.handled;
    }

private:
    void shift(int days) {
        day_ = day_ + days;
        table_.clear_pending();
        refresh();
    }

    int zone_ = 0;
    Date day_;
    std::vector<Entry> entries_;
    std::vector<Version> recorded_;
    ui::Table table_;
    ui::Table versions_;
};

}  // namespace

Made agenda(App& app) { return std::make_unique<AgendaPanel>(app); }
Made day(App& app, Date date) { return std::make_unique<DayPanel>(app, date); }

}  // namespace studium::panels
