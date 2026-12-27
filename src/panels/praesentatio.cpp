// Praesentatio, comunicação científica: STU170 pacotes, STU171 novo pacote, STU172 composição e auditoria,
// STU175 prévia do texto final. A composição e a auditoria correm em refresh(); draw() só desenha.
#include <algorithm>
#include <set>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/praesentatio.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "ui/form.hpp"

namespace studium::panels {

namespace {

// c promotes (PRE-004): private to review; in review, the first time it prepares the preview, and with a
// preview ready it puts the publication on the command line, for the person to confirm with Enter.
void promote(App& app, const praesentatio::Package& p) {
    const std::string format = praesentatio::preview_format(app.session().root, p.slug);
    if (p.stage == praesentatio::Stage::Review && !format.empty()) {
        app.ask("praesentatio publica " + p.slug + " --formato " + format + " --confirmar");
        app.say(Tone::Info, "A prévia está em Praesentatio/previas/" + p.slug + ". Enter publica exatamente ela.");
        return;
    }
    run_command(app, "praesentatio promove", {p.slug});
}

using praesentatio::Candidate;
using praesentatio::Compiled;
using praesentatio::Finding;
using praesentatio::Package;
using praesentatio::Stage;

constexpr int kLabel = 16;

Ink stage_ink(Stage s) { return s == Stage::Published ? Ink::Good : s == Stage::Review ? Ink::Warn : Ink::Muted; }

// The date of a package as the agenda shows a deadline: late in red, near in orange, done in grey.
Ink due_ink(const Package& p, Date today) {
    if (!p.due) return Ink::Faint;
    if (p.due_done || p.stage == Stage::Published) return Ink::Muted;
    const int days = *p.due - today;
    return days < 0 ? Ink::Alert : days == 0 ? Ink::Focus : days <= 7 ? Ink::Warn : Ink::Label;
}

std::string due_text(const Package& p, Date today) {
    if (!p.due) return {};
    if (p.due_done || p.stage == Stage::Published) return p.due->br() + ", entregue";
    const int days = *p.due - today;
    return p.due->br() + ", " + (days < 0 ? "atrasado " + text::count(-days, "dia", "dias") : relative(*p.due, today));
}

std::string audit_text(const Compiled& c) {
    const std::string count = praesentatio::findings_count(c);
    return count.empty() ? "limpa" : count;
}

// In a column, the part that decides: the critical findings, or else the warnings.
std::string audit_cell(const Compiled& c) {
    if (c.critical()) return text::count(c.critical(), "crítico", "críticos");
    if (c.warnings()) return text::count(c.warnings(), "aviso", "avisos");
    return "limpa";
}

std::string layout_text(const Package& p) {
    return choice_label(praesentatio::destinations(), p.destination) + "; " +
           choice_label(praesentatio::layouts(), p.layout);
}

// The final text as a reader sees it, at most 92 columns: numbered titles, the figures and tables by their
// number and caption, the references with a hanging indent. Built from praesentatio::readable().
std::vector<ui::Line> reading_lines(const std::string& title, const std::vector<praesentatio::Node>& nodes, int width) {
    using praesentatio::Node;
    std::vector<ui::Line> out;
    const auto blank = [&] {
        if (!out.empty() && !out.back().empty()) out.push_back({});
    };
    const auto add = [&](const ui::Line& paragraph, int indent = 0) {
        for (ui::Line& l : ui::wrap_spans(paragraph, width, indent)) out.push_back(std::move(l));
    };
    add({{title, {Ink::Strong, Ink::Canvas, kBold}}});
    std::vector<int> numbers, ordered;  // titles; items of numbered lists, by depth
    int figures = 0, tables = 0;
    for (const Node& n : nodes) {
        if (n.kind != Node::Item) ordered.clear();
        if (n.kind != Node::Item && !out.empty() && !out.back().empty() && n.kind != Node::References) blank();
        switch (n.kind) {
            case Node::Heading: {
                blank();
                numbers.resize(static_cast<size_t>(std::max(1, n.level)), 0);
                ++numbers.back();
                std::string number;
                for (const int v : numbers) number += (number.empty() ? "" : ".") + std::to_string(v);
                add({{number + "  ", {Ink::Label}}, {n.text, {Ink::Strong, Ink::Canvas, kBold}}});
                out.push_back({});
                break;
            }
            case Node::Paragraph: add({{n.text, {Ink::Text}}}); break;
            case Node::Item: {
                ordered.resize(size_t(n.level) + 1, 0);
                const std::string bullet =
                    std::string(size_t(n.level) * 2, ' ') +
                    (n.ordered ? std::to_string(++ordered.back()) + ". " : std::string(glyphs().item) + " ");
                add({{bullet, {Ink::Muted}}, {n.text, {Ink::Text}}}, text::width(bullet));
                break;
            }
            case Node::Code:
                for (const std::string& l : n.lines)
                    out.push_back(
                        {{std::string(glyphs().bar) + " ", {Ink::Trace}}, {text::clip(l, width - 2), {Ink::Label}}});
                break;
            case Node::Quote: {
                std::string body;
                for (const std::string& l : n.lines) body += (body.empty() ? "" : " ") + text::trim(l);
                for (ui::Line& l : ui::wrap_spans({{body, {Ink::Text, Ink::Canvas, kItalic}}}, width - 2)) {
                    l.insert(l.begin(), {std::string(glyphs().bar) + " ", {Ink::Trace}});
                    out.push_back(std::move(l));
                }
                break;
            }
            case Node::Table: {
                add({{"Tabela " + std::to_string(++tables) + " — " + n.text, {Ink::Label}}});
                size_t columns = 0;
                for (const auto& r : n.rows) columns = std::max(columns, r.size());
                std::vector<int> widths(columns, 0);
                for (const auto& r : n.rows)
                    for (size_t i = 0; i < r.size(); ++i)
                        widths[i] = std::max(widths[i], std::min(24, text::width(r[i])));
                for (size_t k = 0; k < n.rows.size(); ++k) {
                    ui::Line line;
                    int x = 0;
                    for (size_t i = 0; i < columns && x < width; ++i) {
                        const std::string cell = i < n.rows[k].size() ? n.rows[k][i] : "";
                        const int room = std::min(widths[i], width - x);
                        line.push_back({text::pad(cell, room) + "  ",
                                        {k == 0 ? Ink::Label : Ink::Text, Ink::Canvas, k == 0 ? kBold : kPlain}});
                        x += room + 2;
                    }
                    out.push_back(std::move(line));
                }
                break;
            }
            case Node::Figure:
                add({{"Figura " + std::to_string(++figures) + " — " + n.text + " ", {Ink::Label}},
                     {"(" + n.asset + ")", {Ink::Link}}});
                break;
            case Node::References: add({{n.text, {Ink::Text}}}, 4); break;
        }
    }
    return out;
}

// ------------------------------------------------------------------ STU170

class Packages : public Panel {
public:
    explicit Packages(App& a) : Panel(a) {
        table_.columns = {{"Pacote"},    {"Destino", 10, false, 3}, {"Formato", 16, false, 4}, {"Prazo", 10, false, 2},
                          {"Estado", 9}, {"Auditoria", 11}};
        table_.explain("Pacote", "o pacote de comunicação, com os itens que reúne do projeto");
        table_.explain("Destino", "para quem ou para quê: orientador, reunião, relatório ou portfólio");
        table_.explain("Formato", "leiaute da publicação: Markdown, LaTeX relatório, Beamer ou HTML");
        table_.explain("Prazo", "data combinada para entregar");
        table_.explain("Estado", "privado, revisão, prévia ou publicado; c promove");
        table_.explain("Auditoria", "resultado da auditoria: o que impede ou não publicar");
        table_.operations = {
            {'s', "abrir"}, {'p', "prévia"}, {'c', "promover"}, {'e', "editar"}, {'d', "remover", true}};
        table_.empty = "Nenhum pacote. Tecle n para compor um relatório, uma pauta de reunião ou um portfólio.";
        refresh();
    }

