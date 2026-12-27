#include "core/credito.hpp"
#include "core/alteracao.hpp"

#include <algorithm>
#include <optional>

#include "base/error.hpp"
#include "base/text.hpp"

namespace studium::credito {

namespace {

constexpr std::string_view kGiven = "papel", kTaken = "papel retirado";

// Lower case, without accents, letters and digits only: "Escrita – revisão & edição" and "writing-review-editing"
// meet, as do "Análise" and "analise".
std::string fold(std::string_view s) {
    std::string out;
    for (const char c : text::plain(s))
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    return out;
}

std::vector<std::string> forms(const Role& r) {
    std::vector<std::string> out = {fold(r.key), fold(r.label), fold(r.english), fold(r.id)};
    for (const std::string_view a : r.aliases) out.push_back(fold(a));
    return out;
}

size_t rank(const Role* r) { return static_cast<size_t>(r - roles().data()); }

void in_order(std::vector<const Role*>& list) {
    std::sort(list.begin(), list.end(), [](const Role* a, const Role* b) { return rank(a) < rank(b); });
}

std::vector<std::string> labels(const std::vector<const Role*>& list, bool english = false) {
    std::vector<std::string> out;
    for (const Role* r : list) out.emplace_back(english ? r->english : r->label);
    return out;
}

// "a, b e c", as a person says a list.
std::string spoken(const std::vector<std::string>& parts) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i == 0 ? "" : i + 1 == parts.size() ? " e " : ", ") + parts[i];
    return out;
}

// "Supervisão (supervision): Heitor Valadares": the label for whoever reads the record, the identifier for
// whoever reads it back.
std::string detail(const Role& r, const std::string& person) {
    return std::string(r.label) + " (" + std::string(r.id) + "): " + person;
}

struct Read {
    const Role* role;
    std::string person;
};

std::optional<Read> read_event(const origem::Event& e) {
    if (e.kind != kGiven && e.kind != kTaken) return std::nullopt;
    const size_t mark = e.detail.find("): ");
    if (mark == std::string::npos) return std::nullopt;
    const size_t open = e.detail.rfind(" (", mark);
    if (open == std::string::npos) return std::nullopt;
    const Role* r = by_id(std::string_view(e.detail).substr(open + 2, mark - open - 2));
    std::string person = text::trim(e.detail.substr(mark + 3));
    if (!r || person.empty()) return std::nullopt;
    return Read{r, std::move(person)};
}

// `needle` as whole words of `hay`: "heitor" in "prof. dr. heitor valadares".
bool has_words(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return false;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) {
        const bool starts = at == 0 || hay[at - 1] == ' ';
        const bool ends = at + needle.size() == hay.size() || hay[at + needle.size()] == ' ';
        if (starts && ends) return true;
    }
    return false;
}

// The person a typed name means, among the authorship and the collaborators already recorded: the whole name, or a
// part that only one of them has ("Heitor" for "Prof. Dr. Heitor Valadares"). A part that several have is asked.
std::optional<std::string> known_person(const std::vector<std::string>& known, const std::string& typed) {
    const std::string t = text::plain(text::trim(typed));
    if (t.empty()) return std::nullopt;
    for (const std::string& k : known)
        if (text::plain(k) == t) return k;
    std::vector<std::string> partial;
    for (const std::string& k : known)
        if (has_words(text::plain(k), t)) partial.push_back(k);
    if (partial.size() > 1) throw Error(text::trim(typed) + ": " + text::join(partial, " ou ") + "?");
    if (partial.size() == 1) return partial.front();
    return std::nullopt;
}

std::string joined(const std::vector<std::string>& w, size_t from, size_t to) {
    return text::join(std::vector<std::string>(w.begin() + static_cast<long>(from), w.begin() + static_cast<long>(to)),
                      " ");
}

// The words of `projeto papel`: the person, then the roles. A quoted name is the person. Unquoted, either the
// longest beginning that names someone known, when all that follows are roles, or the words at the end that are
// roles, with the person before them: "Heitor revisao", "Ana Lima recursos --colaborador".
struct Request {
    std::string person;
    bool known = false;
    std::vector<std::string> roles;
};

