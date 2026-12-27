// STU000: the projects of this workspace and what comes next in all of them.
#include <algorithm>

#include <sys/stat.h>
#include <unistd.h>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/assinatura.hpp"
#include "core/lixeira.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include <map>
#include <set>
#include "app/editors.hpp"
#include "core/copia.hpp"
#include "core/credito.hpp"
#include "core/espaco.hpp"
#include "core/memoria.hpp"
#include "core/settings.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "base/process.hpp"
#include "ui/form.hpp"
#include "core/fundacao.hpp"
#include "panels/formulario.hpp"

namespace studium::panels {

namespace {

struct Summary {
    Project project;
    std::optional<Date> delivery;
    int open = 0;
    int late = 0;
};

struct Upcoming {
    std::string project;
    Entry entry;
};

class Home : public Panel {
public:
    explicit Home(App& a) : Panel(a) {
        table_.columns = {
            {"Projeto", 18}, {"Título"}, {"Entrega", 10, false, 1}, {"Prazo", 14}, {"Decorrido", 16, false, 4}};
        table_.operations = {
            {'s', "abrir"}, {'e', "editar projeto.org"}, {'f', "ficha"}, {'x', "cópia"}, {'d', "excluir", true}};
        table_.empty = "Nenhum projeto. Tecle n para criar o primeiro.";
        next_.columns = {{"", 1},     {"Data", 10},    {"Hora", 5, false, 3}, {"Projeto", 18, false, 2},
                         {"Assunto"}, {"Situação", 16}};
        next_.empty = "Nada agendado nos próximos trinta dias. A abre a agenda pessoal.";
        refresh();
    }

    int code() const override { return 0; }
    std::string title() const override { return "Studium"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},       {"F2", "n", "Novo"},  {"Enter", "", "Abrir"},      {"F4", "e", "Editar"},
                {"c", "c", "Configuração"}, {"D", "", "Diário"},  {"A", "", "Agenda pessoal"}, {"I", "", "Cópias"},
                {"P", "", "Proteção"},      {"L", "", "Lixeira"}, {"Tab", "", "Zona"},         {"F3", "q", "Encerrar"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter  s", "abre o projeto selecionado"},
                {"n  F2", "cria um projeto"},
                {"e  F4", "edita projeto.org"},
                {"f", "abre a ficha do projeto"},
                {"x", "grava uma cópia do projeto inteiro, para outra instância (STU107)"},
                {"d", "exclui o projeto: vai inteiro para a Lixeira, de onde volta (Enter confirma)"},
                {"L", "a Lixeira: projetos excluídos, que voltam ou se apagam de vez (STU009)"},
                {"I", "abre uma cópia recebida de outra instância (STU008)"},
                {"D", "diário pessoal (STU030)"},
                {"A", "agenda pessoal (STU036)"},
                {"P", "proteção do espaço: permissões e restos de editores (STU025)"},
                {"c", "configuração geral: identidade, chave, editor, trabalho, aparência (STU020)"},
                {"Tab", "alterna entre projetos e compromissos"},
                {"q  F3", "encerra o Studium"}};
    }

    std::string status() const override {
        return zone_ == 0 ? "PROJETOS " + table_.position() : "COMPROMISSOS " + next_.position();
    }
    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (projects_.empty()) return "Um projeto reúne referências, notas, experimentos, textos, agenda e versões.";
        const Summary& s = projects_[static_cast<size_t>(table_.cursor)];
        if (zone_ == 1) return "Enter abre o dia no projeto correspondente.";
        if (!s.project.problem.empty()) return s.project.description;  // the whole reason, with the file
        return s.project.id + " · Enter abre o projeto.";
    }

