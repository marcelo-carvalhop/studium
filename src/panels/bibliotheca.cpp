// Bibliotheca uses the same frame, tables, form and pager as the other modules.
#include "panels/panels.hpp"
#include "panels/common.hpp"
#include "core/bibliotheca.hpp"
#include "core/notae.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "ui/form.hpp"
#include <algorithm>

namespace studium::panels {
namespace {
bool invoke(App& app, std::string_view name, Arguments a = {}) {
    for (const auto& c : commands())
        if (c.name == name) return app.execute(c, a);
    return false;
}
Arguments args(std::string key) {
    Arguments a;
    a.words.push_back(std::move(key));
    return a;
}
std::string status(const bib::Record& r) {
    return !r.problem.empty()                  ? "ilegível"
           : r.legacy                          ? "legada"
           : !r.data.str("fundida_em").empty() ? "incorporada"
           : r.retired()                       ? "retirada"
           : r.missing                         ? "sem fonte"
                                               : "ativa";
}
std::string type_label(const bib::Record& r) {
    for (auto& [type, label] : bib::types())
        if (type == r.get("type")) return label;
    return r.get("type");
}
class Catalogue : public Panel {
public:
    explicit Catalogue(App& a, const Arguments& initial) : Panel(a), criteria_(initial) {
        for (auto& [k, v] : initial.options)
            if (k != "projeto" && k != "json") {
                if (!filter_.empty()) filter_ += "; ";
                filter_ += k + (k == "ativas" || k == "sem-fonte" || k == "nao-consultadas" ? "" : "=" + v);
            }
        table_.columns = {{"Chave", 18, false, 1},      {"Título", 0, false, 0, 18}, {"Autoria", 18, false, 3},
                          {"Ano", 4, false, 2},         {"Estado", 9, false, 0},     {"Leitura", 13, false, 1},
                          {"Últ. cons.", 10, false, 3}, {"Etiquetas", 17, false, 5}};
        table_.explain("Chave", "chave de citação, usada como [cite:@chave] nos textos");
        table_.explain("Título", "título da obra referenciada");
        table_.explain("Autoria", "autoria como registrada na referência");
        table_.explain("Ano", "ano de publicação");
        table_.explain("Estado", "ativa, sem fonte, legada (sem cadastro), retirada, incorporada, ilegível");
        table_.explain("Leitura", "estado de leitura que você registrou");
        table_.explain("Últ. cons.", "data da última consulta de metadados por identificador");
        table_.explain("Etiquetas", "etiquetas da referência");
        table_.operations = {
            {'s', "fonte"}, {'f', "ficha"}, {'e', "editar"}, {'d', "retirar", true}, {'r', "restaurar", true}};
        table_.empty = "Nenhuma referência. F2 cria um registro com sua fonte.";
        refresh();
    }
    int code() const override { return 110; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table_.explained(); }
    std::string title() const override { return "Bibliotheca"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F3", "q", "Voltar"},  {"F2", "n", "Nova"},        {"i", "", "Importar"},
                {"F4", "e", "Editar"}, {"Enter", "", "Ficha"}, {"h", "", "Retiradas"},     {"b", "", "Filtrar"},
                {"L", "", "Leitura"},  {"A", "", "Auditoria"}, {"I", "", "Identificador"}, {"D", "", "DOI"},
                {"x", "", "Exportar"}, {"c", "", "Estilos"},   {"F7", "", "Acima"},        {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"", "TRAZER REFERÊNCIAS"},
                {"n  F2", "cadastra uma referência com a sua fonte"},
                {"i  p", "importa um arquivo de Downloads: PDF, BibTeX, RIS ou CSL JSON (STU118)"},
                {"D", "importa por DOI (arquivo opcional; sem fonte fica pendente)"},
                {"I", "importa por identificador exato: doi, pmid, isbn ou arxiv"},
                {"", "LER E ANOTAR"},
                {"f  Enter", "abre a ficha"},
                {"s", "abre a fonte local"},
                {"L", "define a leitura: nao-lido, em-leitura, lido, analisado ou nao-informado"},
                {"m", "abre os fichamentos existentes"},
                {"", "ORGANIZAR"},
                {"e  F4", "altera os metadados"},
                {"d  Enter", "retira sem excluir; r restaura"},
                {"h", "mostra ou oculta as retiradas"},
                {"b",
                 "busca livre ou filtros: autor=Silva; tipo=article; ano=2020; periodico=Nature; de=2010; ate=2025; "
                 "leitura=em-leitura; sem-fonte; nao-consultadas"},
                {"t", "lista as etiquetas cadastradas"},
                {"", "CONFERIR E EXPORTAR"},
                {"A", "auditoria local de fontes, metadados, duplicatas e citações (STU117)"},
                {"x", "exporta; informe formato e saída na linha de comando"},
                {"c", "estilos CSL (STU116)"}};
    }
    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string status() const override { return "REFERÊNCIAS " + table_.position(); }
    std::string help() const override {
        if (filtering_) return "Ex.: autor=Silva; tipo=article; ano=2020. Enter aplica; Esc limpa.";
        auto pending = table_.pending_text();
        if (!pending.empty()) return pending;
        if (const std::string column = table_.column_help(); !column.empty()) return column;
        if (!filter_.empty()) return "Filtro aplicado. b altera; Esc no campo limpa.";
        return "Op: s fonte, f ficha, e editar, d retirar, r restaurar. b filtra.";
    }
    void refresh() override {
        auto keep = rows_.empty() ? "" : rows_[static_cast<size_t>(table_.cursor)].key;
        all_ = bib::list(app.workspace(), app.session().id());
        table_.clear_pending();
        fill(keep);
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "REFERÊNCIAS", count_, true);
        if (filtering_) {
            ui::leader(a, 0, 1, 16, "Filtro", Ink::Focus);
            filter_edit_.draw(a, 18, 1, a.w() - 18, true, Ink::Text);
        } else
            ui::field(a, 0, 1, 16, a.w(), "Filtro", filter_.empty() ? std::string(glyphs().dash) : filter_, Ink::Label);
        ui::field(a, 0, 2, 16, a.w(), "Visibilidade", hide_ ? "oculta retiradas" : "inclui retiradas", Ink::Label);
        table_.draw(a.sub(0, 4, a.w(), a.h() - 4), !filtering_, [this](int row) { table_.cursor = row; });
    }
    bool typing() const override { return filtering_; }
    bool key(const Key& k) override {
        if (filtering_) {
            if (k.is(Key::Escape)) {
                filtering_ = false;
                filter_.clear();
                criteria_ = {};
                fill("");
                return true;
            }
            if (k.is(Key::Enter)) {
                app.attempt([&] {
                    auto next = bib::parse_filter(filter_edit_.text);
                    for (auto& r : all_) bib::matches(r, next);
                    criteria_ = next;
                    filtering_ = false;
                    filter_ = filter_edit_.text;
                    fill("");
                });
                return true;
            }
            return filter_edit_.handle(k);
        }
        if (k.is(Key::F2) || k.is(U'n') || k.is(U'a')) {
            app.open(bib_form(app));
            return true;
        }
        if (k.is(U'h')) {
            hide_ = !hide_;
            fill("");
            return true;
        }
        if (k.is(U'b')) {
            filtering_ = true;
            filter_edit_.set(filter_);
            return true;
        }
        if (k.is(U'L') && !rows_.empty()) {
            app.ask("referencia leitura " + rows_[table_.cursor].key + " ");
            return true;
        }
        if (k.is(U'A')) {
            invoke(app, "referencia auditoria");
            return true;
        }
        if (k.is(U'I')) {
            app.ask("referencia importa-id ");
            return true;
        }
        if (k.is(U'D')) {
            app.ask("referencia importa-doi ");
            return true;
        }
        if (k.is(U'i') || k.is(U'p')) {  // a file from Downloads; the shell has referencia importa and importa-pdf
            app.open(bib_import(app));
            return true;
        }
        if (k.is(U'c')) {
            app.open(bib_styles(app));
            return true;
        }
        if (k.is(U'x')) {
            app.ask("referencia exporta ");
            return true;
        }
        if (k.is(U't')) {
            invoke(app, "referencia etiquetas");
            return true;
        }
        if (k.is(U'm')) {
            app.open(module(app, 0, "Bibliotheca/Fichamentos"));
            return true;
        }
        if (k.is(U'o') && !rows_.empty()) {
            operate(rows_[table_.cursor].key, 'f');
            return true;
        }
        if (k.is(U'u')) {
            app.back();
            return true;
        }
        if (k.is(Key::F4) && !rows_.empty()) {
            operate(rows_[table_.cursor].key, 'e');
            return true;
        }
        const auto result = table_.handle(k);
        std::vector<std::pair<std::string, char>> batch;
        for (auto [row, op] : result.run)
            if (row >= 0 && row < int(rows_.size())) batch.emplace_back(rows_[row].key, op);
        for (auto& [id, op] : batch) operate(id, op);
        if (result.activated && !rows_.empty()) operate(rows_[table_.cursor].key, 'f');
        return result.handled;
    }

private:
    void fill(const std::string& keep) {
        rows_.clear();
        table_.rows.clear();
        table_.clear_pending();
        table_.empty = filter_.empty() ? "Nenhuma referência. F2 cria um registro com sua fonte."
                                       : "Nenhuma referência corresponde ao filtro. b altera.";
        int active = 0, retired = 0, legacy = 0, missing = 0, unreadable = 0;
        for (auto& r : all_) {
            if (!r.problem.empty())
                ++unreadable;
            else if (r.legacy)
                ++legacy;
            else if (r.retired())
                ++retired;
            else if (r.missing)
                ++missing;
            else
                ++active;
            if (hide_ && r.retired()) continue;
            if (!bib::matches(r, criteria_)) continue;
            rows_.push_back(r);
            uint8_t attr = r.retired() ? kStrike : kPlain;
            auto val = [&](std::string text, Ink ink) {
                return ui::Value{std::move(text), r.retired() ? Ink::Muted : ink, attr};
            };
            auto last = r.last_consulted.empty() ? std::string(glyphs().dash) : r.last_consulted.substr(0, 10);
            if (!r.last_consulted.empty())
                if (auto day = Date::parse(last, app.today())) last = day->br();
            table_.rows.push_back({{val(r.key, Ink::Cite),
                                    val(r.get("title"), Ink::Text),
                                    val(r.get("author"), Ink::Label),
                                    val(r.get("date").substr(0, 4), Ink::Label),
                                    {::studium::panels::status(r), !r.problem.empty()      ? Ink::Alert
                                                                   : r.legacy || r.missing ? Ink::Warn
                                                                   : r.retired()           ? Ink::Muted
                                                                                           : Ink::Good},
                                    val(bib::reading_label(r), Ink::Label),
                                    val(last, Ink::Label),
                                    val(r.get("tags"), Ink::Label)}});
            table_.rows.back().key = r.key;
            if (r.key == keep) table_.cursor = int(rows_.size()) - 1;
        }
        table_.clamp();
        count_ = text::tally({{active, "ativa", "ativas"},
                              {unreadable, "ilegível", "ilegíveis"},
                              {retired, "retirada", "retiradas"},
                              {missing, "sem fonte", "sem fonte"},
                              {legacy, "legada", "legadas"}});
        if (!filter_.empty()) count_ += ", " + std::to_string(rows_.size()) + " visíveis";
    }
    void operate(const std::string& key, char op) {
        auto id = key;
        app.attempt([&] {
            if (op == 'f')
                app.open(bib_detail(app, id));
            else if (op == 'e') {
                if (bib::get(app.workspace(), app.session().id(), id).legacy)
                    app.ask("referencia adota " + id + " --arquivo ");
                else
                    app.open(bib_form(app, id));
            } else if (op == 's')
                invoke(app, "referencia fonte", args(id));
            else if (op == 'd')
                invoke(app, "referencia retira", args(id));
            else if (op == 'r')
                invoke(app, "referencia restaura", args(id));
        });
    }
    ui::Table table_;
    std::vector<bib::Record> all_, rows_;
    bool hide_ = false, filtering_ = false;
    std::string count_, filter_;
    Arguments criteria_;
    ui::LineEdit filter_edit_;
};
class ReferenceForm : public Panel {
public:
    ReferenceForm(App& a, std::string key) : Panel(a), key_(std::move(key)) {
        form_.label_width = kFormLabel;
        const auto add = [&](std::string k, std::string label, std::string section, std::string help) {
            ui::FormField f;
            f.key = std::move(k);
            f.label = std::move(label);
            f.section = std::move(section);
            f.help = std::move(help);
            f.width = 70;
            f.edit.limit = 12000;
            form_.fields.push_back(std::move(f));
        };
        if (key_.empty()) {
            add("arquivo", "Arquivo local", "FONTE", "Caminho do arquivo; o campo abaixo procura em Downloads.");
            add("procurar", "Procurar arquivo", "", "Escolhe a fonte numa pasta; ela é movida para o projeto.");
            form_.fields.back().kind = ui::FormField::Action;
            form_.fields.back().verb = "abre";
            form_.fields.back().ink = Ink::Muted;
            form_.fields.back().edit.set(files::shorten(files::downloads()));
            add("captura", "Captura web", "", "URL HTTP(S); informe arquivo local ou URL, nunca ambos.");
            add("chave", "Chave", "", "Em branco, deriva do título. Identificador de citação estável.");
        }
        for (auto& f : bib::fields()) {
            std::string help = "Campo opcional; informe conforme consta na fonte.";
            std::string k = f.name;
            if (k == "title") help = "Título obrigatório.";
            if (k == "author" || k == "editor" || k == "translator")
                help = "Sobrenome, Nome; separe pessoas com ' and '.";
            if (k == "date") help = "AAAA, AAAA-MM ou AAAA-MM-DD; em branco, data desconhecida.";
            if (k == "tags") help = "Etiquetas separadas por vírgula: metodologia, teoria, CAN FD.";
            if (k == "url") help = "URL bibliográfica; não substitui a captura obrigatória.";
            if (k == "type") help = "Escolha o tipo documental com as setas.";
            add(f.name, f.label, f.section, help);
            if (k == "type") {
                form_.fields.back().kind = ui::FormField::Choice;
                form_.fields.back().options = bib::types();
                form_.fields.back().width = 28;
            }
        }
        add("duplicata", "Aceitar duplicata", "VALIDAÇÃO", "Só confirme após verificar as referências apontadas.");
        form_.fields.back().kind = ui::FormField::Toggle;
        form_.fields.back().width = 5;
        if (!key_.empty()) {
            auto rec = bib::get(app.workspace(), app.session().id(), key_);
            if (rec.legacy) throw Error("Registro legado. Use referencia adota com a fonte.");
            for (auto& f : bib::fields()) form_.set(f.name, rec.get(f.name));
        }
    }
    // A source chosen in STU118: the form says where it came from, and saving moves it into the project.
    void preset(const std::string& file, const std::string& title) {
        form_.set("arquivo", file);
        if (form_.value("title").empty()) form_.set("title", title);
        chosen_ = file;
    }
    void focus(std::string_view field) { form_.focus(field); }
    int code() const override { return key_.empty() ? 111 : 113; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form_.explained(); }
    std::string title() const override { return key_.empty() ? "Nova referência" : "Alterar referência"; }
    std::vector<KeyHint> hints() const override { return form_hints("Gravar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("grava com os dados informados");
    }
    std::string status() const override {
        return "CAMPO " + std::to_string(form_.current + 1) + "/" + std::to_string(form_.fields.size());
    }
    std::string help() const override { return form_.help(); }
    bool typing() const override { return true; }
    void draw(Area a) override {
        form_.draw(a, [this](int row) { form_.current = row; });
    }
    bool key(const Key& k) override {
        switch (form_.handle(k)) {
            case ui::Form::Event::Handled: return true;
            case ui::Form::Event::Cancel: app.back(); return true;
            case ui::Form::Event::Submit: {
                Arguments a;
                if (key_.empty()) {
                    a.words = {form_.value("title")};
                    for (auto k : {"arquivo", "captura", "chave"})
                        if (!form_.value(k).empty()) a.options[k] = form_.value(k);
                } else
                    a.words = {key_};
                for (auto& f : bib::fields()) a.options[f.name] = form_.value(f.name);
                if (form_.value("duplicata") == "sim") a.options["duplicata"] = "sim";
                // Moved only when it is still the file chosen in STU118; a path typed by hand is copied.
                if (key_.empty() && !chosen_.empty() && form_.value("arquivo") == chosen_) a.options["mover"] = "sim";
                invoke(app, key_.empty() ? "referencia nova" : "referencia altera", a);
                return true;
            }
            case ui::Form::Event::Action:
                if (form_.current_key() == "procurar")
                    app.open(bib_import(app, {}, [this](const std::string& file) {
                        preset(file, title_from_file(files::name(file)));
                        form_.focus("title");
                    }));
                return true;
            case ui::Form::Event::Ignored: return false;
        }
        return false;
    }

private:
    std::string key_;
    std::string chosen_;  // the file chosen in STU118, moved on saving
    ui::Form form_;
};
class Detail : public Panel {
public:
    Detail(App& a, std::string key) : Panel(a), key_(std::move(key)) { refresh(); }
    int code() const override { return 112; }
    std::vector<std::pair<std::string, std::string>> fields() const override {
        return {{"Título", "título da obra referenciada"},
                {"Tipo", "tipo documental: artigo, livro, capítulo, tese e outros"},
                {"Autoria", "autoria como registrada; o que diverge de consultas fica para conferir"},
                {"Publicação", "data de publicação registrada"},
                {"Leitura", "estado de leitura que você registrou"},
                {"Etiquetas", "etiquetas para filtrar e agrupar referências"},
                {"Versão em uso", "arquivo de fonte local em uso, com integridade e data"}};
    }
    std::string title() const override { return "Ficha bibliográfica"; }
    std::vector<KeyHint> hints() const override {
        std::vector<KeyHint> out = {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}};
        // Without a source, attaching one is what the ficha asks for first.
        if (rec_.missing && !rec_.legacy)
            out.push_back({"u", "", "Anexar fonte"});
        else
            out.push_back({"s", "", "Fonte"});
        out.push_back({"n", "", "Nota"});
        out.push_back({"F4", "e", "Editar"});
        out.push_back({"u", "", "Nova fonte"});
        out.push_back({"h", "", "Histórico"});
        out.push_back({"L", "", "Leitura"});
        return out;
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"", "FONTE"},
                {"s", "abre a fonte local mais recente"},
                {"u", "nova fonte: um arquivo de Downloads, movido para o projeto (STU118); numa captura "
                      "web, captura a página de novo"},
                {"O", "consulta Unpaywall pelo DOI cadastrado; defina STUDIUM_UNPAYWALL_EMAIL ou --email"},
                {"U", "abre a localização aberta registrada; não baixa nem anexa automaticamente"},
                {"", "METADADOS"},
                {"e  F4", "altera os metadados"},
                {"D", "completa campos vazios consultando o DOI"},
                {"I", "completa campos vazios por --doi, --pmid, --isbn ou --arxiv"},
                {"p", "extrai campos vazios do PDF; acrescente --online para consultar o DOI"},
                {"h", "linha do tempo da referência"},
                {"", "LEITURA E NOTAS"},
                {"L", "define a leitura: nao-lido, em-leitura, lido, analisado ou nao-informado"},
                {"n", "cria nota vinculada no Notae; a, um ensaio; N, qualquer tipo"},
                {"o", "abre os textos vinculados no Notae; V, as notas no catálogo"},
                {"M", "gera cartões da Memoria a partir dos fichamentos e notas da referência"}};
    }
    std::string status() const override { return "FICHA " + pager_.position(); }
    std::string help() const override {
        return rec_.legacy ? "Registro legado, sem fonte vinculada."
               : std::any_of(sources_.begin(), sources_.end(),
                             [](const bib::SourceState& v) { return v.current && v.state == "alterada"; })
                   ? "A fonte em uso mudou desde a incorporação: referencia fontes confere " + key_ + "."
               : rec_.missing ? "Fonte ausente. Atualize a referência ou restaure o arquivo."
                              : "Fonte local não altera a data de acesso à web.";
    }
    void refresh() override {
        rec_ = bib::get(app.workspace(), app.session().id(), key_);
        width_ = 0;
        attachments_.clear();
        notes_.clear();
        essays_.clear();
        sources_.clear();
        if (!rec_.legacy) {
            sources_ = bib::source_states(app.workspace(), app.session().id(), rec_);
            const auto r = app.session().root;
            for (auto& e : files::list(files::safe(r, bib::directory(key_) + "/Fontes")))
                if (e.regular && !e.link) attachments_.push_back(e.name);
            for (auto& n : notae::list(app.workspace(), app.session().id()))
                if (n.reference == key_) {
                    auto& v = n.type == "ensaio" ? essays_ : notes_;
                    v.push_back(files::name(n.path) + (n.missing ? " (ausente)" : n.archived ? " (arquivada)" : ""));
                }
        }
        std::sort(attachments_.begin(), attachments_.end());
        std::sort(notes_.begin(), notes_.end());
        std::sort(essays_.begin(), essays_.end());
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), key_, ::studium::panels::status(rec_), true);
        if (width_ != a.w()) {
            width_ = a.w();
            compose();
        }
        pager_.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }
    bool key(const Key& k) override {
        if (k.is(Key::F4) || k.is(U'e')) {
            app.attempt([&] {
                if (rec_.legacy)
                    app.ask("referencia adota " + key_ + " --arquivo ");
                else
                    app.open(bib_form(app, key_));
            });
            return true;
        }
        if (k.is(U's')) {
            invoke(app, "referencia fonte", args(key_));
            return true;
        }
        if (k.is(U'h')) {
            app.attempt([&] {
                if (rec_.legacy) throw Error("Registro legado sem histórico.");
                app.open(bib_history(app, key_));
            });
            return true;
        }
        if (k.is(U'L')) {
            app.ask("referencia leitura " + key_ + " ");
            return true;
        }
        if (k.is(U'I')) {
            app.ask("referencia completa " + key_ + " ");
            return true;
        }
        if (k.is(U'O')) {
            app.ask("referencia acesso-aberto " + key_ + " ");
            return true;
        }
        if (k.is(U'U')) {
            invoke(app, "referencia abre-acesso-aberto", args(key_));
            return true;
        }
        if (k.is(U'D')) {
            app.ask("referencia completa " + key_ + (rec_.get("doi").empty() ? " --doi " : " "));
            return true;
        }
        if (k.is(U'p')) {
            app.ask("referencia extrai " + key_ + " ");
            return true;
        }
        if (k.is(U'u')) {
            app.attempt([&] {
                if (rec_.legacy) throw Error("Registro legado: incorpore-o com F4, informando a fonte.");
                if (rec_.data.flag("web") && !rec_.missing)
                    app.ask("referencia atualiza " + key_ + " ");  // a web capture: the page again
                else
                    app.open(bib_import(app, key_));
            });
            return true;
        }
        if (k.is(U'N')) {
            app.open(note_form(app, "", key_));
            return true;
        }
        if (k.is(U'V')) {
            Arguments f;
            f.options["referencia"] = key_;
            app.open(notae_catalogue(app, f));
            return true;
        }
        if (k.is(U'n')) {
            app.ask("referencia nota " + key_ + " ");
            return true;
        }
        if (k.is(U'a')) {
            app.ask("referencia ensaio " + key_ + " ");
            return true;
        }
        if (k.is(U'M')) {
            run_command(app, "memoria gera", {}, {{"ref", key_}});
            return true;
        }
        if (k.is(U'o')) {
            app.attempt([&] { app.go("Notae/Referencias/" + key_); });
            return true;
        }
        return pager_.handle(k);
    }

