// The packages of the Praesentatio: the vocabulary, the outline in Org and the manifest beside it, where each item
// goes, the candidates of a project, and the models of agenda and the recipient profiles.
#include "core/praesentatio.hpp"

#include "core/praesentatio_interno.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#include "base/csv.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/agenda.hpp"
#include "core/anonimato.hpp"
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/investigatio.hpp"
#include "core/limpeza.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/genres.hpp"
#include "embedded.hpp"

namespace studium::praesentatio {

using namespace composing;

// The model of a package (vocabulary, Org, files, manifest, outline, targets) is shared with the commands, in
// praesentatio_comandos.cpp, through core/praesentatio_interno.hpp; the rest of this file stays its own.

// ================================================================== vocabulary

const std::vector<Choice> kDestinations = {
    {"orientador", "orientador"}, {"reuniao", "reunião"}, {"relatorio", "relatório"}, {"portfolio", "portfólio"}};
const std::vector<Choice> kLayouts = {{"markdown", "Markdown"},
                                      {"latex-relatorio", "LaTeX relatório"},
                                      {"slides-beamer", "Beamer, slides"},
                                      {"html-estatico", "HTML estático"}};

struct KindName {
    ItemKind kind;
    std::string_view key, label;
};
constexpr KindName kKinds[] = {{ItemKind::Hypothesis, "hipotese", "hipótese"},
                               {ItemKind::Objective, "objetivo", "objetivo"},
                               {ItemKind::Figure, "figura", "figura"},
                               {ItemKind::Table, "tabela", "tabela"},
                               {ItemKind::Excerpt, "trecho", "trecho"},
                               {ItemKind::Reference, "referencia", "referência"},
                               {ItemKind::Note, "nota", "nota"}};

std::optional<ItemKind> kind_of(std::string_view key) {
    for (const KindName& k : kKinds)
        if (k.key == key) return k.kind;
    return std::nullopt;
}

std::optional<Stage> stage_of(std::string_view key) {
    if (key == "privado") return Stage::Private;
    if (key == "revisao") return Stage::Review;
    if (key == "publicado") return Stage::Published;
    return std::nullopt;
}

// What each destination expects, as the sections of a new outline. The words matter: an item is placed
// under the first section that names its kind (objetivo, resultado, referência).
const std::vector<std::string_view>& outline_sections(std::string_view destination) {
    static const std::map<std::string_view, std::vector<std::string_view>> sections = {
        {"orientador",
         {"Destinatário e finalidade", "Período abrangido", "Objetivos e progresso", "Resultados selecionados",
          "Limitações que devem acompanhar os resultados", "Próximas atividades", "Referências"}},
        {"reuniao",
         {"Pauta", "Objetivos e progresso", "Resultados selecionados", "Questões para discussão", "Encaminhamentos",
          "Referências"}},
        {"relatorio",
         {"Resumo", "Introdução", "Objetivos e hipóteses", "Métodos", "Resultados", "Discussão e limitações",
          "Conclusões", "Referências"}},
        {"portfolio", {"Apresentação", "Objetivos", "Resultados selecionados", "Textos", "Referências"}},
    };
    const auto it = sections.find(destination);
    return it == sections.end() ? sections.at("orientador") : it->second;
}

std::string_view purpose(std::string_view destination) {
    if (destination == "reuniao") return "Material de reunião";
    if (destination == "relatorio") return "Relatório técnico";
    if (destination == "portfolio") return "Portfólio";
    return "Relatório de progresso para a orientação";
}

// ================================================================== Org

int level_of(std::string_view line) {
    size_t n = 0;
    while (n < line.size() && line[n] == '*') ++n;
    return n > 0 && n < line.size() && line[n] == ' ' ? static_cast<int>(n) : 0;
}

std::vector<std::string> tags_of(std::string_view line) {
    const std::string t = text::trim(line), kept = markup::strip_tags(t);
    std::vector<std::string> out;
    if (kept.size() == t.size()) return out;
    for (const std::string& tag : text::split(text::trim(std::string_view(t).substr(kept.size())), ':'))
        if (!tag.empty()) out.push_back(text::plain(tag));
    return out;
}

bool has_tag(std::string_view line, std::string_view tag) {
    const auto tags = tags_of(line);
    return std::find(tags.begin(), tags.end(), tag) != tags.end();
}

// "** TODO [#A] Resultados [1/3] :tag:" -> "Resultados".
std::string heading_title(std::string_view line) {
    const int level = level_of(line);
    std::string t = text::trim(markup::strip_tags(text::trim(line.substr(static_cast<size_t>(level)))));
    static const std::set<std::string> keywords = {"TODO", "DONE", "NEXT", "WAITING", "HOLD", "CANCELED", "CANCELLED"};
    if (const size_t space = t.find(' '); space != std::string::npos && keywords.count(t.substr(0, space)))
        t = text::trim(t.substr(space + 1));
    else if (keywords.count(t))
        t.clear();
    if (t.size() >= 4 && t[0] == '[' && t[1] == '#' && t[3] == ']') t = text::trim(t.substr(4));
    if (!t.empty() && t.back() == ']') {
        const size_t open = t.rfind('[');
        if (open != std::string::npos && t.find_first_not_of("0123456789/%", open + 1) == t.size() - 1)
            t = text::trim(t.substr(0, open));
    }
    return t;
}

std::string keyword(const std::string& content, std::string_view key) {
    const std::string prefix = "#+" + text::fold(key) + ":";
    for (const std::string& line : text::lines(content)) {
        if (level_of(line)) break;
        if (text::starts_with(text::fold(text::trim(line)), prefix))
            return text::trim(text::trim(line).substr(prefix.size()));
    }
    return {};
}

std::string stamp(Date d) { return "<" + d.iso() + " " + std::string(weekday_short(d.weekday())) + ">"; }

// ================================================================== files

std::string read_project(const std::string& root, const std::string& relative, uintmax_t limit) {
    const std::string path = files::safe(root, relative);
    const auto st = files::stat(path);
    if (!st || !st->regular) return {};
    if (st->size > limit) throw Error(relative + ": acima de " + std::to_string(limit >> 20) + " MiB.");
    return files::read(path, limit);
}

bool project_file(const std::string& root, const std::string& relative) {
    try {
        return files::is_file(files::safe(root, relative));
    } catch (const std::exception&) {
        return false;
    }
}

std::string outline_path(std::string_view slug) { return std::string(kFolder) + "/" + std::string(slug) + ".org"; }
std::string manifest_path(std::string_view slug) { return std::string(kFolder) + "/" + std::string(slug) + ".json"; }

// ================================================================== manifest

Json read_manifest(const std::string& root, const std::string& slug) {
    const std::string raw = read_project(root, manifest_path(slug));
    if (raw.empty()) return Json::object();
    try {
        Json j = Json::parse(raw);
        if (!j.is_object()) throw Error("não é um objeto");
        if (j.num("formato_manifesto", 1) > 1)
            throw Error("é de uma versão mais nova do Studium (formato " + std::to_string(j.num("formato_manifesto")) +
                        ")");
        return j;
    } catch (const std::exception& e) {
        throw Error(manifest_path(slug) + " não pôde ser lido: " + e.what() + ". Nada foi alterado.");
    }
}

Json items_json(const std::vector<Item>& items) {
    Json out = Json::array();
    for (const Item& i : items) {
        Json j = Json::object();
        j.set("tipo", item_key(i.kind)).set("alvo", i.target);
        if (!i.caption.empty()) j.set("legenda", i.caption);
        if (!i.added.empty()) j.set("incluido", i.added);
        out.push(std::move(j));
    }
    return out;
}

void write_manifest(const std::string& root, const Package& p, Json base, std::string_view change) {
    if (!base.is_object()) base = Json::object();
    base.set("formato_manifesto", 1).set("destino", p.destination).set("formato", p.layout);
    if (p.anonymous || base.find("anonimo")) base.set("anonimo", p.anonymous);
    if (!p.recipient.empty() || base.find("perfil")) base.set("perfil", p.recipient);
    base.set("estado", stage_key(p.stage)).set("itens", items_json(p.items));
    Json publications = Json::array();
    for (const Publication& pub : p.publications) {
        Json j = Json::object();
        j.set("data", pub.date).set("pasta", pub.folder).set("formato", pub.format).set("arquivo", pub.file);
        publications.push(std::move(j));
    }
    base.set("publicacoes", std::move(publications));
    if (!change.empty()) {
        Json history = base.find("historico") && base.find("historico")->kind() == Json::Kind::Array
                           ? *base.find("historico")
                           : Json::array();
        Json j = Json::object();
        j.set("data", iso_now()).set("alteracao", change);
        history.push(std::move(j));
        base.set("historico", std::move(history));
    }
    files::write_atomic(files::safe(root, manifest_path(p.slug)), base.dump(2) + "\n");
}

Package read_package(const std::string& root, const std::string& slug) {
    Package p;
    p.slug = slug;
    p.path = outline_path(slug);
    const std::string content = read_project(root, p.path);
    p.title = keyword(content, "TITLE");
    if (p.title.empty()) p.title = slug;
    for (const Entry& e : parse_org_entries(content, p.path))
        if (std::find(e.tags.begin(), e.tags.end(), "praesentatio") != e.tags.end()) {
            p.due = e.date;
            p.due_done = e.done;
            break;
        }
    Json m = Json::object();
    try {
        m = read_manifest(root, slug);
    } catch (const std::exception& e) {
        p.problem = e.what();
    }
    p.destination = m.str("destino", "orientador");
    p.layout = m.str("formato", "markdown");
    p.anonymous = m.flag("anonimo");
    p.recipient = m.str("perfil");
    p.stage = stage_of(m.str("estado", "privado")).value_or(Stage::Private);
    if (const Json* items = m.find("itens"); items && items->kind() == Json::Kind::Array)
        for (const Json& j : items->items())
            if (const auto kind = kind_of(j.str("tipo")); kind && !j.str("alvo").empty())
                p.items.push_back({*kind, j.str("alvo"), j.str("legenda"), j.str("incluido")});
    if (const Json* pubs = m.find("publicacoes"); pubs && pubs->kind() == Json::Kind::Array)
        for (const Json& j : pubs->items())
            p.publications.push_back({j.str("data"), j.str("pasta"), j.str("formato"), j.str("arquivo")});
    for (const std::string& file : {p.path, manifest_path(slug)})
        if (const auto st = files::stat(files::join(root, file))) p.modified = std::max(p.modified, st->modified);
    return p;
}

// ================================================================== outline

std::string new_outline(const std::string& title, std::string_view destination, std::optional<Date> due,
                        const std::string& author, const std::string& project) {
    std::string out = "#+TITLE: " + title + "\n";
    if (!author.empty()) out += "#+AUTHOR: " + author + "\n";
    out += "#+DATE: " + Moment::now().date.iso() + "\n#+STUDIUM_PROJECT: " + project +
           "\n#+STUDIUM_VISIBILITY: private\n\n";
    out += "# Pauta de comunicação científica. Publica-se só o que esta pauta escreve e o que ela inclui\n"
           "# com #+INCLUIR:, depois da auditoria. Comentários como este nunca são publicados.\n\n";
    if (due) out += "* TODO Entregar: " + title + " :praesentatio:\nDEADLINE: " + stamp(*due) + "\n\n";
    for (std::string_view s : outline_sections(destination)) out += "* " + std::string(s) + "\n\n";
    out += "* Revisão de divulgação :noexport:\n"
           "- [ ] Conteúdo selecionado e conferido.\n"
           "- [ ] Dados pessoais, caminhos e metadados revisados.\n"
           "- [ ] Fontes e atribuições conferidas.\n";
    return out;
}

// The section of the outline where an item of this kind belongs; lines.size() when none names it.
size_t section_for(const std::vector<std::string>& lines, ItemKind kind) {
    std::vector<std::string_view> words;
    switch (kind) {
        case ItemKind::Hypothesis:
        case ItemKind::Objective: words = {"objetivo", "hipotese"}; break;
        case ItemKind::Figure:
        case ItemKind::Table: words = {"resultado"}; break;
        case ItemKind::Reference: words = {"referencia"}; break;
        default: words = {"progresso", "desenvolvimento", "texto", "metodo", "apresentacao", "pauta", "introducao"};
    }
    size_t references = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!level_of(lines[i]) || has_tag(lines[i], "praesentatio") || has_tag(lines[i], "noexport")) continue;
        const std::string title = text::plain(heading_title(lines[i]));
        if (text::starts_with(title, "referencia") && references == lines.size()) references = i;
        for (std::string_view w : words)
            if (title.find(w) != std::string::npos) return i;
    }
    // Text goes before the references, when nothing else fits.
    if (kind != ItemKind::Reference && references < lines.size()) {
        for (size_t i = references; i-- > 0;)
            if (level_of(lines[i]) && !has_tag(lines[i], "praesentatio") && !has_tag(lines[i], "noexport")) return i;
    }
    return lines.size();
}

