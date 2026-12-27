// STU117 — local, read-only audit of the project's bibliographic records.
#include "base/text.hpp"
#include "core/bibliotheca.hpp"
#include "core/notae.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {
namespace {
class AuditPanel : public Panel {
public:
    explicit AuditPanel(App& a) : Panel(a) {
        table_.columns = {{"Chave", 18, false, 2}, {"Categoria", 13, false, 1}, {"Constatação", 0, false, 0, 25}};
        table_.empty = "Nenhuma constatação nas verificações realizadas.";
        refresh();
    }
    int code() const override { return 117; }
    std::string title() const override { return "Auditoria bibliográfica"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},   {"F3", "q", "Voltar"}, {"Enter", "", "Abrir"},
                {"r", "", "Atualizar"}, {"F7", "", "Acima"},   {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {
            {"Enter", "abre a ficha ou o manuscrito associado à constatação"},
            {"r", "repete a auditoria local, sem alterar registros"},
            {"Fontes", "verifica ausência de arquivo; não avalia qualidade acadêmica"},
            {"Metadados", "indica campos a conferir conforme o tipo documental"},
            {"Duplicatas", "aponta candidatos; nenhum registro é mesclado ou retirado"},
            {"Citações",
             "reconhece chaves [@chave], [cite:@chave] e comandos LaTeX comuns em Org, Markdown e TeX (até 2 MiB por documento)"},
            {"Uso",
             "sem citação reconhecida não significa referência desnecessária; macros e citações narrativas não são interpretadas"},
            {"F3", "volta à tela anterior"}};
    }
    std::string status() const override { return "AUDITORIA " + table_.position(); }
    std::string help() const override {
        return audit_.issues.empty() ? "r repete as verificações locais."
                                     : text::clip(audit_.issues[static_cast<size_t>(table_.cursor)].detail, 76);
    }
    void refresh() override {
        const std::string& project = app.session().id();
        audit_ = bib::audit(app.workspace(), project, notae::broken_anchors(app.workspace(), project));
        table_.rows.clear();
        for (auto& i : audit_.issues) {
            table_.rows.push_back({{{i.key, Ink::Cite},
                                    {i.category, i.category == "Uso" ? Ink::Label : Ink::Warn},
                                    {i.detail, Ink::Text}}});
        }
        table_.clamp();
    }
    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "Verificados",
                  text::count(audit_.documents, "documento", "documentos") + ", " +
                      text::count(audit_.citations, "citação", "citações") + (audit_.complete ? "" : " (parcial)"));
        ui::section(a, 0, 2, a.w(), "CONSTATAÇÕES", text::count(audit_.issues.size(), "registro", "registros"), true);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }
    bool key(const Key& k) override {
        if (k.is(U'r')) {
            refresh();
            return true;
        }
        auto result = table_.handle(k);
        if (result.activated && !audit_.issues.empty()) {
            const auto item = audit_.issues[static_cast<size_t>(table_.cursor)];
            app.attempt([&] {
                if (item.has_reference)
                    app.open(bib_detail(app, item.key));
                else if (!item.document.empty())
                    app.open(reader(app, item.document));
            });
        }
        return result.handled;
    }

private:
    bib::Audit audit_;
    ui::Table table_;
};
}  // namespace
Made bib_audit(App& app) { return std::make_unique<AuditPanel>(app); }
}  // namespace studium::panels
