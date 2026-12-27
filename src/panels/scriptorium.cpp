// Scriptorium: modelo de painel, dados em refresh(), componentes compartilhados em draw().
#include "base/text.hpp"
#include "base/files.hpp"
#include "core/markup.hpp"
#include "core/scriptorium.hpp"
#include "core/genres.hpp"
#include "core/notae.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"
#include <algorithm>
#include <map>

namespace studium::panels {
namespace {
using namespace scriptorium;
std::string count_pages(size_t n) { return text::count(long(n), "folha", "folhas"); }
const genres::Genre& genre(const Manuscript& m) {
    const genres::Genre* g = genres::find(m.genre);
    return g ? *g : genres::plain_text();
}
// "Poema · 24 versos em 3 estrofes": what the form of the text counts, beyond words.
std::string measure(const Manuscript& m) {
    const genres::Genre& g = genre(m);
    const std::string more = genres::measure_text(g, {long(m.verses), long(m.stanzas), long(m.rules)}, long(m.words));
    return std::string(g.label) + (more.empty() ? "" : " " + std::string(glyphs().dot) + " " + more);
}
ui::Value state_value(const Manuscript& m) {
    if (m.error) return {"revisar", Ink::Alert};
    const auto s = genres::parse_state(m.state).value_or(genres::State::Draft);
    return {std::string(genres::state_label(s)), s == genres::State::Ready    ? Ink::Good
                                                 : s == genres::State::Review ? Ink::Text
                                                                              : Ink::Label};
}
class Catalogue : public Panel {
public:
    explicit Catalogue(App& a) : Panel(a) {
        table.columns = {{"Obra", 7, true},         {"Seção", 19, false, 4},   {"Título", 0, false, 0, 18},
                         {"Formato", 10, false, 1}, {"Palavras", 10, true, 2}, {"A4/B5", 8, true, 5},
                         {"Cópia", 10, true, 3},    {"Estado", 11, false, 0}};
        table.explain("Obra", "lugar na obra principal, como 2.1; fora: ainda não está nela, i o põe");
        table.explain("Seção", "nome do arquivo de redação em Scriptorium");
        table.explain("Título", "título do texto, lido do próprio arquivo");
        table.explain("Formato", "forma do texto: capítulo, seção, resumo, poema; diz como se conta");
        table.explain("Palavras", "palavras do texto, sem a marcação Org");
        table.explain("A4/B5", "páginas estimadas em A4 e em B5");
        table.explain("Cópia", "progresso da transcrição à mão (STU144): percentual ou transcrita");
        table.explain("Estado", "situação do texto: em redação, em revisão ou pronto");
        // No "v" here: v and F6 are the versions of the project on every screen (docs/DESIGN.md, 8.1).
        table.operations = {{'s', "ler"}, {'c', "transcrever"}, {'e', "editar"}, {'d', "retirar", true}};
        table.empty = "Nenhum texto. n cria um, já na obra principal.";
        refresh();
    }
    int code() const override { return 140; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table.explained(); }
    std::string title() const override { return "Scriptorium"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},     {"F3", "q", "Voltar"},    {"F2", "n", "Nova"},
                {"F4", "e", "Editar"},    {"i", "", "Pôr na obra"}, {"Enter", "s", "Ler"},
                {"c", "", "Transcrever"}, {"M", "", "Composição"},  {"B", "", "Biblioteca"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"", "ESCREVER"},
                {"n  F2", "criar um texto; o formulário diz em que obra ele entra, a principal por padrão"},
                {"e  F4", "editar arquivo Org; uma seção vazia também abre"},
                {"N", "criar vários arquivos independentes"},
                {"B", "biblioteca de materiais para arquivo selecionado"},
                {"", "LER E TRANSCREVER"},
                {"s  Enter", "ler a seção compilada"},
                {"c", "retomar sessão de transcrição"},
                {"", "PÔR NA OBRA"},
                {"i", "põe o texto na obra principal, onde a sua forma pede; a coluna Obra diz onde ele ficou"},
                {"M", "abre a composição da obra (STU143) neste texto: ordem, capítulos, seções e papéis"},
                {"", "ORGANIZAR"},
                {"S", "estado do texto: rascunho, revisao ou pronto"},
                {"d  Enter", "retirar a seção; restaurar com scriptorium restaurar"},
                {"P", "abrir os demais arquivos e diretórios"},
                {"", "COMPOR E EXPORTAR"},
                {"M", "composição final: os textos prontos num arquivo único de chamadas"},
                {"x", "exportar manuscrito principal"},
                {"v  F6", "versões do projeto; só de uma seção: scriptorium versao <arquivo>"}};
    }
    std::string place() const override { return table.selected_key(); }
    bool restore(std::string_view key) override { return table.select(key); }
    std::string status() const override { return "SEÇÕES " + table.position(); }
    std::string help() const override {
        auto p = table.pending_text();
        if (!p.empty()) return p;
        if (const std::string column = table.column_help(); !column.empty()) return column;
        if (!mirror.empty()) return mirror;
        if (docs.empty()) return "";
        const Manuscript& m = docs[static_cast<size_t>(table.cursor)];
        return m.path + "  " + measure(m) + (numbers.count(m.path) ? "" : "  · fora da obra: i o põe nela");
    }
    void refresh() override {
        const std::string keep = table.selected_key();  // the rows may change order: the text stays chosen
        auto p = app.session().id();
        mirror = notae::mirror_notice(app.workspace(), p);
        docs = scriptorium::list(app.workspace(), p);
        // The texts in the order of the main work, then the ones outside it: where each one is, at a glance.
        numbers.clear();
        try {
            const Work main = scriptorium::work(app.workspace(), p);
            numbers = call_numbers(main);
            std::map<std::string, size_t> at;
            for (const Section& sec : main.sections)
                if (sec.included) at.emplace(manuscript_path(sec.path) ? sec.path : source_path(sec.path), at.size());
            std::stable_sort(docs.begin(), docs.end(), [&](const Manuscript& x, const Manuscript& y) {
                const auto i = at.find(x.path), j = at.find(y.path);
                return (i == at.end() ? at.size() : i->second) < (j == at.end() ? at.size() : j->second);
            });
            for (const Section& sec : main.sections)
                if (sec.included && fragment_address(sec.path) && !numbers.count(source_path(sec.path)))
                    numbers.emplace(source_path(sec.path), "trecho");
        } catch (const Error&) {
            // a composition that cannot be read is said in STU143; here the texts are listed as they are
        }
        in_work = 0;
        for (const Manuscript& m : docs) in_work += numbers.count(m.path);
        table.rows.clear();
        long words = 0, figs = 0, a4 = 0, b5 = 0, done = 0, total = 0;
        for (auto& m : docs) {
            auto a = paginate(m, format(app.workspace(), p, "A4")), b = paginate(m, format(app.workspace(), p, "B5"));
            auto pr = progress(app.workspace(), p, m.path);
            const auto& pages = pr.format == "B5" ? b : a;
            long d = 0, t = 0;
            for (auto& f : pages)
                for (auto& part : f) {
                    ++t;
                    if (pr.done.count(part.key)) ++d;
                }
            words += m.words;
            figs += m.figures;
            a4 += a.size();
            b5 += b.size();
            done += d;
            total += t;
            const ui::Value copy = t && d == t ? ui::Value{"transcrita", Ink::Good}
                                   : d         ? ui::Value{std::to_string(d * 100 / t) + " %", Ink::Record}
                                               : ui::Value{std::string(glyphs().dash), Ink::Faint};
            const auto place = numbers.find(m.path);
            table.rows.push_back(
                {{place == numbers.end() ? ui::Value{"fora", Ink::Faint} : ui::Value{place->second, Ink::Muted},
                  {files::stem(m.path), Ink::Link},
                  {m.title, Ink::Text},
                  {std::string(genre(m).brief), Ink::Label},
                  {m.words ? number(m.words) : std::string(glyphs().dash), m.words ? Ink::Text : Ink::Faint},
                  {std::to_string(a.size()) + "/" + std::to_string(b.size()), Ink::Muted},
                  copy,
                  state_value(m)}});
            table.rows.back().key = m.path;
        }
        summary = text::tally({{words, "palavra", "palavras"}, {figs, "figura", "figuras"}});
        sheets = words ? "A4: " + count_pages(a4) + ", B5: " + count_pages(b5) : "";
        copied = std::to_string(done) + " de " + text::count(total, "bloco", "blocos");
        table.clamp();
        if (!keep.empty()) table.select(keep);
    }
    void draw(Area a) override {
        const std::string none(glyphs().dash);
        ui::field(a, 0, 0, 16, a.w(), "Volume", summary.empty() ? none : summary);
        ui::field(a, 0, 1, 16, a.w(), "Estimativa", sheets.empty() ? none : sheets);
        ui::field(a, 0, 2, 16, a.w(), "Transcrição", copied);
        ui::section(a, 0, 4, a.w(), "TEXTOS DE REDAÇÃO",
                    docs.empty()
                        ? ""
                        : text::count(docs.size(), "texto", "textos") + ", " +
                              (in_work == docs.size() ? "todos na obra" : std::to_string(in_work) + " na obra"),
                    true);
        table.draw(a.sub(0, 5, a.w(), a.h() - 5), true, [this](int row) { table.cursor = row; });
    }
    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(scriptorium_new(app));
            return true;
        }
        if (k.is(U'P')) {
            app.open(module(app, 3, "Scriptorium"));
            return true;
        }
        if (k.is(U'M')) {
            app.open(scriptorium_composition(app, "manuscrito", docs.empty() ? "" : docs[table.cursor].path));
            return true;
        }
        if (k.is(U'i') && !docs.empty()) {
            const std::string path = docs[table.cursor].path;
            if (const auto number = numbers.find(path); number != numbers.end())
                app.say(Tone::Info, number->second == "trecho"
                                        ? "Um trecho deste texto já está na obra; M a abre."
                                        : "Já está na obra, em " + number->second + ". M abre a composição nele.");
            else
                run_command(app, "scriptorium compoe", {path}, {{"acao", "incluir"}});
            return true;
        }
        if (k.is(U'B')) {
            app.open(scriptorium_library(app, docs.empty() ? "" : docs[table.cursor].path));
            return true;
        }
        if (k.is(U'N')) {
            app.ask("scriptorium novas ");
            return true;
        }
        if (k.is(U'S') && !docs.empty()) {
            app.ask(std::string("scriptorium estado ") + docs[static_cast<size_t>(table.cursor)].path + " ");
            return true;
        }
        if (k.is(U'x')) {
            app.open(scriptorium_export(app));
            return true;
        }
        auto r = table.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (r.activated && !docs.empty()) {
            app.open(scriptorium_reader(app, docs[table.cursor].path));
            return true;
        }
        // Snapshot paths before refresh invalidates the table model.
        std::vector<std::pair<std::string, char>> ops;
        for (auto [i, op] : r.run)
            if (i >= 0 && i < int(docs.size())) ops.emplace_back(docs[i].path, op);
        for (auto& [p, op] : ops) {
            if (op == 's')
                app.open(scriptorium_reader(app, p));
            else if (op == 'c')
                app.open(scriptorium_reader(app, p, true));
            else if (op == 'e')
                app.edit(p, 1);
            else if (op == 'd')
                run_command(app, "scriptorium remover", {p}, {{"confirmar", "sim"}});
        }
        return r.handled;
    }