void place(const std::string& root, const Package& p, const Item& item) {
    const std::string path = files::safe(root, p.path);
    const files::Loaded loaded = files::load_for_change(path);
    std::vector<std::string> lines = text::lines(loaded.bytes);
    const std::string line = "#+INCLUIR: " + item.target;
    for (const std::string& l : lines)
        if (text::trim(l) == line) return;
    const size_t section = section_for(lines, item.kind);
    size_t at = lines.size();
    if (section < lines.size()) {
        const int level = level_of(lines[section]);
        at = section + 1;
        while (at < lines.size() && !(level_of(lines[at]) && level_of(lines[at]) <= level)) ++at;
        while (at > section + 1 && text::trim(lines[at - 1]).empty()) --at;
    } else {
        while (at > 0 && text::trim(lines[at - 1]).empty()) --at;
    }
    lines.insert(lines.begin() + static_cast<long>(at), line);
    files::replace(path, text::join(lines, "\n") + "\n", loaded);
}

void unplace(const std::string& root, const Package& p, const std::string& target) {
    const std::string path = files::safe(root, p.path);
    const files::Loaded loaded = files::load_for_change(path);
    std::vector<std::string> lines = text::lines(loaded.bytes);
    const auto before = lines.size();
    lines.erase(std::remove_if(lines.begin(), lines.end(),
                               [&](const std::string& l) {
                                   const std::string t = text::trim(l);
                                   return text::starts_with(text::fold(t), "#+incluir:") &&
                                          text::trim(t.substr(10)) == target;
                               }),
                lines.end());
    if (lines.size() != before) files::replace(path, text::join(lines, "\n") + "\n", loaded);
}

