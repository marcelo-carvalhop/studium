// STU118: a file from outside the project, chosen where the browser saved it, brought into the Bibliotheca. A PDF
// becomes a reference, with what its metadata say; a BibTeX, RIS or CSL JSON file brings its references; any other
// file becomes the source of a new reference, in STU111. The file is moved: it leaves the folder it came from and
// stays only in the project, under a short name (Fontes/0001.pdf); the long name it had is kept in the ficha.
#include <algorithm>

#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

enum class Kind { Up, Folder, Pdf, Library, Other, Link };

struct Choice {  // a line of the listing
    std::string name;
    std::string path;  // absolute
    Kind kind = Kind::Other;
    uintmax_t size = 0;
    long long modified = 0;
};

constexpr size_t kMostShown = 5000;  // a folder of downloads can be huge; the listing is not

std::string kind_label(const Choice& c) {
    switch (c.kind) {
        case Kind::Up:
        case Kind::Folder: return "pasta";
        case Kind::Pdf: return "PDF";
        case Kind::Link: return "vínculo";
        case Kind::Library: {
            const std::string e = files::extension(c.name);
            return e == ".bib" ? "BibTeX" : e == ".ris" ? "RIS" : "CSL JSON";
        }
        case Kind::Other: break;
    }
    return "outro";
}

class Import : public Panel {
public:
    // `key`: the reference that receives the file. `chosen`: the form that asked for a path. Neither: what the file
    // is decides (a PDF, a library, or a new reference).
    Import(App& a, std::string key, std::function<void(const std::string&)> chosen)
        : Panel(a), key_(std::move(key)), chosen_(std::move(chosen)) {
        table_.columns = {
            {"Nome", 0, false, 0, 24}, {"Tipo", 9, false, 1}, {"Tamanho", 9, true, 2}, {"Alterado", 12, true, 3}};
        table_.columns[0].middle = true;  // names from the internet are long; the start and the extension stay
        table_.empty = "Nenhum arquivo nesta pasta. Tecle u para subir uma pasta.";
        folder_ = files::is_directory(app.chosen_folder) ? app.chosen_folder : files::downloads();
        refresh();
    }

