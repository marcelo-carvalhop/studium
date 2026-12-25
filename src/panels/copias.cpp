// STU107, the copy of the whole project; STU008, the copies of projects that can be opened here; STU026, the keys
// known here; STU009, the Lixeira, where a deleted project waits.
#include <algorithm>

#include "base/files.hpp"
#include "base/text.hpp"
#include "core/copia.hpp"
#include "core/lixeira.hpp"
#include "core/origem.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

std::string date_of(const std::string& iso) {
    const auto d = Date::parse(iso.substr(0, std::min<size_t>(iso.size(), 10)), Date{0});
    return d ? d->br() : iso;
}

// ---------------------------------------------------------------- STU107

class ProjectCopy : public Panel {
public:
    explicit ProjectCopy(App& a) : Panel(a) {
        written_.columns = {
            {"Data", 10}, {"Arquivo", 0, false, 0, 20}, {"Assinada", 17, false, 2}, {"SHA-256", 16, false, 1}};
        written_.empty = "Nenhuma cópia gravada ainda. Enter grava a primeira.";
        refresh();
    }

    int code() const override { return 107; }
    std::string title() const override { return "Cópia do projeto"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"Ctrl+S", "", "Gravar a cópia"}, {"I", "", "Cópias"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter  Ctrl+S", "grava a cópia em ~/Studium/Copias: um arquivo .studium"},
                {"I", "as cópias de projetos que este espaço pode abrir (STU008)"},
                {"Cópia", "todos os arquivos do projeto, o histórico de versões e a origem, num só arquivo"},
                {"Origem", "autoria original e data de criação: nenhuma instância as troca"},
                {"SHA-256", "a impressão digital do arquivo: envie-a por outro meio, para quem recebe conferir"},
                {"Assinatura", "a sua chave SSH assina a cópia; quem recebe confere quem a gravou e que nada mudou"},
                {"Sem chave", "a cópia vai sem assinatura; a Configuração geral (=020) cria ou escolhe uma"},
                {"Shell", "projeto exporta --destino <pasta>; projeto confere <arquivo>"}};
    }
    std::string status() const override { return "CÓPIA " + written_.position(); }
    std::string help() const override {
        if (!problem_.empty()) return problem_;
        if (contents_.skipped.empty()) return "A cópia leva o projeto inteiro. Enter grava.";
        return "Fica de fora: " + contents_.skipped.front() +
               (contents_.skipped.size() > 1 ? " e mais " + std::to_string(contents_.skipped.size() - 1) : "") + ".";
    }

    void refresh() override {
        const std::string id = app.session().id();
        problem_.clear();
        app.attempt([&] {
            origin_ = origem::read(app.workspace(), id);
            contents_ = copia::survey(app.workspace(), id);
            problem_ = origem::divergence(app.workspace(), id);
            if (!problem_.empty()) problem_ = "A origem foi alterada fora do Studium: " + problem_ + ".";
        });
        // The key that will sign: probing runs ssh-keygen, which belongs here and not in draw().
        signing_.clear();
        signing_ink_ = Ink::Muted;
        signs_ = false;
        app.attempt([&] {
            try {
                std::optional<assinatura::Key> k = assinatura::chosen(app.workspace());
                if (!k) {
                    signing_ = assinatura::setting(app.workspace()) == "nenhuma"
                                   ? "nenhuma, pela configuração: a cópia vai sem assinatura"
                                   : "sem chave SSH: a cópia vai sem assinatura; =020 cria uma";
                } else if (!assinatura::available()) {
                    signing_ = assinatura::missing() + ": a cópia vai sem assinatura";
                } else {
                    assinatura::probe(*k);
                    signing_ = files::name(k->path) + " " + std::string(glyphs().dot) + " " +
                               assinatura::short_fingerprint(k->pub.fingerprint()) + " " + std::string(glyphs().dot) +
                               " " + assinatura::state(*k);
                    signing_ink_ = Ink::Text;
                    signs_ = true;
                }
            } catch (const Error& e) {
                signing_ = e.what();
                signing_ink_ = Ink::Alert;
            }
        });
        written_.rows.clear();
        for (auto it = origin_.events.rbegin(); it != origin_.events.rend(); ++it) {
            if (it->kind != "exportação") continue;
            // "tcc-2027-03-22.studium · SHA-256 <hex> · assinada, SHA256:…" (or "· sem assinatura", or nothing,
            // before 0.10.0)
            // The marks are measured, never counted by hand: the dot takes two bytes.
            constexpr std::string_view sum_mark = " · SHA-256 ", signed_mark = " · assinada, ";
            const size_t mark = it->detail.find(sum_mark);
            const std::string file = it->detail.substr(0, mark);
            std::string sum = mark == std::string::npos ? "" : it->detail.substr(mark + sum_mark.size());
            sum = sum.substr(0, sum.find(' '));
            const size_t signed_at = it->detail.find(signed_mark);
            const std::string by =
                signed_at == std::string::npos
                    ? "não"
                    : assinatura::short_fingerprint(it->detail.substr(signed_at + signed_mark.size()));
            written_.rows.push_back({{{date_of(it->when), Ink::Text},
                                      {file, Ink::Link},
                                      {by, signed_at == std::string::npos ? Ink::Muted : Ink::Text},
                                      {sum, Ink::Muted}}});
        }
        written_.clamp();
    }

    void draw(Area a) override {
        const Project& p = app.session().project;
        const std::string none(glyphs().dash);
        ui::field(a, 0, 0, 16, a.w(), "Projeto", p.title, Ink::Strong);
        std::string authors =
            origin_.authors.empty() ? std::string("não registrada") : text::join(origin_.authors, "; ");
        if (!origin_.coauthors.empty()) {
            std::vector<std::string> added;
            for (const auto& c : origin_.coauthors) added.push_back(c.name);
            authors += " " + std::string(glyphs().dot) + " coautoria: " + text::join(added, "; ");
        }
        ui::field(a, 0, 1, 16, a.w(), "Autoria", authors);
        ui::field(a, 0, 2, 16, a.w(), "Criação", date_of(origin_.created));
        ui::field(a, 0, 3, 16, a.w(), "Destino",
                  files::shorten(copia::folder(app.workspace())) + "/" + p.id + "-" + app.today().iso() + ".studium",
                  Ink::Muted);
        ui::field(a, 0, 4, 16, a.w(), "Assinatura", signing_, signing_ink_);
        const std::string dot(glyphs().dot);
        ui::section(a, 0, 6, a.w(), "O QUE A CÓPIA LEVA",
                    text::count(static_cast<long>(contents_.files), "arquivo", "arquivos") + ", " +
                        size_text(contents_.bytes),
                    false);
        const std::vector<std::pair<std::string, Ink>> lines = {
            {"Todos os arquivos, até as notas privadas, a agenda e o diário científico", Ink::Text},
            {contents_.versions
                 ? "O histórico de " + text::count(contents_.versions, "versão", "versões") +
                       ", com a autoria e a data de cada mudança" +
                       (contents_.pending ? "; " + text::count(contents_.pending, "arquivo", "arquivos") +
                                                " não registrado" + (contents_.pending > 1 ? "s" : "")
                                          : "")
                 : "Sem histórico de versões: só os arquivos como estão hoje",
             Ink::Text},
            {"A origem: autoria original e data de criação, que nenhuma instância troca", Ink::Text},
            {signs_ ? "O SHA-256 de cada arquivo, assinado pela sua chave e conferido antes de abrir a cópia"
                    : "O SHA-256 de cada arquivo, conferido por inteiro antes de abrir a cópia",
             Ink::Text},
        };
        int y = 7;
        for (const auto& [line, ink] : lines) {
            if (y >= a.h()) break;
            a.put(0, y, dot, {Ink::Muted});
            a.put(2, y++, text::clip(line, a.w() - 2), {ink});
        }
        if (!contents_.skipped.empty() && y < a.h())
            a.put(2, y++,
                  text::clip("Fica de fora: " +
                                 text::count(static_cast<long>(contents_.skipped.size()), "arquivo", "arquivos") +
                                 " de editores, temporários ou vínculos (a linha de mensagem diz o primeiro)",
                             a.w() - 2),
                  {Ink::Muted});
        if (y + 2 >= a.h()) return;
        ui::section(
            a, 0, y + 1, a.w(), "CÓPIAS GRAVADAS",
            written_.rows.empty() ? "" : text::count(static_cast<long>(written_.rows.size()), "cópia", "cópias"), true);
        written_.draw(a.sub(0, y + 2, a.w(), a.h() - y - 2), true, [this](int row) { written_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(Key::Enter) || k.with_ctrl('s')) {
            if (!problem_.empty()) {
                app.say(Tone::Error, problem_ + " Restaure-a pelas versões (STU180) antes de exportar.");
                return true;
            }
            run_command(app, "projeto exporta");
            refresh();
            return true;
        }
        if (k.is(U'I')) {
            app.go("copias");
            return true;
        }
        return written_.handle(k).handled;
    }

private:
    origem::Origin origin_;
    copia::Contents contents_;
    std::string problem_;
    std::string signing_;  // the key that will sign, or why the copy goes unsigned
    Ink signing_ink_ = Ink::Muted;
    bool signs_ = false;
    ui::Table written_;
};