// ================================================================== targets

// "H01", "@chave", "Scriptorium/x.org::Título", "Investigatio/experimentos/exp01/grafico.svg".
Item resolve(const std::string& root, std::string_view typed) {
    std::string target = text::trim(typed);
    if (target.empty()) throw Error("Informe o item: H01, @chave, ou o caminho de um gráfico, tabela ou texto.");
    if (text::has_control(target)) throw Error("Item: uma única linha.");
    Item item;
    item.added = Moment::now().date.iso();
    if (target[0] == '@') {
        if (!markup::citation_key(target.substr(1))) throw Error("Chave de referência inválida: " + target + ".");
        item.kind = ItemKind::Reference;
        item.target = target;
        return item;
    }
    const std::string upper = text::upper(target);
    if (upper.size() >= 2 && (upper[0] == 'H' || upper[0] == 'O') &&
        upper.find_first_not_of("0123456789", 1) == std::string::npos) {
        item.kind = upper[0] == 'H' ? ItemKind::Hypothesis : ItemKind::Objective;
        item.target = "Investigatio/hipoteses.org::" + upper;
        return item;
    }
    std::string path = target, anchor;
    if (const size_t sep = target.find("::"); sep != std::string::npos) {
        path = text::trim(target.substr(0, sep));
        anchor = text::trim(target.substr(sep + 2));
    }
    if (!path.empty() && (path[0] == '/' || path[0] == '~' || path.find(":\\") != std::string::npos))
        throw Error("Use um caminho do projeto, como Investigatio/experimentos/exp01/grafico.svg.");
    path = files::normalize(path);
    if (text::starts_with(path, "..")) throw Error("O item precisa estar dentro do projeto.");
    // exp01/grafico.svg, for short
    if (text::starts_with(text::fold(path), "exp") && !project_file(root, path) &&
        project_file(root, "Investigatio/experimentos/" + path))
        path = "Investigatio/experimentos/" + path;
    const std::string full = files::safe(root, path);
    if (files::is_directory(full)) throw Error("Praesentatio inclui itens um a um, nunca uma pasta: " + path + ".");
    if (!files::is_file(full)) throw Error("Arquivo não encontrado no projeto: " + path + ".");
    if (text::starts_with(path, std::string(kFolder) + "/"))
        throw Error("Um pacote não inclui outro: escolha os itens de origem.");
    const std::string ext = files::extension(path);
    if (path == "Investigatio/hipoteses.org" && !anchor.empty()) {
        anchor = text::upper(anchor);
        item.kind = anchor[0] == 'O' ? ItemKind::Objective : ItemKind::Hypothesis;
    } else if (kImage.count(ext)) {
        item.kind = ItemKind::Figure;
    } else if (ext == ".csv") {
        item.kind = ItemKind::Table;
    } else if (ext == ".org" || ext == ".md") {
        item.kind = text::starts_with(path, "Notae/") ? ItemKind::Note : ItemKind::Excerpt;
    } else {
        throw Error("Tipo de arquivo não publicável: " + path + ". Use gráficos, tabelas CSV, Org ou Markdown.");
    }
    item.target = anchor.empty() ? path : path + "::" + anchor;
    return item;
}  // namespace

