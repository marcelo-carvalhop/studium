// Diarium, outside the projects: STU030 entries, STU031 new entry, STU032 material of the projects,
// STU035 reading, STU036 personal agenda. None of them reads the session of a project.
#include <algorithm>
#include <array>
#include <map>
#include <set>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/diarium.hpp"
#include "core/notae.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"

namespace studium::panels {

namespace {

using diarium::Entry;
using diarium::Material;

std::string genre_brief(std::string_view key) {
    const genres::Genre* g = genres::find(key);
    return std::string(g ? g->brief : "diário");
}

// "terça-feira, 22/12/2026"
std::string day_text(Date d) { return std::string(weekday_name(d.weekday())) + ", " + d.br(); }

// The page of a day is titled by its date: the list and the reading say what it is instead of repeating the date.
ui::Value entry_title(const Entry& e) {
    if (e.day_page && e.title == diarium::day_title(e.date)) return {"página do dia", Ink::Label};
    return {e.title, Ink::Text};
}

// ---------------------------------------------------------------- STU030

class Entries : public Panel {
public:
    explicit Entries(App& a) : Panel(a) {
        table_.columns = {{"Data", 10},
                          {"Formato", 9, false, 2},
                          {"Título", 0, false, 0, 20},
                          {"Palavras", 9, true, 1},
                          {"Etiquetas", 18, false, 3}};
        table_.operations = {{'s', "ler"}, {'e', "editar"}, {'d', "retirar", true}};
        table_.empty = "Nenhuma entrada. E escreve a página de hoje; n cria outra entrada.";
        refresh();
    }

    int code() const override { return 30; }
    std::string title() const override { return "Diarium"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F3", "q", "Voltar"}, {"E", "", "Escrever hoje"},  {"F2", "n", "Nova"},
                {"F4", "e", "Editar"}, {"Enter", "", "Ler"},  {"A", "", "Agenda pessoal"}, {"M", "", "Materiais"}};
    }

