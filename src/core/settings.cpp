#include "core/settings.hpp"

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/text.hpp"
#include "core/assinatura.hpp"

namespace studium::settings {

const std::vector<Setting>& all() {
    static const std::vector<Setting> table = {
        {"autor",
         "author",
         "Autoria",
         "IDENTIDADE",
         Kind::Text,
         {},
         "Nome que assina os documentos novos, as versões e as cópias.",
         48},
        {"email",
         "email",
         "E-mail",
         "IDENTIDADE",
         Kind::Text,
         {},
         "Para o Unpaywall e para a chave nova. Fica só neste computador.",
         40},
        {"instituicao",
         "institution",
         "Instituição",
         "IDENTIDADE",
         Kind::Text,
         {},
         "Preenche os próximos projetos. Pode ser alterada em cada um.",
         60},
        {"departamento",
         "department",
         "Departamento",
         "IDENTIDADE",
         Kind::Text,
         {},
         "Preenche os próximos projetos. Pode ser alterado em cada um.",
         60},
        {"programa",
         "programme",
         "Curso",
         "IDENTIDADE",
         Kind::Text,
         {},
         "Curso ou programa de pós-graduação. Preenche os próximos projetos.",
         60},
        {"chave",
         "chave",
         "Chave",
         "ASSINATURA",
         Kind::Text,
         {},
         "A chave SSH que assina as cópias. Automática: a do Studium, ou a padrão.",
         48},
        {"editor",
         "editor",
         "Editor de texto",
         "EDIÇÃO",
         Kind::Text,
         {},
         "Exemplos: nvim, vim, emacs -nw. Em branco, vale o que for encontrado.",
         32},
        {"versoes",
         "versoes",
         "Registro de versões",
         "TRABALHO",
         Kind::Choice,
         {{"automatico", "automático"}, {"manual", "manual"}},
         "Automático: cada edição pelo Studium vira uma versão. Manual: só com F6.",
         16},
        {"consultas",
         "cache_metadados",
         "Consultas guardadas",
         "TRABALHO",
         Kind::Choice,
         {{"90", "90 dias"}, {"30", "30 dias"}, {"365", "1 ano"}},
         "Validade de uma consulta guardada de DOI, ISBN, PMID ou arXiv.",
         16},
        {"acesso-aberto",
         "cache_acesso_aberto",
         "Acesso aberto",
         "TRABALHO",
         Kind::Choice,
         {{"7", "7 dias"}, {"1", "1 dia"}, {"30", "30 dias"}},
         "Validade de uma consulta guardada ao Unpaywall (acesso aberto).",
         16},
        {"compactacao",
         "compactacao",
         "Compactação",
         "TRABALHO",
         Kind::Choice,
         {{"256", "256 objetos"}, {"1024", "1.024 objetos"}, {"manual", "manual"}},
         "Em segundo plano, com tantos objetos soltos. Manual: só com versao compacta.",
         16},
        {"historico",
         "historico_comandos",
         "Comandos guardados",
         "TRABALHO",
         Kind::Choice,
         {{"filtrado", "filtrado"}, {"desligado", "desligado"}},
         "Filtrado: guarda os comandos sem texto da pesquisa. Desligado: nenhum.",
         16},
        {"sessao",
         "sessao",
         "Ao abrir",
         "TRABALHO",
         Kind::Choice,
         {{"retoma", "retoma a última tela"}, {"inicio", "começa pelo início"}},
         "Retoma a tela e a linha em que se parou, se ainda existem; senão, o início.",
         22},
        {"semana",
         "semana",
         "Início da semana",
         "TRABALHO",
         Kind::Choice,
         {{"segunda", "segunda-feira"}, {"domingo", "domingo"}},
         "Primeira coluna do calendário. A numeração das semanas segue a ISO 8601.",
         16},
        {"retencao",
         "retencao",
         "Retenção da Memoria",
         "TRABALHO",
         Kind::Choice,
         {{"90", "90 %"}, {"85", "85 %"}, {"95", "95 %"}},
         "A chance de lembrar no dia da revisão: mais alta, revisões mais frequentes.",
         16},
        {"lapsos",
         "memoria_lapsos",
         "Lapsos da Memoria",
         "TRABALHO",
         Kind::Choice,
         {{"4", "4 lapsos"}, {"3", "3 lapsos"}, {"6", "6 lapsos"}, {"8", "8 lapsos"}},
         "Quantas vezes esquecido para que um cartão peça outra formulação.",
         16},
        {"lixeira",
         "lixeira",
         "Prazo da Lixeira",
         "ESPAÇO DE TRABALHO",
         Kind::Choice,
         {{"30", "30 dias"},
          {"7", "7 dias"},
          {"15", "15 dias"},
          {"60", "60 dias"},
          {"90", "90 dias"},
          {"manual", "até esvaziar"}},
         "Quanto tempo um projeto excluído fica na Lixeira antes de sumir de vez.",
         16},
        {"caderno",
         "caderno",
         "Folha da transcrição",
         "TRABALHO",
         Kind::Choice,
         {{"A4", "A4"}, {"B5", "B5"}},
         "A folha das sessões de transcrição (STU144), quando o texto não a escolhe.",
         16},
        {"rodape",
         "rodape",
         "Rodapé",
         "APRESENTAÇÃO",
         Kind::Choice,
         {{"funcao", "F1, F2, F3"}, {"letras", "letras"}},
         "Teclas mostradas no rodapé. As duas formas funcionam sempre.",
         16},
        {"cor",
         "cor",
         "Cores",
         "APRESENTAÇÃO",
         Kind::Choice,
         {{"auto", "automático"},
          {"24bit", "24 bits"},
          {"256", "256 cores"},
          {"16", "16 cores"},
          {"mono", "monocromático"}},
         "Automático reconhece o terminal. A variável NO_COLOR também é respeitada.",
         16},
        {"contraste",
         "contraste",
         "Contraste",
         "APRESENTAÇÃO",
         Kind::Choice,
         {{"normal", "normal"}, {"alto", "alto"}},
         "Alto: texto mais claro sobre fundo mais escuro; as cores dizem o mesmo.",
         16},
        {"fundo",
         "fundo",
         "Fundo",
         "APRESENTAÇÃO",
         Kind::Choice,
         {{"studium", "do Studium"}, {"terminal", "do terminal"}},
         "Do terminal: preserva a transparência e a cor de fundo que você já usa.",
         16},
        {"simbolos",
         "simbolos",
         "Símbolos",
         "APRESENTAÇÃO",
         Kind::Choice,
         {{"auto", "automático"}, {"ascii", "ASCII"}},
         "ASCII troca os sinais por letras, para terminais sem UTF-8 completo.",
         16},
        {"mouse",
         "mouse",
         "Mouse",
         "APRESENTAÇÃO",
         Kind::Toggle,
         {{"sim", "sim"}, {"não", "não"}},
         "Clique seleciona, a roda rola. Desligado, o mouse é só do terminal.",
         5},
    };
    return table;
}

const Setting* find(std::string_view name) {
    const std::string wanted = text::plain(name);
    for (const Setting& s : all())
        if (wanted == s.name || wanted == s.key || wanted == text::plain(s.label)) return &s;
    return nullptr;
}

std::string check(const Setting& s, std::string_view raw) {
    const std::string value = single_line(raw, s.label, 300, true);
    if (s.kind != Kind::Text) {
        // "95", "95 %" and "95%" are the same answer; so are "automático" and "automatico".
        const auto bare = [](std::string_view v) {
            std::string out;
            for (const char c : text::plain(v))
                if (c != ' ' && c != '%') out += c;
            return out;
        };
        const std::string plain = bare(value);
        for (const Option& o : s.options)
            if (plain == bare(o.value) || plain == bare(o.label)) return std::string(o.value);
        std::vector<std::string> accepted;
        for (const Option& o : s.options) accepted.emplace_back(o.value);
        throw Error(std::string(s.label) + ": use " + text::join(accepted, ", ") + ".");
    }
    if (s.key == "email" && !value.empty()) {
        const size_t at = value.find('@');
        if (at == std::string::npos || at == 0 || value.find('.', at) == std::string::npos ||
            value.find(' ') != std::string::npos || value.size() > 254)
            throw Error("E-mail: escreva um endereço completo, como nome@instituicao.br.");
    }
    if (s.key == "editor" && !value.empty()) Workspace::check_editor(value);
    if (s.key == "chave") {
        const std::string plain = text::plain(value);
        if (plain.empty() || plain == "automatica" || plain == "automatico") return "";
        if (plain == "nenhuma" || plain == "nenhum") return "nenhuma";
        const std::string path = files::expand(value);
        if (!assinatura::parse_public(text::trim(files::read(path + ".pub", 16384))) || !files::is_file(path))
            throw Error("Chave: não há uma chave SSH em " + files::shorten(path) + " (com o arquivo .pub ao lado).");
        return path;
    }
    return value;
}

std::string value(const Workspace& w, const Setting& s) {
    const std::string stored = w.setting(std::string(s.key));
    if (!stored.empty() || s.options.empty()) return stored;
    return std::string(s.options.front().value);
}

std::vector<Issue> review(const Workspace& w) {
    std::vector<Issue> out;
    Json c;
    try {
        c = w.config();
    } catch (const Error& e) {
        out.push_back({"",
                       std::string("A configuração não pôde ser usada: ") + e.what() +
                           " Valem os padrões, e a Lixeira não apaga nada até que ela seja corrigida.",
                       true});
        return out;
    }
    for (const auto& [key, stored] : c.members()) {
        if (key == "schema_version" || key == "created") continue;
        const Setting* s = nullptr;
        for (const Setting& candidate : all())
            if (candidate.key == key) s = &candidate;
        if (!s) {
            out.push_back({key, "\"" + text::printable(key) + "\": chave que esta versão não conhece; fica como está.",
                           false, true});
            continue;
        }
        const bool critical = s->key == "lixeira";
        const std::string fallback = s->options.empty() ? "" : std::string(s->options.front().value);
        const std::string after = critical           ? " A Lixeira não apaga nada até que seja corrigido."
                                  : fallback.empty() ? ""
                                                     : " Vale " + shown(*s, fallback) + " até ser corrigido.";
        if (stored.kind() != Json::Kind::String) {
            out.push_back(
                {key, std::string(s->label) + ": o valor deveria ser um texto entre aspas." + after, critical});
            continue;
        }
        try {
            const std::string accepted = check(*s, stored.text());
            if (s->kind != Kind::Text && accepted != stored.text())
                out.push_back({key,
                               std::string(s->label) + ": \"" + text::printable(stored.text()) +
                                   "\" está escrito de outro jeito; o Studium o lê como " + shown(*s, accepted) + ".",
                               false, true});
        } catch (const Error& e) {
            out.push_back(
                {key, std::string(e.what()) + " Está \"" + text::printable(stored.text()) + "\"." + after, critical});
        }
    }
    return out;
}

std::optional<std::string> trusted(const Workspace& w, const Setting& s) {
    Json c;
    try {
        c = w.config();
    } catch (const Error&) {
        return std::nullopt;
    }
    const Json* stored = c.find(s.key);
    if (!stored) return s.options.empty() ? std::string() : std::string(s.options.front().value);
    if (stored->kind() != Json::Kind::String) return std::nullopt;
    try {
        return check(s, stored->text());
    } catch (const Error&) {
        return std::nullopt;
    }
}

std::string notice(const Workspace& w) {
    if (!w.initialized()) return {};
    const auto issues = review(w);
    if (issues.empty()) return {};
    long serious = 0;
    for (const Issue& i : issues) serious += !i.info;
    if (serious == 0) return {};
    return "A configuração tem " + text::count(serious, "problema", "problemas") + ": studium config verifica";
}

std::string shown(const Setting& s, std::string_view stored) {
    for (const Option& o : s.options)
        if (o.value == stored) return std::string(o.label);
    return std::string(stored);
}

}  // namespace studium::settings