// ================================================================== public: vocabulary

std::string_view stage_label(Stage s) {
    return s == Stage::Review ? "revisão" : s == Stage::Published ? "publicado" : "privado";
}
std::string_view stage_key(Stage s) {
    return s == Stage::Review ? "revisao" : s == Stage::Published ? "publicado" : "privado";
}
const std::vector<Choice>& destinations() { return kDestinations; }
const std::vector<Choice>& layouts() { return kLayouts; }
std::string choice_label(const std::vector<Choice>& choices, std::string_view key) {
    for (const Choice& c : choices)
        if (c.key == key) return std::string(c.label);
    return std::string(key);
}
std::string_view item_label(ItemKind kind) {
    for (const KindName& k : kKinds)
        if (k.kind == kind) return k.label;
    return "trecho";
}
std::string_view item_key(ItemKind kind) {
    for (const KindName& k : kKinds)
        if (k.kind == kind) return k.key;
    return "trecho";
}

int Compiled::critical() const {
    return static_cast<int>(
        std::count_if(findings.begin(), findings.end(), [](const Finding& f) { return f.critical; }));
}
int Compiled::decisions() const {
    return static_cast<int>(
        std::count_if(findings.begin(), findings.end(), [](const Finding& f) { return f.decision && !f.critical; }));
}
int Compiled::warnings() const { return static_cast<int>(findings.size()) - critical() - decisions(); }

