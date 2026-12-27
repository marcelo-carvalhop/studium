// Notae: catalogue, forms, note record, timeline and linked agenda.
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/diarium.hpp"
#include "core/notae.hpp"
#include "core/promocao.hpp"
#include "core/genres.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"
#include <algorithm>
#include <set>

namespace studium::panels {
namespace {
bool invoke(App& app, std::string_view name, Arguments a = {}) {
    for (auto& c : commands())
        if (c.name == name) return app.execute(c, a);
    return false;
}
Arguments args(std::string id) {
    Arguments a;
    a.words = {std::move(id)};
    return a;
}
std::string quoted(std::string_view input) {
    std::string out = "\"";
    for (char c : input) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}
std::string state(const notae::Note& n) {
    return !n.problem.empty() ? "ilegível"
           : n.legacy         ? "legada"
           : n.missing        ? "ausente"
           : n.archived       ? "arquivada"
                              : "ativa";
}
std::string date_text(std::string_view stamp, Date today) {
    auto d = Date::parse(stamp.substr(0, 10), today);
    return d ? d->br() : std::string(stamp);
}
class Catalogue : public Panel {
public:
    Catalogue(App& a, const Arguments& initial) : Panel(a), criteria_(initial) {
        table_.columns = {{"ID", 17, false, 1},        {"Tipo", 15, false, 1},     {"Título", 0, false, 0, 18},
                          {"Formato", 8, false, 4},    {"Situação", 10, false, 0}, {"Estado", 17, false, 2},
                          {"Etiquetas", 19, false, 4}, {"Alterado", 10, false, 5}};
        table_.explain("ID", "identificador da nota, usado nas chamadas {{notae:id}}");
        table_.explain("Tipo", "tipo da nota, de que depende o modelo e a ficha; notae tipos lista");
        table_.explain("Título", "título da nota");
        table_.explain("Formato", "formato do arquivo da nota: Org, Markdown ou LaTeX");
        table_.explain("Situação", "ativa, arquivada, ausente (arquivo sumiu), legada ou ilegível");
        table_.explain("Estado", "estado epistêmico: o quanto a afirmação da nota foi verificada");
        table_.explain("Etiquetas", "etiquetas da nota");
        table_.explain("Alterado", "data da última alteração do arquivo");
        table_.operations = {
            {'s', "ler"}, {'e', "editar"}, {'f', "ficha"}, {'d', "arquivar", true}, {'r', "restaurar", true}};
        for (auto& [k, v] : initial.options) {
            if (k == "projeto" || k == "json") continue;
            if (!filter_.empty()) filter_ += "; ";
            filter_ += k + (k == "ativas" || k == "arquivadas" || k == "legadas" ? "" : "=" + v);
        }
        refresh();
    }
    int code() const override { return 120; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table_.explained(); }
    std::string title() const override { return "Notae"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F3", "q", "Voltar"}, {"F2", "n", "Nova"},  {"F4", "e", "Editar"},
                {"Enter", "", "Ler"},  {"f", "", "Ficha"},    {"b", "", "Filtrar"}, {"H", "", "Histórico"},
                {"U", "", "Promover"}, {"T", "", "Tarefas"},  {"D", "", "Diário"},  {"h", "", "Arquivadas"},
                {"P", "", "Arquivos"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {
            {"n F2", "cria nota com identificador estável; Org, Markdown ou LaTeX"},
            {"Enter s o", "lê o arquivo da nota"},
            {"e F4", "edita o conteúdo no editor"},
            {"f", "abre ficha; em nota legada, prepara sua incorporação"},
            {"d r", "arquiva ou restaura, com Enter para confirmar"},
            {"h", "alterna visibilidade das arquivadas"},
            {"b",
             "filtra por título/ID ou tipo=tecnica; etiqueta=CAN; formato=org; referencia=chave; agenda=id; legadas; arquivadas"},
            {"H", "histórico de criação e edição das notas e datas atuais da agenda"},
            {"T", "entradas da agenda vinculadas às notas"},
            {"D", "abre ou cria diário de hoje; não cria duas entradas para a mesma data"},
            {"Alt+n", "captura rápida de nota ou tarefa sem sair da tela"},
            {"I", "prepara novo índice vivo; filtro por tipo, estado, etiqueta e período"},
            {"J", "registra decisão metodológica com motivo e data"},
            {"U", "confere a promoção editorial da nota selecionada (STU128)"},
            {"P", "abre navegador de arquivos original"},
            {"u", "volta à visão anterior"},
            {"Comando", "notae chamada ID mostra a chamada; notae compila expande em cópia do manuscrito"}};
    }
    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string status() const override { return "NOTAS " + table_.position(); }
    std::string help() const override {
        if (filtering_) return "Ex.: tipo=tecnica; etiqueta=CAN. Enter aplica; Esc limpa.";
        if (auto p = table_.pending_text(); !p.empty()) return p;
        if (const std::string column = table_.column_help(); !column.empty()) return column;
        if (rows_.empty()) return "";
        const auto& n = rows_[static_cast<size_t>(table_.cursor)];
        if (!n.problem.empty())
            return text::clip("ilegível: " + n.problem + " " + std::string(glyphs().dot) + " " + n.path, 76);
        return text::clip(
            (state_visible_ ? "" : notae::state_label(n.epistemic) + " " + std::string(glyphs().dot) + " ") + n.path,
            76);
    }
    bool typing() const override { return filtering_; }
    void refresh() override {
        std::string keep = rows_.empty() ? "" : rows_[static_cast<size_t>(table_.cursor)].path;
        all_ = notae::list(app.workspace(), app.session().id());
        for (notae::Note& n : notae::unreadable(app.workspace(), app.session().id())) all_.push_back(std::move(n));
        fill(keep);
    }
    void draw(Area a) override {
        const bool wide = a.w() >= 130;
        const int width = wide ? a.w() * 11 / 20 : a.w();
        state_visible_ = width >= 89;
        ui::section(a, 0, 0, width, "NOTAS", rows_.empty() ? "" : text::count(rows_.size(), "nota", "notas"), true);
        if (filtering_) {
            ui::leader(a, 0, 1, 16, "Filtro", Ink::Focus);
            edit_.draw(a, 18, 1, width - 18, true, Ink::Text);
        } else
            ui::field(a, 0, 1, 16, width, "Filtro", filter_.empty() ? std::string(glyphs().dash) : filter_, Ink::Label);
        ui::field(a, 0, 2, 16, width, "Visibilidade", hide_ ? "oculta arquivadas" : "inclui arquivadas", Ink::Label);
        table_.draw(a.sub(0, 4, width, a.h() - 4), !filtering_, [this](int row) {
            table_.cursor = row;
            load_preview();
        });
        if (wide) {
            Area right = a.sub(width + 4, 0, a.w() - width - 4, a.h());
            ui::section(right, 0, 0, right.w(), "LEITURA RÁPIDA", {}, false);
            if (!rows_.empty()) {
                if (preview_width_ != right.w()) {
                    preview_width_ = right.w();
                    preview_.offset = 0;
                    preview_.lines = document_lines(preview_text_, files::extension(rows_[table_.cursor].path),
                                                    std::min(right.w(), ui::kReadingWidth));
                    if (preview_.lines.empty())
                        preview_.lines = {{{"Documento sem texto. Tecle e para escrever.", {Ink::Label}}}};
                }
                preview_.draw(right.sub(0, 1, right.w(), right.h() - 1));
            }
        }
    }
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
                    auto next = notae::parse_filter(edit_.text);
                    criteria_ = next;
                    filter_ = edit_.text;
                    filtering_ = false;
                    fill("");
                });
                return true;
            }
            return edit_.handle(k);
        }
        if (k.is(Key::F2) || k.is(U'n') || k.is(U'a')) {
            app.open(note_form(app));
            return true;
        }
        if (k.is(U'b')) {
            filtering_ = true;
            edit_.set(filter_);
            return true;
        }
        if (k.is(U'h')) {
            hide_ = !hide_;
            fill("");
            return true;
        }
        if (k.is(U'H')) {
            app.open(note_history(app));
            return true;
        }
        if (k.is(U'T')) {
            app.open(note_tasks(app));
            return true;
        }
        if (k.is(U'D')) {
            invoke(app, "notae diario");
            return true;
        }
        if (k.is(U'I')) {
            app.ask("notae indice --filtro ");
            return true;
        }
        if (k.is(U'J')) {
            app.ask("notae decisao --escolha ");
            return true;
        }
        if (k.is(U'U') && !rows_.empty()) {
            app.attempt([&] { app.open(note_promotion(app, rows_[table_.cursor].id)); });
            return true;
        }
        if (k.is(U'P')) {
            app.open(module(app, 1, "Notae"));
            return true;
        }
        if (k.is(U'u') || k.is(Key::Backspace)) {
            app.back();
            return true;
        }
        if (k.is(Key::F4) && !rows_.empty()) {
            operate(rows_[table_.cursor], 'e');
            return true;
        }
        int before = table_.cursor;
        auto r = table_.handle(k.is(U'o') ? Key::of(Key::Enter) : k);
        if (before != table_.cursor) load_preview();
        std::vector<std::pair<notae::Note, char>> batch;
        for (auto [row, op] : r.run)
            if (row >= 0 && row < int(rows_.size())) batch.emplace_back(rows_[row], op);
        for (auto& [n, op] : batch) operate(n, op);
        if (r.activated && !rows_.empty()) operate(rows_[table_.cursor], 's');
        return r.handled;
    }