    void refresh() override {
        const Workspace& w = app.workspace();
        git_missing_ = !History::available();
        // What the general configuration holds that matters every day: who signs the copies, who reaches the space.
        signing_ = "nenhuma chave";
        signing_ink_ = Ink::Muted;
        try {
            if (const auto k = assinatura::chosen(w)) {
                // A key that cannot sign here says why: the copies go unsigned until ssh-keygen is there.
                const std::string lack = assinatura::missing();
                signing_ = lack.empty() ? files::name(k->path) : lack;
                signing_ink_ = lack.empty() ? Ink::Text : Ink::Warn;
            }
        } catch (const Error&) {
            signing_ = "a chave escolhida sumiu: c";
            signing_ink_ = Ink::Alert;
        }
        struct ::stat st {};
        open_ = ::lstat(w.root().c_str(), &st) == 0 && ((st.st_mode & 077) != 0 || st.st_uid != ::getuid());
        trashed_ = 0;
        try {
            trashed_ = static_cast<int>(lixeira::entries(w).size());
        } catch (const std::exception&) {}

        projects_.clear();
        upcoming_.clear();
        const Date today = app.today();
        for (Project& p : app.workspace().projects()) {
            Agenda agenda(app.workspace().project_path(p.id));
            agenda.load();
            const Entry* d = agenda.delivery();
            for (const Entry& e : agenda.upcoming(today))
                if (e.date - today <= 30) upcoming_.push_back({p.id, e});
            projects_.push_back(
                {p, d ? std::optional(d->date) : std::nullopt, agenda.open_count(), agenda.late_count(today)});
        }
        // The nearest deadline first; projects without one keep the alphabetical order at the end.
        std::stable_sort(projects_.begin(), projects_.end(), [](const Summary& a, const Summary& b) {
            return a.delivery && (!b.delivery || *a.delivery < *b.delivery);
        });
        // A project whose project.json cannot be read is listed last, with the reason: the others stay usable.
        unreadable_ = 0;
        for (Project& p : app.workspace().unreadable_projects()) {
            projects_.push_back({p, std::nullopt, 0, 0});
            ++unreadable_;
        }
        std::stable_sort(upcoming_.begin(), upcoming_.end(), [](const Upcoming& a, const Upcoming& b) {
            return a.entry.date != b.entry.date ? a.entry.date < b.entry.date
                                                : a.entry.time.value_or(-1) < b.entry.time.value_or(-1);
        });
        table_.rows.clear();
        for (const Summary& s : projects_) {
            if (!s.project.problem.empty()) {
                table_.rows.push_back({{{s.project.id, Ink::Link},
                                        {"ilegível: " + text::printable(s.project.problem), Ink::Alert},
                                        {std::string(glyphs().dash), Ink::Faint},
                                        {"ilegível", Ink::Alert},
                                        {"", Ink::Label}}});
                table_.rows.back().key = s.project.id;
                continue;
            }
            const int left = s.delivery ? *s.delivery - today : 0;
            const Date start = s.project.start_date();
            ui::Value elapsed{"", Ink::Label};
            if (s.delivery && *s.delivery > start) {
                elapsed.gauge = std::clamp(static_cast<double>(today - start) / (*s.delivery - start), 0.0, 1.0);
                if (elapsed.gauge > 0.85) elapsed.ink = Ink::Warn;
            }
            table_.rows.push_back(
                {{{s.project.id, Ink::Link},
                  {s.project.title, Ink::Text},
                  {s.delivery ? s.delivery->br() : std::string(glyphs().dash), s.delivery ? Ink::Text : Ink::Faint},
                  {s.delivery ? left < 0    ? "vencido " + std::to_string(-left) + " d"
                                : left == 0 ? "hoje"
                                            : text::count(left, "dia", "dias")
                              : "sem prazo",
                   !s.delivery ? Ink::Muted : ui::deadline_ink(left)},
                  elapsed}});
            table_.rows.back().key = s.project.id;
        }
        next_.rows.clear();
        for (const Upcoming& u : upcoming_) {
            const ui::Situation s = ui::situation(u.entry, today);
            next_.rows.push_back({{{std::string(ui::kind_glyph(u.entry.kind)), ui::entry_ink(u.entry, today)},
                                   {u.entry.date.br(), Ink::Text},
                                   {u.entry.time ? format_time(*u.entry.time) : "", Ink::Label},
                                   {u.project, Ink::Link},
                                   {u.entry.title, Ink::Text},
                                   {s.text, s.ink}},
                                  u.project + "/" + u.entry.id});
        }
        int id_width = 7;
        for (const Summary& s : projects_) id_width = std::max(id_width, text::width(s.project.id));
        table_.columns[0].width = next_.columns[3].width = std::min(id_width, 20);
        table_.clamp();
        next_.clamp();
    }

