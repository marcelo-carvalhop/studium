// STU102: who did what in the project, by the taxonomy CRediT, and the statement of contributions that journals
// ask for. Optional: the screen says how to begin and asks for nothing. Each role given or taken is an event of the
// origin of the project (core/credito); the roles of one person are marked on STU108.
#include <algorithm>

#include "base/text.hpp"
#include "core/credito.hpp"
#include "core/origem.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include <map>
#include <set>
#include "app/editors.hpp"
#include "core/assinatura.hpp"
#include "core/copia.hpp"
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

class Contributions : public Panel {
public:
    explicit Contributions(App& a) : Panel(a) {
        table_.columns = {{"Pessoa", 28, false, 0}, {"Na autoria", 16, false, 2}, {"Papéis", 0, false, 0, 20}};
        table_.empty = "Ninguém na autoria do projeto. n registra quem colaborou.";
        refresh();
    }

    int code() const override { return 102; }
    std::string title() const override { return "Contribuições"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},
                {"F3", "q", "Voltar"},
                {"Enter", "", "Papéis"},
                {"i", "", english_ ? "Português" : "Inglês"},
                {"n", "", "Colaboração"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"CRediT", "14 papéis que dizem o que cada pessoa fez (ANSI/NISO Z39.104-2022)"},
                {"Quando", "se a revista pede a declaração de contribuição; sozinho, não precisa"},
                {"Enter", "marca os papéis da pessoa; cada mudança fica na origem do projeto"},
                {"i", "a declaração em inglês, com os nomes do CRediT, ou em português"},
                {"n", "alguém que colaborou sem estar na autoria (--colaborador)"},
                {"Shell", "projeto papeis --declaracao [--ingles]; projeto papeis --lista"}};
    }
    std::string status() const override { return "PESSOAS " + table_.position(); }
    std::string help() const override {
        if (people_.empty()) return "";
        const credito::Contribution& k = people_[static_cast<size_t>(table_.cursor)];
        return k.roles.empty() ? "Enter marca os papéis de " + k.person + "; nenhum é obrigatório."
                               : k.person + ": " + text::count(static_cast<long>(k.roles.size()), "papel", "papéis") +
                                     ". Enter altera.";
    }

    void refresh() override {
        people_.clear();
        statement_[0].clear();
        statement_[1].clear();
        app.attempt([&] {
            const origem::Origin o = origem::read(app.workspace(), app.session().id());
            people_ = credito::contributions(o);
            statement_[0] = credito::statement(o, false);
            statement_[1] = credito::statement(o, true);
        });
        table_.rows.clear();
        for (const credito::Contribution& k : people_) {
            std::vector<std::string> labels;
            for (const credito::Role* r : k.roles) labels.emplace_back(r->label);
            table_.rows.push_back(
                {{{k.person, Ink::Text},
                  {std::string(credito::standing_label(k.standing)), Ink::Label},
                  labels.empty() ? ui::Value{"nenhum", Ink::Muted} : ui::Value{text::join(labels, ", "), Ink::Text}}});
        }
        table_.clamp();
    }

    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "Taxonomia", "CRediT, 14 papéis " + std::string(glyphs().dot) + " opcional",
                  Ink::Muted);
        const std::string& text = statement_[english_ ? 1 : 0];
        const std::vector<std::string> lines =
            text.empty() ? text::wrap("Nenhum papel registrado. É opcional: Enter numa pessoa marca os papéis dela.",
                                      std::min(a.w(), ui::kReadingWidth))
                         : text::wrap(text, std::min(a.w(), ui::kReadingWidth));
        // The table takes what it needs, and the statement stays whole below it while the window allows.
        const int wanted = static_cast<int>(people_.size()) + 1;
        const int room = a.h() - 3 - 2 - static_cast<int>(lines.size());
        const int rows = std::max(2, std::min(wanted, room));
        ui::section(a, 0, 2, a.w(), "PESSOAS", text::count(static_cast<long>(people_.size()), "pessoa", "pessoas"),
                    true);
        table_.draw(a.sub(0, 3, a.w(), rows), true, [this](int row) { table_.cursor = row; });
        const int y = 3 + rows + 1;
        ui::section(a, 0, y, a.w(), "DECLARAÇÃO", english_ ? "em inglês" : "em português");
        for (size_t i = 0; i < lines.size() && y + 1 + static_cast<int>(i) < a.h(); ++i)
            a.put(0, y + 1 + static_cast<int>(i), lines[i], {text.empty() ? Ink::Muted : Ink::Text});
    }

    bool key(const Key& k) override {
        if (k.is(U'i')) {  // not t, which is Hoje on every screen (docs/DESIGN.md, 8.1)
            english_ = !english_;
            return true;
        }
        if (k.is(U'n')) {
            app.ask("projeto papel --colaborador ");
            return true;
        }
        const auto r = table_.handle(k);
        if (r.activated && table_.cursor >= 0 && table_.cursor < static_cast<int>(people_.size()))
            app.open(roles_of(app, people_[static_cast<size_t>(table_.cursor)].person));
        return r.handled;
    }

private:
    std::vector<credito::Contribution> people_;
    std::string statement_[2];  // in Portuguese, in English
    bool english_ = false;
    ui::Table table_;
};

}  // namespace

Made contributions(App& app) { return std::make_unique<Contributions>(app); }

}  // namespace studium::panels

namespace studium::panels {

namespace {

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

}  // namespace

Made roles_of(App& app, std::string person) { return std::make_unique<RolesOf>(app, std::move(person)); }

}  // namespace studium::panels
