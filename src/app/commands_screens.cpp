// The screens and what opens them: the table of panels (panel_names), the targets of the launcher and of
// `studium indice`, the command groups of each screen and the commands of what it shows (STU091).
#include "app/commands_interno.hpp"
#include "core/dicionario.hpp"
#include "core/exemplaria.hpp"
#include "base/sha256.hpp"
#include "app/commands.hpp"
#include "core/bibliotheca.hpp"
#include "core/copia.hpp"
#include "core/assinatura.hpp"
#include "core/credito.hpp"
#include "core/lixeira.hpp"
#include "app/diagnostico.hpp"
#include "app/operacoes.hpp"
#include "app/teclas.hpp"
#include "core/backup.hpp"
#include "core/integridade.hpp"
#include "core/recuperacao.hpp"
#include "core/espaco.hpp"
#include "core/settings.hpp"
#include "core/diarium.hpp"
#include "core/planejamento.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/perfis.hpp"
#include "core/revisao.hpp"
#include "core/scriptorium.hpp"
#include "core/edicoes.hpp"
#include "core/promocao.hpp"
#include "core/submissoes.hpp"
#include "core/investigatio.hpp"
#include "core/memoria.hpp"
#include "core/praesentatio.hpp"
#include "core/indice.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <ctime>
#include <cstdlib>

#include "app/app.hpp"
#include "app/editors.hpp"
#include "app/session.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "embedded.hpp"
#include "core/fundacao.hpp"