    int code() const override { return 170; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return table_.explained(); }
    std::string title() const override { return "Praesentatio"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},
                {"F2", "n", "Novo"},
                {"F3", "q", "Voltar"},
                {"F4", "e", "Editar"},
                {"Enter", "", "Compor"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter  s", "abre a composição e a auditoria do pacote (STU172)"},
                {"p", "mostra o texto final, como sairá publicado (STU175)"},
                {"c", "promove a revisão; em revisão, prepara a prévia; pronta, põe a publicação na linha de comando"},
                {"e  F4", "edita a pauta do pacote"},
                {"d", "remove a pauta e o manifesto; as publicações ficam; Enter confirma"},
                {"n  F2", "cria um pacote (STU171)"}};
    }

    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string status() const override { return "PACOTES " + table_.position(); }

    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (const std::string column = table_.column_help(); !column.empty()) return column;
        if (packages_.empty()) return "";
        const Package& p = packages_[static_cast<size_t>(table_.cursor)];
        const Compiled& c = audits_[static_cast<size_t>(table_.cursor)];
        if (c.critical()) return c.findings.front().category + ": " + c.findings.front().detail;
        return p.path + (p.publications.empty() ? "" : "; última publicação em " + p.publications.back().folder);
    }

    void refresh() override {
        const std::string root = app.session().root;
        packages_ = praesentatio::list(root);
        audits_ = praesentatio::compile(app.workspace(), app.session().id(), packages_);
        const Date today = app.today();
        table_.rows.clear();
        for (size_t i = 0; i < packages_.size(); ++i) {
            const Package& p = packages_[i];
            const Compiled& c = audits_[i];
            table_.rows.push_back({{{p.title, Ink::Text},
                                    {choice_label(praesentatio::destinations(), p.destination), Ink::Label},
                                    {choice_label(praesentatio::layouts(), p.layout), Ink::Label},
                                    {p.due ? p.due->br() : std::string(glyphs().dash), due_ink(p, today)},
                                    {std::string(praesentatio::stage_label(p.stage)), stage_ink(p.stage)},
                                    {audit_cell(c), c.critical() ? Ink::Alert : Ink::Label}}});
            table_.rows.back().key = p.slug;
        }
        table_.clamp();
    }

