// STU102: who did what in the project, by the taxonomy CRediT, and the statement of contributions that journals
// ask for. Optional: the screen says how to begin and asks for nothing. Each role given or taken is an event of the
// origin of the project (core/credito); the roles of one person are marked on STU108.
#include <algorithm>

#include "base/text.hpp"
#include "core/credito.hpp"
#include "core/origem.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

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
