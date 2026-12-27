// The protocol of an experiment as a structured text (INV-001), its variables and parameters (INV-003), the frozen
// versions of its criteria and analysis plan (INV-002), the environment it runs in (INV-005) and the evidence its
// hypotheses rest on (INV-012). Everything is written in the Org files of the project, by sections and lines the
// person can also write by hand; nothing here runs the person's code.
#include <algorithm>
#include "core/alteracao.hpp"
#include <map>
#include <set>

#include "base/files.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/bibliotheca.hpp"
#include "core/investigatio_interno.hpp"
#include "core/isolamento.hpp"
#include "core/notae.hpp"

namespace studium::investigatio {
namespace detail {
namespace {

struct SectionKind {
    std::string_view key, title, prompt;
    std::string_view aliases;  // other titles read as this section, separated by ';', plain
};
// In the order a new protocol has them.
const std::vector<SectionKind>& section_kinds() {
    static const std::vector<SectionKind> kinds = {
        {"pergunta", "Pergunta", "Que pergunta este estudo responde?", "pergunta de pesquisa"},
        {"objetivos", "Objetivos e hipóteses", "Os identificadores (O01, H01) e o que cada um afirma.",
         "objetivos;hipoteses"},
        {"delineamento", "Delineamento", "Tipo de estudo, unidades, comparação, aleatorização ou cegamento.", ""},
        {"variaveis", "Variáveis e parâmetros",
         "Uma tabela: variavel | valores | unidade | papel (independente, dependente, controle, fator).",
         "parametros e controles;parametros;variaveis"},
        {"amostra", "Unidade experimental e amostra", "O que se mede, quantas repetições e por quê.",
         "amostra;repeticoes"},
        {"ambiente", "Ambiente e instrumentação", "Equipamentos, versões, calibração, condições.",
         "instrumentacao;ambiente"},
        {"grupos", "Grupos e controles", "Grupos, condição de controle, linha de base.", "controles;grupos"},
        {"inclusao", "Critérios de inclusão e exclusão", "O que entra na análise e o que sai, decidido antes.",
         "criterios de inclusao;criterios de exclusao"},
        {"validade", "Fatores de confusão e ameaças à validade", "O que pode explicar o resultado além da hipótese.",
         "ameacas a validade;fatores de confusao"},
        {"procedimento", "Protocolo", "Os passos, na ordem em que se fazem.", "procedimento"},
        {"analise", "Plano de análise", "Métricas, testes, correções, como se tratam faltantes.",
         "analise;metodo analitico"},
        {"decisao", "Critérios de decisão",
         "O que corrobora, o que refuta, o que fica indeterminado, decidido antes de ver os resultados.",
         "criterios de aceitacao"},
        {"fontes", "Fontes teóricas", "Referências da Bibliotheca, como @chave.", "referencias;fundamentacao"},
        {"responsavel", "Responsável e prazos", "Quem conduz, quem revisa, as datas.", "responsavel;prazos"},
    };
    return kinds;
}
struct InvestigationKind {
    std::string_view key, label;
    std::vector<std::string_view> required;
    bool code;  // a new protocol of this kind comes with a script
};
const std::vector<InvestigationKind>& investigation_kinds() {
    static const std::vector<InvestigationKind> kinds = {
        {"bancada",
         "experimento de bancada",
         {"pergunta", "delineamento", "variaveis", "amostra", "ambiente", "grupos", "procedimento", "analise",
          "decisao"},
         true},
        {"simulacao",
         "simulação",
         {"pergunta", "delineamento", "variaveis", "amostra", "ambiente", "procedimento", "analise", "decisao"},
         true},
        {"secundaria",
         "análise de dados secundários",
         {"pergunta", "delineamento", "variaveis", "inclusao", "procedimento", "analise", "fontes"},
         true},
        {"replicacao",
         "replicação",
         {"pergunta", "fontes", "delineamento", "variaveis", "amostra", "procedimento", "analise", "decisao"},
         true},
        {"qualitativo",
         "estudo qualitativo",
         {"pergunta", "delineamento", "amostra", "inclusao", "procedimento", "analise", "validade"},
         false},
        {"teorico", "estudo teórico", {"pergunta", "objetivos", "fontes", "delineamento"}, false},
    };
    return kinds;
}

const SectionKind* section_of_title(std::string_view title) {
    const std::string t = text::plain(text::trim(title));
    for (const SectionKind& k : section_kinds()) {
        if (t == text::plain(k.title)) return &k;
        for (const std::string& alias : text::split(k.aliases, ';'))
            if (!alias.empty() && t == alias) return &k;
    }
    return nullptr;
}

// A line that says something: not empty, not an Org comment, not a drawer line.
bool content_line(std::string_view l) {
    const std::string t = text::trim(l);
    return !t.empty() && !text::starts_with(t, "#") && !(text::starts_with(t, ":") && t.back() == ':');
}

}  // namespace

std::vector<ProtocolSection> protocol_sections(const std::string& body) {
    std::vector<ProtocolSection> out;
    ProtocolSection* current = nullptr;
    int n = 0;
    for (const std::string& l : text::lines(body)) {
        ++n;
        if (text::starts_with(l, "* ")) {
            const SectionKind* k = section_of_title(l.substr(2));
            out.push_back({k ? std::string(k->key) : std::string(), text::trim(l.substr(2)), n, {}});
            current = &out.back();
            continue;
        }
        if (text::starts_with(l, "*")) {  // a subheading belongs to its section
            if (current) current->content += l + "\n";
            continue;
        }
        if (current && content_line(l)) current->content += l + "\n";
    }
    return out;
}

std::string section_text(const std::string& body, std::string_view key) {
    std::string out;
    for (const ProtocolSection& s : protocol_sections(body))
        if (s.key == key) out += s.content;
    return out;
}

std::string kind_key(std::string_view written) {
    const std::string k = text::plain(text::trim(written));
    if (k.empty()) return "bancada";
    for (const InvestigationKind& i : investigation_kinds())
        if (k == i.key || k == text::plain(i.label)) return std::string(i.key);
    return {};
}

std::string kind_label(std::string_view key) {
    for (const InvestigationKind& i : investigation_kinds())
        if (key == i.key) return std::string(i.label);
    return std::string(key);
}

bool kind_has_code(std::string_view key) {
    for (const InvestigationKind& i : investigation_kinds())
        if (key == i.key) return i.code;
    return true;
}

std::string kinds_list() {
    std::vector<std::string> names;
    for (const InvestigationKind& i : investigation_kinds()) names.emplace_back(i.key);
    return text::join(names, ", ");
}

std::string protocol_template(std::string_view kind, std::string_view initial) {
    std::set<std::string_view> wanted;
    for (const InvestigationKind& i : investigation_kinds())
        if (i.key == kind)
            for (std::string_view r : i.required) wanted.insert(r);
    std::string out;
    for (const SectionKind& s : section_kinds()) {
        // Every kind gets the sections it needs; the others are offered only to the kinds that use them.
        const bool always = s.key == "objetivos" || s.key == "responsavel" || s.key == "fontes";
        if (!wanted.count(s.key) && !always) continue;
        out += "* " + std::string(s.title) + "\n# " + std::string(s.prompt) + "\n";
        if (s.key == "procedimento" && !initial.empty()) out += std::string(initial) + "\n";
        if (s.key == "variaveis")
            out += "| variavel | valores | unidade | papel |\n|----------+---------+---------+-------|\n";
        out += "\n";
    }
    out += "* Diário de execução\n\n* Resumo dos resultados\n";
    return out;
}

std::vector<ProtocolCheck> check_protocol(const std::string& body, std::string_view kind) {
    std::vector<ProtocolCheck> out;
    const std::vector<ProtocolSection> sections = protocol_sections(body);
    const InvestigationKind* k = nullptr;
    for (const InvestigationKind& i : investigation_kinds())
        if (i.key == kind) k = &i;
    for (const SectionKind& s : section_kinds()) {
        const bool required = k && std::find(k->required.begin(), k->required.end(), s.key) != k->required.end();
        bool present = false, filled = false;
        for (const ProtocolSection& p : sections)
            if (p.key == s.key) {
                present = true;
                filled = filled || !p.content.empty();
            }
        // The variables table counts once it has a row besides its header.
        if (s.key == "variaveis" && filled) filled = !design_of(body).variables.empty();
        if (!required && !present) continue;
        out.push_back({std::string(s.key), std::string(s.title), required, present, filled});
    }
    return out;
}

namespace {
std::vector<std::string> cells_of(std::string_view line) {
    std::string t = text::trim(line);
    if (t.size() < 2 || t.front() != '|') return {};
    t = t.substr(1);
    if (!t.empty() && t.back() == '|') t.pop_back();
    std::vector<std::string> out;
    for (const std::string& c : text::split(t, '|')) out.push_back(text::trim(c));
    return out;
}
bool rule_line(std::string_view line) {
    const std::string t = text::trim(line);
    return text::starts_with(t, "|-") || text::starts_with(t, "|+");
}
std::string parameter_name(std::string_view written) {
    std::string out;
    for (char c : text::plain(text::trim(written))) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')
            out += c;
        else if (c == ' ' || c == '-')
            out += '_';
        else
            return {};
    }
    return out.size() <= 40 ? out : std::string();
}
}  // namespace

Design design_of(const std::string& body) {
    Design d;
    bool inside = false, header = false;
    std::map<std::string, size_t> col;
    int n = 0;
    for (const std::string& l : text::lines(body)) {
        ++n;
        const std::string t = text::trim(l);
        if (text::starts_with(text::fold(t), "#+exclui:")) {
            Design::Exclusion x{n, {}};
            for (const std::string& part : text::words(t.substr(9))) {
                const auto eq = part.find('=');
                if (eq == std::string::npos || eq == 0) {
                    d.problems.push_back("Linha " + std::to_string(n) + ": use #+EXCLUI: nome=valor nome=valor.");
                    x.pairs.clear();
                    break;
                }
                x.pairs.emplace_back(parameter_name(part.substr(0, eq)), part.substr(eq + 1));
            }
            if (!x.pairs.empty()) d.excluded.push_back(std::move(x));
            continue;
        }
        if (text::starts_with(l, "* ")) {
            const SectionKind* k = section_of_title(l.substr(2));
            inside = k && k->key == "variaveis";
            header = false;
            col.clear();
            continue;
        }
        if (!inside || rule_line(l)) continue;
        const std::vector<std::string> cells = cells_of(l);
        if (cells.empty()) continue;
        if (!header) {
            for (size_t i = 0; i < cells.size(); ++i) {
                const std::string h = text::plain(cells[i]);
                if (h == "variavel" || h == "parametro" || h == "nome") col["nome"] = i;
                if (h == "valores" || h == "valor") col["valores"] = i;
                if (h == "unidade") col["unidade"] = i;
                if (h == "papel" || h == "tipo") col["papel"] = i;
            }
            header = true;
            if (!col.count("nome"))
                d.problems.push_back("Linha " + std::to_string(n) +
                                     ": a tabela de variáveis precisa da coluna variavel.");
            continue;
        }
        if (!col.count("nome")) continue;
        const auto cell = [&](const char* key) {
            const auto it = col.find(key);
            return it == col.end() || it->second >= cells.size() ? std::string() : cells[it->second];
        };
        Variable v;
        v.line = n;
        v.written = cell("nome");
        v.name = parameter_name(v.written);
        if (v.written.empty()) continue;
        if (v.name.empty()) {
            d.problems.push_back("Linha " + std::to_string(n) + ": “" + v.written +
                                 "” não serve de nome de parâmetro (letras, números e _).");
            continue;
        }
        v.unit = cell("unidade");
        const std::string role = text::plain(cell("papel"));
        v.role = role.empty() ? "independente" : role;
        if (v.role != "independente" && v.role != "dependente" && v.role != "controle" && v.role != "fator") {
            d.problems.push_back("Linha " + std::to_string(n) + ": papel “" + cell("papel") +
                                 "”; use independente, dependente, controle ou fator.");
            continue;
        }
        for (const std::string& value : text::split(cell("valores"), ';'))
            if (const std::string x = text::trim(value); !x.empty()) v.values.push_back(x);
        if (std::any_of(d.variables.begin(), d.variables.end(), [&](const Variable& o) { return o.name == v.name; })) {
            d.problems.push_back("Linha " + std::to_string(n) + ": a variável " + v.name + " já foi declarada.");
            continue;
        }
        d.variables.push_back(std::move(v));
    }
    for (const Design::Exclusion& x : d.excluded)
        for (const auto& [name, value] : x.pairs)
            if (std::none_of(d.variables.begin(), d.variables.end(),
                             [&](const Variable& v) { return v.name == name && v.parameter(); }))
                d.problems.push_back("Linha " + std::to_string(x.line) + ": #+EXCLUI cita " +
                                     (name.empty() ? std::string("um nome inválido") : name) +
                                     ", que não é um parâmetro declarado.");
    return d;
}

std::vector<std::pair<std::string, std::string>> parse_assignments(std::string_view given) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string& part : text::split(given, ';')) {
        const std::string t = text::trim(part);
        if (t.empty()) continue;
        const auto eq = t.find('=');
        if (eq == std::string::npos || eq == 0)
            throw UsageError("Parâmetros: use nome=valor, separados por ponto e vírgula. Exemplo: \"taxa=500;nos=3\".");
        const std::string name = parameter_name(t.substr(0, eq));
        if (name.empty()) throw UsageError("Nome de parâmetro inválido: " + text::printable(t.substr(0, eq)) + ".");
        if (std::any_of(out.begin(), out.end(), [&](auto& x) { return x.first == name; }))
            throw UsageError("O parâmetro " + name + " aparece duas vezes.");
        out.emplace_back(name, text::trim(t.substr(eq + 1)));
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> parameters_for(const Design& d, std::string_view given) {
    if (!d.problems.empty()) throw Error("Variáveis do protocolo: " + d.problems.front());
    const auto chosen = parse_assignments(given);
    std::vector<std::string> declared;
    for (const Variable& v : d.variables)
        if (v.parameter()) declared.push_back(v.name);
    for (const auto& [name, value] : chosen) {
        const auto v = std::find_if(d.variables.begin(), d.variables.end(),
                                    [&](const Variable& x) { return x.name == name && x.parameter(); });
        if (v == d.variables.end())
            throw Error("Parâmetro não declarado no protocolo: " + name +
                        (declared.empty() ? ". O protocolo não declara parâmetros."
                                          : ". Declarados: " + text::join(declared, ", ") + "."));
        if (std::find(v->values.begin(), v->values.end(), value) == v->values.end())
            throw Error(name + "=" + value + " não está entre os valores do protocolo (" + text::join(v->values, "; ") +
                        "), na linha " + std::to_string(v->line) + ".");
    }
    std::vector<std::pair<std::string, std::string>> out;
    for (const Variable& v : d.variables) {
        if (!v.parameter()) continue;
        const auto given_value = std::find_if(chosen.begin(), chosen.end(), [&](auto& x) { return x.first == v.name; });
        if (given_value != chosen.end())
            out.emplace_back(v.name, given_value->second);
        else if (v.values.size() == 1)
            out.emplace_back(v.name, v.values.front());
        else
            throw Error(v.name + " tem " + std::to_string(v.values.size()) + " valores no protocolo (" +
                        text::join(v.values, "; ") + "): escolha um, --parametros \"" + v.name + "=" +
                        v.values.front() + "\".");
    }
    for (const Design::Exclusion& x : d.excluded) {
        const bool all = std::all_of(x.pairs.begin(), x.pairs.end(), [&](auto& pair) {
            return std::any_of(out.begin(), out.end(), [&](auto& o) { return o == pair; });
        });
        if (all) {
            std::vector<std::string> parts;
            for (const auto& [n, v] : x.pairs) parts.push_back(n + "=" + v);
            throw Error("A combinação " + text::join(parts, ", ") + " está excluída pelo protocolo (#+EXCLUI, linha " +
                        std::to_string(x.line) + ").");
        }
    }
    return out;
}

// --- Frozen versions of the protocol (INV-002) ---

namespace {
constexpr const char* kRegistry = "/preregistros/registro.json";

std::string registry_path(const Experiment& e) { return e.folder + kRegistry; }

Json read_registry(const Workspace& w, const std::string& p, const Experiment& e, files::Loaded* raw = nullptr) {
    const files::Loaded l = files::load_for_change(safe(w, p, registry_path(e)), 4u << 20);
    if (raw) *raw = l;
    if (l.missing())
        return Json::object()
            .set("formato", "studium-preregistro")
            .set("versao_formato", 1)
            .set("versoes", Json::array());
    Json j;
    try {
        j = Json::parse_strict(l.bytes);
    } catch (const Error& x) {
        throw Error(registry_path(e) + " não pôde ser lido: " + x.what() + ". Nada foi alterado.");
    }
    if (j.str("formato") != "studium-preregistro" || !j.find("versoes") ||
        j.find("versoes")->kind() != Json::Kind::Array)
        throw Error(registry_path(e) + " não é um registro de pré-registros. Nada foi alterado.");
    if (j.num("versao_formato", 0) > 1) throw Error(registry_path(e) + " é de um Studium mais novo.");
    return j;
}
}  // namespace

std::vector<Preregistration> preregistrations(const Workspace& w, const std::string& p, const Experiment& e) {
    std::vector<Preregistration> out;
    const Json j = read_registry(w, p, e);
    for (const Json& v : j.find("versoes")->items()) {
        Preregistration r;
        r.id = v.str("id");
        r.sha256 = v.str("sha256");
        r.at = v.str("em");
        r.author = v.str("autor");
        r.amends = v.str("de");
        r.reason = v.str("justificativa");
        r.moment = v.str("momento");
        r.file = e.folder + "/preregistros/" + r.id + ".org";
        const files::Loaded l = files::load(safe(w, p, r.file), 16u << 20);
        r.intact = l.ok() && sha256(l.bytes) == r.sha256;
        r.problem = l.missing() ? "o arquivo congelado não está mais lá"
                    : !l.ok()   ? "o arquivo congelado não pôde ser lido (" + l.reason() + ")"
                    : !r.intact ? "o arquivo congelado mudou depois de congelado"
                                : "";
        out.push_back(std::move(r));
    }
    return out;
}

Analysis analysis_of(const Workspace& w, const std::string& p, const Experiment& e, const std::string& protocol) {
    Analysis a;
    if (e.preregistration.empty()) {
        a.kind = "exploratória";
        a.reason = "sem pré-registro";
        return a;
    }
    a.preregistration = e.preregistration;
    std::vector<Preregistration> all;
    try {
        all = preregistrations(w, p, e);
    } catch (const Error& x) {
        a.kind = "exploratória";
        a.reason = x.what();
        return a;
    }
    const auto it = std::find_if(all.begin(), all.end(), [&](auto& r) { return r.id == e.preregistration; });
    if (it == all.end() || !it->intact) {
        a.kind = "exploratória";
        a.reason = it == all.end() ? "o pré-registro " + e.preregistration + " não está no registro"
                                   : "o pré-registro " + e.preregistration + ": " + it->problem;
        return a;
    }
    const files::Loaded frozen = files::load(safe(w, p, it->file), 16u << 20);
    const bool same = section_text(frozen.bytes, "analise") == section_text(protocol, "analise") &&
                      section_text(frozen.bytes, "decisao") == section_text(protocol, "decisao");
    if (!same) {
        a.kind = "exploratória";
        a.reason = "o plano de análise ou os critérios mudaram depois de " + it->id;
    } else if (text::starts_with(text::plain(it->moment), "depois")) {
        a.kind = "exploratória";
        a.reason = it->id + " é uma emenda feita depois de ver resultados";
    } else {
        a.kind = "confirmatória";
        a.reason = "segue " + it->id;
    }
    return a;
}

namespace {

Result freeze(Context& c, const Experiment& e, const std::string& reason, const std::string& moment) {
    const std::string p = c.need_project();
    const std::string path = safe(c.workspace, p, e.path);
    const files::Loaded protocol = files::load_for_change(path);
    if (protocol.missing()) throw Error("Protocolo ausente: " + e.path);
    if (const std::string kind = kind_key(e.kind); true) {
        for (const ProtocolCheck& s : check_protocol(protocol.bytes, kind.empty() ? "bancada" : kind))
            if ((s.key == "analise" || s.key == "decisao") && !s.filled)
                throw Error("Antes de congelar, escreva a seção “" + s.title + "” do protocolo: o pré-registro " +
                            "guarda o plano de análise e os critérios de decisão.");
    }
    files::Loaded registry_raw;
    Json registry = read_registry(c.workspace, p, e, &registry_raw);
    const Json& versions = *registry.find("versoes");
    std::string previous_sha;
    int n = 0;
    for (const Json& v : versions.items()) {
        n = std::max(n, id_number(v.str("id"), "p"));
        previous_sha = v.str("sha256");
    }
    const std::string id = numbered("p", n + 1);
    // What is frozen is the protocol as it is now, with the header that names the version in force.
    const std::string body = set_header(protocol.bytes, "PREREGISTRO", id + " " + iso_now());
    if (!previous_sha.empty()) {
        const files::Loaded last = files::load(
            safe(c.workspace, p, e.folder + "/preregistros/" + versions.items().back().str("id") + ".org"), 16u << 20);
        if (last.ok() && section_text(last.bytes, "analise") == section_text(body, "analise") &&
            section_text(last.bytes, "decisao") == section_text(body, "decisao") &&
            protocol_sections(last.bytes).size() == protocol_sections(body).size() && reason.empty())
            throw Error("O protocolo já está congelado em " + versions.items().back().str("id") +
                        " e o plano não mudou.");
    }
    const std::string frozen_rel = e.folder + "/preregistros/" + id + ".org";
    const std::string frozen = safe(c.workspace, p, frozen_rel);
    Json entry = Json::object()
                     .set("id", id)
                     .set("sha256", sha256(body))
                     .set("em", iso_now())
                     .set("autor", c.workspace.setting("author"));
    if (!reason.empty()) entry.set("de", versions.items().back().str("id")).set("justificativa", reason);
    if (!moment.empty()) entry.set("momento", moment);
    Json list = versions;
    list.push(entry);
    registry.set("versoes", list);
    files::make_directories(files::parent(frozen));
    Transaction tx("Investigatio: pré-registro " + id + " de " + e.id, p);
    tx.write(frozen, body, files::load_for_change(frozen, 16u << 20), 0444);
    tx.write(safe(c.workspace, p, registry_path(e)), registry.dump() + "\n", registry_raw);
    tx.write(path, body, protocol);
    tx.commit();
    record_change(c, "Investigatio: " + std::string(reason.empty() ? "pré-registro " : "emenda ") + id + " de " + e.id,
                  {e.path, frozen_rel, registry_path(e)});
    return changed(reason.empty() ? "Protocolo congelado: " + id +
                                        ". O plano de análise e os critérios de decisão desta versão valem para as "
                                        "próximas execuções."
                                  : "Emenda registrada: " + id + ", com a justificativa.");
}

// The names a requirements file asks for, as importlib.metadata knows them.
std::vector<std::string> requirement_names(const std::string& raw) {
    std::vector<std::string> out;
    for (std::string l : text::lines(raw)) {
        if (const auto hash = l.find('#'); hash != std::string::npos) l = l.substr(0, hash);
        l = text::trim(l);
        if (l.empty() || l.front() == '-') continue;
        std::string name;
        for (char ch : l) {
            if (std::string_view("<>=!~;[ @").find(ch) != std::string_view::npos) break;
            name += ch;
        }
        std::string normal;
        for (char ch : name) {
            const char low = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if ((low >= 'a' && low <= 'z') || (low >= '0' && low <= '9') || low == '-' || low == '.' || low == '_')
                normal += low == '_' ? '-' : low;
        }
        if (!normal.empty() && out.size() < 200 && std::find(out.begin(), out.end(), normal) == out.end())
            out.push_back(normal);
    }
    return out;
}

constexpr std::string_view kProbe = R"PY(import json, sys
out = {"versao": sys.version.split()[0], "executavel": sys.executable, "venv": sys.prefix != sys.base_prefix}
try:
    import importlib.metadata as m
except Exception:
    m = None
pacotes = {}
for name in sys.argv[1:]:
    try:
        pacotes[name] = m.version(name) if m else None
    except Exception:
        pacotes[name] = None
out["pacotes"] = pacotes
try:
    import nbconvert
    out["nbconvert"] = nbconvert.__version__
except Exception:
    out["nbconvert"] = None
print(json.dumps(out))
)PY";

Result environment_check(Context& c, const Arguments& a) {
    const std::string p = c.need_project();
    const Experiment e = get(c.workspace, p, a.word(0));
    Result r;
    r.heads = {"Item", "Situação"};
    r.json = Json::object().set("experimento", e.id);
    bool problem = false;
    const auto row = [&](const std::string& item, const std::string& state, bool bad = false) {
        r.rows.push_back({item, state});
        problem = problem || bad;
    };
    const std::string declared = e.environment.empty() ? "python3" : e.environment;
    const std::string program = process::which(declared);
    row("Interpretador declarado", declared);
    if (program.empty()) {
        row("Interpretador", "não encontrado neste computador", true);
        r.message = "O interpretador " + declared + " não foi encontrado. Ajuste #+AMBIENTE no protocolo.";
        r.status = 1;
        return r;
    }
    row("Interpretador", home_relative(program));
    // Dependencies the experiment declares, among its own files.
    std::vector<std::string> inputs, names, declared_files;
    const std::string folder = safe(c.workspace, p, e.folder);
    if (files::is_directory(folder)) collect_inputs(folder, "", inputs);
    for (const std::string& rel : inputs) {
        const std::string name = files::name(rel);
        if (name == "requirements.txt" || (text::starts_with(name, "requirements") && text::ends_with(name, ".txt"))) {
            const files::Loaded l = files::load_beneath(folder, rel, 1u << 20);
            if (l.ok())
                for (const std::string& n : requirement_names(l.bytes))
                    if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
            declared_files.push_back(rel);
        } else if (name == "environment.yml" || name == "environment.yaml" || name == "pyproject.toml" ||
                   name == "Pipfile.lock" || name == "poetry.lock" || name == "uv.lock" || name == "conda-lock.yml")
            declared_files.push_back(rel);
    }
    row("Dependências declaradas",
        declared_files.empty() ? "nenhum arquivo (requirements.txt, pyproject.toml...)"
                               : text::join(declared_files, ", "),
        false);
    // The interpreter is asked about itself and its packages: inside the isolation when it works here; outside it
    // only when the person asks, in a project that came from someone else.
    const bool isolated = isolamento::missing().empty();
    if (!isolated && received(c.workspace, p) && !a.has("confirmar")) {
        r.message = "Este projeto veio de uma cópia, e o isolamento não está disponível aqui: consultar o "
                    "interpretador o executaria com as suas permissões. Para consultar assim mesmo: "
                    "investigatio ambiente confere " +
                    e.id + " --confirmar";
        r.status = 1;
        return r;
    }
    std::vector<std::string> argv = {program, "-I", "-c", std::string(kProbe)};
    argv.insert(argv.end(), names.begin(), names.end());
    process::Output out;
    try {
        const files::Temporary area;
        isolamento::Job job;
        job.argv = argv;
        job.work = area.path();
        job.limits.wall = std::chrono::seconds(60);
        if (!text::starts_with(program, "/usr/")) job.read_only.push_back(files::parent(files::parent(program)));
        if (files::is_directory(files::join(files::home(), ".local/lib")))
            job.read_only.push_back(files::join(files::home(), ".local/lib"));
        out = isolated ? isolamento::run(job) : isolamento::run_local(job);
    } catch (const Error& x) {
        row("Consulta ao interpretador", x.what(), true);
        r.status = 1;
        r.message = "Não foi possível consultar o interpretador.";
        return r;
    }
    Json probe;
    try {
        probe = Json::parse_strict(text::trim(out.out));
    } catch (const Error&) {
        row("Consulta ao interpretador", "sem resposta legível (" + text::clip(text::printable(out.err), 80) + ")",
            true);
        r.status = 1;
        r.message = "O interpretador não respondeu como o Python 3 responde.";
        return r;
    }
    row("Versão", "Python " + probe.str("versao"));
    row("Ambiente virtual", probe.flag("venv") ? "sim" : "não (o Python do sistema ou do usuário)");
    int missing = 0;
    if (const Json* pk = probe.find("pacotes"); pk && pk->is_object())
        for (const auto& [name, version] : pk->members()) {
            const bool absent = version.kind() != Json::Kind::String;
            row("Pacote " + name, absent ? "falta" : version.text(), absent);
            missing += absent;
        }
    if (files::extension(e.entry) == ".ipynb") {
        const bool nb = probe.find("nbconvert") && probe.find("nbconvert")->kind() == Json::Kind::String;
        row("Jupyter nbconvert", nb ? probe.str("nbconvert") : "falta: o notebook não roda sem ele", !nb);
    }
    row("Rede durante a execução", isolated ? "cortada (execução isolada)" : "a do computador (perfil local)");
    r.json.set("interpretador", home_relative(program))
        .set("versao", probe.str("versao"))
        .set("ambiente_virtual", probe.flag("venv"))
        .set("faltam", missing);
    r.status = problem ? 1 : 0;
    r.findings = problem;
    r.message = problem ? (missing ? text::count(missing, "pacote declarado falta", "pacotes declarados faltam") +
                                         " no ambiente; nada foi instalado. Instale-os no ambiente do experimento."
                                   : "O ambiente tem pendências.")
                        : "O ambiente tem o que o experimento declara.";
    return r;
}

// :EVIDENCIAS: of a hypothesis or objective: "@chave" for a reference, "nota:<id>" for a note.
Result evidence(Context& c, const Arguments& a) {
    const std::string p = c.need_project(), id = text::upper(a.word(0)), what = text::trim(a.word(1));
    const bool remove = a.has("remove");
    if (what.empty() || what.find(';') != std::string::npos || text::has_control(what))
        throw UsageError("Evidência: @chave da Bibliotheca ou nota:<id> do Notae.");
    if (!remove) {
        if (text::starts_with(what, "@")) {
            const bib::Record r = bib::get(c.workspace, p, what.substr(1));
            if (r.retired()) throw Error("A referência " + r.key + " está retirada.");
        } else if (text::starts_with(what, "nota:"))
            notae::get(c.workspace, p, what.substr(5));
        else
            throw UsageError("Evidência: @chave da Bibliotheca ou nota:<id> do Notae.");
    }
    const std::string file = safe(c.workspace, p, hypotheses_file);
    const files::Loaded before = files::load_for_change(file);
    if (before.missing()) throw Error("Nenhuma hipótese registrada.");
    std::string raw = before.bytes;
    const size_t start = raw.find("* " + id + " ") == 0 ? 0 : raw.find("\n* " + id + " ");
    if (start == std::string::npos) throw Error("Hipótese ou objetivo não encontrado: " + id + ".");
    const size_t head = start == 0 ? 0 : start + 1;
    size_t end = raw.find("\n* ", head + 1);
    if (end == std::string::npos) end = raw.size();
    const size_t drawer = raw.find("\n:END:", head);
    if (drawer == std::string::npos || drawer > end) throw Error(id + " não tem a gaveta :PROPERTIES:.");
    const size_t prop = raw.find("\n:EVIDENCIAS:", head);
    std::vector<std::string> items;
    if (prop != std::string::npos && prop < drawer) {
        const size_t line_end = raw.find('\n', prop + 1);
        for (const std::string& x : text::split(raw.substr(prop + 13, line_end - prop - 13), ';'))
            if (!text::trim(x).empty()) items.push_back(text::trim(x));
        raw.erase(prop, line_end - prop);
    }
    const auto at = std::find(items.begin(), items.end(), what);
    if (remove) {
        if (at == items.end()) throw Error(what + " não está entre as evidências de " + id + ".");
        items.erase(at);
    } else {
        if (at != items.end()) throw Error(what + " já está entre as evidências de " + id + ".");
        items.push_back(what);
    }
    if (!items.empty()) {
        const size_t close = raw.find("\n:END:", head);
        raw.insert(close, "\n:EVIDENCIAS: " + text::join(items, "; "));
    }
    files::replace(file, raw, before);
    record_change(c, "Investigatio: evidência de " + id, {std::string(hypotheses_file)});
    return changed(remove ? "Evidência retirada de " + id + "." : "Evidência registrada em " + id + ".");
}

}  // namespace