    void draw(Area a) override {
        const Date today = app.today();
        int counts[3] = {0, 0, 0};
        int publications = 0;
        const Package* next = nullptr;
        const Publication* last = nullptr;
        for (const Package& p : packages_) {
            ++counts[static_cast<int>(p.stage)];
            publications += static_cast<int>(p.publications.size());
            if (p.due && !p.due_done && p.stage != Stage::Published && (!next || *p.due < *next->due)) next = &p;
            for (const praesentatio::Publication& pub : p.publications)
                if (!last || pub.date > last->date) last = &pub;
        }
        ui::field(a, 0, 0, kLabel, a.w(), "Pacotes",
                  text::tally({{counts[0], "privado", "privados"},
                               {counts[1], "em revisão", "em revisão"},
                               {counts[2], "publicado", "publicados"}}));
        ui::field(a, 0, 1, kLabel, a.w(), "Próxima entrega", next ? next->title + ", " + due_text(*next, today) : "",
                  next ? due_ink(*next, today) : Ink::Text);
        ui::field(a, 0, 2, kLabel, a.w(), "Publicações",
                  publications ? std::to_string(publications) + ", a última em " +
                                     Date::parse(last->date, today).value_or(today).br()
                               : "");
        ui::section(a, 0, 4, a.w(), "PACOTES",
                    packages_.empty() ? "" : text::count(static_cast<long>(packages_.size()), "pacote", "pacotes"),
                    true);
        table_.draw(a.sub(0, 5, a.w(), a.h() - 5), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(praesentatio_form(app));
            return true;
        }
        const auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (r.activated && !packages_.empty())
            app.open(praesentatio_package(app, packages_[size_t(table_.cursor)].slug));
        std::vector<std::pair<char, Package>> chosen;
        for (const auto& [row, operation] : r.run) chosen.emplace_back(operation, packages_[static_cast<size_t>(row)]);
        for (const auto& [operation, p] : chosen) {
            if (operation == 's') {
                app.open(praesentatio_package(app, p.slug));
                break;
            }
            if (operation == 'p') {
                app.open(praesentatio_preview(app, p.slug));
                break;
            }
            if (operation == 'e') {
                app.edit(p.path);
                break;
            }
            if (operation == 'c') promote(app, p);
            if (operation == 'd') run_command(app, "praesentatio remove", {p.slug});
        }
        return r.handled;
    }

private:
    using Publication = praesentatio::Publication;
    std::vector<Package> packages_;
    std::vector<Compiled> audits_;
    ui::Table table_;
};

