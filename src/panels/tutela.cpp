// STU010, what is running or stopped in the middle: the runs of the experiments and the operations interrupted
// (UX-009). STU027, what this Studium can do here and whether the data are whole: the diagnosis and, when asked,
// the audit of the workspace (TUT-011, TUT-012).

#include <algorithm>

#include "app/diagnostico.hpp"
#include "app/operacoes.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/integridade.hpp"
#include "core/backup.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

// ---------------------------------------------------------------- STU010

class Operations : public Panel {
public:
    explicit Operations(App& a) : Panel(a) {
        table_.columns = {{"Projeto", 14, false, 2}, {"Operação", 0, false, 0, 22}, {"Situação", 13},
                          {"Início", 11, false, 1},  {"Perfil", 8, false, 4},       {"Identificador", 24, false, 3}};
        table_.operations = {{'x', "cancelar", true}, {'r', "resolver", true}, {'s', "abrir"}};
        refresh();
    }

    int code() const override { return 10; }
    std::string title() const override { return "Operações"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"x", "", "Cancelar"}, {"r", "", "Resolver"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {
            {"Operações", "o que roda, o que parou no meio e os últimos backups, lidos do disco: o mesmo depois "
                          "de fechar e abrir o Studium"},
            {"em execução", "um experimento rodando em segundo plano; a tela não inventa porcentagem"},
            {"Andamento", "o passo do comando em curso e, quando ele conta, quantos de quantos; nunca uma estimativa"},
            {"publicando", "o programa terminou e os resultados entram no projeto; essa etapa não se corta"},
            {"órfã", "uma execução cujo processo já não existe: parou sem dizer como"},
            {"interrompida", "uma operação de vários arquivos que parou no meio; nada nela se perdeu"},
            {"x", "cancela a execução, ou registra a órfã como interrompida; Enter confirma"},
            {"r", "conclui ou desfaz a operação interrompida (recuperacao resolve); Enter confirma"},
            {"s", "abre o registro da execução, ou diz o que a recuperação faria"},
            {"Situação", "quantas estão em andamento e quantas esperam uma decisão sua (órfãs, interrompidas)"},
            {"Comandos", "tarefas lista, tarefas cancela, recuperacao lista, backup lista"}};
    }
    std::string place() const override { return table_.selected_key(); }
    bool restore(std::string_view key) override { return table_.select(key); }
    std::string status() const override { return "OPERAÇÕES " + table_.position(); }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (all_.empty()) return "";
        const operacoes::Operation& o = all_[static_cast<size_t>(table_.cursor)];
        // The command of the interface says where it is, as it goes (UI-CMD-011).
        if (o.kind == operacoes::Operation::Kind::command)
            if (const auto report = app.progress()) return text::clip(report->text() + ". " + o.detail, 76);
        return o.detail;
    }

    void refresh() override {
        all_.clear();
        if (const auto& busy = app.busy()) {
            operacoes::Operation o;
            o.kind = operacoes::Operation::Kind::command;
            o.id = "interface";
            o.project = busy->project;
            o.what = busy->command;
            o.state = "em andamento";
            o.started = busy->since;
            o.cancellable = busy->cancellable;
            o.detail = busy->cancellable ? "x cancela; nada muda. O resultado vem para a linha de mensagens."
                                         : "Termina sozinha; o resultado vem para a linha de mensagens.";
            all_.push_back(std::move(o));
        }
        app.attempt([&] {
            const std::vector<operacoes::Operation> stored = operacoes::all(app.workspace());
            all_.insert(all_.end(), stored.begin(), stored.end());
        });
        const Date today = app.today();
        table_.rows.clear();
        for (const operacoes::Operation& o : all_) {
            table_.rows.push_back(
                {{{o.project.empty() ? std::string(glyphs().dash) : o.project, Ink::Text},
                  {o.what, Ink::Text},
                  {o.state, ink_of(o)},
                  {o.started.empty() ? std::string(glyphs().dash) : moment(o.started, today), Ink::Label},
                  {o.profile.empty() ? std::string(glyphs().dash) : o.profile, Ink::Label},
                  {o.id, Ink::Muted}}});
            table_.rows.back().key = o.id;
        }
        last_backup_ = "nenhum";
        app.attempt([&] {
            const std::vector<backup::Recorded> made = backup::history(app.workspace());
            if (!made.empty()) last_backup_ = moment(made.front().created, today);
        });
        table_.empty = "Nada em andamento, interrompido ou recente. Os experimentos rodam em =132, e os backups "
                       "com studium backup cria.";
        table_.clamp();
    }

    void draw(Area a) override {
        std::size_t pending = 0, running = 0;
        for (const operacoes::Operation& o : all_) {
            pending += o.pending;
            running += o.running || o.kind == operacoes::Operation::Kind::command;
        }
        std::vector<std::string> said;
        if (running) said.push_back(std::to_string(running) + " em andamento");
        if (pending) said.push_back(text::count(static_cast<long>(pending), "pede decisão", "pedem decisão"));
        const int half = a.w() / 2 - 2;
        // The colour is on the rows, never on the count (docs/DESIGN.md 3.2).
        ui::field(a, 0, 0, 16, half, "Situação", said.empty() ? "nada em andamento" : text::join(said, "; "));
        ui::field(a, a.w() - half, 0, 14, half, "Último backup", last_backup_, Ink::Label);
        // What the command in course reported last: its step and, with a total, a gauge beside the count.
        if (const auto report = app.busy() ? app.progress() : std::nullopt) {
            const int gauge = report->percent() >= 0 ? std::min(20, a.w() / 5) : 0;
            ui::field(a, 0, 1, 16, a.w(), "Andamento", gauge ? " " : report->text());
            if (gauge) {
                ui::gauge(a, 18, 1, gauge, report->percent() / 100.0);
                a.put(18 + gauge + 2, 1, text::clip(report->text(), a.w() - gauge - 20), {Ink::Text});
            }
        }
        ui::section(a, 0, 2, a.w(), "OPERAÇÕES",
                    all_.empty() ? "" : text::count(static_cast<long>(all_.size()), "item", "itens"), true);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        const auto r = table_.handle(k);
        if (r.activated && !all_.empty()) show(all_[static_cast<size_t>(table_.cursor)]);
        for (const auto& [row, op] : r.run) {
            if (row < 0 || row >= static_cast<int>(all_.size())) continue;
            const operacoes::Operation& o = all_[static_cast<size_t>(row)];
            if (op == 's')
                show(o);
            else if (op == 'x' && !o.cancellable)
                app.say(Tone::Warn,
                        o.kind == operacoes::Operation::Kind::interrupted
                            ? "Uma operação interrompida não se cancela: r a conclui ou desfaz."
                        : o.kind == operacoes::Operation::Kind::command
                            ? "Este comando termina sozinho; cancelá-lo no meio deixaria a obra pela metade."
                            : "Só uma execução em andamento ou órfã se cancela.");
            else if (op == 'x' && o.kind == operacoes::Operation::Kind::command)
                app.say(app.cancel_busy() ? Tone::Done : Tone::Warn,
                        app.busy() ? "Cancelamento pedido: " + o.what + " para no próximo passo, sem mudar nada."
                                   : "O comando já terminou.");
            else if (op == 'x')
                run_command(app, "tarefas cancela", {o.id}, {{"confirmar", ""}});
            else if (op == 'r' && !o.resolvable)
                app.say(Tone::Warn, o.kind == operacoes::Operation::Kind::interrupted
                                        ? o.detail
                                        : "Só uma operação interrompida se resolve.");
            else if (op == 'r')
                run_command(app, "recuperacao resolve", {o.id}, {{"confirmar", ""}});
        }
        return r.handled;
    }

