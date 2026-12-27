// STU110 to STU170: the documents of a module. This is the panel to copy when creating a sub-application;
// a commented skeleton is in src/panels/_modelo.cpp.
#include <algorithm>

#include "base/files.hpp"
#include "core/notae.hpp"
#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include <map>
#include <set>
#include "app/editors.hpp"
#include "core/assinatura.hpp"
#include "core/copia.hpp"
#include "core/credito.hpp"
#include "core/espaco.hpp"
#include "core/lixeira.hpp"
#include "core/memoria.hpp"
#include "core/settings.hpp"
#include "core/origem.hpp"
#include "base/process.hpp"
#include "ui/form.hpp"
#include "core/fundacao.hpp"
#include "panels/formulario.hpp"

namespace studium::panels {

namespace {

class ModulePanel : public Panel {
public:
    ModulePanel(App& a, int index, std::string folder) : Panel(a), index_(index), folder_(std::move(folder)) {
        if (folder_.empty()) folder_ = info().name;
        table_.operations = {{'e', "editar"}};
        table_.empty = "Nenhum documento. Tecle n para criar.";
        references_.columns = {{"Chave", 20}, {"Ano", 4}, {"Autoria", 28, false, 2}, {"Título"}};
        references_.empty = "Nenhuma referência em Bibliotheca/referencias.bib. Na Bibliotheca (1), F2 cadastra.";
        refresh();
    }

    int code() const override { return 110 + index_ * 10; }
    std::string title() const override { return std::string(info().name); }

    std::vector<KeyHint> hints() const override {
        std::vector<KeyHint> out = {{"F1", "?", "Ajuda"},  {"F2", "n", "Novo"},    {"F3", "q", "Voltar"},
                                    {"F4", "e", "Editar"}, {"Enter", "", "Abrir"}, {"F6", "v", "Versões"},
                                    {"F7", "", "Acima"},   {"F8", "", "Abaixo"},   {"F9", "/", "Buscar"}};
        if (has_references()) out.insert(out.begin() + 5, {"Tab", "", "Zona"});
        return out;
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "lê o documento ou abre o diretório"},
                {"e  F4", "abre no editor"},
                {"n  F2", "cria um documento a partir de um modelo"},
                {"Alt+n", "captura nota sem sair do módulo"},
                {"notae verifica", "verifica espelhos; notae sincroniza atualiza a cópia sem tocar no original"},
                {"u  Backspace", "sobe um diretório"},
                {"Tab", "alterna entre documentos e referências, na Bibliotheca"}};
    }

    std::string status() const override {
        return zone_ == 0 ? "DOCUMENTOS " + table_.position() : "REFERÊNCIAS " + references_.position();
    }

    std::string help() const override {
        if (!mirror_warning_.empty()) return mirror_warning_;
        if (zone_ == 1) return "Editadas em referencias.bib. Os editores completam a chave após [cite:@";
        if (items_.empty()) return "";
        const Item& item = items_[static_cast<size_t>(table_.cursor)];
        if (item.directory) return item.path + "/";
        if (!item.readable) return item.path + ": o Studium lista este tipo de arquivo, mas não o abre.";
        return item.path;
    }

    void refresh() override {
        const std::string kept = items_.empty() ? "" : items_[static_cast<size_t>(table_.cursor)].path;
        items_ = app.workspace().list(app.session().id(), folder_);
        mirror_warning_ =
            text::starts_with(folder_, "Scriptorium") ? notae::mirror_notice(app.workspace(), app.session().id()) : "";
        for (size_t i = 0; i < items_.size(); ++i)
            if (items_[i].path == kept) table_.cursor = static_cast<int>(i);
        fill();
        load_preview();
        if (has_references()) {
            references_.rows.clear();
            for (const Reference& r : app.workspace().references(app.session().id())) {
                references_.rows.push_back(
                    {{{r.key, Ink::Cite}, {r.year, Ink::Label}, {r.author, Ink::Label}, {r.title, Ink::Text}}});
            }
            references_.clamp();
        }
    }