// ------------------------------------------------------------------ STU171

class PackageForm : public Panel {
public:
    explicit PackageForm(App& a) : Panel(a) {
        form_.label_width = kFormLabel;
        const auto add = [&](std::string key, std::string label, std::string help, int width) {
            ui::FormField f;
            f.key = std::move(key);
            f.label = std::move(label);
            f.help = std::move(help);
            f.width = width;
            form_.fields.push_back(std::move(f));
        };
        add("titulo", "Título", "Obrigatório. Como o documento se chamará: Relatório parcial de progresso.", 60);
        add("destino", "Destinatário", "Setas alternam: orientador, reunião, relatório técnico ou portfólio.", 14);
        form_.fields.back().kind = ui::FormField::Choice;
        for (const praesentatio::Choice& c : praesentatio::destinations())
            form_.fields.back().options.emplace_back(std::string(c.key), std::string(c.label));
        add("formato", "Formato", "Setas alternam: Markdown, LaTeX relatório, Beamer ou HTML estático.", 22);
        form_.fields.back().kind = ui::FormField::Choice;
        for (const praesentatio::Choice& c : praesentatio::layouts())
            form_.fields.back().options.emplace_back(std::string(c.key), std::string(c.label));
        add("data", "Data prevista", "Opcional. Entra na agenda: 05/04/2027, 5 abr, sexta, +10d.", 20);
        form_.fields.back().echo = [this](const ui::Form& f) -> std::pair<std::string, Ink> {
            const std::string typed = text::trim(f.value("data"));
            if (typed.empty()) return {};
            const Date today = app.today();
            const auto d = Date::parse(typed, today);
            if (!d) return {"data não reconhecida", Ink::Warn};
            return {d->br() + ", " + std::string(weekday_name(d->weekday())) + ", " + relative(*d, today),
                    *d < today ? Ink::Warn : Ink::Text};
        };
        models_ = praesentatio::models(app.workspace());
        add("modelo", "Modelo de pauta", "Setas alternam: a pauta do destinatário ou um modelo de instituição.", 34);
        form_.fields.back().kind = ui::FormField::Choice;
        form_.fields.back().options.emplace_back("", "Pauta do destinatário");
        for (const praesentatio::Model& m : models_)
            form_.fields.back().options.emplace_back(m.slug,
                                                     m.institution.empty() ? m.name : m.name + " · " + m.institution);
        // A project of an institution with a model of its own starts from that model.
        const std::string preferred = praesentatio::model_for(models_, app.session().project.institution);
        if (!preferred.empty()) {
            form_.set("modelo", preferred);
            follow_model();
        }
        chosen_ = form_.value("modelo");
    }

    int code() const override { return 171; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form_.explained(); }
    std::string title() const override { return "Novo pacote de comunicação"; }
    bool typing() const override { return true; }
    std::string status() const override { return "NOVO PACOTE"; }
    std::string help() const override { return form_.error().empty() ? form_.help() : form_.error(); }
    std::vector<KeyHint> hints() const override { return form_hints("Criar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("criar a pauta em Praesentatio/ e abrir a composição",
                          {{"Modelo", "seções de uma instituição; sem modelo, as do destinatário"},
                           {"Destinatário", "decide as seções da pauta sem modelo"},
                           {"Data prevista", "vira um prazo na agenda, na própria pauta"}});
    }

    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "PACOTE", {}, true);
        form_.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }

    bool key(const Key& k) override {
        const auto e = form_.handle(k);
        if (form_.value("modelo") != chosen_) {  // a model brings its destination and its format
            chosen_ = form_.value("modelo");
            follow_model();
        }
        if (e == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (e == ui::Form::Event::Submit) {
            const std::string title = text::trim(form_.value("titulo"));
            if (title.empty()) {
                form_.fail("titulo", "Informe o título do pacote.");
                return true;
            }
            const std::string date = text::trim(form_.value("data"));
            if (!date.empty() && !Date::parse(date, app.today())) {
                form_.fail("data", "Data não reconhecida. Exemplos: 05/04/2027, 5 abr, sexta, +10d.");
                return true;
            }
            std::map<std::string, std::string, std::less<>> options{{"destino", form_.value("destino")},
                                                                    {"formato", form_.value("formato")}};
            if (!date.empty()) options["data"] = date;
            if (!form_.value("modelo").empty()) options["modelo"] = form_.value("modelo");
            run_command(app, "praesentatio novo", {title}, std::move(options));
            return true;
        }
        return e != ui::Form::Event::Ignored;
    }

private:
    void follow_model() {
        for (const praesentatio::Model& m : models_)
            if (m.slug == form_.value("modelo")) {
                if (!m.destination.empty()) form_.set("destino", m.destination);
                if (!m.layout.empty()) form_.set("formato", m.layout);
            }
    }
    std::vector<praesentatio::Model> models_;
    std::string chosen_;

public:
private:
    ui::Form form_;
};