private:
    void fill(const std::string& keep) {
        std::set<std::string> agenda;
        if (criteria_.has("agenda")) {
            const auto e = app.session().agenda.find(criteria_.get("agenda"));
            if (e) agenda.insert(e->note_links.begin(), e->note_links.end());
        }
        rows_.clear();
        table_.rows.clear();
        table_.clear_pending();
        table_.empty = filter_.empty() ? "Nenhuma nota. F2 cria uma nota de pesquisa."
                                       : "Nenhuma nota corresponde ao filtro. b altera.";
        for (auto& n : all_) {
            // An unreadable record is always shown: it asks for attention, whatever the filter.
            if (n.problem.empty() && ((hide_ && n.archived) || !notae::matches(n, criteria_) ||
                                      (criteria_.has("agenda") && !agenda.count(n.id))))
                continue;
            rows_.push_back(n);
            if (n.path == keep) table_.cursor = int(rows_.size()) - 1;
            uint8_t attr = n.archived ? kStrike : kPlain;
            auto val = [&](std::string s, Ink ink) {
                return ui::Value{std::move(s), n.archived ? Ink::Muted : ink, attr};
            };
            // Of a record that could not be read only the name is known: the rest is a dash, never a guess.
            const bool known = n.problem.empty();
            const std::string dash(glyphs().dash);
            table_.rows.push_back({{val(n.id.empty() ? dash : n.id, Ink::Link),
                                    val(known ? notae::type_label(n.type) : dash, Ink::Label),
                                    val(n.title, Ink::Text),
                                    val(known ? notae::format_label(n.format) : dash, Ink::Label),
                                    {state(n), !known      ? Ink::Alert
                                               : n.missing ? Ink::Warn
                                                           : Ink::Label},
                                    val(known ? notae::state_label(n.epistemic) : dash,
                                        n.epistemic == "confirmado" ? Ink::Record : Ink::Label),
                                    val(n.tags, Ink::Label),
                                    val(n.modified ? Moment::from_unix(n.modified).date.br() : "", Ink::Label)}});
            table_.rows.back().key = n.id;
        }
        table_.clamp();
        load_preview();
    }
    void load_preview() {
        preview_width_ = 0;
        preview_text_.clear();
        if (!rows_.empty() && !rows_[table_.cursor].missing) {
            auto path = files::safe(app.session().root, rows_[table_.cursor].path);
            preview_text_ = files::read_head(path, 64000);
        }
    }
    void operate(notae::Note n, char op) {
        app.attempt([&] {
            if (!n.problem.empty())
                throw Error(n.path + " não pôde ser lido (" + n.problem +
                            "). Nada foi alterado; o histórico do projeto guarda as versões anteriores dele: "
                            "versao lista.");
            if (op == 's' || op == 'e') {
                if (n.missing) throw Error("Arquivo ausente: " + n.path + ".");
                if (op == 's')
                    app.open(reader(app, n.path));
                else
                    app.edit(n.path);
            } else if (op == 'f') {
                if (n.legacy)
                    app.ask("notae adota " + quoted(n.path) + " ");
                else
                    app.open(note_detail(app, n.id));
            } else if (op == 'd' || op == 'r') {
                if (n.legacy) throw Error("Incorpore a nota legada antes de arquivar.");
                invoke(app, op == 'd' ? "notae arquiva" : "notae restaura", args(n.id));
            }
        });
    }
    ui::Table table_;
    ui::LineEdit edit_;
    ui::Pager preview_;
    std::vector<notae::Note> all_, rows_;
    Arguments criteria_;
    std::string filter_, preview_text_;
    int preview_width_ = 0;
    bool hide_ = false, filtering_ = false, state_visible_ = false;
};

