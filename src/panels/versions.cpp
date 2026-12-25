// STU180: every version of the project, when they are made and what the history occupies. STU182: what changed in
// one of them, and how to recover a file. STU186: the documents changed last, recorded or not.
#include <algorithm>

#include "base/files.hpp"
#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/pager.hpp"

namespace studium::panels {

namespace {

std::vector<ui::Line> difference_lines(const std::string& diff) {
    std::vector<ui::Line> out;
    bool header = false;
    for (const std::string& raw : text::lines(diff)) {
        const std::string line = text::printable(raw);
        if (text::starts_with(line, "diff --git")) {
            header = true;
            if (!out.empty()) out.emplace_back();
            continue;
        }
        if (header) {
            if (text::starts_with(line, "Binary files")) {
                out.push_back({{"Arquivo binário: sem comparação de texto.", {Ink::Muted}}});
                continue;
            }
            if (!text::starts_with(line, "@@")) continue;
        }
        if (text::starts_with(line, "@@")) {
            header = false;
            const size_t plus = line.find('+');
            const std::string at =
                plus == std::string::npos ? "" : line.substr(plus + 1, line.find_first_of(", ", plus) - plus - 1);
            out.push_back({{"linha " + at, {Ink::Muted}}});
            continue;
        }
        const char kind = line.empty() ? ' ' : line[0];
        const std::string rest = line.empty() ? "" : line.substr(1);
        if (kind == '+')
            out.push_back({{"+ ", {Ink::Good}}, {rest, {Ink::Text}}});
        else if (kind == '-')
            out.push_back({{std::string(glyphs().minus) + " ", {Ink::Alert}}, {rest, {Ink::Muted}}});
        else if (kind != '\\')
            out.push_back({{"  " + rest, {Ink::Muted}}});
    }
    return out;
}

class VersionsPanel : public Panel {
public:
    explicit VersionsPanel(App& a) : Panel(a), table_(version_table()) {
        pending_.columns = {{"Situação", 10}, {"Arquivo"}};
        refresh();
    }

    int code() const override { return 180; }
    std::string title() const override { return "Versões"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},  {"F3", "q", "Voltar"},         {"F6", "v", "Registrar versão"},
                {"R", "", "Recentes"}, {"Enter", "", "Ver mudanças"}, {"F7", "", "Acima"},
                {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"", "REGISTRAR"},
                {"F6  v  n", "registra uma versão de tudo o que mudou, com uma descrição"},
                {"i", "inicia o histórico, se o projeto ainda não tiver"},
                {"", "CONSULTAR"},
                {"Enter", "mostra as mudanças da versão e restaura um arquivo"},
                {"R", "documentos alterados por último (STU186)"},
                {"", "QUANDO HÁ VERSÃO"},
                {"automático", "cada mudança feita pelo Studium e cada edição aberta com F4"},
                {"manual", "só o que se registra aqui: config define versoes manual"},
                {"fora", "fontes da Bibliotheca: ficam na pasta, com o SHA-256 na ficha"}};
    }
    std::string status() const override { return "VERSÕES " + table_.position(); }
    std::string help() const override {
        const History& h = app.session().history;
        if (!History::available()) return "O registro de versões usa o Git: sudo apt install git";
        if (!h.active()) return "Este projeto ainda não tem histórico. Tecle i para iniciar. Nada sai desta máquina.";
        return h.pending().empty() ? "" : "Descreva a versão com F6. Uma boa descrição diz por que o texto mudou.";
    }

    void refresh() override {
        const History& h = app.session().history;
        automatic_ = app.workspace().setting("versoes", "automatico") == "automatico";
        bytes_ = h.size();
        fill_versions(table_, h.versions(), app.today());
        table_.empty = !app.session().history_ready ? "Lendo versões."
                       : !h.problem().empty()       ? "O histórico não pôde ser lido: " + h.problem() + "."
                       : h.active()                 ? "Nenhuma versão registrada."
                                                    : "Sem histórico. Tecle i para iniciar.";
        pending_.rows.clear();
        for (const Pending& p : h.pending()) {
            // A file too large for the automatic record says so: it stays here, and in no version, until kept.
            const auto st = p.state == 'D' ? std::nullopt : files::stat(files::join(app.session().root, p.path));
            const bool large = st && st->size > static_cast<uintmax_t>(History::kLargeFile);
            pending_.rows.push_back(
                {{{p.state == 'A'   ? "novo"
                   : p.state == 'D' ? "removido"
                                    : "alterado",
                   Ink::Warn},
                  {large ? p.path + " (acima de 20 MB: fora do registro automático)" : p.path, Ink::Text}}});
        }
    }