// ------------------------------------------------------------------ STU172

class Composition : public Panel {
public:
    Composition(App& a, std::string slug) : Panel(a), slug_(std::move(slug)) {
        items_.columns = {{"Tipo", 10}, {"Item"}, {"Arquivo", 28, false, 1}};
        items_.operations = {{'s', "abrir"}, {'d', "retirar", true}};
        items_.empty = "Nenhum item. Tab leva aos disponíveis; i inclui.";
        audit_.columns = {
            {"Nível", 7}, {"Categoria", 20, false, 2}, {"Detalhe", 0, false, 0, 40}, {"Local", 26, false, 3}};
        audit_.operations = {{'s', "abrir"}, {'e', "editar"}};
        audit_.empty = "Nenhum alerta. Nada bloqueia a publicação.";
        available_.columns = {{"Tipo", 10}, {"Item"}, {"Arquivo", 28, false, 1}};
        available_.operations = {{'i', "incluir"}, {'s', "abrir"}};
        available_.empty =
            "Nada mais para incluir: hipóteses, resultados executados, textos e referências aparecem aqui.";
        refresh();
    }

    int code() const override { return 172; }
    std::string title() const override { return "Composição do pacote"; }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},
                {"F3", "q", "Voltar"},
                {"p", "", "Prévia"},
                {"c", "", "Promover"},
                {"F4", "", "Editar pauta"},
                {"Tab", "", "Zona"},
                {"Enter", "", zone_ == Available ? "Incluir" : "Abrir"}};
    }

    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "itens do pacote, auditoria, disponíveis"},
                {"i  Enter", "nos disponíveis, inclui o item; a pauta ganha a linha #+INCLUIR:"},
                {"d", "nos itens, retira; Enter confirma"},
                {"s", "abre a origem do item ou o local do alerta"},
                {"p", "mostra o texto final (STU175)"},
                {"c", "promove a revisão; em revisão, prepara a prévia; pronta, põe a publicação na linha de comando"},
                {"F4", "edita a pauta: a ordem e o texto são dela"}};
    }

    std::string status() const override {
        switch (zone_) {
            case Items: return "ITENS " + items_.position();
            case Audit: return "AUDITORIA " + audit_.position();
            default: return "DISPONÍVEIS " + available_.position();
        }
    }

    std::string help() const override {
        if (!found_) return "Pacote não encontrado: " + slug_ + ".";
        for (const ui::Table* t : {&items_, &audit_, &available_})
            if (const std::string pending = t->pending_text(); !pending.empty()) return pending;
        if (zone_ == Audit && !compiled_.findings.empty()) {
            const Finding& f = compiled_.findings[static_cast<size_t>(audit_.cursor)];
            return (f.path.empty() ? "" : f.path + (f.line ? ":" + std::to_string(f.line) : "") + "  ") + f.detail;
        }
        if (zone_ == Items && !package_.items.empty()) return package_.items[static_cast<size_t>(items_.cursor)].target;
        if (zone_ == Available && !candidates_.empty())
            return candidates_[static_cast<size_t>(available_.cursor)].target;
        return package_.path;
    }

    void refresh() override {
        found_ = false;
        try {
            package_ = praesentatio::get(app.session().root, slug_);
            found_ = true;
        } catch (const std::exception&) {
            items_.clear_pending();
            audit_.clear_pending();
            available_.clear_pending();
            return;
        }
        compiled_ = praesentatio::compile(app.workspace(), app.session().id(), package_);
        if (package_.anonymous)  // what may identify the authorship, in the edition for blind review (PRE-002)
            for (Finding& f : praesentatio::identifiers(app.workspace(), app.session().id(), package_, compiled_))
                compiled_.findings.push_back(std::move(f));
        std::vector<Candidate> all = praesentatio::candidates(app.workspace(), app.session().id());
        titles_.clear();
        for (const Document& d : app.session().documents) titles_[d.path] = d.title;  // notes and other texts
        for (const Candidate& c : all) titles_[c.target] = c.title;
        std::set<std::string> included;
        items_.rows.clear();
        for (const praesentatio::Item& i : package_.items) {
            included.insert(i.target);
            const size_t sep = i.target.find("::");
            items_.rows.push_back(
                {{{std::string(praesentatio::item_label(i.kind)), Ink::Label},
                  {item_title(i), i.kind == praesentatio::ItemKind::Reference ? Ink::Cite : Ink::Text},
                  {i.kind == praesentatio::ItemKind::Reference ? "referencias.bib"
                                                               : files::name(i.target.substr(0, sep)),
                   Ink::Link}},
                 i.target});
        }
        candidates_.clear();
        // A recipient profile offers only its kinds (PRE-001); what was already included stays, and the audit says it.
        std::vector<std::string> kinds;
        if (!package_.recipient.empty())
            app.attempt([&] { kinds = praesentatio::recipient(app.workspace(), package_.recipient).kinds; });
        for (Candidate& c : all)
            if (!included.count(c.target) &&
                (kinds.empty() ||
                 std::find(kinds.begin(), kinds.end(), std::string(praesentatio::item_key(c.kind))) != kinds.end()))
                candidates_.push_back(std::move(c));
        available_.rows.clear();
        for (const Candidate& c : candidates_)
            available_.rows.push_back({{{std::string(praesentatio::item_label(c.kind)), Ink::Label},
                                        {c.title, c.kind == praesentatio::ItemKind::Reference ? Ink::Cite : Ink::Text},
                                        {files::name(c.source), Ink::Link}},
                                       c.target});
        audit_.rows.clear();
        for (const Finding& f : compiled_.findings)
            audit_.rows.push_back({{{f.critical   ? "crítico"
                                     : f.decision ? "decisão"
                                                  : "aviso",
                                     f.critical ? Ink::Alert : Ink::Warn},
                                    {f.category, Ink::Label},
                                    {f.detail, Ink::Text},
                                    {files::name(f.path) + (f.line ? ":" + std::to_string(f.line) : ""), Ink::Link}}});
        items_.clamp();
        audit_.clamp();
        available_.clamp();
    }

    void draw(Area a) override {
        if (!found_) {
            a.put(0, 0, "Pacote não encontrado. Consulte a lista em =170.", {Ink::Muted});
            return;
        }
        const Date today = app.today();
        const bool two = a.w() >= 96;
        const int half = two ? a.w() / 2 - 2 : a.w();
        ui::field(a, 0, 0, kLabel, half, "Pacote", package_.title, Ink::Strong);
        ui::field(a, two ? a.w() - half : 0, two ? 0 : 1, kLabel, half, "Estado",
                  std::string(praesentatio::stage_label(package_.stage)), stage_ink(package_.stage));
        ui::field(a, 0, two ? 1 : 2, kLabel, half, "Destino", layout_text(package_));
        if (two)
            ui::field(a, a.w() - half, 1, kLabel, half, "Prazo", due_text(package_, today), due_ink(package_, today));
        const int top = two ? 2 : 3;  // the section of each zone keeps a blank line above it
        const int n_items = static_cast<int>(package_.items.size()),
                  n_audit = static_cast<int>(compiled_.findings.size());
        const int n_available = static_cast<int>(candidates_.size());
        const auto heights = ui::distribute(a.h() - top, {
                                                             {3, std::max(1, n_items) + 3, 0, 1},
                                                             {3, std::max(1, n_audit) + 3, 0, 0},
                                                             {4, std::max(1, n_available) + 3, 1, 2},
                                                         });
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
        zone(Items, "ITENS DO PACOTE", n_items ? text::count(n_items, "item", "itens") : "", items_, heights[0]);
        zone(Audit, "AUDITORIA", praesentatio::findings_count(compiled_), audit_, heights[1]);
        zone(Available, "DISPONÍVEIS", n_available ? text::count(n_available, "item", "itens") : "", available_,
             heights[2]);
    }

    bool key(const Key& k) override {
        if (!found_) return false;
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = static_cast<Zone>((zone_ + (k.is(Key::Tab) ? 1 : 2)) % 3);
            return true;
        }
        if (k.is(Key::F4)) {
            app.edit(package_.path);
            return true;
        }
        if (k.is(U'p')) {
            app.open(praesentatio_preview(app, package_.slug));
            return true;
        }
        if (k.is(U'c')) {
            promote(app, package_);
            return true;
        }
        if (zone_ == Items) {
            const auto r = items_.handle(k);
            std::vector<std::pair<char, praesentatio::Item>> chosen;
            for (const auto& [row, operation] : r.run) chosen.emplace_back(operation, package_.items[size_t(row)]);
            if (r.activated && !package_.items.empty()) open_item(package_.items[size_t(items_.cursor)].target);
            for (const auto& [operation, item] : chosen) {
                if (operation == 's') {
                    open_item(item.target);
                    break;
                }
                if (operation == 'd') run_command(app, "praesentatio retira", {package_.slug, item.target});
            }
            if (r.handled) return true;
        } else if (zone_ == Audit) {
            const auto r = audit_.handle(k);
            const auto at = [&](int row) -> const Finding& { return compiled_.findings[size_t(row)]; };
            if (r.activated && !compiled_.findings.empty()) open_finding(at(audit_.cursor), false);
            for (const auto& [row, operation] : r.run) {
                open_finding(at(row), operation == 'e');
                break;
            }
            if (r.handled) return true;
        } else {
            const auto r = available_.handle(k);
            std::vector<std::pair<char, Candidate>> chosen;
            for (const auto& [row, operation] : r.run) chosen.emplace_back(operation, candidates_[size_t(row)]);
            if (r.activated && !candidates_.empty()) chosen.emplace_back('i', candidates_[size_t(available_.cursor)]);
            for (const auto& [operation, c] : chosen) {
                if (operation == 's') {
                    open_item(c.target);
                    break;
                }
                if (operation == 'i' && !run_command(app, "praesentatio inclui", {package_.slug, c.target})) break;
            }
            if (r.handled) return true;
        }
        if (k.is(U'e')) {
            app.edit(package_.path);
            return true;
        }
        return false;
    }