class NoteForm : public Panel {
public:
    NoteForm(App& a, std::string id, std::string ref, std::string entry) : Panel(a), id_(std::move(id)) {
        auto add = [&](std::string key, std::string label, std::string section, std::string help, int width = 60) {
            ui::FormField f;
            f.key = key;
            f.label = label;
            f.section = section;
            f.help = help;
            f.width = width;
            form_.fields.push_back(std::move(f));
        };
        form_.label_width = kFormLabel;
        add("titulo", "Título", "IDENTIFICAÇÃO", "Título da nota; obrigatório.");
        if (id_.empty()) add("id", "Identificador", "", "Opcional. Em branco, deriva do título.");
        add("tipo", "Tipo", "", "Use as setas para selecionar a natureza do conteúdo.", 27);
        form_.fields.back().kind = ui::FormField::Choice;
        form_.fields.back().options = notae::types();
        auto& opts = form_.fields.back().options;
        if (id_.empty())
            opts.erase(std::remove_if(
                           opts.begin(), opts.end(),
                           [](auto& o) { return o.first == "diario" || o.first == "indice" || o.first == "decisao"; }),
                       opts.end());
        if (id_.empty()) {
            add("formato", "Formato", "", "Escolha Org, Markdown ou LaTeX.", 16);
            form_.fields.back().kind = ui::FormField::Choice;
            form_.fields.back().options = notae::formats();
        }
        add("etiquetas", "Etiquetas", "", "Separe etiquetas por vírgula.");
        if (id_.empty()) add("referencia", "Referência", "VÍNCULOS", "Chave da Bibliotheca; obrigatória para citação.");
        add("pagina", "Localização", id_.empty() ? "" : "CITAÇÃO", "Página ou localização na fonte; opcional.");
        if (id_.empty()) {
            add("agenda", "Agenda", "", "ID de uma entrada existente da agenda; opcional.");
            add("abrir", "Abrir no editor", "", "Abre o conteúdo após a gravação.", 5);
            form_.fields.back().kind = ui::FormField::Toggle;
            form_.set("referencia", ref);
            form_.set("agenda", entry);
        } else {
            auto n = notae::get(app.workspace(), app.session().id(), id_);
            form_.set("titulo", n.title);
            form_.set("tipo", n.type);
            form_.set("etiquetas", n.tags);
            form_.set("pagina", n.page);
        }
    }
    int code() const override { return id_.empty() ? 121 : 123; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form_.explained(); }
    std::string title() const override { return id_.empty() ? "Nova nota" : "Alterar ficha da nota"; }
    std::vector<KeyHint> hints() const override { return form_hints("Gravar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Ctrl+S", "grava o registro e preserva o conteúdo existente ao alterar"},
                {"Tab Shift+Tab", "passa ao próximo campo ou anterior"},
                {"Setas", "altera uma opção"},
                {"Esc", "cancela sem gravar"},
                {"Tipos", "citação, tabela, fórmula e código podem ser chamados no Scriptorium; diário usa D"}};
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
            case ui::Form::Event::Action: return false;
            case ui::Form::Event::Submit: {
                if (form_.value("titulo").empty()) {
                    form_.fail("titulo", "obrigatório");
                    return true;
                }
                Arguments a;
                if (id_.empty()) {
                    a.words = {form_.value("titulo")};
                    for (auto name : {"id", "tipo", "formato", "etiquetas", "referencia", "pagina", "agenda"})
                        if (!form_.value(name).empty()) a.options[name] = form_.value(name);
                    if (form_.value("abrir") == "sim") a.options["abrir"] = "sim";
                    invoke(app, "notae nova", a);
                } else {
                    a.words = {id_};
                    for (auto name : {"titulo", "tipo", "etiquetas", "pagina"}) a.options[name] = form_.value(name);
                    invoke(app, "notae altera", a);
                }
                return true;
            }
            case ui::Form::Event::Ignored: return false;
        }
        return false;
    }

