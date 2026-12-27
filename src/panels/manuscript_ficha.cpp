// The ficha of a work: its export (STU146), its editorial form (STU149) and its authors with their affiliations
// (STU148).
#include "panels/panels.hpp"
#include "panels/common.hpp"
#include "core/scriptorium.hpp"
#include "core/dicionario.hpp"
#include "core/edicoes.hpp"
#include "core/exemplaria.hpp"
#include "core/genres.hpp"
#include "core/origem.hpp"
#include "core/bibliotheca.hpp"
#include "core/perfis.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "base/files.hpp"
#include "ui/form.hpp"
#include <algorithm>
#include <map>
#include <set>
namespace studium::panels {
namespace {
using namespace scriptorium;
class Export : public Panel {
    ui::Form form;

public:
    Export(App& a, std::string work) : Panel(a) {
        auto field = [&](std::string k, std::string l, std::string h) {
            ui::FormField f;
            f.key = k;
            f.label = l;
            f.help = h;
            form.fields.push_back(f);
        };
        field("work", "Obra", "A obra exportada: a principal ou outra do projeto.");
        form.fields.back().kind = ui::FormField::Choice;
        for (const std::string& slug : scriptorium::work_slugs(app.workspace(), app.session().id())) {
            std::string label = slug == kMainWork ? "principal" : slug;
            app.attempt([&] { label = scriptorium::work(app.workspace(), app.session().id(), slug).title; });
            form.fields.back().options.push_back({slug, label});
        }
        form.set("work", work);
        field("format", "Formato", "Selecione com as setas.");
        form.fields.back().kind = ui::FormField::Choice;
        form.fields.back().options = {{"org", "Org"},          {"tex", "LaTeX"}, {"pdf", "PDF"},  {"txt", "Texto puro"},
                                      {"odt", "OpenDocument"}, {"docx", "DOCX"}, {"html", "HTML"}};
        field("style", "Norma CSL", "Estilo instalado na Bibliotheca; Org mantém as citações.");
        form.fields.back().kind = ui::FormField::Choice;
        form.fields.back().options = {{"", "Padrão da obra"}};
        for (auto& [name, id] : bib::installed_styles(app.session().root))
            form.fields.back().options.push_back({id, name});
        field("model", "Modelo", "Modelo ODT/DOCX relativo ao projeto, opcional.");
        if (!exemplaria::list(app.workspace()).empty()) {
            field("exemplar", "Exemplar LaTeX", "Vazio herda o da obra; padrão desativa o exemplar.");
            field("pacote", "Pacote", "Novo identificador de saída LaTeX.");
            field("authorize", "Autorizar modelo", "Autoriza uso local; compilação sempre isolada.");
            form.fields.back().kind = ui::FormField::Toggle;
        }
        field("overwrite", "Sobrescrever", "Autoriza substituir uma exportação anterior.");
        form.fields.back().kind = ui::FormField::Toggle;
    }
    int code() const override { return 146; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form.explained(); }
    std::string title() const override { return "Exportação do manuscrito"; }
    bool typing() const override { return true; }
    std::string status() const override { return "EXPORTAÇÃO"; }
    std::string help() const override { return form.error().empty() ? form.help() : form.error(); }
    std::vector<KeyHint> hints() const override { return form_hints("Exportar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "próximo campo"},
                {"Setas", "escolher formato e estilo"},
                {"Ctrl+S", "exportar a obra escolhida"},
                {"Norma", "CSL para bibliografia; modelos ODT/DOCX para estilos de página"},
                {"PDF", "requer Pandoc e mecanismo LaTeX"},
                {"Exemplar", "Y em Compositio abre o catálogo local; PDF de exemplar exige autorização e isolamento"},
                {"F3", "voltar"}};
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "FORMATO E DESTINO", {}, true);
        form.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }
    bool key(const Key& k) override {
        auto e = form.handle(k);
        if (e == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (e == ui::Form::Event::Submit) {
            std::map<std::string, std::string, std::less<>> opts{{"formato", form.value("format")},
                                                                 {"obra", form.value("work")}};
            if (!form.value("style").empty()) opts["norma"] = form.value("style");
            if (!form.value("model").empty()) opts["modelo"] = form.value("model");
            if (!form.value("exemplar").empty())
                opts["exemplar"] = form.value("exemplar") == "padrao" ? "" : form.value("exemplar");
            if (!form.value("pacote").empty()) opts["pacote"] = form.value("pacote");
            if (form.value("authorize") == "sim") opts["autorizar-modelo"] = "sim";
            if (form.value("overwrite") == "sim") opts["confirmar"] = "sim";
            run_command(app, "scriptorium exportar-manuscrito", {}, opts);
            return true;
        }
        return e == ui::Form::Event::Handled;
    }
};
// STU149: public metadata and private planning, bound to exactly one work.
class EditorialForm : public Panel {
    std::string slug_, issue_, revision_;
    std::map<std::string, std::string, std::less<>> initial_;
    ui::Form form;

public:
    EditorialForm(App& a, std::string slug) : Panel(a), slug_(std::move(slug)) {
        try {
            const auto p = app.session().id();
            const auto wk = scriptorium::work(app.workspace(), p, slug_);
            revision_ = sha256(wk.composition_bytes);
            if (!wk.problems.empty()) throw Error("Confira as pendências da composição antes de modificar a ficha.");
            const auto& e = wk.editorial;
            auto field = [&](std::string key, std::string label, std::string value, std::string help,
                             ui::FormField::Kind kind = ui::FormField::Text) {
                ui::FormField f;
                f.key = key;
                f.label = label;
                f.kind = kind;
                f.help = help;
                f.width = 76;
                form.fields.push_back(std::move(f));
                form.set(key, value);
                if (kind == ui::FormField::Text) initial_[key] = value;
            };
            field("obra", "Obra", wk.title, "", ui::FormField::Fixed);
            field("idioma", "Idioma", e.language, "Código de idioma, por exemplo pt-BR ou en-US.");
            field("resumo", "Resumo", e.abstract, "Texto simples; para resumos longos, use uma seção de redação.");
            field("palavras-chave", "Palavras-chave", e.keywords, "Separar por ponto e vírgula.");
            field("perfil", "Perfil", e.profile, "Identificador do perfil local; vazio usa o padrão.");
            const bool has_models = !e.exemplar.empty() || !exemplaria::list(app.workspace()).empty();
            if (has_models) field("exemplar", "Exemplar LaTeX", e.exemplar, "id/versao/adaptador; vazio retira.");
            field("objetivo", "Objetivo editorial", e.objective, "Planejamento privado; não aparece na publicação.");
            field("prazo", "ID do prazo", e.deadline_id,
                  "ID persistente de tarefa ou marco da Agenda; vazio desvincula.");
            if (!e.deadline_id.empty()) {
                std::string deadline = "vínculo inválido";
                int matches = 0;
                for (const auto& entry : app.session().agenda.entries()) {
                    if (entry.id == e.deadline_id || entry.prop("ID") == e.deadline_id) {
                        ++matches;
                        if (entry.written_id && entry.repeat.empty() &&
                            (entry.kind == EntryKind::Task || entry.kind == EntryKind::Milestone))
                            deadline = entry.date.br() + " · " + entry.title;
                    }
                }
                field("data", "Prazo atual", matches == 1 ? deadline : "vínculo inválido", "", ui::FormField::Fixed);
            }
            field("meta", "Meta de palavras", e.word_goal ? std::to_string(e.word_goal) : "",
                  "Estimativa de palavras do texto; 0 ou vazio retira a meta.");
            const auto words = compile(app.workspace(), p, work_address(slug_)).words;
            field("palavras", "Texto atual", text::count(words, "palavra", "palavras"), "", ui::FormField::Fixed);
            form.fields[has_models ? 6 : 5].section = "PLANEJAMENTO PRIVADO";
            form.focus("idioma");
        } catch (const Error& e) {
            issue_ = e.what();
        }
    }
    int code() const override { return 149; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form.explained(); }
    std::string title() const override { return "Compositio — ficha editorial"; }
    bool typing() const override { return true; }
    std::string status() const override { return "FICHA EDITORIAL"; }
    std::string help() const override { return !issue_.empty() ? issue_ : form.help(); }
    std::vector<KeyHint> hints() const override { return form_hints("Gravar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "avança ao próximo campo"},
                {"Ctrl+S", "grava apenas os campos modificados"},
                {"Perfil", "consultar identificadores em scriptorium perfis"},
                {"Prazo", "agenda lista --json; agenda identifica <id> atribui ID persistente"},
                {"F3", "voltar sem gravar"}};
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "DADOS DA PUBLICAÇÃO", {}, true);
        if (issue_.empty())
            form.draw(a.sub(0, 1, a.w(), a.h() - 1));
        else
            ui::field(a, 0, 1, 15, a.w(), "Situação", issue_, Ink::Alert);
    }
    bool key(const Key& k) override {
        if (!issue_.empty()) return false;
        const auto event = form.handle(k);
        if (event == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (event == ui::Form::Event::Submit) {
            std::map<std::string, std::string, std::less<>> opts{{"obra", slug_}, {"revisao", revision_}};
            for (const auto& [id, value] : initial_)
                if (form.value(id) != value) opts[id] = form.value(id);
            if (opts.size() == 2 || run_command(app, "scriptorium composicao ficha", {}, opts)) app.back();
            return true;
        }
        return event == ui::Form::Event::Handled;
    }
};
// STU148: publication order is separate from the project's historical authorship.
class Authors : public Panel {
    std::string slug_, issue_;
    Work work_;
    std::vector<std::string> roster_, rows_;
    ui::Table table_;

public:
    Authors(App& a, std::string slug) : Panel(a), slug_(std::move(slug)) {
        table_.columns = {{"Ordem", 6, true}, {"Nome de publicação", 0, false, 0, 20}, {"Vínculo", 22}};
        table_.operations = {{'i', "incluir"}, {'u', "subir"}, {'b', "descer"}, {'r', "retirar da obra", true}};
        table_.empty = "Nenhum autor cadastrado. n acrescenta uma coautoria ao projeto.";
        refresh();
    }
    int code() const override { return 148; }
    std::string title() const override { return "Autoria editorial"; }
    std::string status() const override { return "AUTORES " + table_.position(); }
    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string help() const override {
        if (const auto pending = table_.pending_text(); !pending.empty()) return pending;
        if (!issue_.empty()) return issue_;
        if (const auto it = work_.editorial.affiliations.find(table_.selected_key());
            it != work_.editorial.affiliations.end())
            return "Afiliação: " + it->second;
        return "A ordem é da obra. A autoria histórica do projeto permanece.";
    }
    std::vector<KeyHint> hints() const override {
        if (!issue_.empty()) return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}};
        return {{"F1", "?", "Ajuda"}, {"u/b", "", "Ordenar"}, {"i", "", "Incluir"}, {"F3", "q", "Voltar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"i", "inclui autor cadastrado ao fim da lista da obra"},
                {"u b", "altera a ordem de publicação"},
                {"r Enter", "retira da obra, sem retirar da autoria histórica"},
                {"n", "cadastra nova coautoria histórica no projeto"},
                {"a", "define a afiliação pública do autor selecionado"},
                {"A", "prepara a retirada da afiliação; Enter confirma"},
                {"H", "volta a herdar a autoria do projeto; Enter confirma o comando"},
                {"F3 q", "volta à composição"}};
    }
    void refresh() override {
        const auto p = app.session().id();
        issue_.clear();
        try {
            work_ = scriptorium::work(app.workspace(), p, slug_);
        } catch (const Error& e) {
            issue_ = e.what();
            table_.clear_pending();
            return;
        }
        roster_ = origem::names(origem::read(app.workspace(), p));
        rows_ = work_.authors;
        for (const auto& name : roster_)
            if (std::find(rows_.begin(), rows_.end(), name) == rows_.end()) rows_.push_back(name);
        table_.rows.clear();
        for (size_t i = 0; i < rows_.size(); ++i) {
            const auto& name = rows_[i];
            const bool included = i < work_.authors.size();
            const bool registered = std::find(roster_.begin(), roster_.end(), name) != roster_.end();
            table_.rows.push_back({{{included ? std::to_string(i + 1) : std::string(glyphs().dash), Ink::Label},
                                    {name, Ink::Text},
                                    {!registered ? "não cadastrado"
                                     : included  ? "na obra"
                                                 : "disponível",
                                     registered ? Ink::Label : Ink::Alert}},
                                   name});
        }
        table_.clamp();
    }
    void draw(Area a) override {
        if (!issue_.empty()) {
            ui::field(a, 0, 0, 16, a.w(), "Obra", slug_, Ink::Label);
            ui::field(a, 0, 1, 16, a.w(), "Situação", issue_, Ink::Alert);
            return;
        }
        ui::field(a, 0, 0, 16, a.w(), "Obra", work_.title, Ink::Strong);
        ui::field(a, 0, 1, 16, a.w(), "Autoria", work_.authors_explicit ? "própria da obra" : "herdada do projeto");
        ui::section(a, 0, 3, a.w(), "AUTORES", text::count(work_.authors.size(), "autor na obra", "autores na obra"),
                    true);
        table_.draw(a.sub(0, 4, a.w(), a.h() - 4), true, [this](int i) { table_.cursor = i; });
    }
    bool key(const Key& k) override {
        if (!issue_.empty()) return false;
        if (k.is(U'n') || k.is(Key::F2)) {
            app.ask("projeto coautoria ");
            return true;
        }
        if (k.is(U'a') || k.is(U'A')) {
            const auto name = table_.selected_key();
            if (!name.empty())
                app.ask("scriptorium composicao afiliacao --obra " + slug_ + " " + quoted_path(name) +
                        (k.is(U'a') ? " --valor " : " --retirar"));
            return true;
        }
        if (k.is(U'H')) {
            app.ask("scriptorium autoria herda --obra " + slug_);
            return true;
        }
        const auto r = table_.handle(k);
        if (r.activated) {
            app.say(Tone::Info, "Use i para incluir, u/b para ordenar ou r para retirar da obra.");
            return true;
        }
        if (r.run.empty()) return r.handled;
        auto names = work_.authors;
        for (auto [row, op] : r.run) {
            if (row < 0 || row >= int(rows_.size())) continue;
            const auto& name = rows_[size_t(row)];
            auto it = std::find(names.begin(), names.end(), name);
            if (op == 'i' && it == names.end())
                names.push_back(name);
            else if (it != names.end()) {
                if (op == 'r')
                    names.erase(it);
                else if (op == 'u' && it != names.begin())
                    std::iter_swap(it, it - 1);
                else if (op == 'b' && it + 1 != names.end())
                    std::iter_swap(it, it + 1);
            }
        }
        if (names != work_.authors) run_command(app, "scriptorium autoria define", std::move(names), {{"obra", slug_}});
        return true;
    }
};
}  // namespace
Made scriptorium_export(App& a, std::string work) { return std::make_unique<Export>(a, std::move(work)); }
Made scriptorium_editorial(App& a, std::string work) { return std::make_unique<EditorialForm>(a, std::move(work)); }
Made scriptorium_authors(App& a, std::string work) { return std::make_unique<Authors>(a, std::move(work)); }
}  // namespace studium::panels