    void draw(Area a) override {
        const int count = static_cast<int>(projects_.size());
        const int coming = std::max(1, static_cast<int>(upcoming_.size()));
        const int alerts =
            int(open_) + int(git_missing_) + int(signing_ink_ == Ink::Warn || signing_ink_ == Ink::Alert);
        const auto heights =
            ui::distribute(a.h(), {{alerts, alerts, 0}, {3, 2 + std::max(1, count), 0}, {5, 3 + coming, 2}});
        int y = 0;
        if (open_ && y < heights[0])
            ui::field(a, 0, y++, 16, a.w(), "Proteção", "Espaço acessível a outros usuários. P abre o diagnóstico.",
                      Ink::Alert);
        if (git_missing_ && y < heights[0])
            ui::field(a, 0, y++, 16, a.w(), "Versões", "Git não encontrado.", Ink::Warn);
        if ((signing_ink_ == Ink::Warn || signing_ink_ == Ink::Alert) && y < heights[0])
            ui::field(a, 0, y++, 16, a.w(), "Assinatura", signing_, signing_ink_);
        y = heights[0];
        std::string aside = count > unreadable_ ? text::count(count - unreadable_, "ativo", "ativos") : "";
        if (unreadable_) aside += (aside.empty() ? "" : ", ") + text::count(unreadable_, "ilegível", "ilegíveis");
        if (trashed_) aside += (aside.empty() ? "" : ", ") + std::to_string(trashed_) + " na Lixeira";
        ui::section(a, 0, y, a.w(), "PROJETOS", aside, zone_ == 0);
        table_.draw(a.sub(0, y + 1, a.w(), heights[1] - 1), zone_ == 0, [this](int row) {
            zone_ = 0;
            table_.cursor = row;
        });
        y += heights[1];
        if (heights[2] >= 3) {
            const std::string aside = upcoming_.empty() ? "" : "trinta dias";
            ui::section(a, 0, y + 1, a.w(), "PRÓXIMOS COMPROMISSOS", aside, zone_ == 1);
            next_.draw(a.sub(0, y + 2, a.w(), heights[2] - 2), zone_ == 1, [this](int row) {
                zone_ = 1;
                next_.cursor = row;
            });
        }
    }

    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = 1 - zone_;
            return true;
        }
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(new_project(app));
            return true;
        }
        if (k.is(U'c')) {
            app.open(settings(app));
            return true;
        }
        if (k.is(U'D')) {
            app.open(diarium_entries(app));
            return true;
        }
        if (k.is(U'A')) {
            app.open(diarium_agenda(app));
            return true;
        }
        if (k.is(U'P')) {
            app.go("protecao");
            return true;
        }
        if (k.is(U'I')) {
            app.open(copies(app));
            return true;
        }
        if (k.is(U'L')) {
            app.open(trash(app));
            return true;
        }
        if (zone_ == 1) {
            const auto r = next_.handle(k);
            if (r.activated) {
                const Upcoming& u = upcoming_[static_cast<size_t>(next_.cursor)];
                app.go(u.project + "/dia/" + u.entry.date.iso());
            }
            return r.handled;
        }
        if (k.is(Key::F4) && !projects_.empty()) {
            operate(table_.cursor, 'e');
            return true;
        }
        const auto r = table_.handle(k.is(U'o') ? Key::of(Key::Enter) : k);  // o: letter of v0.1.1
        if (r.activated) operate(table_.cursor, 's');
        if (!r.run.empty()) operate(r.run[0].first, r.run[0].second);
        return r.handled;
    }

private:
    void operate(int row, char op) {
        const std::string id = projects_[static_cast<size_t>(row)].project.id;
        if (op == 's') app.go(id);
        if (op == 'f') app.go(id + "/ficha");
        if (op == 'x') app.go(id + "/copia");
        // To the Lixeira, whole, with its history; the command records it and says until when it waits there.
        if (op == 'd') {
            run_command(app, "projeto exclui", {id}, {{"confirmar", "sim"}});
            refresh();
        }
        if (op == 'e') {
            app.go(id);
            app.edit("projeto.org");
        }
    }

    int zone_ = 0;
    bool git_missing_ = false;
    std::string signing_;
    Ink signing_ink_ = Ink::Muted;
    bool open_ = false;
    int unreadable_ = 0;  // projects whose project.json cannot be read
    int trashed_ = 0;     // projects in the Lixeira
    std::vector<Summary> projects_;
    std::vector<Upcoming> upcoming_;
    ui::Table table_;
    ui::Table next_;
};

}  // namespace

Made home(App& app) { return std::make_unique<Home>(app); }

}  // namespace studium::panels

