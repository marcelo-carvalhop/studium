// Data entry panels: STU001 new project, STU020 settings, STU021 first run, STU103 project record,
// STU1m1 new document, STU161 and STU163 agenda entry.
#include <algorithm>
#include <set>

#include "app/editors.hpp"
#include "core/notae.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"

namespace studium::panels {

namespace {

using ui::Form;
using ui::FormField;

FormField text_field(std::string key, std::string label, int width, std::string help, std::string section = {}) {
    FormField f;
    f.key = std::move(key);
    f.label = std::move(label);
    f.width = width;
    f.help = std::move(help);
    f.section = std::move(section);
    return f;
}

FormField choice_field(std::string key, std::string label, int width, std::vector<std::pair<std::string, std::string>> options,
                       std::string help, std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), width, std::move(help), std::move(section));
    f.kind = FormField::Choice;
    f.options = std::move(options);
    return f;
}

FormField toggle_field(std::string key, std::string label, bool on, std::string help, std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), 5, std::move(help), std::move(section));
    f.kind = FormField::Toggle;
    f.option = on;
    return f;
}

std::vector<std::pair<std::string, std::string>> nature_options() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const Nature& n : natures()) out.emplace_back(n.key, n.label);
    return out;
}

std::vector<std::pair<std::string, std::string>> citation_options() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string_view s : kCitationStyles) out.emplace_back(s, s);
    return out;
}

// Shows how a typed date was understood, while it is typed.
std::function<std::pair<std::string, Ink>(const Form&)> date_echo(App& app, std::string key, bool countdown, std::string when_empty) {
    return [&app, key = std::move(key), countdown, when_empty = std::move(when_empty)](const Form& form) -> std::pair<std::string, Ink> {
        const std::string typed = form.value(key);
        if (typed.empty()) return {when_empty, Ink::Muted};
        const auto d = Date::parse(typed, app.today());
        if (!d) return {"data não reconhecida", Ink::Alert};
        std::string out = d->br() + ", " + std::string(weekday_name(d->weekday()));
        if (countdown) out += ", " + remaining(*d, app.today());
        return {out, Ink::Label};
    };
}

// Behaviour common to all forms.
class FormPanel : public Panel {
public:
    explicit FormPanel(App& a) : Panel(a) {}

