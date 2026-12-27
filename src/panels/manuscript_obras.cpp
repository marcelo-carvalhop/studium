// The works of a project (STU147), the frozen editions of a work (STU184) and the LaTeX templates of the Exemplaria
// (STU185).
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
// STU184: retained editions, never edited or deleted here.
class Editions : public Panel {
public:
    Editions(App& a, std::string slug) : Panel(a), slug_(check_id(slug)) {
        table_.columns = {{"Edição", 0, false, 0, 16},
                          {"Criada", 16},
                          {"Formato", 7},
                          {"Revisão", 12, false, 2},
                          {"Manifesto", 10, false, 1}};
        table_.operations = {{'o', "abrir"}, {'c', "conferir"}};
        table_.empty = "Nenhuma edição. Tecle n para congelar.";
        table_.explain("Edição", "identificador da edição congelada; nunca é substituída");
        table_.explain("Criada", "quando a edição foi congelada");
        table_.explain("Formato", "formato do manuscrito preservado: org, pdf, tex, odt, docx, html, txt");
        table_.explain("Revisão", "versão do projeto de onde vieram os insumos");
        table_.explain("Manifesto", "resultado da última conferência dos hashes da edição; c confere");
        refresh();
    }
    int code() const override { return 184; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table_.explained(); }
    std::string title() const override { return "Scriptorium — edições congeladas"; }
    std::string status() const override { return "EDIÇÕES " + table_.position(); }
    std::string help() const override {
        if (const std::string column = table_.column_help(); !column.empty()) return column;
        if (entries_.empty()) return {};
        const auto& e = entries_[static_cast<size_t>(table_.cursor)];
        return e.problem.empty() ? "Revisão: " + e.revision : e.problem;
    }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"F2", "n", "Congelar"}, {"Enter", "", "Abrir"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"n F2", "congela a composição atual; informe identificador e formato no comando"},
                {"c", "confere SHA-256 de todos os materiais e do manifesto"},
                {"o Enter", "confere e abre a edição no visualizador externo"},
                {"Edição", "preserva a saída e os insumos usados; não altera o manuscrito atual"},
                {"Manifesto", "legível não significa conferido; use c para verificar os arquivos"},
                {"Comando", "scriptorium edicao congela --obra " + slug_ + " <id> --formato org"}};
    }
    void refresh() override {
        entries_ = edicoes::list(app.workspace(), app.session().id(), slug_);
        table_.rows.clear();
        for (const auto& e : entries_) {
            auto date = e.date.substr(0, 16);
            if (date.size() == 16) date[10] = ' ';
            table_.rows.push_back(
                {{{e.id, Ink::Text},
                  {date, Ink::Muted},
                  {e.format, Ink::Label},
                  {e.revision.substr(0, 12), Ink::Record},
                  {e.problem.empty() ? "Legível" : "Inválido", e.problem.empty() ? Ink::Label : Ink::Alert}},
                 e.id});
        }
        table_.clamp();
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "EDIÇÕES CONGELADAS", text::count(entries_.size(), "edição", "edições"), true);
        ui::field(a, 0, 1, 12, a.w(), "Obra", slug_);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }
    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.ask("scriptorium edicao congela --obra " + slug_ + " --formato org ");
            return true;
        }
        const auto r = table_.handle(k);
        if (r.activated && !entries_.empty()) {
            run_command(app, "scriptorium edicao abre", {entries_[static_cast<size_t>(table_.cursor)].id},
                        {{"obra", slug_}});
            return true;
        }
        if (!r.run.empty()) {
            const auto [i, op] = r.run.front();
            if (i >= 0 && i < static_cast<int>(entries_.size()))
                run_command(app, op == 'c' ? "scriptorium edicao confere" : "scriptorium edicao abre",
                            {entries_[static_cast<size_t>(i)].id}, {{"obra", slug_}});
        }
        return r.handled;
    }

