// STU090: generated from the panels and from the command registry, so it cannot be out of date. Opened from a
// screen, it is that screen's support: its keys first, grouped by what they do, and the commands of its module
// before the others. The footer of each screen shows only four keys (docs/DESIGN.md, 8.1); everything is here.
#include <algorithm>

#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/pager.hpp"

namespace studium::panels {

namespace {

using Pairs = std::vector<std::pair<std::string, std::string>>;

class Help : public Panel {
public:
    Help(App& a, int from, Pairs keys) : Panel(a), from_(from), keys_(std::move(keys)) {}

    int code() const override { return 90; }
    std::string title() const override { return "Ajuda"; }
    std::vector<KeyHint> hints() const override {
        return {{"F3", "q", "Voltar"}, {"F7", "", "Acima"}, {"F8", "", "Abaixo"}, {":", ":", "Comando"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"F7 F8", "navega pelo guia e registro de comandos"},
                {"F3", "volta à tela anterior"},
                {" :", "abre a linha de comando"}};
    }
    std::string status() const override { return "AJUDA " + pager_.position(); }
    std::string help() const override {
        return "Studium " + std::string(kVersion) + " " + std::string(kRelease) + ". No shell: studium ajuda";
    }

    void draw(Area a) override {
        const bool split = a.w() >= 110;
        const int left = split ? 46 : a.w();
        if (width_ != a.w()) {
            width_ = a.w();
            build(left, split ? a.w() - left - 4 : a.w());
            if (split) {
                pager_.lines = commands_;
            } else {
                pager_.lines = keys_lines_;
                pager_.lines.insert(pager_.lines.end(), commands_.begin(), commands_.end());
            }
        }
        if (split) {
            side_.lines = keys_lines_;  // both columns move together; the shorter one stops at its end
            side_.offset = pager_.offset;
            side_.draw(a.sub(0, 0, left, a.h()));
        }
        Area main = split ? a.sub(left + 4, 0, a.w() - left - 4, a.h()) : a;
        pager_.draw(main);
    }

    bool key(const Key& k) override { return pager_.handle(k); }

private:
    static void heading(std::vector<ui::Line>& out, const std::string& title, int width) {
        if (!out.empty()) out.emplace_back();
        out.push_back({{title, {Ink::Label, Ink::Canvas, kBold}},
                       {" " + text::repeat(glyphs().rule, width - text::width(title) - 1), {Ink::Trace}}});
    }
    // A pair with no key is the title of a group: "IMPORTAR", "LER E ANOTAR".
    static void pairs(std::vector<ui::Line>& out, const Pairs& items, int width, int first) {
        bool opened = false;
        for (const auto& [name, meaning] : items) {
            if (name.empty()) {
                if (opened) out.emplace_back();
                out.push_back({{text::clip(meaning, width), {Ink::Label}}});
                opened = true;
                continue;
            }
            opened = true;
            const auto wrapped = text::wrap(meaning, width - first - 2);
            for (size_t i = 0; i < wrapped.size(); ++i) {
                out.push_back({{text::pad(i == 0 ? name : "", first) + "  ", {Ink::Text}}, {wrapped[i], {Ink::Label}}});
            }
        }
    }