private:
    std::string id_;
    ui::Form form_;
};

class Detail : public Panel {
public:
    Detail(App& a, std::string id) : Panel(a), id_(std::move(id)) { refresh(); }
    int code() const override { return 122; }
    std::vector<std::pair<std::string, std::string>> fields() const override {
        return {{"Tipo", "tipo da nota; decide o modelo e os campos da ficha"},
                {"Formato", "Org, Markdown ou LaTeX: como o arquivo da nota se escreve"},
                {"Arquivo", "onde a nota está, dentro de Notae; e edita no seu editor"},
                {"Etiquetas", "palavras para filtrar e agrupar notas"},
                {"Criação", "data e autoria da criação; não se alteram"},
                {"Alterado", "última alteração do arquivo da nota"},
                {"Chamada", "o que se escreve num texto para incluir esta nota"},
                {"Estado epistêmico", "o quanto a afirmação foi verificada; S muda, com motivo"},
                {"Evidência", "trecho da fonte a que a nota está ancorada, conferido por SHA-256"},
                {"Notas vinculadas", "notas para as quais esta aponta; G abre os vínculos"},
                {"Vínculos recebidos", "notas que apontam para esta"}};
    }
    std::string title() const override { return "Ficha da nota"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"s", "", "Ler"},       {"F4", "e", "Editar"},
                {"M", "", "Ficha"},   {"T", "", "Tarefas"},  {"H", "", "Histórico"}, {"L", "", "Vincular"},
                {"A", "", "Agenda"},  {"C", "", "Chamada"},  {"U", "", "Promover"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"s Enter", "lê o conteúdo"},
                {"e F4", "edita no Emacs, Vim ou Neovim"},
                {"M", "altera título, tipo, etiquetas ou localização"},
                {"H", "histórico individual"},
                {"T", "entradas vinculadas na agenda"},
                {"N", "prepara nova tarefa com --data; --prazo define data limite"},
                {"P", "prepara compromisso vinculado; use --tipo e --data"},
                {"A", "vincula a uma entrada existente da agenda"},
                {"L", "vincula outra nota por identificador; --remove desfaz"},
                {"R", "abre referência da Bibliotheca, quando existente"},
                {"D", "abre a entrada do Diarium de onde a nota veio, quando veio de lá"},
                {"V", "abre uma nota vinculada, informando seu ID na linha de comando"},
                {"G", "os vínculos da nota nos dois sentidos, com a situação de cada um (STU127)"},
                {"U", "confere a promoção editorial em rascunho independente (STU128)"},
                {"S", "registra estado epistêmico; confirmado vale para a versão avaliada"},
                {"B", "ancora página, parágrafo ou timestamp da fonte"},
                {"E", "abre evidência na versão ancorada"},
                {"K", "salva versão nomeada do conteúdo"},
                {"W", "abre versão anterior; notae versao restaura ID VERSÃO --confirmar preserva a atual"},
                {"I", "altera o filtro do índice vivo, quando aplicável"},
                {"J", "registra decisão metodológica"},
                {"X", "executa código ou renderiza fórmula, isolado pelo Bubblewrap, sem rede e sem a pasta pessoal"},
                {"O", "abre resultado de execução pelo identificador"},
                {"Alt+n", "captura rápida sem sair da tela"},
                {"C", "mostra a chamada para uma linha isolada do Scriptorium"},
                {"notae compila", "expande as chamadas numa cópia de mesmo formato; não executa conteúdo"}};
    }
    std::string status() const override { return "FICHA " + pager_.position(); }
    std::string help() const override {
        if (note_.missing) return "Arquivo ausente. Restaure o arquivo original.";
        if (note_.type == "indice") return "V abre nota por ID; I altera filtro do índice. F1: guia.";
        if (note_.type == "diario") return "J registra decisão; V abre ficha por ID. F1: guia.";
        if (note_.type == "codigo" || note_.type == "formula")
            return "X executa ou renderiza; O abre resultado; K salva versão. F1: guia.";
        if (note_.reference.empty()) return "G vínculos; S estado; K versão; J decisão. F1: guia.";
        return "G vínculos; S estado; B âncora; E evidência; K versão. F1: guia.";
    }
    void refresh() override {
        note_ = notae::get(app.workspace(), app.session().id(), id_);
        // A note taken from the diary names its entry in its header: the way back to it.
        from_diary_.clear();
        if (!note_.missing)
            for (const std::string& line :
                 text::lines(files::read_head(files::safe(app.session().root, note_.path), 4096))) {
                const std::string t = text::trim(line);
                if (text::starts_with(text::fold(t), "#+studium_diario:")) from_diary_ = text::trim(t.substr(17));
                if (!t.empty() && t.front() != '#') break;
            }
        out_ = notae::links(note_);
        in_ = notae::backlinks(app.workspace(), app.session().id(), id_);
        relations_ = notae::relations(app.workspace(), app.session().id(), note_);
        members_ = notae::index_members(app.workspace(), app.session().id(), note_);
        decisions_ = notae::diary_decisions(app.workspace(), app.session().id(), note_);
        tasks_ = notae::tasks(app.workspace(), app.session().id(), id_);
        width_ = 0;
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), id_, state(note_), true);
        if (width_ != a.w()) {
            width_ = a.w();
            compose();
        }
        pager_.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }
    bool key(const Key& k) override {
        if (k.is(U's') || k.is(Key::Enter)) {
            app.attempt([&] {
                if (note_.missing) throw Error("Arquivo ausente.");
                app.open(reader(app, note_.path));
            });
            return true;
        }
        if (k.is(U'e') || k.is(Key::F4)) {
            if (!note_.missing) app.edit(note_.path);
            return true;
        }
        if (k.is(U'M')) {
            app.open(note_form(app, id_));
            return true;
        }
        if (k.is(U'H')) {
            app.open(note_history(app, id_));
            return true;
        }
        if (k.is(U'T')) {
            app.open(note_tasks(app, id_));
            return true;
        }
        if (k.is(U'N')) {
            app.ask("notae tarefa " + id_ + " --data ");
            return true;
        }
        if (k.is(U'P')) {
            app.ask("notae agenda " + id_ + " --data ");
            return true;
        }
        if (k.is(U'A')) {
            app.ask("notae vincula-agenda " + id_ + " ");
            return true;
        }
        if (k.is(U'L')) {
            app.ask("notae vincula " + id_ + " ");
            return true;
        }
        if (k.is(U'V')) {
            app.ask("notae ficha ");
            return true;
        }
        if (k.is(U'G')) {
            app.attempt([&] { app.open(note_links(app, id_)); });
            return true;
        }
        if (k.is(U'U')) {
            app.open(note_promotion(app, id_));
            return true;
        }
        if (k.is(U'S')) {
            app.ask("notae estado " + id_ + " ");
            return true;
        }
        if (k.is(U'B')) {
            app.ask("notae ancora " + id_ + " --pagina ");
            return true;
        }
        if (k.is(U'E')) {
            invoke(app, "notae evidencia", args(id_));
            return true;
        }
        if (k.is(U'K')) {
            app.ask("notae versao salva " + id_ + " ");
            return true;
        }
        if (k.is(U'I') && note_.type == "indice") {
            app.ask("notae altera " + id_ + " --filtro " + quoted(note_.data.str("filter")));
            return true;
        }
        if (k.is(U'X') && (note_.type == "codigo" || note_.type == "formula")) {
            app.ask(note_.type == "formula" ? "notae renderiza " + id_ + " --abrir"
                                            : "notae executa " + id_ + " --linguagem ");
            return true;
        }
        if (k.is(U'O')) {
            app.ask("notae resultado " + id_ + " ");
            return true;
        }
        if (k.is(U'W')) {
            app.ask("notae versao abre " + id_ + " ");
            return true;
        }
        if (k.is(U'J')) {
            app.ask("notae decisao --escolha ");
            return true;
        }
        if (k.is(U'C')) {
            invoke(app, "notae chamada", args(id_));
            return true;
        }
        if (k.is(U'R') && !note_.reference.empty()) {
            app.open(bib_detail(app, note_.reference));
            return true;
        }
        if (k.is(U'D') && !from_diary_.empty()) {
            app.go("diario-entrada/" + from_diary_);
            return true;
        }
        return pager_.handle(k);
    }