Request request(const std::vector<std::string>& w, const std::vector<std::string>& known, bool outside) {
    if (w.front().find(' ') != std::string::npos) {
        const std::optional<std::string> p = known_person(known, w.front());
        return {p ? *p : text::trim(w.front()), p.has_value(), {w.begin() + 1, w.end()}};
    }
    const auto roles_all = [](const std::vector<std::string>& words) {
        return std::all_of(words.begin(), words.end(), [](const std::string& s) { return !matches(s).empty(); });
    };
    std::optional<Request> by_name;
    for (size_t n = w.size(); n > 0 && !by_name; --n)
        if (const std::optional<std::string> p = known_person(known, joined(w, 0, n)))
            by_name = Request{*p, true, {w.begin() + static_cast<long>(n), w.end()}};
    if (by_name && roles_all(by_name->roles)) return *by_name;
    size_t first = w.size();
    while (first > 1 && !matches(w[first - 1]).empty()) --first;
    Request by_roles{joined(w, 0, first), false, {w.begin() + static_cast<long>(first), w.end()}};
    if (const std::optional<std::string> p = known_person(known, by_roles.person)) {
        by_roles.person = *p;
        by_roles.known = true;
    }
    if (!by_roles.roles.empty() && (by_roles.known || outside)) return by_roles;
    return by_name ? *by_name : by_roles;
}

std::vector<const Role*> roles_of(const origem::Origin& o, const std::string& person) {
    for (const Contribution& k : contributions(o))
        if (k.person == person) return k.roles;
    return {};
}

Result said(std::string message) {
    Result r;
    r.message = std::move(message);
    return r;
}

Result change(Context& c, const Arguments& a) {
    const std::string id = c.need_project();
    const bool taking = a.has("retira"), only = a.has("apenas");
    if (taking && only) throw Error("Use --retira ou --apenas, não os dois.");
    // The person, then the roles. A quoted name is the person; unquoted, the words at the end that are roles are
    // the roles, and the first word is always the person: projeto papel Heitor Valadares supervisao.
    if (a.words.empty()) throw Error("De quem são os papéis? projeto papel <pessoa> <papel>…");
    // The record as it is, or as it would be for a project that has none yet: nothing is written before the
    // request is understood and changes something.
    const origem::Origin o = origem::read(c.workspace, id);
    std::vector<std::string> known;
    for (const Contribution& k : contributions(o)) known.push_back(k.person);
    const bool outside = a.has("colaborador");
    const Request q = request(a.words, known, outside);
    std::vector<const Role*> listed;
    for (const std::string& word : q.roles) {
        const std::vector<const Role*> m = matches(word);
        if (m.empty()) throw Error(word + " não é um papel do CRediT. Os 14: projeto papeis --lista");
        if (m.size() > 1) {
            std::vector<std::string> options;
            for (const Role* r : m) options.push_back(std::string(r->label) + " (" + std::string(r->key) + ")");
            throw Error(word + ": " + text::join(options, " ou ") + "?");
        }
        if (std::find(listed.begin(), listed.end(), m.front()) == listed.end()) listed.push_back(m.front());
    }
    if (!q.known && !outside)
        throw Error(q.person +
                    " não está na autoria nem na coautoria do projeto. Coautoria: projeto coautoria <nome>; quem "
                    "colaborou sem autoria: --colaborador");
    const std::string person = q.known ? q.person : single_line(q.person, "Pessoa", 160);
    if (listed.empty() && !only)
        throw Error("Faltam os papéis: projeto papel <pessoa> <papel>…; os 14: projeto papeis --lista");
    const std::vector<const Role*> now = roles_of(o, person);
    const auto has = [](const std::vector<const Role*>& list, const Role* r) {
        return std::find(list.begin(), list.end(), r) != list.end();
    };
    std::vector<const Role*> given, taken;
    for (const Role* r : listed) {
        if (!taking && !has(now, r)) given.push_back(r);
        if (taking && has(now, r)) taken.push_back(r);
    }
    if (only)
        for (const Role* r : now)
            if (!has(listed, r)) taken.push_back(r);
    in_order(given);
    in_order(taken);
    if (given.empty() && taken.empty())
        return said("Nada mudou: " + person + (taking ? " não tinha esses papéis." : " já tinha esses papéis."));
    std::vector<origem::Event> events;
    for (const Role* r : given) events.push_back({std::string(kGiven), {}, {}, detail(*r, person)});
    for (const Role* r : taken) events.push_back({std::string(kTaken), {}, {}, detail(*r, person)});
    origem::append(c.workspace, id, std::move(events));
    std::vector<std::string> parts;
    if (!given.empty()) parts.push_back("com " + spoken(labels(given)));
    if (!taken.empty()) parts.push_back("sem " + spoken(labels(taken)));
    record_change(c, "Papéis CRediT de " + person + ": " + text::join(parts, "; "),
                  {std::string(origem::kFile), "project.json"});
    const std::vector<const Role*> then = roles_of(origem::read(c.workspace, id), person);
    Result r = said(then.empty() ? person + " fica sem papéis registrados."
                                 : "Papéis de " + person + ": " + spoken(labels(then)) + ".");
    r.changed = true;
    Json ids = Json::array();
    for (const Role* x : then) ids.push(x->id);
    r.json = Json::object().set("pessoa", person).set("papeis", std::move(ids));
    return r;
}