private:
    // In course is neutral (yellow is only here and now, docs/DESIGN.md 3.2); what waits for a decision is
    // unfinished work; what ended badly is red; what was the person's own decision, or is over, is muted.
    static Ink ink_of(const operacoes::Operation& o) {
        if (o.state == "executado" || o.state == "gravado") return Ink::Good;
        if (o.state == "ilegível" || o.state == "falhou") return Ink::Alert;
        if (o.state == "órfã" || o.state == "interrompida" || o.state == "fora do lugar") return Ink::Warn;
        if (o.state == "cancelado" || o.state == "interrompido") return Ink::Muted;
        return Ink::Text;  // em execução, publicando, em andamento
    }
    // "hoje 13:42", "ontem 22:03", "18/12 09:12": the same as everywhere else.
    static std::string moment(const std::string& iso, Date today) {
        const std::optional<Date> day = iso.size() >= 10 ? Date::parse(iso.substr(0, 10), today) : std::nullopt;
        if (!day) return iso.substr(0, 16);
        const auto digits = [&](size_t at) {
            return iso.size() >= at + 2 && iso[at] >= '0' && iso[at] <= '9' && iso[at + 1] >= '0' && iso[at + 1] <= '9'
                       ? (iso[at] - '0') * 10 + (iso[at + 1] - '0')
                       : 0;
        };
        return when(Moment{*day, digits(11) * 60 + digits(14)}, today);
    }
    void show(const operacoes::Operation& o) {
        if (o.kind == operacoes::Operation::Kind::interrupted) {
            app.execute("recuperacao verifica " + o.id);
            return;
        }
        if (o.kind == operacoes::Operation::Kind::backup || o.kind == operacoes::Operation::Kind::command) {
            app.say(Tone::Info, o.detail);
            return;
        }
        if (o.report.empty()) {
            app.say(Tone::Info, "O registro da execução aparece quando ela termina.");
            return;
        }
        app.go(o.project + "/" + o.report);
    }

    std::vector<operacoes::Operation> all_;
    std::string last_backup_;
    ui::Table table_;
};

