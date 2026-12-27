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
std::string quoted_path(std::string_view path) {
    std::string out = "\"";
    for (char ch : path) {
        if (ch == '\"' || ch == '\\') out += '\\';
        out += ch;
    }
    return out + "\"";
}
class Library : public Panel {
    ui::Table table;
    std::vector<dicionario::Item> all, items;
    bool complete = true;
    std::string path;
    int line, category = 0;
    const std::vector<std::string> categories = {"Citações", "Figuras", "Tabelas", "Fórmulas", "Código",
                                                 "Textos",   "Objetos", "Rodapés", "Âncoras",  "Glossário"};
    void select() {
        items.clear();
        table.rows.clear();
        for (auto& m : all)
            if (m.type == categories[category] &&
                !(m.id.starts_with("rodape-local:") && !path.empty() && m.path != path) &&
                !(m.id.starts_with("transclusao:") && m.path == path)) {
                items.push_back(m);
                table.rows.push_back(
                    {{{m.id, Ink::Link}, {m.title, Ink::Text}, {m.state, m.usable ? Ink::Muted : Ink::Label}},
                     m.id + "|" + m.path + ":" + std::to_string(m.line)});
            }
        table.clamp();
    }

public:
    Library(App& a, std::string p, int l) : Panel(a), path(std::move(p)), line(l) {
        table.columns = {
            {"Identificador", 23, false, 0, 14}, {"Título", 0, false, 0, 14}, {"Situação", 22, false, 0, 12}};
        table.operations = {{'s', "inserir"}};
        table.empty = "Nenhum material. Tab alterna a categoria.";
        table.explain("Identificador", "a chamada que entra no texto, como cite:chave; s insere no cursor");
        table.explain("Título", "como o material se apresenta no catálogo de redação");
        table.explain("Situação", "disponível para inserir, legada (sem cadastro) ou com problema");
        refresh();
    }
    int code() const override { return 142; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table.explained(); }
    std::string title() const override { return "Dictionarium — dicionário científico"; }
    std::string status() const override { return text::upper(categories[category]) + " " + table.position(); }
    std::string help() const override {
        if (const std::string column = table.column_help(); !column.empty()) return column;
        if (!complete) return "Catálogo parcial. Refine a consulta pelo comando; consulte F1.";
        if (!items.empty() && table.cursor >= 0 && table.cursor < int(items.size()))
            return items[static_cast<size_t>(table.cursor)].path;
        return path.empty() ? "Inserção no cursor do editor: consulte F1."
                            : path + (line > 0 ? ":" + std::to_string(line) : " · fim do arquivo");
    }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"Tab", "", "Biblioteca"}, {"Enter", "s", "Inserir"}, {"F3", "q", "Voltar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {
            {"Tab", "alternar categorias"},
            {"Enter s", "inserir no arquivo selecionado, na posição indicada"},
            {"B", "abrir biblioteca a partir de um arquivo ou bloco de leitura"},
            {"StudiumDicionario", "buscar e inserir no cursor real do Vim/Neovim, inclusive buffer não salvo"},
            {"scriptorium dicionario", "buscar por título, chave, autor, ano ou estado; --todos inclui indisponíveis"},
            {"scriptorium dicionario usos", "localizar chamadas por identificador; --obra restringe"},
            {"scriptorium dicionario valida", "conferir as chamadas de um arquivo Org sem modificar"},
            {"studium-insert-material", "inserir no cursor real do Emacs"},
            {"F3", "voltar"}};
    }
    void refresh() override {
        auto catalog = dicionario::catalogue(app.workspace(), app.session().id());
        all = std::move(catalog.items);
        complete = catalog.complete;
        select();
    }
    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "Destino", path.empty() ? "selecione um arquivo na redação" : path,
                  path.empty() ? Ink::Muted : Ink::Link);
        std::string rest = categories[category];
        ui::section(a, 0, 2, a.w(), text::upper(rest),
                    items.empty() ? "" : text::count(items.size(), "material", "materiais"), true);
        table.draw(a.sub(0, 4, a.w(), a.h() - 4), true, [this](int i) { table.cursor = i; });
    }
    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            table.clear_pending();
            category = (category + (k.is(Key::Tab) ? 1 : categories.size() - 1)) % categories.size();
            table.cursor = 0;
            select();
            return true;
        }
        auto r = table.handle(k);
        if ((r.activated || !r.run.empty()) && !items.empty()) {
            if (path.empty())
                app.say(Tone::Info, "Abra a biblioteca com B na redação ou use a integração do editor.");
            else {
                const int row = r.run.empty() ? table.cursor : r.run.front().first;
                if (row < 0 || row >= int(items.size())) return true;
                const auto& item = items[static_cast<size_t>(row)];
                if (!item.usable || item.insertion.empty()) {
                    app.say(Tone::Info, item.state);
                    return true;
                }
                const auto id = item.id;
                if (run_command(app, "scriptorium inserir", {path, id},
                                {{"linha", line > 0 ? std::to_string(line) : "fim"}}))
                    app.back();
            }
            return true;
        }
        return r.handled;
    }
};
// STU143: the final composition. Three zones, as in STU172: the calls of the work, the audit, the texts left out.
class Composition : public Panel {
public:
    Composition(App& a, std::string work) : Panel(a), slug_(std::move(work)) {
        calls_.columns = {{"Ordem", 6, true},          {"Arquivo", 22, false, 2}, {"Papel", 10, false, 1},
                          {"Título", 0, false, 0, 18}, {"Palavras", 9, true, 3},  {"Estado", 11}};
        calls_.operations = {
            {'s', "ler"}, {'e', "editar"}, {'u', "subir"}, {'b', "descer"}, {'r', "retirar chamada e subseções", true}};
        calls_.explain("Ordem", "posição da chamada no arquivo único da obra; u sobe, b desce");
        calls_.explain("Arquivo", "texto de redação chamado; a obra chama o texto, não o copia");
        calls_.explain("Papel", "função do texto nesta obra: capítulo, seção, resumo, anexo, elemento");
        calls_.explain("Título", "título com que o texto entra nesta obra; o arquivo não muda");
        calls_.explain("Palavras", "palavras do texto chamado, sem a marcação Org");
        calls_.explain("Estado", "situação do texto: em redação, em revisão ou pronto");
        calls_.empty = "Nenhuma chamada. Tab leva aos disponíveis; i inclui.";
        audit_.columns = {{"Nível", 7}, {"Arquivo", 22, false, 1}, {"Detalhe", 0, false, 0, 30}};
        audit_.operations = {{'s', "ler"}, {'e', "editar"}};
        audit_.empty = "Nenhuma pendência registrada.";
        audit_.explain("Nível", "crítico impede exportar; aviso é dito e, com --rigor, impede sem aceite");
        audit_.explain("Detalhe", "o que a auditoria encontrou e onde corrigir");
        available_.columns = {{"Arquivo", 22, false, 2},
                              {"Papel", 10, false, 1},
                              {"Título", 0, false, 0, 18},
                              {"Palavras", 9, true, 3},
                              {"Estado", 11}};
        available_.explain("Arquivo", "texto de redação chamado; a obra chama o texto, não o copia");
        available_.explain("Papel", "função do texto nesta obra: capítulo, seção, resumo, anexo, elemento");
        available_.explain("Título", "título com que o texto entra nesta obra; o arquivo não muda");
        available_.explain("Palavras", "palavras do texto chamado, sem a marcação Org");
        available_.explain("Estado", "situação do texto: em redação, em revisão ou pronto");
        available_.operations = {{'i', "incluir"}, {'s', "ler"}, {'e', "editar"}};
        available_.empty = "Todos os textos estão na composição. n cria um texto.";
        refresh();
    }
    int code() const override { return 143; }
    std::vector<std::pair<std::string, std::string>> fields() const override {
        auto out = calls_.explained();
        for (auto& pair : audit_.explained()) out.push_back(std::move(pair));
        return out;
    }
    std::string title() const override { return "Compositio — composição final"; }
    std::string status() const override {
        switch (zone_) {
            case Calls: return "CHAMADAS " + calls_.position();
            case Audit: return std::string(rigor_ ? "AUDITORIA RIGOROSA " : "AUDITORIA ") + audit_.position();
            default: return "DISPONÍVEIS " + available_.position();
        }
    }
    std::string help() const override {
        if (!issue_.empty()) return issue_;
        for (const ui::Table* t : {&calls_, &audit_, &available_})
            if (const std::string pending = t->pending_text(); !pending.empty()) return pending;
        const ui::Table& here = zone_ == Calls ? calls_ : zone_ == Audit ? audit_ : available_;
        if (const std::string column = here.column_help(); !column.empty()) return column;
        if (zone_ == Audit && !findings_.empty()) {
            const Finding& f = findings_[static_cast<size_t>(audit_.cursor)];
            return f.path + (f.line ? ":" + std::to_string(f.line) : "") + "  " + f.detail;
        }
        if (const Section* s = selected()) return s->path;
        return work_.file;
    }
    std::vector<KeyHint> hints() const override {
        std::vector<KeyHint> h = {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}};
        if (!issue_.empty()) return h;
        // What the zone does first; then the calls to write, when they are not written yet; then exporting.
        if (zone_ == Available)
            h.push_back({"i", "", "Incluir"});
        else if (zone_ == Calls)
            h.push_back({"u/b", "", "Ordenar"});
        else
            h.push_back({"R", "", rigor_ ? "Auditoria comum" : "Auditoria rigorosa"});
        if (!work_.written || !work_.current || work_.legacy) h.push_back({"A", "", "Gravar chamadas"});
        h.push_back({"x", "", "Exportar"});
        h.push_back({"V", "", "Prévia PDF"});
        h.push_back({"Z", "", "Edições"});
        h.push_back({"C", "", "Autoria"});
        h.push_back({"D", "", "Ficha editorial"});
        h.push_back({"F4", "e", "Editar"});
        h.push_back({"O", "", "Obras"});
        h.push_back({"Tab", "", "Zona"});
        h.push_back({"Enter", "", "Ler a obra"});
        return h;
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "chamadas, auditoria, disponíveis"},
                {"R", "na auditoria, alterna a conferência comum e rigorosa; para exportar sob rigor, use --rigor"},
                {"a", "na auditoria, prepara o aceite motivado do achado selecionado"},
                {"i", "inclui ou restaura a chamada e suas subseções disponíveis"},
                {"r Enter", "retira a subárvore, preservando configuração e textos originais"},
                {"H", "cria grupo editorial sem arquivo; --papel e --pai definem sua posição"},
                {"u b", "sobe ou desce a chamada com suas subseções"},
                {"< >", "promove ou rebaixa a chamada com suas subseções"},
                {"M", "move a chamada e suas subseções para outro pai ou para a raiz"},
                {"s", "lê só o texto da linha"},
                {"Enter", "lê a obra inteira a partir da chamada selecionada"},
                {"V", "gera prévia PDF local e abre o visualizador; não substitui exportações"},
                {"Z", "edições congeladas desta obra (STU184)"},
                {"Y", "Exemplaria: catálogo local de modelos LaTeX (STU185)"},
                {"S", "estado do texto: rascunho, revisao ou pronto"},
                {"F", "papel editorial da chamada, independente do texto original"},
                {"L", "título editorial da chamada; --herdar restaura o original"},
                {"K", "tipo editorial da obra"},
                {"J", "norma CSL da obra"},
                {"scriptorium composicao migra", "adotar metadados legados e identificar chamadas"},
                {"scriptorium composicao migra --todas", "conferir plano para todas as obras; --confirmar aplica"},
                {"scriptorium compoe <id> --acao incluir --raiz", "reincluir sem o pai anterior"},
                {"T", "título da obra"},
                {"G", "põe um elemento gerado: capa, folha de rosto, sumário, listas, referências, glossário, índice"},
                {"scriptorium composicao sumario <níveis>", "profundidade do sumário de 1 a 6 nesta obra"},
                {"C", "autoria editorial da obra (STU148)"},
                {"D", "ficha editorial da obra (STU149)"},
                {"scriptorium autoria lista", "consultar autoria da obra"},
                {"scriptorium autoria herda", "voltar à autoria do projeto"},
                {"scriptorium rodape insere", "inserir rodapé em linha e coluna; --nota confere trecho publicável"},
                {"O", "as obras do projeto: um livro e um artigo dos mesmos textos (STU147)"},
                {"A", "grava ou regrava o arquivo único de chamadas"},
                {"E", "edita o arquivo único; Emacs e Pandoc o exportam como está"},
                {"P", "abre ou fecha os fragmentos do texto selecionado na zona de disponíveis"},
                {"I", "inclui fragmento por CUSTOM_ID; retire antes a chamada integral"},
                {"F4 e", "edita o texto da linha"},
                {"n", "cria um texto"},
                {"x", "exporta a obra: Org, LaTeX, PDF, ODT, DOCX, HTML"}};
    }
    void refresh() override {
        const auto p = app.session().id();
        issue_.clear();
        try {
            work_ = scriptorium::work(app.workspace(), p, slug_);
        } catch (const Error& e) {
            issue_ = e.what();
            calls_.clear_pending();
            available_.clear_pending();
            audit_.clear_pending();
            return;
        }
        works_ = scriptorium::work_slugs(app.workspace(), p).size();
        findings_ = scriptorium::audit(app.workspace(), p, work_, rigor_);
        words_.clear();
        for (const Manuscript& m : scriptorium::list(app.workspace(), p)) words_[m.path] = m;
        in_.clear();
        out_.clear();
        for (const Section& s : work_.sections) {
            (s.included ? in_ : out_).push_back(s);
            if (fragment_address(s.path) && !s.missing) words_[s.path] = compile(app.workspace(), p, s.path);
        }
        if (!anchor_catalog_.empty()) {
            std::erase_if(out_, [&](const Section& s) {
                return !fragment_address(s.path) || source_path(s.path) != anchor_catalog_;
            });
            const auto full = files::safe(app.workspace().project_path(p), anchor_catalog_);
            const auto raw = files::load(full);
            if (raw.ok()) {
                std::set<std::string> registered;
                for (const auto& s : work_.sections) registered.insert(s.path);
                const auto state = std::string(genres::state_key(genres::state_of(genres::read_header(raw.bytes))));
                for (const auto& f : fragments(raw.bytes)) {
                    if (!f.problem.empty()) continue;
                    const auto address = anchor_catalog_ + "::#" + f.id;
                    if (!fragment_address(address) || registered.count(address)) continue;
                    Section s{address, f.title, false, false};
                    s.title_line = f.line;
                    s.body_line = f.body;
                    s.fragment_end = f.end;
                    s.state = state;
                    out_.push_back(std::move(s));
                }
            }
        }
        total_ = 0;
        ready_ = 0;
        calls_.rows.clear();
        std::vector<int> ranks;
        for (const Section& s : in_) {
            auto row = cells(s);
            ranks.resize(size_t(std::clamp(s.level, 1, 6)), 0);
            ++ranks.back();
            std::vector<std::string> parts;
            for (int n : ranks) parts.push_back(std::to_string(n));
            row.values.insert(row.values.begin(), {text::join(parts, "."), Ink::Muted});
            calls_.rows.push_back(std::move(row));
            if (const auto it = words_.find(s.path); it != words_.end()) total_ += it->second.words;
            if (s.state == "pronto" && !s.missing && !group_path(s.path)) ++ready_;
        }
        available_.rows.clear();
        for (const Section& s : out_) available_.rows.push_back(cells(s));
        audit_.rows.clear();
        for (const Finding& f : findings_)
            audit_.rows.push_back(
                {{{f.critical   ? "crítico"
                   : f.accepted ? "aceito"
                                : "aviso",
                   f.critical   ? Ink::Alert
                   : f.accepted ? Ink::Muted
                                : Ink::Warn},
                  {files::name(f.path) + (f.line ? ":" + std::to_string(f.line) : ""), Ink::Link},
                  // A pending mark says only what the person wrote; the other details say what they are.
                  {(f.category == "pendência de fundamentação" ? "Pendente: " : "") + f.detail +
                       (f.accepted ? " (aceito: " + f.reason + ")" : ""),
                   Ink::Text}},
                 f.path + "\n" + f.detail});
        calls_.clamp();
        audit_.clamp();
        available_.clamp();
    }
    void draw(Area a) override {
        if (!issue_.empty()) {
            ui::section(a, 0, 0, a.w(), "COMPOSIÇÃO", "", true);
            ui::field(a, 0, 2, 16, a.w(), "Obra", slug_, Ink::Label);
            ui::field(a, 0, 3, 16, a.w(), "Situação", issue_, Ink::Alert);
            return;
        }
        const int label = 16;
        const WorkKind* kind = work_.kind.empty() ? nullptr : find_work_kind(work_.kind);
        std::string obra = work_.title;
        if (kind) obra += " " + std::string(glyphs().dot) + " " + text::fold(kind->label);
        if (!work_.citation.empty()) obra += " " + std::string(glyphs().dot) + " " + work_.citation;
        if (works_ > 1 && slug_ == kMainWork) obra += " " + std::string(glyphs().dot) + " principal";
        ui::field(a, 0, 0, label, a.w(), "Obra", obra, Ink::Strong);
        const bool fine = work_.written && work_.current && !work_.legacy;
        const std::string state = !work_.written ? "ainda não gravado"
                                  : work_.legacy ? "de versão anterior, com links"
                                                 : "desatualizado";
        ui::field(a, 0, 1, label, a.w(), "Arquivo único",
                  work_.file + (fine ? "" : " " + std::string(glyphs().dot) + " " + state),
                  fine ? Ink::Text : Ink::Warn);
        const int texts =
            int(std::count_if(in_.begin(), in_.end(), [](const Section& s) { return !group_path(s.path); }));
        const std::string ready = ready_ == 0       ? "nenhum texto pronto"
                                  : ready_ == texts ? "todos os textos prontos"
                                                    : text::count(ready_, "texto pronto", "textos prontos");
        ui::field(a, 0, 2, label, a.w(), "Autoria", text::join(work_.authors, "; "),
                  work_.authors.empty() ? Ink::Alert : Ink::Text);
        const std::string volume = n_words_label(ready);
        const int top = 3;
        const int n_calls = int(in_.size()), n_audit = int(findings_.size()), n_out = int(out_.size());
        // The calls are the work: they receive the spare lines first.
        const auto heights = ui::distribute(a.h() - top, {{3, std::max(1, n_calls) + 3, 0, 0},
                                                          {3, std::max(1, n_audit) + 3, 0, 1},
                                                          {3, std::max(1, n_out) + 3, 1, 2}});
        int y = top;
        const auto zone = [&](Zone z, const std::string& title, const std::string& count, ui::Table& table,
                              int height) {
            if (height < 3) return;
            ui::section(a, 0, y + 1, a.w(), title, count, zone_ == z);
            table.draw(a.sub(0, y + 2, a.w(), height - 2), zone_ == z, [this, z, &table](int row) {
                zone_ = z;
                table.cursor = row;
            });
            y += height;
        };
        zone(Calls, "CHAMADAS", volume, calls_, heights[0]);
        zone(Audit, rigor_ ? "AUDITORIA RIGOROSA" : "AUDITORIA", audit_count(), audit_, heights[1]);
        const bool groups_out =
            std::any_of(out_.begin(), out_.end(), [](const Section& s) { return group_path(s.path); });
        zone(Available, anchor_catalog_.empty() ? "DISPONÍVEIS" : "FRAGMENTOS",
             !anchor_catalog_.empty() ? text::count(n_out, "fragmento", "fragmentos")
             : n_out ? (groups_out ? text::count(n_out, "chamada", "chamadas") : text::count(n_out, "texto", "textos"))
                     : "",
             available_, heights[2]);
    }
    bool key(const Key& k) override {
        if (!issue_.empty()) return false;
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = static_cast<Zone>((zone_ + (k.is(Key::Tab) ? 1 : 2)) % 3);
            return true;
        }
        if (k.is(U'n') || k.is(Key::F2)) {
            app.open(scriptorium_new(app));
            return true;
        }
        if (k.is(U'x')) {
            app.open(scriptorium_export(app, slug_));
            return true;
        }
        if (k.is(U'Z')) {
            app.open(scriptorium_editions(app, slug_));
            return true;
        }
        if (k.is(U'Y')) {
            app.open(scriptorium_exemplars(app, slug_));
            return true;
        }
        if (k.is(U'V')) {
            if (!work_.editorial.exemplar.empty())
                app.ask("scriptorium composicao previa --obra " + slug_ + " ");
            else
                run_command(app, "scriptorium composicao previa", {}, {{"obra", slug_}});
            return true;
        }
        if (k.is(U'A')) {
            run_command(app, "scriptorium composicao grava", {}, {{"obra", slug_}});
            return true;
        }
        if (k.is(U'T')) {
            app.ask("scriptorium composicao intitula --obra " + slug_ + " ");
            return true;
        }
        if (k.is(U'D')) {
            app.open(scriptorium_editorial(app, slug_));
            return true;
        }
        if (k.is(U'C')) {
            app.open(scriptorium_authors(app, slug_));
            return true;
        }
        if (k.is(U'O')) {
            app.open(scriptorium_works(app));
            return true;
        }
        if (k.is(U'E')) {
            app.edit(work_.file, 1);
            return true;
        }
        if (k.is(U'G')) {  // a generated element, placed where its kind belongs (SCR-003)
            app.ask("scriptorium composicao elemento " +
                    std::string(slug_ == kMainWork ? "" : "--obra " + slug_ + " "));
            return true;
        }
        const std::string option = slug_ == kMainWork ? "" : "--obra " + slug_ + " ";
        if (k.is(U'P')) {
            if (!anchor_catalog_.empty()) {
                anchor_catalog_.clear();
            } else if (const Section* s = selected(); s && manuscript_path(source_path(s->path))) {
                anchor_catalog_ = source_path(s->path);
            } else {
                app.say(Tone::Info, "Selecione um texto de redação.");
                return true;
            }
            zone_ = Available;
            available_.cursor = 0;
            refresh();
            if (!anchor_catalog_.empty() && out_.empty())
                app.say(Tone::Info, "Nenhum fragmento disponível. Defina CUSTOM_ID no texto; P volta aos textos.");
            return true;
        }
        if (k.is(U'I')) {
            if (const Section* s = selected(); s && manuscript_path(source_path(s->path)))
                app.ask("scriptorium composicao fragmento " + option + quoted_path(source_path(s->path)) + " ");
            else
                app.say(Tone::Info, "Selecione um texto de redação.");
            return true;
        }
        if (k.is(U'H')) {
            app.ask("scriptorium composicao grupo " + option);
            return true;
        }
        if (k.is(U'K') || k.is(U'J')) {
            app.ask(std::string(k.is(U'K') ? "scriptorium composicao tipo " : "scriptorium composicao norma ") +
                    option);
            return true;
        }
        if (k.is(U'S') || k.is(U'F') || k.is(U'L')) {
            if (const Section* s = selected(); s && !s->missing && !element_path(s->path)) {
                if (k.is(U'S')) {
                    if (group_path(s->path))
                        app.say(Tone::Info, "Grupo editorial sem estado de escrita.");
                    else
                        app.ask("scriptorium estado " + quoted_path(source_path(s->path)) + " ");
                } else if (s->included)
                    app.ask(std::string(k.is(U'F') ? "scriptorium composicao papel "
                                                   : "scriptorium composicao titulo-texto ") +
                            option + quoted_path(s->path) + " ");
                else
                    app.say(Tone::Info, "Inclua o texto na obra para definir o papel ou título editorial.");
            }
            return true;
        }
        if (k.is(U'M') && zone_ == Calls) {
            if (const Section* s = selected())
                app.ask("scriptorium compoe " + option + quoted_path(s->id.empty() ? s->path : s->id) +
                        " --acao mover ");
            return true;
        }
        if ((k.is(U'<') || k.is(U'>')) && zone_ == Calls) {
            if (const Section* s = selected()) {
                const std::string path = s->path;
                if (run_command(app, "scriptorium compoe", {path},
                                {{"acao", k.is(U'<') ? "promover" : "rebaixar"}, {"obra", slug_}}))
                    for (size_t i = 0; i < in_.size(); ++i)
                        if (in_[i].path == path) calls_.cursor = int(i);
            }
            return true;
        }
        const Key key = k.is(Key::F4) ? Key::of(U'e') : k;
        if (zone_ == Audit) {
            if (k.is(U'R')) {
                rigor_ = !rigor_;
                audit_.clear_pending();
                audit_.cursor = 0;
                refresh();
                return true;
            }
            if (k.is(U'a')) {
                if (!findings_.empty())
                    app.ask("scriptorium composicao aceita " + option +
                            findings_[static_cast<size_t>(audit_.cursor)].id + " --motivo ");
                return true;
            }
            const auto r = audit_.handle(key);
            std::vector<std::pair<size_t, char>> ops;
            for (auto [i, o] : r.run)
                if (i >= 0 && i < int(findings_.size())) ops.emplace_back(size_t(i), o);
            if (r.activated && !findings_.empty()) ops.emplace_back(size_t(audit_.cursor), 's');
            for (auto& [i, o] : ops) {
                const Finding& f = findings_[i];
                // The editor opens at the line of the finding (SCR-004); the reader, at the text.
                if (o == 'e' && f.line > 0 && !element_path(f.path))
                    app.edit(f.path, f.line);
                else
                    open_text(f.path, o == 'e');
                break;
            }
            return r.handled;
        }
        ui::Table& table = zone_ == Calls ? calls_ : available_;
        const std::vector<Section>& rows = zone_ == Calls ? in_ : out_;
        const auto r = table.handle(key);
        if (r.activated && zone_ == Calls) {
            const Section* call = selected();
            app.open(scriptorium_reader(app, work_address(slug_), false, 0,
                                        call ? (element_path(call->path) || call->id.empty() ? call->path : call->id)
                                             : std::string()));
            return true;
        }
        std::vector<std::pair<std::string, char>> ops;  // paths first: a command refreshes the rows
        for (auto [i, o] : r.run)
            if (i >= 0 && i < int(rows.size())) ops.emplace_back(rows[size_t(i)].path, o);
        if (r.activated && zone_ == Available && !rows.empty()) ops.emplace_back(rows[size_t(table.cursor)].path, 'i');
        for (auto& [path, o] : ops) {
            if (o == 's' || o == 'e') {
                open_text(path, o == 'e');
                break;
            }
            if (o == 'i' && fragment_address(path) &&
                std::none_of(work_.sections.begin(), work_.sections.end(),
                             [&](const Section& s) { return s.path == path; })) {
                run_command(app, "scriptorium composicao fragmento", {source_path(path), anchor_id(path)},
                            {{"obra", slug_}});
                break;
            }
            const std::string action = o == 'i' ? "incluir" : o == 'r' ? "excluir" : o == 'u' ? "subir" : "descer";
            std::map<std::string, std::string, std::less<>> opts{{"acao", action}, {"obra", slug_}};
            if (o == 'r' || o == 'i') opts["subarvore"] = "";
            if (!run_command(app, "scriptorium compoe", {path}, opts)) break;
            if (o == 'u' || o == 'b')
                for (size_t i = 0; i < in_.size(); ++i)
                    if (in_[i].path == path) calls_.cursor = int(i);
        }
        return r.handled;
    }