    bool typing() const override { return filtering_; }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"E", "escreve a página de hoje: cria na primeira vez e abre no editor"},
                {"b  /", "procura: palavras do texto e campos, como em lamport; etiqueta=leitura; ano=2027"},
                {"Esc", "no filtro, volta a mostrar todas as entradas"},
                {"n  F2", "nova entrada: outro dia, um título, ensaio, conto ou poema"},
                {"Enter  s", "lê a entrada, com as citações escritas por extenso"},
                {"e  F4", "abre a entrada no editor"},
                {"M", "referências e notas de todos os projetos, para a entrada da linha"},
                {"A", "agenda pessoal: as entradas e as notas do diário, sem os projetos"},
                {"t", "vai para a entrada de hoje"},
                {"R", "prepara a revisão da semana (ou do mês, do ano): o que o período teve, e a síntese é sua"},
                {"Leitura rápida", "em janelas altas, o começo da entrada da linha, abaixo da lista"},
                {"d", "retira para Diarium/Retiradas; Enter confirma"},
                {"Diarium",
                 "fica em " + files::shorten(diarium::folder(app.workspace())) + ", fora dos projetos e das versões"}};
    }

    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string status() const override { return "ENTRADAS " + table_.position(); }

    std::string help() const override {
        if (filtering_)
            return "Palavras do texto, e campos: etiqueta=, formato=, ano=, de=, ate=, colecao=. Enter aplica; Esc limpa.";
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (!problem_.empty()) return problem_;
        if (entries_.empty())
            return filter_.empty() ? "Escrita pessoal, fora dos projetos. E começa a página de hoje."
                                   : "Nada no diário para esse filtro. b o altera; Esc o limpa.";
        const Entry& e = entries_[static_cast<size_t>(table_.cursor)];
        if (!hits_.empty() && !hits_[static_cast<size_t>(table_.cursor)].empty())
            return text::clip(hits_[static_cast<size_t>(table_.cursor)], 76);
        std::string links =
            text::tally({{e.citations, "citação", "citações"}, {e.links, "nota ligada", "notas ligadas"}});
        return e.path + (links.empty() ? "" : "  " + links);
    }

    void refresh() override {
        const std::string keep = entries_.empty() ? "" : entries_[size_t(table_.cursor)].path;
        const std::vector<Entry> all = diarium::entries(app.workspace());
        const Date today = app.today();
        std::set<int> days;
        year_words_ = today_words_ = today_entries_ = 0;
        for (const Entry& e : all) {  // the day and the year count everything, whatever the filter shows
            if (e.date == today) {
                ++today_entries_;
                today_words_ += e.words;
            }
            if (e.date.year() == today.year() && e.words) {  // a page left blank is not a day of writing
                days.insert(e.date.days);
                year_words_ += e.words;
            }
        }
        entries_.clear();
        hits_.clear();
        problem_.clear();
        if (filter_.empty()) {
            entries_ = all;
        } else {
            try {
                for (diarium::Hit& h : diarium::search(app.workspace(), diarium::parse_filter(filter_, today))) {
                    entries_.push_back(std::move(h.entry));
                    hits_.push_back(std::move(h.line));
                }
            } catch (const Error& e) {
                problem_ = e.what();
                entries_ = all;
            }
        }
        table_.rows.clear();
        table_.empty = filter_.empty() ? "Nenhuma entrada. E escreve a página de hoje; n cria outra entrada."
                                       : "Nada no diário para esse filtro. b o altera; Esc o limpa.";
        for (const Entry& e : entries_) {
            if (e.path == keep) table_.cursor = int(table_.rows.size());
            const ui::Value title = entry_title(e);
            table_.rows.push_back(
                {{{e.date.br(), e.date == today ? Ink::Focus : Ink::Text},
                  {genre_brief(e.genre), Ink::Label},
                  title,
                  {e.words ? number(e.words) : std::string(glyphs().dash), e.words ? Ink::Text : Ink::Faint},
                  {text::join(e.tags, ", "), Ink::Muted}}});
            table_.rows.back().key = e.path;
        }
        year_days_ = long(days.size());
        table_.clamp();
        load_preview();
    }

    void draw(Area a) override {
        const int label = 16;
        const std::string none(glyphs().dash), dot(glyphs().dot);
        std::string today = day_text(app.today()) + " " + dot + " ";
        if (!today_entries_)
            today += "nada escrito; E escreve a página do dia";
        else if (!today_words_)
            today += "página em branco";
        else
            today += text::count(today_words_, "palavra", "palavras") +
                     (today_entries_ > 1 ? " em " + text::count(today_entries_, "entrada", "entradas") : "");
        ui::field(a, 0, 0, label, a.w(), "Hoje", today, today_entries_ ? Ink::Text : Ink::Muted);
        ui::field(a, 0, 1, label, a.w(), "Neste ano",
                  year_words_ ? text::count(year_words_, "palavra", "palavras") + " em " +
                                    text::count(year_days_, "dia de escrita", "dias de escrita")
                              : none);
        if (filtering_) {
            ui::leader(a, 0, 2, label, "Filtro", Ink::Focus);
            edit_.draw(a, label + 2, 2, a.w() - label - 2, true, Ink::Text);
        } else if (!filter_.empty()) {
            ui::field(a, 0, 2, label, a.w(), "Filtro", filter_, problem_.empty() ? Ink::Text : Ink::Alert);
        } else {
            ui::field(a, 0, 2, label, a.w(), "Pasta", files::shorten(diarium::folder(app.workspace())), Ink::Muted);
        }
        ui::section(a, 0, 4, a.w(), filter_.empty() ? "ENTRADAS" : "ENCONTRADAS",
                    entries_.empty() ? "" : text::count(long(entries_.size()), "entrada", "entradas"), !filtering_);
        // In a tall window, the beginning of the entry of the line goes below the list: the diary is read here.
        const bool reading = !entries_.empty() && a.h() >= kReadingHeight;
        const int list = reading ? std::clamp(int(entries_.size()) + 1, 4, (a.h() - 5) / 2) : a.h() - 5;
        table_.draw(a.sub(0, 5, a.w(), list), true, [this](int row) {
            table_.cursor = row;
            load_preview();
        });
        if (!reading) return;
        const int y = 5 + list + 1, width = std::min(a.w(), ui::kReadingWidth);
        ui::section(a, 0, y, a.w(), "LEITURA RÁPIDA", {}, false);
        if (preview_width_ != width) {
            preview_width_ = width;
            preview_.offset = 0;
            const auto& cites = preview_cites_;
            preview_.lines = document_lines(preview_text_, ".org", width, [&cites](std::string_view group) {
                const auto it = cites.find(std::string(group));
                return it == cites.end() ? std::string() : it->second;
            });
            if (preview_.lines.empty()) preview_.lines = {{{"Página em branco. Tecle e para escrever.", {Ink::Muted}}}};
            // With words in the filter, the reading starts where the first of them appears.
            if (const auto f = first_word(); !f.empty())
                for (size_t i = 0; i < preview_.lines.size(); ++i) {
                    std::string line;
                    for (const ui::Span& span : preview_.lines[i]) line += span.text;
                    if (text::plain(line).find(f) != std::string::npos) {
                        preview_.offset = static_cast<int>(i > 0 ? i - 1 : 0);
                        break;
                    }
                }
        }
        preview_.draw(a.sub(0, y + 1, width, a.h() - y - 1));
    }

    bool key(const Key& k) override {
        if (filtering_) {
            if (k.is(Key::Escape)) {
                filtering_ = false;
                filter_.clear();
                refresh();
            } else if (k.is(Key::Enter)) {
                filtering_ = false;
                filter_ = text::trim(edit_.text);
                table_.cursor = 0;
                refresh();
            } else {
                edit_.handle(k);
            }
            return true;
        }
        if (k.is(U'b') || k.is(U'/')) {
            filtering_ = true;
            edit_.set(filter_);
            return true;
        }
        if (k.is(Key::Escape) && !filter_.empty()) {
            filter_.clear();
            refresh();
            return true;
        }
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(diarium_new(app));
            return true;
        }
        if (k.is(U'E')) {
            run_command(app, "diario hoje", {}, {{"editar", "sim"}});
            return true;
        }
        if (k.is(U'A')) {
            app.open(diarium_agenda(app));
            return true;
        }
        if (k.is(U'R')) {  // the person chooses the period on the command line: semana, mes or ano
            app.ask("diario revisao semana --editar");
            return true;
        }
        if (k.is(U'M')) {
            app.open(diarium_materials(app, entries_.empty() ? "" : entries_[size_t(table_.cursor)].path));
            return true;
        }
        if (k.is(U't')) {
            for (size_t i = 0; i < entries_.size(); ++i)
                if (entries_[i].date == app.today()) {
                    table_.cursor = int(i);
                    load_preview();
                    return true;
                }
            app.say(Tone::Info, "Nenhuma entrada hoje. E escreve a página de hoje.");
            return true;
        }
        const int before = table_.cursor;
        const auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (before != table_.cursor) load_preview();
        if (r.activated && !entries_.empty()) {
            app.open(diarium_reader(app, entries_[size_t(table_.cursor)].path));
            return true;
        }
        std::vector<std::pair<std::string, char>> ops;
        for (auto [i, o] : r.run)
            if (i >= 0 && i < int(entries_.size())) ops.emplace_back(entries_[size_t(i)].path, o);
        for (auto& [path, o] : ops) {
            if (o == 's') {
                app.open(diarium_reader(app, path));
                break;
            }
            if (o == 'e') {
                app.edit_personal(path);
                break;
            }
            if (o == 'd') run_command(app, "diario retira", {path}, {{"confirmar", "sim"}});
        }
        return r.handled;
    }