    std::vector<KeyHint> hints() const override {
        return {{"F1", "", "Ajuda"}, {"Enter", "", "Avançar"}, {"Tab", "", "Próximo campo"}, {"Ctrl+S", "", action()}, {"Esc", "", "Cancelar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "avança; no último campo, grava"}, {"Tab  Shift+Tab", "próximo campo, campo anterior"}, {"← →", "muda a opção"},
                {"Ctrl+S", "grava de qualquer campo"}, {"Esc", "sai sem gravar"}, {"Ctrl+A Ctrl+E", "início e fim do campo"},
                {"Ctrl+W Ctrl+K", "apaga a palavra anterior; apaga até o fim"}};
    }
    std::string status() const override { return "CAMPO " + std::to_string(form_.current + 1) + "/" + std::to_string(form_.fields.size()); }
    std::string help() const override { return form_.help(); }
    bool typing() const override { return true; }

    void draw(Area a) override { form_.draw(a, [this](int i) { form_.current = i; }); }

    bool key(const Key& k) override {
        switch (form_.handle(k)) {
            case Form::Event::Handled: return true;
            case Form::Event::Cancel: app.back(); return true;
            case Form::Event::Submit:
                submit();
                // Narrow windows have no room beside the field; the message line always has.
                if (!form_.error().empty()) app.say(Tone::Error, form_.current_label() + ": " + form_.error() + ".");
                return true;
            case Form::Event::Ignored: return false;
        }
        return false;
    }

protected:
    virtual std::string action() const { return "Gravar"; }
    virtual void submit() = 0;

    // Reads a date field; false (with the reason beside it) when it cannot be understood.
    bool date(std::string_view key, std::optional<Date>& out) {
        const std::string typed = form_.value(key);
        if (typed.empty()) { out.reset(); return true; }
        out = Date::parse(typed, app.today());
        if (!out) form_.fail(key, "use 30/06/2027, 30 jun, +180d ou +26s");
        return out.has_value();
    }

    Form form_;
};

// ---------------------------------------------------------------- STU001

class NewProject : public FormPanel {
public:
    explicit NewProject(App& a) : FormPanel(a) {
        const Workspace& w = app.workspace();
        form_.label_width = 22;
        auto& f = form_.fields;
        f.push_back(text_field("title", "Título", 72, "Único campo obrigatório. O restante pode ser completado depois, na ficha.", "IDENTIFICAÇÃO"));
        f.push_back(text_field("id", "Identificador", 32, "Nome do diretório e do projeto nos comandos. Em branco, vem do título."));
        f.back().edit.limit = 64;
        f.back().echo = [](const Form& form) -> std::pair<std::string, Ink> {
            const std::string s = text::slug(form.value("title"));
            return {form.value("id").empty() && !s.empty() ? s : "", Ink::Muted};
        };
        f.push_back(choice_field("nature", "Natureza", 32, nature_options(), "Define o cronograma proposto e o nome da entrega final."));
        f.push_back(text_field("area", "Área", 48, "Área do conhecimento. Exemplo: Engenharia Eletrônica, redes veiculares."));
        f.push_back(text_field("institution", "Instituição", 60, "Universidade, instituto ou empresa a que o trabalho se vincula.", "VÍNCULO"));
        f.back().edit.set(w.setting("institution"));
        f.push_back(text_field("programme", "Curso ou programa", 60, "Curso de graduação, programa de pós-graduação ou linha de pesquisa."));
        f.back().edit.set(w.setting("programme"));
        f.push_back(text_field("advisor", "Orientação", 48, "Quem orienta o trabalho, com a titulação que deve constar nos documentos."));
        f.push_back(text_field("co_advisor", "Coorientação", 48, "Em branco quando não houver."));
        f.push_back(text_field("question", "Pergunta", 72, "O que a pesquisa pretende responder? Fica à vista na tela do projeto.", "PESQUISA"));
        f.push_back(text_field("description", "Resumo", 72, "Uma frase que descreva o trabalho para quem não o conhece."));
        f.push_back(text_field("keywords", "Palavras-chave", 60, "Separadas por vírgula ou ponto e vírgula."));
        f.push_back(choice_field("citation", "Citação", 16, citation_options(), "Norma usada nas citações e referências."));
        f.push_back(text_field("start", "Início", 16, "Aceita 21/12/2026, 21 dez, hoje, segunda.", "PRAZO E REGISTRO"));
        f.back().edit.set(app.today().br());
        f.back().echo = date_echo(app, "start", false, "hoje");
        f.push_back(text_field("delivery", "Entrega final", 16, "Aceita 30/06/2027, 30 jun, +180d, +26s (semanas), +6m (meses)."));
        f.back().echo = date_echo(app, "delivery", true, "sem prazo definido");
        f.push_back(toggle_field("milestones", "Propor marcos", true, "Distribui marcos até a entrega, conforme a natureza. As datas podem mudar."));
        f.push_back(toggle_field("versioned", "Registrar versões", History::available(), "Guarda o histórico em um repositório Git local. Nada sai desta máquina."));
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
        const Nature* nature = find_nature(form_.value("nature"));
        if (nature && form_.value("milestones") == "sim") {
            for (const auto& [name, date] : suggested_milestones(*nature, *start, *delivery)) m.marks.push_back({date, EntryKind::Milestone, std::string(name)});
        }
        m.marks.push_back({*delivery, EntryKind::Delivery, nature ? std::string(nature->delivery) : "Entrega"});
        const std::string aside = text::count(*delivery - *start, "dia", "dias") + ", " + text::count((*delivery - *start) / 7, "semana", "semanas");
        ui::section(a, 0, a.h() - 4, a.w(), "CRONOGRAMA PROPOSTO", aside);
        ui::ruler(a.sub(0, a.h() - 3, a.w(), 3), m);
    }

protected:
    std::string action() const override { return "Criar"; }

