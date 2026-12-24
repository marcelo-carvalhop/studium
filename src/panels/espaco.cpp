// STU025, the protection of the workspace: who can reach it, and what editors and interrupted work left in it.
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/espaco.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

// The state of a leftover in a word or two; the whole reason goes to the help line.
std::string state(const espaco::Leftover& l) {
    if (l.removable) return "removível";
    switch (l.kind) {
        case espaco::Kind::AutoSave:
        case espaco::Kind::Swap: return "a recuperar";
        case espaco::Kind::Link: return "não seguido";
        case espaco::Kind::Conflict: return "a comparar";
        default: return "em uso";
    }
}

std::string octal(unsigned mode) {
    char out[8];
    std::snprintf(out, sizeof out, "%04o", mode & 07777);
    return out;
}

class Protection : public Panel {
public:
    explicit Protection(App& a) : Panel(a) {
        table_.columns = {
            {"Tipo", 19, false, 1}, {"Caminho", 0, false, 0, 24}, {"Tamanho", 9, true, 3}, {"Situação", 11, false, 2}};
        table_.empty = "Nada sobrou: nem temporários, nem cópias de editores, nem vínculos.";
        refresh();
    }

    int code() const override { return 25; }
    std::string title() const override { return "Proteção do espaço"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"P", "", "Proteger"}, {"L", "", "Limpar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"P", "tira de outros usuários toda permissão dentro do espaço"},
                {"L", "remove temporários de processos encerrados e cópias de editores (Enter confirma)"},
                {"Sem login", "cada usuário do sistema tem o seu espaço; as permissões dele é que o protegem"},
                {"Arquivos novos", "o Studium cria tudo só para o dono (0600 e 0700), também o que os seus "
                                   "programas criam"},
                {"Cópia de editor", "arquivo~ e #arquivo#: o texto inteiro, que fica quando o documento sai"},
                {"Trocas e travas", "ficam: só o editor sabe se ainda servem (vim -r, M-x recover-this-file)"},
                {"Memória", "um erro grave não grava a memória do programa em disco; STUDIUM_DEPURA=1 permite"}};
    }
    std::string status() const override { return "PROTEÇÃO " + table_.position(); }
    std::string help() const override {
        if (!problem_.empty()) return problem_;
        if (report_.leftovers.empty())
            return report_.exposed() ? "A pasta do espaço está aberta a outros usuários: P a fecha."
                                     : "O espaço é só do dono, e nada sobrou do trabalho.";
        const espaco::Leftover& l = report_.leftovers[static_cast<size_t>(table_.cursor)];
        return l.path + ": " + l.note;
    }

    void refresh() override {
        problem_.clear();
        report_ = {};
        table_.rows.clear();
        try {
            report_ = espaco::survey(app.workspace());
        } catch (const Error& e) {
            problem_ = e.what();
        }
        for (const espaco::Leftover& l : report_.leftovers)
            table_.rows.push_back({{{std::string(espaco::label(l.kind)), l.removable ? Ink::Warn : Ink::Muted},
                                    {l.path, Ink::Link},
                                    {l.bytes ? text::size(l.bytes) : "", Ink::Muted},
                                    {state(l), l.removable ? Ink::Text : Ink::Muted}}});
        table_.clamp();
    }

    void draw(Area a) override {
        const espaco::Report& r = report_;
        const bool exposed = r.exposed();
        ui::field(a, 0, 0, 16, a.w(), "Espaço",
                  files::shorten(app.workspace().root()) + " " + std::string(glyphs().dot) + " " + octal(r.mode) +
                      (exposed ? (r.owner ? ", aberto a outros usuários" : ", de outro usuário") : ", só do dono"),
                  exposed ? Ink::Alert : Ink::Text);
        ui::field(a, 0, 1, 16, a.w(), "Conteúdo",
                  text::count(static_cast<long>(r.files), "arquivo", "arquivos") + " em " +
                      text::count(static_cast<long>(r.folders), "pasta", "pastas") + " " + std::string(glyphs().dot) +
                      " " + text::size(r.bytes),
                  Ink::Text);
        std::string open = r.open == 0 ? "todos só do dono"
                                       : text::count(static_cast<long>(r.open), "item aberto", "itens abertos") +
                                             " a outros" + (exposed ? "" : ", dentro da pasta fechada");
        ui::field(a, 0, 2, 16, a.w(), "Permissões", open, r.open && exposed ? Ink::Alert : Ink::Muted);
        ui::field(a, 0, 3, 16, a.w(), "Arquivos novos",
                  (r.mask & 077) == 077 ? "só do dono (máscara " + octal(r.mask) + ")"
                                        : "máscara " + octal(r.mask) + ": outros podem ler o que se criar",
                  (r.mask & 077) == 077 ? Ink::Muted : Ink::Warn);
        ui::field(a, 0, 4, 16, a.w(), "Memória",
                  r.cores ? "um erro grave gravaria a memória do programa em disco (STUDIUM_DEPURA)"
                          : "um erro grave não grava a memória do programa em disco",
                  r.cores ? Ink::Warn : Ink::Muted);
        const size_t removable = r.removable();
        ui::section(a, 0, 6, a.w(), "RESTOS",
                    r.leftovers.empty()
                        ? ""
                        : text::count(static_cast<long>(r.leftovers.size()), "item", "itens") +
                              (removable ? " " + std::string(glyphs().dot) + " " +
                                               text::count(static_cast<long>(removable), "removível", "removíveis")
                                         : ""),
                    true);
        table_.draw(a.sub(0, 7, a.w(), a.h() - 7), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(U'P')) {
            run_command(app, "espaco protege", {});
            refresh();
            return true;
        }
        if (k.is(U'L')) {
            if (report_.removable() == 0) {
                app.say(Tone::Info, "Nada a limpar: trocas do Vim, travas do Emacs e vínculos ficam.");
                return true;
            }
            app.ask("espaco limpa --confirmar");  // the command line shows what will run; Enter confirms
            return true;
        }
        return table_.handle(k).handled;
    }

private:
    espaco::Report report_;
    std::string problem_;
    ui::Table table_;
};

}  // namespace

Made protection(App& app) { return std::make_unique<Protection>(app); }

}  // namespace studium::panels