    void draw(Area a) override {
        // When a version is made, and what the history occupies: the two questions this screen used to leave open.
        const int half = a.w() / 2 - 2;
        ui::field(a, 0, 0, 16, a.w(), "Registro",
                  automatic_ ? "a cada mudança feita pelo Studium e a cada edição com F4" : "manual: só com F6, aqui");
        ui::field(a, 0, 1, 16, half, "Histórico", bytes_ ? text::size(bytes_) : "", bytes_ ? Ink::Text : Ink::Faint);
        const int top = 3;
        const int waiting = static_cast<int>(pending_.rows.size());
        const auto heights =
            ui::distribute(a.h() - top, {{waiting ? 4 : 0, waiting ? std::min(waiting, 8) + 3 : 0, 1}, {6, 400, 0}});
        if (heights[0]) {
            ui::section(a, 0, top, a.w(), "NÃO REGISTRADO", text::count(waiting, "arquivo", "arquivos"));
            pending_.draw(a.sub(0, top + 1, a.w(), heights[0] - 2), false);
        }
        const int y = top + heights[0];
        ui::section(a, 0, y, a.w(), "REGISTRADO",
                    table_.rows.empty() ? "" : text::count(static_cast<long>(table_.rows.size()), "versão", "versões"),
                    true);
        table_.draw(a.sub(0, y + 1, a.w(), a.h() - y - 1), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(U'i') && !app.session().history.active()) {
            app.execute("versao inicia");
            return true;
        }
        if (k.is(Key::F6) || k.is(U'v') || k.is(Key::F2) || k.is(U'n')) {
            app.ask("versao registra ");
            return true;
        }
        if (k.is(U'R')) {
            app.open(recent(app));
            return true;
        }
        const auto r = table_.handle(k);
        if (r.activated)
            app.open(version(app, app.session().history.versions()[static_cast<size_t>(table_.cursor)].id));
        return r.handled;
    }

private:
    ui::Table table_;
    ui::Table pending_;
    bool automatic_ = true;
    unsigned long long bytes_ = 0;
};

// What was touched last, recorded or not: the documents of every module, the newest first.
class RecentPanel : public Panel {
public:
    explicit RecentPanel(App& a) : Panel(a) {
        table_.columns = {{"Módulo", 13, false, 2},
                          {"Documento", 0, false, 0, 24},
                          {"Arquivo", 34, false, 3},
                          {"Alterado", 12, true},
                          {"Situação", 15, false, 1}};
        table_.operations = {{'s', "ler"}, {'e', "editar"}};
        table_.empty = "Nenhum documento no projeto. Os módulos (1 a 7) criam com n.";
        refresh();
    }

    int code() const override { return 186; }
    std::string title() const override { return "Recentes"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"Enter", "s", "Ler"}, {"F4", "e", "Editar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"s  Enter", "lê o documento"},
                {"e  F4", "abre no editor; ao voltar, a edição vira uma versão"},
                {"Situação", "não registrado: mudou depois da última versão; F6 leva às versões"}};
    }
    std::string status() const override { return "DOCUMENTOS " + table_.position(); }
    std::string help() const override {
        const auto& documents = app.session().documents;
        return documents.empty() ? "" : documents[static_cast<size_t>(table_.cursor)].path;
    }

    void refresh() override {
        const Session& s = app.session();
        table_.rows.clear();
        for (const Document& d : s.documents) {
            const std::string module = d.path.substr(0, d.path.find('/'));
            const bool pending = s.history.state(d.path) != 0;
            table_.rows.push_back({{{d.path.find('/') == std::string::npos ? "Projeto" : module, Ink::Link},
                                    {d.title, Ink::Text},
                                    {d.path, Ink::Muted},
                                    {when(d.modified, app.today()), Ink::Label},
                                    {pending ? "não registrado" : "registrado", pending ? Ink::Warn : Ink::Muted}}});
        }
        table_.clamp();
    }

    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "ALTERADOS POR ÚLTIMO",
                    text::count(static_cast<long>(table_.rows.size()), "documento", "documentos"), true);
        table_.draw(a.sub(0, 1, a.w(), a.h() - 1), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        const auto& documents = app.session().documents;
        if (k.is(Key::F4) && !documents.empty()) {
            app.edit(documents[static_cast<size_t>(table_.cursor)].path);
            return true;
        }
        const auto r = table_.handle(k);
        std::vector<std::pair<std::string, char>> ops;
        for (const auto& [row, op] : r.run)
            if (row >= 0 && row < static_cast<int>(documents.size()))
                ops.emplace_back(documents[static_cast<size_t>(row)].path, op);
        for (const auto& [path, op] : ops) {
            if (op == 'e')
                app.edit(path);
            else
                app.open(reader(app, path));
        }
        if (r.activated && !documents.empty())
            app.open(reader(app, documents[static_cast<size_t>(table_.cursor)].path));
        return r.handled;
    }

