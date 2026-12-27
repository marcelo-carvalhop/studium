// The works of a project (SCR-001 to SCR-003, the Compositio): their sections and calls, the editorial ficha of each,
// reading and saving the composition file, and its text of calls only.
#include "core/manuscript_interno.hpp"
#include "core/alteracao.hpp"
#include "core/edicoes.hpp"
#include "core/exemplaria.hpp"
#include "core/scriptorium.hpp"
#include "core/catalog.hpp"
#include "core/promocao.hpp"
#include "core/genres.hpp"
#include "core/origem.hpp"
#include "core/agenda.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "base/text.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <unistd.h>

namespace studium::scriptorium {

using namespace works;

const std::vector<WorkKind>& work_kinds() {
    static const std::vector<WorkKind> all = {{"texto", "Obra livre", ""},
                                              {"livro", "Livro", "capitulo"},
                                              {"artigo", "Artigo", "secao"},
                                              {"tcc", "Trabalho de conclusão de curso", "secao"},
                                              {"monografia", "Monografia", "capitulo"},
                                              {"dissertacao", "Dissertação", "capitulo"},
                                              {"tese", "Tese", "capitulo"},
                                              {"relatorio", "Relatório técnico", "secao"},
                                              {"capitulo", "Capítulo de livro", "secao"}};
    return all;
}
const WorkKind* find_work_kind(std::string_view word) {
    const std::string w = text::plain(word);
    for (const WorkKind& k : work_kinds())
        if (w == k.key || w == text::plain(k.label)) return &k;
    return nullptr;
}
bool element_path(std::string_view path) { return path.starts_with(kElement); }
bool group_path(std::string_view path) { return path.starts_with(kGroup); }
namespace works {

// The section of a generated element: always ready, with a title, never a file.
Section element_section(const genres::Genre& g, bool included) {
    Section s{std::string(kElement) + std::string(g.key), std::string(g.label), included, false};
    s.genre = std::string(g.key);
    s.state = "pronto";
    s.title_line = 1;
    return s;
}
bool valid_group_path(std::string_view path) {
    if (!group_path(path)) return false;
    const auto slug = path.substr(kGroup.size());
    return !slug.empty() && slug.size() <= 64 && text::slug(slug) == slug;
}
bool group_role(std::string_view role) {
    return role == "parte" || role == "capitulo" || role == "secao" || role == "subsecao";
}
Section group_section(std::string path, std::string title, std::string role, bool included) {
    Section s{std::move(path), title, included, false};
    s.genre = "texto";
    s.state = "pronto";
    s.role = std::move(role);
    s.editorial_title = std::move(title);
    return s;
}
// The form of a section: a generated element has its own, with its place in the work.
const genres::Genre* form_of(const Section& s) {
    if (element_path(s.path)) return genres::element(s.path.substr(kElement.size()));
    return genres::find(s.editorial_role());
}
bool editorial_role_allowed(const genres::Genre* g) {
    return g && g->key != "poema" && g->key != "conto" && g->key != "diario" && g->key != "ensaio";
}
// Where a section goes when it enters a work: its place, and inside the place the order of NBR 14724 for the
// elements before and after the body. The body keeps the order the person gave it.
int rank_of(const Section& s) {
    static const std::map<std::string_view, int> order = {
        {"capa", 10},          {"folha-de-rosto", 20}, {"dedicatoria", 30},        {"agradecimentos", 40},
        {"epigrafe", 50},      {"resumo", 60},         {"resumo-estrangeiro", 70}, {"prefacio", 75},
        {"lista-figuras", 80}, {"lista-tabelas", 90},  {"lista-siglas", 100},      {"sumario", 110},
        {"referencias", 10},   {"glossario", 20},      {"apendice", 30},           {"anexo", 40},
        {"indice", 50}};
    const genres::Genre* g = form_of(s);
    const int place = static_cast<int>(g ? g->place : genres::Place::Body);
    const auto it = g ? order.find(g->key) : order.end();
    const int inside = it != order.end() ? it->second : (g && g->place == genres::Place::Postscript ? 5 : 0);
    return place * 1000 + inside;
}
}  // namespace works

namespace {

// All included calls are a preorder forest. Opening and closing material stays at the root;
// generated elements cannot become parents. An included subtree is always contiguous.
std::string hierarchy_problem(const Work& work) {
    std::vector<const Section*> ancestors;
    for (const auto& s : work.sections) {
        if (!s.included) continue;
        if (s.level < 1 || s.level > 6 || size_t(s.level) > ancestors.size() + 1)
            return "Nível editorial inválido: " + s.path;
        ancestors.resize(size_t(s.level - 1));
        if (group_path(s.path) && (!valid_group_path(s.path) || !group_role(s.role) || s.editorial_title.empty() ||
                                   (s.role == "parte" && s.level != 1) || (s.role == "subsecao" && s.level == 1)))
            return "Grupo editorial inválido ou em nível incompatível: " + s.path;
        const auto* g = form_of(s);
        if (s.level > 1 && (element_path(s.path) || (g && g->place != genres::Place::Body)))
            return "Elemento pré/pós-textual ou conclusão deve ficar na raiz: " + s.path;
        if (!ancestors.empty()) {
            const auto& parent = *ancestors.back();
            const auto* pg = form_of(parent);
            if (element_path(parent.path) || (pg && pg->place != genres::Place::Body))
                return "A chamada não admite subseções: " + parent.path;
        }
        ancestors.push_back(&s);
    }
    return {};
}
}  // namespace
   // namespace
std::string work_address(std::string_view slug) {
    return slug == kMainWork ? std::string("@principal") : "@" + std::string(slug);
}
namespace works {

std::string work_file(std::string_view slug) { return "Scriptorium/Estrutura/" + std::string(slug) + ".org"; }
std::string safe(const Workspace& w, const std::string& p, std::string_view path) {
    return files::safe(w.project_path(p), path);
}
std::string metadata(const std::string& raw, std::string_view key) {
    for (auto& l : text::lines(raw)) {
        if (text::fold(l).starts_with(key)) return text::trim(l.substr(key.size()));
    }
    return {};
}
int integer(std::string_view s, int def) {
    int n;
    auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() ? n : def;
}
// A ficha carries plain text, never executable Org/LaTeX markup. Longer or richly
// formatted abstracts belong to an ordinary manuscript text.
std::string editorial_text(std::string_view value, std::string_view label, size_t limit) {
    if (text::has_control(value)) throw Error(std::string(label) + ": use uma única linha.");
    const auto clean = single_line(value, label, limit, true);
    for (const auto* forbidden : {"#+", "[[", "@@", "[cite:", "\\"})
        if (clean.find(forbidden) != std::string::npos)
            throw Error(std::string(label) + ": use texto simples; referências e comandos ficam no manuscrito.");
    return clean;
}
}  // namespace works

namespace {

std::string abstract_role(const Editorial& e) {
    return e.language.empty() || text::fold(e.language.substr(0, e.language.find('-'))) == "pt" ? "resumo"
                                                                                                : "resumo-estrangeiro";
}
}  // namespace

namespace works {

bool abstract_collision(const Work& w) {
    if (w.editorial.abstract.empty()) return false;
    const auto role = abstract_role(w.editorial);
    for (const auto& section : w.sections) {
        if (!section.included || section.missing) continue;
        const auto title = text::plain(section.display_title());
        if (section.editorial_role() == role ||
            (role == "resumo" ? title == "resumo"
                              : title == "abstract" || title == "resumen" || title == "resume" ||
                                    title == "riassunto" || title == "zusammenfassung"))
            return true;
    }
    return false;
}
void validate_editorial(const Editorial& e) {
    if (!text::language_tag(e.language)) throw Error("Idioma inválido; use, por exemplo, pt-BR ou en-US.");
    const auto abstract = editorial_text(e.abstract, "Resumo", 4000);
    if (abstract != e.abstract ||
        (!abstract.empty() && std::string_view("*#:|[-+").find(abstract.front()) != std::string_view::npos))
        throw Error("Resumo: inicie com texto corrido, não com uma marcação Org.");
    editorial_text(e.keywords, "Palavras-chave", 600);
    editorial_text(e.objective, "Objetivo editorial", 1000);
    if (e.profile.size() > 100 || (!e.profile.empty() && text::slug(e.profile) != e.profile))
        throw Error("Identificador de perfil inválido.");
    if (!e.exemplar.empty() && !exemplaria::valid_selector(e.exemplar))
        throw Error("Exemplar inválido: id/versao/adaptador.");
    if (text::has_control(e.deadline_id) || e.deadline_id.size() > 128) throw Error("Identificador de prazo inválido.");
    if (e.word_goal < 0 || e.word_goal > 10'000'000) throw Error("Meta de palavras: use de 0 a 10000000 (0 sem meta).");
    if (e.affiliations.size() > 100) throw Error("Até 100 afiliações por obra.");
    for (const auto& [author, affiliation] : e.affiliations) {
        if (author.empty() || text::has_control(author) || author.size() > 640 || affiliation.empty())
            throw Error("Afiliação inválida.");
        editorial_text(author, "Autor", 640);
        editorial_text(affiliation, "Afiliação", 400);
    }
}
Json editorial_json(const Editorial& e) {
    Json j = Json::object();
    for (const auto& [key, value] : {std::pair{"idioma", e.language},
                                     {"resumo", e.abstract},
                                     {"palavras_chave", e.keywords},
                                     {"objetivo", e.objective},
                                     {"perfil", e.profile},
                                     {"exemplar", e.exemplar},
                                     {"prazo_id", e.deadline_id}})
        if (!value.empty()) j.set(key, value);
    if (e.word_goal) j.set("meta_palavras", e.word_goal);
    if (!e.affiliations.empty()) {
        Json affiliations = Json::object();
        for (const auto& [author, affiliation] : e.affiliations) affiliations.set(author, affiliation);
        j.set("afiliacoes", std::move(affiliations));
    }
    return j;
}
}  // namespace works

namespace {

Editorial parse_editorial(std::string_view raw) {
    if (raw.size() > 100'000) throw Error("Ficha editorial excede o limite.");
    const auto j = Json::parse_strict(raw, 256);
    if (!j.is_object()) throw Error("Ficha editorial: objeto esperado.");
    Editorial e;
    for (const auto& [key, value] : j.members()) {
        if (key == "meta_palavras") {
            if (value.kind() != Json::Kind::Number || (e.word_goal = integer(value.text(), -1)) < 0)
                throw Error("Meta de palavras: inteiro esperado.");
        } else if (key == "afiliacoes") {
            if (!value.is_object()) throw Error("Afiliações: objeto esperado.");
            for (const auto& [author, affiliation] : value.members()) {
                if (affiliation.kind() != Json::Kind::String) throw Error("Afiliação: texto esperado.");
                e.affiliations.emplace(author, affiliation.text());
            }
        } else {
            if (value.kind() != Json::Kind::String) throw Error("Ficha editorial: valor textual esperado.");
            if (key == "idioma")
                e.language = value.text();
            else if (key == "resumo")
                e.abstract = value.text();
            else if (key == "palavras_chave")
                e.keywords = value.text();
            else if (key == "objetivo")
                e.objective = value.text();
            else if (key == "perfil")
                e.profile = value.text();
            else if (key == "exemplar")
                e.exemplar = value.text();
            else if (key == "prazo_id")
                e.deadline_id = value.text();
            else
                throw Error("Campo editorial desconhecido: " + key);
        }
    }
    validate_editorial(e);
    return e;
}
}  // namespace

namespace works {

// Resolve an exact, persistent, unambiguous Agenda ID. It is deliberately not a copy of a date.
std::optional<Entry> editorial_deadline(const Workspace& w, const std::string& p, std::string_view id) {
    if (id.empty()) return {};
    Agenda agenda(w.project_path(p));
    agenda.load();
    std::optional<Entry> found;
    for (const auto& entry : agenda.entries())
        if (entry.id != id && entry.prop("ID") == id)
            return {};
        else if (entry.id == id) {
            if (found || !entry.written_id || !entry.repeat.empty() ||
                (entry.kind != EntryKind::Task && entry.kind != EntryKind::Milestone))
                return {};
            found = entry;
        }
    return found;
}
Result changed(std::string s) {
    Result r;
    r.message = std::move(s);
    r.changed = true;
    return r;
}
std::string call(const Section& s, int toc_depth) {
    const std::string id = s.id.empty() ? "" : "#+STUDIUM_CHAMADA: " + s.id + "\n";
    if (element_path(s.path)) {
        // The mark the Studium reads, and what Emacs makes of it where Org has a word for it.
        const std::string key = s.path.substr(kElement.size());
        std::string out = id + "#+STUDIUM_ELEMENTO: " + key + "\n";
        if (key == "sumario") out += "#+TOC: headlines " + std::to_string(toc_depth) + "\n";
        if (key == "lista-tabelas") out += "#+TOC: tables\n";
        if (key == "lista-figuras") out += "#+LATEX: \\listoffigures\n";
        if (key == "indice") out += "#+LATEX: \\printindex\n";
        if (key == "referencias") out += "* Referências\n" + std::string(kUnnumbered) + "#+PRINT_BIBLIOGRAPHY:\n";
        return out;
    }
    const genres::Genre* g = genres::find(s.editorial_role());
    std::string out = id;
    if (!s.role.empty()) out += "#+STUDIUM_PAPEL: " + s.role + "\n";
    if (!s.editorial_title.empty()) out += "#+STUDIUM_TITULO: " + s.editorial_title + "\n";
    out +=
        text::repeat("*", s.level) + " " + (s.display_title().empty() ? files::stem(s.path) : s.display_title()) + "\n";
    if (group_path(s.path)) return out + "#+STUDIUM_GRUPO: " + s.path.substr(kGroup.size()) + "\n";
    if (g && (g->place == genres::Place::Opening || g->place == genres::Place::Postscript)) out += kUnnumbered;
    out += "#+INCLUDE: \"../" + files::name(s.path) + "\"";
    if (fragment_address(s.path))
        out += " :only-contents t";
    else if (s.body_line > 1)
        out += " :lines \"" + std::to_string(s.body_line) + "-\"";
    return out + " :minlevel " + std::to_string(s.level + 1) + "\n";
}
// "../x.org", as the composition file writes it, is Scriptorium/x.org; any other target is not a text.
std::string called(std::string_view target) {
    if (!target.starts_with("../") || target.find('/', 3) != std::string_view::npos) return {};
    return "Scriptorium/" + std::string(target.substr(3));
}
}  // namespace works

namespace {

bool valid_call_id(std::string_view id) {
    return id.size() == 27 && id.starts_with("ch-") && id.substr(3).find_first_not_of("0123456789abcdef") == id.npos;
}
}  // namespace

namespace works {

// The ID is minted once and stored; later path/title/position changes do not enter its identity.
void identify(Work& work) {
    std::set<std::string> used;
    for (const auto& s : work.sections)
        if (!s.id.empty()) used.insert(s.id);
    for (auto& s : work.sections)
        if (s.included && s.id.empty()) {
            for (int salt = 0;; ++salt) {
                auto id = "ch-" + sha256(work.slug + "\n" + s.path + "\n" + std::to_string(salt)).substr(0, 24);
                if (used.insert(id).second) {
                    s.id = std::move(id);
                    break;
                }
            }
        }
    if (work.schema < 2) work.schema = 2;
    if (work.toc_depth != 2) work.schema = std::max(work.schema, 3);
    for (const auto& s : work.sections)
        if (group_path(s.path))
            work.schema = std::max(work.schema, 3);
        else if (fragment_address(s.path) && (s.included || !s.id.empty()))
            work.schema = std::max(work.schema, 4);
    if (work.editorial != Editorial{}) work.schema = std::max(work.schema, 5);
}
Section anchored(const Workspace& w, const std::string& p, const std::string& address) {
    const auto path = source_path(address);
    Section s{address, anchor_id(address), false, true};
    files::Loaded loaded;
    try {
        loaded = files::load(safe(w, p, path));
    } catch (const Error&) {
        s.source_problem = "Caminho da origem recusado: " + path;
        return s;
    }
    if (!loaded.ok()) {
        s.source_problem = "Texto de origem indisponível: " + path;
        return s;
    }
    const auto f = find_fragment(loaded.bytes, anchor_id(address));
    s.title_line = f.line;
    if (!f.problem.empty()) {
        s.source_problem = f.problem + " " + address;
        return s;
    }
    s.missing = false;
    s.title = f.title;
    s.body_line = f.body;
    s.fragment_end = f.end;
    s.state = std::string(genres::state_key(genres::state_of(genres::read_header(loaded.bytes))));
    return s;
}
}  // namespace works

namespace {

constexpr std::string_view kLegacyTitle = "Composição do manuscrito principal";
struct Read {
    Work work;
    std::set<std::string> citing;  // texts with org-cite citations: the file then names the bibliography
};
Read read_work(const Workspace& w, const std::string& p, std::string_view slug = kMainWork) {
    Read r;
    Work& out = r.work;
    out.slug = std::string(slug);
    out.file = work_file(slug);
    const Project project = w.project(p);
    out.title = project.title;
    out.citation = project.citation;
    out.authors = origem::names(origem::read(w, p));
    std::vector<Section> all;
    std::map<std::string, int> ordinal;
    std::set<std::string> promoted;
    for (auto& e : files::list(safe(w, p, "Scriptorium")))
        if (e.regular && !e.link && manuscript_path("Scriptorium/" + e.name)) {
            auto path = "Scriptorium/" + e.name;
            auto raw = files::read(safe(w, p, path));
            auto h = genres::read_header(raw);
            if (raw.find("# STUDIUM_PROMOCAO: ") != raw.npos) promoted.insert(path);
            ordinal[path] = integer(metadata(raw, "#+ordem:"));
            Section s{path, h.title.empty() ? files::stem(path) : h.title, false, false};
            s.genre = std::string(genres::genre_of(h).key);
            s.state = std::string(genres::state_key(genres::state_of(h)));
            s.title_line = h.title_line;
            s.body_line = h.body_line;
            if (raw.find("[cite:") != std::string::npos) r.citing.insert(path);
            all.push_back(std::move(s));
        }
    std::sort(all.begin(), all.end(), [&](auto& a, auto& b) {
        auto x = ordinal[a.path], y = ordinal[b.path];
        if (x <= 0) x = INT32_MAX;
        if (y <= 0) y = INT32_MAX;
        return x == y ? a.path < b.path : x < y;
    });
    auto f = safe(w, p, out.file);
    const auto loaded = files::load_for_change(f);
    if (loaded.missing()) {
        if (slug != kMainWork) throw Error("Obra não encontrada: " + std::string(slug) + ".");
        for (auto& s : all) s.included = !project.raw.flag("composition_explicit") && !promoted.count(s.path);
        if (project.raw.flag("composition_explicit")) {
            out.citation.clear();
            out.citation_explicit = true;
        }
        out.sections = std::move(all);
        return r;
    }
    out.written = true;
    const std::string& raw = loaded.bytes;
    out.composition_bytes = raw;
    std::set<std::string> used, ids, singleton;
    int line = 0, level = 0;
    bool body = false, drawer = false, unnumbered = false, footer = false, archived = false;
    std::string role, title, id, heading;
    int heading_line = 0;
    const auto invalid = [&](std::string detail) { out.problems.emplace_back(line, std::move(detail)); };
    const auto value = [](const std::string& t) { return text::trim(t.substr(t.find(':') + 1)); };
    const auto unique = [&](const std::string& key) {
        if (!singleton.insert(key).second) invalid("Metadado repetido: " + key);
    };
    const auto pending = [&] { return level || !role.empty() || !title.empty() || !id.empty(); };
    const auto clear = [&] {
        level = 0;
        heading_line = 0;
        heading.clear();
        role.clear();
        title.clear();
        id.clear();
        unnumbered = false;
    };
    const auto add = [&](Section s) {
        if (!used.insert(s.path).second) invalid("Chamada repetida: " + s.path);
        if (!s.id.empty() && (!valid_call_id(s.id) || !ids.insert(s.id).second))
            invalid("Identificador de chamada inválido ou repetido: " + s.id);
        if (out.schema >= 2 && s.id.empty()) invalid("Chamada sem identificador.");
        if (out.schema == 0 && !s.id.empty()) invalid("Identificador sem esquema editorial.");
        out.sections.push_back(std::move(s));
    };
    const auto lookup = [&](const std::string& path) {
        if (fragment_address(path)) {
            auto s = anchored(w, p, path);
            if (!s.missing && section_bytes(w, p, s).find("[cite:") != std::string::npos) r.citing.insert(path);
            return s;
        }
        const auto it = std::find_if(all.begin(), all.end(), [&](const Section& s) { return s.path == path; });
        return it == all.end() ? Section{path, files::stem(path), false, true} : *it;
    };
    const auto ls = text::lines(raw);
    // Consume only exact native Org projections of generated objects, never arbitrary exporter directives.
    const auto consume = [&](size_t& i, std::string_view expected) {
        for (const auto& next : text::lines(expected)) {
            if (i + 1 >= ls.size() || text::trim(ls[i + 1]) != next) {
                invalid("Projeção Org incompleta ou alterada.");
                return;
            }
            ++i;
            ++line;
        }
    };
    for (size_t i = 0; i < ls.size(); ++i) {
        ++line;
        const auto& l = ls[i];
        const auto t = text::trim(l);
        const auto low = text::fold(t);
        if (t.empty() || t.starts_with("# ")) continue;
        if (text::has_control(t)) {
            invalid("Caracteres de controle na composição.");
            continue;
        }
        if (low.starts_with("#+title:") || low.starts_with("#+author:") || low.starts_with("#+studium_composicao:") ||
            low.starts_with("#+studium_esquema:") || low.starts_with("#+studium_autor:") ||
            low.starts_with("#+studium_obra:") || low.starts_with("#+studium_norma:") ||
            low.starts_with("#+studium_sumario_nivel:") || low.starts_with("#+studium_ficha:") ||
            low.starts_with("#+bibliography:")) {
            if (body || pending()) invalid("Metadado da obra fora do cabeçalho.");
            const auto key = low.substr(0, low.find(':') + 1);
            const auto v = value(t);
            if (key != "#+author:" && key != "#+studium_autor:") unique(key);
            if (key == "#+title:") {
                if (v == kLegacyTitle)
                    out.legacy = true;
                else if (!v.empty())
                    out.title = v;
                else
                    invalid("Título vazio.");
            } else if (key == "#+studium_composicao:") {
                if (v != "final") invalid("Tipo de composição desconhecido.");
            } else if (key == "#+studium_esquema:") {
                if (v == "2" || v == "3" || v == "4" || v == "5")
                    out.schema = integer(v);
                else
                    invalid("Esquema editorial não suportado: " + v);
            } else if (key == "#+studium_ficha:") {
                try {
                    out.editorial = parse_editorial(v);
                } catch (const Error& e) {
                    invalid(e.what());
                }
            } else if (key == "#+studium_sumario_nivel:") {
                const int n = integer(v);
                if (n < 1 || n > 6 || std::to_string(n) != v)
                    invalid("Profundidade do sumário inválida: " + v);
                else
                    out.toc_depth = n;
            } else if (key == "#+studium_autor:") {
                if (!out.authors_explicit) {
                    out.authors_explicit = true;
                    out.authors.clear();
                }
                if (v.empty()) invalid("Autor vazio.");
                out.authors.push_back(v);
            } else if (key == "#+studium_obra:") {
                if (const auto* k = find_work_kind(v))
                    out.kind = std::string(k->key);
                else
                    invalid("Tipo editorial desconhecido.");
            } else if (key == "#+studium_norma:") {
                out.citation_explicit = true;
                out.citation = v;
            } else if (key == "#+bibliography:" && v != "../../Bibliotheca/referencias.bib")
                invalid("Bibliografia externa à composição.");
            continue;
        }
        body = true;
        if (low.starts_with("#+studium_retirada:")) {
            if (pending() || drawer || out.schema < 2) invalid("Retirada fora do esquema editorial.");
            archived = true;
            try {
                const Json j = Json::parse_strict(value(t), 32);
                if (!j.is_object() || j.members().size() != 6) throw Error("Campos de retirada inválidos.");
                for (const auto* k : {"id", "arquivo", "papel", "titulo", "pai"})
                    if (!j.find(k) || j.find(k)->kind() != Json::Kind::String || text::has_control(j.str(k)))
                        throw Error("Campo inválido: " + std::string(k));
                if (!j.find("nivel") || j.find("nivel")->kind() != Json::Kind::Number || j.num("nivel") < 1 ||
                    j.num("nivel") > 6 || j.find("nivel")->text() != std::to_string(j.num("nivel")))
                    throw Error("Nível inválido.");
                const auto path = j.str("arquivo");
                Section s;
                if (element_path(path)) {
                    const auto* g = genres::element(path.substr(kElement.size()));
                    if (!g || j.num("nivel") != 1 || !j.str("papel").empty() || !j.str("titulo").empty())
                        throw Error("Elemento retirado inválido.");
                    s = element_section(*g, false);
                } else if (group_path(path)) {
                    if (out.schema < 3 || !valid_group_path(path) || !group_role(j.str("papel")) ||
                        j.str("titulo").empty())
                        throw Error("Grupo retirado inválido.");
                    s = group_section(path, j.str("titulo"), j.str("papel"), false);
                } else {
                    if (!manuscript_path(path) && !(out.schema >= 4 && fragment_address(path)))
                        throw Error("Arquivo retirado inválido.");
                    s = lookup(path);
                }
                s.id = j.str("id");
                s.parent_id = j.str("pai");
                s.level = int(j.num("nivel"));
                s.role = j.str("papel");
                s.editorial_title = j.str("titulo");
                if ((!s.role.empty() &&
                     !(group_path(s.path) ? group_role(s.role) : editorial_role_allowed(genres::find(s.role)))) ||
                    (s.level == 1 && !s.parent_id.empty()) || (s.level > 1 && !valid_call_id(s.parent_id)) ||
                    s.parent_id == s.id)
                    throw Error("Configuração de retirada inválida.");
                add(std::move(s));
            } catch (const Error& e) {
                invalid(e.what());
            }
            continue;
        }
        if (archived || footer) {
            invalid("Conteúdo após o encerramento da composição.");
            continue;
        }
        if (low.starts_with("#+studium_chamada:")) {
            if (pending() || drawer) invalid("Identificador antes de concluir a chamada anterior.");
            id = value(t);
            if (!valid_call_id(id)) invalid("Identificador de chamada inválido.");
            continue;
        }
        if (low.starts_with("#+studium_papel:") || low.starts_with("#+studium_titulo:")) {
            if (level || drawer) invalid("Metadado após o cabeçalho da chamada.");
            const auto v = value(t);
            if (low.starts_with("#+studium_papel:")) {
                if (!role.empty() || !(editorial_role_allowed(genres::find(v)) || (out.schema >= 3 && group_role(v))))
                    invalid("Papel editorial desconhecido ou repetido: " + v);
                role = v;
            } else {
                if (!title.empty() || v.empty()) invalid("Título editorial vazio ou repetido.");
                title = v;
            }
            continue;
        }
        if (low.starts_with("#+studium_elemento:")) {
            const auto key = value(t);
            if (level || drawer || !role.empty() || !title.empty()) invalid("Elemento com metadados de texto.");
            if (const auto* g = genres::element(key)) {
                Section s = element_section(*g, true);
                s.id = id;
                add(std::move(s));
                if (key == "sumario") consume(i, "#+TOC: headlines " + std::to_string(out.toc_depth));
                if (key == "lista-tabelas") consume(i, "#+TOC: tables");
                if (key == "lista-figuras") consume(i, "#+LATEX: \\listoffigures");
                if (key == "indice") consume(i, "#+LATEX: \\printindex");
                if (key == "referencias")
                    consume(i, "* Referências\n" + std::string(kUnnumbered) + "#+PRINT_BIBLIOGRAPHY:");
            } else
                invalid("Elemento gerado desconhecido: " + key);
            clear();
            continue;
        }
        const size_t stars = l.find_first_not_of('*');
        if (stars != std::string::npos && stars > 0 && l[stars] == ' ') {
            if (level || drawer) invalid("Cabeçalho sem chamada correspondente.");
            if (!pending() && t == "* Referências" && singleton.count("#+bibliography:") &&
                !used.count(std::string(kElement) + "referencias") && i + 4 < ls.size() &&
                text::trim(ls[i + 4]) == "#+PRINT_BIBLIOGRAPHY:") {
                consume(i, std::string(kUnnumbered) + "#+PRINT_BIBLIOGRAPHY:");
                footer = true;
            } else {
                if (stars > 6 || text::trim(l.substr(stars)).empty()) invalid("Cabeçalho editorial inválido.");
                level = int(stars);
                heading_line = line;
                heading = text::trim(l.substr(stars));
            }
            continue;
        }
        if (t == ":PROPERTIES:" && level && !drawer && !unnumbered) {
            drawer = true;
            consume(i, ":UNNUMBERED: t\n:END:");
            drawer = false;
            unnumbered = true;
            continue;
        }
        if (low.starts_with("#+studium_grupo:")) {
            const std::string path = std::string(kGroup) + value(t);
            if (out.schema < 3 || !level || drawer || unnumbered || !valid_group_path(path) || !group_role(role) ||
                title.empty() || heading != title) {
                invalid("Grupo editorial inválido: " + path);
            } else {
                Section s = group_section(path, title, role, true);
                s.id = id;
                s.level = level;
                s.composition_line = heading_line;
                add(std::move(s));
            }
            clear();
            continue;
        }
        std::string path;
        if (t.starts_with("- [[file:../") && t.ends_with("]]") && out.schema == 0 && !pending()) {
            out.legacy = true;
            path = "Scriptorium/" + t.substr(12, t.size() - 14);
            level = 1;
        } else if (low.starts_with("#+include:")) {
            const auto rest = value(t);
            const auto close = rest.size() > 1 && rest[0] == '"' ? rest.find('"', 1) : std::string::npos;
            if (close == std::string::npos || !level) {
                invalid("Chamada Org inválida ou sem cabeçalho.");
                continue;
            }
            path = called(rest.substr(1, close - 1));
            auto options = text::trim(rest.substr(close + 1));
            if (fragment_address(path) && out.schema >= 4) {
                if (!options.starts_with(":only-contents t "))
                    invalid("Fragmento exige :only-contents t.");
                else
                    options = text::trim(options.substr(17));
            } else if (options.starts_with(":lines \"")) {
                const auto end = options.find("-\"", 8);
                if (end == options.npos || integer(options.substr(8, end - 8)) < 1) {
                    invalid("Faixa de linhas inválida.");
                    continue;
                }
                options = text::trim(options.substr(end + 2));
            }
            if (options != ":minlevel " + std::to_string(level + 1) && !(out.schema == 0 && options.empty()))
                invalid("Opções de inclusão inválidas: " + options);
        } else {
            invalid("Conteúdo não permitido na composição: " + t);
            continue;
        }
        if (!manuscript_path(path) && !(out.schema >= 4 && fragment_address(path))) {
            invalid("Chamada fora dos textos do Scriptorium: " + t);
            clear();
            continue;
        }
        if (!role.empty() && !editorial_role_allowed(genres::find(role)))
            invalid("Papel reservado a grupos editoriais: " + role);
        Section s = lookup(path);
        s.included = true;
        s.level = level;
        s.role = role;
        s.editorial_title = title;
        s.id = id;
        add(std::move(s));
        clear();
    }
    if (pending() || drawer) invalid("Metadados ou cabeçalho sem chamada de texto.");
    if (singleton.count("#+studium_ficha:") && out.schema < 5) invalid("Ficha editorial requer esquema 5.");
    if (singleton.count("#+studium_sumario_nivel:") && out.schema < 3)
        invalid("Profundidade do sumário exige esquema editorial 3.");
    if (out.schema >= 2 && !singleton.count("#+title:")) invalid("Título da obra ausente.");
    if ((out.schema >= 2 || slug != kMainWork) && !singleton.count("#+studium_composicao:"))
        invalid("Marcador de composição ausente.");
    std::map<std::string, std::string> retired_parents;
    for (const auto& s : out.sections)
        if (!s.parent_id.empty()) {
            if (!ids.count(s.parent_id)) invalid("Chamada retirada aponta para pai inexistente: " + s.path);
            retired_parents.emplace(s.id, s.parent_id);
        }
    std::set<std::string> checked;
    for (const auto& [child, parent] : retired_parents) {
        if (checked.count(child)) continue;
        std::set<std::string> seen{child};
        auto next = parent;
        while (retired_parents.count(next) && !checked.count(next)) {
            if (!seen.insert(next).second) {
                invalid("Ciclo entre chamadas retiradas: " + child);
                break;
            }
            next = retired_parents.at(next);
        }
        checked.insert(seen.begin(), seen.end());
    }
    for (auto& s : all)
        if (!used.count(s.path)) out.sections.push_back(s);
    bool cites = false;
    for (auto& s : out.sections) cites = cites || (s.included && r.citing.count(s.path));
    if (const auto problem = hierarchy_problem(out); !problem.empty()) out.problems.emplace_back(0, problem);
    out.current = out.problems.empty() && out.schema >= 2 && !out.legacy && overlap_problem(out).empty() &&
                  std::none_of(out.sections.begin(), out.sections.end(),
                               [](const Section& s) { return s.included && fragment_address(s.path) && s.missing; }) &&
                  raw == work_text(out, origem::authorship_of(w, p), cites);
    return r;
}
}  // namespace

namespace works {

PreparedWork prepare_work(Context& c, Work& work, bool retiring) {
    const auto p = c.need_project();
    if (!work.problems.empty())
        throw Error("Composição inválida; corrija " + work.file + ":" + std::to_string(work.problems.front().first) +
                    " antes de gravar. " + work.problems.front().second);
    if (const auto problem = hierarchy_problem(work); !problem.empty()) throw Error(problem);
    if (!retiring) {
        if (const auto problem = overlap_problem(work); !problem.empty()) throw Error(problem);
        for (const auto& s : work.sections)
            if (s.included && fragment_address(s.path) && s.missing) throw Error(s.source_problem);
    }
    validate_editorial(work.editorial);
    identify(work);
    if (work.toc_depth < 1 || work.toc_depth > 6) throw Error("Profundidade do sumário inválida.");
    if (work.title.empty() || text::has_control(work.title) || text::has_control(work.citation))
        throw Error("Metadados editoriais inválidos.");
    for (const auto& name : work.authors)
        if (name.empty() || text::has_control(name)) throw Error("Nome de autoria inválido.");
    for (const auto& s : work.sections)
        if ((s.included || !s.id.empty()) && (text::has_control(s.path) || text::has_control(s.display_title()) ||
                                              (!element_path(s.path) && !valid_group_path(s.path) &&
                                               !manuscript_path(s.path) && !fragment_address(s.path))))
            throw Error("Metadados de chamada inválidos: " + s.path);
    bool cites = false;
    for (const auto& s : work.sections)
        if (s.included && !s.missing && !element_path(s.path) && !group_path(s.path) &&
            section_bytes(c.workspace, p, s).find("[cite:") != std::string::npos)
            cites = true;
    work.file = work_file(work.slug);
    const auto f = safe(c.workspace, p, work.file);
    const auto before = files::load_for_change(f);
    if (before.ok() != work.written || (before.ok() && before.bytes != work.composition_bytes))
        throw Error("A composição mudou desde a leitura. Reabra antes de gravar.");
    return {f, work_text(work, origem::authorship_of(c.workspace, p), cites), before};
}
void save_work(Context& c, Work& work, std::string_view why, bool retiring) {
    auto prepared = prepare_work(c, work, retiring);
    files::make_directories(files::parent(prepared.path));
    files::replace(prepared.path, prepared.bytes, prepared.before);
    work.composition_bytes = prepared.bytes;
    work.written = work.current = true;
    work.legacy = false;
    record_change(c, why, {work.file});
}
void adopt_legacy(Work& work, const Project& project) {
    if (work.kind.empty()) {
        if (project.nature.empty() || project.nature == "livre" || project.nature == "projeto")
            work.kind = "texto";
        else if (const auto* k = find_work_kind(project.nature))
            work.kind = std::string(k->key);
        else
            throw Error("Natureza de pesquisa sem tipo editorial equivalente. Defina o tipo de " + work.slug +
                        " antes de migrar.");
    }
    work.citation_explicit = true;
}
bool matches(const Section& s, std::string_view key) { return s.path == key || (!s.id.empty() && s.id == key); }
// The work named by --obra; the main one without it.
std::string chosen(const Context& c, const Arguments& a) {
    const std::string slug = a.get("obra", std::string(kMainWork));
    const auto all = work_slugs(c.workspace, c.need_project());
    if (std::find(all.begin(), all.end(), slug) == all.end())
        throw Error("Obra não encontrada: " + slug + ". Consulte: scriptorium composicoes");
    return slug;
}
size_t insertion_point(std::string_view raw, const Arguments& a) {
    if (a.get("linha", "fim") == "fim") return raw.size();
    const int line = integer(a.get("linha"), -1), col = integer(a.get("coluna", "1"), -1);
    if (line < 1 || col < 1) throw Error("Posição inválida.");
    size_t pos = 0;
    for (int i = 1; i < line; ++i) {
        const auto n = raw.find('\n', pos);
        if (n == raw.npos) throw Error("Linha fora do arquivo.");
        pos = n + 1;
    }
    auto end = raw.find('\n', pos);
    if (end == raw.npos) end = raw.size();
    if (size_t(col - 1) > end - pos) throw Error("Coluna fora da linha.");
    pos += col - 1;
    if (pos < raw.size() && (static_cast<unsigned char>(raw[pos]) & 0xc0) == 0x80)
        throw Error("Coluna corta caractere UTF-8.");
    return pos;
}
}  // namespace works
   // namespace
std::string work_text(const Work& work, std::string_view author, bool cites) {
    std::string out = "#+TITLE: " + work.title + "\n";
    if (work.authors_explicit) {
        // The identifying keyword stays near the title, even for a long author roster.
        out += "#+STUDIUM_COMPOSICAO: final\n";
        for (const auto& name : work.authors) out += "#+AUTHOR: " + name + "\n";
        for (const auto& name : work.authors) out += "#+STUDIUM_AUTOR: " + name + "\n";
    } else {
        if (!author.empty()) out += "#+AUTHOR: " + std::string(author) + "\n";
        out += "#+STUDIUM_COMPOSICAO: final\n";
    }
    if (work.schema >= 2) out += "#+STUDIUM_ESQUEMA: " + std::to_string(work.schema) + "\n";
    if (work.toc_depth != 2) out += "#+STUDIUM_SUMARIO_NIVEL: " + std::to_string(work.toc_depth) + "\n";
    if (!work.kind.empty()) out += "#+STUDIUM_OBRA: " + work.kind + "\n";
    if (work.citation_explicit) out += "#+STUDIUM_NORMA: " + work.citation + "\n";
    if (work.editorial != Editorial{}) out += "#+STUDIUM_FICHA: " + editorial_json(work.editorial).dump(0) + "\n";
    if (cites) out += "#+BIBLIOGRAPHY: ../../Bibliotheca/referencias.bib\n";
    out += "# Composição final: cada texto entra por uma chamada e continua no seu arquivo.\n"
           "# Gravada pelo Studium em STU143; a ordem muda ali, com u e b, ou com scriptorium compoe.\n";
    bool placed = false;  // the references, when the work places them
    for (auto& s : work.sections)
        if (s.included) {
            out += "\n" + call(s, work.toc_depth);
            placed = placed || s.path == std::string(kElement) + "referencias";
        }
    if (cites && !placed) out += "\n* Referências\n" + std::string(kUnnumbered) + "#+PRINT_BIBLIOGRAPHY:\n";
    for (const auto& s : work.sections)
        if (!s.included && !s.id.empty())
            out += "\n#+STUDIUM_RETIRADA: " +
                   Json::object()
                       .set("id", s.id)
                       .set("arquivo", s.path)
                       .set("papel", s.role)
                       .set("titulo", s.editorial_title)
                       .set("nivel", s.level)
                       .set("pai", s.parent_id)
                       .dump(0) +
                   "\n";
    return out;
}
Work work(const Workspace& w, const std::string& p, std::string_view slug) { return read_work(w, p, slug).work; }
std::vector<std::string> work_slugs(const Workspace& w, const std::string& p) {
    std::vector<std::pair<std::string, std::string>> others;  // title, slug
    const std::string folder = safe(w, p, "Scriptorium/Estrutura");
    for (const auto& e : files::list(folder)) {
        if (!e.regular || e.link || files::extension(e.name) != ".org" || files::stem(e.name) == kMainWork) continue;
        const std::string head = files::read_head(files::join(folder, e.name), 4096);
        const std::string slug = files::stem(e.name);
        if (text::slug(slug) != slug) continue;
        others.emplace_back(text::plain(genres::read_header(head).title), slug);
    }
    std::sort(others.begin(), others.end());
    std::vector<std::string> out = {std::string(kMainWork)};
    for (auto& [title, slug] : others) out.push_back(slug);
    return out;
}
std::vector<Section> composition(const Workspace& w, const std::string& p) { return work(w, p).sections; }
std::map<std::string, std::string> call_numbers(const Work& work) {
    std::map<std::string, std::string> out;
    std::vector<int> ranks;
    for (const Section& s : work.sections) {
        if (!s.included) continue;
        ranks.resize(size_t(std::clamp(s.level, 1, 6)), 0);
        ++ranks.back();
        std::vector<std::string> parts;
        for (int n : ranks) parts.push_back(std::to_string(n));
        out.emplace(s.path, text::join(parts, "."));
    }
    return out;
}
std::string structural_name(std::string_view kind, int level) {
    const WorkKind* k = find_work_kind(kind);
    static const std::vector<std::string_view> books = {"capítulo", "seção", "subseção"};
    static const std::vector<std::string_view> articles = {"seção", "subseção"};
    const auto& names = k && k->part == "capitulo" ? books : articles;
    if (level >= 1 && size_t(level) <= names.size()) return std::string(names[size_t(level - 1)]);
    return "nível " + std::to_string(level);
}

}  // namespace studium::scriptorium