Result show(Context& c, const Arguments& a) {
    Result r;
    if (a.has("lista")) {
        r.heads = {"Papel", "Escreva", "Em inglês", "O que é"};
        r.json = Json::array();
        for (const Role& x : roles()) {
            r.rows.push_back(
                {std::string(x.label), std::string(x.key), std::string(x.english), std::string(x.definition)});
            r.json.push(Json::object()
                            .set("id", x.id)
                            .set("chave", x.key)
                            .set("rotulo", x.label)
                            .set("label", x.english)
                            .set("url", url(x)));
        }
        r.message = "A taxonomia CRediT tem 14 papéis: uma pessoa pode ter vários, e um papel, várias pessoas.";
        return r;
    }
    const std::string id = c.need_project();
    const origem::Origin o = origem::read(c.workspace, id);
    if (a.has("declaracao") || a.has("ingles")) {
        const std::string text = statement(o, a.has("ingles"));
        if (text.empty())
            return said("Nenhum papel registrado, e não há declaração a fazer. Para registrar: projeto papel <pessoa> "
                        "<papel>…");
        r.text = text + "\n";
        r.json = Json::object().set("declaracao", text);
        return r;
    }
    r.heads = {"Pessoa", "Na autoria", "Papéis"};
    r.json = Json::array();
    for (const Contribution& k : contributions(o)) {
        Json ids = Json::array();
        for (const Role* x : k.roles) ids.push(x->id);
        r.rows.push_back({k.person, std::string(standing_label(k.standing)),
                          k.roles.empty() ? "—" : text::join(labels(k.roles), ", ")});
        r.json.push(Json::object()
                        .set("pessoa", k.person)
                        .set("autoria", standing_label(k.standing))
                        .set("papeis", std::move(ids)));
    }
    if (!any(o))
        r.message = "Nenhum papel registrado. É opcional: projeto papel <pessoa> <papel>…; os 14 papéis: projeto "
                    "papeis --lista.";
    r.open = id + "/contribuicoes";
    return r;
}

}  // namespace

const std::vector<Role>& roles() {
    // The Portuguese names are those of the translation that CRediT itself lists (version 1.0.0), with Software
    // for "Software/programas de computador". The definitions say each role in a line.
    static const std::vector<Role> all = {
        {"conceptualization",
         "conceitualizacao",
         "Conceitualização",
         "Conceptualization",
         "Ideias; formular ou fazer evoluir os objetivos gerais da pesquisa.",
         "IDEIA E MÉTODO",
         {"conceituacao"}},
        {"data-curation",
         "curadoria",
         "Curadoria de dados",
         "Data curation",
         "Anotar, limpar e manter os dados, e o código que os interpreta.",
         "PESQUISA",
         {}},
        {"formal-analysis",
         "analise",
         "Análise formal",
         "Formal analysis",
         "Aplicar estatística, matemática ou computação aos dados.",
         "PESQUISA",
         {}},
        {"funding-acquisition",
         "financiamento",
         "Aquisição de financiamento",
         "Funding acquisition",
         "Obter o apoio financeiro do projeto que levou à publicação.",
         "COORDENAÇÃO",
         {"obtencao"}},
        {"investigation",
         "investigacao",
         "Investigação",
         "Investigation",
         "Conduzir a pesquisa: fazer os experimentos, coletar dados e evidências.",
         "PESQUISA",
         {}},
        {"methodology",
         "metodologia",
         "Metodologia",
         "Methodology",
         "Desenvolver ou desenhar o método; criar modelos.",
         "IDEIA E MÉTODO",
         {}},
        {"project-administration",
         "administracao",
         "Administração do projeto",
         "Project administration",
         "Gerir e coordenar o planejamento e a execução da pesquisa.",
         "COORDENAÇÃO",
         {"gestao"}},
        {"resources",
         "recursos",
         "Recursos",
         "Resources",
         "Fornecer materiais, amostras, instrumentos, computação ou ferramentas.",
         "PESQUISA",
         {}},
        {"software",
         "software",
         "Software",
         "Software",
         "Programar e desenvolver software; implementar e testar o código.",
         "PESQUISA",
         {"programas"}},
        {"supervision",
         "supervisao",
         "Supervisão",
         "Supervision",
         "Supervisionar e liderar a pesquisa, incluindo a orientação.",
         "COORDENAÇÃO",
         {"orientacao"}},
        {"validation",
         "validacao",
         "Validação",
         "Validation",
         "Verificar se os resultados e os experimentos se reproduzem.",
         "PESQUISA",
         {}},
        {"visualization",
         "visualizacao",
         "Visualização",
         "Visualization",
         "Preparar e apresentar os dados em figuras e visualizações.",
         "PESQUISA",
         {}},
        {"writing-original-draft",
         "esboco",
         "Escrita – esboço original",
         "Writing – original draft",
         "Escrever o primeiro texto, incluindo traduções substanciais.",
         "ESCRITA",
         {"rascunho", "redacao"}},
        {"writing-review-editing",
         "revisao",
         "Escrita – revisão e edição",
         "Writing – review & editing",
         "Revisar criticamente, comentar ou editar, antes ou depois de publicar.",
         "ESCRITA",
         {"edicao"}},
    };
    return all;
}