private:
    ui::Table table_;
};

class VersionPanel : public Panel {
public:
    VersionPanel(App& a, std::string id) : Panel(a), id_(std::move(id)) {
        table_.columns = {{"Arquivo"}, {"Linhas", 11, true}};
        table_.operations = {{'r', "restaurar", true}};
        table_.empty = "Esta versão não altera arquivos.";
        for (const Version& v : app.session().history.versions())
            if (text::starts_with(v.id, id_) || text::starts_with(id_, v.id)) {
                version_ = v;
                found_ = true;
                break;
            }
        if (!found_) throw Error("Versão não encontrada: " + id_ + ".");
        for (const FileChange& f : version_.files) {
            table_.rows.push_back(
                {{{f.path, Ink::Link}, {f.binary ? "binário" : change_text(f.added, f.removed), Ink::Record}}, f.path});
        }
        load();
    }

    int code() const override { return 182; }
    std::string title() const override { return "Versão"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"r", "r", "Restaurar arquivo"},
                {"Tab", "", "Zona"},  {"F7", "", "Acima"},   {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"j k", "escolhe o arquivo; a comparação acompanha"},
                {"r", "restaura o arquivo como estava nesta versão; Enter confirma"},
                {"Tab", "alterna entre arquivos e comparação"}};
    }
    std::string status() const override {
        return zone_ == 0 ? "ARQUIVOS " + table_.position() : "COMPARAÇÃO " + pager_.position();
    }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        return "Restaurar traz o arquivo desta versão. O estado atual é registrado antes, e nada se perde.";
    }

    void draw(Area a) override {
        const int label = 16;
        const int half = a.w() / 2 - 2;
        a.put(0, 0, text::clip(version_.summary, a.w()), {Ink::Strong, Ink::Canvas, kBold});
        ui::field(a, 0, 2, label, half, "Registrada",
                  version_.when.date.br() + " " + version_.when.clock() + ", " +
                      relative(version_.when.date, app.today()));
        ui::field(a, a.w() - half, 2, label, half, "Versão", version_.id, Ink::Link);
        ui::field(a, 0, 3, label, half, "Autoria", version_.author);
        ui::field(a, a.w() - half, 3, label, half, "Linhas", change_text(version_.added, version_.removed),
                  Ink::Record);
        const int files = std::clamp(static_cast<int>(table_.rows.size()) + 1, 2, std::max(3, (a.h() - 7) / 3));
        ui::section(a, 0, 5, a.w(), "ARQUIVOS",
                    text::count(static_cast<long>(table_.rows.size()), "arquivo", "arquivos"), zone_ == 0);
        table_.draw(a.sub(0, 6, a.w(), files), zone_ == 0, [this](int row) {
            zone_ = 0;
            table_.cursor = row;
            load();
        });
        const int y = 7 + files;
        ui::section(a, 0, y, a.w(), "MUDANÇAS", "", zone_ == 1);
        pager_.draw(a.sub(0, y + 1, a.w(), a.h() - y - 1));
    }

    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = 1 - zone_;
            return true;
        }
        if (zone_ == 1 || k.is(Key::F7) || k.is(Key::F8)) return pager_.handle(k);
        const int before = table_.cursor;
        const auto r = table_.handle(k);
        for (const auto& [row, op] : r.run) {
            const std::string path = version_.files[static_cast<size_t>(row)].path;
            app.execute("versao restaura " + version_.id + " \"" + path + "\"");
        }
        if (r.activated) zone_ = 1;
        if (table_.cursor != before) load();
        return r.handled;
    }

private:
    void load() {
        pager_.offset = 0;
        const std::string path = version_.files.empty() ? "" : version_.files[static_cast<size_t>(table_.cursor)].path;
        pager_.lines = difference_lines(app.session().history.diff(version_.id, path));
    }

    std::string id_;
    bool found_ = false;
    Version version_;
    int zone_ = 0;
    ui::Table table_;
    ui::Pager pager_;
};

}  // namespace

Made versions(App& app) { return std::make_unique<VersionsPanel>(app); }
Made version(App& app, std::string id) { return std::make_unique<VersionPanel>(app, std::move(id)); }
Made recent(App& app) { return std::make_unique<RecentPanel>(app); }

}  // namespace studium::panels