// ---------------------------------------------------------------- STU027

class Diagnosis : public Panel {
public:
    explicit Diagnosis(App& a) : Panel(a) {
        items_.columns = {{"Grupo", 12, false, 3}, {"Item", 24}, {"Situação", 13}, {"Encontrado", 0, false, 1, 20}};
        items_.empty = "O diagnóstico não trouxe itens. r o faz de novo.";
        findings_.columns = {
            {"Gravidade", 11}, {"Projeto", 14, false, 2}, {"O que é", 0, false, 0, 24}, {"Código", 26, false, 3}};
        findings_.operations = {{'r', "reparar", true}};
        findings_.empty = "Tecle i para conferir o espaço de trabalho. Nada é alterado.";
        refresh();
    }

    int code() const override { return 27; }
    std::string title() const override { return "Diagnóstico"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"i", "", "Integridade"}, {"Tab", "", "Zona"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Diagnóstico", "o programa, o espaço, o terminal e as ferramentas que o Studium chama, e o que "
                                "depende de cada uma; nada é instalado nem enviado"},
                {"Integridade", "a conferência do espaço inteiro: fontes, registros, versões, publicações"},
                {"i", "confere a integridade agora; pode levar alguns segundos num espaço grande"},
                {"r", "faz o reparo que não pede decisão (referencias.bib refeito, temporários); Enter confirma"},
                {"Tab", "alterna entre o diagnóstico e a integridade"},
                {"Exportar", "studium diagnostico --exportar <arquivo> grava o relatório sem caminhos pessoais"}};
    }
    std::string status() const override {
        return zone_ == 0 ? "DIAGNÓSTICO " + items_.position() : "INTEGRIDADE " + findings_.position();
    }
    std::string help() const override {
        if (const std::string pending = findings_.pending_text(); !pending.empty()) return pending;
        if (zone_ == 0) {
            if (all_.empty()) return "";
            const diagnostico::Item& i = all_[static_cast<size_t>(items_.cursor)];
            if (!i.action.empty()) return "Para resolver: " + i.action;
            return i.affects.empty() ? "" : "Serve para: " + i.affects + ".";
        }
        if (found_.empty()) return checked_ ? "Nada a apontar." : "";
        const integridade::Finding& f = found_[static_cast<size_t>(findings_.cursor)];
        return f.path + (f.path.empty() ? "" : ": ") + f.impact + ". " + f.action;
    }

    void refresh() override {
        all_.clear();
        app.attempt([&] { all_ = diagnostico::run(app.workspace()); });
        items_.rows.clear();
        for (const diagnostico::Item& i : all_) {
            const Ink ink = i.level == diagnostico::Level::ok        ? Ink::Good
                            : i.level == diagnostico::Level::warn    ? Ink::Warn
                            : i.level == diagnostico::Level::missing ? Ink::Muted
                                                                     : Ink::Alert;
            items_.rows.push_back({{{i.group, Ink::Muted},
                                    {i.name, Ink::Text},
                                    {std::string(diagnostico::label(i.level)), ink},
                                    {i.state, Ink::Label}}});
        }
        items_.clamp();
        if (checked_) audit();
    }

    void draw(Area a) override {
        std::size_t bad = 0, warned = 0, missing = 0;
        for (const diagnostico::Item& i : all_) {
            bad += i.level == diagnostico::Level::error;
            warned += i.level == diagnostico::Level::warn;
            missing += i.level == diagnostico::Level::missing;
        }
        std::string said = bad ? text::count(static_cast<long>(bad), "erro impede", "erros impedem") + " o trabalho"
                               : "nada impede o trabalho";
        if (warned) said += "; " + text::count(static_cast<long>(warned), "aviso", "avisos");
        if (missing)
            said += (warned ? ", " : "; ") + text::count(static_cast<long>(missing), "indisponível", "indisponíveis");
        ui::field(a, 0, 0, 16, a.w(), "Situação", said);  // the colour is on the rows, never on the count
        const int rest = a.h() - 2;
        const int first = checked_ ? std::max(4, rest / 2) : std::max(4, rest - 4);
        ui::section(a, 0, 2, a.w(), "DIAGNÓSTICO", text::count(static_cast<long>(all_.size()), "item", "itens"),
                    zone_ == 0);
        items_.draw(a.sub(0, 3, a.w(), first - 1), zone_ == 0, [this](int row) {
            zone_ = 0;
            items_.cursor = row;
        });
        const int y = 2 + first;
        if (y + 2 >= a.h()) return;
        ui::section(a, 0, y, a.w(), "INTEGRIDADE",
                    checked_ ? (found_.empty() ? "nada a apontar"
                                               : text::count(static_cast<long>(found_.size()), "achado", "achados"))
                             : "",
                    zone_ == 1);
        findings_.draw(a.sub(0, y + 1, a.w(), a.h() - y - 1), zone_ == 1, [this](int row) {
            zone_ = 1;
            findings_.cursor = row;
        });
    }

    bool key(const Key& k) override {
        if (k.is(Key::Tab) || k.code == Key::BackTab) {
            zone_ = 1 - zone_;
            return true;
        }
        if (k.is(U'i')) {
            checked_ = true;
            zone_ = 1;
            if (!audit()) return true;
            const bool needs_attention = std::any_of(found_.begin(), found_.end(), [](const integridade::Finding& f) {
                return f.severity != integridade::Severity::info;
            });
            app.say(needs_attention ? Tone::Warn : Tone::Done,
                    found_.empty() ? "Integridade conferida: nada a apontar."
                                   : "Integridade conferida: " +
                                         text::count(static_cast<long>(found_.size()), "achado", "achados") +
                                         ". Nada foi alterado.");
            return true;
        }
        if (zone_ == 0) return items_.handle(k).handled;
        const auto r = findings_.handle(k);
        // A repair refreshes the table. Keep the exact findings selected before any repair.
        std::vector<integridade::Finding> selected;
        for (const auto& [row, op] : r.run)
            if (op == 'r' && row >= 0 && row < static_cast<int>(found_.size()))
                selected.push_back(found_[static_cast<size_t>(row)]);
        for (const auto& f : selected) {
            if (!f.repairable) {
                app.say(Tone::Warn, "Este pede uma decisão sua: " + f.action);
                continue;
            }
            std::map<std::string, std::string, std::less<>> options = {{"confirmar", ""}, {"codigo", f.code}};
            if (!f.project.empty()) options["projeto"] = f.project;
            if (run_command(app, "integridade repara", {}, options)) audit();
        }
        return r.handled;
    }