std::string home_relative(const std::string& path) {
    const std::string home = files::home();
    if (!home.empty() && home != "/" && text::starts_with(path, home + "/")) return "~" + path.substr(home.size());
    return path;
}

std::vector<Command> protocol_commands() {
    return {
        {"investigatio protocolo confere",
         "",
         "<id>",
         "Diz que seções o protocolo tem, conforme o tipo de investigação",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string p = c.need_project();
             const Experiment e = get(c.workspace, p, a.word(0));
             const std::string kind = kind_key(e.kind);
             if (kind.empty())
                 throw Error("Tipo de investigação desconhecido: " + e.kind + ". Use: " + kinds_list() + ".");
             const std::string body = read(safe(c.workspace, p, e.path));
             Result r;
             r.heads = {"Seção", "Situação"};
             r.json = Json::array();
             int missing = 0;
             for (const ProtocolCheck& s : check_protocol(body, kind)) {
                 const std::string state = !s.present  ? "falta"
                                           : !s.filled ? (s.required ? "vazia" : "vazia, opcional")
                                                       : "escrita";
                 missing += s.required && !s.filled;
                 r.rows.push_back({s.title, state});
                 r.json.push(Json::object()
                                 .set("secao", s.key)
                                 .set("titulo", s.title)
                                 .set("exigida", s.required)
                                 .set("escrita", s.filled));
             }
             const Design d = design_of(body);
             for (const std::string& problem : d.problems) r.rows.push_back({"Variáveis e parâmetros", problem});
             r.message = kind_label(kind) + ": " +
                         (missing ? text::count(missing, "seção exigida está vazia ou falta",
                                                "seções exigidas estão vazias ou faltam")
                                  : std::string("as seções exigidas estão escritas")) +
                         (d.problems.empty() ? "." : "; a tabela de variáveis tem problemas.");
             r.status = missing || !d.problems.empty() ? 1 : 0;
             r.findings = r.status != 0;
             return r;
         }},
        {"investigatio protocolo congela",
         "investigatio protocolo preregistra",
         "<id>",
         "Congela o plano de análise e os critérios de decisão antes dos resultados",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Experiment e = get(c.workspace, c.need_project(), a.word(0));
             return freeze(c, e, "", "");
         }},
        {"investigatio protocolo emenda",
         "",
         "<id> <justificativa>",
         "Registra uma mudança de método depois do pré-registro, com a justificativa",
         {{"momento", "", "<antes|depois>", "antes ou depois de ver resultados (obrigatório)"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string p = c.need_project();
             const Experiment e = get(c.workspace, p, a.word(0));
             if (e.preregistration.empty())
                 throw Error(e.id + " ainda não foi congelado: investigatio protocolo congela " + e.id);
             const std::string moment = text::plain(a.get("momento"));
             if (moment != "antes" && moment != "depois")
                 throw UsageError("Diga quando a mudança foi decidida: --momento antes (de ver resultados) ou "
                                  "--momento depois.");
             std::string reason =
                 clean(text::join(std::vector<std::string>(a.words.begin() + 1, a.words.end()), " "), "Justificativa");
             return freeze(c, e, reason, moment == "antes" ? "antes dos resultados" : "depois dos resultados");
         }},
        {"investigatio protocolo historico",
         "",
         "<id>",
         "Lista as versões congeladas do protocolo e as emendas",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string p = c.need_project();
             const Experiment e = get(c.workspace, p, a.word(0));
             Result r;
             r.heads = {"Versão", "Em", "Autoria", "Momento", "Justificativa", "Situação"};
             r.json = Json::array();
             for (const Preregistration& x : preregistrations(c.workspace, p, e)) {
                 r.rows.push_back({x.id, x.at.substr(0, 16), x.author, x.moment, x.reason,
                                   x.intact ? (x.id == e.preregistration ? "em vigor" : "íntegra") : x.problem});
                 r.json.push(Json::object()
                                 .set("id", x.id)
                                 .set("em", x.at)
                                 .set("autor", x.author)
                                 .set("de", x.amends)
                                 .set("momento", x.moment)
                                 .set("justificativa", x.reason)
                                 .set("sha256", x.sha256)
                                 .set("integra", x.intact));
                 if (!x.intact) {
                     r.status = 1;
                     r.findings = true;
                 }
             }
             r.message = r.rows.empty() ? e.id + " não tem pré-registro." : "";
             return r;
         }},
        {"investigatio ambiente confere",
         "",
         "<id>",
         "Confere o interpretador e as dependências declaradas, sem instalar nada e sem rede",
         {{"confirmar", "", "", "consulta o interpretador fora do isolamento, num projeto que veio de uma cópia"}},
         Scope::Everywhere,
         environment_check},
        {"investigatio hipotese evidencia",
         "",
         "<id> <evidência>",
         "Liga uma hipótese ou objetivo a uma referência (@chave) ou nota (nota:<id>)",
         {{"remove", "", "", "retira o vínculo"}},
         Scope::Everywhere,
         evidence},
    };
}

}  // namespace detail

std::vector<std::string> evidences_of(const Workspace& w, const std::string& p, const std::string& id) {
    std::vector<std::string> out;
    const files::Loaded l = files::load(detail::safe(w, p, detail::hypotheses_file));
    if (!l.ok()) return out;
    bool inside = false;
    for (const std::string& line : text::lines(l.bytes)) {
        if (text::starts_with(line, "* ")) inside = text::starts_with(line, "* " + id + " ");
        if (inside && text::starts_with(line, ":EVIDENCIAS:"))
            for (const std::string& x : text::split(line.substr(12), ';'))
                if (!text::trim(x).empty()) out.push_back(text::trim(x));
    }
    return out;
}

}  // namespace studium::investigatio
