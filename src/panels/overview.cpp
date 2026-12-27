// STU100: the information panel of a project. Summary, ruler, calendar, agenda and modules. The versions and the
// documents changed last have screens of their own (STU180, STU186).
#include <algorithm>

#include "base/text.hpp"
#include "core/origem.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include <map>
#include <set>
#include "app/editors.hpp"
#include "core/assinatura.hpp"
#include "core/copia.hpp"
#include "core/credito.hpp"
#include "core/espaco.hpp"
#include "core/lixeira.hpp"
#include "core/memoria.hpp"
#include "core/settings.hpp"
#include "core/notae.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "ui/form.hpp"
#include "core/fundacao.hpp"
#include "panels/formulario.hpp"

namespace studium::panels {

namespace {

class Overview : public Panel {
public:
    explicit Overview(App& a) : Panel(a), day_(a.today()), agenda_(entry_table()) { refresh(); }

    int code() const override { return 100; }
    std::string title() const override { return "Visão geral do projeto"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},      {"F2", "n", "Agendar"}, {"F3", "q", "Fechar"}, {"F4", "e", "Editar"},
                {"F5", "6", "Calendário"}, {"F6", "v", "Versões"}, {"F9", "/", "Buscar"}, {"R", "", "Recentes"},
                {"Tab", "", "Zona"},       {"Enter", "", "Abrir"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"", "NAVEGAR"},
                {"Tab", "próxima zona: calendário, agenda e módulos"},
                {"h j k l", "move o dia no calendário"},
                {"[ ]  F7 F8", "mês anterior, próximo mês"},
                {"t", "volta para hoje"},
                {"Enter", "abre o que está selecionado"},
                {"1 a 7", "abre o módulo"},
                {"", "AGENDAR E ALTERAR"},
                {"n  F2", "agenda na data selecionada"},
                {"e  F4", "edita projeto.org"},
                {"f", "altera a ficha do projeto"},
                {"", "VERSÕES E CÓPIA"},
                {"v  F6", "as versões do projeto, onde se registra uma versão (STU180)"},
                {"R", "documentos alterados por último (STU186)"},
                {"X", "grava uma cópia do projeto inteiro, para outra instância (STU107)"}};
    }

    std::string status() const override {
        switch (zone_) {
            case Calendar: return "CALENDÁRIO " + day_.br_short();
            case Agenda: return "AGENDA " + agenda_.position();
            default: return "MÓDULOS " + std::to_string(module_ + 1) + "/" + std::to_string(kModules.size());
        }
    }

    std::string help() const override {
        if (zone_ == Calendar) return day_summary(app.session(), day_, app.today());
        if (zone_ == Agenda) {
            if (const std::string pending = agenda_.pending_text(); !pending.empty()) return pending;
            return "c conclui, e edita, a adia, d remove. Espaço marca várias linhas.";
        }
        return std::string(kModules[static_cast<size_t>(module_)].name) + ": " +
               text::fold(kModules[static_cast<size_t>(module_)].label) + ".";
    }

    void refresh() override {
        const Session& s = app.session();
        authorship_ = origem::authorship_of(app.workspace(), s.project.id);
        entries_ = s.agenda.upcoming(app.today());
    }