private:
    std::string slug_;
    std::vector<edicoes::Edition> entries_;
    ui::Table table_;
};
// STU185: catalogue metadata; original checks are explicit, never in draw().
Ink situation_ink(std::string_view state) {
    if (state.starts_with("compatível")) return Ink::Good;
    if (state.starts_with("parcial")) return Ink::Warn;
    if (state.starts_with("falhou") || state == "ilegível") return Ink::Alert;
    return Ink::Muted;
}
class Exemplars : public Panel {
    std::string slug_;
    std::vector<exemplaria::Entry> entries_;
    ui::Table table_;

public:
    Exemplars(App& a, std::string slug) : Panel(a), slug_(check_id(slug)) {
        table_.columns = {
            {"Exemplar", 0, false, 0, 23}, {"Motor", 10}, {"Licença", 19, false, 2}, {"Situação", 22, false, 1}};
        table_.operations = {{'s', "selecionar"}, {'c', "conferir"}, {'p', "provar"}, {'a', "adaptar"}};
        table_.empty = "Nenhum exemplar. F2 instala um exemplo local; I importa.";
        table_.explain("Exemplar", "id/versão/adaptador: o modelo, a versão fixada e a cópia adaptada");
        table_.explain("Motor", "programa TeX declarado na importação: pdflatex, xelatex ou lualatex");
        table_.explain("Licença", "licença informada na importação; segue com o pacote exportado");
        table_.explain("Situação", "última prova sintética: compatível, parcial (sem tabela) ou falhou");
        refresh();
    }
    int code() const override { return 185; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table_.explained(); }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (const std::string column = table_.column_help(); !column.empty()) return column;
        if (entries_.empty()) return {};
        const auto& e =
            entries_[static_cast<size_t>(std::clamp(table_.cursor, 0, static_cast<int>(entries_.size()) - 1))];
        if (!exemplaria::valid_selector(e.selector)) return text::clip(e.selector + ": " + e.state + ". a adapta.", 76);
        return text::clip(e.selector + ": " + e.state + ". p prova; ← → explicam as colunas.", 76);
    }
    std::string title() const override { return "Exemplaria — modelos de publicação"; }
    std::string status() const override { return "EXEMPLARES " + table_.position(); }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"F2", "n", "Instalar"}, {"Enter", "", "Selecionar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"F2 n", "instala generico, artigo ou academico"},
                {"I", "importa arquivo .tex, diretório ou ZIP local; licença e origem obrigatórias"},
                {"a", "confere o plano de adaptação declarativo de uma cópia .tex"},
                {"c", "confere originais, dependências e conflitos conhecidos do adaptador"},
                {"p", "compila um documento sintético em isolamento e registra a situação"},
                {"s Enter", "vincula uma revisão à obra; não autoriza executar o modelo"},
                {"V", "prepara comando de prévia; acrescente --autorizar-modelo após conferir"},
                {"r", "desvincula o exemplar da obra (sem apagar o modelo)"},
                {"Comando", "scriptorium exemplaria -- consulte ajuda contextual"}};
    }
    void refresh() override {
        entries_ = exemplaria::list(app.workspace());
        table_.rows.clear();
        for (const auto& e : entries_)
            table_.rows.push_back({{{e.selector, Ink::Link},
                                    {e.engine, Ink::Text},
                                    {e.license, Ink::Label},
                                    {e.state, situation_ink(e.state)}},
                                   e.selector});
        table_.clamp();
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "CATÁLOGO LOCAL", text::count(entries_.size(), "variante", "variantes"), true);
        ui::field(a, 0, 1, 12, a.w(), "Obra", slug_);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }
    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.ask("scriptorium exemplaria instala ");
            return true;
        }
        if (k.is(U'I')) {
            app.ask("scriptorium exemplaria importa ");
            return true;
        }
        if (k.is(U'V')) {
            app.ask("scriptorium composicao previa --obra " + slug_ + " ");
            return true;
        }
        if (k.is(U'r')) {
            app.ask("scriptorium composicao ficha --obra " + slug_ + " --exemplar \"\"");
            return true;
        }
        const auto e = table_.handle(k);
        auto operate = [&](int i, char op) {
            if (i < 0 || i >= static_cast<int>(entries_.size())) return;
            const auto& selector = entries_[static_cast<size_t>(i)].selector;
            const bool ad = exemplaria::valid_selector(selector);
            if (op == 's' && ad)
                run_command(app, "scriptorium composicao ficha", {}, {{"obra", slug_}, {"exemplar", selector}});
            else if (op == 'p' && ad)
                run_command(app, "scriptorium exemplaria confere", {selector}, {{"compilar", ""}});
            else if (op == 'a')
                app.ask("scriptorium exemplaria adapta " + (ad ? selector.substr(0, selector.rfind('/')) : selector) +
                        "/");
            else
                run_command(app, ad ? "scriptorium exemplaria confere" : "scriptorium exemplaria inspeciona",
                            {selector});
        };
        if (e.activated) operate(table_.cursor, 's');
        for (const auto& [i, op] : e.run) operate(i, op);
        return e.handled;
    }
};
// STU147: the works of the project, made of the same texts.
class Works : public Panel {
public:
    explicit Works(App& a) : Panel(a) {
        table_.columns = {{"Obra", 0, false, 0, 20},
                          {"Tipo", 10, false, 2},
                          {"Textos", 7, true, 1},
                          {"Palavras", 9, true, 3},
                          {"Prontos", 9, true, 4}};
        table_.operations = {{'s', "ler"}, {'e', "editar"}, {'d', "retirar", true}};
        table_.empty = "Nenhuma obra. n cria uma com os textos do projeto.";
        table_.explain("Obra", "a obra: um arquivo de chamadas em Scriptorium/Estrutura");
        table_.explain("Tipo", "o que a obra é: livro espera capítulos; artigo, seções");
        table_.explain("Textos", "textos de redação chamados pela obra");
        table_.explain("Palavras", "palavras dos textos chamados, sem marcação");
        table_.explain("Prontos", "textos chamados que estão marcados como prontos");
        refresh();
    }
    int code() const override { return 147; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table_.explained(); }
    std::string title() const override { return "Obras do projeto"; }
    std::string status() const override { return "OBRAS " + table_.position(); }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F2", "n", "Nova"}, {"F3", "q", "Voltar"}, {"Enter", "", "Compor"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "abre a composição da obra (STU143)"},
                {"n  F2", "nova obra: scriptorium composicao nova <título> --tipo artigo --de manuscrito"},
                {"s", "lê a obra inteira"},
                {"e", "edita o arquivo único da obra"},
                {"d", "retira a obra; os textos ficam; Enter confirma"},
                {"Obra", "um arquivo de chamadas em Scriptorium/Estrutura: os textos não se copiam"},
                {"Tipo", "livro espera capítulos; artigo, seções; a auditoria avisa o que destoa"}};
    }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (const std::string column = table_.column_help(); !column.empty()) return column;
        if (works_.empty()) return {};
        const Work& w = works_[static_cast<size_t>(table_.cursor)];
        return w.file + (w.slug == kMainWork ? "  obra principal" : "");
    }
    void refresh() override {
        const auto p = app.session().id();
        works_.clear();
        std::map<std::string, long> words;
        for (const Manuscript& m : scriptorium::list(app.workspace(), p)) words[m.path] = m.words;
        table_.rows.clear();
        for (const std::string& slug : scriptorium::work_slugs(app.workspace(), p)) {
            Work w;
            if (!app.attempt([&] { w = scriptorium::work(app.workspace(), p, slug); })) continue;
            long in = 0, total = 0, ready = 0;
            for (const Section& s : w.sections)
                if (s.included && !group_path(s.path)) {
                    ++in;
                    total += fragment_address(s.path) && !s.missing ? compile(app.workspace(), p, s.path).words
                             : words.count(s.path)                  ? words[s.path]
                                                                    : 0;
                    ready += s.state == "pronto";
                }
            const WorkKind* kind = find_work_kind(w.kind.empty() ? "texto" : w.kind);
            table_.rows.push_back(
                {{{w.title, slug == kMainWork ? Ink::Strong : Ink::Text},
                  {text::fold(kind->label), Ink::Label},
                  {std::to_string(in), Ink::Text},
                  {total ? number(total) : std::string(glyphs().dash), Ink::Text},
                  {in ? std::to_string(ready) + " de " + std::to_string(in) : std::string(glyphs().dash),
                   ready == in && in ? Ink::Good : Ink::Label}},
                 slug});
            works_.push_back(std::move(w));
        }
        table_.clamp();
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "OBRAS", text::count(static_cast<long>(works_.size()), "obra", "obras"), true);
        table_.draw(a.sub(0, 1, a.w(), a.h() - 1), true, [this](int row) { table_.cursor = row; });
    }
    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.ask("scriptorium composicao nova --tipo artigo ");
            return true;
        }
        const auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (r.activated && !works_.empty()) {
            app.open(scriptorium_composition(app, works_[static_cast<size_t>(table_.cursor)].slug));
            return true;
        }
        std::vector<std::pair<std::string, char>> ops;
        for (auto [i, o] : r.run)
            if (i >= 0 && i < static_cast<int>(works_.size())) ops.emplace_back(works_[static_cast<size_t>(i)].slug, o);
        for (auto& [slug, o] : ops) {
            if (o == 's') {
                app.open(scriptorium_reader(app, work_address(slug)));
                break;
            }
            if (o == 'e') {
                app.edit("Scriptorium/Estrutura/" + slug + ".org", 1);
                break;
            }
            if (o == 'd') {
                if (slug == kMainWork) {
                    app.say(Tone::Info, "A obra principal não se retira.");
                    break;
                }
                run_command(app, "scriptorium composicao retira", {}, {{"obra", slug}, {"confirmar", "sim"}});
            }
        }
        return r.handled;
    }

private:
    std::vector<Work> works_;
    ui::Table table_;
};
}  // namespace
Made scriptorium_editions(App& a, std::string work) { return std::make_unique<Editions>(a, std::move(work)); }
Made scriptorium_exemplars(App& a, std::string work) { return std::make_unique<Exemplars>(a, std::move(work)); }
Made scriptorium_works(App& a) { return std::make_unique<Works>(a); }
}  // namespace studium::panels