private:
    enum Zone { Items, Audit, Available };

    std::string item_title(const praesentatio::Item& i) const {
        if (!i.caption.empty()) return i.caption;
        if (const auto it = titles_.find(i.target); it != titles_.end()) return text::trim(it->second);
        const size_t sep = i.target.find("::");
        return sep == std::string::npos ? i.target : i.target.substr(sep + 2);
    }

    void open_item(const std::string& target) {
        if (target.empty()) return;
        if (target[0] == '@') {
            app.attempt([&] { app.go("referencia/" + target.substr(1)); });
            return;
        }
        const size_t sep = target.find("::");
        const std::string path = target.substr(0, sep);
        const auto& documents = app.session().documents;
        if (std::any_of(documents.begin(), documents.end(), [&](const Document& d) { return d.path == path; }))
            app.open(reader(app, path));
        else
            app.say(Tone::Info, path + ": abra com o visualizador do sistema.");
    }

    void open_finding(const Finding& f, bool edit) {
        if (f.path.empty()) return;
        if (edit) {
            app.edit(f.path, f.line ? f.line - 1 : 0);
            return;
        }
        const auto& documents = app.session().documents;
        if (std::any_of(documents.begin(), documents.end(), [&](const Document& d) { return d.path == f.path; }))
            app.open(reader(app, f.path, f.line ? f.line - 1 : 0));
        else
            app.edit(f.path, f.line ? f.line - 1 : 0);
    }

    std::string slug_;
    bool found_ = false;
    Package package_;
    Compiled compiled_;
    std::vector<Candidate> candidates_;
    std::map<std::string, std::string> titles_;  // of every candidate, included or not
    ui::Table items_, audit_, available_;
    Zone zone_ = Items;
};