// ---------------------------------------------------------------- STU008

// The signature of a copy in a word or two: whose key, as this Studium knows it.
ui::Value signature_cell(const copia::Summary& s) {
    if (s.manifest.project.empty() || !s.manifest.signed_copy()) return {std::string(glyphs().dash), Ink::Muted};
    switch (s.signature.state) {
        case copia::Summary::Signature::Bad: return {"não confere", Ink::Alert};
        case copia::Summary::Signature::Unchecked: return {"não conferida", Ink::Muted};
        default: break;
    }
    switch (s.signature.trust) {
        case assinatura::Trust::Own: return {"a sua", Ink::Text};
        case assinatura::Trust::Confirmed: return {"confirmada", Ink::Text};
        case assinatura::Trust::Known: return {"conhecida", Ink::Text};
        case assinatura::Trust::Legacy: return {"conhecida", Ink::Text};
        case assinatura::Trust::New: return {"chave nova", Ink::Warn};
        case assinatura::Trust::OtherKey: return {"outra chave", Ink::Alert};
        case assinatura::Trust::OtherName: return {"outro nome", Ink::Alert};
        case assinatura::Trust::Revoked: return {"revogada", Ink::Alert};
    }
    return {};
}

class Copies : public Panel {
public:
    explicit Copies(App& a) : Panel(a) {
        table_.columns = {{"Arquivo", 26, false, 0, 16}, {"Projeto", 0, false, 0, 16}, {"Autoria", 20, false, 2},
                          {"Exportada", 10, false, 1},   {"Por", 18, false, 3},        {"Assinatura", 13, false, 1},
                          {"Tamanho", 9, true, 4}};
        table_.operations = {{'i', "importar"}, {'c', "conferir"}};
        table_.empty = "Nenhuma cópia em ~/Studium/Copias. Copie um arquivo .studium para lá, ou use: "
                       "projeto importa <arquivo>.";
        refresh();
    }