private:
    static constexpr int kReadingHeight = 21;  // 100×30 and taller

    std::string first_word() const {
        if (filter_.empty()) return {};
        try {
            const diarium::Filter f = diarium::parse_filter(filter_, app.today());
            return f.words.empty() ? std::string() : f.words.front();
        } catch (const Error&) {
            return {};
        }
    }

    // Reads the entry of the line and writes out its citations now, so that draw() touches no file.
    void load_preview() {
        preview_width_ = 0;
        preview_text_.clear();
        preview_cites_.clear();
        if (entries_.empty()) return;
        const Entry& e = entries_[size_t(table_.cursor)];
        preview_text_ = files::read_head(files::safe(app.workspace().root(), e.path), 16000);
        if (preview_text_.find("[cite") == std::string::npos) return;
        const diarium::Citations cite(app.workspace(), e.path);
        for (size_t at = preview_text_.find("[cite"); at != std::string::npos;
             at = preview_text_.find("[cite", at + 5)) {
            const size_t colon = preview_text_.find(':', at), end = preview_text_.find(']', at);
            if (colon == std::string::npos || end == std::string::npos || colon > end) continue;
            const std::string group = preview_text_.substr(colon + 1, end - colon - 1);
            if (!preview_cites_.count(group)) preview_cites_[group] = cite(group);
        }
    }

    std::vector<Entry> entries_;
    std::vector<std::string> hits_;  // the line where the words were found, for each entry shown
    std::string filter_, problem_;
    bool filtering_ = false;
    ui::LineEdit edit_;
    long year_days_ = 0, year_words_ = 0, today_words_ = 0, today_entries_ = 0;
    ui::Table table_;
    ui::Pager preview_;
    std::string preview_text_;
    std::map<std::string, std::string> preview_cites_;
    int preview_width_ = 0;
};

// ---------------------------------------------------------------- STU031

class NewEntry : public Panel {
public:
    NewEntry(App& a, Date day) : Panel(a) {
        form_.label_width = kFormLabel;
        const auto add = [&](std::string key, std::string label, int width, std::string help) {
            ui::FormField f;
            f.key = std::move(key);
            f.label = std::move(label);
            f.width = width;
            f.help = std::move(help);
            form_.fields.push_back(std::move(f));
        };
        add("date", "Data", 16, "Dia da entrada: 22/12, ontem, sexta.");
        form_.set("date", day.br());
        form_.fields.back().echo = [this](const ui::Form& f) {
            // What the typed date is: the weekday and how far, and the full date only when it was not typed.
            const auto d = diarium::day(f.value("date"), app.today());
            if (!d) return std::pair{std::string("data não reconhecida"), Ink::Alert};
            const bool whole = text::trim(f.value("date")) == d->br();
            return std::pair{std::string(weekday_name(d->weekday())) + (whole ? "" : ", " + d->br()) + " " +
                                 std::string(glyphs().dot) + " " + relative(*d, app.today()),
                             Ink::Muted};
        };
        add("title", "Título", 54, "Em branco, a página do dia; com título, outra entrada do mesmo dia.");
        add("form", "Formato", 24, "");
        form_.fields.back().kind = ui::FormField::Choice;
        for (const char* key : {"diario", "ensaio", "conto", "poema", "texto"}) {
            const genres::Genre* g = genres::find(key);
            form_.fields.back().options.push_back({std::string(g->key), std::string(g->label)});
        }
        add("tags", "Etiquetas", 40, "Etiquetas do Org, separadas por vírgulas ou espaços: leitura, viagem.");
        describe();
    }

    int code() const override { return 31; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form_.explained(); }
    std::string title() const override { return "Nova entrada do diário"; }
    bool typing() const override { return true; }
    std::vector<KeyHint> hints() const override { return form_hints("Escrever"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("cria a entrada e abre no editor",
                          {{"Título", "em branco, a página do dia, que só existe uma vez"},
                           {"Formato", "diário, ensaio, conto, poema ou texto livre"}});
    }
    std::string status() const override { return "NOVA ENTRADA"; }
    std::string help() const override { return form_.error().empty() ? form_.help() : form_.error(); }

    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "NOVA ENTRADA", {}, true);
        form_.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }

    bool key(const Key& k) override {
        const auto e = form_.handle(k);
        describe();
        if (e == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (e == ui::Form::Event::Submit) {
            if (!diarium::day(form_.value("date"), app.today())) {
                form_.fail("date", "Data: não reconhecida. Exemplos: 22/12, ontem, sexta.");
                return true;
            }
            std::vector<std::string> words;
            if (!text::trim(form_.value("title")).empty()) words.push_back(form_.value("title"));
            if (run_command(app, "diario nova", words,
                            {{"data", form_.value("date")},
                             {"formato", form_.value("form")},
                             {"etiquetas", form_.value("tags")},
                             {"editar", "sim"}}))
                app.back();
            return true;
        }
        return e == ui::Form::Event::Handled;
    }

private:
    void describe() {
        if (const genres::Genre* g = genres::find(form_.value("form")))
            form_.fields[2].help = std::string(g->label) + ": " + std::string(g->help);
    }
    ui::Form form_;
};