private:
    enum Zone { Calls, Audit, Available };
    std::string slug_, issue_, anchor_catalog_;
    size_t works_ = 1;

    ui::Row cells(const Section& s) const {
        if (element_path(s.path)) {  // made at the export (SCR-003): no file, no words, always ready
            const genres::Genre* e = genres::element(s.path.substr(kElement.size()));
            return {{{"gerado", Ink::Muted},
                     {std::string(e ? e->brief : "elemento"), Ink::Label},
                     {s.display_title(), Ink::Text},
                     {std::string(glyphs().dash), Ink::Muted},
                     {!s.included && !s.id.empty() ? "retirada" : std::string(e ? e->help : ""), Ink::Muted}},
                    s.path};
        }
        if (group_path(s.path))
            return {{{"grupo", Ink::Muted},
                     {s.role == "capitulo"   ? "capítulo"
                      : s.role == "secao"    ? "seção"
                      : s.role == "subsecao" ? "subseção"
                                             : s.role,
                      Ink::Label},
                     {std::string(size_t(std::clamp(s.level - 1, 0, 5)) * 2, ' ') + s.display_title(), Ink::Text},
                     {std::string(glyphs().dash), Ink::Muted},
                     {s.included ? "estrutura" : "retirada", Ink::Muted}},
                    s.path};
        const genres::Genre* g = genres::find(s.editorial_role());
        const auto it = words_.find(s.path);
        const bool error = it != words_.end() && it->second.error;
        const auto state = genres::parse_state(s.state).value_or(genres::State::Draft);
        ui::Value st =
            s.missing                      ? ui::Value{"ausente", Ink::Alert}
            : !s.included && !s.id.empty() ? ui::Value{"retirada", Ink::Muted}
            : error                        ? ui::Value{"revisar", Ink::Alert}
                    : ui::Value{std::string(genres::state_label(state)), state == genres::State::Ready    ? Ink::Good
                                                                         : state == genres::State::Review ? Ink::Text
                                                                                                          : Ink::Label};
        return {{{fragment_address(s.path) ? "#" + anchor_id(s.path) : files::name(s.path), Ink::Link},
                 {std::string(g ? g->brief : "texto"), Ink::Label},
                 {std::string(size_t(std::clamp(s.level - 1, 0, 5)) * 2, ' ') + s.display_title(), Ink::Text},
                 {it == words_.end() || !it->second.words ? std::string(glyphs().dash) : number(it->second.words),
                  Ink::Text},
                 st},
                s.path};
    }
    const Section* selected() const {
        if (zone_ == Calls && !in_.empty()) return &in_[size_t(calls_.cursor)];
        if (zone_ == Available && !out_.empty()) return &out_[size_t(available_.cursor)];
        return nullptr;
    }
    std::string n_words_label(const std::string& ready) const {
        if (in_.empty()) return {};
        const long groups = std::count_if(in_.begin(), in_.end(), [](const Section& s) { return group_path(s.path); });
        return text::count(long(in_.size()) - groups, "texto", "textos") +
               (groups ? ", " + text::count(groups, "grupo", "grupos") : "") + ", " +
               text::count(total_, "palavra", "palavras") + ", " + ready;
    }
    std::string audit_count() const {
        long critical = 0, warning = 0, accepted = 0;
        for (const Finding& f : findings_) (f.critical ? critical : f.accepted ? accepted : warning)++;
        return text::tally(
            {{critical, "crítico", "críticos"}, {warning, "aviso", "avisos"}, {accepted, "aceito", "aceitos"}});
    }
    void open_text(const std::string& path, bool edit) {
        if (group_path(path)) {
            if (!edit) {
                const auto row = std::find_if(in_.begin(), in_.end(), [&](const Section& s) { return s.path == path; });
                app.open(
                    scriptorium_reader(app, work_address(slug_), false, 0, row == in_.end() ? std::string() : row->id));
            } else {
                const auto row = std::find_if(in_.begin(), in_.end(), [&](const Section& s) { return s.path == path; });
                if (row == in_.end())
                    app.say(Tone::Info, "Reinclua o grupo para editar seu cabeçalho.");
                else
                    app.edit(work_.file, row->composition_line);
            }
            return;
        }
        if (element_path(path)) {
            app.say(Tone::Info, "Elemento gerado na exportação, da ficha e da obra: não tem texto para abrir.");
            return;
        }
        if (fragment_address(path)) {
            if (edit) {
                const auto is = [&](const Section& s) { return s.path == path; };
                const auto in = std::find_if(in_.begin(), in_.end(), is);
                const auto out = std::find_if(out_.begin(), out_.end(), is);
                const int line = in != in_.end() ? in->title_line : out != out_.end() ? out->title_line : 1;
                app.edit(source_path(path), std::max(1, line));
            } else
                app.open(scriptorium_reader(app, path));
            return;
        }
        if (edit || !manuscript_path(path)) {
            app.edit(path, 1);
            return;
        }
        app.open(scriptorium_reader(app, path));
    }

    Zone zone_ = Calls;
    bool rigor_ = false;
    Work work_;
    std::vector<Section> in_, out_;
    std::vector<Finding> findings_;
    std::map<std::string, Manuscript> words_;
    long total_ = 0;
    int ready_ = 0;
    ui::Table calls_, audit_, available_;
};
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
Made scriptorium_library(App& a, std::string p, int l) { return std::make_unique<Library>(a, std::move(p), l); }
Made scriptorium_composition(App& a, std::string work) { return std::make_unique<Composition>(a, std::move(work)); }
Made scriptorium_export(App& a, std::string work) { return std::make_unique<Export>(a, std::move(work)); }
Made scriptorium_editorial(App& a, std::string work) { return std::make_unique<EditorialForm>(a, std::move(work)); }
Made scriptorium_authors(App& a, std::string work) { return std::make_unique<Authors>(a, std::move(work)); }
Made scriptorium_exemplars(App& a, std::string work) { return std::make_unique<Exemplars>(a, std::move(work)); }
Made scriptorium_editions(App& a, std::string work) { return std::make_unique<Editions>(a, std::move(work)); }
Made scriptorium_works(App& a) { return std::make_unique<Works>(a); }
}  // namespace studium::panels