    int code() const override { return 8; }
    std::string title() const override { return "Cópias de projetos"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"Enter", "i", "Importar"}, {"c", "", "Conferir"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter  i", "confere a cópia por inteiro e a abre como projeto deste espaço"},
                {"c", "só confere: arquivos, histórico e origem; diz a impressão digital"},
                {"Pasta", "~/Studium/Copias; de outro lugar: projeto importa <arquivo>"},
                {"Identificador", "se já houver um projeto com o mesmo, a linha de comando pede outro"},
                {"Origem", "a autoria original e as datas vêm com a cópia e não mudam aqui"},
                {"Assinatura", "a sua, conhecida, nova (a primeira desta chave), diferente da conhecida para o nome"},
                {"Chave nova", "confira a impressão digital com a pessoa por outro meio; depois, ela fica conhecida"},
                {"Recusa", "arquivo alterado, vínculo, caminho que sai da cópia, origem que não bate com o histórico"},
                {"Recusa", "e assinatura que não confere: o manifesto mudou depois de assinado"}};
    }
    std::string status() const override { return "CÓPIAS " + table_.position(); }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (all_.empty()) return "Uma cópia .studium leva um projeto inteiro de um Studium a outro.";
        const copia::Summary& s = all_[static_cast<size_t>(table_.cursor)];
        if (s.manifest.project.empty()) return files::name(s.file) + ": " + s.manifest.title;
        const bool taken = app.workspace().has_project(s.manifest.project);
        if (taken) return s.manifest.project + " já existe aqui: i pede outro nome.";
        const copia::Manifest& m = s.manifest;
        if (!m.signed_copy()) return files::shorten(s.file) + ", sem assinatura.";
        switch (s.signature.state) {
            case copia::Summary::Signature::Bad: return "A assinatura não confere: a cópia mudou depois de assinada.";
            case copia::Summary::Signature::Unchecked: return "Assinatura não conferida: " + s.signature.why + ".";
            default: break;
        }
        return "Assinada por " + m.signer + ", " + assinatura::short_fingerprint(m.signer_fingerprint) + "; " +
               std::string(assinatura::label(s.signature.trust)) +
               (s.signature.trust_detail.empty() ? "." : ", " + s.signature.trust_detail + ".");
    }

    void refresh() override {
        all_ = copia::received(app.workspace());
        table_.rows.clear();
        for (const copia::Summary& s : all_) {
            const copia::Manifest& m = s.manifest;
            const bool broken = m.project.empty();
            table_.rows.push_back({{{files::name(s.file), Ink::Link},
                                    {broken ? "ilegível" : m.title, broken ? Ink::Alert : Ink::Text},
                                    {text::join(m.origin.authors, "; "), Ink::Text},
                                    {date_of(m.exported), Ink::Label},
                                    {m.exporter, Ink::Label},
                                    signature_cell(s),
                                    {size_text(s.bytes), Ink::Muted}}});
        }
        table_.clamp();
    }

    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "Pasta", files::shorten(copia::folder(app.workspace())), Ink::Muted);
        ui::section(a, 0, 2, a.w(), "CÓPIAS",
                    all_.empty() ? "" : text::count(static_cast<long>(all_.size()), "cópia", "cópias"), true);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        const auto r = table_.handle(k);
        if (r.activated && !all_.empty()) {
            act(static_cast<size_t>(table_.cursor), 'i');
            return true;
        }
        for (const auto& [row, op] : r.run)
            if (row >= 0 && row < static_cast<int>(all_.size())) act(static_cast<size_t>(row), op);
        return r.handled;
    }