    int code() const override { return 118; }
    std::string title() const override { return key_.empty() ? "Importar arquivo" : "Nova fonte da referência"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},
                {"F3", "q", "Voltar"},
                {"Enter", "i", chosen_ ? "Escolher" : "Importar"},
                {"u", "", "Subir"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"", "ESCOLHER"},
                {"i  Enter", "importa o arquivo da linha; numa pasta, entra nela"},
                {"u  Backspace", "sobe uma pasta"},
                {"~", "vai à pasta pessoal; D volta à de downloads"},
                {"", "O QUE ACONTECE COM O ARQUIVO"},
                {"PDF", "vira referência, com título, autoria e DOI lidos do arquivo"},
                {"BibTeX, RIS", "traz as referências, sem fonte; o arquivo fica em Importacoes"},
                {"outro", "abre a nova referência (STU111), com o arquivo como fonte"},
                {"movido", "sai da pasta de origem e fica só no projeto, com nome curto"},
                {"nome", "o nome longo de origem fica guardado na ficha da referência"}};
    }
    std::string status() const override { return "ARQUIVOS " + table_.position(); }
    std::string help() const override {
        if (!problem_.empty()) return problem_;
        if (choices_.empty()) return "";
        const Choice& c = choices_[static_cast<size_t>(table_.cursor)];
        switch (c.kind) {
            case Kind::Up:
                return std::string(files_ + folders_ == 0 ? "Nenhum arquivo nesta pasta. " : "") + "Enter sobe para " +
                       files::shorten(files::parent(folder_)) + ".";
            case Kind::Folder: return c.name + "/: Enter abre a pasta.";
            case Kind::Link: return c.name + ": vínculo simbólico; o Studium não segue vínculos.";
            default: return c.name;
        }
    }

    void refresh() override {
        const std::string kept = choices_.empty() ? "" : choices_[static_cast<size_t>(table_.cursor)].name;
        choices_.clear();
        problem_.clear();
        if (const std::string up = files::parent(folder_); !up.empty()) choices_.push_back({"..", up, Kind::Up, 0, 0});
        std::vector<Choice> folders, documents;
        for (const files::Entry& e : files::list(folder_)) {
            if (e.name.empty() || e.name.front() == '.') continue;  // hidden: never what was just downloaded
            Choice c{e.name, files::join(folder_, e.name), Kind::Other, e.size, e.modified};
            const std::string ext = files::extension(e.name);
            if (e.link)
                c.kind = Kind::Link;
            else if (e.directory)
                c.kind = Kind::Folder;
            else if (!e.regular)
                continue;  // pipes, sockets, devices
            else if (ext == ".pdf")
                c.kind = Kind::Pdf;
            else if (ext == ".bib" || ext == ".ris" || ext == ".json")
                c.kind = Kind::Library;
            (c.kind == Kind::Folder ? folders : documents).push_back(std::move(c));
        }
        // Folders by name; files with the newest first: what was saved a moment ago is at the top.
        std::sort(folders.begin(), folders.end(),
                  [](const Choice& x, const Choice& y) { return text::fold(x.name) < text::fold(y.name); });
        std::sort(documents.begin(), documents.end(), [](const Choice& x, const Choice& y) {
            return x.modified != y.modified ? x.modified > y.modified : x.name < y.name;
        });
        files_ = static_cast<long>(documents.size());
        folders_ = static_cast<long>(folders.size());
        for (Choice& c : folders) choices_.push_back(std::move(c));
        for (Choice& c : documents) {
            if (choices_.size() >= kMostShown) break;
            choices_.push_back(std::move(c));
        }
        if (!files::is_directory(folder_)) problem_ = "Pasta indisponível: " + files::shorten(folder_) + ".";
        table_.rows.clear();
        for (const Choice& c : choices_) {
            const bool place = c.kind == Kind::Up || c.kind == Kind::Folder;
            const Ink ink = c.kind == Kind::Link ? Ink::Muted : place ? Ink::Link : Ink::Text;
            table_.rows.push_back({{{c.kind == Kind::Up ? "../"
                                     : place            ? c.name + "/"
                                                        : c.name,
                                     ink},
                                    {c.kind == Kind::Up ? "" : kind_label(c), Ink::Label},
                                    {place || c.kind == Kind::Link ? "" : text::size(c.size), Ink::Muted},
                                    {c.modified ? when(c.modified, app.today()) : "", Ink::Muted}}});
        }
        table_.cursor = 0;
        for (size_t i = 0; i < choices_.size(); ++i)
            if (choices_[i].name == kept) table_.cursor = static_cast<int>(i);
        if (kept.empty())  // the newest file, which is most often the one just saved; else the first folder
            for (size_t i = 0; i < choices_.size(); ++i)
                if (choices_[i].kind != Kind::Up && (choices_[i].kind != Kind::Folder || files_ == 0)) {
                    table_.cursor = static_cast<int>(i);
                    break;
                }
        table_.clamp();
    }

    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "Pasta", files::shorten(folder_), Ink::Link);
        ui::field(a, 0, 1, 16, a.w(), "Destino",
                  chosen_        ? "a fonte da nova referência; o arquivo é movido ao gravar"
                  : key_.empty() ? "Bibliotheca de " + app.session().id() + "; o arquivo é movido, não copiado"
                                 : "nova fonte de " + key_ + "; o arquivo é movido, não copiado");
        ui::section(a, 0, 3, a.w(), "ARQUIVOS",
                    files_ + folders_ == 0
                        ? "pasta vazia"
                        : text::tally({{files_, "arquivo", "arquivos"}, {folders_, "pasta", "pastas"}}),
                    true);
        table_.draw(a.sub(0, 4, a.w(), a.h() - 4), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(U'u') || k.is(Key::Backspace)) {
            go(files::parent(folder_));
            return true;
        }
        if (k.is(U'~')) {
            go(files::home());
            return true;
        }
        if (k.is(U'D')) {
            go(files::downloads());
            return true;
        }
        if ((k.is(U'i') || k.is(Key::Enter)) && !choices_.empty()) {
            const Choice c = choices_[static_cast<size_t>(table_.cursor)];
            switch (c.kind) {
                case Kind::Up:
                case Kind::Folder: go(c.path); break;
                case Kind::Link:
                    app.say(Tone::Info, c.name + ": vínculo simbólico; o Studium não segue vínculos.");
                    break;
                default: bring(c);
            }
            return true;
        }
        return table_.handle(k).handled;
    }

private:
    void go(const std::string& folder) {
        if (folder.empty() || !files::is_directory(folder)) return;
        const std::string from = folder_;
        folder_ = folder;
        choices_.clear();
        refresh();
        // Going up, the cursor stays on the folder just left; going down, on the newest file, as when it opened.
        for (size_t i = 0; i < choices_.size(); ++i)
            if (choices_[i].kind == Kind::Folder && choices_[i].path == from) table_.cursor = static_cast<int>(i);
    }

    void bring(const Choice& c) {
        app.chosen_folder = folder_;
        if (chosen_) {  // the form below receives the path; this screen closes first
            const auto give = chosen_;
            const std::string path = c.path;
            app.back();
            give(path);
            return;
        }
        if (!key_.empty()) {
            run_command(app, "referencia atualiza", {key_}, {{"arquivo", c.path}, {"mover", "sim"}});
            return;
        }
        const bool reads_pdf = !process::which("pdfinfo").empty() || !process::which("pdftotext").empty();
        if (c.kind == Kind::Pdf && reads_pdf)
            run_command(app, "referencia importa-pdf", {c.path},
                        {{"mover", "sim"}, {"titulo-padrao", title_from_file(c.name)}});
        else if (c.kind == Kind::Library)
            run_command(app, "referencia importa", {c.path}, {{"mover", "sim"}});
        else
            app.replace(bib_form_with(app, c.path, title_from_file(c.name)));  // F3 from the form: the catalogue
    }

    std::string key_;
    std::function<void(const std::string&)> chosen_;
    std::string folder_;
    std::vector<Choice> choices_;
    long files_ = 0, folders_ = 0;
    std::string problem_;
    ui::Table table_;
};

}  // namespace

Made bib_import(App& app, std::string key, std::function<void(const std::string&)> chosen) {
    return std::make_unique<Import>(app, std::move(key), std::move(chosen));
}

}  // namespace studium::panels