std::string findings_count(const Compiled& c) {
    return text::tally({{c.critical(), "crítico", "críticos"},
                        {c.decisions(), "decisão pendente", "decisões pendentes"},
                        {c.warnings(), "aviso", "avisos"}});
}

// ================================================================== public: packages

std::vector<Package> list(const std::string& root) {
    std::vector<Package> out;
    const std::string folder = files::join(root, std::string(kFolder));
    if (!files::is_directory(folder) || files::is_link(folder)) return out;
    for (const files::Entry& e : files::list(folder))
        if (e.regular && !e.link && !e.name.empty() && e.name[0] != '.' && files::extension(e.name) == ".org")
            out.push_back(read_package(root, files::stem(e.name)));
    std::sort(out.begin(), out.end(), [](const Package& a, const Package& b) {
        return a.modified != b.modified ? a.modified > b.modified : a.slug < b.slug;
    });
    return out;
}

Package get(const std::string& root, std::string_view name) {
    const std::string wanted = text::trim(name);
    if (wanted.empty()) throw Error("Informe o pacote. Consulte praesentatio lista.");
    const std::vector<Package> all = list(root);
    for (const Package& p : all)
        if (p.slug == wanted || text::fold(p.title) == text::fold(wanted)) return p;
    const Package* found = nullptr;
    for (const Package& p : all)
        if (text::starts_with(p.slug, wanted)) {
            if (found) throw Error("Mais de um pacote começa com " + wanted + ". Use o nome inteiro.");
            found = &p;
        }
    if (found) return *found;
    throw Error("Pacote não encontrado: " + wanted + ". Consulte praesentatio lista.");
}