const Role* by_id(std::string_view id) {
    for (const Role& r : roles())
        if (r.id == id) return &r;
    return nullptr;
}

std::vector<const Role*> matches(std::string_view typed) {
    const std::string t = fold(typed);
    std::vector<const Role*> out;
    if (t.empty()) return out;
    for (const Role& r : roles())
        for (const std::string& f : forms(r))
            if (f == t) return {&r};
    if (t.size() < 4) return out;
    for (const Role& r : roles())
        for (const std::string& f : forms(r))
            if (text::starts_with(f, t)) {
                out.push_back(&r);
                break;
            }
    return out;
}

std::string url(const Role& r) { return "https://credit.niso.org/contributor-roles/" + std::string(r.id) + "/"; }

std::string_view standing_label(Standing s) {
    switch (s) {
        case Standing::Original: return "autoria original";
        case Standing::Coauthor: return "coautoria";
        case Standing::Collaborator: return "colaboração";
    }
    return {};
}

std::vector<Contribution> contributions(const origem::Origin& o) {
    std::vector<Contribution> people;
    const auto find = [&](const std::string& person) -> Contribution* {
        for (Contribution& k : people)
            if (text::plain(k.person) == text::plain(person)) return &k;
        return nullptr;
    };
    for (const std::string& a : o.authors)
        if (!find(a)) people.push_back({a, Standing::Original, {}});
    for (const origem::Coauthor& c : o.coauthors)
        if (!find(c.name)) people.push_back({c.name, Standing::Coauthor, {}});
    // Each event gives a role or takes it away, in the order they happened.
    for (const origem::Event& e : o.events) {
        const std::optional<Read> read = read_event(e);
        if (!read) continue;
        Contribution* k = find(read->person);
        if (!k) {
            people.push_back({read->person, Standing::Collaborator, {}});
            k = &people.back();
        }
        const auto at = std::find(k->roles.begin(), k->roles.end(), read->role);
        if (e.kind == kGiven && at == k->roles.end()) k->roles.push_back(read->role);
        if (e.kind == kTaken && at != k->roles.end()) k->roles.erase(at);
    }
    for (Contribution& k : people) in_order(k.roles);
    // A collaborator is someone with a role: without one, nothing says them here.
    people.erase(
        std::remove_if(people.begin(), people.end(),
                       [](const Contribution& k) { return k.standing == Standing::Collaborator && k.roles.empty(); }),
        people.end());
    return people;
}

bool any(const origem::Origin& o) {
    for (const Contribution& k : contributions(o))
        if (!k.roles.empty()) return true;
    return false;
}

std::string statement(const origem::Origin& o, bool english) {
    std::vector<std::string> authors, others;
    for (const Contribution& k : contributions(o)) {
        if (k.roles.empty()) continue;
        const std::string roles_text = text::join(labels(k.roles, english), ", ");
        if (k.standing == Standing::Collaborator)
            others.push_back(k.person + " (" + roles_text + ")");
        else
            authors.push_back(k.person + ": " + roles_text + ".");
    }
    std::string out = text::join(authors, " ");
    if (!others.empty())
        out += (out.empty() ? "" : " ") + std::string(english ? "Other contributors: " : "Colaboração: ") +
               text::join(others, "; ") + ".";
    return out;
}

std::vector<Command> commands() {
    return {
        {"projeto papel",
         "",
         "<pessoa> <papel>...",
         "Registra papéis CRediT de uma pessoa no projeto (opcional)",
         {{"retira", "", "", "tira os papéis listados; a retirada fica registrada"},
          {"apenas", "", "", "deixa a pessoa só com os papéis listados"},
          {"colaborador", "", "", "para quem colaborou sem estar na autoria nem na coautoria"}},
         Scope::Everywhere,
         change},
        {"projeto papeis",
         "projeto contribuicoes;projeto credito;projeto credit",
         "",
         "Papéis CRediT de cada pessoa e a declaração de contribuição",
         {{"declaracao", "", "", "o texto da declaração, em português, para a submissão"},
          {"ingles", "", "", "a declaração em inglês, com os nomes do CRediT"},
          {"lista", "", "", "os 14 papéis, com o que cada um quer dizer"}},
         Scope::Everywhere,
         show},
    };
}

}  // namespace studium::credito