namespace studium::panels {

namespace {

class NewProject : public FormPanel {
public:
    explicit NewProject(App& a) : FormPanel(a) {
        const Workspace& w = app.workspace();
        form_.label_width = 22;
        auto& f = form_.fields;
        f.push_back(text_field("title", "Título", 72,
                               "Único campo obrigatório. O restante pode ser completado depois, na ficha.",
                               "IDENTIFICAÇÃO"));
        f.push_back(text_field("id", "Identificador", 32,
                               "Nome do diretório e do projeto nos comandos. Em branco, vem do título."));
        f.back().edit.limit = 64;
        f.back().echo = [](const Form& form) -> std::pair<std::string, Ink> {
            const std::string s = text::slug(form.value("title"));
            return {form.value("id").empty() && !s.empty() ? s : "", Ink::Muted};
        };
        f.push_back(
            text_field("area", "Área", 48, "Área do conhecimento. Exemplo: Engenharia Eletrônica, redes veiculares."));
        f.push_back(text_field("institution", "Instituição", 60,
                               "Universidade, instituto ou empresa a que o trabalho se vincula.", "VÍNCULO"));
        f.back().edit.set(w.setting("institution"));
        f.push_back(text_field("department", "Departamento", 60, "Departamento, faculdade ou centro. Opcional."));
        f.back().edit.set(w.setting("department"));
        f.push_back(text_field("programme", "Curso", 60, "Curso de graduação ou programa de pós-graduação."));
        f.back().edit.set(w.setting("programme"));
        f.push_back(text_field("advisor", "Orientação", 48,
                               "Quem orienta o trabalho, com a titulação que deve constar nos documentos."));
        f.push_back(text_field("co_advisor", "Coorientação", 48, "Em branco quando não houver."));
        f.push_back(text_field("question", "Pergunta", 72,
                               "O que a pesquisa pretende responder? Fica à vista na tela do projeto.", "PESQUISA"));
        f.push_back(
            text_field("description", "Resumo", 72, "Uma frase que descreva o trabalho para quem não o conhece."));
        f.push_back(text_field("keywords", "Palavras-chave", 60, "Separadas por vírgula ou ponto e vírgula."));
        f.push_back(text_field("start", "Início", 16, "Aceita 21/12/2026, 21 dez, hoje, segunda.", "PRAZO E REGISTRO"));
        f.back().edit.set(app.today().br());
        f.back().echo = date_echo(app, "start", false, "hoje");
        f.push_back(text_field("delivery", "Entrega final", 16,
                               "Aceita 30/06/2027, 30 jun, +180d, +26s (semanas), +6m (meses)."));
        f.back().echo = date_echo(app, "delivery", true, "sem prazo definido");
        f.push_back(toggle_field("milestones", "Propor marcos", true,
                                 "Distribui marcos de pesquisa até a entrega. As datas podem mudar."));
        f.push_back(toggle_field("versioned", "Registrar versões", History::available(),
                                 "Guarda o histórico em um repositório Git local. Nada sai desta máquina."));
    }

    int code() const override { return 1; }
    std::string title() const override { return "Novo projeto"; }

    void draw(Area a) override {
        const auto start = Date::parse(form_.value("start"), app.today());
        const auto delivery = Date::parse(form_.value("delivery"), app.today());
        const bool preview = a.h() >= 20 && delivery && start && *delivery > *start;
        FormPanel::draw(a.sub(0, 0, a.w(), a.h() - (preview ? 5 : 0)));
        if (!preview) return;
        ui::RulerModel m;
        m.start = *start;
        m.end = *delivery;
        m.today = app.today();
        const Nature* nature = &research_plan();
        if (nature && form_.value("milestones") == "sim") {
            for (const auto& [name, date] : suggested_milestones(*nature, *start, *delivery))
                m.marks.push_back({date, EntryKind::Milestone, std::string(name)});
        }
        m.marks.push_back({*delivery, EntryKind::Delivery, nature ? std::string(nature->delivery) : "Entrega"});
        const std::string aside = text::count(*delivery - *start, "dia", "dias") + ", " +
                                  text::count((*delivery - *start) / 7, "semana", "semanas");
        ui::section(a, 0, a.h() - 4, a.w(), "CRONOGRAMA PROPOSTO", aside);
        ui::ruler(a.sub(0, a.h() - 3, a.w(), 3), m);
    }

protected:
    std::string action() const override { return "Criar"; }

    void submit() override {
        Draft d;
        d.title = form_.value("title");
        if (d.title.empty()) {
            form_.fail("title", "obrigatório");
            return;
        }
        d.id = form_.value("id");
        if (!date("start", d.start) || !date("delivery", d.delivery)) return;
        if (d.delivery && d.start && *d.delivery < *d.start) {
            form_.fail("delivery", "anterior ao início");
            return;
        }
        d.area = form_.value("area");
        d.institution = form_.value("institution");
        d.department = form_.value("department");
        d.programme = form_.value("programme");
        d.advisor = form_.value("advisor");
        d.co_advisor = form_.value("co_advisor");
        d.question = form_.value("question");
        d.description = form_.value("description");
        d.keywords = form_.value("keywords");
        d.milestones = form_.value("milestones") == "sim";
        const Project p = fundacao::create(app.workspace(), d);
        if (form_.value("versioned") == "sim" && History::available()) {
            app.attempt([&] { History(app.workspace().project_path(p.id)).start(app.workspace().setting("author")); });
        }
        app.go(p.id);
        app.say(Tone::Done, "Projeto criado em " + files::shorten(app.workspace().project_path(p.id)) + ".");
    }
};

}  // namespace

Made new_project(App& app) { return std::make_unique<NewProject>(app); }

}  // namespace studium::panels