// ---------------------------------------------------------------- STU032

class Materials : public Panel {
public:
    Materials(App& a, std::string entry) : Panel(a), entry_(std::move(entry)) {
        table_.columns = {
            {"Projeto", 14, false, 2}, {"Tipo", 12, false, 1}, {"Título", 0, false, 0, 24}, {"Detalhe", 26, false, 3}};
        table_.operations = {{'s', "inserir"}};
        refresh();
    }

    int code() const override { return 32; }
    std::string title() const override { return "Materiais dos projetos"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"Tab", "", "Categoria"}, {"Enter", "s", "Inserir"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "referências, citações e notas"},
                {"Enter  s", "insere ao fim da entrada; a bibliografia do projeto entra no cabeçalho"},
                {"StudiumBiblioteca", "no Vim e no Neovim, insere no cursor de uma entrada do diário"},
                {"studium-insert-material", "no Emacs, insere no cursor de uma entrada do diário"},
                {"Referência", "[cite:@chave] e #+BIBLIOGRAPHY com o arquivo do projeto"},
                {"Citação", "o trecho da nota num bloco QUOTE, com a fonte"},
                {"Nota", "um link Org para o arquivo da nota no projeto"}};
    }
    std::string status() const override {
        return text::upper(kCategories[size_t(category_)]) + " " + table_.position();
    }
    std::string help() const override {
        if (items_.empty()) return entry_.empty() ? "Escolha uma entrada em STU030 e tecle M." : entry_;
        const Material& m = items_[size_t(table_.cursor)];
        return m.id + "  " + m.target;
    }

    void refresh() override {
        all_ = diarium::materials(app.workspace());
        select();
    }

    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "Destino", entry_.empty() ? "selecione uma entrada em STU030" : entry_,
                  entry_.empty() ? Ink::Muted : Ink::Link);
        ui::section(a, 0, 2, a.w(), text::upper(kCategories[size_t(category_)]),
                    items_.empty() ? "" : text::count(long(items_.size()), "material", "materiais"), true);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int i) { table_.cursor = i; });
    }

    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            category_ = (category_ + (k.is(Key::Tab) ? 1 : 2)) % 3;
            select();
            return true;
        }
        const auto r = table_.handle(k);
        if ((r.activated || !r.run.empty()) && !items_.empty()) {
            if (entry_.empty()) {
                app.say(Tone::Info, "Escolha a entrada em STU030 e tecle M, ou use a integração do editor.");
                return true;
            }
            const int row = r.run.empty() ? table_.cursor : r.run.front().first;
            if (run_command(app, "diario insere", {entry_, items_[size_t(row)].id})) app.back();
            return true;
        }
        return r.handled;
    }

private:
    static constexpr std::array<std::string_view, 3> kCategories = {"Referências", "Citações", "Notas"};

    void select() {
        items_.clear();
        table_.rows.clear();
        for (const Material& m : all_) {
            const int c = m.kind == "referência" ? 0 : m.quotation ? 1 : 2;
            if (c != category_) continue;
            items_.push_back(m);
            table_.rows.push_back({{{m.project, Ink::Link},
                                    {m.form, Ink::Label},
                                    {m.title, c == 0 ? Ink::Cite : Ink::Text},
                                    {m.detail, Ink::Muted}}});
        }
        table_.empty = category_ == 0   ? "Nenhuma referência nos projetos."
                       : category_ == 1 ? "Nenhuma nota de citação nos projetos."
                                        : "Nenhuma nota nos projetos.";
        table_.cursor = 0;
        table_.clamp();
    }

    std::string entry_;
    std::vector<Material> all_, items_;
    int category_ = 0;
    ui::Table table_;
};

// ---------------------------------------------------------------- STU035

class Reading : public Panel {
public:
    Reading(App& a, std::string path) : Panel(a), path_(std::move(path)) { refresh(); }