std::vector<Candidate> candidates(const Workspace& w, const std::string& p) {
    std::vector<Candidate> out;
    const std::string root = w.project_path(p);
    const Sources s(w, p);
    for (const investigatio::Hypothesis& h : s.hypotheses)
        out.push_back({h.objective_record ? ItemKind::Objective : ItemKind::Hypothesis,
                       "Investigatio/hipoteses.org::" + text::upper(h.id), h.id + " " + h.title,
                       "Investigatio/hipoteses.org"});
    for (const investigatio::Experiment& e : s.experiments) {
        if (e.retired || e.status != "executado") continue;
        try {
            for (const investigatio::Artifact& a : investigatio::artifacts(w, p, e)) {
                const std::string ext = files::extension(a.path);
                if (kImage.count(ext))
                    out.push_back({ItemKind::Figure, a.path, e.id + " " + files::name(a.path), e.path});
                else if (ext == ".csv")
                    out.push_back({ItemKind::Table, a.path, e.id + " " + files::name(a.path), e.path});
            }
        } catch (const std::exception&) {}
    }
    const std::string scriptorium = files::join(root, "Scriptorium");
    if (files::is_directory(scriptorium) && !files::is_link(scriptorium)) {
        std::vector<files::Entry> entries = files::list(scriptorium);
        std::sort(entries.begin(), entries.end(),
                  [](const files::Entry& a, const files::Entry& b) { return a.name < b.name; });
        for (const files::Entry& e : entries) {
            const std::string ext = files::extension(e.name);
            if (!e.regular || e.link || e.name[0] == '.' || (ext != ".org" && ext != ".md") || e.size > files::kMaxText)
                continue;
            const std::string path = "Scriptorium/" + e.name, content = files::read(files::join(root, path));
            std::string title = ext == ".org" ? keyword(content, "TITLE") : "";
            out.push_back({ItemKind::Excerpt, path, title.empty() ? e.name : title, path});
            for (const std::string& line : text::lines(content)) {
                int level = ext == ".org" ? level_of(line) : 0;
                std::string heading;
                if (ext == ".md") {
                    size_t h = 0;
                    while (h < line.size() && line[h] == '#') ++h;
                    if (h && h <= 2 && h < line.size() && line[h] == ' ') {
                        level = int(h);
                        heading = text::trim(line.substr(h));
                    }
                } else if (level) {
                    if (has_tag(line, "noexport")) continue;
                    heading = heading_title(line);
                }
                if (level >= 1 && level <= 2 && !heading.empty())
                    out.push_back({ItemKind::Excerpt, path + "::" + heading, (level == 2 ? "  " : "") + heading, path});
            }
        }
    }
    for (const auto& [key, r] : s.references) {
        if (r.retired()) continue;
        const std::string year = year_of(r);
        out.push_back({ItemKind::Reference, "@" + key, r.get("title").empty() ? key : r.get("title") + ", " + year,
                       "Bibliotheca/referencias.bib"});
    }
    return out;
}

Compiled anonymized(Compiled c) {
    std::map<std::string, std::string> names;
    int n = 0;
    for (Asset& a : c.assets) {
        const std::string name = "figuras/figura-" + std::to_string(++n) + files::extension(a.name);
        names[a.name] = name;
        a.name = name;
    }
    for (Node& node : c.nodes)
        if (const auto it = names.find(node.asset); !node.asset.empty() && it != names.end()) node.asset = it->second;
    return c;
}

std::vector<Finding> identifiers(const Workspace& w, const std::string& project, const Compiled& compiled,
                                 const std::vector<std::pair<std::string, std::string>>& written) {
    const std::vector<anonimato::Term> terms = anonimato::terms_of(w, project);
    std::vector<Finding> out;
    for (const auto& [name, content] : written) {
        const std::string ext = files::extension(name);
        if (ext == ".md" || ext == ".html" || ext == ".tex" || ext == ".bib" || ext == ".svg") {
            for (const anonimato::Hit& h : anonimato::scan_text(terms, name, content))
                out.push_back({false, false, "identificador", h.kind + ": " + h.found, h.file, h.line});
        } else if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".gif") {
            // PNG, JPEG and GIF went through the cleaning; what is left there is the picture itself.
            for (const anonimato::Hit& h : anonimato::scan_bytes(terms, name, content))
                out.push_back({true, false, "identificador",
                               h.kind + " (" + h.found + ") dentro de " + name +
                                   ", que o Studium não limpa. Exporte o arquivo de novo sem autoria, ou troque-o.",
                               h.file, 0});
        }
    }
    std::vector<bib::Record> records;
    try {
        records = bib::list(w, project);
    } catch (const std::exception&) {}
    for (const bib::Record& r : records)
        if (std::find(compiled.references.begin(), compiled.references.end(), r.key) != compiled.references.end() &&
            anonimato::cites_authorship(terms, r.get("author")))
            out.push_back(
                {false, false, "identificador",
                 "autocitação: " + r.key + "; em avaliação cega, muitas normas pedem a referência anonimizada", "", 0});
    return out;
}

