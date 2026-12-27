// Investigatio: persistência e resultados em refresh(); apresentação na grade compartilhada.
#include "panels/panels.hpp"
#include "panels/common.hpp"
#include "core/investigatio.hpp"
#include "base/text.hpp"
#include "base/files.hpp"
#include "ui/form.hpp"
#include <algorithm>
#include <cmath>
namespace studium::panels {
namespace {
using namespace investigatio;
// "2027-03-22T13:42:07-03:00" as the screens say it: 22/03/2027 13:42.
std::string format_moment(std::string_view iso) {
    const std::optional<Date> d = iso.size() >= 10 ? Date::parse(iso.substr(0, 10), Moment::now().date) : std::nullopt;
    if (!d) return std::string(iso);
    return d->br() + (iso.size() >= 16 ? " " + std::string(iso.substr(11, 5)) : std::string());
}
Ink state(std::string_view s) {
    return s == "executado" || s == "corroborada"     ? Ink::Good
           : s == "falhou" || s == "refutada crítica" ? Ink::Alert
           : s == "em execução" || s == "refutada"    ? Ink::Warn
                                                      : Ink::Label;
}
class Catalogue : public Panel {
    ui::Table ht, et;
    std::vector<Hypothesis> hs;
    std::vector<Experiment> es;
    bool exp = true;
    std::string summary, results, executed;

public:
    Catalogue(App& a) : Panel(a) {
        ht.columns = {{"Código", 8}, {"Enunciado", 0}, {"Objetivo", 10, false, 1}, {"Situação", 15}};
        ht.explain("Código", "identificador da hipótese, como H01");
        ht.explain("Enunciado", "o que a hipótese afirma");
        ht.explain("Objetivo", "objetivo da pesquisa a que a hipótese responde");
        ht.explain("Situação", "em aberto, corroborada, não corroborada, refutada ou refutada crítica");
        ht.operations = {{'e', "editar"}};
        et.columns = {
            {"Código", 8}, {"Título", 0}, {"Hipótese", 9, false, 2}, {"Prazo", 12, false, 1}, {"Situação", 15}};
        et.explain("Código", "identificador do registro científico, como EXP01");
        et.explain("Título", "título do experimento ou registro");
        et.explain("Hipótese", "hipótese que o registro testa");
        et.explain("Prazo", "data combinada para concluir o registro");
        et.explain("Situação", "planejado, executado ou cancelado; a execução ativa aparece no registro");
        // No "v" here: v and F6 are the versions of the project on every screen (docs/DESIGN.md, 8.1).
        et.operations = {
            {'s', "abrir"}, {'e', "editar"}, {'x', "executar"}, {'d', "retirar", true}, {'r', "restaurar", true}};
        ht.empty = "Nenhum objetivo ou hipótese. Tecle n para criar.";
        et.empty = "Nenhum experimento. Tecle n para criar.";
        refresh();
    }
    int code() const override { return 130; }
    std::vector<std::pair<std::string, std::string>> fields() const override {
        auto out = ht.explained();
        for (auto& pair : et.explained())
            if (std::none_of(out.begin(), out.end(), [&](const auto& o) { return o.first == pair.first; }))
                out.push_back(std::move(pair));
        return out;
    }
    std::string title() const override { return "Investigatio"; }
    std::string status() const override {
        return (exp ? "EXPERIMENTOS " : "HIPÓTESES ") + (exp ? et.position() : ht.position());
    }
    std::string help() const override {
        const ui::Table& t = exp ? et : ht;
        if (const std::string pending = t.pending_text(); !pending.empty()) return pending;
        return t.column_help();
    }
    // "x:EXP01" or "h:H01": the zone and the row.
    std::string place() const override {
        const std::string k = exp ? et.selected_key() : ht.selected_key();
        return k.empty() ? "" : std::string(exp ? "x:" : "h:") + k;
    }
    bool restore(std::string_view key) override {
        if (key.size() < 3 || key[1] != ':') return false;
        exp = key[0] == 'x';
        return (exp ? et : ht).select(key.substr(2));
    }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},    {"F3", "q", "Voltar"}, {"F2", "n", "Novo"}, {"x", "", "Executar"},
                {"Enter", "s", "Abrir"}, {"F4", "e", "Editar"}, {"D", "", "Diário"}, {"Tab", "", "Zona"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {
            {"", "CRIAR E EXECUTAR"},
            {"F2 n", "criar objetivo, hipótese ou experimento"},
            {"x", "executar o experimento isolado (sem rede, sem a pasta pessoal), em segundo plano; =010 acompanha"},
            {"F4 e", "editar script, notebook ou hipóteses"},
            {"", "CONSULTAR"},
            {"Tab", "alternar objetivos e experimentos"},
            {"Enter s", "abrir ficha experimental"},
            {"D", "abrir diário científico"},
            {"P", "abrir arquivos da área"},
            {"", "ORGANIZAR"},
            {"d Enter", "retirar sem excluir; r restaura"},
            {"F6 v", "versões do projeto; só de um experimento: investigatio experimento versao <id>"},
            {"investigatio hipotese estado", "classificar hipótese mediante análise humana"}};
    }
    void refresh() override {
        auto p = app.session().id();
        hs = hypotheses(app.workspace(), p);
        es = experiments(app.workspace(), p);
        ht.rows.clear();
        et.rows.clear();
        long o = 0, c = 0, r = 0, b = 0, done = 0;
        for (auto& h : hs) {
            if (h.objective_record)
                ++o;
            else if (h.status == "corroborada")
                ++c;
            else if (h.status.starts_with("refutada"))
                ++r;
            else
                ++b;
            ht.rows.push_back(
                {{{h.id, Ink::Link}, {h.title, Ink::Text}, {h.objective, Ink::Link}, {h.status, state(h.status)}}});
            ht.rows.back().key = h.id;
        }
        for (auto& e : es) {
            if (e.status == "executado" && !e.retired) ++done;
            auto attr = e.retired ? kStrike : kPlain;
            auto s = e.retired ? "retirado" : e.status;
            auto date = Date::parse(e.deadline, app.today());
            et.rows.push_back(
                {{{e.id, Ink::Link, attr},
                  {e.title, Ink::Text, attr},
                  {e.hypothesis, Ink::Link, attr},
                  {e.deadline,
                   date && *date < app.today() && !e.retired && e.status != "executado" ? Ink::Alert : Ink::Muted},
                  {s, state(s), attr}}});
            et.rows.back().key = e.id;
        }
        summary = text::tally({{o, "objetivo", "objetivos"}, {c + b + r, "hipótese", "hipóteses"}});
        results = text::tally(
            {{b, "em aberto", "em aberto"}, {c, "corroborada", "corroboradas"}, {r, "refutada", "refutadas"}});
        executed = es.empty()
                       ? ""
                       : std::to_string(done) + " de " + text::count(long(es.size()), "experimento", "experimentos");
        ht.clamp();
        et.clamp();
    }
    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "Hipóteses", results.empty() ? std::string(glyphs().dash) : results);
        ui::field(a, 0, 1, 16, a.w(), "Execução", executed.empty() ? std::string(glyphs().dash) : executed);
        const int h = std::max(3, (a.h() - 7) / 2);
        ui::section(a, 0, 3, a.w(), "HIPÓTESES E OBJETIVOS", summary, !exp);
        ht.draw(a.sub(0, 4, a.w(), h), !exp, [this](int i) {
            ht.cursor = i;
            exp = false;
        });
        ui::section(a, 0, 5 + h, a.w(), "EXPERIMENTOS", {}, exp);
        et.draw(a.sub(0, 6 + h, a.w(), std::max(1, a.h() - 6 - h)), exp, [this](int i) {
            et.cursor = i;
            exp = true;
        });
    }
    bool key(const Key& k) override {
        if (k.is(Key::Tab)) {
            exp = !exp;
            return true;
        }
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(investigatio_new(app));
            return true;
        }
        if (k.is(U'D')) {
            app.open(investigatio_diary(app));
            return true;
        }
        if (k.is(U'P')) {
            app.open(module(app, 2, "Investigatio"));
            return true;
        }
        auto& t = exp ? et : ht;
        auto out = t.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (!exp) {
            if ((out.activated || !out.run.empty()) && !hs.empty()) app.edit("Investigatio/hipoteses.org", 1);
            return out.handled;
        }
        if (out.activated && !es.empty()) {
            app.open(investigatio_detail(app, es[t.cursor].id));
            return true;
        }
        std::vector<std::pair<std::string, char>> ops;
        for (auto [i, c] : out.run)
            if (i >= 0 && i < int(es.size())) ops.emplace_back(es[i].id, c);
        for (auto& [id, c] : ops) {
            if (c == 's')
                app.open(investigatio_detail(app, id));
            else if (c == 'e')
                run_command(app, "investigatio experimento edita", {id});
            else if (c == 'x')
                run_command(app, "investigatio experimento roda", {id});
            else if (c == 'd' || c == 'r')
                run_command(app, c == 'd' ? "investigatio experimento retira" : "investigatio experimento restaura",
                            {id}, {{"confirmar", "sim"}});
        }
        return out.handled;
    }
};
class New : public Panel {
    ui::Form form;

public:
    New(App& a) : Panel(a) {
        form.label_width = kFormLabel;
        auto field = [&](std::string key, std::string label, std::string help) {
            ui::FormField f;
            f.key = key;
            f.label = label;
            f.help = help;
            form.fields.push_back(f);
        };
        field("title", "Título ou enunciado", "Identifique o registro.");
        field("type", "Natureza", "Setas alternam o tipo do registro.");
        form.fields.back().kind = ui::FormField::Choice;
        form.fields.back().options = {
            {"experimento", "Experimento"}, {"hipotese", "Hipótese"}, {"objetivo", "Objetivo"}};
        field("target", "Vínculo", "H01 para experimento; O01 para hipótese.");
        field("baseline", "Comparação", "Método de comparação ou @chave bibliográfica.");
        field("seed", "Semente", "Semente inteira dos números aleatórios.");
        field("deadline", "Prazo", "AAAA-MM-DD; opcional.");
        field("python", "Python", "Executável do ambiente.");
        field("notebook", "Entrada", "Escolha script ou notebook.");
        form.fields.back().kind = ui::FormField::Choice;
        form.fields.back().options = {{"script", "Script Python"}, {"notebook", "Notebook Jupyter"}};
        field("protocol", "Protocolo", "Descrição inicial do procedimento.");
        form.set("seed", "42");
        form.set("python", "python3");
    }
    int code() const override { return 131; }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form.explained(); }
    std::string title() const override { return "Novo registro científico"; }
    bool typing() const override { return true; }
    std::string status() const override { return "NOVO REGISTRO"; }
    std::string help() const override { return form.error().empty() ? form.help() : form.error(); }
    std::vector<KeyHint> hints() const override { return form_hints("Criar"); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "próximo campo"},
                {"Setas", "alternar escolha"},
                {"Ctrl+S", "criar registro"},
                {"Vínculo", "identificador de hipótese ou objetivo existente"},
                {"F3", "cancelar"}};
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "NOVO REGISTRO", {}, true);
        form.draw(a.sub(0, 1, a.w(), a.h() - 1));
    }
    bool key(const Key& k) override {
        auto e = form.handle(k);
        if (e == ui::Form::Event::Cancel) {
            app.back();
            return true;
        }
        if (e == ui::Form::Event::Submit) {
            auto t = form.value("type"), title = form.value("title");
            if (text::trim(title).empty()) {
                form.fail("title", "Informe um título ou enunciado.");
                return true;
            }
            std::map<std::string, std::string, std::less<>> opts;
            if (t == "experimento") {
                opts = {{"hipotese", form.value("target")}, {"baseline", form.value("baseline")},
                        {"seed", form.value("seed")},       {"prazo", form.value("deadline")},
                        {"python", form.value("python")},   {"protocolo", form.value("protocol")}};
                if (form.value("notebook") == "notebook") opts["jupyter"] = "sim";
            } else if (t == "hipotese")
                opts["objetivo"] = form.value("target");
            if (run_command(app, "investigatio " + t + (t == "hipotese" ? " nova" : " novo"), {title}, opts) &&
                t != "experimento")
                app.back();
            return true;
        }
        return e == ui::Form::Event::Handled;
    }
};
class Detail : public Panel {
    std::string id, msg;
    Experiment ex;
    Currency current;
    std::vector<Metric> found;
    std::vector<Artifact> art;
    ui::Table stats, files_table;
    bool artifacts_zone = false;

public:
    Detail(App& a, std::string i) : Panel(a), id(std::move(i)) {
        stats.columns = {{"Métrica", 0, false, 0, 8}, {"n", 5, true, 2},         {"Média", 9, true},
                         {"Desvio", 9, true},         {"Mediana", 8, true, 1},   {"IQR", 7, true, 2},
                         {"p", 7, true, 1},           {"Distrib.", 10, false, 0}};
        files_table.columns = {{"Arquivo", 0}, {"Tipo", 12}, {"Tamanho", 12, true}};
        files_table.operations = {{'o', "abrir"}};
        stats.empty = "Sem resultados estatísticos. x executa o experimento, isolado.";
        files_table.empty = "Sem artefatos publicados. O que uma execução publicar aparece aqui.";
        refresh();
    }
    int code() const override { return 132; }
    std::vector<std::pair<std::string, std::string>> fields() const override {
        return {{"Hipótese", "hipótese que o registro testa"},
                {"Comparação", "registro com que este se compara; — quando não há"},
                {"Ambiente", "programas e semente registrados para reproduzir a execução"},
                {"Situação", "planejado, executado ou cancelado, com a data da última execução"},
                {"Resultados", "de que execução vêm as estatísticas mostradas"}};
    }
    std::string title() const override { return "Ficha experimental"; }
    std::string status() const override {
        return artifacts_zone ? "ARTEFATOS " + files_table.position() : "RESULTADOS " + stats.position();
    }
    std::string help() const override {
        if (!msg.empty()) return msg;
        // What the row does not fit: the observations left out and the test that gave the p-value.
        if (!artifacts_zone && stats.cursor >= 0 && size_t(stats.cursor) < found.size()) {
            const Metric& m = found[size_t(stats.cursor)];
            if (m.unit.empty() && m.method.empty()) return {};
            std::string about = m.name + (m.unit.empty() ? "" : ", em " + m.unit);
            if (!m.method.empty()) about += "; p-valor de " + m.method;
            return about + ".";
        }
        return {};
    }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},        {"F3", "q", "Voltar"}, {"x", "", "Executar"}, {"F4", "e", "Protocolo"},
                {"o", "", "Abrir artefato"}, {"D", "", "Diário"},   {"Tab", "", "Zona"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Tab", "alternar resultados e artefatos"},
                {"o Enter", "abrir artefato selecionado"},
                {"x", "executar o script ou o notebook isolado, em segundo plano; =010 acompanha e cancela"},
                {"e F4", "editar protocolo Org"},
                {"E", "editar código"},
                {"D", "abrir diário científico"},
                {"l", "ler protocolo e referências"},
                {"F3", "voltar"}};
    }
    void refresh() override {
        auto p = app.session().id();
        stats.rows.clear();
        files_table.rows.clear();
        msg.clear();
        if (id.empty()) {
            auto all = experiments(app.workspace(), p);
            if (all.empty()) {
                msg = "Crie um experimento com n no painel geral.";
                return;
            }
            id = all.front().id;
        }
        ex = get(app.workspace(), p, id);
        found.clear();
        try {
            current = currency(app.workspace(), p, ex);
        } catch (const Error& e) {
            current = {};
            msg = e.what();
        }
        try {
            found = metrics(app.workspace(), p, ex);
            for (auto& m : found) {
                std::string d;
                if (!m.distribution.empty()) {
                    auto [lo, hi] = std::minmax_element(m.distribution.begin(), m.distribution.end());
                    for (size_t i = 0; i < std::min<size_t>(12, m.distribution.size()); ++i) {
                        auto v =
                            m.distribution[i * m.distribution.size() / std::min<size_t>(12, m.distribution.size())];
                        d += glyphs().volume[*hi == *lo ? 3 : std::clamp(int(7 * (v - *lo) / (*hi - *lo)), 0, 7)];
                    }
                }
                stats.rows.push_back({{{m.name, Ink::Text},
                                       {m.n, Ink::Label},
                                       {m.mean, Ink::Record},
                                       {m.deviation, Ink::Text},
                                       {m.median, Ink::Text},
                                       {m.iqr, Ink::Text},
                                       {m.pvalue, Ink::Text},
                                       {d, Ink::Record}},
                                      m.name});
            }
        } catch (const std::exception& e) {
            msg = e.what();
        }
        art = artifacts(app.workspace(), p, ex);
        for (auto& f : art)
            files_table.rows.push_back(
                {{{files::name(f.path), Ink::Link}, {f.kind, Ink::Muted}, {size_text(f.size), Ink::Muted}}});
        stats.clamp();
        files_table.clamp();
    }
    void draw(Area a) override {
        std::string environment = ex.environment;
        if (!ex.seed.empty()) environment += (environment.empty() ? "semente " : ", semente ") + ex.seed;
        ui::field(a, 0, 0, 16, a.w(), id.empty() ? "Experimento" : id, ex.title);
        ui::field(a, 0, 1, 16, a.w(), "Hipótese", ex.hypothesis, Ink::Link);
        ui::field(a, 0, 2, 16, a.w(), "Comparação", ex.baseline, Ink::Cite);
        ui::field(a, 0, 3, 16, a.w(), "Ambiente", environment);
        std::string last = ex.status;
        if (!ex.last_run.empty() && ex.status != "planejado") last += ", em " + format_moment(ex.last_run);
        ui::field(a, 0, 4, 16, a.w(), "Situação", last, state(ex.status));
        // The results the experiment shows are those of one run, said apart from how the last run ended.
        std::string results = !current.active.empty() ? "de " + current.active
                              : found.empty()         ? std::string(glyphs().dash)
                              : ex.last_run.empty()   ? std::string("fora de uma execução")
                                                    : std::string("de uma execução sem manifesto (anterior à 0.17.0)");
        if (current.stale()) results += ", desatualizados: " + text::join(current.changed, "; ");
        ui::field(a, 0, 5, 16, a.w(), "Resultados", results, current.stale() ? Ink::Warn : Ink::Text);
        const int h = std::max(2, (a.h() - 10) / 2);
        ui::section(a, 0, 7, a.w(), "RESULTADOS", {}, !artifacts_zone);
        stats.draw(a.sub(0, 8, a.w(), h), !artifacts_zone, [this](int i) {
            stats.cursor = i;
            artifacts_zone = false;
        });
        ui::section(a, 0, 9 + h, a.w(), "ARTEFATOS", art.empty() ? "" : text::count(art.size(), "arquivo", "arquivos"),
                    artifacts_zone);
        files_table.draw(a.sub(0, 10 + h, a.w(), std::max(1, a.h() - 10 - h)), artifacts_zone, [this](int i) {
            files_table.cursor = i;
            artifacts_zone = true;
        });
    }
    bool key(const Key& k) override {
        if (k.is(Key::Tab)) {
            artifacts_zone = !artifacts_zone;
            return true;
        }
        if (k.is(U'D')) {
            app.open(investigatio_diary(app));
            return true;
        }
        if (id.empty()) return false;
        if (k.is(U'x')) {
            run_command(app, "investigatio experimento roda", {id});
            return true;
        }
        if (k.is(U'e') || k.is(Key::F4)) {
            app.edit(ex.path, 1);
            return true;
        }
        if (k.is(U'E')) {
            run_command(app, "investigatio experimento edita", {id});
            return true;
        }
        if (k.is(U'l')) {
            app.open(reader(app, ex.path));
            return true;
        }
        auto r = (artifacts_zone ? files_table : stats).handle(k);
        if (artifacts_zone && (r.activated || !r.run.empty()) && !art.empty())
            run_command(app, "investigatio artefato abre", {id, art[files_table.cursor].path});
        return r.handled;
    }
};
class Journal : public Panel {
    ui::Pager pager;
    long n = 0;
    bool exists = false;

public:
    Journal(App& a) : Panel(a) { refresh(); }
    int code() const override { return 135; }
    std::string title() const override { return "Diário científico"; }
    std::string status() const override { return "DIÁRIO CIENTÍFICO"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"n", "", "Registrar"}, {"F4", "e", "Editar"}, {"F3", "q", "Voltar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"n", "registrar observação; --tipo anomalia, imprevisto, falha, negativo ou limitacao"},
                {"e F4", "editar diário existente"},
                {"F7 F8", "rolar leitura"},
                {"F3", "voltar"}};
    }
    void refresh() override {
        auto p = app.session().id();
        auto ds = diary(app.workspace(), p);
        n = ds.size();
        exists = files::is_file(files::safe(app.session().root, "Investigatio/diario.org"));
        pager.lines.clear();
        if (ds.empty()) pager.lines.push_back({{"Nenhuma observação. Tecle n para registrar.", {Ink::Muted}}});
        for (auto& d : ds) {
            pager.lines.push_back({{d.date, {Ink::Strong}},
                                   {d.experiment.empty() ? "" : " · " + d.experiment, {Ink::Link}},
                                   {" · " + diary_label(d.kind),
                                    {d.kind == "observação"           ? Ink::Label
                                     : d.kind == "resultado-negativo" ? Ink::Text
                                                                      : Ink::Warn}}});
            for (auto& l : text::lines(d.text)) {
                auto ls =
                    ui::wrap_spans({{l, {Ink::Text}}}, std::min(ui::kReadingWidth, std::max(16, app.width() - 4)));
                pager.lines.insert(pager.lines.end(), ls.begin(), ls.end());
            }
            pager.lines.push_back({});
        }
    }
    void draw(Area a) override {
        ui::section(a, 0, 0, a.w(), "OBSERVAÇÕES", n ? text::count(n, "registro", "registros") : "", true);
        pager.draw(a.sub(0, 1, std::min(ui::kReadingWidth, a.w()), a.h() - 1));
    }
    bool key(const Key& k) override {
        if (k.is(U'n')) {
            app.ask("investigatio diario registra ");
            return true;
        }
        if (k.is(U'e') || k.is(Key::F4)) {
            if (exists)
                app.edit("Investigatio/diario.org", 1);
            else
                app.ask("investigatio diario registra ");
            return true;
        }
        return pager.handle(k);
    }
};
}  // namespace
Made investigatio_catalogue(App& a) { return std::make_unique<Catalogue>(a); }
Made investigatio_new(App& a) { return std::make_unique<New>(a); }
Made investigatio_detail(App& a, std::string id) { return std::make_unique<Detail>(a, std::move(id)); }
Made investigatio_diary(App& a) { return std::make_unique<Journal>(a); }
}  // namespace studium::panels