    void build(int left, int right) {
        keys_lines_.clear();
        commands_.clear();
        char code[8];
        std::snprintf(code, sizeof code, "STU%03d", from_);
        if (!keys_.empty()) {
            heading(keys_lines_, std::string("NA TELA ") + code, left);
            pairs(keys_lines_, keys_, left, 13);
        }
        heading(keys_lines_, "EM QUALQUER TELA", left);
        pairs(keys_lines_,
              {{":  M-x", "linha de comando"},
               {"M-n", "captura rápida Notae num projeto (fora de campos de edição)"},
               {"=160", "vai ao painel de código STU160"},
               {"j k  C-n C-p", "próxima linha, linha anterior"},
               {"F7 F8", "página acima, página abaixo"},
               {"/  F9", "busca no projeto"},
               {"0 a 7", "visão geral e módulos"},
               {"r", "lê os arquivos de novo"},
               {"q  Esc  C-g", "volta"},
               {"C-z", "suspende; fg retorna"}},
              left, 13);
        heading(keys_lines_, "SINAIS", left);
        for (const auto& [kind, meaning] : {std::pair{EntryKind::Delivery, "entrega final"},
                                            {EntryKind::Milestone, "marco do cronograma"},
                                            {EntryKind::Task, "tarefa, reunião ou evento"},
                                            {EntryKind::Note, "nota em uma data"}}) {
            keys_lines_.push_back({{std::string(ui::kind_glyph(kind)) + text::repeat(" ", 14), {ui::kind_ink(kind)}},
                                   {meaning, {Ink::Label}}});
        }
        keys_lines_.push_back({{std::string(glyphs().volume[0]) + std::string(glyphs().volume[3]) +
                                    std::string(glyphs().volume[7]) + text::repeat(" ", 12),
                                {Ink::Record}},
                               {"volume de mudanças registradas no dia", {Ink::Label}}});

        // The commands of the module of this screen first: the same actions as its keys, and the ones that have none.
        const std::vector<std::string_view> own = groups_of(from_);
        const auto mine = [&](const Command& c) {
            const std::string_view group = command_group(c).empty() ? c.name : command_group(c);
            return std::find(own.begin(), own.end(), group) != own.end();
        };
        bool any = false;
        for (const Command& c : commands()) {
            if (c.name.front() == '_' || c.scope == Scope::Shell || !mine(c)) continue;
            if (!any) heading(commands_, "COMANDOS DESTA TELA", right);
            any = true;
            entry(c, right);
        }
        heading(commands_, any ? "OUTROS COMANDOS" : "COMANDOS", right);
        std::string_view group = command_group(commands().front());
        for (const Command& c : commands()) {
            if (c.name.front() == '_' || c.scope == Scope::Shell || mine(c)) continue;
            if (command_group(c) != group) commands_.emplace_back();
            group = command_group(c);
            entry(c, right);
        }
        heading(commands_, "SOMENTE NO SHELL", right);
        for (const Command& c : commands())
            if (c.scope == Scope::Shell && c.name.front() != '_') entry(c, right);
    }

    // The command groups that belong to the screen a help was opened from.
    static std::vector<std::string_view> groups_of(int code) {
        if (code >= 110 && code < 120) return {"referencia", "referencias"};
        if (code >= 120 && code < 130) return {"notae", "nota", "indice"};
        if (code >= 130 && code < 140) return {"investigatio"};
        if (code >= 140 && code < 150) return {"scriptorium"};
        if (code >= 150 && code < 160) return {"memoria"};
        if (code >= 160 && code < 170) return {"agenda"};
        if (code >= 170 && code < 180) return {"praesentatio"};
        if (code >= 180 && code < 190) return {"versao"};
        if (code >= 100 && code < 110) return {"projeto", "agenda", "versao"};
        if (code >= 30 && code < 40) return {"diario"};
        if (code == 9) return {"lixeira"};
        if (code == 10) return {"tarefas", "recuperacao", "backup"};
        if (code == 27) return {"integridade", "backup", "recuperacao"};
        if (code == 8 || code == 0) return {"projeto", "copias", "lixeira", "recuperacao", "backup", "tarefas"};
        if (code >= 20 && code < 30) return {"config", "editor", "chave", "chaves", "espaco"};
        if (code == 190) return {"busca"};
        return {};
    }

    void entry(const Command& c, int width) {
        const std::string usage = std::string(c.name) + " " + std::string(c.arguments);
        const int first = width >= 80 ? 38 : 30;
        const std::string name = text::width(usage) > first ? text::clip(usage, first) : usage;
        const auto wrapped = text::wrap(c.help, width - first - 2);
        for (size_t i = 0; i < wrapped.size(); ++i) {
            const int used = static_cast<int>(c.name.size());
            if (i == 0) {
                const std::string rest = name.size() > c.name.size() ? name.substr(c.name.size()) : "";
                commands_.push_back({{std::string(c.name), {Ink::Text}},
                                     {text::pad(rest, first - used) + "  ", {Ink::Muted}},
                                     {wrapped[i], {Ink::Label}}});
            } else {
                commands_.push_back({{text::repeat(" ", first + 2), {}}, {wrapped[i], {Ink::Label}}});
            }
        }
    }

    int from_;
    Pairs keys_;
    int width_ = 0;
    std::vector<ui::Line> keys_lines_;
    std::vector<ui::Line> commands_;
    ui::Pager pager_;
    ui::Pager side_;
};

}  // namespace

Made help(App& app, int from_code, std::vector<std::pair<std::string, std::string>> keys) {
    return std::make_unique<Help>(app, from_code, std::move(keys));
}

}  // namespace studium::panels