private:
    void act(size_t row, char op) {
        const copia::Summary& s = all_[row];
        if (s.manifest.project.empty()) {
            app.say(Tone::Error, files::name(s.file) + " não é uma cópia legível: " + s.manifest.title);
            return;
        }
        if (op == 'c') {
            run_command(app, "projeto confere", {s.file});
            return;
        }
        if (app.workspace().has_project(s.manifest.project)) {
            app.ask("projeto importa " + s.file + " --como " + s.manifest.project + "-2");
            return;
        }
        run_command(app, "projeto importa", {s.file});
    }

    std::vector<copia::Summary> all_;
    ui::Table table_;
};

// ---------------------------------------------------------------- STU026

class KnownKeys : public Panel {
public:
    explicit KnownKeys(App& a) : Panel(a) {
        table_.columns = {{"Nome", 0, false, 0, 18},
                          {"Impressão digital", 51, false, 1},
                          {"Desde", 10, false, 2},
                          {"De onde", 30, false, 3},
                          {"Situação", 19, false, 1}};
        table_.operations = {{'a', "confirmar"}, {'x', "revogar"}, {'d', "esquecer"}};
        table_.empty = "Nenhuma chave conhecida. A sua entra ao criar ou escolher uma; as outras, com as cópias.";
        refresh();
    }