    void submit() override {
        Draft d;
        d.title = form_.value("title");
        if (d.title.empty()) { form_.fail("title", "obrigatório"); return; }
        d.id = form_.value("id");
        if (!date("start", d.start) || !date("delivery", d.delivery)) return;
        if (d.delivery && d.start && *d.delivery < *d.start) { form_.fail("delivery", "anterior ao início"); return; }
        d.nature = form_.value("nature");
        d.area = form_.value("area");
        d.institution = form_.value("institution");
        d.programme = form_.value("programme");
        d.advisor = form_.value("advisor");
        d.co_advisor = form_.value("co_advisor");
        d.question = form_.value("question");
        d.description = form_.value("description");
        d.keywords = form_.value("keywords");
        d.citation = form_.value("citation");
        d.milestones = form_.value("milestones") == "sim";
        const Project p = app.workspace().create(d);
        if (form_.value("versioned") == "sim" && History::available()) {
            app.attempt([&] { History(app.workspace().project_path(p.id)).start(app.workspace().setting("author")); });
        }
        app.go(p.id);
        app.say(Tone::Done, "Projeto criado em " + files::shorten(app.workspace().project_path(p.id)) + ".");
    }
};

// ---------------------------------------------------------------- STU103

class Record : public FormPanel {
public:
    explicit Record(App& a) : FormPanel(a) {
        const Project& p = app.session().project;
        form_.label_width = 22;
        auto& f = form_.fields;
        f.push_back(text_field("title", "Título", 72, "O identificador e o diretório não mudam quando o título muda.", "IDENTIFICAÇÃO"));
        f.push_back(choice_field("nature", "Natureza", 32, nature_options(), "Tipo de trabalho."));
        f.push_back(text_field("area", "Área", 48, "Área do conhecimento."));
        f.push_back(text_field("institution", "Instituição", 60, "Universidade, instituto ou empresa.", "VÍNCULO"));
        f.push_back(text_field("programme", "Curso ou programa", 60, "Curso, programa de pós-graduação ou linha de pesquisa."));
        f.push_back(text_field("advisor", "Orientação", 48, "Quem orienta o trabalho."));
        f.push_back(text_field("co_advisor", "Coorientação", 48, "Em branco quando não houver."));
        f.push_back(text_field("question", "Pergunta", 72, "O que esta pesquisa pretende responder?", "PESQUISA"));
        f.push_back(text_field("description", "Resumo", 72, "Uma frase que descreva o trabalho."));
        f.push_back(text_field("keywords", "Palavras-chave", 60, "Separadas por vírgula ou ponto e vírgula."));
        f.push_back(text_field("delivery", "Entrega final", 16, "A mesma data que aparece na agenda.", "PRAZO E NORMA"));
        f.back().echo = date_echo(app, "delivery", true, "sem prazo definido");
        f.push_back(choice_field("citation", "Citação", 16, citation_options(), "Norma usada nas citações e referências."));
        for (const auto& [key, value] : {std::pair<const char*, const std::string&>{"title", p.title}, {"nature", p.nature}, {"area", p.area},
                                         {"institution", p.institution}, {"programme", p.programme}, {"advisor", p.advisor}, {"co_advisor", p.co_advisor},
                                         {"question", p.question}, {"description", p.description}, {"keywords", p.keywords}, {"citation", p.citation}}) {
            form_.set(key, value);
        }
        if (const auto d = app.session().delivery()) form_.set("delivery", d->br());
    }

