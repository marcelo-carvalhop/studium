// STU127, the links of a note (NOT-001): what it points to and what points to it, in one table, each with the
// state of the other side; Enter opens that side. The question it answers: "o que se apoia nesta nota, e em que
// ela se apoia?". The rows come from conhecimento::link_table, read in refresh(); nothing here writes.

#include "base/text.hpp"
#include "core/conhecimento.hpp"
#include "core/notae.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

class NoteLinks : public Panel {
public:
    NoteLinks(App& a, std::string id) : Panel(a), id_(std::move(id)) {
        table_.columns = {{"Sentido", 7},
                          {"Tipo", 18, false, 1},
                          {"Título", 0, false, 0, 18},
                          {"Alvo", 24, false, 2, 24, false, true},
                          {"Situação", 15}};
        table_.empty = "Nenhum vínculo. L na ficha vincula outra nota; notae relaciona diz por quê.";
        refresh();
    }

    int code() const override { return 127; }
    std::string title() const override { return "Vínculos da nota"; }

    void refresh() override {
        note_ = notae::get(app.workspace(), app.session().id(), id_);
        rows_ = conhecimento::link_table(app.workspace(), app.session().id(), note_, all_);
        broken_ = 0;
        table_.rows.clear();
        for (const notae::Link& l : rows_) {
            broken_ += l.broken;
            const Ink state = l.broken                                           ? Ink::Alert
                              : l.state == "atrasada"                            ? Ink::Warn
                              : l.state == "arquivada" || l.state == "concluída" ? Ink::Muted
                                                                                 : Ink::Good;
            table_.rows.push_back({{{l.way, Ink::Label},
                                    {l.kind, l.kind == "citação" || l.kind == "referência" ? Ink::Cite : Ink::Text},
                                    {l.title, Ink::Text},
                                    {l.project == app.session().id() ? l.target : l.project + "/" + l.target,
                                     l.open.empty() ? Ink::Muted : Ink::Link},
                                    {l.state, state}},
                                   l.way + "|" + l.kind + "|" + l.project + "|" + l.target});
        }
        table_.clamp();
    }

    void draw(Area a) override {
        const int half = a.w() / 2 - 2;
        ui::field(a, 0, 0, 12, a.w(), "Nota", note_.title);
        ui::field(a, 0, 1, 12, half, "Estado", notae::state_label(note_.epistemic));
        ui::field(a, a.w() - half, 1, 12, half, "Mostra", all_ ? "este e os outros projetos" : "este projeto");
        ui::section(a, 0, 3, a.w(), id_,
                    rows_.empty() ? ""
                    : broken_     ? text::count(static_cast<long>(rows_.size()), "vínculo", "vínculos") + ", " +
                                    text::count(broken_, "quebrado", "quebrados")
                              : text::count(static_cast<long>(rows_.size()), "vínculo", "vínculos"),
                    true);
        table_.draw(a.sub(0, 4, a.w(), a.h() - 4), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(U'o')) {
            all_ = !all_;
            refresh();
            return true;
        }
        if (k.is(U'x') && !rows_.empty()) {
            const notae::Link& l = rows_[static_cast<size_t>(table_.cursor)];
            // The correction is a command: shown first, done with --confirmar.
            if (l.broken && l.way == "saída" && l.project == app.session().id())
                app.ask("notae vinculos corrige " + id_ + " " + l.target + " ");
            else
                app.say(Tone::Info, "Só um vínculo de saída quebrado se corrige daqui.");
            return true;
        }
        const auto r = table_.handle(k);
        if (r.activated && !rows_.empty()) open(rows_[static_cast<size_t>(table_.cursor)]);
        return r.handled;
    }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},
                {"F3", "q", "Voltar"},
                {"Enter", "", "Abrir"},
                {"x", "", "Corrigir"},
                {"o", "", "Projetos"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "abre o outro lado: a ficha da nota, o texto, a referência ou o dia da agenda"},
                {"x", "prepara notae vinculos corrige para um vínculo quebrado; sem --confirmar, só mostra"},
                {"o", "mostra também as relações escritas noutros projetos"}};
    }

    std::string status() const override { return "VÍNCULOS " + table_.position(); }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (rows_.empty()) return "";
        const notae::Link& l = rows_[static_cast<size_t>(table_.cursor)];
        if (l.broken) return l.way == "saída" ? "Quebrado: x prepara a correção do destino." : "Quebrado.";
        if (l.open.empty()) return l.kind + ": nada a abrir daqui.";
        const std::string where = text::starts_with(l.open, "dia:")          ? "o dia " + l.target
                                  : text::starts_with(l.open, "nota:")       ? "a ficha de " + l.target
                                  : text::starts_with(l.open, "referencia:") ? "a referência " + l.target
                                                                             : l.target;
        return "Enter abre " + where + ".";
    }

    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }

private:
    void open(const notae::Link& l) {
        const auto colon = l.open.find(':');
        if (colon == std::string::npos) {
            app.say(Tone::Info, l.kind + ": nada a abrir daqui.");
            return;
        }
        const std::string kind = l.open.substr(0, colon), what = l.open.substr(colon + 1);
        app.attempt([&] {
            if (kind == "nota")
                app.open(note_detail(app, what));
            else if (kind == "arquivo")
                app.open(reader(app, what));
            else if (kind == "referencia")
                app.open(bib_detail(app, what));
            else if (kind == "dia") {
                if (const auto d = Date::parse(what, app.today())) app.open(day(app, *d));
            }
        });
    }

    std::string id_;
    notae::Note note_;
    std::vector<notae::Link> rows_;
    int broken_ = 0;
    bool all_ = false;
    ui::Table table_;
};

}  // namespace

Made note_links(App& app, std::string id) { return std::make_unique<NoteLinks>(app, std::move(id)); }

}  // namespace studium::panels