    void draw(Area a) override {
        const bool split = has_references();
        const auto heights = ui::distribute(
            a.h(), {{5, split ? static_cast<int>(items_.size()) + 2 : 200, 0}, {split ? 6 : 0, split ? 200 : 0, 1}});
        const bool preview = a.w() >= 130 && !split;
        const int width = preview ? a.w() * 11 / 20 : a.w();
        table_.columns[1].hidden = preview;  // the title needs the room, and the path is on the message line
        const std::string place =
            folder_ == info().name ? text::upper(info().label) : text::upper(folder_.substr(info().name.size() + 1));
        int files = 0, folders = 0;
        for (const Item& i : items_) ++(i.directory ? folders : files);
        std::vector<std::string> aside;
        if (folders) aside.push_back(text::count(folders, "diretório", "diretórios"));
        if (files) aside.push_back(text::count(files, "arquivo", "arquivos"));
        ui::section(a, 0, 0, width, place, text::join(aside, ", "), zone_ == 0);
        table_.draw(a.sub(0, 1, width, heights[0] - 1), zone_ == 0, [this](int row) {
            zone_ = 0;
            table_.cursor = row;
            load_preview();
        });
        if (preview) draw_preview(a.sub(width + 4, 0, a.w() - width - 4, a.h()));
        if (heights[1] >= 4) {
            const int y = heights[0] + 1;
            ui::section(a, 0, y, a.w(), "REGISTROS BIBTEX",
                        text::count(static_cast<long>(references_.rows.size()), "registro", "registros"), zone_ == 1);
            references_.draw(a.sub(0, y + 1, a.w(), a.h() - y - 1), zone_ == 1, [this](int row) {
                zone_ = 1;
                references_.cursor = row;
            });
        }
    }

    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n') || k.is(U'a')) {
            app.open(new_document(app, index_));
            return true;
        }  // a, o: letters of v0.1.1
        if (k.is(U'u') || k.is(Key::Backspace)) {
            const std::string up = files::parent(folder_);
            if (up.empty()) {
                app.back();
                return true;
            }
            const std::string from = folder_;
            folder_ = up;
            items_.clear();
            refresh();
            for (size_t i = 0; i < items_.size(); ++i)
                if (items_[i].path == from) table_.cursor = static_cast<int>(i);
            return true;
        }
        if (has_references() && (k.is(Key::Tab) || k.code == Key::BackTab)) {
            zone_ = 1 - zone_;
            return true;
        }
        if (zone_ == 1) {
            if (k.is(Key::F4) || k.is(U'e')) {
                app.edit("Bibliotheca/referencias.bib");
                return true;
            }
            return references_.handle(k).handled;
        }
        if (k.is(Key::F4) && !items_.empty()) {
            edit(table_.cursor);
            return true;
        }
        const int before = table_.cursor;
        const auto r = table_.handle(k.is(U'o') ? Key::of(Key::Enter) : k);
        if (table_.cursor != before) load_preview();
        if (!r.run.empty()) edit(r.run[0].first);
        if (r.activated) activate();
        return r.handled;
    }