    int code() const override { return 103; }
    std::string title() const override { return "Ficha do projeto"; }

protected:
    void submit() override {
        std::optional<Date> delivery;
        if (form_.value("title").empty()) { form_.fail("title", "obrigatório"); return; }
        if (!date("delivery", delivery)) return;
        Project p = app.session().project;
        p.title = form_.value("title");
        p.nature = form_.value("nature");
        p.area = form_.value("area");
        p.institution = form_.value("institution");
        p.programme = form_.value("programme");
        p.advisor = form_.value("advisor");
        p.co_advisor = form_.value("co_advisor");
        p.question = form_.value("question");
        p.description = form_.value("description");
        p.keywords = form_.value("keywords");
        p.citation = form_.value("citation");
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

// ---------------------------------------------------------------- STU020, STU021

class Settings : public FormPanel {
public:
    Settings(App& a, bool first_run) : FormPanel(a), first_(first_run) {
        const Workspace& w = app.workspace();
        form_.label_width = 22;
        auto& f = form_.fields;
        f.push_back(text_field("author", "Autoria", 48, "Nome que assina os documentos novos.", "AUTORIA"));
        f.push_back(text_field("institution", "Instituição", 60, "Preenche os próximos projetos. Pode ser alterada em cada um."));
        f.push_back(text_field("programme", "Curso ou programa", 60, "Preenche os próximos projetos. Pode ser alterado em cada um."));
        f.push_back(text_field("editor", "Editor de texto", 32, "Exemplos: nvim, vim, emacs -nw. Em branco, vale o que for encontrado.", "EDIÇÃO"));
        f.back().echo = [](const Form& form) -> std::pair<std::string, Ink> {
            const std::string typed = form.value("editor");
            if (typed.empty()) return {"detecção automática", Ink::Muted};
            const std::string found = process::which(typed.substr(0, typed.find(' ')));
            return found.empty() ? std::pair{std::string("programa não encontrado"), Ink::Alert} : std::pair{found, Ink::Muted};
        };
        if (!first_) {
            f.push_back(choice_field("versoes", "Registro de versões", 16, {{"automatico", "automático"}, {"manual", "manual"}},
                                     "Automático: cada edição pelo Studium vira uma versão. Manual: só com F6."));
            f.push_back(choice_field("semana", "Início da semana", 16, {{"segunda", "segunda-feira"}, {"domingo", "domingo"}},
                                     "Primeira coluna do calendário. A numeração das semanas segue a ISO 8601.", "APRESENTAÇÃO"));
            f.push_back(choice_field("rodape", "Rodapé", 16, {{"funcao", "F1, F2, F3"}, {"letras", "letras"}},
                                     "Teclas mostradas no rodapé. As duas formas funcionam sempre."));
            f.push_back(choice_field("cor", "Cores", 16, {{"auto", "automático"}, {"24bit", "24 bits"}, {"256", "256 cores"}, {"16", "16 cores"}, {"mono", "monocromático"}},
                                     "Automático reconhece o terminal. A variável NO_COLOR também é respeitada."));
            f.push_back(choice_field("fundo", "Fundo", 16, {{"studium", "do Studium"}, {"terminal", "do terminal"}},
                                     "Do terminal: preserva a transparência e a cor de fundo que você já usa."));
            f.push_back(toggle_field("mouse", "Mouse", true, "Clique seleciona, a roda rola. Desligado, o mouse é só do terminal."));
        }
        for (const char* key : {"author", "institution", "programme", "editor", "versoes", "semana", "rodape", "cor", "fundo", "mouse"}) {
            if (const std::string v = w.setting(key); !v.empty()) form_.set(key, v);
        }
    }

    int code() const override { return first_ ? 21 : 20; }
    std::string title() const override { return first_ ? "Primeira configuração" : "Configurações"; }

    std::vector<KeyHint> hints() const override {
        if (!first_) return FormPanel::hints();
        return {{"Enter", "", "Avançar"}, {"Ctrl+S", "", "Iniciar"}, {"Esc", "", "Encerrar"}};
    }

    void draw(Area a) override {
        if (!first_) { FormPanel::draw(a); return; }
        a.put(0, 0, text::clip("O Studium organiza pesquisa, estudo e escrita em arquivos de texto, que continuam legíveis sem o programa.", a.w()), {Ink::Text});
        a.put(0, 1, "Eles ficarão em " + files::shorten(app.workspace().root()) + ".", {Ink::Label});
        FormPanel::draw(a.sub(0, 3, a.w(), a.h() - 3));
    }

protected:
    std::string action() const override { return first_ ? "Iniciar" : "Gravar"; }

    void submit() override {
        const std::string editor = form_.value("editor");
        if (!editor.empty()) Workspace::check_editor(editor);
        if (first_) app.workspace().init(form_.value("author"), editor);
        std::vector<std::pair<std::string, std::string>> values;
        for (const ui::FormField& f : form_.fields) values.emplace_back(f.key, form_.value(f.key));
        app.workspace().configure(values);
        if (first_) {
            app.start();
            app.say(Tone::Done, "Espaço de trabalho pronto. Tecle n para criar o primeiro projeto.");
            return;
        }
        app.execute("config define rodape " + form_.value("rodape"));  // applies the presentation at once
        app.back();
        app.say(Tone::Done, "Configurações gravadas. Mouse e símbolos valem a partir da próxima abertura.");
    }

private:
    bool first_;
};

// ---------------------------------------------------------------- STU1m1

class NewDocument : public FormPanel {
public:
    NewDocument(App& a, int module) : FormPanel(a), module_(module) {
        form_.label_width = 22;
        std::vector<std::pair<std::string, std::string>> options;
        const std::string_view name = kModules[static_cast<size_t>(module)].name;
        for (const Template& t : kTemplates) if (text::starts_with(t.folder, name)) options.emplace_back(t.key, t.label);
        for (const Template& t : kTemplates) if (!text::starts_with(t.folder, name)) options.emplace_back(t.key, t.label);
        form_.fields.push_back(text_field("title", "Título", 72, "O nome do arquivo é derivado do título.", "DOCUMENTO"));
        form_.fields.push_back(choice_field("kind", "Modelo", 34, std::move(options), "Os modelos são arquivos em Templates e podem ser editados."));
        form_.fields.back().echo = [](const Form& form) -> std::pair<std::string, Ink> {
            const Template* t = find_template(form.value("kind"));
            return {t ? "em " + std::string(t->folder) : "", Ink::Muted};
        };
        form_.fields.push_back(toggle_field("open", "Abrir no editor", true, "Abre o documento assim que ele for criado."));
        form_.set("kind", kModules[static_cast<size_t>(module)].document);
    }

    int code() const override { return 111 + module_ * 10; }
    std::string title() const override { return "Novo documento"; }

protected:
    std::string action() const override { return "Criar"; }

    void submit() override {
        if (form_.value("title").empty()) { form_.fail("title", "obrigatório"); return; }
        const Document d = app.workspace().new_document(app.session().id(), form_.value("title"), form_.value("kind"));
        const bool open = form_.value("open") == "sim";
        app.record(d.path.substr(0, d.path.find('/')) + ": novo documento, " + d.title, {d.path});
        app.replace(reader(app, d.path));
        app.say(Tone::Done, "Documento criado: " + d.path + ".");
        if (open) app.edit(d.path);
    }

private:
    int module_;
};

// ---------------------------------------------------------------- STU161, STU163

class EntryForm : public FormPanel {
public:
    EntryForm(App& a, std::optional<Entry> existing, Date date, std::string title) : FormPanel(a), existing_(std::move(existing)), day_(date) {
        form_.label_width = 22;
        auto& f = form_.fields;
        f.push_back(text_field("title", "Assunto", 56, "Aceita tudo em uma linha: Reunião com a orientação 23/12 14h", existing_ ? "ENTRADA" : "NOVA ENTRADA"));
        f.push_back(choice_field("kind", "Tipo", 16, {{"tarefa", "tarefa"}, {"reunião", "reunião"}, {"marco", "marco"}, {"nota", "nota"}, {"entrega", "entrega final"}},
                                 "Tarefas, reuniões e marcos se concluem. Uma nota só registra algo no dia."));
        f.push_back(text_field("date", "Data", 16, "Aceita 23/12, 23 dez, sexta, amanhã, +10d."));
        f.back().echo = date_echo(app, "date", true, "");
        f.push_back(text_field("time", "Hora", 8, "Opcional. Aceita 14:00, 14h, 14h30."));
        if (!existing_) f.push_back(text_field("note", "Observação", 56, "Uma linha. Para textos maiores, edite a agenda com e."));
        form_.set("date", date.br());
        form_.set("title", title);
        if (existing_) {
            form_.set("title", existing_->title);
            form_.set("kind", existing_->kind == EntryKind::Event ? "nota" : kind_label(existing_->kind));
            if (existing_->time) form_.set("time", format_time(*existing_->time));
        } else {
            follow_subject();
        }
    }

    bool key(const Key& k) override {
        const std::string field = form_.fields[static_cast<size_t>(form_.current)].key;
        const std::string before = form_.value(field);
        const bool handled = FormPanel::key(k);
        if (!existing_ && form_.value(field) != before) {
            if (field == "title") follow_subject();
            else by_hand_.insert(field);
        }
        return handled;
    }

    int code() const override { return existing_ ? 163 : 161; }
    std::string title() const override { return existing_ ? "Alterar agendamento" : "Novo agendamento"; }

    void draw(Area a) override {
        const bool side = a.w() >= 124;
        FormPanel::draw(a.sub(0, 0, side ? a.w() - ui::kCalendarWidth - 5 : a.w(), side ? a.h() : 6));
        const Date shown = Date::parse(form_.value("date"), app.today()).value_or(day_);
        auto model = calendar_model(app, shown, false);
        model.on_click = [this](Date d) { form_.set("date", d.br()); by_hand_.insert("date"); };
        const int first = side ? 0 : 7;
        const int stacked = side ? std::clamp((a.h() - first) / 9, 1, 3) : 1;
        const int across = side ? 1 : a.w() / (ui::kCalendarWidth + 4);
        for (int i = 0; i < std::max(stacked, across); ++i) {
            const Date month = shown.first_of_month().add_months(i);
            const int x = side ? a.w() - ui::kCalendarWidth : i * (ui::kCalendarWidth + 4);
            const int y = side ? first + i * 9 : first;
            ui::section(a, x, y, ui::kCalendarWidth, ui::calendar_title(month.year(), month.month()));
            model.year = month.year();
            model.month = month.month();
            ui::calendar(a.sub(x, y + 1, ui::kCalendarWidth, ui::kCalendarHeight), model);
        }
    }

protected:
    std::string action() const override { return existing_ ? "Gravar" : "Agendar"; }

    void submit() override {
        std::string subject = form_.value("title");
        std::optional<Date> when_date;
        if (!date("date", when_date)) return;
        std::optional<int> time;
        if (const std::string typed = form_.value("time"); !typed.empty()) {
            time = parse_time(typed);
            if (!time) { form_.fail("time", "use 14:00, 14h ou 14h30"); return; }
        }
        if (!existing_) {
            // What the subject said about date and time is in the fields now, unless the person changed them there.
            const QuickEntry quick = parse_quick_entry(subject, app.today());
            const bool used = (!quick.date || quick.date == when_date) && (!quick.time || quick.time == time);
            if (used && (quick.date || quick.time)) subject = quick.title;
        }
        if (subject.empty()) { form_.fail("title", "obrigatório"); return; }
        if (!when_date) { form_.fail("date", "obrigatório"); return; }
        const EntryKind kind = parse_kind(form_.value("kind")).value_or(EntryKind::Task);
        Agenda agenda(app.session().root);
        agenda.load();
        std::string message;
        std::string file(Agenda::kFile);
        if (existing_) {
            file = existing_->path;
            agenda.move(*existing_, *when_date, std::optional<std::optional<int>>(time));
            const std::vector<Entry> now = agenda.entries();
            const auto moved = std::find_if(now.begin(), now.end(), [&](const Entry& e) { return e.path == existing_->path && e.line == existing_->line; });
            if (moved != now.end() && (subject != existing_->title || (kind != existing_->kind && existing_->kind != EntryKind::Event))) agenda.rename(*moved, subject, kind);
            message = "Agenda: alterada, " + subject;
        } else {
            agenda.add({kind, subject, *when_date, time, form_.value("note")});
            message = "Agenda: " + std::string(kind_label(kind)) + ", " + subject + " (" + when_date->br() + ")";
        }
        std::vector<std::string> paths={file};
        if(existing_){auto events=notae::agenda_event(app.session().root,*existing_,"Agenda alterada: "+subject+" para "+when_date->br());paths.insert(paths.end(),events.begin(),events.end());}
        app.record(message, paths);
        app.back();
        app.say(Tone::Done, subject + ": " + when_date->br() + (time ? " às " + format_time(*time) : "") + ", " + relative(*when_date, app.today()) + ".");
    }

private:
    // While the subject is typed, the other fields show what was understood. One filled by hand is left alone.
    void follow_subject() {
        const QuickEntry quick = parse_quick_entry(form_.value("title"), app.today());
        if (!by_hand_.count("date")) form_.set("date", quick.date.value_or(day_).br());
        if (!by_hand_.count("time")) form_.set("time", quick.time ? format_time(*quick.time) : "");
        if (!by_hand_.count("kind")) form_.set("kind", kind_label(quick.kind));
    }

    std::optional<Entry> existing_;
    Date day_;
    std::set<std::string> by_hand_;
};

}  // namespace

Made new_project(App& app) { return std::make_unique<NewProject>(app); }
Made record(App& app) { return std::make_unique<Record>(app); }
Made settings(App& app, bool first_run) { return std::make_unique<Settings>(app, first_run); }
Made new_document(App& app, int module) { if(module==1)return note_form(app);if(module==2)return investigatio_new(app);if(module==3)return scriptorium_new(app);return std::make_unique<NewDocument>(app, module); }
Made entry(App& app, std::optional<Entry> existing, Date date, std::string title) {
    return std::make_unique<EntryForm>(app, std::move(existing), date, std::move(title));
}

}  // namespace studium::panels
