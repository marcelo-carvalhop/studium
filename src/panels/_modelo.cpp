// MODELO DE PAINEL. Copie este arquivo para criar uma sub-aplicação.
//
//   1. Copie para src/panels/<nome>.cpp e troque o nome da classe.
//   2. Declare o construtor em src/panels/panels.hpp.
//   3. Dê um código ao painel (docs/DESIGN.md, seção 8.3) e registre-o em panel_names(), em src/app/commands.cpp.
//   4. Abra-o em App::go_inside(), em src/app/app.cpp.
//   5. Acrescente uma tela de referência em tests/test_panels.cpp e rode os testes.
//
// Este arquivo é compilado em todo build, para que o modelo nunca fique desatualizado, mas não é usado pelo programa.
// O exemplo é uma lista de documentos de um módulo: uma ficha no alto, uma tabela com operações embaixo.
// Painéis completos para consultar: src/panels/memoria.cpp (lista, formulário, sessão de trabalho e leitura)
// e src/panels/praesentatio.cpp (três zonas alternadas com Tab, auditoria e prévia).

#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"

namespace studium::panels {

namespace {

class Modelo : public Panel {
public:
    explicit Modelo(App& a) : Panel(a) {
        // Colunas: título, largura (0 divide o que sobrar), alinhada à direita, prioridade de saída em telas estreitas.
        table_.columns = {{"Conceito"}, {"Documento", 30, false, 2}, {"Revisado", 12, false, 1}, {"Situação", 14}};
        // Operações: letra, verbo no infinitivo, e se espera confirmação com Enter.
        table_.operations = {{'e', "editar"}, {'d', "descartar", true}};
        // O que dizer quando não há nada: o fato e o próximo passo.
        table_.empty = "Nenhum documento. Tecle n para criar.";
        refresh();
    }

    // --- Identidade: a moldura mostra o código e o título em maiúsculas. 199 é só do modelo: troque pelo código
    // do painel (docs/DESIGN.md, 8.3), que precisa estar livre em panel_names().
    int code() const override { return 199; }
    std::string title() const override { return "Documentos do módulo"; }

    // --- Rodapé: tecla de função, letra equivalente, rótulo de uma ou duas palavras. F1 e F3 estão sempre presentes.
    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},   {"F2", "n", "Novo"}, {"F3", "q", "Voltar"}, {"F4", "e", "Editar"},
                {"Enter", "", "Abrir"}, {"F7", "", "Acima"}, {"F8", "", "Abaixo"}};
    }

    // --- Ajuda: o que cada tecla faz neste painel. As teclas gerais já são explicadas pela aplicação.
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"Enter", "lê o documento"},
                {"e  F4", "abre no editor"},
                {"d", "descarta; Enter confirma"},
                {"n  F2", "cria um documento do módulo"}};
    }

    // --- Linha de estado: ZONA e posição.
    std::string status() const override { return "DOCUMENTOS " + table_.position(); }

    // --- Linha de mensagem, quando não há mensagem: a operação pendente ou o que ajuda a decidir agora.
    std::string help() const override {
        if (const std::string pending = table_.pending_text(); !pending.empty()) return pending;
        return rows_.empty() ? "" : rows_[static_cast<size_t>(table_.cursor)].path;
    }

    // --- Dados: chamado ao abrir e sempre que algo muda no disco. Nunca leia arquivos em draw().
    void refresh() override {
        rows_.clear();
        for (const Document& d : app.session().documents)
            if (text::starts_with(d.path, "Praesentatio/Rascunhos/")) rows_.push_back(d);
        const Date today = app.today();
        table_.rows.clear();
        for (const Document& d : rows_) {
            const int age = today - Moment::from_unix(d.modified).date;
            table_.rows.push_back({{{d.title, Ink::Text},
                                    {d.path, Ink::Muted},
                                    {when(d.modified, today), Ink::Label},
                                    age > kInterval ? ui::Value{"revisar", Ink::Warn} : ui::Value{"em dia", Ink::Good}},
                                   d.path});
        }
        table_.clamp();
    }

    // --- Desenho: (0, 0) é o primeiro ponto do corpo. As margens e a moldura não são do painel.
    // A ficha diz o que não está em outro lugar da tela; a contagem fica no título da seção, e só ali.
    void draw(Area a) override {
        const int half = a.w() / 2 - 2;
        ui::field(a, 0, 0, 16, half, "Última revisão", rows_.empty() ? "" : when(rows_.front().modified, app.today()));
        ui::field(a, a.w() - half, 0, 16, half, "Intervalo", text::count(kInterval, "dia", "dias"));
        ui::section(a, 0, 2, a.w(), "DOCUMENTOS",
                    rows_.empty() ? "" : text::count(static_cast<long>(rows_.size()), "documento", "documentos"), true);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), true, [this](int row) { table_.cursor = row; });
    }

    // --- Teclas: devolva false para o que não for do painel; a aplicação trata F1, F3, ":", "/", dígitos e o resto.
    bool key(const Key& k) override {
        if (k.is(Key::F2) || k.is(U'n')) {
            app.open(new_document(app, module_index("Praesentatio")));
            return true;
        }
        const auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (r.activated) app.open(reader(app, rows_[static_cast<size_t>(table_.cursor)].path));
        for (const auto& [row, operation] : r.run) {
            const std::string& path = rows_[static_cast<size_t>(row)].path;
            if (operation == 'e') {
                app.edit(path);
                break;
            }
            // Uma operação que altera dados deve ser um comando (src/app/commands.cpp), executado com app.execute():
            // assim ela existe também na linha de comando e no shell.
            if (operation == 'd') app.say(Tone::Warn, "Descartar ainda não está implementado neste modelo.");
        }
        return r.handled;
    }

private:
    static constexpr int kInterval = 14;  // dias
    std::vector<Document> rows_;          // o alterado por último vem primeiro
    ui::Table table_;
};

}  // namespace

// Declare em panels.hpp: Made modelo(App& app);  // STU199, o código do seu painel
Made modelo(App& app);
Made modelo(App& app) { return std::make_unique<Modelo>(app); }

}  // namespace studium::panels