private:
    const Module& info() const { return kModules[static_cast<size_t>(index_)]; }
    bool has_references() const { return info().name == "Bibliotheca" && folder_ == info().name; }
    bool writing() const { return info().name == "Scriptorium"; }

    void fill() {
        const Session& s = app.session();
        const Date today = app.today();
        table_.columns = {{"Título"}, {"Arquivo", 30, false, 3}, {"Alterado", 12, false, 1}};
        table_.columns.push_back(writing() ? ui::Column{"Palavras", 8, true, 2} : ui::Column{"Tamanho", 8, true, 4});
        table_.columns.push_back({"Registro", 11, false, 5});
        table_.rows.clear();
        for (const Item& i : items_) {
            const char state = s.history_ready && s.history.active() ? s.history.state(i.path) : '-';
            const ui::Value record = state == '-'   ? ui::Value{"", Ink::Muted}
                                     : state == 0   ? ui::Value{"registrado", Ink::Muted}
                                     : state == 'A' ? ui::Value{"novo", Ink::Warn}
                                                    : ui::Value{"alterado", Ink::Warn};
            if (i.directory) {
                table_.rows.push_back({{{i.name + "/", Ink::Link},
                                        {"", Ink::Muted},
                                        {when(i.modified, today), Ink::Muted},
                                        {i.children ? text::count(i.children, "item", "itens") : "vazio", Ink::Muted},
                                        state == 0 ? ui::Value{"", Ink::Muted} : record}});
                continue;
            }
            std::string measure = size_text(i.size);
            if (writing() && i.readable) measure = number(count_words(files::read(files::join(s.root, i.path))));
            table_.rows.push_back({{{i.readable ? i.title : i.name, i.readable ? Ink::Text : Ink::Muted},
                                    {i.name, Ink::Muted},
                                    {when(i.modified, today), Ink::Label},
                                    {measure, Ink::Label},
                                    record}});
        }
        table_.clamp();
    }

    // The beginning of the selected document. Called when the selection or the file changes, never in draw().
    void load_preview() {
        preview_text_.clear();
        preview_width_ = 0;
        if (has_references() || items_.empty()) return;
        const Item& item = items_[static_cast<size_t>(table_.cursor)];
        if (item.directory || !item.readable) return;
        preview_text_ = files::read_head(files::join(app.session().root, item.path), 8000);
        if (preview_text_.size() == 8000) preview_text_.resize(preview_text_.rfind('\n') + 1);  // whole lines
    }

    void draw_preview(Area a) {
        ui::section(a, 0, 0, a.w(), "LEITURA RÁPIDA");
        if (items_.empty()) return;
        if (preview_width_ != a.w()) {
            const Item& item = items_[static_cast<size_t>(table_.cursor)];
            preview_width_ = a.w();
            preview_.offset = 0;
            preview_.lines =
                document_lines(preview_text_, files::extension(item.name), std::min(a.w(), ui::kReadingWidth));
            const char* reason = item.directory   ? "Enter abre o diretório."
                                 : !item.readable ? "O Studium não abre este tipo de arquivo."
                                                  : "Documento sem texto. Tecle e para escrever.";
            if (preview_.lines.empty()) preview_.lines = {{{reason, {Ink::Muted, Ink::Canvas, kItalic}}}};
        }
        preview_.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }

    void edit(int row) {
        const Item& item = items_[static_cast<size_t>(row)];
        if (item.directory) return;
        app.edit(item.path);
    }

    void activate() {
        const Item& item = items_[static_cast<size_t>(table_.cursor)];
        if (item.directory) {
            folder_ = item.path;
            items_.clear();
            table_.cursor = 0;
            refresh();
        } else if (item.readable) {
            app.open(reader(app, item.path));
        } else {
            app.say(Tone::Warn, "O Studium ainda não abre arquivos " + files::extension(item.name) + ".");
        }
    }

    int index_;
    std::string folder_;
    std::string mirror_warning_;
    int zone_ = 0;
    std::vector<Item> items_;
    ui::Table table_;
    ui::Table references_;
    std::string preview_text_;
    int preview_width_ = 0;  // 0: the lines must be composed again
    ui::Pager preview_;
};

}  // namespace

Made module(App& app, int index, std::string folder) {
    return std::make_unique<ModulePanel>(app, index, std::move(folder));
}

}  // namespace studium::panels

namespace studium::panels {

namespace {

class NewDocument : public FormPanel {
public:
    NewDocument(App& a, int module) : FormPanel(a), module_(module) {
        form_.label_width = 22;
        std::vector<std::pair<std::string, std::string>> options;
        const std::string_view name = kModules[static_cast<size_t>(module)].name;
        for (const Template& t : kTemplates)
            if (text::starts_with(t.folder, name)) options.emplace_back(t.key, t.label);
        for (const Template& t : kTemplates)
            if (!text::starts_with(t.folder, name)) options.emplace_back(t.key, t.label);
        form_.fields.push_back(
            text_field("title", "Título", 72, "O nome do arquivo é derivado do título.", "DOCUMENTO"));
        form_.fields.push_back(choice_field("kind", "Modelo", 34, std::move(options),
                                            "Os modelos são arquivos em Templates e podem ser editados."));
        form_.fields.back().echo = [](const Form& form) -> std::pair<std::string, Ink> {
            const Template* t = find_template(form.value("kind"));
            return {t ? "em " + std::string(t->folder) : "", Ink::Muted};
        };
        form_.fields.push_back(
            toggle_field("open", "Abrir no editor", true, "Abre o documento assim que ele for criado."));
        form_.set("kind", kModules[static_cast<size_t>(module)].document);
    }

    int code() const override { return 111 + module_ * 10; }
    std::string title() const override { return "Novo documento"; }

protected:
    std::string action() const override { return "Criar"; }

    void submit() override {
        if (form_.value("title").empty()) {
            form_.fail("title", "obrigatório");
            return;
        }
        const Document d = app.workspace().new_document(app.session().id(), form_.value("title"), form_.value("kind"));
        const bool open = form_.value("open") == "sim";
        app.record(d.path.substr(0, d.path.find('/')) + ": novo documento, " + d.title, {d.path});
        app.replace(reader(app, d.path));
        app.say(Tone::Done, "Documento criado: " + d.path + ".");
        if (open) app.edit(d.path);
    }

private:
    int module_;
};

}  // namespace

Made new_document(App& app, int module) {
    if (module == 1) return note_form(app);
    if (module == 2) return investigatio_new(app);
    if (module == 3) return scriptorium_new(app);
    return std::make_unique<NewDocument>(app, module);
}

}  // namespace studium::panels