std::vector<Finding> identifiers(const Workspace& w, const std::string& project, const Package& package,
                                 const Compiled& compiled) {
    const Compiled anonymous = anonymized(compiled);
    const std::string root = w.project_path(project);
    std::vector<std::pair<std::string, std::string>> written;
    for (const Asset& a : anonymous.assets) try {
            written.emplace_back(a.name, limpeza::clean(a.name, read_project(root, a.source, kMaxAsset)).bytes);
        } catch (const std::exception&) {}
    written.emplace_back(package.slug + ".md", render(w, project, package, anonymous, "md", true));
    return identifiers(w, project, anonymous, written);
}
namespace {

std::string model_keyword(std::string_view text, std::string_view name) {
    const std::string wanted = "#+" + text::fold(name) + ":";
    for (const std::string& line : text::lines(text.substr(0, std::min<size_t>(text.size(), 4096)))) {
        const std::string t = text::trim(line);
        if (text::starts_with(text::fold(t), wanted)) return text::trim(t.substr(wanted.size()));
    }
    return {};
}

Model read_model(std::string slug, std::string file, std::string content) {
    Model m;
    m.slug = std::move(slug);
    m.file = std::move(file);
    m.name = model_keyword(content, "STUDIUM_MODELO");
    if (m.name.empty()) m.name = m.slug;
    m.institution = model_keyword(content, "STUDIUM_INSTITUICAO");
    m.destination = model_keyword(content, "STUDIUM_DESTINO");
    m.layout = model_keyword(content, "STUDIUM_SAIDA");
    m.text = std::move(content);
    return m;
}
Recipient read_recipient(const Json& j, std::string file) {
    Recipient r;
    r.id = j.str("id");
    r.name = j.str("nome", r.id);
    r.destination = j.str("destino", "orientador");
    r.layout = j.str("formato", "markdown");
    r.model = j.str("pauta");
    r.detail = j.str("detalhe", "completo") == "resumido" ? "resumido" : "completo";
    r.anonymous = j.flag("anonimo");
    r.note = j.str("nota");
    if (const Json* k = j.find("tipos"); k && k->kind() == Json::Kind::Array)
        for (const Json& x : k->items())
            if (kind_of(x.text())) r.kinds.push_back(x.text());
    r.file = std::move(file);
    return r;
}
}  // namespace
   // namespace

std::vector<std::string> recipient_problems(const Json& j) {
    std::vector<std::string> out;
    if (!j.is_object()) return {"um perfil de destinatário é um objeto JSON"};
    static const std::set<std::string> keys = {"id",    "nome",    "destino", "formato", "pauta",
                                               "tipos", "detalhe", "anonimo", "nota"};
    for (const auto& [key, value] : j.members()) {
        if (!keys.count(key)) {
            out.push_back("chave desconhecida: " + key);
        } else if (key == "tipos") {
            if (value.kind() != Json::Kind::Array) {
                out.push_back("tipos: uma lista");
                continue;
            }
            for (const Json& k : value.items())
                if (k.kind() != Json::Kind::String || !kind_of(k.text()))
                    out.push_back("tipos: tipo de item desconhecido: " + k.text() +
                                  " (hipotese, objetivo, figura, tabela, trecho, referencia, nota)");
        } else if (key == "anonimo") {
            if (value.kind() != Json::Kind::Bool) out.push_back("anonimo: true ou false");
        } else if (value.kind() != Json::Kind::String) {
            out.push_back(key + ": um texto entre aspas");
        }
    }
    if (!out.empty()) return out;
    const auto known = [](const std::vector<Choice>& choices, const std::string& v) {
        return std::any_of(choices.begin(), choices.end(), [&](const Choice& c) { return c.key == v; });
    };
    if (j.find("id") && (j.str("id").empty() || text::slug(j.str("id")) != j.str("id")))
        out.push_back("id: só letras minúsculas, algarismos e hífen");
    if (j.find("destino") && !known(kDestinations, j.str("destino")))
        out.push_back("destino desconhecido: " + j.str("destino") + " (orientador, reuniao, relatorio, portfolio)");
    if (j.find("formato") && !known(kLayouts, j.str("formato")))
        out.push_back("formato desconhecido: " + j.str("formato") +
                      " (markdown, latex-relatorio, slides-beamer, html-estatico)");
    if (j.find("detalhe") && j.str("detalhe") != "completo" && j.str("detalhe") != "resumido")
        out.push_back("detalhe: completo ou resumido");
    return out;
}

namespace {
// A file of the person: the profile, or what keeps it from being used.
struct OwnRecipient {
    std::optional<Recipient> recipient;
    RefusedRecipient refused;
};
std::vector<OwnRecipient> own_recipients(const Workspace& w) {
    std::vector<OwnRecipient> out;
    const std::string folder = files::join(w.root(), "Templates/Destinatarios");
    for (const files::Entry& e : files::list(folder)) {
        if (!e.regular || e.link || files::extension(e.name) != ".json") continue;
        OwnRecipient r;
        r.refused.file = "Templates/Destinatarios/" + e.name;
        r.refused.id = files::stem(e.name);
        try {
            if (e.size > files::kMaxText) throw Error("o arquivo passa de " + text::size(files::kMaxText));
            const Json j = Json::parse(files::read(files::join(folder, e.name)));
            if (j.is_object() && !j.str("id").empty()) r.refused.id = j.str("id");
            const std::vector<std::string> wrong = recipient_problems(j);
            if (!wrong.empty()) throw Error(wrong.front());
            r.recipient = read_recipient(j, r.refused.file);
            if (r.recipient->id.empty()) r.recipient->id = files::stem(e.name);
        } catch (const std::exception& x) {
            r.refused.problem = x.what();
        }
        out.push_back(std::move(r));
    }
    return out;
}
}  // namespace