    int code() const override { return 26; }
    std::string title() const override { return "Chaves conhecidas"; }
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"a", "", "Confirmar"}, {"x", "", "Revogar"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Chave", "quem assinou cópias que chegaram aqui, e a sua; cada uma com a impressão digital"},
                {"Primeira cópia", "uma assinatura conferida deixa a chave vista, pelo nome com que assinou"},
                {"Conferir", "compare a impressão digital com a pessoa por outro meio: telefone, mensagem"},
                {"Outra chave", "outra chave para um nome, ou outro nome para a chave, aguarda a sua confirmação"},
                {"a", "registra que você conferiu a impressão digital: a chave fica confirmada (Enter)"},
                {"x", "revoga a chave: as cópias que ela assinar passam a ser recusadas (Enter)"},
                {"d", "esquece a chave; a próxima cópia dela volta a ser nova (Enter confirma)"},
                {"c", "a Configuração geral, onde a sua chave se escolhe ou se cria"}};
    }
    std::string status() const override { return "CHAVES " + table_.position(); }
    std::string help() const override {
        if (!problem_.empty()) return problem_;
        if (all_.empty()) return "As chaves dizem quem gravou cada cópia; nenhuma delas cifra nada.";
        const assinatura::Known& k = all_[static_cast<size_t>(table_.cursor)];
        if (k.own) return "A sua chave: passe esta impressão digital a quem recebe as suas cópias.";
        switch (k.decision) {
            case assinatura::Decision::confirmed: return "Você conferiu a impressão digital de " + k.name + ".";
            case assinatura::Decision::revoked:
                return "Revogada: as cópias desta chave são recusadas. a volta a aceitá-la.";
            case assinatura::Decision::pending:
                return "Outra chave para " + k.name + ", ou outro nome: confira " +
                       assinatura::short_fingerprint(k.fingerprint) + " com a pessoa antes de confirmar.";
            default:
                return "Confira " + assinatura::short_fingerprint(k.fingerprint) + " com " + k.name +
                       " por outro meio e confirme com a.";
        }
    }

    void refresh() override {
        problem_.clear();
        all_.clear();
        mine_.clear();
        app.attempt([&] {
            all_ = assinatura::known(app.workspace());
            if (const auto k = assinatura::chosen(app.workspace()))
                mine_ = files::name(k->path) + " " + std::string(glyphs().dot) + " " + k->pub.fingerprint();
        });
        if (mine_.empty()) mine_ = "nenhuma: as cópias saem sem assinatura";
        table_.rows.clear();
        for (const assinatura::Known& k : all_)
            table_.rows.push_back(
                {{{k.name, Ink::Text},
                  {k.fingerprint, Ink::Link},
                  {date_of(k.since), Ink::Label},
                  {k.from, Ink::Muted},
                  {k.own ? std::string("a sua") : std::string(assinatura::label(k.decision)),
                   k.own ? Ink::Strong
                   : k.decision == assinatura::Decision::revoked || k.decision == assinatura::Decision::pending
                       ? Ink::Alert
                   : k.decision == assinatura::Decision::confirmed ? Ink::Text
                                                                   : Ink::Muted}}});
        table_.clamp();
    }

    void draw(Area a) override {
        ui::field(a, 0, 0, 16, a.w(), "A sua chave", mine_, Ink::Text);
        ui::section(a, 0, 2, a.w(), "CHAVES",
                    all_.empty() ? "" : text::count(static_cast<long>(all_.size()), "chave", "chaves"), true);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(U'c')) {
            app.go("configuracoes");
            return true;
        }
        const auto r = table_.handle(k);
        for (const auto& [row, op] : r.run) {
            if (row < 0 || row >= static_cast<int>(all_.size())) continue;
            const std::string& fingerprint = all_[static_cast<size_t>(row)].fingerprint;
            if (op == 'd') app.ask("chave esquece " + fingerprint + " --confirmar");
            if (op == 'a') app.ask("chave confirma " + fingerprint + " --confirmar");
            if (op == 'x') app.ask("chave revoga " + fingerprint + " --confirmar");
        }
        return r.handled;
    }

private:
    std::vector<assinatura::Known> all_;
    std::string mine_, problem_;
    ui::Table table_;
};

// ---------------------------------------------------------------- STU009

class Trash : public Panel {
public:
    explicit Trash(App& a) : Panel(a) {
        table_.columns = {{"Projeto", 18},       {"Título", 0, false, 0, 20}, {"Excluído em", 11, false, 2},
                          {"Por", 18, false, 3}, {"Apagado em", 12},          {"Tamanho", 9, true, 1}};
        table_.operations = {{'r', "restaurar", true}, {'d', "apagar de vez", true}};
        refresh();
    }

