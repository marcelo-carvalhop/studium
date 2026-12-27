// Organização, biblioteca de materiais e publicação do manuscrito.
#include "core/dicionario.hpp"
#include "core/markup.hpp"
#include "core/edicoes.hpp"
#include "core/exemplaria.hpp"
#include "core/scriptorium.hpp"
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/notae.hpp"
#include "core/promocao.hpp"
#include "core/investigatio.hpp"
#include "core/isolamento.hpp"
#include "core/genres.hpp"
#include "core/origem.hpp"
#include "core/perfis.hpp"
#include "core/agenda.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "core/espaco.hpp"
#include "base/text.hpp"
#include "base/process.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <unistd.h>
namespace studium::scriptorium {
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
namespace {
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
std::string work_address(std::string_view slug) {
    return slug == kMainWork ? std::string("@principal") : "@" + std::string(slug);
}
namespace {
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
int integer(std::string_view s, int def = 0) {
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
bool language_tag(std::string_view tag) {
    if (tag.empty()) return true;
    if (tag.front() == '-' || tag.back() == '-' || tag.find("--") != std::string_view::npos) return false;
    const auto parts = text::split(tag, '-');
    if (parts.empty() || tag.size() > 35 || parts[0].size() < 2 || parts[0].size() > 3) return false;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].empty() || parts[i].size() > 8) return false;
        for (char ch : parts[i]) {
            const bool letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
            if (!letter && !(i > 0 && ch >= '0' && ch <= '9')) return false;
        }
    }
    return true;
}
std::string abstract_role(const Editorial& e) {
    return e.language.empty() || text::fold(e.language.substr(0, e.language.find('-'))) == "pt" ? "resumo"
                                                                                                : "resumo-estrangeiro";
}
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
    if (!language_tag(e.language)) throw Error("Idioma inválido; use, por exemplo, pt-BR ou en-US.");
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
// Text of the final composition, for the person and for Emacs: only calls. Each text keeps its title as the
// heading of its part; ":lines" leaves its header out (an exporter would join every title and author into one).
// Pre-textual and post-textual elements carry no number (NBR 14724): Emacs and Pandoc read the property.
constexpr std::string_view kUnnumbered = ":PROPERTIES:\n:UNNUMBERED: t\n:END:\n";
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
bool valid_call_id(std::string_view id) {
    return id.size() == 27 && id.starts_with("ch-") && id.substr(3).find_first_not_of("0123456789abcdef") == id.npos;
}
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
struct PreparedWork {
    std::string path, bytes;
    files::Loaded before;
};
PreparedWork prepare_work(Context& c, Work& work, bool retiring = false) {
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
void save_work(Context& c, Work& work, std::string_view why = "Scriptorium: composição final", bool retiring = false) {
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
const Option kWorkOption = {"obra", "", "<obra>", "outra obra do projeto; a principal por padrão"};
}  // namespace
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
namespace {
std::string author_problem(const Workspace& w, const std::string& p, const Work& work) {
    const auto roster = origem::names(origem::read(w, p));
    std::set<std::string> seen;
    if (work.authors.empty()) return "Nenhum autor definido para a obra.";
    for (const auto& a : work.authors) {
        if (a.empty() || text::has_control(a) || std::find(roster.begin(), roster.end(), a) == roster.end())
            return "Autor fora do cadastro do projeto: " + a;
        if (!seen.insert(a).second) return "Autor repetido: " + a;
    }
    return {};
}
}  // namespace
namespace {
// What the person accepted of the audit of a work (SCR-004), beside its composition file:
// {"formato": "studium-aceites", "versao_formato": 1, "aceites": [{id, categoria, arquivo, detalhe, motivo, por, em}]}.
std::string acceptances_file(const Work& work) { return "Scriptorium/Estrutura/" + work.slug + ".aceites.json"; }
constexpr std::string_view kAcceptances = "studium-aceites";
std::string finding_id(const Finding& f) { return sha256(f.category + "\n" + f.path + "\n" + f.detail).substr(0, 8); }
// What rigor turns into a stop, unless the person accepted it with a reason.
bool rigorous(std::string_view category) {
    return category == "pendência de fundamentação" || category == "estado epistêmico" || category == "chave antiga" ||
           category == "fonte ausente" || category == "editorial" || category == "resultado" ||
           category == "transclusão fixada" || category == "integridade da fonte";
}
// Public fields must not acquire directives or implicit file attachments during export.
// This is an editorial check, not a sanitizer for arbitrary executable TeX/HTML.
std::string publication_problem(std::string_view line) {
    const std::string t = text::fold(text::trim(line));
    for (const char* directive : {"#+include:", "#+setupfile:"})
        if (t.find(directive) != t.npos)
            return "O texto pede a inclusão de outro arquivo. Use uma transclusão revisada.";
    for (const char* directive :
         {"#+bibliography:", "#+cite_export:", "#+latex_header:", "#+html_head:", "#+call:", "#+bind:", "#+property:",
          "#+begin_export", "#+latex:", "#+html:", "#+attr_latex:", "#+attr_html:"})
        if (t.find(directive) != t.npos)
            return "Diretiva de publicação externa: use a ficha editorial ou um objeto do manuscrito.";
    for (const char* marker : {"[[file:", "[[attachment:", "[[elisp:", "[[shell:", "[[id:", "file://", "/home/",
                               "/root/", "/tmp/", "/run/user/", ".studium/", "diarium/"})
        if (t.find(marker) != t.npos)
            return "Vínculo local ou dado privado no texto publicável. Declare a figura ou revise o trecho.";
    for (const char* marker : {"\\input", "\\include", "\\openin", "\\openout", "\\write18", "\\read", "\\usepackage",
                               "\\documentclass", "<iframe", "<script", "<img"})
        if (t.find(marker) != t.npos) return "Comando externo no texto publicável. Revise o trecho.";
    for (size_t at = t.find("[[http"); at != t.npos; at = t.find("[[http", at + 2)) {
        const size_t end = t.find(']', at);
        const auto url = t.substr(at + 2, end == t.npos ? end : end - at - 2);
        const auto extension = files::extension(url.substr(0, url.find_first_of("?#")));
        if (extension == ".png" || extension == ".jpeg" || extension == ".jpg" || extension == ".svg" ||
            extension == ".gif" || extension == ".webp")
            return "Imagem remota na obra: incorpore o arquivo como figura local.";
    }
    return {};
}
bool literal_code(const Block& b) {
    if (b.kind != Kind::Code) return false;
    const auto t = text::fold(text::trim(b.content));
    return text::starts_with(t, "#+begin_src") || text::starts_with(t, "#+begin_example");
}
bool public_figure_path(std::string_view path) {
    for (const auto& part : text::split(path, '/'))
        if (part.empty() || part.front() == '.') return false;
    return text::starts_with(path, "Scriptorium/") || text::starts_with(path, "Notae/") ||
           text::starts_with(path, "Bibliotheca/") || text::starts_with(path, "Investigatio/");
}
std::vector<Finding> audit_compiled(const Workspace& w, const std::string& p, const Work& work,
                                    const Manuscript& compiled, bool rigor, std::set<std::string>* used_keys = nullptr,
                                    std::string* selected_bibliography = nullptr) {
    std::vector<Finding> out;
    const auto add = [&](bool critical, const std::string& path, std::string detail, std::string category,
                         int line = 0) {
        if (out.size() >= 2000) {
            if (out.size() == 2000)
                out.push_back({true,
                               work.file,
                               "Limite de achados excedido: revise a obra antes de publicar.",
                               0,
                               "auditoria incompleta",
                               {},
                               false,
                               {}});
            return;
        }
        Finding f;
        f.critical = critical;
        f.path = path;
        f.detail = std::move(detail);
        f.category = std::move(category);
        f.line = line;
        out.push_back(std::move(f));
    };
    if (const auto issue = author_problem(w, p, work); !issue.empty()) add(true, work.file, issue, "autoria");
    for (const auto& [line, detail] : work.problems) add(true, work.file, detail, "composição inválida", line);
    if (!work.editorial.profile.empty()) {
        try {
            perfis::profile(w, work.editorial.profile);
        } catch (const Error& e) {
            add(true, work.file, e.what(), "perfil editorial");
        }
    }
    if (abstract_collision(work))
        add(true, work.file, "Resumo duplicado: escolha o da ficha ou o texto com o mesmo papel editorial.",
            "ficha editorial");
    if (!work.editorial.deadline_id.empty() && !editorial_deadline(w, p, work.editorial.deadline_id))
        add(false, work.file, "Vínculo de prazo ausente, repetido ou inválido. Confira a Agenda.",
            "planejamento editorial");
    const auto roster = origem::names(origem::read(w, p));
    for (const auto& [name, affiliation] : work.editorial.affiliations)
        if (std::find(roster.begin(), roster.end(), name) == roster.end())
            add(true, work.file, "Afiliação de pessoa fora da autoria histórica: " + name, "autoria");
    std::vector<const Section*> in;
    for (auto& s : work.sections)
        if (s.included) in.push_back(&s);
    if (in.empty()) {
        add(true, work.file, "Nenhum texto incluído: Tab leva aos disponíveis; i inclui.", "composição");
        for (Finding& f : out) f.id = finding_id(f);
        return out;
    }
    if (!work.written)
        add(false, work.file, "Arquivo único ainda não gravado: A grava as chamadas.", "composição");
    else if (work.legacy)
        add(false, work.file, "Arquivo de versão anterior, com links: A o regrava como chamadas.", "composição");
    else if (!work.current && work.schema == 0)
        add(false, work.file, "Esquema anterior: A grava os identificadores das chamadas.", "composição");
    else if (!work.current)
        add(false, work.file, "Chamadas desatualizadas: um título ou cabeçalho mudou. A regrava.", "composição");
    // An article states the length of an abstract of a journal; any other work, the project's.
    const std::string nature = work.kind.empty() ? w.project(p).nature : work.kind;
    const WorkKind* kind = work.kind.empty() ? nullptr : find_work_kind(work.kind);
    std::vector<std::string> drafts;
    std::set<std::string> promotion_checked;
    bool body = false, closed = false, post = false, chapters = false, sections = false;
    for (const Section* s : in) {
        if (s->missing) {
            add(true, work.file,
                source_path(s->path) + ": " +
                    (s->source_problem.empty() ? "Arquivo ausente: retire a chamada ou restaure o texto."
                                               : s->source_problem),
                "texto ausente", s->composition_line);
            continue;
        }
        const auto loc = group_path(s->path) ? work.file : source_path(s->path);
        const genres::Genre* g = form_of(*s);
        if (!g) g = &genres::plain_text();
        if (g->place == genres::Place::Opening && body)
            add(false, loc, std::string(g->label) + " depois do corpo da obra: ele abre a composição.", "ordem");
        if (g->place == genres::Place::Body && (closed || post))
            add(false, loc, std::string(g->label) + " depois da conclusão.", "ordem");
        if (g->place != genres::Place::Opening) body = true;
        if (g->place == genres::Place::Closing) {
            if (post) add(false, loc, "Conclusão depois de elementos pós-textuais.", "ordem");
            closed = true;
        }
        if (g->place == genres::Place::Postscript) post = true;
        chapters = chapters || (s->level == 1 && g->key == "capitulo");
        sections = sections || (s->level == 1 && g->key == "secao");
        if (kind && s->level == 1 && !kind->part.empty() && (g->key == "capitulo" || g->key == "secao") &&
            g->key != kind->part)
            add(false, loc,
                std::string(g->label) + " num " + text::fold(kind->label) + ": o formato esperado é " +
                    text::fold(genres::find(kind->part)->label) + ".",
                "formato");
        if (group_path(s->path)) {
            const auto pos = std::find_if(in.begin(), in.end(), [&](const Section* row) { return row == s; });
            if (pos + 1 == in.end() || (*(pos + 1))->level <= s->level)
                add(false, work.file, "Grupo sem conteúdo: " + s->display_title(), "estrutura", s->composition_line);
            continue;
        }
        if (promotion_checked.insert(loc).second) {
            const auto raw = files::load_beneath(w.project_path(p), loc);
            if (raw.ok()) try {
                    if (const auto record = promotion_record(raw.bytes)) {
                        const auto status = promotion_status(w, p, *record);
                        if (status.warning) add(rigor, loc, status.detail, "promoção editorial");
                    }
                } catch (const Error&) {
                    add(true, loc, "Proveniência de promoção inválida.", "promoção editorial");
                }
        }
        if (s->state != "pronto") drafts.push_back(files::stem(s->path));
        if (s->title_line == 0) add(false, loc, "Texto sem #+TITLE: a chamada usa o nome do arquivo.", "título");
        if (g->key == "resumo")
            for (const std::string& d : genres::abstract_findings(section_bytes(w, p, *s), nature))
                add(false, loc, d, "resumo");
    }
    for (const auto& block : compiled.blocks)
        if (block.kind == Kind::Error)
            add(true, block.origin.path, block.content, "compilação", block.origin.line);
        else if (block.kind == Kind::Figure && (block.figure.missing || block.figure.duplicate))
            add(true, block.origin.path,
                block.figure.missing ? "Figura ausente: " + block.figure.path : "Figura duplicada: " + block.figure.id,
                block.figure.missing ? "figura ausente" : "figura duplicada", block.origin.line);
    if (compiled.error && std::none_of(out.begin(), out.end(), [](const Finding& f) { return f.critical; }))
        add(true, work.file, "Erros na obra compilada: consulte o leitor.", "compilação");
    // Every citation, where it is (SCR-004): a key the Bibliotheca does not have, or retired, stops the export; an
    // old key, a missing source and an editorial notice are said (BIB-008), never changed.
    std::map<std::string, bib::Record> refs;
    try {
        for (bib::Record& r : bib::list(w, p)) refs[r.key] = std::move(r);
    } catch (const Error&) {
        add(true, "Bibliotheca/referencias.bib", "Não foi possível ler o acervo.", "bibliografia");
    }
    std::set<std::string> said, keys;
    const auto cite = [&](const std::string& key, const Source& where) {
        const auto it = refs.find(key);
        if (it == refs.end()) {
            add(true, where.path, "@" + key + " não está na Bibliotheca.", "chave ausente", where.line);
            return;
        }
        keys.insert(key);
        const bib::Record& r = it->second;
        if (!r.problem.empty()) {
            add(true, where.path, "Registro ilegível: @" + key + ".", "bibliografia", where.line);
            return;
        }
        if (r.retired()) {
            add(true, where.path, "@" + key + " foi retirada da Bibliotheca.", "referência retirada", where.line);
            return;
        }
        if (const std::string into = r.get("fundida_em"); !into.empty())
            add(false, where.path, "@" + key + " foi incorporada em @" + into + "; cite @" + into + ".", "chave antiga",
                where.line);
        if (!said.insert(key).second) return;  // once per reference: these are about the work, not the place
        if (r.missing)
            add(!r.legacy && !r.get("file").empty(), where.path,
                "@" + key + ": o arquivo da fonte falta na Bibliotheca.", "fonte ausente", where.line);
        const Json* e = r.data.find("editorial");
        if (e && e->is_object() && !e->str("situacao").empty() && e->str("situacao") != "sem-informacao")
            add(false, work.file,
                "@" + key + ": " + bib::editorial_label(e->str("situacao")) + bib::editorial_when(*e, false) +
                    ". Diga-o ao citar.",
                "editorial");
    };
    const auto privacy = [&](const std::string& content, const Source& origin) {
        int line = origin.line;
        for (const auto& text_line : text::lines(content)) {
            if (const auto problem = publication_problem(text_line); !problem.empty())
                add(true, origin.path, problem, "privacidade editorial", line);
            if (line > 0) ++line;
        }
    };
    const auto scan = [&](const std::string& content, const Source& origin) {
        privacy(content, origin);
        for (const markup::Token& t : markup::citation_groups(content)) {
            const Source where{origin.path,
                               origin.line + int(std::count(content.begin(), content.begin() + long(t.at), '\n'))};
            if (t.kind == markup::Token::Citation)
                cite(std::string(t.key), where);
            else if (t.kind == markup::Token::CiteGroup)
                for (const std::string& key : markup::cited_keys(content.substr(t.at, t.length), false))
                    cite(key, where);
        }
    };
    int ficha_line = 0;
    const auto composition_lines = text::lines(work.composition_bytes);
    for (size_t i = 0; i < composition_lines.size(); ++i)
        if (text::fold(text::trim(composition_lines[i])).starts_with("#+studium_ficha:")) {
            ficha_line = int(i + 1);
            break;
        }
    const Source ficha{work.file, ficha_line};
    privacy(compiled.title, ficha);
    const bool cover = std::any_of(work.sections.begin(), work.sections.end(), [](const Section& s) {
        return s.included && (s.path == "elemento:capa" || s.path == "elemento:folha-de-rosto");
    });
    if (cover) {
        const auto project = w.project(p);
        for (const auto& field :
             {project.institution, project.department, project.programme, project.advisor, project.co_advisor})
            privacy(field, ficha);
    }
    for (const auto& author : compiled.authors) privacy(author, ficha);
    scan(work.editorial.abstract, ficha);
    scan(work.editorial.keywords, ficha);
    for (const auto& [name, affiliation] : work.editorial.affiliations)
        if (std::find(compiled.authors.begin(), compiled.authors.end(), name) != compiled.authors.end())
            scan(affiliation, ficha);
    for (const auto& b : compiled.blocks) {
        if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote ||
            b.kind == Kind::Table)
            scan(b.content, b.origin);
        if (b.kind == Kind::Figure) {
            scan(b.figure.caption, b.origin);
            scan(b.figure.source, b.origin);
            if (!b.figure.missing) {
                if (!public_figure_path(b.figure.path) ||
                    (b.figure.format != "PNG" && b.figure.format != "JPEG" && b.figure.format != "SVG"))
                    add(true, b.origin.path, "Figura fora da área ou formato publicável (PNG, JPEG ou SVG).",
                        "privacidade editorial", b.origin.line);
                else if (b.figure.format == "SVG") {
                    try {
                        const auto svg = files::load_beneath(w.project_path(p), b.figure.path, 128u << 20);
                        if (!svg.ok()) throw Error("SVG ilegível ou acima do limite.");
                        edicoes::validate_svg(svg.bytes);
                    } catch (const Error& e) {
                        add(true, b.origin.path, e.what(), "privacidade editorial", b.origin.line);
                    }
                } else if (!b.figure.width || !b.figure.height)
                    add(true, b.origin.path, "Cabeçalho da figura inválido.", "figura inválida", b.origin.line);
            }
        } else {
            scan(b.caption, b.origin);
            if ((b.kind == Kind::Formula || b.kind == Kind::Code) && !literal_code(b)) privacy(b.content, b.origin);
        }
        privacy(b.label, b.origin);
        for (const auto& mark : b.index_marks) privacy(mark, b.origin);
    }
    for (const Term& t : compiled.glossary)
        if (t.uses || t.include) {
            const Source where{std::string(kGlossary), t.line};
            scan(t.definition, where);
            scan(t.source, where);
            privacy(t.term, where);
            privacy(t.abbreviation, where);
        }
    // Validate exactly the cited subset; this also detects duplicate, stale or ambiguous BibTeX keys.
    if (!keys.empty()) {
        try {
            const auto bib = files::load_beneath(w.project_path(p), "Bibliotheca/referencias.bib", 32u << 20);
            if (!bib.ok()) throw Error("Bibliografia não disponível: " + bib.reason());
            auto selected = edicoes::bibliography(bib.bytes, keys);
            if (const auto problem = publication_problem(selected); !problem.empty())
                add(true, "Bibliotheca/referencias.bib", problem, "privacidade editorial");
            if (selected_bibliography) *selected_bibliography = std::move(selected);
        } catch (const Error& e) {
            add(true, "Bibliotheca/referencias.bib", e.what(), "bibliografia");
        }
        std::vector<bib::Record> cited;
        for (const auto& key : keys)
            if (!refs.at(key).retired()) cited.push_back(refs.at(key));
        try {
            for (const auto& [key, states] :
                 bib::all_source_states(w, p, cited, rigor || selected_bibliography != nullptr))
                for (const auto& state : states)
                    if (state.current && state.state != "íntegra" && state.state != "ausente")
                        add(state.state != "sem SHA-256 registrado", "Bibliotheca/referencias.bib",
                            "@" + key + ": " + bib::source_sentence(state), "integridade da fonte");
        } catch (const Error&) {
            add(true, "Bibliotheca/referencias.bib", "Não foi possível conferir a integridade das fontes citadas.",
                "integridade da fonte");
        }
    }
    if (used_keys) *used_keys = keys;
    // What the texts bring from elsewhere (SCR-005): a note not classified, a pinned version with a newer one, and a
    // result whose experiment did not run or changed since.
    std::vector<investigatio::Experiment> experiments;
    try {
        experiments = investigatio::experiments(w, p);
    } catch (const Error&) {}
    for (const Transclusion& x : compiled.transclusions) {
        if (!x.problem.empty()) continue;  // already said by the compilation, at its line
        const std::string call = x.note.empty() ? x.target : x.note;
        if (!x.note.empty() && x.epistemic != "confirmado")
            add(false, x.from,
                x.epistemic == "nao-classificada" || x.epistemic.empty()
                    ? "Nota " + x.note + " sem estado epistêmico: confirme-a (notae estado " + x.note +
                          " confirmado) antes de submeter."
                    : "Nota " + x.note + " com estado " + x.epistemic + ": revise a fundamentação antes de submeter.",
                "estado epistêmico", x.line);
        if (!x.version.empty() && !x.newer.empty())
            add(false, x.from,
                call + " fixada em " + x.version +
                    (x.newer == "atual"     ? "; o texto mudou depois"
                     : x.newer == "ausente" ? "; o original não existe mais"
                                            : "; há " + x.newer) +
                    ". Para trazer o atual: scriptorium transclusao atualiza " + x.from + " " + std::to_string(x.line) +
                    ".",
                "transclusão fixada", x.line);
        const std::string prefix = "Investigatio/experimentos/";
        if (x.version.empty() && text::starts_with(x.target, prefix)) {
            const std::string id =
                text::upper(x.target.substr(prefix.size(), x.target.find('/', prefix.size()) - prefix.size()));
            for (const investigatio::Experiment& e : experiments)
                if (text::upper(e.id) == id) {
                    if (e.active.empty() && e.status != "executado")
                        add(false, x.from,
                            x.target + ": " + e.id + " está " + e.status + "; o resultado não vem de uma execução.",
                            "resultado", x.line);
                    else if (investigatio::currency(w, p, e).stale())
                        add(false, x.from, x.target + ": o resultado mudou desde a execução " + e.active + ".",
                            "resultado", x.line);
                }
        }
    }
    // The glossary (SCR-002): a definition no call uses, a term without definition, an abbreviation of two terms.
    std::map<std::string, std::vector<const Term*>> by_abbreviation;
    for (const Term& t : compiled.glossary) {
        if (t.uses == 0 && !t.include)
            add(false, std::string(kGlossary),
                "Definição não utilizada: " + t.term + ". Chame-a com [[gls:" + t.id + "]], ou marque :INCLUIR: t.",
                "glossário", t.line);
        if (t.definition.empty())
            add(false, std::string(kGlossary), "Termo sem definição: " + t.term + ".", "glossário", t.line);
        if (!t.abbreviation.empty()) by_abbreviation[text::plain(t.abbreviation)].push_back(&t);
    }
    for (const auto& [key, list] : by_abbreviation)
        if (list.size() > 1) {
            std::vector<std::string> names;
            for (const Term* t : list) names.push_back(t->term);
            add(false, std::string(kGlossary),
                "Sigla ambígua: " + list.front()->abbreviation + " é de " + text::join(names, " e de ") + ".",
                "sigla ambígua", list[1]->line);
        }
    // What the person marked as still without evidence: always said, never accepted; under rigor it stops.
    for (const Pending& pending : compiled.pending)
        add(false, pending.path, pending.text.empty() ? "Afirmação marcada como pendente." : pending.text,
            "pendência de fundamentação", pending.line);
    if (compiled.repeated_footnotes)
        add(false, work.file, "Rodapé com chamadas repetidas: exportação restrita a Org nesta versão.", "rodapé");
    if (compiled.inline_footnotes)
        add(false, work.file, "Rodapés inline preservados em Org, sem numeração no leitor.", "rodapé");
    if (chapters && sections) add(false, work.file, "A obra mistura capítulos de livro e seções de artigo.", "formato");
    if (!drafts.empty())
        add(false, work.file,
            text::count(long(drafts.size()), "texto ainda não está pronto", "textos ainda não estão prontos") + ": " +
                text::join(drafts, ", ") + ".",
            "estado");
    // The decisions of the person, then rigor.
    std::map<std::string, std::string> accepted;
    if (const files::Loaded l = files::load(safe(w, p, acceptances_file(work)), 1u << 20); !l.missing()) {
        bool read = false;
        if (l.ok()) try {
                const Json j = Json::parse_strict(l.bytes);
                if (const Json* list = j.find("aceites");
                    j.str("formato") == kAcceptances && list && list->kind() == Json::Kind::Array) {
                    read = j.num("versao_formato", 0) <= 1;
                    for (const Json& x : list->items()) {
                        const auto id = x.str("id");
                        const auto reason = text::trim(x.str("motivo"));
                        if (id.size() != 8 || reason.empty() || !accepted.emplace(id, reason).second) read = false;
                    }
                    if (!read) accepted.clear();
                }
            } catch (const std::exception&) {}
        if (!read)
            add(false, acceptances_file(work),
                "Os aceites desta obra não puderam ser lidos: os avisos aparecem como se não tivessem sido aceitos.",
                "aceites");
    }
    for (Finding& f : out) {
        f.id = finding_id(f);
        if (f.critical) continue;
        if (const auto it = accepted.find(f.id); it != accepted.end() && f.category != "pendência de fundamentação") {
            f.accepted = true;
            f.reason = it->second;
        } else if (rigor && rigorous(f.category)) {
            f.critical = true;
        }
    }
    // What stops first, then what is to be looked at, then what was accepted; in the order found within each.
    const auto rank = [](const Finding& f) { return f.critical ? 0 : f.accepted ? 2 : 1; };
    std::stable_sort(out.begin(), out.end(), [&](const Finding& x, const Finding& y) { return rank(x) < rank(y); });
    return out;
}
}  // namespace
std::vector<Finding> audit(const Workspace& w, const std::string& p, const Work& work) {
    return audit(w, p, work, false);
}
std::vector<Finding> audit(const Workspace& w, const std::string& p, const Work& work, bool rigor) {
    return audit_compiled(w, p, work, compile(w, p, work_address(work.slug)), rigor);
}
void accept(const Workspace& w, const std::string& p, const Work& work, const Finding& f, const std::string& reason,
            const std::string& author) {
    if (f.critical) throw Error("Um crítico não se aceita: resolva-o. " + f.detail);
    if (text::trim(reason).empty()) throw Error("Informe o motivo do aceite.");
    if (f.category == "pendência de fundamentação")
        throw Error(
            "Uma pendência de fundamentação se resolve no texto: tire a linha #+PENDENTE quando houver a fonte.");
    const std::string file = safe(w, p, acceptances_file(work));
    const files::Loaded before = files::load_for_change(file);
    Json top = before.missing() ? Json::object().set("formato", std::string(kAcceptances)).set("aceites", Json::array())
                                : Json::parse_strict(before.bytes);
    const Json* list = top.find("aceites");
    if (top.str("formato") != kAcceptances || !list || list->kind() != Json::Kind::Array)
        throw Error("Aceites da auditoria ilegíveis: " + acceptances_file(work) + ".");
    if (top.num("versao_formato", 0) > 1)
        throw Error("Os aceites em " + acceptances_file(work) +
                    " são de um Studium mais novo: este os lê, mas não os altera.");
    Json kept = Json::array();
    for (const Json& x : list->items())
        if (x.str("id") != f.id) kept.push(x);
    kept.push(Json::object()
                  .set("id", f.id)
                  .set("categoria", f.category)
                  .set("arquivo", f.path)
                  .set("detalhe", f.detail)
                  .set("motivo", reason)
                  .set("por", author)
                  .set("em", iso_now()));
    top.set("versao_formato", 1).set("aceites", std::move(kept));
    files::make_directories(files::parent(file));
    files::replace(file, top.dump(2) + "\n", before);
}
std::vector<Material> library(const Workspace& w, const std::string& p) {
    std::vector<Material> out;
    for (const auto& i : dicionario::catalogue(w, p).items)
        if (i.usable && !i.insertion.empty()) out.push_back({i.id, i.type, i.title, i.path, i.insertion});
    return out;
}

namespace {
// The version of Pandoc, as `pandoc --version` says it in its first line: "pandoc 3.1.3".
struct Version {
    int major = 0, minor = 0, patch = 0;
    std::string text = "desconhecida";
    bool at_least(int a, int b) const { return major > a || (major == a && minor >= b); }
};
Version pandoc_version(const std::string& pandoc) {
    Version v;
    const auto o = process::capture({pandoc, "--version"}, {}, {}, 10000);
    const std::vector<std::string> first = text::words(text::lines(o.out).empty() ? "" : text::lines(o.out)[0]);
    if (first.size() < 2) return v;
    v.text = first[1];
    const std::vector<std::string> parts = text::split(first[1], '.');
    const auto number = [&](size_t i) { return i < parts.size() ? integer(parts[i]) : 0; };
    v.major = number(0), v.minor = number(1), v.patch = number(2);
    return v;
}
// What a format cannot carry of the work (SCR-010): said, never hidden.
std::vector<std::string> representation_losses(const Manuscript& m, const std::string& fmt) {
    bool figures = false, svg = false, formulas = false, tables = false;
    for (const Block& b : m.blocks) {
        figures = figures || b.kind == Kind::Figure;
        svg = svg || (b.kind == Kind::Figure && files::extension(b.figure.path) == ".svg");
        formulas = formulas || b.kind == Kind::Formula;
        tables = tables || b.kind == Kind::Table;
    }
    std::vector<std::string> out;
    if (fmt == "txt") {
        if (figures) out.push_back("as figuras saem só com a legenda");
        if (formulas) out.push_back("as fórmulas saem como texto LaTeX");
        if (tables) out.push_back("as tabelas saem em texto, sem a grade");
    }
    if (fmt == "html" && formulas) out.push_back("as fórmulas saem em HTML simples, sem MathJax");
    if ((fmt == "docx" || fmt == "odt") && svg) out.push_back("figuras SVG podem não abrir em editores mais antigos");
    if ((fmt == "tex" || fmt == "html") && figures)
        out.push_back("as figuras ficam como arquivos ao lado, por caminho");
    if (!m.index.empty() && (fmt == "txt" || fmt == "html" || fmt == "odt" || fmt == "docx"))
        out.push_back("o índice remissivo diz as seções, sem páginas: este formato não tem paginação final");
    if (!m.index.empty() && fmt == "org")
        out.push_back("o índice fica nas marcas #+INDEX, e o Emacs o pagina pelo LaTeX");
    return out;
}
// A term as \\index reads it, as Org passes it: "deriva!relógio" is a subentry. Only what would break the LaTeX goes.
std::string latex_index(std::string_view term) {
    std::string out;
    for (char ch : term)
        if (ch != '{' && ch != '}' && ch != '\\' && ch != '\n') out += ch;
    return out;
}
// "" when the file is what the format is; otherwise what is wrong. Never an empty or broken file as a success.
std::string invalid_output(const std::string& path, const std::string& fmt, bool figures) {
    const files::Loaded l = files::load(path, 512u << 20);
    if (!l.ok() || l.bytes.empty()) return "o arquivo saiu vazio";
    const std::string& b = l.bytes;
    if (fmt == "pdf" &&
        (!b.starts_with("%PDF-") || b.rfind("%%EOF") == std::string::npos || b.rfind("%%EOF") + 1024 < b.size()))
        return "o PDF não está completo";
    if (fmt == "odt" && (!b.starts_with("PK\x03\x04") ||
                         b.find("mimetypeapplication/vnd.oasis.opendocument.text") == std::string::npos ||
                         b.find("content.xml") == std::string::npos))
        return "o ODT não é um documento OpenDocument";
    if (fmt == "docx" && (!b.starts_with("PK\x03\x04") || b.find("word/document.xml") == std::string::npos ||
                          b.find("[Content_Types].xml") == std::string::npos))
        return "o DOCX não é um documento do Word";
    if (figures && ((fmt == "docx" && b.find("word/media/") == std::string::npos) ||
                    (fmt == "odt" && b.find("Pictures/") == std::string::npos)))
        return "o documento não contém as figuras esperadas";
    if (fmt == "html" && b.find("<html") == std::string::npos) return "o HTML não tem documento";
    if (fmt == "tex" &&
        (b.find("\\begin{document}") == std::string::npos || b.find("\\end{document}") == std::string::npos))
        return "o LaTeX não tem documento completo";
    if ((fmt == "txt" || fmt == "html" || fmt == "tex") && b.find('\0') != std::string::npos)
        return "o texto tem bytes nulos";
    return {};
}
Result export_main(Context& c, const Arguments& a, bool preview = false, edicoes::Capture* frozen = nullptr) {
    auto p = c.need_project(), base = c.workspace.project_path(p);
    const std::string slug = chosen(c, a);
    const Work publication = work(c.workspace, p, slug);
    const auto requested_format = preview ? std::string("pdf") : text::fold(a.get("formato", "org"));
    const auto selector = a.get("exemplar", publication.editorial.exemplar);
    const bool latex_request = requested_format == "tex" || requested_format == "latex" || requested_format == "pdf";
    if (a.has("exemplar") && !selector.empty() && !latex_request)
        throw Error("Exemplaria é para LaTeX/PDF; outros formatos conservam os modelos próprios.");
    if (latex_request && !selector.empty() && !frozen) return exemplaria::publish(c, a, preview);
    std::optional<exemplaria::Choice> exemplar;
    if (latex_request && !selector.empty()) {
        if (!a.has("autorizar-modelo")) throw Error("Exemplar requer --autorizar-modelo nesta operação.");
        if (a.has("sem-isolamento")) throw Error("Exemplaria não pode ser executado sem isolamento.");
        if (a.has("modelo")) throw Error("Não combine modelo ODT/DOCX com Exemplaria.");
        exemplar = exemplaria::choice(c.workspace, selector);
    }

    if (const auto issue = author_problem(c.workspace, p, publication); !issue.empty()) throw Error(issue);
    auto m = compile(c.workspace, p, work_address(slug));
    const auto after_compile = work(c.workspace, p, slug);
    if (after_compile.composition_bytes != publication.composition_bytes ||
        after_compile.editorial != publication.editorial || after_compile.title != publication.title ||
        after_compile.kind != publication.kind || after_compile.citation != publication.citation ||
        after_compile.toc_depth != publication.toc_depth || after_compile.authors != publication.authors)
        throw Error("A ficha ou composição mudou durante a compilação. Repita a exportação.");
    if (m.authors != publication.authors) throw Error("A autoria mudou durante a compilação. Repita a exportação.");
    // Audit the exact compiled content and hold the selected bibliography for the converter.
    c.step("auditoria da obra");  // the stages of an export are named, not counted (UI-CMD-011)
    std::set<std::string> audited_keys;
    std::string audited_bibliography;
    {
        int stops = 0;
        std::string first;
        for (const Finding& f :
             audit_compiled(c.workspace, p, publication, m, a.has("rigor"), &audited_keys, &audited_bibliography))
            if (f.critical && stops++ == 0)
                first = f.path + (f.line ? ":" + std::to_string(f.line) : "") + ", " + f.detail;
        if (stops)
            throw Error("Exportação bloqueada: " + text::count(stops, "crítico", "críticos") + " (" + first +
                        "). Consulte scriptorium composicao audita" + (a.has("rigor") ? " --rigor" : "") + ".");
    }
    if (m.error || m.blocks.empty()) throw Error("Manuscrito vazio ou com erros de compilação.");
    auto fmt = preview ? std::string("pdf") : text::fold(a.get("formato", "org"));
    if (fmt == "latex") fmt = "tex";
    if (fmt == "odf") fmt = "odt";
    if (fmt != "org" && fmt != "tex" && fmt != "pdf" && fmt != "txt" && fmt != "odt" && fmt != "docx" && fmt != "html")
        throw Error("Formato: org, tex, pdf, txt, odt, docx ou html.");
    if (frozen && a.has("modelo") && fmt != "odt" && fmt != "docx") throw Error("Modelo externo: use ODT ou DOCX.");
    if (fmt != "org" && m.repeated_footnotes)
        throw Error("O conversor duplica rodapés chamados mais de uma vez. Exporte em Org ou revise as chamadas.");
    const auto dir = frozen ? frozen->folder : safe(c.workspace, p, "Scriptorium/Exportacoes");
    const auto preview_dir = preview ? files::safe(c.workspace.root(), ".studium/previas/" + p) : std::string();
    const auto dest = preview ? files::safe(preview_dir, slug + ".pdf") : "Scriptorium/Exportacoes/" + slug + "." + fmt;
    const auto target = frozen ? dir + "/manuscrito." + fmt : preview ? dest : safe(c.workspace, p, dest);
    const auto target_before = files::stamp(target);
    if (!preview && target_before && !a.has("confirmar")) throw Error("Exportação já existe. Use --confirmar.");
    const auto publish = [&](const std::string& staged) {
        files::WriteLock lock(target);
        if (files::stamp(target) != target_before)
            throw Error("O destino mudou durante a exportação. A versão concorrente foi preservada.");
        if (target_before)
            files::rename(staged, target);
        else
            files::rename_new(staged, target);
    };
    files::make_directories(dir);
    if (preview) files::make_directories(preview_dir);
    std::optional<perfis::Profile> profile;
    const auto profile_id = a.get("perfil", publication.editorial.profile);
    if (!profile_id.empty()) profile = perfis::profile(c.workspace, profile_id);
    const auto language =
        publication.editorial.language.empty() && profile ? profile->language : publication.editorial.language;
    if (!language_tag(language)) throw Error("Idioma inválido no perfil editorial.");
    if (profile && !language.empty()) profile->language = language;
    const auto norm = a.get("norma", publication.citation_explicit      ? publication.citation
                                     : profile && !profile->csl.empty() ? profile->csl
                                                                        : publication.citation);
    if (frozen) {
        frozen->info.set("formato", fmt)
            .set("arquivo", "manuscrito." + fmt)
            .set("titulo", m.title)
            .set("tipo", publication.kind)
            .set("norma", norm)
            .set("perfil", profile_id)
            .set("idioma", language)
            .set("composicao_sha256", sha256(publication.composition_bytes))
            .set("studium", kVersion);
        if (profile) {
            Json variables = Json::array();
            for (const auto& v : perfis::latex_variables(*profile)) variables.push(v);
            frozen->info.set("perfil_versao", profile->version).set("perfil_variaveis", std::move(variables));
        }
    }
    c.step("composição do texto");
    std::string out = "#+TITLE: " + m.title + "\n";
    if (!language.empty()) out += "#+LANGUAGE: " + language + "\n";
    if (fmt == "org")
        for (const auto& name : m.authors) out += "#+AUTHOR: " + name + "\n";
    // The index (SCR-002): Emacs pages an Org export through LaTeX, as the LaTeX and the PDF do here.
    if (fmt == "org" && !m.index.empty()) out += "#+LATEX_HEADER: \\usepackage{makeidx}\n#+LATEX_HEADER: \\makeindex\n";
    out += "\n";
    // The terms, in the order of their first call: the first call says the whole term (SCR-002).
    std::vector<const Term*> used;
    for (const Block& b : m.blocks)
        if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote ||
            b.kind == Kind::Table)
            for (const markup::Token& t : markup::manuscript_tokens(b.content))
                if (t.kind == markup::Token::Term)
                    for (const Term& term : m.glossary)
                        if (term.id == t.key && std::find(used.begin(), used.end(), &term) == used.end())
                            used.push_back(&term);
    std::vector<const Term*> listed = used;
    for (const Term& term : m.glossary)
        if (term.include && std::find(listed.begin(), listed.end(), &term) == listed.end()) listed.push_back(&term);
    const auto ordered = [&](std::vector<const Term*> list, bool by_abbreviation) {
        if (m.glossary_order != "uso")
            std::sort(list.begin(), list.end(), [&](const Term* a, const Term* b) {
                return text::plain(by_abbreviation ? a->abbreviation : a->term) <
                       text::plain(by_abbreviation ? b->abbreviation : b->term);
            });
        return list;
    };
    std::vector<const Term*> abbreviations;
    for (const Term* t : ordered(listed, true))
        if (!t->abbreviation.empty()) abbreviations.push_back(t);
    // The elements the work placed (SCR-003); the lists of SCR-002 go to their usual place otherwise.
    std::set<std::string> placed;
    for (const Block& b : m.blocks)
        if (b.kind == Kind::Heading && element_path(b.key)) placed.insert(b.key.substr(kElement.size()));
    const bool latex = fmt == "tex" || fmt == "pdf";
    const std::string page_break = latex ? "#+LATEX: \\newpage\n"
                                   : fmt == "docx"
                                       ? "#+BEGIN_EXPORT openxml\n<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>\n"
                                         "#+END_EXPORT\n"
                                       : "";
    const auto abbreviation_list = [&] {
        std::string list = "* Lista de abreviaturas e siglas\n" + std::string(kUnnumbered);
        for (const Term* t : abbreviations) list += "- " + t->abbreviation + " :: " + t->term + "\n";
        return list + "\n";
    };
    if (!abbreviations.empty() && !placed.count("lista-siglas")) out += abbreviation_list();
    std::set<std::string> introduced;
    bool cite = false;
    std::set<std::string> citation_keys;
    auto normalize_citations = [&](const std::string& content) {
        std::string r;
        size_t pos = 0;
        for (const markup::Token& v : markup::citation_groups(content)) {
            const size_t at = v.at;
            const std::string whole = content.substr(at, v.length);
            r += content.substr(pos, at - pos);
            pos = at + v.length;
            if (v.kind == markup::Token::CiteGroup) {
                r += whole;
                for (const auto& key : markup::cited_keys(whole, false)) citation_keys.insert(key);
                cite = true;
                continue;
            }
            if (at && (markup::is_letter(content[at - 1]) || markup::is_digit(content[at - 1]))) {  // an e-mail
                r += whole;
                continue;
            }
            auto key = std::string(v.key);
            std::string suffix;
            while (!key.empty() && (key.back() == '.' || key.back() == ':') &&
                   std::none_of(m.citations.begin(), m.citations.end(), [&](auto& ref) { return ref.key == key; })) {
                suffix = key.back() + suffix;
                key.pop_back();
            }
            citation_keys.insert(key);
            r += "[cite:@" + key + "]" + suffix;
            cite = true;
        }
        r += content.substr(pos);
        return r;
    };
    const Project project = c.workspace.project(p);
    const std::string year = std::to_string(Moment::now().date.year());
    // The text of a generated element, in its place (SCR-003).
    const auto element_text = [&](const std::string& key) -> std::string {
        if (key == "capa" || key == "folha-de-rosto") {
            std::vector<std::string> lines;
            if (key == "capa")
                for (const std::string& x : {project.institution, project.department, project.programme})
                    if (!x.empty()) lines.push_back(text::upper(x));
            for (const std::string& name : m.authors) lines.push_back(name);
            lines.push_back("*" + m.title + "*");
            if (key == "folha-de-rosto") {
                std::string nature;
                for (const Nature& n : natures())
                    if (n.key == (publication.kind.empty() ? project.nature : publication.kind))
                        nature = std::string(n.label);
                if (!nature.empty() && !project.programme.empty())
                    lines.push_back(nature + " apresentado ao " + project.programme +
                                    (project.institution.empty() ? "" : " da " + project.institution) +
                                    ", como requisito parcial.");
                if (!project.advisor.empty()) lines.push_back("Orientação: " + project.advisor);
                if (!project.co_advisor.empty()) lines.push_back("Coorientação: " + project.co_advisor);
            }
            lines.push_back(year);
            return (latex ? "#+LATEX: \\thispagestyle{empty}\n" : "") + std::string("#+BEGIN_CENTER\n") +
                   text::join(lines, "\n\n") + "\n#+END_CENTER\n" + page_break + "\n";
        }
        const auto heading = [](const std::string& title) { return "* " + title + "\n" + std::string(kUnnumbered); };
        if (key == "sumario") {
            if (latex)
                return "#+LATEX: \\setcounter{tocdepth}{" + std::to_string(std::min(publication.toc_depth, 5)) +
                       "}\n#+LATEX: \\tableofcontents\n" + page_break + "\n";
            if (fmt == "org") return "#+TOC: headlines " + std::to_string(publication.toc_depth) + "\n\n";
            std::string list = heading("Sumário");
            for (const Block& h : m.blocks)
                if (h.kind == Kind::Heading && h.heading_level <= publication.toc_depth && !element_path(h.key))
                    list += std::string(size_t(h.heading_level - 1) * 2, ' ') + "- " + h.content + "\n";
            return list + "\n";
        }
        if (key == "lista-figuras" || key == "lista-tabelas") {
            const bool figures = key == "lista-figuras";
            if (latex) return std::string(figures ? "#+LATEX: \\listoffigures\n" : "#+LATEX: \\listoftables\n") + "\n";
            std::string list = heading(figures ? "Lista de figuras" : "Lista de tabelas");
            for (const Object& o : objects(m))
                if (o.kind == (figures ? "Figura" : "Tabela"))
                    list += "- " + (o.label.empty() ? o.kind + " " + o.number : object_call(m, o.label)) +
                            (o.caption.empty() ? "" : " — " + o.caption) + "\n";
            return list + "\n";
        }
        if (key == "lista-siglas") return abbreviations.empty() ? std::string() : abbreviation_list();
        if (key == "referencias") {
            if (fmt == "org") return heading("Referências") + "#+PRINT_BIBLIOGRAPHY:\n\n";
            return heading("Referências") + "#+begin_refs\n#+end_refs\n\n";
        }
        return {};
    };
    // Public front matter remains visible in every format, after initial cover pages.
    std::string front;
    const auto& ed = publication.editorial;
    const auto lang = text::fold(ed.language.substr(0, ed.language.find('-')));
    const auto local = [&](std::string_view pt, std::string_view en, std::string_view es, std::string_view fr) {
        return std::string(lang == "en" ? en : lang == "es" ? es : lang == "fr" ? fr : pt);
    };
    const auto mapped = [&](std::string_view f, std::string_view value) {
        if (!exemplar || !exemplar->maps(f)) return false;
        if (!markup::citation_groups(value).empty())
            throw Error("Campo mapeado contém citação; mantenha-o no corpo de redação ou adapte sem esse marcador.");
        return true;
    };
    for (const auto& author : m.authors)
        if (const auto it = ed.affiliations.find(author);
            it != ed.affiliations.end() && !mapped("AFILIACOES", it->second))
            front += local("Afiliação", "Affiliation", "Afiliación", "Affiliation") + " (" + author +
                     "): " + it->second + "\n\n";
    if (!ed.abstract.empty() && !mapped("RESUMO", ed.abstract))
        front += "* " + local("Resumo", "Abstract", "Resumen", "Résumé") + "\n" + std::string(kUnnumbered) +
                 ed.abstract + "\n\n";
    if (!ed.keywords.empty() && !mapped("PALAVRAS_CHAVE", ed.keywords))
        front += local("Palavras-chave", "Keywords", "Palabras clave", "Mots-clés") + ": " + ed.keywords + "\n\n";
    front = normalize_citations(front);
    bool front_written = false, annex_started = false;
    std::set<std::string> annex_calls;
    if (exemplar && exemplar->maps("ANEXOS")) {
        std::set<std::string> annex_parents;
        for (const auto& section : publication.sections)
            if (section.included) {
                const auto role = section.editorial_role();
                const bool annex = role == "anexo" || role == "apendice" || annex_parents.count(section.parent_id);
                if (annex) {
                    if (section.id.empty()) throw Error("Migre as chamadas antes de mapear anexos.");
                    annex_parents.insert(section.id);
                    annex_calls.insert(section.id);
                } else if (!annex_calls.empty()) {
                    throw Error("Para @@ANEXOS@@, apêndices e anexos devem formar a sequência final da obra.");
                }
            }
    }
    for (auto& b : m.blocks) {
        if (!front_written && b.key != "elemento:capa" && b.key != "elemento:folha-de-rosto") {
            out += front;
            front_written = true;
        }
        if (!annex_started && annex_calls.count(b.key)) {
            out += "#+LATEX: \\studiumannexboundary\n\n";
            annex_started = true;
        }
        if (b.kind == Kind::Heading && element_path(b.key)) {
            const std::string key = b.key.substr(kElement.size());
            if (key == "glossario" || key == "indice")
                out += "#+STUDIUM_LUGAR: " + key + "\n";  // filled below, once every call is known
            else
                out += element_text(key);
            continue;
        }
        if (b.kind == Kind::Figure) {
            auto& f = b.figure;
            out += "#+CAPTION: " + normalize_citations(f.caption) +
                   (f.source.empty() ? "" : " (" + normalize_citations(f.source) + ")") + "\n#+LABEL: " + f.id +
                   "\n[[file:" +
                   (frozen ? frozen->figure(base, f.path) : files::relative(dir, safe(c.workspace, p, f.path))) +
                   "]]\n\n";
            continue;
        }
        auto content = b.content;
        if (b.kind == Kind::Text || b.kind == Kind::Heading || b.kind == Kind::Verse || b.kind == Kind::Quote ||
            b.kind == Kind::Table) {
            content = normalize_citations(content);
            // Every call to an object becomes its number (SCR-001): "Figura 03", "Tabela 2", "Equação (1)".
            std::string called;
            size_t last = 0;
            for (const markup::Token& t : markup::manuscript_tokens(content)) {
                std::string call;
                if (t.kind == markup::Token::Term) {
                    for (const Term& term : m.glossary)
                        if (term.id == t.key) call = term_call(term, introduced.insert(term.id).second);
                } else if (t.kind == markup::Token::Figure || t.kind == markup::Token::Object) {
                    call = object_call(m, (t.kind == markup::Token::Figure ? "fig:" : "") + std::string(t.key));
                }
                if (call.empty()) continue;
                called += content.substr(last, t.at - last) + call;
                last = t.at + t.length;
            }
            content = called + content.substr(last);
        }
        // The marks of the index stay where they were: as LaTeX for the pages, as Org for Emacs.
        for (const std::string& mark : b.index_marks) {
            if (fmt == "tex" || fmt == "pdf") out += "#+LATEX: \\index{" + latex_index(mark) + "}\n";
            if (fmt == "org") out += "#+INDEX: " + mark + "\n";
        }
        // A table or a code with a caption carries it, and its label, to the converter.
        if ((b.kind == Kind::Table || b.kind == Kind::Code || b.kind == Kind::Formula) && !b.caption.empty())
            out += "#+CAPTION: " + normalize_citations(b.caption) + "\n";
        if ((b.kind == Kind::Table || b.kind == Kind::Code || b.kind == Kind::Formula) && !b.label.empty())
            out += "#+LABEL: " + b.label + "\n";
        out += (b.kind == Kind::Heading ? text::repeat("*", std::max(1, b.heading_level)) + " " : "") + content + "\n";
        if (b.kind == Kind::Heading && b.unnumbered) out += kUnnumbered;
        out += "\n";
    }
    if (!front_written) out += front;
    // The glossary and the index close the work, or go where the work placed them.
    std::string glossary_text, index_text;
    if (!listed.empty()) {
        glossary_text += "* Glossário\n" + std::string(kUnnumbered);
        for (const Term* t : ordered(listed, false))
            glossary_text += "- " + t->term + (t->abbreviation.empty() ? "" : " (" + t->abbreviation + ")") +
                             " :: " + (t->definition.empty() ? "sem definição." : normalize_citations(t->definition)) +
                             (t->source.empty() ? "" : " Fonte: " + normalize_citations(t->source) + ".") + "\n";
        glossary_text += "\n";
    }
    if (!m.index.empty()) {
        if (fmt == "tex" || fmt == "pdf" || fmt == "org") {
            index_text += "#+BEGIN_EXPORT latex\n\\printindex\n#+END_EXPORT\n";
        } else {
            std::map<std::string, std::pair<std::string, std::vector<std::string>>> by;
            for (const IndexEntry& e : m.index) {
                auto& [term, sections] = by[text::plain(e.term)];
                if (term.empty()) {
                    term = e.term;  // a subentry, "deriva!relógio", reads "deriva, relógio"
                    for (size_t at = term.find('!'); at != std::string::npos; at = term.find('!', at))
                        term.replace(at, 1, ", ");
                }
                if (std::find(sections.begin(), sections.end(), e.section) == sections.end())
                    sections.push_back(e.section);
            }
            index_text += "* Índice remissivo\n" + std::string(kUnnumbered);
            for (const auto& [key, entry] : by)
                index_text += "- " + entry.first + " :: " + text::join(entry.second, "; ") + "\n";
        }
    }
    for (const auto& [key, body] : {std::pair<std::string, const std::string*>{"glossario", &glossary_text},
                                    std::pair<std::string, const std::string*>{"indice", &index_text}}) {
        const std::string mark = "#+STUDIUM_LUGAR: " + key + "\n";
        if (const size_t at = out.find(mark); at != std::string::npos)
            out.replace(at, mark.size(), *body);
        else
            out += *body;
    }
    // What this format cannot carry is said before anything is written (SCR-010).
    std::vector<std::string> losses = representation_losses(m, fmt);
    if (exemplar && profile)
        losses.push_back(
            "o modelo LaTeX governa a diagramação; o perfil de página não é aplicado; CSL permanece independente");
    if (exemplar)  // EXM-008: what both would generate, said before anything is written
        for (auto& conflict :
             exemplaria::conflicts(*exemplar, out, placed.count("capa") || placed.count("folha-de-rosto"),
                                   !ed.abstract.empty() && !exemplar->maps("RESUMO"),
                                   !ed.keywords.empty() && !exemplar->maps("PALAVRAS_CHAVE")))
            losses.push_back(std::move(conflict));
    if (exemplar && profile)  // EXM-017: the model sets the page; the profile's rules are still counted
        for (const perfis::Check& x : perfis::check(c.workspace, p, *profile, slug))
            if (x.result == "viola")
                losses.push_back("perfil " + profile->id + ": " + x.text +
                                 (x.detail.empty() ? "" : " (" + x.detail + ")"));
    if (latex && placed.count("sumario") && publication.toc_depth > 5)
        losses.push_back("o sumário LaTeX padrão inclui até cinco níveis");
    const std::string failures = preview ? files::safe(preview_dir, "falhas/" + slug + ".pdf")
                                         : "Scriptorium/Exportacoes/falhas/" + slug + "." + fmt;
    const auto failure_folder = preview ? failures : safe(c.workspace, p, failures);
    const auto done = [&](const std::string& said) {
        if (frozen) {
            Json notices = Json::array();
            for (const auto& loss : losses) notices.push(loss);
            frozen->info.set("avisos", std::move(notices));
            Result r;
            r.message = losses.empty() ? "Insumos preservados." : text::join(losses, "; ");
            return r;
        }
        if (files::exists(failure_folder)) files::remove_tree(failure_folder);
        const auto report = said + (losses.empty() ? "" : " Neste formato: " + text::join(losses, "; ") + ".");
        if (preview) {
            Result r;
            r.message = report;
            r.json = Json::object().set("arquivo", dest).set("obra", slug).set("mensagem", report);
            if (c.interactive || a.has("abrir")) {
                r.view = target;
                r.view_background = true;
            }
            return r;
        }
        record_change(c, "Scriptorium: exportar manuscrito", {dest});
        return changed(report);
    };
    // The text that goes to Pandoc reads no other file: a directive that would include one stops here.
    // Nor a file outside the project: a link to one would be read and carried into a DOCX or an ODT.
    std::string literal;  // inside a source or example block, a directive is only text
    for (const std::string& line : text::lines(out)) {
        const std::string t = text::fold(text::trim(line));
        if (!literal.empty()) {
            if (t.starts_with(literal)) literal.clear();
            continue;
        }
        if (t.starts_with("#+begin_src") || t.starts_with("#+begin_example")) {
            literal = t.starts_with("#+begin_src") ? "#+end_src" : "#+end_example";
            continue;
        }
        for (size_t at = line.find("[[file:"); at != std::string::npos; at = line.find("[[file:", at + 7)) {
            const size_t end = line.find(']', at + 7);
            const std::string link = line.substr(at + 7, end == std::string::npos ? end : end - at - 7);
            const std::string full = files::normalize(files::join(dir, link));
            const bool declared = frozen
                                      ? std::any_of(frozen->figures.begin(), frozen->figures.end(),
                                                    [&](const auto& f) { return f.second == link; })
                                      : std::any_of(m.blocks.begin(), m.blocks.end(), [&](const Block& b) {
                                            return b.kind == Kind::Figure && files::join(base, b.figure.path) == full;
                                        });
            if (!declared || link.empty() || link[0] == '/' || link[0] == '~')
                throw Error("Vínculo não declarado como figura. Revise a composição.");
        }
        if (t.starts_with("#+include:") || t.starts_with("#+setupfile:"))
            throw Error("O texto pede a inclusão de outro arquivo. Use #+TRANSCLUIR no texto.");
    }
    if (citation_keys != audited_keys)
        throw Error("As citações do texto exportado divergem da auditoria. Revise os campos editoriais.");
    if (fmt == "org" && !frozen) {
        const files::Temporary staging(dir);
        const auto file = staging.path() + "/manuscrito.org";
        files::write_new(file, out);
        publish(file);
        return done("Exportação: " + dest + ".");
    }
    std::string csl;
    if (!norm.empty()) {
        std::string id = norm;
        for (auto& [label, key] : bib::installed_styles(base))
            if (text::plain(label) == text::plain(norm) || key == norm) id = key;
        auto candidate = safe(c.workspace, p, "Bibliotheca/Estilos/" + id + ".csl");
        if (files::is_file(candidate))
            csl = candidate;
        else if (cite)
            throw Error("Instale o estilo CSL antes de exportar: " + norm +
                        ". A exportação anterior continua como estava.");
    }
    std::string frozen_bib;
    if (frozen) {
        if (cite) {
            if (citation_keys.empty()) throw Error("Não foi possível identificar as chaves citadas.");
            frozen->put("referencias.bib", audited_bibliography);
            frozen_bib = dir + "/referencias.bib";
        }
        if (!csl.empty()) {
            frozen->copy(base, files::relative(base, csl), "estilo.csl");
            csl = dir + "/estilo.csl";
        }
        if (fmt == "org" && cite) {
            out = "#+BIBLIOGRAPHY: referencias.bib\n" +
                  (csl.empty() ? std::string() : "#+CITE_EXPORT: csl estilo.csl\n") + out;
        }
        frozen->put("fonte.org", out);
        if (fmt == "org") {
            files::write_new(target, out);
            return done("Edição Org.");
        }
    }
    if (exemplar) {
        const auto r = exemplaria::render(c, a, *frozen, *exemplar, publication, m, cite, placed.count("referencias"),
                                          !m.index.empty());
        if (r.failed()) throw Error(r.message);
        return done(r.message);
    }
    auto pandoc = process::which("pandoc");
    if (pandoc.empty()) throw Error("Instale pandoc para exportar neste formato.");
    const Version version = pandoc_version(pandoc);
    if (frozen && cite && csl.empty() && version.at_least(2, 11)) {
        process::Options options;
        options.cancel = c.stop;
        options.timeout = std::chrono::seconds(10);
        options.max_output = 2u << 20;
        const auto style = process::run({pandoc, "--print-default-data-file", "default.csl"}, options);
        if (!style.ok() || style.truncated || style.out.find("<style") == std::string::npos)
            throw Error("Não foi possível preservar o CSL padrão do Pandoc. Escolha um estilo local.");
        frozen->put("estilo.csl", style.out);
        csl = dir + "/estilo.csl";
    }
    std::string engine;
    if (fmt == "pdf") {
        for (const char* name : {"pdflatex", "xelatex", "lualatex"})
            if (engine.empty()) engine = process::which(name);
        if (engine.empty())
            throw Error("PDF pede o LaTeX (pdflatex, xelatex ou lualatex). Exporte em tex ou odt, ou instale-o.");
    }
    // The work of the converter happens away from the texts, so that an isolated run sees them only read-only.
    const std::string scratch = frozen    ? files::parent(dir)
                                : preview ? preview_dir
                                          : safe(c.workspace, p, ".studium/exportacao");
    files::make_directories(scratch);
    const files::Temporary area(scratch);
    const std::string& work = area.path();
    auto output = work + "/manuscrito." + fmt;
    const std::string source = (frozen ? dir : work) + "/fonte.org";
    if (!frozen) files::write_new(source, out);
    // Org reads repeated AUTHOR keywords as a single inline value; pass structured author metadata to Pandoc.
    Json names = Json::array();
    for (const auto& name : m.authors) names.push(name);
    const auto metadata_file = (frozen ? dir : work) + "/autoria.json";
    Json pandoc_metadata = Json::object().set("author", std::move(names));
    if (!language.empty()) pandoc_metadata.set("lang", language);
    if (!publication.editorial.keywords.empty()) {
        Json keywords = Json::array();
        for (const auto& keyword : text::split(publication.editorial.keywords, ';'))
            if (const auto clean = text::trim(keyword); !clean.empty()) keywords.push(clean);
        pandoc_metadata.set("keywords", std::move(keywords));
    }
    if (frozen)
        frozen->put("autoria.json", pandoc_metadata.dump());
    else
        files::write_new(metadata_file, pandoc_metadata.dump());
    // An index with pages (SCR-002): makeidx in the preamble; a PDF then goes through LaTeX by latexmk, which runs
    // makeindex between the passes. Without latexmk the PDF has no index, and the message says so.
    const bool paged_index = !m.index.empty() && (fmt == "tex" || fmt == "pdf");
    const std::string latexmk = paged_index && fmt == "pdf" ? process::which("latexmk") : std::string();
    if (paged_index && fmt == "pdf" && latexmk.empty())
        losses.push_back("o índice remissivo não sai neste PDF: falta o latexmk, que o pagina");
    const std::string tex_step = work + "/manuscrito.tex";
    std::vector<std::string> cmd{pandoc,
                                 "--from=org",
                                 "--standalone",
                                 "--output=" + (latexmk.empty() ? output : tex_step),
                                 "--resource-path=" + dir + (frozen ? "" : ":" + base),
                                 "--metadata-file=" + metadata_file,
                                 source};
    if (fmt == "tex" || !latexmk.empty())
        cmd.push_back("--to=latex");
    else if (fmt == "txt")
        cmd.push_back("--to=plain");
    if (fmt == "pdf" && latexmk.empty()) cmd.push_back("--pdf-engine=" + engine);
    if (paged_index) {
        const std::string header = "\\usepackage{makeidx}\n\\makeindex\n";
        if (frozen)
            frozen->put("indice.tex", header);
        else
            files::write_new(work + "/indice.tex", header);
        cmd.push_back("--include-in-header=" + (frozen ? dir : work) + "/indice.tex");
    }
    if (cite) {
        auto bibfile = frozen ? frozen_bib : work + "/referencias.bib";
        if (!frozen) files::write_new(bibfile, audited_bibliography);
        if (placed.count("referencias") && fmt != "org") {  // the list goes where the work placed it
            const std::string filter =
                "function Div(el)\n  if el.classes:includes('refs') then el.identifier = 'refs' end\n"
                "  return el\nend\n";
            if (frozen)
                frozen->put("referencias.lua", filter);
            else
                files::write_new(work + "/referencias.lua", filter);
            cmd.push_back("--lua-filter=" + (frozen ? dir : work) + "/referencias.lua");
        }
        if (version.at_least(2, 11)) {
            cmd.push_back("--citeproc");
        } else if (const std::string filter = process::which("pandoc-citeproc"); !filter.empty()) {
            cmd.push_back("--filter=" + filter);
        } else {
            throw Error("As citações pedem o Pandoc 2.11 ou mais novo (este é " + version.text +
                        "), ou o pandoc-citeproc. A exportação anterior continua como estava.");
        }
        cmd.push_back("--bibliography=" + bibfile);
        if (!csl.empty()) cmd.push_back("--csl=" + csl);
    }
    if ((fmt == "pdf" || fmt == "tex") && profile) {
        for (const std::string& v : perfis::latex_variables(*profile)) cmd.push_back(v);
    } else if (fmt == "pdf" || fmt == "tex") {
        cmd.push_back("-V");
        cmd.push_back("papersize:a4");
        auto n = text::plain(norm);
        if (n == "abnt" || n == "associacao-brasileira-de-normas-tecnicas") {
            for (auto v : {"geometry:top=3cm,bottom=2cm,left=3cm,right=2cm", "fontsize:12pt", "linestretch:1.5"}) {
                cmd.push_back("-V");
                cmd.push_back(v);
            }
        } else if (n == "apa") {
            for (auto v : {"geometry:margin=1in", "fontsize:12pt", "linestretch:2"}) {
                cmd.push_back("-V");
                cmd.push_back(v);
            }
        }
    }
    if (profile && !a.has("modelo") && (fmt == "odt" || fmt == "docx")) {
        // The form of a DOCX or an ODT is in a model document: the person's, beside the profile.
        const std::string model = files::join(c.workspace.root(), "Templates/Perfis/" + profile->id + "." + fmt);
        if (files::is_file(model)) {
            if (frozen) frozen->copy(c.workspace.root(), files::relative(c.workspace.root(), model), "modelo." + fmt);
            cmd.push_back("--reference-doc=" + (frozen ? dir + "/modelo." + fmt : model));
        } else
            losses.push_back("a forma da página do perfil " + profile->id +
                             " só vale em DOCX e ODT com um modelo em "
                             "Templates/Perfis/" +
                             profile->id + "." + fmt);
    }
    if (a.has("modelo")) {
        if (fmt != "odt" && fmt != "docx") throw Error("Modelo externo: use ODT ou DOCX.");
        auto model = safe(c.workspace, p, a.get("modelo"));
        if (!files::is_file(model)) throw Error("Modelo ausente.");
        if (frozen) frozen->copy(base, a.get("modelo"), "modelo." + fmt);
        cmd.push_back("--reference-doc=" + (frozen ? dir + "/modelo." + fmt : model));
    }
    // Isolated where Bubblewrap can (SCR-010, TUT-002): the system and the folders of the texts read-only, no home,
    // no network; only the folder of the work is written. Where it cannot, the converter runs as the person, and the
    // message says so; the checks of the text above hold in both. The isolated run sees the system folders only: a
    // converter installed in the home or in /opt runs as the person too, said, rather than failing as missing.
    std::string why = isolamento::missing();
    std::vector<std::string> tools = {pandoc, engine, latexmk};
    for (const std::string& arg : cmd)
        if (text::starts_with(arg, "--filter=")) tools.push_back(arg.substr(9));  // pandoc-citeproc, before 2.11
    for (const std::string& tool : tools) {
        if (!why.empty() || tool.empty()) continue;
        const std::string real = files::resolved(tool);
        if (!text::starts_with(real, "/usr/") && !text::starts_with(real, "/bin/") &&
            !text::starts_with(real, "/sbin/"))
            why = files::name(tool) + " está em " + files::parent(real.empty() ? tool : real) +
                  ", fora das pastas do sistema que a execução isolada vê";
    }
    // The TeX programs that latexmk calls by name are beside it (a TeX Live in /usr/local/texlive included).
    const std::string tex_bin = files::parent(files::resolved(latexmk.empty() ? engine : latexmk));
    if ((frozen || a.has("rigor")) && !why.empty() && !a.has("sem-isolamento"))
        throw Error("Conversor sem isolamento: " + why + ". Use --sem-isolamento somente para conteúdo confiável.");
    if (frozen) {
        frozen->info.set("isolado", why.empty());
        Json versions = Json::object(), recipe = Json::array();
        for (const auto& tool : tools) {
            if (tool.empty()) continue;
            process::Options opt;
            opt.timeout = std::chrono::seconds(10);
            opt.max_output = 4096;
            opt.cancel = c.stop;
            const auto v = process::run({tool, "--version"}, opt);
            versions.set(files::name(tool),
                         v.ok() ? text::trim(v.out.substr(0, v.out.find('\n'))) : "não identificada");
        }
        frozen->info.set("ferramentas", std::move(versions));
        for (auto arg : cmd) {
            for (const auto& [path, replacement] :
                 {std::pair{dir, std::string(".")}, std::pair{work, std::string("trabalho")}})
                if (const auto at = arg.find(path); at != std::string::npos) arg.replace(at, path.size(), replacement);
            if (arg == pandoc) arg = "pandoc";
            recipe.push(arg);
        }
        frozen->info.set("conversao", std::move(recipe));
        if (!latexmk.empty())
            frozen->info.set("segunda_etapa",
                             "latexmk -pdf -interaction=nonstopmode -halt-on-error -no-shell-escape manuscrito.tex");
        if (c.stopped()) throw Error("Congelamento cancelado.");
    }
    const auto run_tool = [&](const std::vector<std::string>& argv) {
        isolamento::Job job;
        job.argv = argv;
        job.work = work;
        if (!tex_bin.empty() && why.empty()) job.env.emplace_back("PATH", tex_bin + ":/usr/local/bin:/usr/bin:/bin");
        if (frozen) {
            job.read_only.push_back(dir);
            job.env.emplace_back("TEXINPUTS", dir + "//:");
        } else {
            // Pandoc resolves ../figuras against Exportacoes. On Linux the intermediate directory must
            // exist even when the following component is "..". Create it without exposing prior exports.
            job.empty_dirs.push_back(dir);
            for (const auto& block : m.blocks)
                if (block.kind == Kind::Figure) job.read_only.push_back(safe(c.workspace, p, block.figure.path));
            if (!csl.empty()) job.read_only.push_back(csl);
            for (const auto& arg : cmd)
                if (text::starts_with(arg, "--reference-doc=")) job.read_only.push_back(arg.substr(16));
        }
        job.cancel = c.stop;
        for (const char* tex : {"/var/lib/texmf", "/etc/texmf", "/usr/share/texmf"}) job.read_only.emplace_back(tex);
        job.limits.wall = std::chrono::seconds(600);
        job.limits.cpu_seconds = 600;
        job.limits.memory = 4ull << 30;
        job.limits.file = 512ull << 20;
        // RLIMIT_NPROC is not a per-job process quota. Use the standard Studium ceiling:
        // a tighter limit can prevent even ordinary subprocesses in a busy desktop session.
        job.limits.outputs = 1ull << 30;
        job.max_output = 1u << 20;
        return why.empty() ? isolamento::run(job) : isolamento::run_local(job);
    };
    if (frozen && !latexmk.empty()) {
        for (const auto& [path, name] : frozen->figures) {
            const auto to = work + "/" + name;
            files::make_directories(files::parent(to));
            files::copy_verified(dir + "/" + name, to);
        }
    }
    c.step(fmt == "pdf" && latexmk.empty() ? "conversão e compilação pelo Pandoc" : "conversão pelo Pandoc");
    process::Output res = run_tool(cmd);
    if (res.ok() && !latexmk.empty()) {
        c.step("compilação pelo latexmk");
        res = run_tool(
            {latexmk, "-pdf", "-interaction=nonstopmode", "-halt-on-error", "-no-shell-escape", "manuscrito.tex"});
    }
    const std::string isolation = why.empty() ? "" : " Sem isolamento: " + why + ".";
    // What the converter received and said stays for a look when it fails; the previous export is untouched.
    const auto failed = [&](const std::string& why) {
        if (frozen) return Error(why + " Nenhuma edição foi criada.");
        const std::string& folder = failure_folder;
        try {
            if (files::exists(folder)) files::remove_tree(folder);
            files::make_directories(folder);
            files::write_new(folder + "/fonte.org", out);
            files::write_new(folder + "/diagnostico.txt", "Pandoc " + version.text + ", formato " + fmt + "\n\n" +
                                                              text::clip(res.err + "\n" + res.out, 65536) + "\n");
        } catch (const Error&) {}
        return Error(why + " A exportação anterior continua como estava; o que o conversor recebeu e disse está em " +
                     failures + ".");
    };
    // An SVG figure becomes a PNG or a PDF through rsvg-convert, which not every system has: said, with the remedy.
    const bool svg_left = res.err.find("rsvg-convert") != std::string::npos;
    const std::string svg_hint = " Instale o rsvg-convert (no Mint, Ubuntu ou Debian: sudo apt install librsvg2-bin).";
    if (res.code != 0 || !files::is_file(output))
        throw failed("Falha na exportação Pandoc: " + text::clip(res.err.empty() ? res.out : res.err, 300) + "." +
                     (svg_left ? svg_hint : ""));
    const bool figures =
        std::any_of(m.blocks.begin(), m.blocks.end(), [](const Block& b) { return b.kind == Kind::Figure; });
    const bool svg = std::any_of(m.blocks.begin(), m.blocks.end(),
                                 [](const Block& b) { return b.kind == Kind::Figure && b.figure.format == "SVG"; });
    // Pandoc versions vary: some preserve SVG, some replace an unresolvable figure with a textual
    // description and still exit successfully. Do not publish a document with that known loss.
    const std::string diagnostic = text::fold(res.err);
    const bool missing_image = figures && (fmt == "docx" || fmt == "odt" || fmt == "pdf") &&
                               (diagnostic.find("could not fetch resource") != std::string::npos ||
                                diagnostic.find("replacing image with description") != std::string::npos ||
                                diagnostic.find("could not load image") != std::string::npos);
    const bool svg_converter_missing = svg && process::which("rsvg-convert").empty();
    const std::string invalid =
        missing_image ? "o conversor não conseguiu incorporar uma figura" : invalid_output(output, fmt, figures);
    if (!invalid.empty())
        throw failed("O conversor terminou, mas " + invalid + "." +
                     (svg_left || svg_converter_missing ? svg_hint : ""));

