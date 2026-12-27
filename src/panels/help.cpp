// STU090: generated from the panels and from the command registry, so it cannot be out of date. Opened from a
// screen, it is that screen's support: its keys first, grouped by what they do, and the commands of its module
// before the others. The footer of each screen shows only four keys (docs/DESIGN.md, 8.1); everything is here.
#include <algorithm>

#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/pager.hpp"
#include "ui/table.hpp"

namespace studium::panels {

namespace {

using Pairs = std::vector<std::pair<std::string, std::string>>;

std::string screen_code(int code) {
    char out[8];
    std::snprintf(out, sizeof out, "STU%03d", code);
    return out;
}
void heading(std::vector<ui::Line>& out, const std::string& title, int width) {
    if (!out.empty()) out.emplace_back();
    out.push_back({{text::clip(title, width), {Ink::Label, Ink::Canvas, kBold}},
                   {" " + text::repeat(glyphs().rule, std::max(0, width - text::width(title) - 1)), {Ink::Trace}}});
}
// A pair with no key is the title of a group: "IMPORTAR", "LER E ANOTAR".
void pairs(std::vector<ui::Line>& out, const Pairs& items, int width, int first) {
    bool opened = false;
    for (const auto& [name, meaning] : items) {
        if (name.empty()) {
            if (opened) out.emplace_back();
            out.push_back({{text::clip(meaning, width), {Ink::Label}}});
            opened = true;
            continue;
        }
        opened = true;
        const auto wrapped = text::wrap(meaning, std::max(8, width - first - 2));
        for (size_t i = 0; i < wrapped.size(); ++i)
            out.push_back({{text::pad(i == 0 ? name : "", first) + "  ", {Ink::Text}}, {wrapped[i], {Ink::Label}}});
    }
}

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
        if (k.is(Key::F1) || k.is(U'?')) {  // already the whole reference
            app.say(Tone::Info, "Esta é a referência completa. F3 volta à ajuda da tela.");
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
    void build(int left, int right) {
        keys_lines_.clear();
        commands_.clear();
        if (!keys_.empty()) {
            heading(keys_lines_, "NA TELA " + screen_code(from_), left);
            pairs(keys_lines_, keys_, left, 13);
        }
        heading(keys_lines_, "EM QUALQUER TELA", left);
        pairs(keys_lines_,
              {{":  M-x", "linha de comando"},
               {"M-n", "captura rápida Notae num projeto (fora de campos de edição)"},
               {"=160", "vai ao painel de código STU160"},
               {"j k  C-n C-p", "próxima linha, linha anterior"},
               {"← →", "nas tabelas, explica a coluna na linha de mensagem"},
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
        // The commands of what this screen shows first (the same as STU091), then the rest of its module.
        const std::vector<const Command*> screen = commands_of_screen(from_);
        const std::vector<std::string_view> own = command_groups(from_);
        const auto listed = [&](const Command& c) {
            return std::find(screen.begin(), screen.end(), &c) != screen.end();
        };
        const auto mine = [&](const Command& c) {
            const std::string_view group = command_group(c).empty() ? c.name : command_group(c);
            return listed(c) || std::find(own.begin(), own.end(), group) != own.end();
        };
        if (!screen.empty()) heading(commands_, "COMANDOS DESTA TELA", right);
        for (const Command* c : screen) entry(*c, right);
        bool any = !screen.empty(), module = false;
        for (const Command& c : commands()) {
            if (c.name.front() == '_' || c.scope == Scope::Shell || !mine(c) || listed(c)) continue;
            if (!module) heading(commands_, "COMANDOS DO MÓDULO", right);
            module = any = true;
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

// STU091: what F1 opens. The keys of the screen it came from, what its fields and columns mean, and only the
// commands of what it shows, each with its explanation; Enter takes one to the command line of that screen.
// F1 again opens the whole reference (STU090).
class ScreenHelp : public Panel {
public:
    ScreenHelp(App& a, int from, std::string from_title, Pairs keys, Pairs fields)
        : Panel(a), from_(from), from_title_(std::move(from_title)), keys_(std::move(keys)), fields_(std::move(fields)),
          commands_(commands_of_screen(from)) {
        // The name only: its arguments and options go on the message line, beside the whole explanation.
        int widest = 8;
        for (const Command* c : commands_) widest = std::max(widest, text::width(c->name));
        table_.columns = {{"Comando", std::min(widest, 38), false, 0}, {"O que faz", 0, false, 0, 20}};
        table_.empty = "Esta tela não tem comandos próprios. F1 abre a referência completa.";
        for (const Command* c : commands_)
            table_.rows.push_back(
                {{{std::string(c->name), Ink::Text}, {std::string(c->help), Ink::Label}}, std::string(c->name)});
        zone_ = commands_.empty() ? 0 : 1;
    }
    int code() const override { return 91; }
    std::string title() const override { return "Ajuda da tela " + screen_code(from_); }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Referência"}, {"F3", "q", "Voltar"}, {"Enter", "", "Preparar"}, {"Tab", "", "Zona"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "leva o comando à linha de comando da tela anterior; nada é executado antes do seu Enter"},
                {"Tab", "alterna entre teclas e campos, à esquerda ou acima, e comandos"},
                {"F1 ?", "abre a referência completa: todas as teclas e todos os comandos (STU090)"},
                {"F3 q", "volta à tela " + screen_code(from_)}};
    }
    std::string status() const override {
        return zone_ == 1 ? "COMANDOS " + table_.position() : "TECLAS " + pager_.position();
    }
    std::string help() const override {
        if (zone_ == 0)
            return "Teclas e campos de " + screen_code(from_) + ". Tab passa aos comandos; F1, a referência completa.";
        if (commands_.empty()) return "Esta tela não tem comandos próprios. F1 abre a referência completa (STU090).";
        const Command& c =
            *commands_[static_cast<size_t>(std::clamp(table_.cursor, 0, static_cast<int>(commands_.size()) - 1))];
        // The whole explanation, and the usage when it fits in the 76 columns of the message line (DESIGN 5.1).
        std::string said = std::string(c.help) + ".";
        const std::string usage =
            " Uso: " + std::string(c.name) + (c.arguments.empty() ? "" : " " + std::string(c.arguments));
        if (text::width(said + usage) <= 76) said += usage;
        return text::clip(said, 76);
    }
    void draw(Area a) override {
        const bool split = a.w() >= 110;
        const int left = split ? 46 : a.w();
        if (width_ != a.w()) {
            width_ = a.w();
            build(left);
        }
        const std::string count = text::count(commands_.size(), "comando", "comandos");
        if (split) {
            pager_.draw(a.sub(0, 0, left, a.h()));
            Area right = a.sub(left + 4, 0, a.w() - left - 4, a.h());
            ui::section(right, 0, 0, right.w(), "COMANDOS DESTA TELA", count, zone_ == 1);
            table_.draw(right.sub(0, 1, right.w(), right.h() - 1), zone_ == 1, [this](int row) { pick(row); });
            return;
        }
        const int info = std::clamp(static_cast<int>(pager_.lines.size()), 3, std::max(3, (a.h() - 3) / 2));
        pager_.draw(a.sub(0, 0, a.w(), info));
        ui::section(a, 0, info + 1, a.w(), "COMANDOS DESTA TELA", count, zone_ == 1);
        table_.draw(a.sub(0, info + 2, a.w(), a.h() - info - 2), zone_ == 1, [this](int row) { pick(row); });
    }
    bool key(const Key& k) override {
        if (k.is(Key::F1) || k.is(U'?')) {
            app.open(panels::help(app, from_, keys_));
            return true;
        }
        if (k.is(Key::Tab) || k.is(Key::BackTab)) {
            if (!commands_.empty()) zone_ = 1 - zone_;
            return true;
        }
        if (zone_ == 0) return pager_.handle(k);
        const auto outcome = table_.handle(k);
        if (outcome.activated) {
            prepare();
            return true;
        }
        return outcome.handled;
    }

private:
    void pick(int row) {
        zone_ = 1;
        table_.cursor = row;
    }
    void prepare() {
        if (commands_.empty()) return;
        const Command& c =
            *commands_[static_cast<size_t>(std::clamp(table_.cursor, 0, static_cast<int>(commands_.size()) - 1))];
        const std::string line = std::string(c.name) + " ";
        App& owner = app;  // back() retires this panel
        owner.back();
        owner.ask(line);
    }
    void build(int width) {
        pager_.lines.clear();
        heading(pager_.lines, "TECLAS DE " + text::upper(from_title_), width);
        if (keys_.empty())
            pager_.lines.push_back({{"Esta tela não declara teclas próprias.", {Ink::Muted}}});
        else
            pairs(pager_.lines, keys_, width, 13);
        if (!fields_.empty()) {
            heading(pager_.lines, "CAMPOS E COLUNAS", width);
            pairs(pager_.lines, fields_, width, 18);
        }
    }
    int from_;
    std::string from_title_;
    Pairs keys_, fields_;
    std::vector<const Command*> commands_;
    ui::Table table_;
    ui::Pager pager_;
    int zone_ = 1;
    int width_ = 0;
};

}  // namespace

Made help(App& app, int from_code, std::vector<std::pair<std::string, std::string>> keys) {
    return std::make_unique<Help>(app, from_code, std::move(keys));
}
Made screen_help(App& app, int from_code, std::string from_title, std::vector<std::pair<std::string, std::string>> keys,
                 std::vector<std::pair<std::string, std::string>> fields) {
    return std::make_unique<ScreenHelp>(app, from_code, std::move(from_title), std::move(keys), std::move(fields));
}

}  // namespace studium::panels