private:
    void compose() {
        pager_.lines.clear();
        auto heading = [&](std::string s) {
            pager_.lines.push_back(ui::section_line(s, {}, std::min(width_, ui::kReadingWidth)));
        };
        auto row = [&](std::string lab, std::string value) {
            if (value.empty()) return;
            auto lines = ui::field_lines(lab, value, std::min(width_, ui::kReadingWidth));
            pager_.lines.insert(pager_.lines.end(), lines.begin(), lines.end());
        };
        row("Título", rec_.get("title"));
        row("Tipo", type_label(rec_));
        row("Autoria", rec_.get("author"));
        auto date = rec_.get("date");
        if (date.size() == 10) {
            if (auto d = Date::parse(date, app.today())) date = d->br();
        }
        row("Publicação", date);
        row("Leitura", bib::reading_label(rec_));
        row("Estado desde", rec_.get("reading_changed"));
        row("Incorporada em", rec_.data.str("fundida_em"));  // merged into another record (BIB-002)
        for (auto& f : bib::fields())
            if (std::string(f.name) != "type" && std::string(f.name) != "title" && std::string(f.name) != "author" &&
                std::string(f.name) != "date")
                row(f.label, rec_.get(f.name));
        if (rec_.legacy) return;
        pager_.lines.push_back({});
        heading("FONTES");
        // The version in use says the file below; without it, the file alone (or that it is still to come).
        const bool listed = std::any_of(sources_.begin(), sources_.end(), [](const auto& v) { return v.current; });
        if (rec_.missing || !listed)
            row("Arquivo atual", rec_.missing ? "PENDENTE — anexar com u" : files::name(rec_.get("file")));
        auto accessed = rec_.get("accessed");
        if (accessed.size() == 10) {
            if (auto d = Date::parse(accessed, app.today())) accessed = d->br();
        }
        row("Acesso web", accessed);
        // Each version as it is now against what it was when it came in (BIB-006).
        for (const bib::SourceState& v : sources_) {
            const std::optional<Date> added =
                v.added.size() >= 10 ? Date::parse(v.added.substr(0, 10), app.today()) : std::nullopt;
            row(v.current ? "Versão em uso" : "Versão anterior",
                files::name(v.file) + ", " + v.state + (added ? ", de " + added->br() : ""));
        }
        row("SHA-256", rec_.get("sha256"));
        row("Consultas locais", std::to_string(rec_.consultations));
        row("Última consulta", rec_.last_consulted.empty() ? "Nenhuma registrada" : rec_.last_consulted);
        row("Importação", rec_.get("import_archive"));
        if (auto oa = bib::current_open_access(rec_)) {
            pager_.lines.push_back({});
            heading("ACESSO ABERTO");
            row("Situação", oa->str("status", "não informada"));
            row("Verificado", oa->str("checked"));
            row("Versão", oa->str("version"));
            row("Licença", oa->str("license"));
            row("PDF", oa->str("url_for_pdf"));
            row("Página", oa->str("url_for_landing_page"));
            row("URL", oa->str("url"));
            if (oa->str("url").empty() && oa->str("url_for_pdf").empty() && oa->str("url_for_landing_page").empty())
                row("Localização", "Não localizada nesta consulta.");
        }
        // Dates as the screen writes them (docs/DESIGN.md, 4); the files keep ISO.
        const auto day = [&](const std::string& iso) {
            const std::optional<Date> d = iso.size() >= 10 ? Date::parse(iso.substr(0, 10), app.today()) : std::nullopt;
            return d ? d->br() : iso;
        };
        if (const Json* e = rec_.data.find("editorial"); e && e->is_object()) {
            pager_.lines.push_back({});
            heading("SITUAÇÃO EDITORIAL");
            row("Situação", bib::editorial_label(e->str("situacao")));
            row("Data", day(e->str("data")));
            row("Fonte", e->str("fonte"));
            row("Aviso", e->str("identificador"));
            row("Nota", e->str("nota"));
            row("Registrada",
                e->str("origem") + (e->str("registrado").empty() ? "" : ", em " + day(e->str("registrado"))));
        }
        bool origins = false;
        for (const bib::FieldOrigin& f : bib::field_origins(rec_)) {
            if (f.origin.empty() && f.state != "divergente") continue;
            if (!origins) {
                pager_.lines.push_back({});
                heading("ORIGEM DOS METADADOS");
                origins = true;
            }
            // "manual, em 22/03/2027"; "extraído, a conferir: Crossref (doi:10.1234/x), em 22/03/2027";
            // "divergente: Crossref diz “Outro título”, em 22/03/2027"
            std::string text = f.state;
            const bool told = !f.source.empty() && f.source != f.state;
            if (told) text += ": " + f.source;
            if (!f.when.empty()) text += ", em " + day(f.when);
            if (f.state == "divergente")
                text += (told ? "; " : ": ") + f.other_source + " diz “" + f.other_value + "”" +
                        (f.other_when.empty() ? "" : ", em " + day(f.other_when));
            row(f.label, text);
        }
        pager_.lines.push_back({});
        heading("ENSAIOS");
        if (essays_.empty())
            row("Ensaios", "Nenhum");
        else
            for (auto& f : essays_) row("Ensaio", f);
        pager_.lines.push_back({});
        heading("NOTAS");
        if (notes_.empty())
            row("Notas", "Nenhuma");
        else
            for (auto& f : notes_) row("Nota", f);
    }
    std::string key_;
    bib::Record rec_;
    std::vector<std::string> attachments_, notes_, essays_;
    std::vector<bib::SourceState> sources_;
    int width_ = 0;
    ui::Pager pager_;
};
class Timeline : public Panel {
public:
    Timeline(App& a, std::string key) : Panel(a), key_(std::move(key)) {
        table_.columns = {{"Data", 10}, {"Hora", 5}, {"Alteração"}};
        table_.empty = "Nenhum evento desta referência. Na ficha (F3), e altera e L registra a leitura.";
        refresh();
    }
    int code() const override { return 114; }
    std::string title() const override { return "Histórico da referência"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"F7", "", "Acima"}, {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"F7 F8", "navega por páginas de eventos"},
                {"Histórico", "registra consultas locais, estados de leitura, notas, ensaios, capturas e alterações"},
                {"F3", "volta à ficha"}};
    }
    std::string status() const override { return "REGISTROS " + table_.position(); }
    void refresh() override {
        table_.rows.clear();
        auto s = files::read(files::safe(app.session().root, bib::timeline(key_)), 16 * 1024 * 1024);
        for (auto& l : text::lines(s))
            if (text::starts_with(l, "- ") && l.size() > 19) {
                auto pos = l.find(" | ");
                if (pos == std::string::npos) continue;
                auto date = Date::parse(l.substr(2, 10), app.today());
                table_.rows.push_back({{{date ? date->br() : l.substr(2, 10), Ink::Label},
                                        {l.substr(13, 5), Ink::Muted},
                                        {l.substr(pos + 3), Ink::Record}}});
            }
        std::reverse(table_.rows.begin(), table_.rows.end());
        table_.clamp();
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), key_, text::count(table_.rows.size(), "evento", "eventos"), true);
        table_.draw(a.sub(0, 1, a.w(), a.h() - 1), true);
    }
    bool key(const Key& k) override { return table_.handle(k).handled; }

