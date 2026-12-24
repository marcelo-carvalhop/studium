// Data entry panels: STU001 new project, STU020 settings, STU021 first run, STU103 project record, STU108 the roles
// of a person, STU1m1 new document, STU161 and STU163 agenda entry.
#include <algorithm>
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
#include "core/origem.hpp"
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

FormField choice_field(std::string key, std::string label, int width,
                       std::vector<std::pair<std::string, std::string>> options, std::string help,
                       std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), width, std::move(help), std::move(section));
    f.kind = FormField::Choice;
    f.options = std::move(options);
    return f;
}

FormField fixed_field(std::string key, std::string label, std::string value, std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), 0, {}, std::move(section));
    f.kind = FormField::Fixed;
    f.edit.set(std::move(value));
    return f;
}

FormField toggle_field(std::string key, std::string label, bool on, std::string help, std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), 5, std::move(help), std::move(section));
    f.kind = FormField::Toggle;
    f.option = on;
    return f;
}

FormField action_of(std::string key, std::string label, std::string verb, std::string help, std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), 0, std::move(help), std::move(section));
    f.kind = FormField::Action;
    f.verb = std::move(verb);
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
std::function<std::pair<std::string, Ink>(const Form&)> date_echo(App& app, std::string key, bool countdown,
                                                                  std::string when_empty) {
    return [&app, key = std::move(key), countdown,
            when_empty = std::move(when_empty)](const Form& form) -> std::pair<std::string, Ink> {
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

    std::vector<KeyHint> hints() const override { return form_hints(action()); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("grava de qualquer campo");
    }
    std::string status() const override {
        // Fixed fields are read, not filled: the count is of what can be answered.
        int here = 0, total = 0;
        for (size_t i = 0; i < form_.fields.size(); ++i) {
            if (form_.fields[i].kind == ui::FormField::Fixed) continue;
            ++total;
            if (static_cast<int>(i) <= form_.current) ++here;
        }
        return "CAMPO " + std::to_string(std::max(here, 1)) + "/" + std::to_string(total);
    }
    std::string help() const override { return form_.help(); }
    bool typing() const override { return true; }

    void draw(Area a) override {
        form_.draw(a, [this](int i) { form_.current = i; });
    }

    bool key(const Key& k) override {
        switch (form_.handle(k)) {
            case Form::Event::Handled: return true;
            case Form::Event::Cancel: app.back(); return true;
            case Form::Event::Submit:
                submit();
                // Narrow windows have no room beside the field; the message line always has.
                if (!form_.error().empty()) app.say(Tone::Error, form_.current_label() + ": " + form_.error() + ".");
                return true;
            case Form::Event::Action: act(form_.current_key()); return true;
            case Form::Event::Ignored: return false;
        }
        return false;
    }

protected:
    virtual std::string action() const { return "Gravar"; }
    virtual void submit() = 0;
    virtual void act(const std::string&) {}  // Enter on an action field

    // Reads a date field; false (with the reason beside it) when it cannot be understood.
    bool date(std::string_view key, std::optional<Date>& out) {
        const std::string typed = form_.value(key);
        if (typed.empty()) {
            out.reset();
            return true;
        }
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
        f.push_back(choice_field("nature", "Natureza", 32, nature_options(),
                                 "Define o cronograma proposto e o nome da entrega final."));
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
        f.push_back(
            choice_field("citation", "Citação", 16, citation_options(), "Norma usada nas citações e referências."));
        f.push_back(text_field("start", "Início", 16, "Aceita 21/12/2026, 21 dez, hoje, segunda.", "PRAZO E REGISTRO"));
        f.back().edit.set(app.today().br());
        f.back().echo = date_echo(app, "start", false, "hoje");
        f.push_back(text_field("delivery", "Entrega final", 16,
                               "Aceita 30/06/2027, 30 jun, +180d, +26s (semanas), +6m (meses)."));
        f.back().echo = date_echo(app, "delivery", true, "sem prazo definido");
        f.push_back(toggle_field("milestones", "Propor marcos", true,
                                 "Distribui marcos até a entrega, conforme a natureza. As datas podem mudar."));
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
        const Nature* nature = find_nature(form_.value("nature"));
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
        d.nature = form_.value("nature");
        d.area = form_.value("area");
        d.institution = form_.value("institution");
        d.department = form_.value("department");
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
        f.push_back(choice_field("nature", "Natureza", 32, nature_options(), "Tipo de trabalho."));
        f.push_back(text_field("area", "Área", 48, "Área do conhecimento."));
        f.push_back(text_field("institution", "Instituição", 60, "Universidade, instituto ou empresa.", "VÍNCULO"));
        f.push_back(text_field("department", "Departamento", 60, "Departamento, faculdade ou centro. Opcional."));
        f.push_back(text_field("programme", "Curso", 60, "Curso de graduação ou programa de pós-graduação."));
        f.push_back(text_field("advisor", "Orientação", 48, "Quem orienta o trabalho."));
        f.push_back(text_field("co_advisor", "Coorientação", 48, "Em branco quando não houver."));
        f.push_back(text_field("question", "Pergunta", 72, "O que esta pesquisa pretende responder?", "PESQUISA"));
        f.push_back(text_field("description", "Resumo", 72, "Uma frase que descreva o trabalho."));
        f.push_back(text_field("keywords", "Palavras-chave", 60, "Separadas por vírgula ou ponto e vírgula."));
        f.push_back(
            text_field("delivery", "Entrega final", 16, "A mesma data que aparece na agenda.", "PRAZO E NORMA"));
        f.back().echo = date_echo(app, "delivery", true, "sem prazo definido");
        f.push_back(
            choice_field("citation", "Citação", 16, citation_options(), "Norma usada nas citações e referências."));
        for (const auto& [key, value] : {std::pair<const char*, const std::string&>{"title", p.title},
                                         {"nature", p.nature},
                                         {"area", p.area},
                                         {"institution", p.institution},
                                         {"department", p.department},
                                         {"programme", p.programme},
                                         {"advisor", p.advisor},
                                         {"co_advisor", p.co_advisor},
                                         {"question", p.question},
                                         {"description", p.description},
                                         {"keywords", p.keywords},
                                         {"citation", p.citation}}) {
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
        p.nature = form_.value("nature");
        p.area = form_.value("area");
        p.institution = form_.value("institution");
        p.department = form_.value("department");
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

// ---------------------------------------------------------------- STU108

// The fourteen roles of CRediT for one person, grouped as they are lived (idea and method, research, coordination,
// writing). Saving says the whole set, and the command records only what changed, as events of the origin.
class RolesOf : public FormPanel {
public:
    RolesOf(App& a, std::string person) : FormPanel(a), person_(std::move(person)) {
        form_.label_width = 28;
        origem::Origin o;
        app.attempt([&] { o = origem::read(app.workspace(), app.session().id()); });
        const std::vector<credito::Contribution> people = credito::contributions(o);
        if (person_.empty()) {  // =108: the person who uses Studium, when in the authorship, or the first one
            const std::string me = text::plain(app.workspace().setting("author"));
            for (const credito::Contribution& k : people)
                if (text::plain(k.person) == me) person_ = k.person;
            if (person_.empty() && !people.empty()) person_ = people.front().person;
        }
        std::vector<const credito::Role*> has;
        for (const credito::Contribution& k : people)
            if (k.person == person_) {
                has = k.roles;
                collaborator_ = k.standing == credito::Standing::Collaborator;
            }
        std::string_view last;
        for (const std::string_view group : {"IDEIA E MÉTODO", "PESQUISA", "COORDENAÇÃO", "ESCRITA"})
            for (const credito::Role& r : credito::roles())
                if (r.group == group) {
                    const bool on = std::find(has.begin(), has.end(), &r) != has.end();
                    form_.fields.push_back(toggle_field(std::string(r.id), std::string(r.label), on,
                                                        std::string(r.definition),
                                                        group == last ? std::string() : std::string(group)));
                    last = group;
                }
    }

    int code() const override { return 108; }
    std::string title() const override { return person_.empty() ? "Papéis de uma pessoa" : "Papéis de " + person_; }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("grava de qualquer campo",
                          {{"Espaço  s  n", "marca ou desmarca; a linha de baixo diz o que o papel quer dizer"},
                           {"CRediT", "uma pessoa pode ter vários papéis, e um papel, várias pessoas"},
                           {"Registro", "cada papel dado ou retirado fica na origem, com quem e quando"}});
    }

protected:
    void submit() override {
        if (person_.empty()) {
            app.say(Tone::Error, "Ninguém na autoria do projeto: acrescente uma coautoria primeiro.");
            return;
        }
        std::vector<std::string> words = {person_};
        for (const FormField& f : form_.fields)
            if (f.kind == FormField::Toggle && form_.value(f.key) == "sim")
                if (const credito::Role* r = credito::by_id(f.key)) words.emplace_back(r->key);
        std::map<std::string, std::string, std::less<>> options = {{"apenas", "sim"}};
        if (collaborator_) options["colaborador"] = "sim";
        if (run_command(app, "projeto papel", std::move(words), std::move(options))) app.back();
    }

private:
    std::string person_;
    bool collaborator_ = false;
};

// ---------------------------------------------------------------- STU020, STU021

class Settings : public FormPanel {
public:
    Settings(App& a, bool first_run) : FormPanel(a), first_(first_run) {
        form_.label_width = 22;
        if (first_) {
            first_fields();
        } else {
            all_fields();
            states();
        }
        for (const settings::Setting& s : settings::all()) {
            if (s.key == "chave") continue;  // a choice of its own, made in all_fields()
            if (const std::string v = app.workspace().setting(std::string(s.key)); !v.empty())
                form_.set(std::string(s.key), v);
        }
    }

    int code() const override { return first_ ? 21 : 20; }
    std::string title() const override { return first_ ? "Primeira configuração" : "Configuração geral"; }

    std::vector<KeyHint> hints() const override {
        if (!first_) return FormPanel::hints();
        return {{"Enter", "", "Avançar"}, {"Ctrl+S", "", "Iniciar"}, {"Esc", "", "Encerrar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        if (first_) return FormPanel::guide();
        return form_guide("grava de qualquer campo",
                          {{"Enter numa ação", "faz o que ela diz: cria a chave, abre a proteção, as cópias"},
                           {"Identidade", "o nome que assina documentos, versões e cópias; o e-mail do Unpaywall"},
                           {"Assinatura", "a chave SSH das cópias; sem ela, as cópias saem como antes, sem assinatura"},
                           {"Trabalho", "versões, calendário, revisão espaçada e transcrição, em todos os projetos"},
                           {"Espaço", "permissões, restos de editores e as cópias recebidas"},
                           {"Shell", "config mostra; config define <nome> <valor>"}});
    }

    void draw(Area a) override {
        if (!first_) {
            FormPanel::draw(a);
            return;
        }
        a.put(
            0, 0,
            text::clip(
                "O Studium organiza pesquisa, estudo e escrita em arquivos de texto, que continuam legíveis sem o programa.",
                a.w()),
            {Ink::Text});
        a.put(0, 1, "Eles ficarão em " + files::shorten(app.workspace().root()) + ".", {Ink::Label});
        FormPanel::draw(a.sub(0, 3, a.w(), a.h() - 3));
    }

    void refresh() override {
        if (!first_) states();
    }

protected:
    std::string action() const override { return first_ ? "Iniciar" : "Gravar"; }

    void submit() override {
        if (first_) {
            const std::string editor = form_.value("editor");
            if (!editor.empty()) Workspace::check_editor(editor);
            app.workspace().init(form_.value("author"), editor);
        }
        std::vector<std::pair<std::string, std::string>> values;
        for (const settings::Setting& s : settings::all()) {
            const std::string key(s.key);
            bool present = false;
            for (const FormField& f : form_.fields) present = present || f.key == key;
            if (!present) continue;
            try {
                values.emplace_back(key, settings::check(s, form_.value(key)));
            } catch (const Error& e) {
                form_.fail(key, e.what());
                return;
            }
        }
        app.workspace().configure(values);
        if (first_) {
            app.start();
            app.say(Tone::Done, "Espaço de trabalho pronto. Tecle n para criar o primeiro projeto.");
            return;
        }
        app.execute("config define rodape " + form_.value("rodape"));  // applies the presentation at once
        app.back();
        app.say(Tone::Done, "Configuração gravada. Mouse e símbolos valem a partir da próxima abertura.");
    }

    void act(const std::string& key) override {
        if (key == "nova-chave") {
            // ssh-keygen asks for the passphrase in the terminal, which the interface lends for that moment.
            if (run_command(app, "chave cria")) {
                chave_options();
                form_.set("chave", "");
                states();
            }
        } else if (key == "conhecidas") {
            app.go("chaves");
        } else if (key == "integracoes") {
            app.attempt([&] {
                std::vector<std::string> done;
                for (const editors::Status& e : editors::status())
                    if (!e.program.empty() && !e.current) {
                        editors::install(e.name);
                        done.push_back(e.name == "nvim" ? "Neovim" : e.name == "vim" ? "Vim" : "Emacs");
                    }
                app.say(Tone::Done, done.empty() ? "As integrações já estavam em dia."
                                                 : "Integração instalada: " + text::join(done, ", ") +
                                                       ". Nenhum arquivo seu de configuração foi tocado.");
            });
            states();
        } else if (key == "memoria") {
            run_command(app, "memoria ajusta");
            states();
        } else if (key == "protecao") {
            app.go("protecao");
        } else if (key == "copias") {
            app.go("copias");
        } else if (key == "lixeira-abre") {
            app.go("lixeira");
        }
    }

private:
    void field_of(std::string_view key) {
        const settings::Setting* s = settings::find(key);
        if (!s) return;
        const std::string section = section_ == s->section ? "" : std::string(s->section);
        section_ = std::string(s->section);
        if (s->kind == settings::Kind::Choice) {
            std::vector<std::pair<std::string, std::string>> options;
            for (const settings::Option& o : s->options) options.emplace_back(o.value, o.label);
            form_.fields.push_back(choice_field(std::string(s->key), std::string(s->label), s->width,
                                                std::move(options), std::string(s->help), section));
        } else if (s->kind == settings::Kind::Toggle) {
            form_.fields.push_back(
                toggle_field(std::string(s->key), std::string(s->label), true, std::string(s->help), section));
        } else {
            form_.fields.push_back(
                text_field(std::string(s->key), std::string(s->label), s->width, std::string(s->help), section));
        }
    }

    FormField& action_field(std::string key, std::string label, std::string verb, std::string help) {
        FormField f = text_field(std::move(key), std::move(label), 0, std::move(help));
        f.kind = FormField::Action;
        f.verb = std::move(verb);
        form_.fields.push_back(std::move(f));
        return form_.fields.back();
    }

    void editor_echo() {
        for (FormField& f : form_.fields)
            if (f.key == "editor")
                f.echo = [](const Form& form) -> std::pair<std::string, Ink> {
                    const std::string typed = form.value("editor");
                    if (typed.empty()) return {"detecção automática", Ink::Muted};
                    const std::string found = process::which(typed.substr(0, typed.find(' ')));
                    return found.empty() ? std::pair{std::string("programa não encontrado"), Ink::Alert}
                                         : std::pair{found, Ink::Muted};
                };
    }

    void first_fields() {
        for (const char* key : {"author", "institution", "department", "programme", "editor"}) field_of(key);
        form_.fields[0].section = "AUTORIA";
        for (FormField& f : form_.fields)
            if (f.key == "editor") f.section = "EDIÇÃO";
        editor_echo();
    }

    // Every setting of the table, and beside them the actions that change what is not a setting: the key, the
    // integrations, the parameters of Memoria, the protection of the workspace and the copies.
    void all_fields() {
        for (const char* key : {"author", "email", "institution", "department", "programme"}) field_of(key);
        field_of("chave");
        form_.fields.back().kind = FormField::Choice;
        form_.fields.back().width = 32;
        chave_options();
        const std::string chosen = assinatura::setting(app.workspace());
        form_.set("chave", chosen);
        form_.fields.back().echo = [this](const Form& form) -> std::pair<std::string, Ink> {
            const auto it = key_state_.find(form.value("chave"));
            if (it == key_state_.end()) return {"", Ink::Muted};
            return it->second;
        };
        action_field("nova-chave", "Chave do Studium", "cria",
                     "Uma chave Ed25519 só para o Studium; o ssh-keygen pede uma senha opcional.");
        action_field("conhecidas", "Chaves conhecidas", "lista", "A sua chave e as das cópias recebidas (STU026).");
        field_of("editor");
        editor_echo();
        action_field("integracoes", "Integrações", "instala", "Emacs, Vim e Neovim; nenhum arquivo seu é tocado.");
        for (const char* key : {"versoes", "compactacao", "historico", "sessao", "semana", "retencao", "lapsos",
                                "caderno", "consultas", "acesso-aberto"})
            field_of(key);
        action_field("memoria", "Parâmetros do FSRS", "ajusta",
                     "Ajusta a revisão espaçada às suas revisões, de todos os projetos.");
        for (const char* key : {"rodape", "cor", "contraste", "fundo", "simbolos", "mouse"}) field_of(key);
        FormField pasta = fixed_field("pasta", "Pasta", "", "ESPAÇO DE TRABALHO");
        form_.fields.push_back(std::move(pasta));
        action_field("protecao", "Proteção", "abre", "Permissões e restos de editores (STU025).");
        action_field("copias", "Cópias recebidas", "abre", "As cópias .studium que este espaço pode abrir (STU008).");
        section_ = "ESPAÇO DE TRABALHO";  // the heading is already above, with the folder
        field_of("lixeira");
        action_field("lixeira-abre", "Lixeira", "abre",
                     "Os projetos excluídos, que voltam ou se apagam de vez (STU009).");
    }

    // The keys found, with what each needs to sign: worked out here, so that draw() only reads it.
    void chave_options() {
        key_state_.clear();
        std::vector<std::pair<std::string, std::string>> options;
        std::vector<assinatura::Key> found;
        app.attempt([&] { found = assinatura::candidates(); });
        const std::string dot = " " + std::string(glyphs().dot) + " ";
        const std::string lack = assinatura::missing();
        options.emplace_back("", found.empty() ? "automática: nenhuma encontrada"
                                               : "automática: " + files::name(found.front().path));
        for (assinatura::Key& k : found) {
            assinatura::probe(k);
            options.emplace_back(k.path, files::name(k.path));
            const std::pair<std::string, Ink> echo =
                lack.empty() ? std::pair<std::string, Ink>{assinatura::short_fingerprint(k.pub.fingerprint()) + dot +
                                                               assinatura::state(k),
                                                           Ink::Muted}
                             : std::pair<std::string, Ink>{lack + ": cópias sem assinatura", Ink::Warn};
            key_state_[k.path] = echo;
            if (&k == &found.front()) key_state_[""] = echo;
        }
        if (found.empty())
            key_state_[""] = {
                lack.empty() ? "cópias sem assinatura; crie uma abaixo" : lack + ": cópias sem assinatura", Ink::Muted};
        options.emplace_back("nenhuma", "nenhuma");
        key_state_["nenhuma"] = {"as cópias saem sem assinatura", Ink::Muted};
        // A path chosen before and gone stays visible, so that it is not replaced in silence.
        const std::string chosen = assinatura::setting(app.workspace());
        bool listed = false;
        for (const auto& [value, label] : options) listed = listed || value == chosen;
        // A key chosen outside the folder searched (chave usa <caminho>) is still there: it is described, not
        // called gone.
        if (!listed) {
            options.emplace_back(chosen, files::shorten(chosen));
            key_state_[chosen] = {"não está mais lá", Ink::Alert};
            try {
                if (std::optional<assinatura::Key> k = assinatura::chosen(app.workspace())) {
                    assinatura::probe(*k);
                    key_state_[chosen] = {lack.empty() ? assinatura::short_fingerprint(k->pub.fingerprint()) + dot +
                                                             assinatura::state(*k)
                                                       : lack + ": cópias sem assinatura",
                                          lack.empty() ? Ink::Muted : Ink::Warn};
                }
            } catch (const Error&) {}
        }
        for (FormField& f : form_.fields)
            if (f.key == "chave") f.options = std::move(options);
    }

    void set_state(std::string_view key, std::string text, Ink ink = Ink::Text) {
        for (FormField& f : form_.fields)
            if (f.key == key) {
                f.edit.set(std::move(text));
                f.ink = ink;
            }
    }

    // The states beside the actions. They read files and run nothing that takes long.
    void states() {
        const Workspace& w = app.workspace();
        const std::string own = files::join(assinatura::folder(), std::string(assinatura::kOwnName));
        for (FormField& f : form_.fields)
            if (f.key == "nova-chave") {
                const bool exists = files::exists(own);
                f.kind = exists ? FormField::Fixed : FormField::Action;
                f.edit.set(files::name(own) + (exists ? ", já criada" : ", ainda não existe") + " em " +
                           files::shorten(assinatura::folder()));
                f.ink = Ink::Muted;
            }
        app.attempt([&] {
            const std::vector<assinatura::Known> known = assinatura::known(w);
            std::vector<std::string> names;
            for (const assinatura::Known& k : known)
                if (std::find(names.begin(), names.end(), k.name) == names.end()) names.push_back(k.name);
            set_state("conhecidas",
                      known.empty() ? "nenhuma ainda"
                                    : text::count(static_cast<long>(known.size()), "chave", "chaves") + ": " +
                                          text::join(names, ", "),
                      known.empty() ? Ink::Muted : Ink::Text);
        });
        std::vector<std::string> editors_state;
        bool missing = false;
        for (const editors::Status& e : editors::status()) {
            const std::string name = e.name == "nvim" ? "Neovim" : e.name == "vim" ? "Vim" : "Emacs";
            if (e.program.empty()) continue;
            editors_state.push_back(name + (e.current ? " em dia" : e.installed ? " a atualizar" : " sem integração"));
            missing = missing || !e.current;
        }
        set_state("integracoes", editors_state.empty() ? "nenhum editor encontrado" : text::join(editors_state, ", "),
                  missing ? Ink::Warn : Ink::Muted);
        const memoria::Parameters p = memoria::parameters(w.root());
        set_state("memoria",
                  p.fitted ? "ajustados em " + date_text_of(p.date) + ", com " +
                                 text::count(p.reviews, "revisão", "revisões")
                           : "os publicados do FSRS-6, até haver revisões para ajustar",
                  Ink::Muted);
        app.attempt([&] {
            const espaco::Report r = espaco::survey(w);
            const std::string mode = r.exposed() ? "aberta a outros usuários" : "só do dono";
            set_state("pasta", files::shorten(w.root()) + " " + std::string(glyphs().dot) + " " + mode,
                      r.exposed() ? Ink::Alert : Ink::Text);
            const size_t removable = r.removable();
            set_state("protecao",
                      removable ? text::count(static_cast<long>(removable), "resto removível", "restos removíveis")
                                : std::string("nada a limpar"),
                      removable ? Ink::Warn : Ink::Muted);
        });
        app.attempt([&] {
            const std::vector<lixeira::Entry> trashed = lixeira::entries(w);
            std::uintmax_t bytes = 0;
            for (const lixeira::Entry& e : trashed) bytes += e.bytes;
            set_state("lixeira-abre",
                      trashed.empty() ? std::string("vazia")
                                      : text::count(static_cast<long>(trashed.size()), "projeto", "projetos") + ", " +
                                            text::size(bytes),
                      trashed.empty() ? Ink::Muted : Ink::Text);
        });
        app.attempt([&] {
            const size_t n = copia::received(w).size();
            set_state("copias",
                      files::shorten(copia::folder(w)) + " " + std::string(glyphs().dot) + " " +
                          (n ? text::count(static_cast<long>(n), "cópia", "cópias") : std::string("nenhuma")),
                      Ink::Muted);
        });
    }

    static std::string date_text_of(const std::string& iso) {
        const auto d = Date::parse(iso.substr(0, std::min<size_t>(iso.size(), 10)), Date{0});
        return d ? d->br() : iso;
    }

    bool first_;
    std::string section_;
    std::map<std::string, std::pair<std::string, Ink>> key_state_;
};

// ---------------------------------------------------------------- STU1m1

class NewDocument : public FormPanel {
public:
    NewDocument(App& a, int module) : FormPanel(a), module_(module) {
        form_.label_width = 22;
        std::vector<std::pair<std::string, std::string>> options;
        const std::string_view name = kModules[static_cast<size_t>(module)].name;
        for (const Template& t : kTemplates)
            if (text::starts_with(t.folder, name)) options.emplace_back(t.key, t.label);
        for (const Template& t : kTemplates)
            if (!text::starts_with(t.folder, name)) options.emplace_back(t.key, t.label);
        form_.fields.push_back(
            text_field("title", "Título", 72, "O nome do arquivo é derivado do título.", "DOCUMENTO"));
        form_.fields.push_back(choice_field("kind", "Modelo", 34, std::move(options),
                                            "Os modelos são arquivos em Templates e podem ser editados."));
        form_.fields.back().echo = [](const Form& form) -> std::pair<std::string, Ink> {
            const Template* t = find_template(form.value("kind"));
            return {t ? "em " + std::string(t->folder) : "", Ink::Muted};
        };
        form_.fields.push_back(
            toggle_field("open", "Abrir no editor", true, "Abre o documento assim que ele for criado."));
        form_.set("kind", kModules[static_cast<size_t>(module)].document);
    }

    int code() const override { return 111 + module_ * 10; }
    std::string title() const override { return "Novo documento"; }

protected:
    std::string action() const override { return "Criar"; }

    void submit() override {
        if (form_.value("title").empty()) {
            form_.fail("title", "obrigatório");
            return;
        }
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
    EntryForm(App& a, std::optional<Entry> existing, Date date, std::string title)
        : FormPanel(a), existing_(std::move(existing)), day_(date) {
        form_.label_width = 22;
        auto& f = form_.fields;
        f.push_back(text_field("title", "Assunto", 56, "Aceita tudo em uma linha: Reunião com a orientação 23/12 14h",
                               existing_ ? "ENTRADA" : "NOVA ENTRADA"));
        f.push_back(choice_field("kind", "Tipo", 16,
                                 {{"tarefa", "tarefa"},
                                  {"reunião", "reunião"},
                                  {"marco", "marco"},
                                  {"nota", "nota"},
                                  {"entrega", "entrega final"}},
                                 "Tarefas, reuniões e marcos se concluem. Uma nota só registra algo no dia."));
        f.push_back(text_field("date", "Data", 16, "Aceita 23/12, 23 dez, sexta, amanhã, +10d."));
        f.back().echo = date_echo(app, "date", true, "");
        f.push_back(text_field("time", "Hora", 8, "Opcional. Aceita 14:00, 14h, 14h30."));
        if (!existing_)
            f.push_back(text_field("note", "Observação", 56, "Uma linha. Para textos maiores, edite a agenda com e."));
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
            if (field == "title")
                follow_subject();
            else
                by_hand_.insert(field);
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
        model.on_click = [this](Date d) {
            form_.set("date", d.br());
            by_hand_.insert("date");
        };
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
            if (!time) {
                form_.fail("time", "use 14:00, 14h ou 14h30");
                return;
            }
        }
        if (!existing_) {
            // What the subject said about date and time is in the fields now, unless the person changed them there.
            const QuickEntry quick = parse_quick_entry(subject, app.today());
            const bool used = (!quick.date || quick.date == when_date) && (!quick.time || quick.time == time);
            if (used && (quick.date || quick.time)) subject = quick.title;
        }
        if (subject.empty()) {
            form_.fail("title", "obrigatório");
            return;
        }
        if (!when_date) {
            form_.fail("date", "obrigatório");
            return;
        }
        const EntryKind kind = parse_kind(form_.value("kind")).value_or(EntryKind::Task);
        Agenda agenda(app.session().root);
        agenda.load();
        std::string message;
        std::string file(Agenda::kFile);
        if (existing_) {
            file = existing_->path;
            agenda.move(*existing_, *when_date, std::optional<std::optional<int>>(time));
            const std::vector<Entry> now = agenda.entries();
            const auto moved = std::find_if(now.begin(), now.end(), [&](const Entry& e) {
                return e.path == existing_->path && e.line == existing_->line;
            });
            if (moved != now.end() &&
                (subject != existing_->title || (kind != existing_->kind && existing_->kind != EntryKind::Event)))
                agenda.rename(*moved, subject, kind);
            message = "Agenda: alterada, " + subject;
        } else {
            agenda.add({kind, subject, *when_date, time, form_.value("note")});
            message = "Agenda: " + std::string(kind_label(kind)) + ", " + subject + " (" + when_date->br() + ")";
        }
        std::vector<std::string> paths = {file};
        if (existing_) {
            auto events = notae::agenda_event(app.session().root, *existing_,
                                              "Agenda alterada: " + subject + " para " + when_date->br());
            paths.insert(paths.end(), events.begin(), events.end());
        }
        app.record(message, paths);
        app.back();
        app.say(Tone::Done, subject + ": " + when_date->br() + (time ? " às " + format_time(*time) : "") + ", " +
                                relative(*when_date, app.today()) + ".");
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
Made roles_of(App& app, std::string person) { return std::make_unique<RolesOf>(app, std::move(person)); }
Made settings(App& app, bool first_run) { return std::make_unique<Settings>(app, first_run); }
Made new_document(App& app, int module) {
    if (module == 1) return note_form(app);
    if (module == 2) return investigatio_new(app);
    if (module == 3) return scriptorium_new(app);
    return std::make_unique<NewDocument>(app, module);
}
Made entry(App& app, std::optional<Entry> existing, Date date, std::string title) {
    return std::make_unique<EntryForm>(app, std::move(existing), date, std::move(title));
}

}  // namespace studium::panels