    int code() const override { return 35; }
    std::string title() const override { return "Entrada do diário"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F3", "q", "Voltar"},  {"F4", "e", "Editar"},
                {"L", "", "Levar"},    {"M", "", "Materiais"}, {"[", "", "Anterior"},
                {"]", "", "Seguinte"}, {"F7", "", "Acima"},    {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"F7  F8", "rola o texto"},
                {"[  ]", "entrada anterior, entrada seguinte"},
                {"e  F4", "abre no editor"},
                {"M", "insere uma referência ou nota de um projeto ao fim"},
                {"L", "leva a entrada, ou uma seção dela, a uma nota de um projeto (STU033)"},
                {"N", "abre a nota que veio desta entrada"},
                {"C", "completa o cabeçalho com as bibliografias das citações escritas à mão"},
                {"Citações", "escritas por extenso pelas bibliografias do cabeçalho"}};
    }
    std::string status() const override { return "LEITURA " + pager_.position(); }
    std::string help() const override {
        if (!found_) return "Entrada não encontrada: " + path_;
        return entry_.path +
               (unnamed_ ? "  " + text::count(long(unnamed_), "citação", "citações") + " sem #+BIBLIOGRAPHY: C completa"
                         : "");
    }

    void refresh() override {
        const auto e = diarium::find(app.workspace(), path_);
        found_ = e.has_value();
        if (!found_) return;
        entry_ = *e;
        const int width = std::max(16, std::min(app.width() - 4, ui::kReadingWidth));
        const diarium::Citations cite(app.workspace(), entry_.path);
        const std::string raw = files::read(files::safe(app.workspace().root(), entry_.path));
        measure_ = genres::measure(raw);
        // Where the entry went: "tcc/relogio" becomes the project and the title of the note, while it exists.
        taken_.clear();
        for (const std::string& link : diarium::taken(raw)) {
            const size_t slash = link.find('/');
            Taken t{link.substr(0, slash), slash == std::string::npos ? "" : link.substr(slash + 1), {}};
            app.attempt([&] {
                for (const notae::Note& n : notae::list(app.workspace(), t.project))
                    if (n.id == t.note) t.title = n.title;
            });
            taken_.push_back(std::move(t));
        }
        // The collections that hold it and its relations to other entries (DIA-002, DIA-003), read here, not in draw().
        collections_.clear();
        relations_.clear();
        app.attempt([&] {
            collections_ = diarium::collections_of(app.workspace(), entry_.path);
            for (const diarium::Relation& r : diarium::relations(app.workspace(), entry_.path)) {
                const auto other = diarium::find(app.workspace(), r.entry);
                relations_.push_back((r.way == "para" ? r.how + ": " : "de ") +
                                     (other ? other->title + " (" + other->date.br() + ")" : r.entry) +
                                     (r.way == "de" ? ", " + r.how : ""));
            }
        });
        pager_.lines = document_lines(raw, ".org", width, [&cite](std::string_view g) { return cite(g); });
        unnamed_ = cite.borrowed();
        if (pager_.lines.empty()) pager_.lines.push_back({{"Página em branco. Tecle e para escrever.", {Ink::Muted}}});
    }

    void draw(Area a) override {
        if (!found_) {
            a.put(0, 0, "Entrada não encontrada. A lista está em =030.", {Ink::Muted});
            return;
        }
        const std::string dot(glyphs().dot);
        const ui::Value title = entry_title(entry_);
        ui::field(a, 0, 0, 16, a.w(), "Entrada", title.text, title.ink == Ink::Text ? Ink::Strong : Ink::Label);
        ui::field(a, 0, 1, 16, a.w(), "Data",
                  day_text(entry_.date) + " " + dot + " " + relative(entry_.date, app.today()));
        const genres::Genre* found = genres::find(entry_.genre);
        const genres::Genre& g = found ? *found : *genres::find("diario");
        const std::string more = genres::measure_text(g, measure_, entry_.words);
        ui::field(a, 0, 2, 16, a.w(), "Formato", std::string(g.label) + (more.empty() ? "" : " " + dot + " " + more));
        ui::field(a, 0, 3, 16, a.w(), "Etiquetas",
                  entry_.tags.empty() ? std::string(glyphs().dash) : text::join(entry_.tags, ", "),
                  entry_.tags.empty() ? Ink::Muted : Ink::Text);
        int row = 4;
        if (!taken_.empty()) {
            std::vector<std::string> where;
            for (const Taken& t : taken_)
                where.push_back(t.project + ": " + (t.title.empty() ? t.note + " (não encontrada)" : t.title));
            ui::field(a, 0, row++, 16, a.w(), "Levada para", text::join(where, "; "));
        }
        if (!collections_.empty()) ui::field(a, 0, row++, 16, a.w(), "Coleções", text::join(collections_, ", "));
        if (!relations_.empty()) ui::field(a, 0, row++, 16, a.w(), "Relações", text::join(relations_, "; "));
        const int top = row + 1;
        ui::section(a, 0, top, a.w(), "TEXTO", entry_.words ? text::count(entry_.words, "palavra", "palavras") : "",
                    true);
        pager_.draw(a.sub(0, top + 1, std::min(a.w(), ui::kReadingWidth), a.h() - top - 1));
    }

    bool key(const Key& k) override {
        if (!found_) return false;
        if (k.is(U'e') || k.is(Key::F4)) {
            app.edit_personal(entry_.path);
            return true;
        }
        if (k.is(U'M')) {
            app.open(diarium_materials(app, entry_.path));
            return true;
        }
        if (k.is(U'C')) {
            run_command(app, "diario completa", {entry_.path});
            return true;
        }
        if (k.is(U'L')) {
            app.open(diarium_take(app, entry_.path));
            return true;
        }
        if (k.is(U'N')) {
            if (taken_.empty())
                app.say(Tone::Info, "Esta entrada ainda não foi levada a um projeto. L a leva.");
            else
                app.go(taken_.front().project + "/nota-ficha/" + taken_.front().note);
            return true;
        }
        if (k.is(U'[') || k.is(U']')) {
            const auto all = diarium::entries(app.workspace());  // the newest first
            for (size_t i = 0; i < all.size(); ++i)
                if (all[i].path == entry_.path) {
                    const size_t next = k.is(U'[') ? i + 1 : i - 1;  // "[" goes back in time
                    if (k.is(U']') && i == 0) {
                        app.say(Tone::Info, "Esta é a entrada mais recente.");
                        return true;
                    }
                    if (next >= all.size()) {
                        app.say(Tone::Info, "Esta é a primeira entrada do diário.");
                        return true;
                    }
                    path_ = all[next].path;
                    pager_.offset = 0;
                    refresh();
                    return true;
                }
            return true;
        }
        return pager_.handle(k);
    }