private:
    std::string from_diary_;  // the entry of the Diarium the note was taken from, relative to Diarium/
    void compose() {
        pager_.lines.clear();
        auto heading = [&](std::string text) {
            pager_.lines.push_back({});
            pager_.lines.push_back({{std::move(text), {Ink::Label, Ink::Canvas, kBold}}});
        };
        auto field = [&](std::string label, std::string value) {
            auto x = ui::field_lines(label, value, std::min(width_, ui::kReadingWidth));
            pager_.lines.insert(pager_.lines.end(), x.begin(), x.end());
        };
        field("Título", note_.title);
        field("Tipo", notae::type_label(note_.type));
        field("Formato", notae::format_label(note_.format));
        field("Arquivo", note_.path);
        field("Etiquetas", note_.tags);
        const std::string creator = note_.data.str("author");
        field("Criação",
              (note_.created.empty() ? std::string("não informada") : date_text(note_.created, app.today())) +
                  (creator.empty() ? "" : ", " + creator));
        if (!note_.diary.empty()) field("Data do diário", date_text(note_.diary, app.today()));
        if (!from_diary_.empty()) {
            const auto entry = diarium::find(app.workspace(), from_diary_);
            field("Do Diarium", entry ? entry->date.br() + ", " + entry->title + "; D abre a entrada"
                                      : from_diary_ + " (a entrada não está neste espaço)");
        }
        field("Alterado", note_.modified ? when(note_.modified, app.today()) : "");
        if (note_.type != "indice" && note_.type != "decisao" && note_.type != "diario" && note_.type != "post-it" &&
            note_.type != "tarefa")
            field("Chamada", notae::marker(id_));
        field("Estado epistêmico", notae::state_label(note_.epistemic));
        if (note_.data.str("epistemic") == "confirmado" && note_.epistemic != "confirmado")
            field("Revisão", "Conteúdo alterado desde a confirmação.");
        if (auto e = note_.data.find("anchor")) {
            field("Evidência",
                  e->str("kind") + " " + std::to_string(e->num("position")) + " — " + files::name(e->str("file")));
        }
        if (auto d = note_.data.find("decision")) {
            heading("DECISÃO METODOLÓGICA");
            field("Escolha", d->str("choice"));
            field("Motivo", d->str("reason"));
            if (!d->str("alternatives").empty()) field("Alternativas", d->str("alternatives"));
            field("Evidência", d->str("evidence"));
            std::vector<std::string> about;
            for (const char* f : {"hypothesis", "objective", "experiment"})
                if (!d->str(f).empty()) about.push_back(d->str(f));
            if (!about.empty()) field("Sobre", text::join(about, ", "));
            if (!d->str("due").empty()) field("Rever em", date_text(d->str("due"), app.today()));
        }
        if (auto m = note_.data.find("model"); m && m->is_object())
            field("Modelo", m->str("name") + (m->str("file").empty() ? "" : " (" + m->str("file") + ")"));
        if (note_.type == "indice") {
            heading("ÍNDICE VIVO");
            field("Filtro", note_.data.str("filter"));
            if (members_.empty()) field("Notas", "Nenhuma corresponde ao filtro.");
            for (auto& m : members_)
                field("Nota", m.id + " — " + m.title + " [" + notae::state_label(m.epistemic) + "]");
        }
        if (auto vs = note_.data.find("snapshots"); vs && !vs->items().empty()) {
            heading("VERSÕES PRESERVADAS");
            for (auto& v : vs->items()) field(v.str("id"), v.str("label") + " — " + v.str("date"));
        }
        if (!decisions_.empty()) {
            heading("DECISÕES DO DIA");
            for (auto& d : decisions_) field("Decisão", d.id + " — " + d.title);
        }
        if (auto runs = note_.data.find("runs"); runs && !runs->items().empty()) {
            heading("EXECUÇÕES ISOLADAS");
            for (auto& r : runs->items()) {
                field(files::name(r.str("path")),
                      r.str("language") + " — " + r.str("date") + " (código " + std::to_string(r.num("code")) + ")");
                if (auto fs = r.find("files"))
                    for (auto& f : fs->items()) field("Artefato", f.text());
            }
        }
        heading("VÍNCULOS");
        field("Bibliotheca", note_.reference);
        if (!note_.page.empty()) field("Localização", note_.page);
        field("Notas vinculadas", text::join(out_, ", "));
        std::vector<std::string> incoming;
        for (auto& n : in_) incoming.push_back(n.id);
        field("Vínculos recebidos", text::join(incoming, ", "));
        for (const notae::Relation& r : relations_)
            field(r.incoming ? "Relação recebida" : "Relação",
                  r.label + " " + (r.project == app.session().id() ? r.other : r.project + "/" + r.other) +
                      (r.reason.empty() ? "" : ": " + r.reason));
        if (note_.data.flag("independent")) field("Independente", "sem vínculos de propósito");
        heading("AGENDA");
        if (tasks_.empty()) field("Entradas", "Nenhuma. N cria uma tarefa.");
        for (auto& t : tasks_)
            field(t.entry.date.br(), t.entry.title + (t.entry.deadline ? " [prazo]" : "") + " (" +
                                         ui::situation(t.entry, app.today()).text + ")");
    }
    std::string id_;
    notae::Note note_;
    std::vector<std::string> out_;
    std::vector<notae::Relation> relations_;
    std::vector<notae::Note> in_, members_, decisions_;
    std::vector<notae::Task> tasks_;
    int width_ = 0;
    ui::Pager pager_;
};