// ------------------------------------------------------------------ STU175

class Preview : public Panel {
public:
    Preview(App& a, std::string slug) : Panel(a), slug_(std::move(slug)) { refresh(); }

    int code() const override { return 175; }
    std::string title() const override { return "Prévia da publicação"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},        {"F3", "q", "Voltar"}, {"c", "", "Promover"},
                {"F4", "e", "Editar pauta"}, {"F7", "", "Acima"},   {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {
            {"F7  F8", "rolam o texto"},
            {"c",
             "promove a revisão; em revisão, prepara a prévia (Praesentatio/previas/); pronta, põe a publicação no comando"},
            {"e  F4", "edita a pauta"}};
    }
    std::string status() const override { return "PRÉVIA " + pager_.position(); }
    std::string help() const override {
        if (!found_) return "Pacote não encontrado: " + slug_ + ".";
        if (compiled_.critical()) return compiled_.findings.front().category + ": " + compiled_.findings.front().detail;
        return "Texto limpo, sem comentários nem regiões privadas. Figuras: " +
               (compiled_.assets.empty() ? std::string("nenhuma") : std::to_string(compiled_.assets.size())) + ".";
    }

    void refresh() override {
        found_ = false;
        try {
            package_ = praesentatio::get(app.session().root, slug_);
            found_ = true;
        } catch (const std::exception&) {
            return;
        }
        compiled_ = praesentatio::compile(app.workspace(), app.session().id(), package_);
        nodes_ = praesentatio::readable(app.workspace(), app.session().id(), compiled_);
        style_ = praesentatio::citation_style(app.workspace(), app.session().id());
        words_ = count_words(compiled_.title);
        for (const praesentatio::Node& n : nodes_) {
            words_ += count_words(n.text);
            for (const std::string& l : n.lines) words_ += count_words(l);
        }
        width_ = 0;
    }