namespace studium {

const std::vector<PanelName>& panel_names() {
    static const std::vector<PanelName> all = {
        {0, "inicio", "Início", false},
        {1, "novo-projeto", "Novo projeto", false},
        {8, "copias", "Cópias de projetos", false},
        {9, "lixeira", "Lixeira", false},
        {10, "operacoes", "Operações", false},
        {20, "configuracoes", "Configuração geral", false},
        {25, "protecao", "Proteção do espaço", false},
        {26, "chaves", "Chaves conhecidas", false},
        {27, "diagnostico", "Diagnóstico", false},
        {30, "diario", "Diarium", false},
        {31, "diario-nova", "Nova entrada do diário", false},
        {32, "diario-materiais", "Materiais dos projetos", false},
        {33, "diario-levar", "Levar ao projeto", false},
        {35, "diario-entrada", "Entrada do diário", false},
        {36, "agenda-pessoal", "Agenda pessoal", false},
        {90, "ajuda", "Ajuda", false},
        {91, "ajuda-tela", "Ajuda da tela", false},
        {100, "visao-geral", "Visão geral do projeto", true},
        {102, "contribuicoes", "Contribuições", true, 103},
        {103, "ficha", "Ficha do projeto", true},
        {107, "copia", "Cópia do projeto", true},
        {108, "papeis", "Papéis de uma pessoa", true, 102},
        {110, "bibliotheca", "Bibliotheca", true},
        {111, "referencia-nova", "Nova referência", true, 110},
        {112, "referencia", "Ficha bibliográfica", true, 110},
        {113, "referencia-alterar", "Alterar referência", true, 110},
        {114, "referencia-historico", "Histórico da referência", true, 110},
        {116, "referencia-estilos", "Estilos bibliográficos", true, 110},
        {117, "referencia-auditoria", "Auditoria bibliográfica", true, 110},
        {118, "referencia-importar", "Importar arquivo", true, 110},
        {120, "notae", "Notae", true},
        {121, "nota-nova", "Nova nota", true, 120},
        {122, "nota-ficha", "Ficha da nota", true, 120},
        {123, "nota-alterar", "Alterar ficha da nota", true, 120},
        {124, "nota-historico", "Histórico do Notae", true, 120},
        {126, "nota-tarefas", "Agenda do Notae", true, 120},
        {127, "nota-vinculos", "Vínculos da nota", true, 120},
        {128, "nota-promocao", "Promoção editorial", true, 120},
        {130, "investigatio", "Investigatio", true},
        {131, "experimento-novo", "Novo registro científico", true, 130},
        {132, "experimento", "Ficha experimental", true, 130},
        {135, "diario-cientifico", "Diário científico", true, 130},
        {140, "scriptorium", "Scriptorium", true},
        {141, "secao-nova", "Nova seção de manuscrito", true, 140},
        {142, "bibliotecas-redacao", "Dictionarium — dicionário científico", true, 140},
        {143, "composicao", "Composição do manuscrito", true, 140},
        {144, "transcricao", "Sessão de transcrição", true, 140},
        {145, "manuscrito", "Leitor de manuscrito", true, 140},
        {146, "exportacao-manuscrito", "Exportação do manuscrito", true, 140},
        {147, "obras", "Obras do projeto", true, 140},
        {148, "autoria-editorial", "Autoria editorial", true, 143},
        {149, "ficha-editorial", "Ficha editorial", true, 143},
        {150, "memoria", "Memoria", true},
        {151, "cartao-novo", "Novo cartão de revisão", true, 150},
        {154, "revisao", "Sessão de revisão", true, 150},
        {155, "cartao", "Cartão de revisão", true, 150},
        {160, "agenda", "Agenda", true},
        {161, "novo-agendamento", "Novo agendamento", true},
        {162, "dia", "Dia da agenda", true},
        {164, "cronograma", "Cronograma", true, 160},
        {165, "semana", "Semana", true, 160},
        {170, "praesentatio", "Praesentatio", true},
        {171, "pacote-novo", "Novo pacote de comunicação", true, 170},
        {172, "pacote", "Composição do pacote", true, 170},
        {175, "previa", "Prévia da publicação", true, 170},
        {180, "versoes", "Versões", true},
        {184, "edicoes-editoriais", "Edições congeladas", true, 143},
        {185, "exemplaria", "Exemplaria", true, 143},
        {186, "recentes", "Recentes", true, 180},
        {190, "busca", "Busca", true},
    };
    return all;
}

std::vector<Target> index_targets(const Workspace& workspace, std::string_view project) {
    std::vector<Target> out;
    const auto code = [](int c) {
        char b[8];
        std::snprintf(b, sizeof b, "%03d", c);
        return std::string(b);
    };
    for (const PanelName& p : panel_names()) {
        if (p.project && project.empty()) continue;
        std::string detail = "STU" + code(p.code);
        if (p.code >= 110 && p.code <= 170 && p.code % 10 == 0)
            detail += "  " + std::string(kModules[static_cast<size_t>(p.code / 10 - 11)].label);
        out.push_back(
            {"painel",
             std::string(p.title),
             detail,
             (p.project ? std::string(project) + "/" : "=") + (p.project ? std::string(p.word) : code(p.code)),
             {},
             0});
    }
    if (!project.empty()) {
        const std::string id(project);
        for (const auto& r : bib::list(workspace, id))
            out.push_back({"referência", r.key, r.get("title"), id + "/referencia/" + r.key, {}, 0});
        for (const Document& d : workspace.documents(project))
            out.push_back({"arquivo", d.title, d.path, id + "/" + d.path, d.path, 0});
        Agenda agenda(workspace.project_path(project));
        agenda.load();
        for (const Entry& e : agenda.entries()) {
            if (e.done) continue;
            out.push_back({std::string(kind_label(e.kind)), e.title, e.date.br(), id + "/dia/" + e.date.iso(), e.path,
                           e.line + 1});
        }
    }
    for (const Project& p : workspace.projects()) {
        if (p.id != project) out.push_back({"projeto", p.title, p.id, p.id, {}, 0});
    }
    return out;
}

std::vector<std::string_view> command_groups(int code) {
    if (code >= 110 && code < 120) return {"referencia", "referencias", "matriz"};
    if (code >= 120 && code < 130) return {"notae", "nota"};
    if (code >= 130 && code < 140) return {"investigatio"};
    if (code >= 140 && code < 150) return {"scriptorium"};
    if (code >= 150 && code < 160) return {"memoria"};
    if (code >= 160 && code < 170) return {"agenda"};
    if (code >= 170 && code < 180) return {"praesentatio"};
    if (code == 184 || code == 185) return {"scriptorium"};
    if (code >= 180 && code < 190) return {"versao"};
    if (code >= 100 && code < 110) return {"projeto", "agenda", "versao"};
    if (code >= 30 && code < 40) return {"diario"};
    if (code == 9) return {"lixeira"};
    if (code == 10) return {"tarefas", "recuperacao", "backup"};
    if (code == 27) return {"integridade", "backup", "recuperacao"};
    if (code == 8 || code == 0) return {"projeto", "copias", "lixeira", "recuperacao", "backup", "tarefas"};
    if (code >= 20 && code < 30) return {"config", "editor", "chave", "chaves", "espaco"};
    if (code == 190) return {"busca", "indice"};
    return {};
}

// The commands that act on what each screen shows, in the order they are useful there; each entry is a command
// or the start of several ("scriptorium exemplaria"). The help of the screen (STU091) lists them, and the reference
// (STU090) shows them before the rest of the module. A test keeps every entry pointing at commands that exist.
const std::map<int, std::vector<std::string_view>>& screen_command_table() {
    static const std::map<int, std::vector<std::string_view>> table = {
        {0,
         {"projeto novo", "projeto lista", "projeto abre", "projeto importa", "projeto exclui", "tutorial", "busca"}},
        {1, {"projeto novo", "projeto importa", "tutorial"}},
        {8, {"copias", "projeto exporta", "projeto importa", "projeto confere", "projeto origem"}},
        {9, {"lixeira"}},
        {10, {"tarefas", "recuperacao", "backup"}},
        {20, {"config", "editor", "teclas", "teclado"}},
        {25, {"espaco"}},
        {26, {"chaves", "chave"}},
        {27, {"diagnostico", "integridade", "indice", "recuperacao verifica", "backup verifica"}},
        {30,
         {"diario nova", "diario hoje", "diario lista", "diario busca", "diario mostra", "diario colecao",
          "diario indice", "diario exporta", "diario backup"}},
        {31, {"diario nova", "diario hoje", "diario completa"}},
        {32, {"diario materiais", "diario insere"}},
        {33, {"diario leva"}},
        {35,
         {"diario mostra", "diario edita", "diario nota", "diario insere", "diario relaciona", "diario relacoes",
          "diario leva", "diario revisao", "diario retira", "diario restaura"}},
        {36, {"agenda nova", "agenda lista", "agenda semana", "agenda conclui", "agenda adia", "agenda remove"}},
        {90, {"ajuda", "comandos", "teclas lista"}},
        {100,
         {"projeto ficha", "projeto mostra", "projeto edita", "projeto exporta", "projeto confere", "versao registra",
          "versao lista", "agenda semana"}},
        {102, {"projeto papeis", "projeto papel", "projeto coautoria"}},
        {103, {"projeto ficha", "projeto edita", "projeto mostra", "projeto coautoria"}},
        {107, {"projeto exporta", "projeto confere", "projeto origem"}},
        {108, {"projeto papel", "projeto papeis"}},
        {110,
         {"referencia nova", "referencia lista", "referencia importa", "referencia importa-doi",
          "referencia importa-id", "referencia importa-pdf", "referencia exporta", "referencia etiquetas",
          "referencia auditoria", "referencia curadoria", "referencia duplicatas", "matriz"}},
        {111,
         {"referencia nova", "referencia consulta-doi", "referencia consulta-id", "referencia importa-doi",
          "referencia importa-id", "referencia importa-pdf", "referencia extrai"}},
        {112,
         {"referencia ficha",
          "referencia fonte",
          "referencia altera",
          "referencia atualiza",
          "referencia etiqueta",
          "referencia leitura",
          "referencia nota",
          "referencia ensaio",
          "referencia completa",
          "referencia acesso-aberto",
          "referencia abre-acesso-aberto",
          "referencia proveniencia",
          "referencia confirma",
          "referencia aceita",
          "referencia recusa",
          "referencia editorial",
          "referencia funde",
          "referencia separa",
          "referencia retira",
          "referencia restaura",
          "referencia historico"}},
        {113, {"referencia altera", "referencia confirma", "referencia proveniencia"}},
        {114, {"referencia historico", "referencia restaura", "referencia recupera", "referencia fontes"}},
        {116, {"referencia estilos", "referencia estilo", "scriptorium composicao norma"}},
        {117,
         {"referencia auditoria", "referencia curadoria", "referencia duplicatas", "referencia funde",
          "referencia fontes", "referencia cache"}},
        {118, {"referencia importa", "referencia adota", "referencia importa-pdf", "referencia extrai"}},
        {120,
         {"notae nova", "notae captura", "notae lista", "notae adota", "notae indice", "notae decisao",
          "notae decisoes", "notae revisao", "notae vinculos confere", "notae tipos", "notae modelos", "notae modelo",
          "notae historico", "notae diario"}},
        {121, {"notae nova", "notae captura", "notae modelos", "notae modelo", "notae tipos"}},
        {122, {"notae ficha",     "notae abre",      "notae edita",        "notae altera",   "notae estado",
               "notae ancora",    "notae evidencia", "notae relaciona",    "notae relacoes", "notae vincula",
               "notae vinculos",  "notae chamada",   "notae trecho",       "notae versao",   "notae executa",
               "notae renderiza", "notae resultado", "notae espelha",      "notae verifica", "notae sincroniza",
               "notae compila",   "notae registra",  "notae independente", "notae move",     "notae arquiva",
               "notae restaura"}},
        {123, {"notae altera", "notae estado"}},
        {124, {"notae historico", "notae versao", "notae restaura"}},
        {126, {"notae tarefas", "notae tarefa", "notae agenda", "notae vincula-agenda"}},
        {127, {"notae vinculos", "notae vincula", "notae relaciona", "notae relacoes"}},
        {128, {"scriptorium promove", "scriptorium promocoes"}},
        {130,
         {"investigatio experimento novo", "investigatio experimento lista", "investigatio objetivo",
          "investigatio hipotese", "investigatio protocolo", "investigatio lote", "investigatio ambiente",
          "investigatio pacote", "investigatio vinculos", "investigatio agenda", "investigatio diario"}},
        {131,
         {"investigatio experimento novo", "investigatio objetivo", "investigatio hipotese", "investigatio protocolo"}},
        {132,
         {"investigatio experimento", "investigatio execucao", "investigatio artefato", "investigatio lote",
          "investigatio ambiente", "investigatio pacote", "investigatio vinculos"}},
        {135, {"investigatio diario", "notae diario"}},
        {140,
         {"scriptorium nova", "scriptorium novas", "scriptorium listar", "scriptorium estado", "scriptorium formato",
          "scriptorium formatos", "scriptorium versao", "scriptorium remover", "scriptorium restaurar",
          "scriptorium ler", "scriptorium composicoes", "scriptorium comentarios", "scriptorium submissoes",
          "scriptorium objetos", "scriptorium glossario", "scriptorium indice", "scriptorium exportar-manuscrito",
          "scriptorium exportar"}},
        {141, {"scriptorium nova", "scriptorium novas", "scriptorium formatos"}},
        {142, {"scriptorium dicionario", "scriptorium biblioteca", "scriptorium inserir", "scriptorium rodape"}},
        {143,
         {"scriptorium compoe", "scriptorium composicao", "scriptorium transclusoes", "scriptorium transclusao",
          "scriptorium edicao congela", "scriptorium edicoes", "scriptorium perfil confere"}},
        {144, {"scriptorium transcricao", "scriptorium inserir", "scriptorium rodape"}},
        {145,
         {"scriptorium ler", "scriptorium comentario", "scriptorium comentarios", "scriptorium figura",
          "scriptorium objetos"}},
        {146,
         {"scriptorium exportar-manuscrito", "scriptorium exportar", "scriptorium composicao previa",
          "scriptorium composicao audita", "scriptorium composicao aceita", "scriptorium edicao congela",
          "scriptorium exemplaria exporta", "scriptorium perfis", "scriptorium perfil"}},
        {147,
         {"scriptorium composicoes", "scriptorium composicao nova", "scriptorium composicao tipo",
          "scriptorium composicao intitula", "scriptorium composicao retira"}},
        {148, {"scriptorium autoria", "scriptorium composicao afiliacao"}},
        {149,
         {"scriptorium composicao ficha", "scriptorium composicao afiliacao", "scriptorium composicao norma",
          "scriptorium perfis", "scriptorium perfil"}},
        {150,
         {"memoria novo", "memoria lista", "memoria gera", "memoria importa", "memoria exporta", "memoria estatistica",
          "memoria plano", "memoria parametros", "memoria ajusta", "memoria ids"}},
        {151, {"memoria novo", "memoria gera"}},
        {154, {"memoria revisa", "memoria avalia", "memoria suspende", "memoria retoma"}},
        {155, {"memoria mostra", "memoria suspende", "memoria retoma", "memoria recomeca", "memoria remove"}},
        {160,
         {"agenda nova", "agenda lista", "agenda conclui", "agenda adia", "agenda remove", "agenda serie",
          "agenda excecao", "agenda importa", "agenda exporta", "agenda identifica", "agenda tempo", "agenda caminho"}},
        {161, {"agenda nova", "agenda serie", "agenda depende"}},
        {162, {"agenda conclui", "agenda adia", "agenda remove", "agenda excecao", "agenda tempo"}},
        {164,
         {"agenda cronograma", "agenda planeja", "agenda replaneja", "agenda base", "agenda real", "agenda desvios",
          "agenda impacto", "agenda depende", "agenda dependencias", "agenda entrega"}},
        {165, {"agenda semana", "agenda conclui", "agenda adia", "agenda tempo"}},
        {170,
         {"praesentatio novo", "praesentatio lista", "praesentatio modelos", "praesentatio modelo",
          "praesentatio destinatarios", "praesentatio reunioes", "praesentatio reuniao", "praesentatio compara"}},
        {171, {"praesentatio novo", "praesentatio modelos", "praesentatio modelo", "praesentatio perfil"}},
        {172,
         {"praesentatio mostra", "praesentatio inclui", "praesentatio retira", "praesentatio altera",
          "praesentatio prepara", "praesentatio verifica", "praesentatio audita", "praesentatio mudancas",
          "praesentatio perfil", "praesentatio promove", "praesentatio reabre", "praesentatio publica",
          "praesentatio remove"}},
        {175, {"praesentatio prepara", "praesentatio verifica", "praesentatio audita", "praesentatio publica"}},
        {180, {"versao"}},
        {184, {"scriptorium edicoes", "scriptorium edicao", "scriptorium submissoes", "scriptorium submissao"}},
        {185, {"scriptorium exemplaria", "scriptorium composicao ficha"}},
        {186, {"versao lista", "comandos"}},
        {190, {"busca", "indice"}},
    };
    return table;
}
std::vector<std::string_view> screen_commands(int code) {
    const auto& table = screen_command_table();
    const auto it = table.find(code);
    return it == table.end() ? std::vector<std::string_view>{} : it->second;
}
bool command_starts(std::string_view name, std::string_view entry) {
    return name == entry || (name.size() > entry.size() && name.starts_with(entry) && name[entry.size()] == ' ');
}
std::vector<const Command*> commands_of_screen(int code) {
    std::vector<const Command*> out;
    for (const std::string_view entry : screen_commands(code))
        for (const Command& c : commands())
            if (c.name.front() != '_' && c.scope != Scope::Shell && command_starts(c.name, entry) &&
                std::find(out.begin(), out.end(), &c) == out.end())
                out.push_back(&c);
    return out;
}

}  // namespace studium