// The reviewed snapshot remains fixed across watcher refreshes. Confirmation
// checks the revision again in the core, and R deliberately renews the preview.
class PromotionPanel : public Panel {
public:
    PromotionPanel(App& a, std::string id) : Panel(a), id_(std::move(id)) { refresh(); }
    int code() const override { return 128; }
    std::string title() const override { return "Notae — promoção editorial"; }
    std::string status() const override { return "PROMOÇÃO " + pager_.position(); }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"F2", "", "Gravar"}, {"R", "", "Renovar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"F2", "grava a cópia conferida como rascunho independente; não inclui na obra"},
                {"R", "renova a prévia a partir da nota atual"},
                {"PgUp PgDn", "percorre todo o texto da prévia"},
                {"Shell", "scriptorium promove ID --titulo TÍTULO --id ID --formato FORMATO personaliza o destino"},
                {"Proveniência", "scriptorium promocoes confere as fontes e as cópias"}};
    }
    std::string help() const override {
        return preview_ ? "Conferir o texto antes de gravar. A nota de origem fica intacta."
                        : "R renova a prévia; F1 mostra os requisitos.";
    }
    void refresh() override {
        if (!reviewed_) {
            reviewed_ = true;
            try {
                preview_ = scriptorium::promotion(app.workspace(), app.session().id(), args(id_));
                problem_.clear();
            } catch (const Error& e) {
                preview_.reset();
                problem_ = e.what();
            }
            width_ = 0;
            pager_.offset = 0;
        }
        const int width = std::max(1, std::min(app.width() - 4, ui::kReadingWidth));
        if (width_ != width) {
            width_ = width;
            compose();
        }
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "RASCUNHO INDEPENDENTE", "", true);
        pager_.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }
    bool key(const Key& k) override {
        if (k.is(U'R')) {
            reviewed_ = false;
            refresh();
            return true;
        }
        if (k.is(Key::F2)) {
            if (preview_) {
                auto a = args(id_);
                a.options = {{"confirmar", ""}, {"revisao", preview_->revision}};
                invoke(app, "scriptorium promove", a);
            }
            return true;
        }
        return pager_.handle(k);
    }