std::vector<RefusedRecipient> refused_recipients(const Workspace& w) {
    std::vector<RefusedRecipient> out;
    for (OwnRecipient& r : own_recipients(w))
        if (!r.recipient) out.push_back(std::move(r.refused));
    return out;
}

std::vector<Recipient> recipients(const Workspace& w) {
    std::vector<Recipient> out;
    for (unsigned i = 0; i < embedded::kCount; ++i) {
        const auto& [path, content] = embedded::kFiles[i];
        if (!text::starts_with(path, "templates/destinatarios/") || files::extension(path) != ".json") continue;
        try {
            out.push_back(read_recipient(Json::parse(content), ""));
        } catch (const std::exception&) {}  // the built-in ones pass recipient_problems (a test says so)
    }
    // The person's copy replaces the built-in one of the same name; a copy that cannot be used takes it away.
    for (OwnRecipient& r : own_recipients(w)) {
        const std::string id = r.recipient ? r.recipient->id : r.refused.id;
        const auto same = std::find_if(out.begin(), out.end(), [&](const Recipient& x) { return x.id == id; });
        if (same != out.end()) out.erase(same);
        if (r.recipient) out.push_back(std::move(*r.recipient));
    }
    std::sort(out.begin(), out.end(), [](const Recipient& a, const Recipient& b) { return a.id < b.id; });
    return out;
}

Recipient recipient(const Workspace& w, std::string_view id) {
    for (Recipient& r : recipients(w))
        if (r.id == text::slug(id)) return r;
    for (const RefusedRecipient& r : refused_recipients(w))
        if (r.id == text::slug(id))
            throw Error("O perfil de destinatário " + r.id + " (" + r.file + ") não pode ser usado: " + r.problem +
                        ". Corrija o arquivo.");
    throw Error("Perfil de destinatário não encontrado: " + std::string(id) + ". Consulte praesentatio destinatarios.");
}

std::vector<Model> models(const Workspace& w) {
    std::vector<Model> out;
    const std::string prefix = "templates/praesentatio/";
    for (unsigned i = 0; i < embedded::kCount; ++i) {
        const auto& [path, content] = embedded::kFiles[i];
        if (!text::starts_with(path, prefix) || files::extension(path) != ".org") continue;
        out.push_back(read_model(files::stem(path), "", std::string(content)));
    }
    const std::string folder = files::join(w.root(), "Templates/Praesentatio");
    for (const files::Entry& e : files::list(folder)) {
        if (!e.regular || e.link || files::extension(e.name) != ".org" || e.size > files::kMaxText) continue;
        Model m = read_model(files::stem(e.name), "Templates/Praesentatio/" + e.name,
                             files::read(files::join(folder, e.name)));
        const auto same = std::find_if(out.begin(), out.end(), [&](const Model& x) { return x.slug == m.slug; });
        if (same != out.end())
            *same = std::move(m);  // the person's copy replaces the built-in one
        else
            out.push_back(std::move(m));
    }
    std::stable_sort(out.begin(), out.end(), [](const Model& a, const Model& b) {
        if (a.institution.empty() != b.institution.empty()) return !a.institution.empty();  // the institution's first
        return text::plain(a.name) < text::plain(b.name);
    });
    return out;
}

std::string model_for(const std::vector<Model>& all, std::string_view institution) {
    const std::string wanted = text::plain(text::trim(institution));
    if (wanted.empty()) return {};
    for (const Model& m : all)
        if (!m.institution.empty() && text::plain(m.institution) == wanted) return m.slug;
    return {};
}

std::string citation_style(const Workspace& w, const std::string& project) {
    const Project p = w.project(project);
    const std::string style = p.citation.empty() ? "ABNT" : p.citation;
    if (!csl_of(w.project_path(project), p.citation).empty()) return style + ", pelo estilo CSL do projeto";
    if (process::which("pandoc").empty()) return style + ", forma interna: o estilo CSL pede o Pandoc";
    return style + ", forma interna: STU116 instala o estilo CSL";
}

}  // namespace studium::praesentatio