private:
    std::vector<Manuscript> docs;
    std::map<std::string, std::string> numbers;  // a text of the main work → where it is: "2.1", "trecho"
    size_t in_work = 0;
    ui::Table table;
    std::string summary, sheets, copied, mirror;
};
// STU141: a new text, and the work it goes into. From the composition (n in STU143) it goes right after the call
// chosen there; from the texts (n in STU140), into the main work, where its form belongs. "nenhuma" leaves it only
// in the Scriptorium, outside every work.
class NewSection : public Panel {
public:
    NewSection(App& a, std::string work, std::string after)
        : Panel(a), work_(std::move(work)), after_(std::move(after)) {
        form.label_width = kFormLabel;
        auto add = [&](std::string key, std::string label, int width, std::string help) {
            ui::FormField f;
            f.key = std::move(key);
            f.label = std::move(label);
            f.width = width;
            f.help = std::move(help);
            form.fields.push_back(std::move(f));
        };
        add("title", "Título", 54, "Título do texto; o nome do arquivo vem dele.");
        add("id", "Identificador", 36, "Em branco, deriva do título.");
        for (int i : {0, 1})
            form.fields[i].echo = [](const ui::Form& f) {
                return std::pair{f.value("title").empty() && f.value("id").empty()
                                     ? std::string{}
                                     : section_path(f.value("title"), f.value("id")),
                                 Ink::Muted};
            };
        const std::string p = app.session().id();
        ui::FormField obra;
        obra.key = "obra";
        obra.label = "Obra";
        obra.kind = ui::FormField::Choice;
        obra.width = 46;
        obra.help = "A obra em que o texto entra; nenhuma o deixa só no Scriptorium.";
        for (const std::string& slug : work_slugs(app.workspace(), p)) {
            std::string title = slug;
            try {
                const Work w = scriptorium::work(app.workspace(), p, slug);
                title = w.title;
                if (slug == work_ && !after_.empty())
                    for (const Section& sec : w.sections)
                        if (sec.included && (sec.id == after_ || sec.path == after_))
                            after_title_ = sec.display_title();
            } catch (const Error&) {
                // a work that cannot be read is said in STU143; the choice keeps its name
            }
            if (slug == work_) obra.option = int(obra.options.size());
            obra.options.emplace_back(slug, title);
        }
        obra.options.emplace_back("", "nenhuma: só no Scriptorium");
        form.fields.push_back(std::move(obra));
        ui::FormField place;
        place.key = "lugar";
        place.label = "Lugar";
        place.kind = ui::FormField::Fixed;
        place.ink = Ink::Muted;
        form.fields.push_back(std::move(place));
        form.set("lugar", where());
    }
    int code() const override { return 141; }
    std::vector<std::pair<std::string, std::string>> fields() const override {
        auto out = form.explained();
        out.emplace_back("Lugar", "onde o texto entra na obra: depois da chamada escolhida em STU143, ou onde a "
                                  "forma dele pede; > em STU143 o faz subseção da chamada de cima");
        return out;
    }
    std::string title() const override { return "Nova seção de manuscrito"; }
    bool typing() const override { return true; }
    std::vector<KeyHint> hints() const override { return form_hints("Criar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "próximo campo"},
                {"← →", "na Obra, escolhe a obra, ou nenhuma"},
                {"Ctrl+S", "criar o texto, pô-lo na obra e registrar versão"},
                {"F3", "cancelar criação"},
                {"Lugar", "depois da chamada escolhida na composição, no mesmo nível; > a faz subseção da de cima"},
                {"Composição", "o papel, o título e a ordem do texto na obra ficam em STU143"}};
    }
    std::string status() const override { return "NOVA SEÇÃO"; }
    std::string help() const override { return form.error().empty() ? form.help() : form.error(); }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "NOVA SEÇÃO", {}, true);
        form.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }
    bool key(const Key& k) override {
        auto e = form.handle(k);
        form.set("lugar", where());
        if (e == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (e == ui::Form::Event::Submit) {
            if (text::trim(form.value("title")).empty()) {
                form.fail("title", "Título: obrigatório.");
                return true;
            }
            std::map<std::string, std::string, std::less<>> options = {{"id", form.value("id")}};
            if (const std::string obra = form.value("obra"); !obra.empty()) {
                options["obra"] = obra;
                if (obra == work_ && !after_title_.empty()) options["depois"] = after_;
            }
            run_command(app, "scriptorium nova", {form.value("title")}, options);
            return true;
        }
        return e == ui::Form::Event::Handled;
    }

private:
    std::string where() const {
        const std::string obra = form.value("obra");
        if (obra.empty()) return "fora das obras; i, em STU140 ou STU143, o põe numa delas";
        if (obra == work_ && !after_title_.empty()) return "depois de " + after_title_ + ", no mesmo nível";
        return "onde a forma do texto pede: antes da conclusão";
    }
    std::string work_, after_, after_title_;
    ui::Form form;
};
ui::Line decorated(const Manuscript& m, const std::string& raw, Ink ink, bool expanded) {
    const std::string line = display_footnotes(m, raw);
    ui::Line out;
    size_t last = 0;
    for (const markup::Token& token : markup::manuscript_tokens(line)) {
        if (token.at > last) out.push_back({line.substr(last, token.at - last), {ink}});
        std::string rendered = line.substr(token.at, token.length);
        Ink tint = Ink::Cite;
        if (token.kind == markup::Token::Figure || token.kind == markup::Token::Object) {
            // A call to an object that does not exist stays as written, in Alert.
            const std::string label = (token.kind == markup::Token::Figure ? "fig:" : "") + std::string(token.key);
            tint = Ink::Alert;
            if (const std::string call = object_call(m, label); !call.empty()) {
                rendered = call;
                tint = Ink::Link;
            }
        } else if (token.kind == markup::Token::Term) {
            tint = Ink::Alert;  // a term the glossary does not have stays as written
            for (const Term& t : m.glossary)
                if (t.id == token.key) {
                    rendered = term_call(t, false);
                    tint = Ink::Cite;
                }
        } else if (expanded) {
            rendered = citation(m, std::string(token.key));
            const std::string suffix = text::trim(token.suffix);
            if (token.kind == markup::Token::BracketCitation && !suffix.empty()) rendered += ", " + suffix;
        }
        out.push_back({rendered, {tint}});
        last = token.at + token.length;
    }
    if (last < line.size()) out.push_back({line.substr(last), {ink}});
    return out;
}
class ManuscriptPanel : public Panel {
public:
    ManuscriptPanel(App& a, std::string p, bool transcribe, int line, std::string call)
        : Panel(a), path(std::move(p)), initial_call(std::move(call)), trans(transcribe), initial_line(line) {
        refresh();
    }
    int code() const override { return trans ? 144 : 145; }
    std::string title() const override { return trans ? "Sessão de transcrição" : "Leitor de manuscrito"; }
    std::vector<KeyHint> hints() const override {
        if (trans)
            return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"j", "", "Avançar"},  {"v", "", "Concluir folha"},
                    {"k", "", "Recuar"},  {"m", "", "A4/B5"},    {"F4", "e", "Editar"}, {"o", "", "Figura"}};
        return {{"F1", "?", "Ajuda"},        {"F3", "q", "Voltar"}, {"F4", "e", "Editar"}, {"c", "", "Transcrever"},
                {"j", "", "Bloco seguinte"}, {"k", "", "Anterior"}, {"o", "", "Figura"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        if (trans)
            return {{"Espaço  j", "avançar e gravar progresso"},
                    {"k", "recuar bloco"},
                    {"v", "concluir folha e avançar"},
                    {"[  ]", "folha anterior ou seguinte"},
                    {"m", "alternar A4 e B5"},
                    {"F4  e", "editar arquivo e linha do bloco"},
                    {"o", "abrir figura em segundo plano"},
                    {"F7  F8", "rolar conteúdo da folha"},
                    {"F3", "voltar"}};
        return {{"j  k", "mover foco entre blocos"},
                {"[  ]", "cabeçalho anterior ou seguinte"},
                {"F7  F8", "rolar leitura"},
                {"c", "transcrever a partir do bloco ativo"},
                {"F4  e", "editar arquivo e linha do bloco"},
                {"o", "abrir figura em segundo plano"},
                {"x", "exportar compilação"},
                {"B", "inserir material antes do bloco em foco"}};
    }
    std::string status() const override {
        if (!trans)
            return "LEITURA " + std::to_string(model.blocks.empty() ? 0 : focus + 1) + "/" +
                   std::to_string(model.blocks.size());
        return "TRANSCRIÇÃO " + fmt.name + " · FOLHA " + figure_number(pages.empty() ? 0 : page + 1) + "/" +
               figure_number(pages.size()) + " · BLOCO " + std::to_string(pages.empty() ? 0 : local + 1) + "/" +
               std::to_string(pages.empty() ? 0 : pages[page].size());
    }
    std::string help() const override { return message; }
    void refresh() override {
        auto p = app.session().id();
        std::string oldkey;
        if (!trans && focus < int(model.blocks.size())) oldkey = model.blocks[focus].key;
        model = compile(app.workspace(), p, path);
        pr = progress(app.workspace(), p, path);
        fmt = format(app.workspace(), p, pr.format);
        if (trans) {
            pages = paginate(model, fmt);
            int pos = locate(pages, pr);
            page = 0;
            local = pos;
            while (page + 1 < int(pages.size()) && local >= int(pages[page].size())) local -= int(pages[page++].size());
        } else {
            if (!oldkey.empty())
                for (size_t i = 0; i < model.blocks.size(); ++i)
                    if (model.blocks[i].key == oldkey) {
                        focus = int(i);
                        break;
                    }
            if (!initial_call.empty()) {
                for (size_t i = 0; i < model.blocks.size(); ++i) {
                    const auto& b = model.blocks[i];
                    if (b.kind == Kind::Heading && (b.key == initial_call || b.origin.path == initial_call)) {
                        focus = int(i);
                        break;
                    }
                }
                initial_call.clear();
            }
            if (initial_line > 0) {
                for (size_t i = 0; i < model.blocks.size(); ++i)
                    if (model.blocks[i].origin.path == source_path(path) && model.blocks[i].origin.line <= initial_line)
                        focus = int(i);
                initial_line = 0;
            }
            focus = std::clamp(focus, 0, std::max(0, int(model.blocks.size()) - 1));
        }
        prepare();
    }
    void draw(Area a) override {
        const bool whole = !path.empty() && path.front() == '@';  // a work, not one text
        ui::field(a, 0, 0, 16, a.w(), whole ? "Obra" : "Seção", model.title);
        if (trans)
            ui::field(a, 0, 1, 16, a.w(), "Situação", leaf_done ? "folha concluída" : "folha em cópia",
                      leaf_done ? Ink::Good : Ink::Text);
        else if (!whole)
            ui::field(a, 0, 1, 16, a.w(), "Formato",
                      measure(model) + " " + std::string(glyphs().dot) + " " + state_value(model).text,
                      state_value(model).ink == Ink::Alert ? Ink::Alert : Ink::Text);
        ui::section(a, 0, 3, a.w(), trans ? "FOLHA VIRTUAL" : "TEXTO COMPILADO",
                    trans ? leaf_status : text::count(model.words, "palavra", "palavras"), true);
        pager.draw(a.sub(0, 4, std::min(a.w(), ui::kReadingWidth), a.h() - 4));
    }
    bool key(const Key& k) override {
        if (k.is(U'e') || k.is(Key::F4)) {
            if (auto s = source())
                app.edit(s->path, s->line);
            else if (!path.empty() && path.front() != '@')  // a text with nothing in it yet: the file itself
                app.edit(source_path(path), 1);
            else
                app.say(Tone::Info, "A obra ainda não tem textos. Tecle M no Scriptorium para compô-la.");
            return true;
        }
        if (k.is(U'o')) {
            if (auto b = current(); b && b->kind == Kind::Figure)
                run_command(app, "scriptorium figura", {path, std::to_string(b->figure.number)});
            else
                app.say(Tone::Info, "Posicione o foco sobre uma figura.");
            return true;
        }
        if (k.is(U'B')) {
            auto s = source();
            if (s && manuscript_path(s->path))
                app.open(scriptorium_library(app, s->path, s->line));
            else
                app.say(Tone::Info, "Selecione um bloco de arquivo de redação.");
            return true;
        }
        if (k.is(U'x')) {
            if (!path.empty() && path.front() == '@')
                app.open(scriptorium_export(app, path == "@principal" ? "manuscrito" : path.substr(1)));
            else
                run_command(app, "scriptorium exportar", {path});
            return true;
        }
        if (trans) {
            std::string action;
            if (k.is(U'j') || k.is(U' ') || k.is(Key::Down))
                action = "avancar";
            else if (k.is(U'k') || k.is(Key::Up))
                action = "recuar";
            else if (k.is(U'v'))
                action = "concluir";
            else if (k.is(U'['))
                action = "anterior";
            else if (k.is(U']'))
                action = "seguinte";
            else if (k.is(U'm'))
                action = "alternar";
            if (!action.empty()) {
                run_command(app, "scriptorium transcricao", {path}, {{"acao", action}});
                return true;
            }
            return pager.handle(k);
        }
        if (k.is(U'c')) {
            if (run_command(app, "scriptorium transcricao", {path},
                            {{"bloco", std::to_string(focus)}, {"acao", "posicionar"}}))
                app.open(scriptorium_reader(app, path, true));
            return true;
        }
        if (k.is(U'[') || k.is(U']')) {
            const int step = k.is(U']') ? 1 : -1;
            for (int i = focus + step; i >= 0 && i < int(model.blocks.size()); i += step)
                if (model.blocks[i].kind == Kind::Heading) {
                    focus = i;
                    prepare();
                    return true;
                }
            app.say(Tone::Info, "Não há outro cabeçalho nesta direção.");
            return true;
        }
        if (k.is(U'j') || k.is(Key::Down) || k.is(U'k') || k.is(Key::Up)) {
            focus = std::clamp(focus + (k.is(U'j') || k.is(Key::Down) ? 1 : -1), 0,
                               std::max(0, int(model.blocks.size()) - 1));
            prepare();
            return true;
        }
        if (pager.handle(k)) {
            int off = pager.offset;
            for (size_t i = 0; i < starts.size(); ++i)
                if (starts[i] <= off) focus = int(i);
            prepare(false);
            pager.offset = off;
            return true;
        }
        return false;
    }

private:
    const Block* current() const {
        if (trans) {
            if (pages.empty()) return nullptr;
            return &model.blocks[pages[page][local].block];
        }
        return model.blocks.empty() ? nullptr : &model.blocks[focus];
    }
    std::optional<Source> source() const {
        if (trans && !pages.empty()) return pages[page][local].origin;
        if (auto b = current()) return b->origin;
        return {};
    }
    void prepare(bool scroll = true) {
        pager.lines.clear();
        starts.clear();
        int width = std::max(16, std::min(app.width() - 4, ui::kReadingWidth));
        leaf_done = false;
        auto render = [&](const Block& b, const std::string& content, Ink ink, bool active, int part) {
            starts.push_back(int(pager.lines.size()));
            std::vector<ui::Line> lines;
            auto append = [&](ui::Line line) {
                auto wrap = ui::wrap_spans(line, width - 2);
                lines.insert(lines.end(), wrap.begin(), wrap.end());
            };
            auto field = [&](std::string_view label, const std::string& val, Ink tint) {
                auto fields = ui::field_lines(label, val, width - 2, 16);
                for (auto& l : fields) {
                    if (!l.empty()) l.back().style.fg = tint;
                    lines.push_back(std::move(l));
                }
            };
            if (b.kind == Kind::Figure) {
                auto& f = b.figure;
                append(
                    {{"FIGURA " + (b.number.find('.') != std::string::npos ? b.number : figure_number(f.number)),
                      {Ink::Strong}},
                     {" · " + f.id, {Ink::Link}},
                     {" " + text::repeat(glyphs().rule, std::max(0, width - 17 - text::width(f.id))), {Ink::Trace}}});
                field("Legenda", f.caption, ink);
                if (f.duplicate) field("Identificador", "Identificador de figura duplicado.", Ink::Alert);
                field("Arquivo",
                      f.missing
                          ? "Arquivo ausente: " + f.path
                          : f.path + " (" +
                                (f.width && f.height ? std::to_string(f.width) + "×" + std::to_string(f.height) + " px"
                                                     : "dimensões não identificadas") +
                                " · " + f.format + " · " + size_text(f.bytes) + ")",
                      f.missing ? Ink::Alert : Ink::Muted);
                if (!f.source.empty()) {
                    auto s = f.source;
                    auto sep = s.find(' ');
                    auto ref = s.front() == '@' ? citation(model, s.substr(1, sep == s.npos ? s.npos : sep - 1)) : s;
                    if (s.front() == '@' && sep != s.npos) ref += ", " + text::trim(s.substr(sep + 1));
                    field("Fonte", ref, Ink::Cite);
                }
                field("Espaço caderno",
                      text::count(f.lines, "linha", "linhas") + (part ? " · continuação" : "") +
                          " · tecle o para abrir",
                      ink);
                append({{text::repeat(glyphs().rule, width - 2), {Ink::Trace}}});
            } else {
                if (b.kind == Kind::Table)
                    append(
                        {{"TABELA · " + std::to_string(b.cols) + " col × " + std::to_string(b.rows) + " lin", {ink}}});
                if (b.kind == Kind::Heading)
                    append({{display_footnotes(model, content), {ink, Ink::Canvas, kBold}}});
                else if (b.kind == Kind::Rule) {
                    const std::string mark = std::string(glyphs().dot) + "   " + std::string(glyphs().dot) + "   " +
                                             std::string(glyphs().dot);
                    lines.push_back(
                        {{std::string(std::max(0, (width - 2 - text::width(mark)) / 2), ' ') + mark, {Ink::Muted}}});
                } else if (b.kind == Kind::Verse || b.kind == Kind::Quote) {
                    // Inside the delimiters: verses keep their lines, a quote is set four columns in.
                    const bool verse = b.kind == Kind::Verse;
                    for (const auto& raw : text::lines(content)) {
                        if (text::starts_with(text::fold(text::trim(raw)), "#+")) continue;
                        if (text::trim(raw).empty()) {
                            lines.push_back({});
                            continue;
                        }
                        auto row = decorated(model, verse ? raw : text::trim(raw), ink, trans);
                        auto wrapped = ui::wrap_spans(row, width - 2 - (verse ? 0 : 4) - 4);
                        for (size_t i = 0; i < wrapped.size(); ++i) {
                            // A verse that does not fit goes on with a deeper indent, as printed poetry does.
                            const int indent = verse ? (i ? 4 : 0) : 4;
                            wrapped[i].insert(wrapped[i].begin(), {std::string(indent, ' '), {ink}});
                            lines.push_back(std::move(wrapped[i]));
                        }
                    }
                } else if (b.kind == Kind::Error)
                    append({{content, {Ink::Alert}}});
                else if (b.kind == Kind::Code || b.kind == Kind::Formula || b.kind == Kind::Table) {
                    for (auto& line : text::lines(content)) {
                        // Literal lines preserve indentation and hard-wrap at terminal width.
                        std::string segment;
                        int used = 0;
                        for (size_t pos = 0; pos < line.size();) {
                            size_t start = pos;
                            auto ch = text::decode(line, pos);
                            if (ch == '\t') {
                                int n = 4 - used % 4;
                                segment += std::string(n, ' ');
                                used += n;
                                continue;
                            }
                            int n = text::char_width(ch);
                            if (used + n > width - 2) {
                                lines.push_back({{segment, {ink}}});
                                segment.clear();
                                used = 0;
                            }
                            segment += line.substr(start, pos - start);
                            used += n;
                        }
                        lines.push_back({{segment, {ink}}});
                    }
                } else
                    for (auto& line : text::lines(content)) append(decorated(model, line, ink, trans));
            }
            for (auto& l : lines) {
                l.insert(
                    l.begin(),
                    {active || b.kind == Kind::Formula || b.kind == Kind::Code ? std::string(glyphs().bar) + " " : "  ",
                     {active ? Ink::Focus : ink}});
                pager.lines.push_back(std::move(l));
            }
            pager.lines.push_back({});
        };
        if (trans && !pages.empty()) {
            auto& f = pages[page];
            leaf_done = std::all_of(f.begin(), f.end(), [&](auto& b) { return pr.done.count(b.key) > 0; });
            leaf_status = fmt.name + " · " + count_pages(pages.size());
            for (size_t i = 0; i < f.size(); ++i) {
                auto& b = f[i];
                render(model.blocks[b.block], b.content,
                       int(i) == local                          ? Ink::Strong
                       : pr.done.count(b.key) || int(i) < local ? Ink::Muted
                                                                : Ink::Label,
                       int(i) == local, b.part);
            }
            if (scroll && local < int(starts.size())) pager.show(starts[local]);
        } else if (!trans) {
            for (size_t i = 0; i < model.blocks.size(); ++i) {
                auto& b = model.blocks[i];
                render(b, b.content, int(i) == focus ? Ink::Strong : Ink::Text, int(i) == focus, 0);
            }
            if (scroll && focus < int(starts.size())) pager.show(starts[focus]);
        }
        if (pager.lines.empty()) pager.lines.push_back({{"Nenhum conteúdo. Tecle e para editar.", {Ink::Muted}}});
        if (auto s = source())
            message = s->path + ":" + std::to_string(s->line);
        else
            message = path;
    }
    std::string path, message, leaf_status, initial_call;
    bool trans, leaf_done = false;
    int initial_line = 0, focus = 0, page = 0, local = 0;
    Manuscript model;
    Progress pr;
    Format fmt;
    std::vector<Page> pages;
    std::vector<int> starts;
    ui::Pager pager;
};
}  // namespace
Made scriptorium_catalogue(App& app) { return std::make_unique<Catalogue>(app); }
Made scriptorium_new(App& app, std::string work, std::string after) {
    return std::make_unique<NewSection>(app, std::move(work), std::move(after));
}
Made scriptorium_reader(App& app, std::string path, bool transcribe, int line, std::string call) {
    return std::make_unique<ManuscriptPanel>(app, std::move(path), transcribe, line, std::move(call));
}
}  // namespace studium::panels