private:
    struct Taken {
        std::string project, note, title;
    };
    std::string path_;
    bool found_ = false;
    size_t unnamed_ = 0;
    Entry entry_;
    genres::Measure measure_;
    std::vector<Taken> taken_;
    std::vector<std::string> collections_, relations_;
    ui::Pager pager_;
};

// ---------------------------------------------------------------- STU033

class Take : public Panel {
public:
    Take(App& a, std::string entry) : Panel(a), entry_(std::move(entry)) {
        form_.label_width = kFormLabel;
        const auto add = [&](std::string key, std::string label, int width, std::string help, bool choice) {
            ui::FormField f;
            f.key = std::move(key);
            f.label = std::move(label);
            f.width = width;
            f.help = std::move(help);
            if (choice) f.kind = ui::FormField::Choice;
            form_.fields.push_back(std::move(f));
        };
        add("project", "Projeto", 40, "Setas escolhem o projeto que recebe a nota.", true);
        app.attempt([&] {
            for (const Project& p : app.workspace().projects())
                form_.fields.back().options.push_back({p.id, p.id + " " + std::string(glyphs().dot) + " " + p.title});
        });
        // The project open behind the diary comes first; then the one that already received a part of the entry,
        // then the first one the entry cites.
        std::string likely = app.in_project() ? app.session().id() : "";
        app.attempt([&] {
            const auto e = diarium::find(app.workspace(), entry_);
            if (!e) return;
            title_ = entry_title(*e).text + " " + std::string(glyphs().dot) + " " + e->date.br();
            const std::string raw = files::read(files::safe(app.workspace().root(), e->path));
            for (const std::string& link : diarium::taken(raw)) {
                taken_.push_back(link);
                if (likely.empty()) likely = link.substr(0, link.find('/'));
            }
            const size_t at = raw.find("Proiecta/");
            if (likely.empty() && at != std::string::npos) likely = raw.substr(at + 9, raw.find('/', at + 9) - at - 9);
        });
        if (!likely.empty()) form_.set("project", likely);
        add("part", "Trecho", 40, "A entrada inteira, ou uma das suas seções.", true);
        app.attempt([&] {
            const auto e = diarium::find(app.workspace(), entry_);
            if (!e) return;
            const std::string raw = files::read(files::safe(app.workspace().root(), e->path));
            bool whole = true;
            for (const diarium::Part& p : diarium::parts(raw, entry_title(*e).text)) {
                form_.fields.back().options.push_back({whole ? "" : p.title, whole ? "entrada inteira" : p.title});
                whole = false;
            }
        });
        add("title", "Título", 54, "Em branco, o título da entrada ou da seção.", false);
        add("type", "Tipo da nota", 24, "O tipo da nota no Notae do projeto.", true);
        form_.fields.back().options = {{"nota", "Nota"}, {"ensaio", "Ensaio"}, {"tecnica", "Nota técnica"}};
        // DIA-004: the way back between the entry and the note only when the person says so.
        add("link", "Vínculo", 24, "Sim: a nota guarda a entrada de onde veio, e a entrada, a nota que fez.", true);
        form_.fields.back().options = {{"", "não"}, {"sim", "sim"}};
    }

    int code() const override { return 33; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form_.explained(); }
    std::string title() const override { return "Levar ao projeto"; }
    bool typing() const override { return true; }
    std::vector<KeyHint> hints() const override { return form_hints("Levar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("cria a nota no projeto: o trecho passa a ter as versões e as cópias dele",
                          {{"Trecho", "a entrada inteira ou uma seção; no editor, as linhas selecionadas"},
                           {"Vínculo", "sim: a nota guarda a entrada de onde veio; a entrada, a nota que fez"},
                           {"Diário", "a entrada continua no diário, como estava; com vínculo, com uma linha a mais"}});
    }
    std::string status() const override { return "LEVAR AO PROJETO"; }
    std::string help() const override { return form_.error().empty() ? form_.help() : form_.error(); }

    void draw(Area a) override {
        ui::field(a, 0, 0, kFormLabel, a.w(), "Entrada", title_.empty() ? entry_ : title_, Ink::Text);
        ui::field(a, 0, 1, kFormLabel, a.w(), "Já levada para",
                  taken_.empty() ? std::string(glyphs().dash) : text::join(taken_, ", "),
                  taken_.empty() ? Ink::Muted : Ink::Text);
        ui::field(a, 0, 2, kFormLabel, a.w(), "No projeto", "nota privada, nas versões e cópias do projeto",
                  Ink::Label);
        ui::section(a, 0, 4, a.w(), "PARA O PROJETO", {}, true);
        form_.draw(a.sub(0, 5, a.w(), a.h() - 5));
    }