private:
    bool audit() {
        found_.clear();
        const bool ok = app.attempt([&] { found_ = integridade::verify(app.workspace()); });
        findings_.rows.clear();
        for (const integridade::Finding& f : found_) {
            const Ink ink = f.severity == integridade::Severity::error  ? Ink::Alert
                            : f.severity == integridade::Severity::warn ? Ink::Warn
                                                                        : Ink::Muted;
            findings_.rows.push_back({{{std::string(integridade::label(f.severity)), ink},
                                       {f.project.empty() ? std::string(glyphs().dash) : f.project, Ink::Text},
                                       {f.what, Ink::Text},
                                       {f.code, Ink::Muted}},
                                      f.code + "\n" + f.project + "\n" + f.path});
        }
        findings_.empty = ok ? "Nada a apontar no espaço de trabalho." : "Não foi possível concluir a conferência.";
        findings_.clamp();
        return ok;
    }

    std::vector<diagnostico::Item> all_;
    std::vector<integridade::Finding> found_;
    bool checked_ = false;
    int zone_ = 0;
    ui::Table items_, findings_;
};

}  // namespace

Made operations(App& app) { return std::make_unique<Operations>(app); }
Made diagnosis(App& app) { return std::make_unique<Diagnosis>(app); }

}  // namespace studium::panels