private:
    void compose() {
        pager_.lines.clear();
        const int width = std::max(1, std::min(width_, ui::kReadingWidth));
        auto append = [&](const std::vector<ui::Line>& lines) {
            pager_.lines.insert(pager_.lines.end(), lines.begin(), lines.end());
        };
        auto field = [&](std::string_view label, std::string_view value) {
            append(ui::field_lines(label, value, width));
        };
        field("Nota de origem", id_);
        if (!preview_) {
            append(ui::wrap_spans({{problem_, {Ink::Alert}}}, width));
            return;
        }
        const auto& p = *preview_;
        field("Título", p.title);
        field("Destino", p.path);
        field("Formato", genres::find(p.genre)->label);
        field("Estado da fonte", notae::state_label(p.record.state));
        field("Referência", p.reference.empty() ? "nenhuma" : p.reference + " (não inserida)");
        field("Na obra", "não incluído");
        pager_.lines.push_back({});
        pager_.lines.push_back(ui::section_line("TEXTO A COPIAR", "", width));
        for (const auto& line : text::lines(p.body)) append(ui::wrap_spans({{line, {Ink::Text}}}, width));
    }
    std::string id_, problem_;
    std::optional<scriptorium::Promotion> preview_;
    bool reviewed_ = false;
    int width_ = 0;
    ui::Pager pager_;
};

class Timeline : public Panel {
public:
    Timeline(App& a, std::string id) : Panel(a), id_(std::move(id)) {
        table_.columns = {{"Data", 10}, {"Hora", 5, false, 1}, {"Nota", 18, false, 1}, {"Evento", 0, false, 0, 20}};
        table_.empty = "Nenhum evento registrado. F3 volta ao catálogo.";
        refresh();
    }
    int code() const override { return 124; }
    std::string title() const override { return "Histórico do Notae"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},
                {"F3", "q", "Voltar"},
                {"Enter", "", "Ficha"},
                {"F7", "", "Acima"},
                {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "abre ficha da nota"},
                {"Histórico",
                 "criação, edição pelo Studium, edição externa registrada, vínculos, arquivo e datas da agenda"},
                {"Agenda", "datas previstas e estados atuais são lidos da agenda; não medem trabalho realizado"},
                {"F7 F8", "percorre páginas"}};
    }
    std::string status() const override { return "EVENTOS " + table_.position(); }
    std::string help() const override { return events_.empty() ? "" : text::clip(events_[table_.cursor].action, 76); }
    void refresh() override {
        events_ = notae::history(app.workspace(), app.session().id(), id_);
        table_.rows.clear();
        for (auto& e : events_)
            table_.rows.push_back(
                {{{date_text(e.date, app.today()), Ink::Label},
                  {e.date.size() >= 16 ? e.date.substr(11, 5) : "", Ink::Label},
                  {e.id, Ink::Link},
                  {e.action, text::starts_with(e.action, "Agenda prevista:") ? Ink::Label : Ink::Record}}});
        table_.clamp();
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), id_.empty() ? "LINHA DO TEMPO" : id_,
                    text::count(events_.size(), "evento", "eventos"), true);
        table_.draw(a.sub(0, 1, a.w(), a.h() - 1), true);
    }
    bool key(const Key& k) override {
        auto r = table_.handle(k);
        if (r.activated && !events_.empty())
            app.attempt([&] { app.open(note_detail(app, events_[table_.cursor].id)); });
        return r.handled;
    }