    bool key(const Key& k) override {
        const auto e = form_.handle(k);
        if (e == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (e == ui::Form::Event::Submit) {
            if (form_.value("project").empty()) {
                form_.fail("project", "Crie um projeto primeiro.");
                return true;
            }
            // The form is the confirmation: it says what happens, and Ctrl+S is the person's yes.
            std::map<std::string, std::string, std::less<>> options{{"tipo", form_.value("type")}, {"confirmar", ""}};
            if (!form_.value("link").empty()) options["vinculo"] = "";
            if (!form_.value("part").empty()) options["secao"] = form_.value("part");
            if (!form_.value("title").empty()) options["titulo"] = form_.value("title");
            if (run_command(app, "diario leva", {entry_, form_.value("project")}, options)) app.back();
            return true;
        }
        return e == ui::Form::Event::Handled;
    }

private:
    std::string entry_, title_;
    std::vector<std::string> taken_;  // "tcc/para-lembrar": the notes already made from the entry
    ui::Form form_;
};

// ---------------------------------------------------------------- STU036

struct Item {  // one line of the personal agenda: an entry of the diary, or a note for a date
    Date date;
    std::optional<int> time;
    std::string title, origin, path, id;
    bool note = false;
    int line = 0;
    Ink ink = Ink::Text;  // Label for "página do dia"
};

class Personal : public Panel {
public:
    explicit Personal(App& a) : Panel(a), day_(a.today()) {
        table_.columns = {
            {"", 1}, {"Data", 10}, {"Hora", 5, false, 2}, {"Assunto", 0, false, 0, 20}, {"Origem", 12, false, 1}};
        table_.operations = {{'s', "abrir"}, {'e', "editar"}, {'a', "adiar"}, {'d', "remover", true}};
        refresh();
    }

    int code() const override { return 36; }
    std::string title() const override { return "Agenda pessoal"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},   {"F2", "n", "Nota"},   {"F3", "q", "Voltar"},      {"Tab", "", "Zona"},
                {"Enter", "", "Abrir"}, {"E", "", "Escrever"}, {"F7", "", "Mês anterior"}, {"F8", "", "Próximo mês"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"n  F2", "nota numa data: Ligar para a editora 28/12 14h"},
                {"E", "escreve a página do dia selecionado"},
                {"Enter", "no calendário, lê a entrada do dia; na lista, abre a linha"},
                {"a", "adia uma nota: +7d, +2s ou uma data"},
                {"d", "remove uma nota, ou retira uma entrada; Enter confirma"},
                {"[  ]  F7  F8", "mês anterior, próximo mês"},
                {"t", "volta para hoje"},
                {"Tab", "alterna entre o calendário e a lista do mês"},
                {"Agenda pessoal", "só o diário: as entradas e as notas de Diarium/Agenda/agenda.org"}};
    }
    std::string status() const override {
        return zone_ == 0 ? "CALENDÁRIO " + day_.br_short() : "MÊS " + table_.position();
    }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (zone_ == 0) {
            std::vector<std::string> parts;
            for (const Item& i : items_)
                if (i.date == day_) parts.push_back((i.time ? format_time(*i.time) + " " : "") + i.title);
            std::string said = text::join(parts, "; ");
            size_t first = 0;
            if (!said.empty()) text::decode(said, first);  // a sentence: its first letter in capitals
            said = text::upper(said.substr(0, first)) + said.substr(first);
            return day_.br() + ", " + std::string(weekday_name(day_.weekday())) + ", " + relative(day_, app.today()) +
                   "." + (said.empty() ? "" : " " + said + ".");
        }
        if (shown_.empty()) return "";
        const Item& i = shown_[size_t(table_.cursor)];
        return i.path + (i.note ? ":" + std::to_string(i.line + 1) : "");
    }

    void refresh() override {
        items_.clear();
        for (const Entry& e : diarium::entries(app.workspace())) {
            const ui::Value title = entry_title(e);
            items_.push_back({e.date, std::nullopt, title.text, genre_brief(e.genre), e.path, {}, false, 0, title.ink});
        }
        const Agenda agenda = diarium::agenda(app.workspace());
        for (const studium::Entry& e : agenda.entries())
            items_.push_back(
                {e.date, e.time, e.title, "nota", std::string(diarium::kFolder) + "/" + e.path, e.id, true, e.line});
        std::stable_sort(items_.begin(), items_.end(), [](const Item& x, const Item& y) {
            if (x.date != y.date) return x.date < y.date;
            return x.time.value_or(-1) < y.time.value_or(-1);
        });
        words_.clear();
        notes_.clear();
        for (const Entry& e : diarium::entries(app.workspace())) words_[e.date.days] += int(e.words);
        for (const Item& i : items_)
            if (i.note) ++notes_[i.date.days];
        fill();
    }

    void draw(Area a) override {
        const bool wide = a.w() >= 96;
        const int left = ui::kCalendarWidth;
        const int right = left + (wide ? 5 : 3);
        const int stacked = std::clamp((a.h() - 1) / 9, 1, 2);
        ui::CalendarModel model;
        model.today = app.today();
        model.cursor = day_;
        model.active = zone_ == 0;
        model.monday_first = monday_first(app);
        model.mark = [this](Date d) {
            ui::DayMark m;
            if (const auto n = notes_.find(d.days); n != notes_.end()) m.kind = EntryKind::Note;
            if (const auto w = words_.find(d.days); w != words_.end()) {
                m.lines = std::max(1, w->second / 10);  // a page of 300 words shows as a middle bar
                m.versions = 1;
            }
            return m;
        };
        model.on_click = [this](Date d) {
            day_ = d;
            zone_ = 0;
            fill();
        };
        for (int i = 0; i < stacked; ++i) {
            const Date shown = day_.first_of_month().add_months(i);
            const int top = i * 9;
            ui::section(a, 0, top, left, ui::calendar_title(shown.year(), shown.month()), "", zone_ == 0 && i == 0);
            model.year = shown.year();
            model.month = shown.month();
            ui::calendar(a.sub(0, top + 1, left, ui::kCalendarHeight), model);
        }
        if (a.h() - stacked * 9 >= 1) {
            int x = a.put(0, a.h() - 1, ui::kind_glyph(EntryKind::Note), {ui::kind_ink(EntryKind::Note)});
            x = a.put(x + 1, a.h() - 1, "nota", {Ink::Muted}) + 2;
            x = a.put(x, a.h() - 1, glyphs().volume[4], {Ink::Record});
            a.put(x + 1, a.h() - 1, "escrita do dia", {Ink::Muted});
        }
        ui::section(a, right, 0, a.w() - right, "NO MÊS", month_count(), zone_ == 1);
        table_.draw(a.sub(right, 1, a.w() - right, a.h() - 1), zone_ == 1, [this](int row) {
            zone_ = 1;
            table_.cursor = row;
        });
    }

    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = 1 - zone_;
            return true;
        }
        if (k.is(Key::F2) || k.is(U'n')) {
            app.ask("diario nota nova ");
            app.say(Tone::Info, "Assunto, data e hora: Ligar para a editora " + day_.br_short() + " 14h");
            return true;
        }
        if (k.is(U'E')) {
            run_command(app, "diario nova", {}, {{"data", day_.br()}, {"editar", "sim"}});
            return true;
        }
        if (k.is(Key::F7) || k.is(Key::PageUp)) {
            move(day_.add_months(-1));
            return true;
        }
        if (k.is(Key::F8) || k.is(Key::PageDown)) {
            move(day_.add_months(1));
            return true;
        }
        if (zone_ == 0) {
            if (const auto next = ui::calendar_move(k, day_, app.today())) {
                move(*next);
                return true;
            }
            if (k.is(Key::Enter)) {
                for (const Item& i : items_)
                    if (i.date == day_ && !i.note) {
                        app.open(diarium_reader(app, i.path));
                        return true;
                    }
                app.say(Tone::Info, "Nenhuma entrada neste dia. E escreve a página do dia.");
                return true;
            }
            return false;
        }
        const auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        std::vector<std::pair<Item, char>> ops;
        for (auto [i, o] : r.run)
            if (i >= 0 && i < int(shown_.size())) ops.emplace_back(shown_[size_t(i)], o);
        if (r.activated && !shown_.empty()) ops.emplace_back(shown_[size_t(table_.cursor)], 's');
        for (auto& [item, o] : ops) {
            if (o == 's') {
                if (item.note)
                    app.edit_personal(item.path, item.line + 1);
                else
                    app.open(diarium_reader(app, item.path));
                break;
            }
            if (o == 'e') {
                app.edit_personal(item.path, item.note ? item.line + 1 : 0);
                break;
            }
            if (o == 'a') {
                if (item.note)
                    app.ask("diario nota adia " + item.id + " ");
                else
                    app.say(Tone::Info, "Uma entrada tem a data do seu arquivo: só as notas mudam de dia.");
                break;
            }
            if (o == 'd') {
                if (item.note)
                    run_command(app, "diario nota remove", {item.id});
                else
                    run_command(app, "diario retira", {item.path}, {{"confirmar", "sim"}});
            }
        }
        return r.handled;
    }

