// The library of materials of the Scriptorium (STU142) and the final composition of a work (STU143).
#include "panels/panels.hpp"
#include "panels/common.hpp"
#include "core/scriptorium.hpp"
#include "core/dicionario.hpp"
#include "core/edicoes.hpp"
#include "core/genres.hpp"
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
    Composition(App& a, std::string work, std::string focus) : Panel(a), slug_(std::move(work)) {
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
        calls_.empty = "Obra vazia: os textos fora dela estão em DISPONÍVEIS; i inclui, n cria um.";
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
        available_.empty = "Todos os textos estão na obra. n cria um depois da chamada escolhida.";
        refresh();
        // An empty work opens on the texts that can go into it: i, the first thing to do, is at hand.
        if (in_.empty() && !out_.empty()) zone_ = Available;
        if (!focus.empty()) restore(focus);
    }
    std::string place() const override {
        const Section* s = selected();
        return s ? s->path : std::string();
    }
    bool restore(std::string_view key) override {
        for (size_t i = 0; i < in_.size(); ++i)
            if (in_[i].path == key || (!in_[i].id.empty() && in_[i].id == key)) {
                zone_ = Calls;
                calls_.cursor = row_of(i);
                return true;
            }
        for (size_t i = 0; i < out_.size(); ++i)
            if (out_[i].path == key) {
                zone_ = Available;
                available_.cursor = int(i);
                return true;
            }
        return false;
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
            case Calls: return (outline_ ? "SUMÁRIO " : "CHAMADAS ") + calls_.position();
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
        if (const Section* s = selected()) {
            if (zone_ == Available) return s->path + "  · fora da obra: i o põe nela";
            if (group_path(s->path)) return s->path + "  · grupo sem texto: F4 lhe dá uma introdução";
            return s->path;
        }
        return work_.file;
    }
    std::vector<KeyHint> hints() const override {
        std::vector<KeyHint> h = {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}};
        if (!issue_.empty()) return h;
        // What the zone does first; then the calls to write, when they are not written yet; then making the work.
        if (!work_.written || !work_.current || work_.legacy) h.push_back({"A", "", "Gravar chamadas"});
        if (zone_ == Available)
            h.push_back({"i", "", "Incluir"});
        else if (zone_ == Calls && outline_)
            h.push_back({"h", "", "Só chamadas"});
        else if (zone_ == Calls)
            h.push_back({"u/b", "", "Ordenar"});
        else
            h.push_back({"R", "", rigor_ ? "Auditoria comum" : "Auditoria rigorosa"});
        if (zone_ != Audit) h.push_back({"F2", "n", "Novo texto"});
        h.push_back({"x", "", "Exportar"});
        if (zone_ == Calls && !outline_) h.push_back({"h", "", "Sumário"});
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
        // By what the person is doing: putting texts in, ordering them, the call, the work, making it. Every key
        // the screen had is still here.
        return {{"", "PÔR TEXTOS NA OBRA"},
                {"Tab", "chamadas, auditoria e disponíveis; em DISPONÍVEIS ficam os textos fora da obra"},
                {"i", "põe na obra o texto da linha, ou a chamada retirada com as de baixo dela"},
                {"n  F2", "cria um texto já na obra, logo depois da chamada da linha, no mesmo nível"},
                {"r Enter", "tira a chamada da obra, com as de baixo; os textos ficam no Scriptorium"},
                {"", "ORDEM, CAPÍTULOS E SEÇÕES"},
                {"u b", "sobe ou desce a chamada entre as irmãs, com o que está abaixo dela"},
                {">", "põe a chamada dentro da de cima: o capítulo vira seção dela, a seção vira subseção"},
                {"<", "tira a chamada de dentro da de cima: a subseção vira seção, a seção vira capítulo"},
                {"M", "leva a chamada e o que está abaixo dela para dentro de outra (--pai) ou para a raiz"},
                {"H", "cria um capítulo ou uma parte sem texto (grupo), para reunir outras chamadas"},
                {"F4 e", "edita o texto da linha; num grupo, lhe dá um texto de introdução, antes das seções"},
                {"Papel", "sem papel declarado, a coluna diz o que o nível faz do texto nesta obra"},
                {"h", "sumário: as chamadas e, abaixo de cada texto, os títulos de dentro dele, com o número e o "
                      "nível que terão; F4 num título abre o texto ali; h volta às chamadas"},
                {"", "A CHAMADA"},
                {"s", "lê só o texto da linha"},
                {"Enter", "lê a obra inteira a partir da chamada selecionada"},
                {"S", "estado do texto: rascunho, revisao ou pronto"},
                {"F", "papel editorial da chamada, independente do texto original"},
                {"L", "título editorial da chamada; --herdar restaura o original"},
                {"P", "abre ou fecha os fragmentos do texto selecionado na zona de disponíveis"},
                {"I", "inclui fragmento por CUSTOM_ID; retire antes a chamada integral"},
                {"scriptorium rodape insere", "inserir rodapé em linha e coluna; --nota confere trecho publicável"},
                {"", "A OBRA"},
                {"T", "título da obra"},
                {"K", "tipo editorial da obra"},
                {"J", "norma CSL da obra"},
                {"G", "põe um elemento gerado: capa, folha de rosto, sumário, listas, referências, glossário, índice"},
                {"scriptorium composicao sumario <níveis>", "profundidade do sumário de 1 a 6 nesta obra"},
                {"C", "autoria editorial da obra (STU148)"},
                {"scriptorium autoria lista", "consultar autoria da obra"},
                {"scriptorium autoria herda", "voltar à autoria do projeto"},
                {"D", "ficha editorial da obra (STU149)"},
                {"O", "as obras do projeto: um livro e um artigo dos mesmos textos (STU147)"},
                {"", "AUDITORIA"},
                {"R", "na auditoria, alterna a conferência comum e rigorosa; para exportar sob rigor, use --rigor"},
                {"a", "na auditoria, prepara o aceite motivado do achado selecionado"},
                {"", "FAZER A OBRA"},
                {"x", "exporta a obra: Org, LaTeX, PDF, ODT, DOCX, HTML"},
                {"V", "gera prévia PDF local e abre o visualizador; não substitui exportações"},
                {"Z", "edições congeladas desta obra (STU184)"},
                {"Y", "Exemplaria: catálogo local de modelos LaTeX (STU185)"},
                {"", "O ARQUIVO DA OBRA"},
                {"A", "grava ou regrava o arquivo único de chamadas"},
                {"E", "edita o arquivo único; Emacs e Pandoc o exportam como está"},
                {"scriptorium composicao migra", "adotar metadados legados e identificar chamadas"},
                {"scriptorium composicao migra --todas", "conferir plano para todas as obras; --confirmar aplica"},
                {"scriptorium compoe <id> --acao incluir --raiz", "reincluir sem o pai anterior"}};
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
        lines_.clear();
        std::vector<int> ranks;
        for (size_t i = 0; i < in_.size(); ++i) {
            const Section& s = in_[i];
            auto row = cells(s);
            ranks.resize(size_t(std::clamp(s.level, 1, 6)), 0);
            ++ranks.back();
            std::vector<std::string> parts;
            for (int n : ranks) parts.push_back(std::to_string(n));
            const std::string number = text::join(parts, ".");
            row.values.insert(row.values.begin(), {number, Ink::Muted});
            calls_.rows.push_back(std::move(row));
            lines_.push_back({i, 0});
            const auto it = words_.find(s.path);
            if (it != words_.end()) total_ += it->second.words;
            if (s.state == "pronto" && !s.missing && !group_path(s.path)) ++ready_;
            if (outline_ && it != words_.end()) add_headings(i, number, it->second);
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
        const int n_calls = int(calls_.rows.size()), n_audit = int(findings_.size()), n_out = int(out_.size());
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
        zone(Calls, outline_ ? "SUMÁRIO" : "CHAMADAS", volume, calls_, heights[0]);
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
        if (k.is(U'n') || k.is(Key::F2)) {  // a new text, in this work, right after the call chosen
            const Section* s = zone_ == Calls ? selected() : nullptr;
            app.open(scriptorium_new(app, slug_, s ? (s->id.empty() ? s->path : s->id) : std::string()));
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
        if (k.is(U'h')) {  // the outline: the headings inside each text shown, or hidden, as h does in catalogues
            const Section* s = zone_ == Calls ? selected() : nullptr;
            const std::string keep = s ? s->path : std::string();
            outline_ = !outline_;
            refresh();
            if (!keep.empty()) restore(keep);
            app.say(Tone::Info, outline_ ? "Sumário: os títulos de dentro de cada texto mudam no próprio texto (F4)."
                                         : "Só as chamadas: u, b, < e > mudam a obra.");
            return true;
        }
        const bool heading = zone_ == Calls && !lines_.empty() && lines_[size_t(calls_.cursor)].second > 0;
        if (outline_ && zone_ == Calls &&
            (k.is(U'u') || k.is(U'b') || k.is(U'r') || k.is(U'<') || k.is(U'>') || k.is(U'M'))) {
            app.say(Tone::Info, "No sumário, a obra não muda: h volta às chamadas.");
            return true;
        }
        if (heading && (k.is(Key::F4) || k.is(U'e'))) {  // the heading, at its line in its text
            const Section& s = in_[lines_[size_t(calls_.cursor)].first];
            app.edit(source_path(s.path), lines_[size_t(calls_.cursor)].second);
            return true;
        }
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
                        if (in_[i].path == path) calls_.cursor = row_of(i);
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
        // A row of the calls is a call, or, in the outline, a heading of the call above it.
        const auto row_call = [&](int row) { return zone_ == Calls ? int(lines_[size_t(row)].first) : row; };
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
            if (i >= 0 && i < int(table.rows.size())) ops.emplace_back(rows[size_t(row_call(i))].path, o);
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
                    if (in_[i].path == path) calls_.cursor = row_of(i);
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
        // A text with no form nor role of its own is what its level makes it in this kind of work: capítulo,
        // seção, subseção. Said in a softer ink, since nothing was declared.
        const bool plain = s.role.empty() && (!g || g->key == "texto");
        const ui::Value role = plain ? ui::Value{structural_name(work_.kind, s.level), Ink::Muted}
                                     : ui::Value{std::string(g ? g->brief : "texto"), Ink::Label};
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
                 s.included ? role : ui::Value{std::string(g ? g->brief : "texto"), Ink::Label},
                 {std::string(size_t(std::clamp(s.level - 1, 0, 5)) * 2, ' ') + s.display_title(), Ink::Text},
                 {it == words_.end() || !it->second.words ? std::string(glyphs().dash) : number(it->second.words),
                  Ink::Text},
                 st},
                s.path};
    }
    const Section* selected() const {
        if (zone_ == Calls && !in_.empty()) return &in_[lines_[size_t(calls_.cursor)].first];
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
                // A group has no text to edit: F4 offers it one, its introduction, which comes before the
                // sections. The heading itself is edited in the work's file (E).
                const auto row = std::find_if(in_.begin(), in_.end(), [&](const Section& s) { return s.path == path; });
                if (row == in_.end())
                    app.say(Tone::Info, "Reinclua o grupo para lhe dar um texto.");
                else
                    app.ask("scriptorium composicao introducao " +
                            std::string(slug_ == kMainWork ? "" : "--obra " + slug_ + " ") + quoted_path(path) +
                            " --abrir");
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

    // The row of a call in the table of the calls, which in the outline has the headings of each text too.
    int row_of(size_t call) const {
        for (size_t row = 0; row < lines_.size(); ++row)
            if (lines_[row].first == call && lines_[row].second == 0) return int(row);
        return 0;
    }
    // The headings inside a text, under its call: numbered from the call's number, named by the level they will
    // have in this kind of work, read from the compiled text (what is private stays out).
    void add_headings(size_t call, const std::string& number, const Manuscript& m) {
        const Section& s = in_[call];
        if (group_path(s.path) || element_path(s.path)) return;
        int top = 0;
        for (const Block& b : m.blocks)
            if (b.kind == Kind::Heading && (!top || b.heading_level < top)) top = b.heading_level;
        std::vector<int> ranks;
        for (const Block& b : m.blocks) {
            if (b.kind != Kind::Heading) continue;
            const int depth = std::clamp(b.heading_level - top + 1, 1, 6);
            ranks.resize(size_t(depth), 0);
            ++ranks.back();
            std::vector<std::string> parts = {number};
            for (int n : ranks) parts.push_back(std::to_string(n));
            const int level = s.level + depth;
            calls_.rows.push_back({{{text::join(parts, "."), Ink::Faint},
                                    {"", Ink::Faint},
                                    {structural_name(work_.kind, level), Ink::Faint},
                                    {std::string(size_t(std::clamp(level - 1, 0, 5)) * 2, ' ') + b.content, Ink::Muted},
                                    {"", Ink::Faint},
                                    {"no texto", Ink::Faint}},
                                   s.path + "#" + std::to_string(b.origin.line)});
            lines_.push_back({call, std::max(1, b.origin.line)});
        }
    }

    Zone zone_ = Calls;
    bool rigor_ = false, outline_ = false;
    std::vector<std::pair<size_t, int>> lines_;  // each row of the calls: its call, and the heading's line or 0
    Work work_;
    std::vector<Section> in_, out_;
    std::vector<Finding> findings_;
    std::map<std::string, Manuscript> words_;
    long total_ = 0;
    int ready_ = 0;
    ui::Table calls_, audit_, available_;
};
}  // namespace
Made scriptorium_library(App& a, std::string p, int l) { return std::make_unique<Library>(a, std::move(p), l); }
Made scriptorium_composition(App& a, std::string work, std::string focus) {
    return std::make_unique<Composition>(a, std::move(work), std::move(focus));
}
}  // namespace studium::panels
