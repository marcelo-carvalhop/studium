// STU100: the information panel of a project. Summary, ruler, calendar, agenda, modules and versions.
#include <algorithm>

#include "base/text.hpp"
#include "core/origem.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

class Overview : public Panel {
public:
    explicit Overview(App& a) : Panel(a), day_(a.today()), agenda_(entry_table()), versions_(version_table()) {
        refresh();
    }

    int code() const override { return 100; }
    std::string title() const override { return "Visão geral do projeto"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F2", "n", "Agendar"},    {"F3", "q", "Fechar"},
                {"F4", "e", "Editar"}, {"F5", "6", "Calendário"}, {"F6", "v", "Versão"},
                {"F9", "/", "Buscar"}, {"Tab", "", "Zona"},       {"Enter", "", "Abrir"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "próxima zona"},
                {"h j k l", "move o dia no calendário"},
                {"[ ]  F7 F8", "mês anterior, próximo mês"},
                {"t", "volta para hoje"},
                {"Enter", "abre o que está selecionado"},
                {"n  F2", "agenda na data selecionada"},
                {"e  F4", "edita projeto.org"},
                {"f", "altera a ficha do projeto"},
                {"X", "grava uma cópia do projeto inteiro, para outra instância (STU107)"},
                {"v  F6", "registra uma versão"}};
    }

    std::string status() const override {
        switch (zone_) {
            case Calendar: return "CALENDÁRIO " + day_.br_short();
            case Agenda: return "AGENDA " + agenda_.position();
            case Modules: return "MÓDULOS " + std::to_string(module_ + 1) + "/" + std::to_string(kModules.size());
            case Versions: return "VERSÕES " + versions_.position();
            default: return "RECENTES " + recent_.position();
        }
    }

    std::string help() const override {
        if (zone_ == Calendar) return day_summary(app.session(), day_, app.today());
        if (zone_ == Agenda) {
            if (const std::string pending = agenda_.pending_text(); !pending.empty()) return pending;
            return "c conclui, e edita, a adia, d remove. Espaço marca várias linhas.";
        }
        if (zone_ == Modules)
            return std::string(kModules[static_cast<size_t>(module_)].name) + ": " +
                   text::fold(kModules[static_cast<size_t>(module_)].label) + ".";
        if (zone_ == Versions) return "Enter mostra o que mudou na versão.";
        const auto& documents = app.session().documents;
        return documents.empty() ? "" : documents[static_cast<size_t>(recent_.cursor)].path;
    }

    void refresh() override {
        const Session& s = app.session();
        authorship_ = origem::authorship_of(app.workspace(), s.project.id);
        entries_ = s.agenda.upcoming(app.today());
        fill_versions(versions_, s.history.versions(), app.today());
        recent_.columns = {{"Título"}, {"Alterado", 12, true}};
        recent_.rows.clear();
        for (const Document& d : s.documents)
            recent_.rows.push_back({{{d.title, Ink::Text}, {when(d.modified, app.today()), Ink::Label}}});
        recent_.clamp();
        versions_.empty = !s.history_ready     ? "Lendo versões."
                          : s.history.active() ? "Nenhuma versão registrada."
                                               : "Sem histórico. Tecle v para iniciar o registro.";
    }

    void draw(Area a) override {
        const Session& s = app.session();
        const bool wide = a.w() >= 96;
        const bool described = !s.project.question.empty() || !s.project.description.empty();
        const bool planned = s.delivery() && *s.delivery() > s.start();
        // Each block counts the blank line above it. The ruler is the first to leave a small screen.
        auto heights = ui::distribute(a.h(), {
                                                 {1, described ? 2 : 1, 0, 0},  // title and research question
                                                 {2, 4, 1, 2},                  // record
                                                 {planned ? 3 : 0, planned ? 4 : 0, 3, 1},  // ruler
                                                 {8, 9, 0, 1},                              // calendar and agenda
                                                 {5, 9, 2, 3},                              // modules and versions
                                             });
        int spare = a.h();
        for (const int h : heights) spare -= h;
        if (spare > 0) {
            ++heights[1];
            --spare;
        }  // fourth line of the record
        abstract_.clear();
        if (!s.project.question.empty() && !s.project.description.empty()) {
            abstract_ = text::wrap(s.project.description, std::min(a.w(), ui::kReadingWidth));
            abstract_.resize(std::min<size_t>(abstract_.size(), 4));
        }
        const int paragraph = static_cast<int>(abstract_.size()) + 1;
        if (!abstract_.empty() && spare >= paragraph) {
            heights[0] += paragraph;
            spare -= paragraph;
        }
        heights[4] += spare;
        const bool recent = heights[4] >= 9 + 5;  // tall screens: what was being written

        int y = 0;
        draw_title(a, y, heights[0]);
        y += heights[0];
        draw_record(a, y, heights[1]);
        y += heights[1];
        if (heights[2] >= ui::kRulerHeight) {
            auto model = s.ruler(app.today());
            if (zone_ == Calendar) model.cursor = day_;
            ui::ruler(a.sub(0, y + heights[2] - ui::kRulerHeight, a.w(), ui::kRulerHeight), model, [this](Date d) {
                day_ = d;
                zone_ = Calendar;
            });
        }
        y += heights[2];

        const int months = a.w() >= 150 ? 2 : 1;
        const int gap = wide ? 5 : 3;
        const int left = months * ui::kCalendarWidth + (months - 1) * 4 + (wide ? 4 : 0);
        const int right = left + gap;
        draw_calendar(a, y, heights[3], left, months);
        draw_agenda(a.sub(right, y, a.w() - right, heights[3]), heights[4] < 6);
        y += heights[3];
        zones_ = {Calendar, Agenda};
        if (heights[4] > 0) {
            zones_.insert(zones_.end(), {Modules, Versions});
            draw_modules(a.sub(0, y, left, recent ? 9 : heights[4]));
            draw_versions(a.sub(right, y, a.w() - right, heights[4]));
        }
        if (recent) {
            zones_.insert(zones_.begin() + 3, Recent);
            ui::section(a, 0, y + 10, left, "RECENTES", "", zone_ == Recent);
            recent_.draw(a.sub(0, y + 11, left, heights[4] - 11), zone_ == Recent, [this](int row) {
                zone_ = Recent;
                recent_.cursor = row;
            });
        }
        if (std::find(zones_.begin(), zones_.end(), zone_) == zones_.end()) zone_ = Calendar;
    }

    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            const auto here = std::find(zones_.begin(), zones_.end(), zone_) - zones_.begin();
            const auto count = static_cast<long>(zones_.size());
            if (count) zone_ = zones_[static_cast<size_t>((here + (k.is(Key::Tab) ? 1 : count - 1)) % count)];
            return true;
        }
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(entry(app, {}, day_));
            return true;
        }
        if (k.is(U'f')) {
            app.open(record(app));
            return true;
        }
        if (k.is(U'X')) {
            app.go("copia");
            return true;
        }
        if (zone_ == Agenda) {
            const auto r = agenda_.handle(k);
            if (!r.run.empty()) run_entry_operations(app, entries_, r.run);
            if (r.activated) app.go("dia/" + entries_[static_cast<size_t>(agenda_.cursor)].date.iso());
            if (r.handled) return true;
        }
        if (k.is(Key::F4) || k.is(U'e')) {
            app.edit("projeto.org");
            return true;
        }
        if (zone_ == Calendar) {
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
        }
        if (zone_ == Modules) {
            const int last = static_cast<int>(kModules.size()) - 1;
            if (k.is(Key::Down) || k.is(U'j') || k.with_ctrl('n')) {
                module_ = std::min(module_ + 1, last);
                return true;
            }
            if (k.is(Key::Up) || k.is(U'k') || k.with_ctrl('p')) {
                module_ = std::max(module_ - 1, 0);
                return true;
            }
            if (k.is(Key::Enter)) {
                app.go("=" + std::to_string(module_ + 1));
                return true;
            }
        }
        if (zone_ == Versions) {
            const auto r = versions_.handle(k);
            if (r.activated)
                app.go("versoes/" + app.session().history.versions()[static_cast<size_t>(versions_.cursor)].id);
            if (r.handled) return true;
        }
        if (zone_ == Recent) {
            const auto r = recent_.handle(k);
            if (r.activated) app.open(reader(app, app.session().documents[static_cast<size_t>(recent_.cursor)].path));
            if (r.handled) return true;
        }
        return false;
    }

