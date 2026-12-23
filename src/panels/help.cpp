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
        if (typing_) return {{"Enter", "", "Filtrar"}, {"Esc", "", "Cancelar"}};
        return {{"F3", "q", "Voltar"},
                {"b", "", "Filtrar"},
                {"F7", "", "Acima"},
                {"F8", "", "Abaixo"},
                {":", ":", "Comando"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"F7 F8", "navega pelo guia e registro de comandos"},
                {"b", "mostra só os comandos com uma palavra no nome, na descrição ou nas opções; Esc mostra todos"},
                {"F3", "volta à tela anterior"},
                {" :", "abre a linha de comando"}};
    }
    std::string status() const override { return typing_ ? "FILTRO" : "AJUDA " + pager_.position(); }
    std::string help() const override {
        if (typing_) return "Uma palavra dos comandos: ajuste, planilha, versão. Enter filtra, Esc cancela.";
        if (!filter_.empty())
            return "Comandos com “" + filter_ + "”: " + std::to_string(found_) + ". Esc mostra todos.";
        return "Studium " + std::string(kVersion) + " " + std::string(kRelease) + ". No shell: studium ajuda";
    }
    bool typing() const override { return typing_; }

    void draw(Area whole) override {
        Area a = whole;
        if (typing_ || !filter_.empty()) {
            ui::leader(whole, 0, 0, 16, "Filtro", typing_ ? Ink::Focus : Ink::Label);
            edit_.draw(whole, 18, 0, std::min(40, whole.w() - 18), typing_, typing_ ? Ink::Strong : Ink::Text);
            a = whole.sub(0, 2, whole.w(), whole.h() - 2);
        }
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

    bool key(const Key& k) override {
        if (typing_) {
            if (k.is(Key::Escape) || k.is(Key::F3) || k.with_ctrl('g')) {
                typing_ = false;
                edit_.set(filter_);
                return true;
            }
            if (k.is(Key::Enter)) {
                typing_ = false;
                filter_ = text::trim(edit_.text);
                width_ = 0;  // built again, with the filter
                pager_.offset = 0;
                return true;
            }
            return edit_.handle(k);
        }
        if (k.is(U'b')) {
            typing_ = true;
            edit_.set(filter_);
            return true;
        }
        if (k.is(Key::Escape) && !filter_.empty()) {
            filter_.clear();
            edit_.set("");
            width_ = 0;
            pager_.offset = 0;
            return true;
        }
        return pager_.handle(k);
    }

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

        // With a filter: only the commands that say the word, in their name, description or options (UX-005).
        if (!filter_.empty()) {
            const std::string wanted = text::plain(filter_);
            found_ = 0;
            heading(commands_, "COMANDOS COM “" + filter_ + "”", right);
            for (const Command& c : commands()) {
                if (c.name.front() == '_') continue;
                std::string said = text::plain(std::string(c.name) + " " + std::string(c.help));
                for (const Option& o : c.options) said += " " + text::plain(o.name) + " " + text::plain(o.help);
                if (said.find(wanted) == std::string::npos) continue;
                entry(c, right);
                ++found_;
            }
            if (!found_) commands_.push_back({{"Nenhum comando com “" + filter_ + "”.", {Ink::Muted}}});
            return;
        }
        // The commands of the module of this screen first: the same actions as its keys, and the ones that have none.
        const std::vector<std::string_view> own = command_groups(from_);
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
    ui::LineEdit edit_;
    bool typing_ = false;
    std::string filter_;
    int found_ = 0;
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