    // A warning of the converter does not lose the export, now that the audit stops at a citation it would not
    // find (before 0.19.0 every warning failed it): it is said, and the file is the one the converter made.
    if (svg_left || (svg_converter_missing && (fmt == "docx" || fmt == "odt")))
        losses.push_back(
            "confira a compatibilidade das figuras SVG: rsvg-convert ausente ou não utilizado (no Mint, Ubuntu ou "
            "Debian: sudo apt install librsvg2-bin)");
    std::vector<std::string> warnings;
    for (const std::string& line : text::lines(res.err))
        if (text::starts_with(line, "[WARNING]") && line.find("rsvg-convert") == std::string::npos &&
            std::find(warnings.begin(), warnings.end(), line) == warnings.end())
            warnings.push_back(line);
    if (!warnings.empty())
        losses.push_back("o Pandoc avisou: " + text::clip(text::trim(warnings.front().substr(9)), 160) +
                         (warnings.size() > 1 ? " (e mais " + std::to_string(warnings.size() - 1) + ")" : ""));
    publish(output);
    return done(std::string(preview ? "Prévia PDF: " : "Exportação: ") + dest + "." + isolation);
}
}  // namespace
Result frozen_export(Context& c, const Arguments& a, edicoes::Capture& capture) {
    return export_main(c, a, false, &capture);
}
std::vector<Command> manuscript_commands() {
    return {
        {"scriptorium composicao ficha",
         "",
         "",
         "Consulta ou altera a ficha editorial da obra",
         {{"idioma", "", "<código>", "idioma da obra; vazio usa o perfil/conversor"},
          {"resumo", "", "<texto>", "resumo publicável em texto simples; vazio retira"},
          {"palavras-chave", "", "<texto>", "palavras-chave separadas por ponto e vírgula"},
          {"objetivo", "", "<texto>", "objetivo editorial privado"},
          {"perfil", "", "<id>", "perfil local de formatação; vazio retira"},
          {"exemplar", "", "<id/versao/adaptador>", "modelo LaTeX local; vazio retira"},
          {"prazo", "", "<id>", "ID persistente de tarefa/marco da Agenda; vazio desvincula"},
          {"meta", "", "<n>", "meta de palavras do manuscrito; 0 ou vazio retira"},
          {"revisao", "", "<sha256>", "conferência da composição antes de gravar"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             auto& e = wk.editorial;
             const auto before = e;
             if (a.has("revisao") && a.get("revisao") != sha256(wk.composition_bytes))
                 throw Error("A composição mudou desde a abertura da ficha. Reabra e confira.");
             if (a.has("idioma")) e.language = text::trim(a.get("idioma"));
             if (a.has("resumo")) e.abstract = editorial_text(a.get("resumo"), "Resumo", 4000);
             if (a.has("palavras-chave")) e.keywords = editorial_text(a.get("palavras-chave"), "Palavras-chave", 600);
             if (a.has("objetivo")) e.objective = editorial_text(a.get("objetivo"), "Objetivo", 1000);
             if (a.has("perfil")) {
                 const auto profile = text::trim(a.get("perfil"));
                 e.profile = profile.empty() ? "" : perfis::profile(c.workspace, profile).id;
             }
             if (a.has("exemplar")) {
                 e.exemplar = text::trim(a.get("exemplar"));
                 if (!e.exemplar.empty()) exemplaria::choice(c.workspace, e.exemplar);
             }
             if (a.has("prazo")) {
                 e.deadline_id = text::trim(a.get("prazo"));
                 if (!e.deadline_id.empty() && e.deadline_id != before.deadline_id &&
                     !editorial_deadline(c.workspace, p, e.deadline_id))
                     throw Error("Prazo: informe o ID completo de uma tarefa ou marco não recorrente da Agenda.");
             }
             if (a.has("meta")) {
                 const auto goal = text::trim(a.get("meta"));
                 e.word_goal = goal.empty() ? 0 : integer(goal, -1);
             }
             validate_editorial(e);
             if (e != before) {
                 if (abstract_collision(wk))
                     throw Error("Já há um resumo incluído com o mesmo papel; use somente uma das fontes.");
                 save_work(c, wk, "Scriptorium: ficha editorial");
                 return changed("Ficha editorial gravada.");
             }
             const auto deadline = editorial_deadline(c.workspace, p, e.deadline_id);
             const auto m = compile(c.workspace, p, work_address(wk.slug));
             Result r;
             r.heads = {"Campo", "Valor"};
             r.rows = {{"Obra", wk.title},
                       {"Idioma", e.language},
                       {"Resumo", e.abstract},
                       {"Palavras-chave", e.keywords},
                       {"Objetivo editorial", e.objective},
                       {"Perfil", e.profile},
                       {"Exemplar", e.exemplar},
                       {"Prazo", deadline                ? deadline->date.br() + " · " + deadline->title
                                 : e.deadline_id.empty() ? ""
                                                         : "vínculo inválido"},
                       {"ID do prazo", e.deadline_id},
                       {"Palavras", std::to_string(m.words)},
                       {"Meta de palavras", e.word_goal ? std::to_string(e.word_goal) : ""}};
             for (const auto& [author, affiliation] : e.affiliations)
                 r.rows.push_back({"Afiliação: " + author, affiliation});
             r.json = Json::object()
                          .set("obra", wk.slug)
                          .set("titulo", wk.title)
                          .set("ficha", editorial_json(e))
                          .set("palavras", m.words)
                          .set("prazo", deadline ? deadline->date.iso() : "")
                          .set("prazo_valido", e.deadline_id.empty() || deadline.has_value());
             return r;
         }},
        {"scriptorium composicao afiliacao",
         "",
         "<autor>",
         "Define ou retira uma afiliação pública de um autor da obra",
         {{"valor", "", "<texto>", "afiliação pública; pode conter várias instituições"},
          {"retirar", "", "", "retira a afiliação, não o autor"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             const auto name = single_line(a.rest(), "Autor");
             if (a.has("valor") == a.has("retirar")) throw UsageError("Informe --valor ou --retirar.");
             if (a.has("retirar")) {
                 if (!wk.editorial.affiliations.erase(name)) {
                     Result r;
                     r.message = "Nenhuma afiliação registrada para este autor.";
                     return r;
                 }
             } else {
                 if (std::find(wk.authors.begin(), wk.authors.end(), name) == wk.authors.end())
                     throw Error("Inclua o autor na obra antes de definir sua afiliação.");
                 const auto value = editorial_text(a.get("valor"), "Afiliação", 400);
                 if (value.empty()) throw Error("Informe a afiliação ou use --retirar.");
                 wk.editorial.affiliations[name] = value;
             }
             save_work(c, wk, "Scriptorium: afiliação editorial");
             return changed("Afiliação editorial atualizada.");
         }},
        {"scriptorium autoria lista",
         "",
         "",
         "Lista os autores da obra em ordem de publicação",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             Result r;
             r.heads = {"Ordem", "Autor"};
             r.json = Json::array();
             int n = 0;
             for (const auto& name : wk.authors) {
                 r.rows.push_back({std::to_string(++n), name});
                 r.json.push(Json::object().set("ordem", n).set("autor", name));
             }
             r.message = wk.authors_explicit ? "Autoria própria da obra." : "Autoria herdada do projeto.";
             return r;
         }},
        {"scriptorium autoria define",
         "",
         "<nome> ...",
         "Define a lista ordenada dos autores desta obra; não altera a origem",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             wk.authors.clear();
             for (const auto& name : a.words) wk.authors.push_back(single_line(name, "Autor"));
             wk.authors_explicit = true;
             if (const auto issue = author_problem(c.workspace, p, wk); !issue.empty()) throw Error(issue);
             save_work(c, wk, "Scriptorium: autoria editorial da obra");
             return changed(text::count(wk.authors.size(), "autor definido", "autores definidos") + ".");
         }},
        {"scriptorium autoria herda",
         "",
         "",
         "Volta a usar a autoria do projeto nesta obra",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             wk.authors_explicit = false;
             wk.authors = origem::names(origem::read(c.workspace, p));
             save_work(c, wk, "Scriptorium: restaurar herança de autoria");
             return changed("Autoria herdada do projeto.");
         }},
        {"scriptorium novas",
         "",
         "<título> ...",
         "Cria vários arquivos independentes de redação",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             std::set<std::string> used;
             std::vector<std::pair<std::string, std::string>> create;
             for (auto& t : a.words) {
                 auto title = single_line(t, "Título"), path = section_path(title, "");
                 if (!manuscript_path(path) || files::stem(path).empty() || !used.insert(path).second ||
                     files::exists(safe(c.workspace, p, path)))
                     throw Error("Identificador repetido ou inválido: " + path);
                 create.emplace_back(path, title);
             }
             if (create.empty()) throw Error("Informe títulos.");
             // The composition is written before the files exist, so they stay out of it.
             auto current = work(c.workspace, p);
             if (!current.written) save_work(c, current);
             std::vector<std::string> paths;
             for (auto& [path, title] : create) {
                 files::write_new(safe(c.workspace, p, path), "#+TITLE: " + title + "\n\n");
                 paths.push_back(path);
             }
             record_change(c, "Scriptorium: criar arquivos de redação", paths);
             return changed(text::count(paths.size(), "arquivo criado", "arquivos criados"));
         }},
        {"scriptorium compoe",
         "",
         "<arquivo>",
         "Altera a composição sem modificar os textos",
         {{"acao", "", "<ação>", "incluir, excluir, subir, descer, promover, rebaixar ou mover"},
          {"pai", "", "<id>", "chamada pai para incluir ou mover"},
          {"raiz", "", "", "reincluir na raiz, sem restaurar o pai anterior"},
          {"subarvore", "", "", "retirar ou reincluir também as chamadas descendentes"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             if (!current.problems.empty()) throw Error("Corrija as chamadas inválidas no arquivo da composição.");
             auto& v = current.sections;
             auto it = std::find_if(v.begin(), v.end(), [&](auto& s) { return matches(s, a.word(0)); });
             if (it == v.end()) throw Error("Arquivo não encontrado.");
             auto action = a.get("acao");
             identify(current);
             if (a.has("pai") && action != "incluir" && action != "mover") throw Error("--pai exige incluir ou mover.");
             if (a.has("pai") && a.has("raiz")) throw Error("Escolha --pai ou --raiz.");
             if (action == "mover" && !a.has("pai") && !a.has("raiz"))
                 throw Error("Indique --pai ou --raiz para mover a chamada.");
             if (a.has("subarvore") && action != "incluir" && action != "excluir")
                 throw Error("--subarvore exige incluir ou excluir.");
             if (action == "incluir") {
                 if (it->missing) throw Error("Arquivo ausente.");
                 if (it->included && a.has("pai")) throw Error("Chamada já incluída. Use --acao mover.");
                 if (!it->included) {
                     auto s = *it;
                     s.included = true;
                     std::vector<Section> branch;
                     if (a.has("subarvore")) {
                         std::map<std::string, std::vector<const Section*>> children;
                         for (const auto& row : v)
                             if (!row.included && !row.parent_id.empty()) children[row.parent_id].push_back(&row);
                         const auto collect = [&](auto&& self, const Section& parent, int depth) -> void {
                             if (depth > 6) throw Error("Subárvore retirada ultrapassa seis níveis.");
                             const auto found = children.find(parent.id);
                             if (found == children.end()) return;
                             for (const Section* child : found->second) {
                                 if (child->missing) throw Error("Arquivo ausente: " + child->path);
                                 auto restored = *child;
                                 restored.included = true;
                                 restored.level = depth;
                                 restored.parent_id.clear();
                                 branch.push_back(std::move(restored));
                                 self(self, *child, depth + 1);
                             }
                         };
                         collect(collect, s, 1);
                     }
                     std::set<std::string> restoring{s.id};
                     for (const auto& child : branch) restoring.insert(child.id);
                     // An unregistered candidate may have no ID; only remove its own row.
                     if (s.id.empty())
                         v.erase(it);
                     else
                         std::erase_if(v, [&](const Section& row) { return restoring.count(row.id) != 0; });
                     const auto end = std::find_if(v.begin(), v.end(), [](auto& x) { return !x.included; });
                     auto at = end;
                     if (a.has("pai") || (!s.parent_id.empty() && !a.has("raiz"))) {
                         const auto parent_key = a.get("pai", s.parent_id);
                         const auto parent =
                             std::find_if(v.begin(), end, [&](const auto& x) { return matches(x, parent_key); });
                         if (parent == end)
                             throw Error("Chamada pai não incluída: " + parent_key + ". Reinclua-a ou use --raiz.");
                         s.level = parent->level + 1;
                         at = std::find_if(parent + 1, end, [&](const auto& x) { return x.level <= parent->level; });
                     } else {
                         s.level = 1;
                         at = std::find_if(v.begin(), end,
                                           [&](auto& x) { return x.level == 1 && rank_of(x) > rank_of(s); });
                     }
                     s.parent_id.clear();
                     for (auto& child : branch) child.level += s.level;
                     branch.insert(branch.begin(), std::move(s));
                     v.insert(at, std::make_move_iterator(branch.begin()), std::make_move_iterator(branch.end()));
                 }
             } else if (action == "excluir" || action == "subir" || action == "descer" || action == "promover" ||
                        action == "rebaixar" || action == "mover") {
                 if (!it->included && action == "excluir" && a.has("subarvore"))
                     return [] {
                         Result r;
                         r.message = "Chamada já retirada.";
                         return r;
                     }();
                 if (!it->included) throw Error("Inclua o arquivo primeiro.");
                 const auto n = std::find_if(v.begin(), v.end(), [](const auto& x) { return !x.included; });
                 const auto last = std::find_if(it + 1, n, [&](const auto& x) { return x.level <= it->level; });
                 if (action == "excluir") {
                     if (last != it + 1 && !a.has("subarvore"))
                         throw Error("A chamada possui subseções. Use --subarvore para retirar o conjunto.");
                     std::vector<Section> removed;
                     for (auto node = it; node != last; ++node) {
                         Section row = *node;
                         row.included = false;
                         if (row.level > 1) {
                             auto parent = node;
                             do {
                                 --parent;
                             } while (parent != v.begin() && parent->level >= row.level);
                             row.parent_id = parent->id;
                         }
                         removed.push_back(std::move(row));
                     }
                     v.erase(it, last);
                     v.insert(v.end(), std::make_move_iterator(removed.begin()),
                              std::make_move_iterator(removed.end()));
                 } else if (action == "mover") {
                     std::vector<Section> branch(it, last);
                     if (a.has("pai") && std::any_of(branch.begin(), branch.end(),
                                                     [&](const auto& row) { return matches(row, a.get("pai")); }))
                         throw Error("A chamada não pode ser movida para dentro da própria subárvore.");
                     v.erase(it, last);
                     const auto end = std::find_if(v.begin(), v.end(), [](const auto& x) { return !x.included; });
                     int level = 1;
                     auto at = end;
                     if (a.has("pai")) {
                         const auto parent =
                             std::find_if(v.begin(), end, [&](const auto& x) { return matches(x, a.get("pai")); });
                         if (parent == end) throw Error("Chamada pai não incluída.");
                         level = parent->level + 1;
                         at = std::find_if(parent + 1, end, [&](const auto& x) { return x.level <= parent->level; });
                     } else {
                         at = std::find_if(v.begin(), end, [&](const auto& x) {
                             return x.level == 1 && rank_of(x) > rank_of(branch.front());
                         });
                     }
                     const int delta = level - branch.front().level;
                     for (auto& node : branch) node.level += delta;
                     v.insert(at, std::make_move_iterator(branch.begin()), std::make_move_iterator(branch.end()));
                 } else if (action == "subir") {
                     auto previous = it;
                     if (previous != v.begin()) {
                         --previous;
                         while (previous != v.begin() && previous->level > it->level) --previous;
                     }
                     if (previous != it && previous->level == it->level) std::rotate(previous, it, last);
                 } else if (action == "descer") {
                     if (last != n && last->level == it->level) {
                         const auto next =
                             std::find_if(last + 1, n, [&](const auto& x) { return x.level <= it->level; });
                         std::rotate(it, last, next);
                     }
                 } else if (action == "rebaixar") {
                     auto previous = it;
                     if (previous != v.begin()) {
                         --previous;
                         while (previous != v.begin() && previous->level > it->level) --previous;
                     }
                     if (previous == it || previous->level != it->level)
                         throw Error("Rebaixar exige uma chamada irmã anterior.");
                     for (auto child = it; child != last; ++child) ++child->level;
                 } else {
                     if (it->level == 1) throw Error("A chamada já está na raiz.");
                     // Move after all remaining siblings of the old parent, so their own parent does not change.
                     const int original = it->level;
                     const auto after_parent = std::find_if(last, n, [&](const auto& x) { return x.level < original; });
                     for (auto child = it; child != last; ++child) --child->level;
                     std::rotate(it, last, after_parent);
                 }
             } else
                 throw Error("Ação inválida.");
             save_work(c, current, "Scriptorium: composição final", action == "excluir");
             return changed("Composição atualizada.");
         }},
        {"scriptorium composicao fragmentos",
         "",
         "<arquivo>",
         "Lista as âncoras CUSTOM_ID de um texto de redação",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto path = a.word(0);
             if (!manuscript_path(path) || path.find("::") != path.npos)
                 throw Error("Informe um texto Org do Scriptorium.");
             const auto loaded = files::load(safe(c.workspace, c.need_project(), path));
             if (!loaded.ok()) throw Error("Texto de origem indisponível: " + path);
             const auto& raw = loaded.bytes;
             Result r;
             r.heads = {"CUSTOM_ID", "Linha", "Título", "Situação"};
             r.json = Json::array();
             for (const auto& f : fragments(raw)) {
                 // Do not include the contents or title of a private/invalid anchor in the catalogue.
                 r.rows.push_back({f.id, std::to_string(f.line), f.problem.empty() ? f.title : "",
                                   f.problem.empty() ? "disponível" : f.problem});
                 r.json.push(Json::object()
                                 .set("id", f.id)
                                 .set("linha", f.line)
                                 .set("titulo", f.problem.empty() ? f.title : "")
                                 .set("problema", f.problem));
             }
             if (r.rows.empty())
                 r.message = "Nenhuma âncora. Defina CUSTOM_ID em uma gaveta de propriedades de um cabeçalho Org.";
             return r;
         }},
        {"scriptorium composicao fragmento",
         "",
         "<arquivo> <CUSTOM_ID>",
         "Inclui uma subárvore Org por âncora persistente",
         {kWorkOption,
          {"pai", "", "<id>", "chamada pai; raiz por padrão"},
          {"papel", "", "<papel>", "papel editorial do fragmento"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const auto path = a.word(0) + "::#" + a.word(1);
             if (a.words.size() != 2 || !fragment_address(path))
                 throw Error("Informe um texto Org e um CUSTOM_ID válido.");
             auto wk = work(c.workspace, p, chosen(c, a));
             auto s = anchored(c.workspace, p, path);
             if (s.missing) throw Error(s.source_problem);
             s.role = a.get("papel");
             if (!s.role.empty() && !editorial_role_allowed(genres::find(s.role)))
                 throw Error("Papel editorial inválido.");
             auto& v = wk.sections;
             if (std::any_of(v.begin(), v.end(), [&](const Section& row) { return row.path == path; }))
                 throw Error("Fragmento já registrado. Use scriptorium compoe para reincluir ou mover.");
             s.included = true;
             const auto end = std::find_if(v.begin(), v.end(), [](const Section& row) { return !row.included; });
             auto at = end;
             if (a.has("pai")) {
                 const auto parent =
                     std::find_if(v.begin(), end, [&](const Section& row) { return matches(row, a.get("pai")); });
                 if (parent == end) throw Error("Chamada pai não incluída.");
                 s.level = parent->level + 1;
                 at = std::find_if(parent + 1, end, [&](const Section& row) { return row.level <= parent->level; });
             } else
                 at = std::find_if(v.begin(), end,
                                   [&](const Section& row) { return row.level == 1 && rank_of(row) > rank_of(s); });
             v.insert(at, std::move(s));
             save_work(c, wk, "Scriptorium: incluir fragmento editorial");
             return changed("Fragmento incluído: " + path + ".");
         }},
        {"scriptorium composicao grupo",
         "",
         "<título>",
         "Cria um grupo editorial sem arquivo próprio, para organizar outras chamadas",
         {kWorkOption,
          {"id", "", "<identificador>", "identificador local do grupo; derivado do título por padrão"},
          {"papel", "", "<papel>", "parte, capitulo, secao (padrão) ou subsecao"},
          {"pai", "", "<id>", "chamada pai; raiz por padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             const auto title = single_line(a.rest(), "Título do grupo");
             const auto slug = a.get("id", text::slug(title));
             const auto path = std::string(kGroup) + slug;
             if (!valid_group_path(path)) throw Error("Identificador do grupo inválido (até 64 caracteres).");
             const auto role = a.get("papel", "secao");
             if (!group_role(role)) throw Error("Papel de grupo: parte, capitulo, secao ou subsecao.");
             auto& v = wk.sections;
             if (std::any_of(v.begin(), v.end(), [&](const Section& s) { return s.path == path; }))
                 throw Error("Grupo já registrado: " + path + ". Reinclua a chamada se estiver retirada.");
             auto group = group_section(path, title, role, true);
             const auto end = std::find_if(v.begin(), v.end(), [](const Section& s) { return !s.included; });
             auto at = end;
             if (a.has("pai")) {
                 const auto parent =
                     std::find_if(v.begin(), end, [&](const Section& s) { return matches(s, a.get("pai")); });
                 if (parent == end) throw Error("Chamada pai não incluída.");
                 group.level = parent->level + 1;
                 at = std::find_if(parent + 1, end, [&](const Section& s) { return s.level <= parent->level; });
             } else
                 at = std::find_if(v.begin(), end,
                                   [&](const Section& s) { return s.level == 1 && rank_of(s) > rank_of(group); });
             v.insert(at, std::move(group));
             save_work(c, wk, "Scriptorium: criar grupo editorial");
             return changed("Grupo editorial criado: " + path + ".");
         }},
        {"scriptorium composicao sumario",
         "",
         "<níveis>",
         "Define a profundidade do sumário desta obra (1 a 6); G inclui o elemento",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             const int n = integer(a.word(0));
             if (n < 1 || n > 6 || std::to_string(n) != a.word(0))
                 throw Error("Profundidade do sumário: inteiro de 1 a 6.");
             wk.toc_depth = n;
             save_work(c, wk, "Scriptorium: profundidade do sumário");
             return changed("Sumário: " + text::count(n, "nível", "níveis") + ".");
         }},
        {"scriptorium composicao elemento",
         "",
         "<elemento>",
         "Põe na obra um elemento que o Studium gera na exportação: capa, folha-de-rosto, sumario, lista-figuras, "
         "lista-tabelas, lista-siglas, referencias, glossario ou indice",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const genres::Genre* g = genres::element(text::slug(a.word(0)));
             if (!g) {
                 std::vector<std::string> keys;
                 for (const genres::Genre& e : genres::elements()) keys.emplace_back(e.key);
                 throw Error("Elemento: " + text::join(keys, ", ") + ".");
             }
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             auto& v = current.sections;
             const std::string path = std::string(kElement) + std::string(g->key);
             if (std::any_of(v.begin(), v.end(), [&](const Section& s) { return s.path == path && s.included; }))
                 return changed(std::string(g->label) + " já está na obra; u e b a movem.");
             // Where its kind belongs, as a text is included: before the first that comes after it.
             Section element = element_section(*g, true);
             if (const auto old = std::find_if(v.begin(), v.end(), [&](const Section& s) { return s.path == path; });
                 old != v.end()) {
                 element.id = old->id;
                 v.erase(old);
             }
             const auto end = std::find_if(v.begin(), v.end(), [](const Section& x) { return !x.included; });
             const auto at = std::find_if(
                 v.begin(), end, [&](const Section& x) { return x.level == 1 && rank_of(x) > rank_of(element); });
             v.insert(at, element);
             save_work(c, current, "Scriptorium: " + text::fold(g->label) + " na obra");
             return changed(std::string(g->label) +
                            " na obra; o Studium o faz na exportação. u e b o movem, r o retira.");
         }},
        {"scriptorium composicao grava",
         "",
         "",
         "Regrava o arquivo único com as chamadas dos textos incluídos",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             if (current.written && current.current) return changed("Chamadas já atualizadas: " + current.file);
             save_work(c, current);
             return changed("Arquivo único gravado: " + current.file);
         }},
        {"scriptorium composicao intitula",
         "",
         "<título>",
         "Dá título à obra da composição final",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             current.title = single_line(a.rest(), "Título da obra");
             save_work(c, current, "Scriptorium: título da obra");
             return changed("Título da obra: " + current.title);
         }},
        {"scriptorium composicao migra",
         "",
         "",
         "Adota metadados legados e identifica chamadas; --todas planeja a migração do projeto",
         {kWorkOption,
          {"todas", "", "", "planeja todas as obras do projeto"},
          {"confirmar", "", "", "aplica o plano de migração em uma transação"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const auto project = c.workspace.project(p);
             if (!a.has("todas")) {
                 auto wk = work(c.workspace, p, chosen(c, a));
                 adopt_legacy(wk, project);
                 save_work(c, wk, "Scriptorium: adoção explícita de metadados legados");
                 return changed("Tipo, norma e identificadores da obra registrados; o projeto permanece intacto.");
             }
             if (a.has("obra")) throw Error("Escolha --obra ou --todas, não ambos.");
             std::vector<PreparedWork> prepared;
             std::vector<std::string> paths;
             Result result;
             result.heads = {"Obra", "Tipo", "Norma", "Ação"};
             result.json = Json::array();
             for (const auto& slug : work_slugs(c.workspace, p)) {
                 auto wk = work(c.workspace, p, slug);
                 adopt_legacy(wk, project);
                 auto next = prepare_work(c, wk);
                 const bool change = !next.before.ok() || next.before.bytes != next.bytes;
                 // Results are returned only after commit; a thrown transaction never reports "migrada".
                 const bool apply = change && a.has("confirmar");
                 result.rows.push_back({slug, wk.kind, wk.citation.empty() ? "nenhuma" : wk.citation,
                                        change ? (apply ? "migrada" : "migrar") : "inalterada"});
                 result.json.push(Json::object()
                                      .set("obra", slug)
                                      .set("tipo", wk.kind)
                                      .set("norma", wk.citation)
                                      .set("alterar", change)
                                      .set("aplicada", apply));
                 if (change) {
                     paths.push_back(wk.file);
                     prepared.push_back(std::move(next));
                 }
             }
             if (!a.has("confirmar")) {
                 result.message =
                     "Plano; nada gravado. Para aplicar: scriptorium composicao migra --todas --confirmar.";
                 return result;
             }
             if (!prepared.empty()) {
                 Transaction tx("Scriptorium: migrar todas as obras", p);
                 for (auto& next : prepared) {
                     files::make_directories(files::parent(next.path));
                     tx.write(next.path, std::move(next.bytes), next.before);
                 }
                 tx.commit();
                 record_change(c, "Scriptorium: migrar todas as obras", paths);
                 result.changed = true;
             }
             result.message = text::count(paths.size(), "obra migrada", "obras migradas") +
                              ". Os textos e o projeto permanecem intactos.";
             return result;
         }},
        {"scriptorium composicao papeis",
         "",
         "",
         "Lista os papéis editoriais permitidos nas chamadas de uma obra",
         {},
         Scope::Everywhere,
         [](Context&, const Arguments&) {
             Result r;
             r.heads = {"Papel", "Nome"};
             r.json = Json::array();
             for (const auto& g : genres::all())
                 if (editorial_role_allowed(&g)) {
                     r.rows.push_back({std::string(g.key), std::string(g.label)});
                     r.json.push(Json::object().set("id", std::string(g.key)).set("nome", std::string(g.label)));
                 }
             return r;
         }},
        {"scriptorium composicao papel",
         "",
         "<arquivo> <papel>",
         "Define o papel do texto nesta obra; herdar restaura o formato legado",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             auto it = std::find_if(wk.sections.begin(), wk.sections.end(), [&](const Section& s) {
                 return matches(s, a.word(0)) && s.included && !s.missing && !element_path(s.path);
             });
             if (it == wk.sections.end()) throw Error("Inclua um texto existente para definir seu papel.");
             const auto key = a.word(1);
             const auto* g = genres::find(key);
             if (group_path(it->path)) {
                 if (!group_role(key)) throw Error("Papel de grupo: parte, capitulo, secao ou subsecao.");
                 it->role = key;
                 save_work(c, wk, "Scriptorium: papel do grupo editorial");
                 return changed("Papel editorial gravado.");
             }
             if (key != "herdar" && !editorial_role_allowed(g))
                 throw Error("Papel editorial inválido; consulte scriptorium composicao papeis.");
             it->role = key == "herdar" ? "" : std::string(g->key);
             save_work(c, wk, "Scriptorium: papel editorial na obra");
             return changed("Papel editorial gravado.");
         }},
        {"scriptorium composicao titulo-texto",
         "",
         "<arquivo> <título>",
         "Define o título da chamada nesta obra, preservando o arquivo original",
         {kWorkOption, {"herdar", "", "", "usar novamente o título original"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             auto it = std::find_if(wk.sections.begin(), wk.sections.end(), [&](const Section& s) {
                 return matches(s, a.word(0)) && s.included && !s.missing && !element_path(s.path);
             });
             if (it == wk.sections.end()) throw Error("Inclua um texto existente para definir seu título.");
             if (group_path(it->path) && a.has("herdar")) throw Error("Grupo editorial não possui título de origem.");
             it->editorial_title = a.has("herdar") ? "" : single_line(a.rest(1), "Título editorial");
             save_work(c, wk, "Scriptorium: título editorial na obra");
             return changed("Título editorial gravado.");
         }},
        {"scriptorium composicao norma",
         "",
         "<estilo>",
         "Define o estilo CSL da obra; nenhuma remove o padrão; herdar recupera o legado",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             const auto style = single_line(a.rest(), "Norma");
             wk.citation_explicit = style != "herdar";
             wk.citation = style == "herdar" ? c.workspace.project(p).citation : style == "nenhuma" ? "" : style;
             if (wk.citation_explicit && !wk.citation.empty()) {
                 bool valid = false;
                 for (const auto& [label, id] : bib::installed_styles(c.workspace.project_path(p)))
                     if (text::plain(label) == text::plain(style) || id == style) {
                         wk.citation = label;
                         valid = true;
                         break;
                     }
                 if (!valid) throw Error("Estilo CSL desconhecido; consulte os estilos da Bibliotheca.");
             }
             save_work(c, wk, "Scriptorium: norma editorial da obra");
             return changed("Norma editorial gravada.");
         }},
        {"scriptorium composicao audita",
         "",
         "",
         "Confere citações, transclusões, pendências, formatos, estados e chamadas da obra, linha a linha",
         {kWorkOption, {"rigor", "", "", "para submeter: pendências, notas não classificadas e chaves antigas param"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             Result r;
             r.heads = {"Nível", "Arquivo", "Detalhe", "Id"};
             r.json = Json::array();
             int critical = 0, warnings = 0, accepted = 0;
             for (auto& f : audit(c.workspace, p, work(c.workspace, p, chosen(c, a)), a.has("rigor"))) {
                 const std::string level = f.critical ? "crítico" : f.accepted ? "aceito" : "aviso";
                 (f.critical ? critical : f.accepted ? accepted : warnings)++;
                 r.rows.push_back({level, f.path + (f.line ? ":" + std::to_string(f.line) : ""),
                                   f.category + ": " + f.detail + (f.accepted ? " (" + f.reason + ")" : ""), f.id});
                 r.json.push(Json::object()
                                 .set("nivel", f.critical   ? "critico"
                                               : f.accepted ? "aceito"
                                                            : "aviso")
                                 .set("arquivo", f.path)
                                 .set("linha", f.line)
                                 .set("categoria", f.category)
                                 .set("detalhe", f.detail)
                                 .set("id", f.id)
                                 .set("motivo", f.reason));
             }
             r.status = critical ? 1 : 0;
             r.findings = critical || warnings;
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Composição sem pendências.";
             } else
                 r.message = text::tally({{critical, "crítico", "críticos"},
                                          {warnings, "aviso", "avisos"},
                                          {accepted, "aceito", "aceitos"}}) +
                             (critical ? ". Os críticos impedem a exportação." : ". Nada impede a exportação.") +
                             (a.has("rigor") ? "" : " Para submeter, confira também com --rigor.");
             return r;
         }},
        {"scriptorium composicao aceita",
         "",
         "<id>",
         "Aceita um aviso da auditoria da obra, com o motivo; um crítico ou uma pendência não se aceita",
         {kWorkOption, {"motivo", "", "<texto>", "por que o aviso se justifica; obrigatório"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             const Work wk = work(c.workspace, p, chosen(c, a));
             const std::string reason = single_line(a.get("motivo"), "Motivo", 500);
             for (const Finding& f : audit(c.workspace, p, wk, false))
                 if (f.id == text::trim(a.word(0))) {
                     accept(c.workspace, p, wk, f, reason, c.workspace.setting("author"));
                     record_change(c, "Scriptorium: aviso aceito, " + f.category, {acceptances_file(wk)});
                     return changed("Aceito: " + f.category + ", " + f.detail + " O motivo fica em " +
                                    acceptances_file(wk) + ".");
                 }
             throw Error("Nenhum achado com esse id na auditoria: scriptorium composicao audita.");
         }},
        {"scriptorium composicao lista",
         "",
         "",
         "Lista arquivos e ordem do manuscrito",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.heads = {"Arquivo", "Papel", "Título", "Estado", "Inclusão"};
             r.json = Json::array();
             for (auto& s : work(c.workspace, c.need_project(), chosen(c, a)).sections) {
                 const genres::Genre* g = genres::find(s.editorial_role());
                 const auto state = genres::parse_state(s.state).value_or(genres::State::Draft);
                 r.rows.push_back({s.path, group_path(s.path) ? s.role : std::string(g ? g->brief : "texto"),
                                   s.display_title(),
                                   group_path(s.path) ? "estrutura" : std::string(genres::state_label(state)),
                                   s.included ? "sim" : "não"});
                 r.json.push(Json::object()
                                 .set("arquivo", group_path(s.path) ? "" : source_path(s.path))
                                 .set("fragmento", anchor_id(s.path))
                                 .set("linha", s.title_line)
                                 .set("problema", s.source_problem)
                                 .set("chave", s.path)
                                 .set("tipo_chamada", group_path(s.path)         ? "grupo"
                                                      : element_path(s.path)     ? "elemento"
                                                      : fragment_address(s.path) ? "fragmento"
                                                                                 : "texto")
                                 .set("id", s.id)
                                 .set("pai_anterior", s.parent_id)
                                 .set("registrada", !s.id.empty())
                                 .set("formato", s.genre)
                                 .set("titulo", s.title)
                                 .set("papel", s.editorial_role())
                                 .set("nivel", s.level)
                                 .set("titulo_editorial", s.display_title())
                                 .set("estado", s.state)
                                 .set("incluido", s.included)
                                 .set("ausente", s.missing));
             }
             return r;
         }},
        {"scriptorium composicao nova",
         "scriptorium obra nova",
         "<título>",
         "Cria outra obra com os mesmos textos: um artigo ao lado do livro",
         {{"tipo", "", "<tipo>", "texto, livro, artigo, capitulo, tcc, monografia, dissertacao, tese, relatorio"},
          {"de", "", "<obra>", "começa com as chamadas de outra obra"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string title = single_line(a.rest(), "Título da obra");
             std::string base = text::slug(title);
             if (base.size() > 48) base.resize(48);
             while (!base.empty() && base.back() == '-') base.pop_back();
             if (base.empty()) throw Error("Título: use ao menos uma letra ou número.");
             const auto all = work_slugs(c.workspace, p);
             std::string slug = base;
             for (int n = 2; std::find(all.begin(), all.end(), slug) != all.end() ||
                             files::exists(safe(c.workspace, p, work_file(slug))) ||
                             files::exists(safe(c.workspace, p, "Scriptorium/Estrutura/Retiradas/" + slug + ".org"));
                  ++n)
                 slug = base + "-" + std::to_string(n);
             const WorkKind* kind = find_work_kind(a.get("tipo", "texto"));
             if (!kind) throw Error("Tipo de obra desconhecido; consulte scriptorium composicoes.");
             Work fresh;
             if (a.has("de")) {
                 Arguments from = a;
                 from.options["obra"] = a.get("de");
                 fresh = work(c.workspace, p, chosen(c, from));
             } else {
                 fresh = work(c.workspace, p);
                 fresh.problems.clear();  // a new work is independent, not a rewrite of the main work
                 std::erase_if(fresh.sections, [](const Section& s) {
                     return s.missing || element_path(s.path) || group_path(s.path) || fragment_address(s.path);
                 });
                 fresh.schema = 2;
                 fresh.editorial = {};
                 fresh.toc_depth = 2;
                 for (Section& s : fresh.sections) {
                     s.id.clear();
                     s.parent_id.clear();
                     s.included = false;
                     s.level = 1;
                     s.role.clear();
                     s.editorial_title.clear();
                 }
             }
             fresh.slug = slug;
             fresh.editorial.deadline_id.clear();
             // A clone owns distinct IDs, including those of excluded calls and their saved parents.
             if (a.has("de")) {
                 std::map<std::string, std::string> remap;
                 for (auto& s : fresh.sections)
                     if (!s.id.empty()) {
                         const auto next = "ch-" + sha256(slug + "\n" + s.id).substr(0, 24);
                         remap.emplace(s.id, next);
                         s.id = next;
                     }
                 for (auto& s : fresh.sections)
                     if (!s.parent_id.empty()) {
                         const auto it = remap.find(s.parent_id);
                         if (it == remap.end()) throw Error("Pai de chamada retirada não identificado.");
                         s.parent_id = it->second;
                     }
             }
             fresh.written = false;
             fresh.composition_bytes.clear();
             if (!a.has("de")) {
                 fresh.authors = origem::names(origem::read(c.workspace, p));
                 fresh.authors_explicit = true;
             }
             fresh.title = title;
             fresh.kind = std::string(kind->key);
             if (!a.has("de")) {
                 fresh.citation.clear();
                 fresh.citation_explicit = true;
             }
             save_work(c, fresh, "Scriptorium: nova obra, " + title);
             Result r = changed("Obra criada: " + title + " (" + work_file(slug) + ").");
             r.open = p + "/composicao/" + slug;
             return r;
         }},
        {"scriptorium composicao tipo",
         "scriptorium obra tipo",
         "<tipo>",
         "Diz o que a obra é: livro (capítulos), artigo (seções) ou texto",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const WorkKind* kind = find_work_kind(a.rest());
             if (!kind) throw Error("Tipo de obra desconhecido; consulte scriptorium composicoes.");
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             current.kind = std::string(kind->key);
             save_work(c, current, "Scriptorium: tipo da obra");
             return changed(current.title + ": " + text::fold(kind->label) + ".");
         }},
        {"scriptorium composicoes",
         "scriptorium obras",
         "",
         "Lista as obras do projeto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             const auto p = c.need_project();
             Result r;
             r.heads = {"Obra", "Título", "Tipo", "Textos", "Arquivo"};
             r.json = Json::array();
             for (const std::string& slug : work_slugs(c.workspace, p)) {
                 const Work wk = work(c.workspace, p, slug);
                 long in = 0;
                 for (const Section& s : wk.sections) in += s.included;
                 const WorkKind* k = find_work_kind(wk.kind.empty() ? "texto" : wk.kind);
                 r.rows.push_back({slug, wk.title, text::fold(k->label), std::to_string(in), wk.file});
                 r.json.push(Json::object()
                                 .set("obra", slug)
                                 .set("titulo", wk.title)
                                 .set("tipo", wk.kind.empty() ? "texto" : wk.kind)
                                 .set("textos", in)
                                 .set("arquivo", wk.file));
             }
             return r;
         }},
        {"scriptorium composicao retira",
         "scriptorium obra retira",
         "",
         "Retira uma obra que não é a principal; os textos ficam",
         {kWorkOption, {"confirmar", "", "", "confirma a retirada"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string slug = chosen(c, a);
             if (slug == kMainWork) throw Error("A obra principal não se retira.");
             if (!a.has("confirmar")) throw Error("Retirar a obra " + slug + "? Repita com --confirmar.");
             const std::string from = work_file(slug), to = "Scriptorium/Estrutura/Retiradas/" + slug + ".org";
             if (files::exists(safe(c.workspace, p, to))) throw Error("Já há uma obra retirada com esse nome.");
             files::make_directories(files::parent(safe(c.workspace, p, to)));
             const std::string full = safe(c.workspace, p, from);
             files::rename(full, safe(c.workspace, p, to));
             espaco::drop_companions(full);
             record_change(c, "Scriptorium: obra retirada, " + slug, {from, to});
             return changed("Obra retirada para " + to + ". Os textos não mudaram.");
         }},
        {"scriptorium biblioteca",
         "",
         "",
         "Lista materiais reutilizáveis por tipo",
         {{"tipo", "", "<tipo>", "categoria de material"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.heads = {"Tipo", "Identificador", "Título", "Arquivo"};
             r.json = Json::array();
             for (auto& m : library(c.workspace, c.need_project()))
                 if (!a.has("tipo") || text::plain(m.type) == text::plain(a.get("tipo"))) {
                     r.rows.push_back({m.type, m.id, m.title, m.path});
                     r.json.push(Json::object()
                                     .set("tipo", m.type)
                                     .set("id", m.id)
                                     .set("titulo", m.title)
                                     .set("arquivo", m.path)
                                     .set("insercao", m.insertion));
                 }
             return r;
         }},
        {"scriptorium rodape insere",
         "",
         "<arquivo> <rótulo> <texto>",
         "Insere chamada e definição de rodapé; trecho de nota opcional, fixado na redação",
         {{"linha", "", "<n>", "linha da chamada, obrigatória"},
          {"coluna", "", "<n>", "coluna em bytes, obrigatória"},
          {"nota", "", "<id>", "confere o trecho informado contra conteúdo publicável do Notae"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project(), path = a.word(0), label = a.word(1);
             if (!manuscript_path(path)) throw Error("Informe um arquivo Org de redação.");
             if (label.empty() || label.size() > 80 ||
                 label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
                     label.npos)
                 throw Error("Rótulo: letras ASCII, números, hífen ou sublinhado.");
             if (a.words.size() != 3 || !a.has("linha") || !a.has("coluna") || a.get("linha") == "fim")
                 throw Error("Informe o trecho entre aspas, a linha e a coluna da chamada.");
             const auto note_text = single_line(a.word(2), "Texto do rodapé", 4000);
             if (note_text.find("[fn:") != note_text.npos || markup::strip_note_links(note_text, "org") != note_text)
                 throw Error("O trecho não pode conter outro rodapé nem link interno de pesquisa.");
             std::string provenance;
             if (a.has("nota")) {
                 const auto n = notae::get(c.workspace, p, a.get("nota"));
                 if (n.legacy || n.archived || n.missing || n.format != "org" ||
                     (n.epistemic != "confirmado" && n.epistemic != "nao-classificada") || n.type == "indice" ||
                     n.type == "decisao" || n.type == "post-it" || n.type == "tarefa" || n.type == "diario" ||
                     n.type == "citacao")
                     throw Error("Nota indisponível para reutilização editorial.");
                 const auto source = files::load_beneath(c.workspace.project_path(p), n.path);
                 if (!source.ok()) throw Error("Não foi possível ler a nota: " + source.reason());
                 const auto cleaned = notae::publishable(source.bytes, n.format);
                 if (cleaned.find(note_text) == cleaned.npos || !public_note_excerpt(c.workspace, p, n.path, note_text))
                     throw Error("Trecho não encontrado no conteúdo publicável da nota.");
                 const auto checked = files::load_beneath(c.workspace.project_path(p), n.path);
                 if (!checked.ok() || checked.bytes != source.bytes) throw Error("A nota mudou durante a seleção.");
                 provenance = "# STUDIUM_RODAPE " + label + " " + n.id + " SHA-256 " + sha256(source.bytes) + "\n";
             }
             const auto f = safe(c.workspace, p, path);
             const auto before = files::load_for_change(f);
             if (!before.ok()) throw Error("Arquivo de redação ausente.");
             auto raw = before.bytes;
             const std::string mark = "[fn:" + label + "]";
             if (raw.find(mark) != raw.npos) throw Error("Rótulo já utilizado no arquivo.");
             const auto pos = insertion_point(raw, a);
             const int line = integer(a.get("linha"), -1), col = integer(a.get("coluna"), -1);
             const auto compiled = compile(c.workspace, p, path);
             bool prose = false;
             for (const auto& block : compiled.blocks)
                 if (block.kind == Kind::Text && block.origin.path == path && line >= block.origin.line &&
                     line < block.origin.line + block.rows && !block.content.starts_with("[fn:"))
                     prose = true;
             if (!prose || col <= 1) throw Error("Posicione a chamada após texto de um parágrafo publicável.");
             raw.insert(pos, mark);
             raw += "\n\n" + mark + " " + note_text + "\n";
             if (!provenance.empty()) raw += "\n" + provenance;
             files::replace(f, raw, before);
             record_change(c, "Scriptorium: inserir rodapé " + label, {path});
             return changed("Rodapé inserido: " + label + ".");
         }},
        {"scriptorium inserir",
         "",
         "<arquivo> <id>",
         "Insere material em linha e coluna de um arquivo salvo",
         {{"linha", "", "<n|fim>", "linha de origem; fim por padrão"},
          {"coluna", "", "<n>", "coluna em bytes, a partir de 1"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = a.word(0);
             if (!manuscript_path(path)) throw Error("Informe um arquivo Org de redação.");
             auto f = safe(c.workspace, p, path);
             const files::Loaded before = files::load_for_change(f);
             if (before.missing()) throw Error("Arquivo ausente.");
             auto raw = before.bytes;
             auto ls = library(c.workspace, p);
             auto it = std::find_if(ls.begin(), ls.end(), [&](auto& m) { return m.id == a.word(1); });
             if (it == ls.end()) {
                 // IDs exposed by the pre-1.3 library remain accepted when unambiguous.
                 const auto old = [&](const auto& m) {
                     return (m.id.starts_with("objeto:") && m.id.substr(7) == a.word(1)) ||
                            (m.id.starts_with("figura:") && "fig:" + text::slug(m.path) == a.word(1));
                 };
                 it = std::find_if(ls.begin(), ls.end(), old);
                 if (it != ls.end() && std::find_if(std::next(it), ls.end(), old) != ls.end())
                     throw Error("Identificador antigo ambíguo. Consulte o dicionário.");
             }
             if (it == ls.end()) throw Error("Material indisponível.");
             if ((it->id.starts_with("rodape-local:") && it->path != path) ||
                 (it->id.starts_with("transclusao:") && it->path == path))
                 throw Error("Material incompatível com o arquivo de destino.");
             const size_t pos = insertion_point(raw, a);
             auto insert = it->insertion;
             if (pos == raw.size() && !raw.empty() && raw.back() != '\n') insert = "\n" + insert;
             raw.insert(pos, insert);
             files::replace(f, raw, before);
             record_change(c, "Scriptorium: inserir " + it->id, {path});
             return changed("Material inserido: " + it->id);
         }},
        {"scriptorium exportar-manuscrito",
         "",
         "",
         "Exporta composição principal e aplica estilo CSL",
         {{"formato", "", "<formato>", "org, tex, pdf, txt, odt, docx, html"},
          {"norma", "", "<estilo>", "estilo CSL instalado"},
          {"modelo", "", "<arquivo>", "modelo ODT/DOCX local"},
          {"confirmar", "", "", "confirma sobrescrita"},
          {"sem-isolamento", "", "", "permite conversor local sem isolamento sob rigor"},
          {"rigor", "", "", "para submeter: pendências, notas não classificadas e chaves antigas param"},
          {"perfil", "", "<perfil>", "forma de um perfil de formatação: scriptorium perfis"},
          {"exemplar", "", "<id/versao/adaptador>", "modelo LaTeX; vazio usa conversor padrão"},
          {"pacote", "", "<id>", "nome novo do pacote LaTeX"},
          {"autorizar-modelo", "", "", "autoriza uso do modelo com isolamento"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return export_main(c, a); }},
        {"scriptorium composicao previa",
         "",
         "",
         "Gera uma prévia PDF local sem substituir a exportação da obra",
         {{"norma", "", "<estilo>", "estilo CSL instalado"},
          {"perfil", "", "<perfil>", "perfil de formatação"},
          {"exemplar", "", "<id/versao/adaptador>", "modelo LaTeX; vazio usa conversor padrão"},
          {"autorizar-modelo", "", "", "autoriza compilação isolada"},
          {"rigor", "", "", "aplica a auditoria de submissão"},
          {"sem-isolamento", "", "", "permite conversor local sem isolamento sob rigor"},
          {"abrir", "", "", "abre a prévia no visualizador externo"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return export_main(c, a, true); }}};
}
}  // namespace studium::scriptorium