private:
    enum Zone { Calendar, Agenda, Modules, Recent, Versions };
    std::string authorship_;

    // Title, research question and, when the window is tall enough, the abstract.
    void draw_title(Area& a, int y, int height) {
        const Project& p = app.session().project;
        const std::string about = p.question.empty() ? p.description : p.question;
        a.put(0, y, text::clip(p.title, a.w()), {Ink::Strong, Ink::Canvas, kBold});
        // The byline of the work, as on a title page: the original authorship, wherever the project is opened.
        const int byline = text::width(authorship_);
        if (byline && text::width(p.title) + 4 + byline <= a.w()) a.put(a.w() - byline, y, authorship_, {Ink::Label});
        if (height >= 2) a.put(0, y + 1, text::clip(about, a.w()), {Ink::Label, Ink::Canvas, kItalic});
        for (int i = 0; i + 3 < height; ++i) a.put(0, y + 3 + i, abstract_[static_cast<size_t>(i)], {Ink::Text});
    }

    void draw_record(Area& a, int y, int height) {
        const Session& s = app.session();
        const Project& p = s.project;
        const Date today = app.today();
        const int rows = height >= 3 ? height - 1 : height;
        const int top = y + height - rows;
        const bool wide = a.w() >= 96;
        const int label = wide ? 16 : 13;
        const int half = wide ? a.w() / 2 - 2 : a.w() / 2 - 1;
        const int second = a.w() - half;

        // A composed value loses whole parts when it does not fit: "Instituto, Programa" becomes "Instituto".
        const int room = half - label - 2;
        const auto whole = [room](const std::string& composed) {
            const std::string fitted = text::fit(composed, room);
            return fitted.empty() ? composed : fitted;
        };
        const Nature* nature = find_nature(p.nature);
        std::string kind = !nature                             ? ""
                           : text::width(nature->label) > room ? nature->brief()
                                                               : std::string(nature->label);
        if (!p.citation.empty()) kind += (kind.empty() ? "" : ", ") + p.citation;
        std::string advice = p.advisor;
        if (!p.co_advisor.empty()) advice += "; " + p.co_advisor;
        std::string place = p.institution;
        if (!p.programme.empty()) place += (place.empty() ? "" : ", ") + p.programme;
        const long words = s.modules[3].words;
        std::string holdings = s.references ? text::count(s.references, "referência", "referências") : "";
        if (words) holdings += (holdings.empty() ? "" : ", ") + number(words) + (words == 1 ? " palavra" : " palavras");
        const auto delivery = s.delivery();

        const auto put = [&](int row, int x, std::string_view name, const std::string& value, Ink ink = Ink::Text,
                             uint8_t attr = kPlain) {
            if (row < rows) ui::field(a, x, top + row, label, half, name, value, ink, attr);
        };
        const std::string term = delivery ? whole(remaining(*delivery, today)) : "indefinido; tecle f";
        put(0, 0, "Natureza", whole(kind));
        // The symbol of the delivery appears beside its name here: this line is the legend of the calendar.
        put(0, second, "Entrega final",
            delivery ? "  " + delivery->br() + (wide ? ", " + std::string(weekday_name(delivery->weekday())) : "") : "",
            Ink::Strong, kBold);
        if (delivery && rows > 0) a.put(second + label + 2, top, glyphs().delivery, {Ink::Alert});
        put(1, 0, "Orientação", advice);
        put(1, second, "Prazo", term, delivery ? ui::deadline_ink(*delivery - today) : Ink::Muted);
        put(2, 0, "Instituição", whole(place));
        put(2, second, "Acervo", whole(holdings));
        put(3, 0, "Área", p.area);
        put(3, second, "Palavras-chave", p.keywords);
    }

    void draw_calendar(Area& a, int y, int height, int width, int months) {
        const int top = y + height - 8;
        auto model = calendar_model(app, day_, zone_ == Calendar);
        model.on_click = [this](Date d) {
            day_ = d;
            zone_ = Calendar;
        };
        for (int i = 0; i < months; ++i) {
            const Date shown = day_.first_of_month().add_months(i);
            const int x = i * (ui::kCalendarWidth + 4);
            const int w = i == months - 1 ? width - x : ui::kCalendarWidth;
            ui::section(a, x, top, w, ui::calendar_title(shown.year(), shown.month()), "", zone_ == Calendar && i == 0);
            model.year = shown.year();
            model.month = shown.month();
            ui::calendar(a.sub(x, top + 1, ui::kCalendarWidth, ui::kCalendarHeight), model);
        }
    }

    void draw_agenda(Area a, bool tight) {
        const Date today = app.today();
        const int top = a.h() - 8;
        ui::section(a, 0, top, a.w(), "AGENDA", agenda_count(app.session().agenda, today), zone_ == Agenda);
        fill_entries(agenda_, entries_, today, a.w());
        // On small screens the next heading follows immediately: the table is as tall as the month beside it.
        const Date first = day_.first_of_month();
        const int offset = monday_first(app) ? first.weekday() : (first.weekday() + 1) % 7;
        const int weeks = (offset + Date::month_length(day_.year(), day_.month()) + 6) / 7;
        agenda_.draw(a.sub(0, top + 1, a.w(), tight ? weeks + 1 : 7), zone_ == Agenda, [this](int row) {
            zone_ = Agenda;
            agenda_.cursor = row;
        });
    }

    void draw_modules(Area a) {
        const Session& s = app.session();
        const bool full = a.h() >= 8;
        const int top = a.h() >= 9 || a.h() == 6 || a.h() == 7 ? 1 : 0;
        const bool active = zone_ == Modules;
        int documents_total = 0;
        for (const ModuleStats& stats : s.modules) documents_total += stats.documents;
        ui::section(a, 0, top, a.w(), "MÓDULOS", text::count(documents_total, "documento", "documentos"), active);
        const int rows = full ? 7 : 4;
        const int columns = full ? 1 : 2;
        const int width = (a.w() - (columns - 1) * 3) / columns;
        for (int i = 0; i < static_cast<int>(kModules.size()); ++i) {
            const Module& m = kModules[static_cast<size_t>(i)];
            const int x = (i / rows) * (width + 3);
            const int y = top + 1 + i % rows;
            const bool current = active && i == module_;
            const Ink background = current ? Ink::Selected : Ink::Canvas;
            if (current) a.fill(x, y, width, 1, Ink::Selected);
            a.put(x, y, std::to_string(i + 1), {current ? Ink::Focus : Ink::Muted, background});
            const int end = a.put(x + 3, y, std::string(m.name) + (full ? "/" : ""),
                                  {Ink::Link, background});  // a directory on disk
            const int documents = s.modules[static_cast<size_t>(i)].documents;
            const std::string count = documents ? number(documents) : std::string(glyphs().dash);
            a.put_right(x + width, y, count, {documents ? Ink::Text : Ink::Faint, background});
            const int from = x + 18;
            if (columns == 1 && end < from) {
                const int room = x + width - from - text::width(count) - 2;
                std::string label(m.label);
                // Memoria says, discreetly, how many cards wait for today: a fact, never a call to action.
                if (m.name == "Memoria" && s.review.today()) {
                    const std::string today = label + " " + std::string(glyphs().dot) + " " +
                                              text::count(s.review.today(), "cartão", "cartões") + " para hoje";
                    if (text::width(today) <= room) label = today;
                }
                a.put(from, y, text::clip(label, room), {current ? Ink::Text : Ink::Label, background});
            }
            a.hit(x, y, width, 1, [this, i] {
                zone_ = Modules;
                module_ = i;
            });
        }
    }

    void draw_versions(Area a) {
        const History& h = app.session().history;
        const int top = a.h() >= 9 || a.h() == 6 || a.h() == 7 ? 1 : 0;
        const std::string count =
            h.versions().empty() ? "" : text::count(static_cast<long>(h.versions().size()), "versão", "versões");
        ui::section(a, 0, top, a.w(), "VERSÕES", count, zone_ == Versions);
        versions_.draw(a.sub(0, top + 1, a.w(), a.h() - top - 1), zone_ == Versions, [this](int row) {
            zone_ = Versions;
            versions_.cursor = row;
        });
    }

    Zone zone_ = Calendar;
    std::vector<Zone> zones_;  // the ones visible at this size, in the order of Tab
    std::vector<std::string> abstract_;
    Date day_;
    int module_ = 0;
    std::vector<Entry> entries_;
    ui::Table agenda_;
    ui::Table versions_;
    ui::Table recent_;
};

}  // namespace

Made overview(App& app) { return std::make_unique<Overview>(app); }

}  // namespace studium::panels