private:
    std::string key_;
    ui::Table table_;
};
class Styles : public Panel {
public:
    Styles(App& a) : Panel(a) {
        table_.columns = {{"Norma", 14}, {"Estilo CSL"}, {"Situação", 16}};
        table_.empty = "Nenhum estilo. referencia estilo instala <norma> --arquivo <arquivo.csl> instala um.";
        refresh();
    }
    int code() const override { return 116; }
    std::string title() const override { return "Estilos bibliográficos"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F3", "q", "Voltar"}, {"Enter", "i", "Instalar"},
                {"x", "", "Exportar"}, {"F7", "", "Acima"},   {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "prepara a instalação do estilo selecionado; --arquivo permite instalar CSL local"},
                {"x", "prepara exportação com o estilo selecionado"},
                {"F7 F8", "navega por páginas"},
                {"F3", "volta ao catálogo"}};
    }
    std::string status() const override { return "ESTILOS " + table_.position(); }
    std::string help() const override { return "Enter prepara a instalação. Arquivo local: --arquivo."; }
    void refresh() override {
        table_.rows.clear();
        all_ = bib::installed_styles(app.session().root);
        for (auto& [name, id] : all_) {
            auto installed = files::is_file(files::safe(app.session().root, "Bibliotheca/Estilos/" + id + ".csl"));
            table_.rows.push_back({{{name, Ink::Cite},
                                    {id, Ink::Text},
                                    {installed       ? "disponível"
                                     : name == "SBC" ? "importar local"
                                                     : "não instalado",
                                     installed ? Ink::Good : Ink::Muted}}});
        }
        table_.clamp();
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "REPOSITÓRIO CSL", {}, true);
        table_.draw(a.sub(0, 1, a.w(), a.h() - 1), true);
    }
    bool key(const Key& k) override {
        if (k.is(U'x')) {
            app.ask("referencia exporta csl --estilo " + all_[table_.cursor].second + " ");
            return true;
        }
        auto r = table_.handle(k);
        if (r.activated || (k.is(U'i') && !all_.empty()))
            app.ask("referencia estilo instala " + all_[table_.cursor].second + " ");
        if (k.is(U'i')) return true;
        return r.handled;
    }

private:
    ui::Table table_;
    std::vector<std::pair<std::string, std::string>> all_;
};
}  // namespace
Made bibliotheca(App& a, const Arguments& filter) { return std::make_unique<Catalogue>(a, filter); }
Made bib_form(App& a, std::string key) { return std::make_unique<ReferenceForm>(a, std::move(key)); }
Made bib_form_with(App& a, std::string file, std::string title) {
    auto form = std::make_unique<ReferenceForm>(a, std::string());
    form->preset(file, title);
    form->focus("title");  // the title came from the name of the file: the first thing to confirm
    return form;
}
Made bib_detail(App& a, std::string key) { return std::make_unique<Detail>(a, std::move(key)); }
Made bib_history(App& a, std::string key) { return std::make_unique<Timeline>(a, std::move(key)); }
Made bib_styles(App& a) { return std::make_unique<Styles>(a); }
}  // namespace studium::panels