    void draw(Area a) override {
        if (!found_) {
            a.put(0, 0, "Pacote não encontrado. Consulte a lista em =170.", {Ink::Muted});
            return;
        }
        const bool two = a.w() >= 96;
        const int half = two ? a.w() / 2 - 2 : a.w();
        ui::field(a, 0, 0, kLabel, half, "Pacote", package_.title, Ink::Strong);
        if (two)
            ui::field(a, a.w() - half, 0, kLabel, half, "Formato",
                      choice_label(praesentatio::layouts(), package_.layout));
        ui::field(a, 0, 1, kLabel, half, "Auditoria", audit_text(compiled_),
                  compiled_.critical() ? Ink::Alert : Ink::Text);
        if (two)
            ui::field(a, a.w() - half, 1, kLabel, half, "Estado",
                      std::string(praesentatio::stage_label(package_.stage)), stage_ink(package_.stage));
        ui::field(a, 0, 2, kLabel, a.w(), "Citações", style_);
        const int width = std::min(a.w(), ui::kReadingWidth);
        if (width != width_) {
            width_ = width;
            pager_.lines = reading_lines(compiled_.title, nodes_, width);
        }
        ui::section(a, 0, 4, a.w(), "TEXTO FINAL",
                    words_ ? number(words_) + (words_ == 1 ? " palavra" : " palavras") : "", true);
        pager_.draw(a.sub(0, 5, width, a.h() - 5));
    }

    bool key(const Key& k) override {
        if (!found_) return false;
        if (k.is(Key::F4) || k.is(U'e')) {
            app.edit(package_.path);
            return true;
        }
        if (k.is(U'c')) {
            promote(app, package_);
            return true;
        }
        return pager_.handle(k);
    }

private:
    std::string slug_;
    bool found_ = false;
    Package package_;
    Compiled compiled_;
    std::vector<praesentatio::Node> nodes_;
    std::string style_;
    long words_ = 0;
    int width_ = 0;
    ui::Pager pager_;
};

}  // namespace

Made praesentatio_packages(App& app) { return std::make_unique<Packages>(app); }
Made praesentatio_form(App& app) { return std::make_unique<PackageForm>(app); }
Made praesentatio_package(App& app, std::string slug) { return std::make_unique<Composition>(app, std::move(slug)); }
Made praesentatio_preview(App& app, std::string slug) { return std::make_unique<Preview>(app, std::move(slug)); }

}  // namespace studium::panels