private:
    void move(Date d) {
        const bool other = d.month() != day_.month() || d.year() != day_.year();
        day_ = d;
        if (other) fill();
    }
    void fill() {
        shown_.clear();
        table_.rows.clear();
        for (const Item& i : items_) {
            if (i.date.month() != day_.month() || i.date.year() != day_.year()) continue;
            shown_.push_back(i);
            table_.rows.push_back(
                {{{i.note ? std::string(ui::kind_glyph(EntryKind::Note)) : std::string(glyphs().volume[4]),
                   i.note ? ui::kind_ink(EntryKind::Note) : Ink::Record},
                  {i.date.br(), i.date == app.today() ? Ink::Focus : Ink::Text},
                  {i.time ? format_time(*i.time) : "", Ink::Label},
                  {i.title, i.ink},
                  {i.origin, Ink::Muted}},
                 i.note ? "nota:" + i.id : "entrada:" + i.path});
        }
        table_.empty = "Nada neste mês. E escreve a página do dia; n anota algo para uma data.";
        table_.clamp();
    }
    std::string month_count() const {
        long entries = 0, notes = 0;
        for (const Item& i : shown_) (i.note ? notes : entries)++;
        return text::tally({{entries, "entrada", "entradas"}, {notes, "nota", "notas"}});
    }

    int zone_ = 0;
    Date day_;
    std::vector<Item> items_, shown_;
    std::map<int, int> words_, notes_;
    ui::Table table_;
};

}  // namespace

Made diarium_entries(App& app) { return std::make_unique<Entries>(app); }
Made diarium_new(App& app, std::optional<Date> day) {
    return std::make_unique<NewEntry>(app, day.value_or(app.today()));
}
Made diarium_materials(App& app, std::string entry) { return std::make_unique<Materials>(app, std::move(entry)); }
Made diarium_reader(App& app, std::string path) { return std::make_unique<Reading>(app, std::move(path)); }
Made diarium_agenda(App& app) { return std::make_unique<Personal>(app); }
Made diarium_take(App& app, std::string entry) { return std::make_unique<Take>(app, std::move(entry)); }

}  // namespace studium::panels