private:
    std::string id_;
    std::vector<notae::Event> events_;
    ui::Table table_;
};

class Tasks : public Panel {
public:
    Tasks(App& a, std::string id) : Panel(a), id_(std::move(id)) {
        table_.columns = {
            {"Data", 10, false, 0}, {"Nota", 17, false, 2}, {"Assunto", 0, false, 0, 18}, {"Situação", 18, false, 1}};
        table_.operations = {
            {'c', "concluir"}, {'e', "editar"}, {'a', "adiar"}, {'d', "remover", true}, {'f', "ficha"}};
        table_.empty = "Nenhuma entrada vinculada. F2 agenda uma tarefa.";
        refresh();
    }
    int code() const override { return 126; }
    std::string title() const override { return "Agenda do Notae"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F2", "n", "Tarefa"}, {"F3", "q", "Voltar"}, {"Enter", "", "Abrir dia"},
                {"c", "", "Concluir"}, {"F4", "e", "Editar"}, {"a", "", "Adiar"},    {"f", "", "Ficha"},
                {"d", "", "Remover"},  {"o", "", "Todas"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"n F2", "cria uma tarefa; informe --data e, opcionalmente, --prazo"},
                {"Enter", "abre o dia na agenda principal"},
                {"c", "conclui ou reabre a própria entrada da agenda"},
                {"e F4", "altera a entrada da agenda"},
                {"a", "adia a entrada"},
                {"d", "remove a entrada com confirmação; não remove a nota"},
                {"f", "abre uma nota vinculada"},
                {"o", "alterna entradas abertas e todas"}};
    }
    std::string status() const override { return "ENTRADAS " + table_.position(); }
    std::string help() const override {
        if (auto p = table_.pending_text(); !p.empty()) return p;
        if (rows_.empty()) return "";
        return text::clip("Agenda: " + rows_[table_.cursor].entry.id +
                              "; notas: " + text::join(rows_[table_.cursor].notes, ", "),
                          76);
    }
    void refresh() override {
        rows_.clear();
        table_.rows.clear();
        table_.clear_pending();
        for (auto& t : notae::tasks(app.workspace(), app.session().id(), id_)) {
            if (!all_ && t.entry.done) continue;
            rows_.push_back(t);
            auto status = ui::situation(t.entry, app.today());
            table_.rows.push_back({{{t.entry.date.br(), Ink::Label},
                                    {text::join(t.notes, ", "), Ink::Link},
                                    {t.entry.title + (t.entry.deadline ? " [prazo]" : ""), Ink::Text},
                                    {status.text, status.ink}}});
        }
        table_.clamp();
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), id_.empty() ? "ENTRADAS VINCULADAS" : id_,
                    text::count(rows_.size(), "entrada", "entradas"), true);
        ui::field(a, 0, 1, 16, a.w(), "Visibilidade", all_ ? "todas" : "oculta concluídas");
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true);
    }
    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.ask(id_.empty() ? "notae tarefa " : "notae tarefa " + id_ + " --data ");
            return true;
        }
        if (k.is(U'o')) {
            all_ = !all_;
            refresh();
            return true;
        }
        auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        std::vector<Entry> entries;
        for (auto& t : rows_) entries.push_back(t.entry);
        std::vector<std::pair<int, char>> agenda_ops;
        for (auto [row, op] : r.run) {
            if (row < 0 || row >= int(rows_.size())) continue;
            if (op == 'f') {
                auto ids = rows_[row].notes;
                if (ids.size() == 1)
                    app.attempt([&] { app.open(note_detail(app, ids.front())); });
                else
                    app.ask("notae ficha ");
                break;
            }
            agenda_ops.emplace_back(row, op);
        }
        if (!agenda_ops.empty()) run_entry_operations(app, entries, agenda_ops);
        if (r.activated && !rows_.empty()) app.open(day(app, rows_[table_.cursor].entry.date));
        return r.handled;
    }

private:
    std::string id_;
    std::vector<notae::Task> rows_;
    ui::Table table_;
    bool all_ = true;
};
}  // namespace
Made notae_catalogue(App& a, const Arguments& f) { return std::make_unique<Catalogue>(a, f); }
Made note_form(App& a, std::string id, std::string ref, std::string entry) {
    return std::make_unique<NoteForm>(a, std::move(id), std::move(ref), std::move(entry));
}
Made note_promotion(App& a, std::string id) { return std::make_unique<PromotionPanel>(a, std::move(id)); }
Made note_detail(App& a, std::string id) { return std::make_unique<Detail>(a, std::move(id)); }
Made note_history(App& a, std::string id) { return std::make_unique<Timeline>(a, std::move(id)); }
Made note_tasks(App& a, std::string id) { return std::make_unique<Tasks>(a, std::move(id)); }
}  // namespace studium::panels