    int code() const override { return 9; }
    std::string title() const override { return "Lixeira"; }
    std::vector<KeyHint> hints() const override {
        if (all_.empty()) return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"c", "", "Configuração"}};
        return {{"F1", "?", "Ajuda"}, {"F3", "q", "Voltar"}, {"r", "", "Restaurar"},
                {"d", "", "Apagar"},  {"E", "", "Esvaziar"}, {"c", "", "Configuração"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Lixeira", "projetos excluídos na tela inicial (d), inteiros, com o histórico"},
                {"Prazo", "passado o prazo da Configuração geral, o projeto se apaga de vez"},
                {"Pasta", "onde o projeto continua, inteiro, até voltar ou se apagar"},
                {"r", "traz o projeto de volta (Enter confirma); com o nome tomado, pede outro"},
                {"d", "apaga o projeto de vez deste computador; Enter confirma"},
                {"E", "esvazia a Lixeira inteira; o comando pede --confirmar"},
                {"c", "a Configuração geral, onde o prazo se escolhe"}};
    }
    std::string status() const override { return "PROJETOS " + table_.position(); }
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        if (untrusted_)
            return "O prazo da configuração não é um dos aceitos: nada é apagado até que seja corrigido "
                   "(studium config verifica).";
        if (all_.empty()) return "";
        const lixeira::Entry& e = all_[static_cast<size_t>(table_.cursor)];
        if (!e.readable) return e.name + ": sem o registro ou sem o projeto dentro; d apaga o que houver.";
        return e.project + (e.expires ? ": apagado de vez, com o histórico, em " + e.expires->br() + "."
                                      : ": fica, com o histórico, até a Lixeira ser esvaziada.");
    }

    void refresh() override {
        all_.clear();
        days_ = lixeira::retention(app.workspace());
        untrusted_ = days_ == lixeira::kUntrusted;
        term_ = untrusted_ ? "inválido: nada sai" : days_ ? text::count(days_, "dia", "dias") : "até esvaziar";
        folder_ = files::shorten(files::join(app.workspace().root(), std::string(lixeira::kFolder)));
        app.attempt([&] { all_ = lixeira::entries(app.workspace()); });
        const Date today = app.today();
        table_.rows.clear();
        for (const lixeira::Entry& e : all_) {
            const ui::Situation when =
                e.expires ? ui::due(*e.expires, today) : ui::Situation{"ao esvaziar", Ink::Muted};
            table_.rows.push_back({{{e.project, e.readable ? Ink::Text : Ink::Alert},
                                    {e.readable ? e.title : "registro ilegível", e.readable ? Ink::Text : Ink::Alert},
                                    {date_of(e.deleted), Ink::Label},
                                    {e.by, Ink::Muted},
                                    {when.text, when.ink},
                                    {text::size(e.bytes), Ink::Label}},
                                   e.name});
        }
        table_.empty = "Nenhum projeto na Lixeira. Na tela inicial, d leva um para cá.";
        table_.clamp();
    }

    void draw(Area a) override {
        const int half = a.w() / 2 - 2;
        ui::field(a, 0, 0, 16, half, "Prazo", term_);
        // Where what was deleted still is, and not a total that one row alone would repeat (docs/DESIGN.md, 13).
        ui::field(a, a.w() - half, 0, 12, half, "Pasta", folder_, Ink::Muted);
        ui::section(a, 0, 2, a.w(), "PROJETOS EXCLUÍDOS",
                    all_.empty() ? "" : text::count(static_cast<long>(all_.size()), "projeto", "projetos"), true);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }

    bool key(const Key& k) override {
        if (k.is(U'c')) {
            app.go("configuracoes");
            return true;
        }
        if (k.is(U'E')) {
            app.ask("lixeira esvazia --confirmar");
            return true;
        }
        const auto r = table_.handle(k);
        // The command refreshes the catalogue. Resolve every confirmed row before the first mutation.
        std::vector<std::pair<lixeira::Entry, char>> chosen;
        for (const auto& [row, op] : r.run)
            if (row >= 0 && row < static_cast<int>(all_.size()))
                chosen.emplace_back(all_[static_cast<size_t>(row)], op);
        for (const auto& [entry, op] : chosen) {
            const std::string& name = entry.name;
            if (op == 'r') {
                // The name taken: the command says how to bring it under another one, on the command line.
                if (!run_command(app, "lixeira restaura", {name})) {
                    const std::string& id = entry.project;
                    if (app.workspace().has_project(id)) app.ask("lixeira restaura " + name + " --como " + id + "-2");
                }
                break;
            }
            if (op == 'd') run_command(app, "lixeira apaga", {name}, {{"confirmar", "sim"}});
        }
        if (!r.run.empty()) refresh();
        return r.handled;
    }

private:
    std::vector<lixeira::Entry> all_;
    std::string folder_;
    int days_ = 30;
    std::string term_;        // the Prazo field, as refresh() found it
    bool untrusted_ = false;  // the term of the configuration cannot be used: nothing expires
    ui::Table table_;
};

}  // namespace

Made trash(App& app) { return std::make_unique<Trash>(app); }
Made project_copy(App& app) { return std::make_unique<ProjectCopy>(app); }
Made copies(App& app) { return std::make_unique<Copies>(app); }
Made known_keys(App& app) { return std::make_unique<KnownKeys>(app); }

}  // namespace studium::panels