    void draw(Area a) override {
        const Session& s = app.session();
        const bool wide = a.w() >= 96;
        const bool described = !s.project.question.empty() || !s.project.description.empty();
        const bool planned = wide && s.delivery() && *s.delivery() > s.start();
        const Grid compact = grid(a.w(), false), described_grid = grid(a.w(), true);
        // Six entries fit beside the month; a tall screen shows more of them, after everything else has its room.
        const int longer = std::clamp(static_cast<int>(entries_.size()) - 6, 0, 12);
        // Each block counts the blank line above it. The ruler stays out of a narrow screen, and is the first to
        // leave a short one; the modules shrink to a grid of names before anything else goes.
        auto heights = ui::distribute(a.h(), {
                                                 {1, described ? 2 : 1, 0, 0},  // title and research question
                                                 {2, 4, 1, 2},                  // record: up to three lines
                                                 {planned ? 3 : 0, planned ? 4 : 0, 3, 1},  // ruler
                                                 {8, 9, 0, 1},                              // calendar and agenda
                                                 {1 + compact.rows, 2 + described_grid.rows, 2, 3},  // modules
                                                 {0, longer, 4, 4},  // a longer agenda, on tall screens
                                             });
        int spare = a.h();
        for (const int h : heights) spare -= h;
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
        int y = 0;
        draw_title(a, y, heights[0], heights[1] < 4);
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
        const int block = heights[3] + heights[5];
        draw_calendar(a, y, block, left, months);
        draw_agenda(a.sub(right, y, a.w() - right, block), heights[4] < 6);
        y += block;
        zones_ = {Calendar, Agenda};
        if (heights[4] > 0) {
            zones_.push_back(Modules);
            draw_modules(a.sub(0, y, a.w(), heights[4]));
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
        if (k.is(U'R')) {
            app.open(recent(app));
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
        return false;
    }

private:
    enum Zone { Calendar, Agenda, Modules };

    // The seven modules as a grid: with their description, in one or two columns, when the height allows; or only
    // names and counts, in as many columns as fit (three in 80 columns, four from 100).
    struct Grid {
        int columns = 1, rows = 7, cell = 45, gap = 4;
    };
    static Grid grid(int width, bool described) {
        Grid g;
        g.cell = described ? 45 : 19;
        g.gap = described ? 4 : 3;
        g.columns = std::clamp((width + g.gap) / (g.cell + g.gap), 1, described ? 2 : 4);
        g.rows = (static_cast<int>(kModules.size()) + g.columns - 1) / g.columns;
        return g;
    }
    std::string authorship_;

    // Title, research question and, when the window is tall enough, the abstract.
    void draw_title(Area& a, int y, int height, bool compact) {
        const Project& p = app.session().project;
        const std::string about = p.question.empty() ? p.description : p.question;
        a.put(0, y, text::clip(p.title, a.w()), {Ink::Strong, Ink::Canvas, kBold});
        // The byline of the work, as on a title page: the original authorship, wherever the project is opened.
        const int byline = text::width(authorship_);
        if (compact && byline && text::width(p.title) + 4 + byline <= a.w())
            a.put(a.w() - byline, y, authorship_, {Ink::Label});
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

        // Fit the deadline within the available half of the sheet.
        const int room = half - label - 2;
        const auto whole = [room](const std::string& composed) {
            const std::string fitted = text::fit(composed, room);
            return fitted.empty() ? composed : fitted;
        };
        std::string advice = p.advisor;
        if (!p.co_advisor.empty()) advice += "; " + p.co_advisor;
        const auto delivery = s.delivery();

        const auto put = [&](int row, int x, std::string_view name, const std::string& value, Ink ink = Ink::Text,
                             uint8_t attr = kPlain) {
            if (row < rows) ui::field(a, x, top + row, label, half, name, value, ink, attr);
        };
        const std::string term = delivery ? whole(remaining(*delivery, today)) : "indefinido; tecle f";
        put(0, 0, "Área", p.area);
        // The symbol of the delivery appears beside its name here: this line is the legend of the calendar.
        put(0, second, "Entrega final",
            delivery ? "  " + delivery->br() + (wide ? ", " + std::string(weekday_name(delivery->weekday())) : "") : "",
            Ink::Strong, kBold);
        if (delivery && rows > 0) a.put(second + label + 2, top, glyphs().delivery, {Ink::Alert});
        put(1, 0, "Orientação", advice);
        put(1, second, "Prazo", term, delivery ? ui::deadline_ink(*delivery - today) : Ink::Muted);
        // The complete institutional record remains in STU103.
        put(2, 0, "Autoria", authorship_);
        put(2, second, "Instituição", p.institution);
    }

    void draw_calendar(Area& a, int y, int height, int width, int months) {
        const int top = y + (height >= 9 ? 1 : 0);  // the blank line above, when there is room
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
        const int top = a.h() >= 9 ? 1 : 0;
        ui::section(a, 0, top, a.w(), "AGENDA", agenda_count(app.session().agenda, today), zone_ == Agenda);
        fill_entries(agenda_, entries_, today, a.w());
        // On small screens the next heading follows immediately: the table is as tall as the month beside it.
        const Date first = day_.first_of_month();
        const int offset = monday_first(app) ? first.weekday() : (first.weekday() + 1) % 7;
        const int weeks = (offset + Date::month_length(day_.year(), day_.month()) + 6) / 7;
        agenda_.draw(a.sub(0, top + 1, a.w(), tight ? weeks + 1 : a.h() - top - 1), zone_ == Agenda, [this](int row) {
            zone_ = Agenda;
            agenda_.cursor = row;
        });
    }

    void draw_modules(Area a) {
        const Session& s = app.session();
        const Grid described = grid(a.w(), true);
        const bool full = a.h() >= 1 + described.rows;
        const Grid g = full ? described : grid(a.w(), false);
        const int top = a.h() > 1 + g.rows ? 1 : 0;  // the blank line above, when there is room for it
        const bool active = zone_ == Modules;
        int documents_total = 0;
        for (const ModuleStats& stats : s.modules) documents_total += stats.documents;
        ui::section(a, 0, top, a.w(), "MÓDULOS", text::count(documents_total, "documento", "documentos"), active);
        const int columns = g.columns, rows = g.rows;
        const int width = std::min(full ? 56 : 26, (a.w() - (columns - 1) * g.gap) / columns);
        for (int i = 0; i < static_cast<int>(kModules.size()); ++i) {
            const Module& m = kModules[static_cast<size_t>(i)];
            // Two columns read downwards, as a list; three or four read across, as a line of text.
            const int column = columns >= 3 ? i % columns : i / rows, row = columns >= 3 ? i / columns : i % rows;
            const int x = column * (width + g.gap);
            const int y = top + 1 + row;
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
            if (full && end < from) {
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

    Zone zone_ = Calendar;
    std::vector<Zone> zones_;  // the ones visible at this size, in the order of Tab
    std::vector<std::string> abstract_;
    Date day_;
    int module_ = 0;
    std::vector<Entry> entries_;
    ui::Table agenda_;
};

}  // namespace

Made overview(App& app) { return std::make_unique<Overview>(app); }

}  // namespace studium::panels

namespace studium::panels {

namespace {

class Record : public FormPanel {
public:
    explicit Record(App& a) : FormPanel(a) {
        const Project& p = app.session().project;
        form_.label_width = 22;
        auto& f = form_.fields;
        // Who created the project and when: shown here, changed nowhere (core/origem).
        origem::Origin origin;
        app.attempt([&] { origin = origem::read(app.workspace(), p.id); });
        const std::string authors = origin.authors.empty() ? "não registrada" : text::join(origin.authors, "; ");
        f.push_back(fixed_field("authors", "Autoria original", authors, "AUTORIA"));
        f.back().echo = [](const Form&) { return std::pair{std::string("não se altera"), Ink::Muted}; };
        if (!origin.coauthors.empty()) {
            std::vector<std::string> names;
            for (const auto& c : origin.coauthors) names.push_back(c.name);
            f.push_back(fixed_field("coauthors", "Coautoria", text::join(names, "; ")));
        }
        const auto created =
            Date::parse(origin.created.substr(0, std::min<size_t>(origin.created.size(), 10)), Date{0});
        f.push_back(fixed_field("created", "Criação", created ? created->br() : "não registrada"));
        f.push_back(action_of("papeis", "Papéis (CRediT)", "abre",
                              "Opcional: o que cada pessoa fez, para a declaração que revistas pedem."));
        roles_state(origin);
        f.push_back(text_field("title", "Título", 72, "O identificador e o diretório não mudam quando o título muda.",
                               "IDENTIFICAÇÃO"));
        f.push_back(text_field("area", "Área", 48, "Área do conhecimento."));
        f.push_back(text_field("institution", "Instituição", 60, "Universidade, instituto ou empresa.", "VÍNCULO"));
        f.push_back(text_field("department", "Departamento", 60, "Departamento, faculdade ou centro. Opcional."));
        f.push_back(text_field("programme", "Curso", 60, "Curso de graduação ou programa de pós-graduação."));
        f.push_back(text_field("advisor", "Orientação", 48, "Quem orienta o trabalho."));
        f.push_back(text_field("co_advisor", "Coorientação", 48, "Em branco quando não houver."));
        f.push_back(text_field("question", "Pergunta", 72, "O que esta pesquisa pretende responder?", "PESQUISA"));
        f.push_back(text_field("description", "Resumo", 72, "Uma frase que descreva o trabalho."));
        f.push_back(text_field("keywords", "Palavras-chave", 60, "Separadas por vírgula ou ponto e vírgula."));
        f.push_back(text_field("delivery", "Entrega final", 16, "A mesma data que aparece na agenda.", "PRAZO"));
        f.back().echo = date_echo(app, "delivery", true, "sem prazo definido");
        for (const auto& [key, value] : {std::pair<const char*, const std::string&>{"title", p.title},
                                         {"area", p.area},
                                         {"institution", p.institution},
                                         {"department", p.department},
                                         {"programme", p.programme},
                                         {"advisor", p.advisor},
                                         {"co_advisor", p.co_advisor},
                                         {"question", p.question},
                                         {"description", p.description},
                                         {"keywords", p.keywords}}) {
            form_.set(key, value);
        }
        if (const auto d = app.session().delivery()) form_.set("delivery", d->br());
        form_.focus("title");  // the roles are optional: the sheet opens on the title, as it always did
    }

    int code() const override { return 103; }
    std::string title() const override { return "Ficha do projeto"; }

    // Only the state of the roles: what is being typed in the other fields stays as it is.
    void refresh() override {
        app.attempt([&] { roles_state(origem::read(app.workspace(), app.session().id())); });
    }

protected:
    void act(const std::string& key) override {
        if (key == "papeis") app.open(contributions(app));
    }

    void roles_state(const origem::Origin& o) {
        std::vector<std::string> parts;
        for (const credito::Contribution& k : credito::contributions(o))
            if (!k.roles.empty())
                parts.push_back(k.person + " (" + text::count(static_cast<long>(k.roles.size()), "papel", "papéis") +
                                ")");
        for (FormField& f : form_.fields)
            if (f.key == "papeis") {
                f.edit.set(parts.empty() ? "nenhum registrado; opcional" : text::join(parts, "; "));
                f.ink = parts.empty() ? Ink::Muted : Ink::Text;
            }
    }

    void submit() override {
        std::optional<Date> delivery;
        if (form_.value("title").empty()) {
            form_.fail("title", "obrigatório");
            return;
        }
        if (!date("delivery", delivery)) return;
        Project p = app.session().project;
        p.title = form_.value("title");
        p.area = form_.value("area");
        p.institution = form_.value("institution");
        p.department = form_.value("department");
        p.programme = form_.value("programme");
        p.advisor = form_.value("advisor");
        p.co_advisor = form_.value("co_advisor");
        p.question = form_.value("question");
        p.description = form_.value("description");
        p.keywords = form_.value("keywords");
        app.workspace().save(p);
        if (delivery && app.session().delivery() != delivery) {
            const Nature* n = find_nature(p.nature);
            Agenda(app.session().root).set_delivery(*delivery, n ? n->delivery : "Entrega final");
        }
        app.record("Projeto: ficha atualizada", {"project.json", std::string(Agenda::kFile)});
        app.back();
        app.say(Tone::Done, "Ficha gravada.");
    }
};

}  // namespace

Made record(App& app) { return std::make_unique<Record>(app); }

}  // namespace studium::panels
