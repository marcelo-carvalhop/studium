#include "core/praesentatio.hpp"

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
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/investigatio.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/genres.hpp"
#include "embedded.hpp"

namespace studium::praesentatio {

namespace {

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

const std::set<std::string_view> kImage = {".png", ".svg", ".jpg", ".jpeg", ".pdf", ".gif"};
constexpr uintmax_t kMaxAsset = 64u << 20;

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

std::string read_project(const std::string& root, const std::string& relative, uintmax_t limit = files::kMaxText) {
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

void write_manifest(const std::string& root, const Package& p, Json base, std::string_view change = {}) {
    if (!base.is_object()) base = Json::object();
    base.set("formato_manifesto", 1).set("destino", p.destination).set("formato", p.layout);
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
}

// ================================================================== sources

// What the composition reads from the other modules, once for every package.
// The CSL file of the style a project names, installed by STU116; empty when there is none or no Pandoc.
std::string csl_of(const std::string& root, const std::string& citation) {
    if (citation.empty() || root.empty() || process::which("pandoc").empty()) return {};
    std::string id = text::plain(citation);
    for (const auto& [label, key] : bib::installed_styles(root))
        if (text::plain(label) == text::plain(citation) || key == citation) id = key;
    const std::string path = files::join(root, "Bibliotheca/Estilos/" + id + ".csl");
    return files::is_file(path) && files::is_file(files::join(root, "Bibliotheca/referencias.bib")) ? path : "";
}

struct Sources {
    std::map<std::string, bib::Record> references;
    std::vector<investigatio::Hypothesis> hypotheses;
    std::vector<investigatio::Experiment> experiments;
    std::vector<investigatio::Diary> diary;
    std::map<std::string, notae::Note> notes;  // by path
    std::string citation;                      // style of the project
    std::string project_title, author;
    std::string root;  // of the project
    std::string csl;   // Bibliotheca/Estilos/<estilo>.csl, when installed and Pandoc can apply it

    Sources(const Workspace& w, const std::string& p) {
        const auto attempt = [](auto&& f) {
            try {
                f();
            } catch (const std::exception&) {}
        };
        attempt([&] {
            for (bib::Record& r : bib::list(w, p)) references[r.key] = std::move(r);
        });
        attempt([&] { hypotheses = investigatio::hypotheses(w, p); });
        attempt([&] { experiments = investigatio::experiments(w, p); });
        attempt([&] { diary = investigatio::diary(w, p); });
        attempt([&] {
            for (notae::Note& n : notae::list(w, p)) notes[n.path] = std::move(n);
        });
        attempt([&] {
            const Project project = w.project(p);
            citation = project.citation;
            project_title = project.title;
            root = w.project_path(p);
        });
        author = origem::authorship_of(w, p);  // the project's, wherever it is opened
        // The CSL style of the project, as the export of the Scriptorium finds it (STU116 installs it).
        attempt([&] { csl = csl_of(root, citation); });
    }
    bool numeric() const {
        const std::string s = text::plain(citation);
        return s == "ieee" || s == "vancouver" || s == "sbc" || s == "acm";
    }
};

// ================================================================== audit scanners

bool boundary(std::string_view s, size_t i) {  // start of a token
    return i == 0 || markup::is_space(s[i - 1]) ||
           std::string_view("\"'([{<=,;").find(s[i - 1]) != std::string_view::npos;
}

size_t token_end(std::string_view s, size_t i) {
    while (i < s.size() && !markup::is_space(s[i]) && std::string_view("\"'<>)]}").find(s[i]) == std::string_view::npos)
        ++i;
    return i;
}

// Paths of the person's machine: /home/ana/..., C:\Users\..., ~/..., file://...
std::vector<std::string> local_paths(std::string_view s, const std::string& root) {
    std::vector<std::string> out;
    static const std::string_view prefixes[] = {"/home/",        "/Users/",   "/root/", "/tmp/", "/mnt/",  "/media/",
                                                "/var/folders/", "/private/", "/opt/",  "/srv/", "file://"};
    for (size_t i = 0; i < s.size(); ++i) {
        bool hit = false;
        for (std::string_view p : prefixes)
            if (s.substr(i, p.size()) == p) hit = true;
        if (!root.empty() && s.substr(i, root.size()) == root) hit = true;
        if (s.substr(i, 2) == "~/" && boundary(s, i)) hit = true;
        if (i + 2 < s.size() && markup::is_letter(s[i]) && s[i + 1] == ':' && (s[i + 2] == '\\' || s[i + 2] == '/') &&
            boundary(s, i) && i + 3 < s.size() && !markup::is_space(s[i + 3]))
            hit = true;
        if (s.substr(i, 2) == "\\\\" && boundary(s, i) && i + 2 < s.size() && markup::is_word(s[i + 2])) hit = true;
        if (!hit) continue;
        // Inside an address of the web it is not a path of this machine: https://example.org/home/x.
        size_t start = i;
        while (start > 0 && !markup::is_space(s[start - 1]) &&
               std::string_view("\"'([{<").find(s[start - 1]) == std::string_view::npos)
            --start;
        const std::string_view token = s.substr(start, token_end(s, i) - start);
        if (token.find("://") != std::string_view::npos && token.substr(0, 7) != "file://") {
            i = start + token.size();
            continue;
        }
        out.emplace_back(s.substr(i, token_end(s, i) - i));
        i = token_end(s, i);
    }
    return out;
}

// Paths left inside a figure. SVG is text and is read whole. In PNG, JPEG, GIF and PDF only the readable runs
// are read, and only with the long prefixes: the short patterns (~/, C:\) would match compressed bytes by chance.
std::string path_in_asset(const std::string& root, const std::string& relative) {
    const std::string full = files::safe(root, relative);
    const auto st = files::stat(full);
    if (!st || !st->regular) throw Error("Figura não encontrada: " + relative + ".");
    struct Seen {
        long long modified;
        uintmax_t size;
        std::string found;
    };
    static std::mutex lock;
    static std::map<std::string, Seen> seen;  // the same figure, unchanged, is read once
    {
        const std::lock_guard<std::mutex> guard(lock);
        const auto it = seen.find(full);
        if (it != seen.end() && it->second.modified == st->modified && it->second.size == st->size)
            return it->second.found;
    }
    const std::string bytes = files::read(full, kMaxAsset);
    std::string found;
    if (files::extension(relative) == ".svg") {
        const auto paths = local_paths(bytes, root);
        if (!paths.empty()) found = paths.front();
    } else {
        static const std::string_view prefixes[] = {"/home/",   "/Users/",    "/root/",
                                                    "/mnt/",    "/media/",    "/var/folders/",
                                                    "file:///", ":\\Users\\", ":\\Documents and Settings\\"};
        size_t run = 0;
        for (size_t i = 0; i <= bytes.size() && found.empty(); ++i) {
            const bool readable = i < bytes.size() && static_cast<unsigned char>(bytes[i]) >= 0x20 &&
                                  static_cast<unsigned char>(bytes[i]) < 0x7F;
            if (readable) {
                ++run;
                continue;
            }
            if (run >= 8) {
                const std::string_view text(bytes.data() + i - run, run);
                for (std::string_view p : prefixes)
                    if (const size_t at = text.find(p); at != std::string_view::npos) {
                        found = std::string(text.substr(at > 0 && p[0] == ':' ? at - 1 : at, 60));
                        break;
                    }
                if (found.empty() && root.size() > 4 && text.find(root) != std::string_view::npos) found = root;
            }
            run = 0;
        }
    }
    const std::lock_guard<std::mutex> guard(lock);
    if (seen.size() > 4096) seen.clear();  // a bound, like every cache of the program
    seen[full] = {st->modified, st->size, found};
    return found;
}

std::vector<std::string> emails(std::string_view s) {
    std::vector<std::string> out;
    for (size_t at = s.find('@'); at != std::string_view::npos; at = s.find('@', at + 1)) {
        size_t a = at;
        while (a > 0 && (markup::is_word(s[a - 1]) || s[a - 1] == '.' || s[a - 1] == '-' || s[a - 1] == '+')) --a;
        size_t b = at + 1;
        while (b < s.size() && (markup::is_word(s[b]) || s[b] == '.' || s[b] == '-')) ++b;
        while (b > at + 1 && s[b - 1] == '.') --b;  // the full stop of the sentence
        const std::string_view domain = s.substr(at + 1, b - at - 1);
        if (a == at || domain.find('.') == std::string_view::npos || domain.back() == '.') continue;
        out.emplace_back(s.substr(a, b - a));
    }
    return out;
}

// Markers of unfinished, internal text that survived the cleaning.
std::string internal_marker(std::string_view line) {
    const std::string t = text::trim(line);
    for (std::string_view m : {"TODO:", "TODO ", "XXX ", "XXX:", "PENDENTE:"})  // at the start of a line
        if (text::starts_with(t, m)) return std::string(m);
    for (std::string_view m : {"FIXME", "XXX:", "<!--", "#+begin_comment", "#+BEGIN_COMMENT"})  // anywhere
        if (t.find(m) != std::string::npos) return std::string(m);
    return {};
}

bool private_visibility(const std::string& content) {
    const std::string v = text::plain(keyword(content, "STUDIUM_VISIBILITY"));
    return !(v == "public" || v == "publica" || v == "compartilhada" || v == "shared");
}

// ================================================================== composition

// A number of a result table as a report in Portuguese writes it: "0.19235384" -> "0,1924".
std::string decimal(const std::string& cell) {
    const std::string t = text::trim(cell);
    if (t.empty() || t.size() > 40) return cell;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end != t.c_str() + t.size() || t.find_first_of("eE") != std::string::npos ||
        t.find_first_of("0123456789") == std::string::npos)
        return cell;
    if (t.find('.') == std::string::npos) return t;
    char b[48];
    std::snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

std::string humanize(std::string_view stem) {
    std::string s(stem);
    for (char& c : s)
        if (c == '-' || c == '_') c = ' ';
    s = text::trim(s);
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

// A Markdown text as Org, for the few constructs a section of text uses.
std::string markdown_to_org(const std::string& md) {
    std::string out;
    bool fence = false;
    for (const std::string& line : text::lines(md)) {
        const std::string t = text::trim(line);
        if (text::starts_with(t, "```") || text::starts_with(t, "~~~")) {
            out += fence ? "#+end_src\n" : "#+begin_src " + text::trim(t.substr(3)) + "\n";
            fence = !fence;
            continue;
        }
        if (fence) {
            out += line + "\n";
            continue;
        }
        size_t hashes = 0;
        while (hashes < t.size() && t[hashes] == '#') ++hashes;
        if (hashes && hashes < t.size() && t[hashes] == ' ') {
            out += std::string(hashes, '*') + " " + text::trim(t.substr(hashes)) + "\n";
            continue;
        }
        if (text::starts_with(t, "![") && t.back() == ')' && t.find("](") != std::string::npos) {
            const size_t mid = t.find("](");
            out += "#+caption: " + t.substr(2, mid - 2) + "\n[[file:" + t.substr(mid + 2, t.size() - mid - 3) + "]]\n";
            continue;
        }
        std::string converted;
        for (size_t i = 0; i < line.size(); ++i) {
            if (line.compare(i, 2, "**") == 0) {
                converted += '*';
                ++i;
            } else if (line[i] == '`') {
                converted += '=';
            } else if (line[i] == '[' && line.compare(i, 2, "[@") == 0) {
                const size_t close = line.find(']', i);
                if (close == std::string::npos) {
                    converted += line[i];
                    continue;
                }
                converted += "[cite:" + line.substr(i + 1, close - i - 1) + "]";
                i = close;
            } else if (line[i] == '[') {
                const size_t mid = line.find("](", i), close = mid == std::string::npos ? mid : line.find(')', mid);
                if (mid == std::string::npos || close == std::string::npos) {
                    converted += line[i];
                    continue;
                }
                converted +=
                    "[[" + line.substr(mid + 2, close - mid - 2) + "][" + line.substr(i + 1, mid - i - 1) + "]]";
                i = close;
            } else {
                converted += line[i];
            }
        }
        out += (text::starts_with(t, "> ") ? ": " + t.substr(2) : converted) + "\n";
    }
    if (fence) out += "#+end_src\n";
    return out;
}

class Composer {
public:
    Composer(const Workspace& w, const std::string& project, const Package& p, const Sources& s)
        : project_(project), root_(w.project_path(project)), package_(p), sources_(s) {}

    Compiled run() {
        out_.title = package_.title;
        if (!package_.problem.empty()) critical("manifesto", package_.problem, manifest_path(package_.slug));
        for (const Item& item : package_.items) items_[item.target] = &item;
        std::string outline;
        try {
            outline = read_project(root_, package_.path);
        } catch (const std::exception& e) {
            critical("ausente", e.what(), package_.path);
        }
        if (outline.empty() && out_.findings.empty())
            critical("ausente", "A pauta está vazia ou não existe.", package_.path);
        anomalies(outline, package_.path);
        try {
            org(notae::publishable(drop_internal(outline), "org"), package_.path, 0, true);
        } catch (const std::exception& e) {
            critical("região privada", e.what(), package_.path);
        }
        // Items without a line of the outline: at the end, so that nothing chosen is lost.
        for (const Item& item : package_.items) {
            if (placed_.count(item.target) || item.kind == ItemKind::Reference) continue;
            warning("sem lugar na pauta", item.target + ": acrescentado ao fim. Mova a linha #+INCLUIR: na pauta.",
                    package_.path);
            expand(item, 1);
        }
        for (const Item& item : package_.items)
            if (item.kind == ItemKind::Reference) authorize(item);
        citations();
        audit_text();
        close_references();
        empty_sections();
        std::stable_sort(out_.findings.begin(), out_.findings.end(),
                         [](const Finding& a, const Finding& b) { return a.critical && !b.critical; });
        return std::move(out_);
    }

private:
    // ---- findings
    void critical(std::string category, std::string detail, std::string path = {}, int line = 0) {
        add(true, std::move(category), std::move(detail), std::move(path), line);
    }
    void warning(std::string category, std::string detail, std::string path = {}, int line = 0) {
        add(false, std::move(category), std::move(detail), std::move(path), line);
    }
    void add(bool critical, std::string category, std::string detail, std::string path, int line) {
        for (const Finding& f : out_.findings)
            if (f.category == category && f.detail == detail && f.path == path) return;
        out_.findings.push_back({critical, std::move(category), std::move(detail), std::move(path), line});
    }
    // The line of a file where a piece of text is: findings point at it.
    int locate(const std::string& path, std::string_view needle) {
        if (path.empty() || needle.empty()) return 0;
        auto it = cache_.find(path);
        if (it == cache_.end()) {
            std::string content;
            try {
                content = read_project(root_, path.substr(0, path.find("::")));
            } catch (const std::exception&) {}
            it = cache_.emplace(path, std::move(content)).first;
        }
        const size_t at = it->second.find(needle);
        return at == std::string::npos
                   ? 0
                   : static_cast<int>(std::count(it->second.begin(), it->second.begin() + long(at), '\n')) + 1;
    }

    // "#+ANOMALIA:" marks a deviation the text has not dealt with yet: it never goes out silently.
    void anomalies(const std::string& raw, const std::string& path) {
        const std::vector<std::string> lines = text::lines(raw);
        for (size_t i = 0; i < lines.size(); ++i)
            if (text::starts_with(text::fold(text::trim(lines[i])), "#+anomalia"))
                critical("anomalia",
                         "Anomalia não tratada: " + text::clip(text::trim(text::trim(lines[i]).substr(10)), 60) +
                             ". Descreva-a como limitação e retire a marca, ou deixe o trecho de fora.",
                         path, int(i) + 1);
    }

    // The outline's own agenda heading and the subtrees tagged :noexport: are never content.
    static std::string drop_internal(const std::string& raw) {
        std::string out;
        int skipping = 0;
        for (const std::string& line : text::lines(raw)) {
            const int level = level_of(line);
            if (skipping && level && level <= skipping) skipping = 0;
            if (!skipping && level && (has_tag(line, "praesentatio") || has_tag(line, "noexport"))) skipping = level;
            if (!skipping) out += line + "\n";
        }
        return out;
    }

    // ---- Org into nodes
    void node(Node n) {
        n.origin = origin_;
        out_.nodes.push_back(std::move(n));
    }

    void org(const std::string& cleaned, const std::string& path, int shift, bool outline) {
        const std::string saved = origin_;
        origin_ = path;
        const std::vector<std::string> lines = text::lines(cleaned);
        std::string paragraph, caption;
        int level = shift;
        const auto flush = [&] {
            if (paragraph.empty()) return;
            Node n;
            n.text = paragraph;
            node(std::move(n));
            paragraph.clear();
        };
        for (size_t i = 0; i < lines.size(); ++i) {
            const std::string& line = lines[i];
            const std::string t = text::trim(line);
            const std::string low = text::fold(t);
            if (text::starts_with(low, "#+begin_")) {
                flush();
                std::string block = low.substr(8);
                block = block.substr(0, block.find(' '));
                Node n;
                n.kind = block == "quote" || block == "verse" || block == "center" ? Node::Quote : Node::Code;
                size_t k = i + 1;
                for (; k < lines.size() && !text::starts_with(text::fold(text::trim(lines[k])), "#+end_" + block); ++k)
                    n.lines.push_back(lines[k]);
                i = k;
                if (block != "export" && block != "comment") node(std::move(n));
                continue;
            }
            if (text::starts_with(low, "#+incluir:")) {
                flush();
                if (outline)
                    include(text::trim(t.substr(10)), level, int(i));
                else
                    warning("inclusão aninhada", "Um trecho não inclui outros itens: " + text::trim(t.substr(10)) + ".",
                            path);
                continue;
            }
            if (text::starts_with(low, "#+caption:")) {
                caption = text::trim(t.substr(10));
                continue;
            }
            if (text::starts_with(t, "#+")) continue;
            if (const int stars = level_of(line)) {
                flush();
                Node n;
                n.kind = Node::Heading;
                n.level = stars + shift;
                n.text = heading_title(line);
                level = n.level;
                const bool references = outline && text::starts_with(text::plain(n.text), "referencia");
                node(std::move(n));
                if (references && !references_placed_) {
                    references_placed_ = true;
                    Node r;
                    r.kind = Node::References;
                    node(std::move(r));
                }
                continue;
            }
            if (t.empty()) {
                flush();
                continue;
            }
            if (t[0] == '|') {
                flush();
                Node n;
                n.kind = Node::Table;
                n.text = caption;
                caption.clear();
                bool header = false;
                for (; i < lines.size() && !text::trim(lines[i]).empty() && text::trim(lines[i])[0] == '|'; ++i) {
                    const std::string row = text::trim(lines[i]);
                    if (text::starts_with(row, "|-")) {
                        header = header || n.rows.size() == 1;
                        continue;
                    }
                    std::vector<std::string> cells;
                    for (const std::string& c : text::split(std::string_view(row).substr(1), '|'))
                        cells.push_back(text::trim(c));
                    if (!cells.empty() && cells.back().empty() && row.back() == '|') cells.pop_back();
                    n.rows.push_back(std::move(cells));
                }
                --i;
                if (!header && n.rows.size() > 1)
                    n.rows.insert(n.rows.begin(), std::vector<std::string>(n.rows[0].size()));
                if (!n.rows.empty()) node(std::move(n));
                continue;
            }
            if (t == ":" || text::starts_with(t, ": ")) {
                flush();
                Node n;
                n.kind = Node::Code;
                for (;
                     i < lines.size() && (text::trim(lines[i]) == ":" || text::starts_with(text::trim(lines[i]), ": "));
                     ++i)
                    n.lines.push_back(text::trim(lines[i]).size() > 2 ? text::trim(lines[i]).substr(2) : "");
                --i;
                node(std::move(n));
                continue;
            }
            if (text::starts_with(t, "[[") && t.size() > 4 && t.compare(t.size() - 2, 2, "]]") == 0 &&
                t.find("]]") == t.size() - 2) {
                std::string link = t.substr(2, t.size() - 4);
                link = link.substr(0, link.find("]["));
                if (text::starts_with(link, "file:")) link = link.substr(5);
                if (kImage.count(files::extension(link)) && link.find("://") == std::string::npos) {
                    flush();
                    figure_in_text(link, path, caption, int(i));
                    caption.clear();
                    continue;
                }
            }
            if (const auto item = list_item(line)) {
                flush();
                Node n;
                n.kind = Node::Item;
                n.level = item->depth;
                n.ordered = item->ordered;
                n.text = item->text;
                while (i + 1 < lines.size() && !text::trim(lines[i + 1]).empty() && !list_item(lines[i + 1]) &&
                       !level_of(lines[i + 1]) && indentation(lines[i + 1]) > item->indent)
                    n.text += " " + text::trim(lines[++i]);
                node(std::move(n));
                continue;
            }
            if (t.find_first_not_of('-') == std::string::npos && t.size() >= 5) {
                flush();
                continue;
            }
            paragraph += (paragraph.empty() ? "" : " ") + t;
        }
        flush();
        origin_ = saved;
    }

    static int indentation(std::string_view line) {
        int n = 0;
        while (n < int(line.size()) && (line[size_t(n)] == ' ' || line[size_t(n)] == '\t')) ++n;
        return n;
    }

    struct ListItem {
        int indent, depth;
        bool ordered;
        std::string text;
    };
    static std::optional<ListItem> list_item(std::string_view line) {
        const int indent = indentation(line);
        const std::string_view t = line.substr(size_t(indent));
        size_t body = 0;
        bool ordered = false;
        if (t.size() > 2 && (t[0] == '-' || t[0] == '+' || (t[0] == '*' && indent > 0)) && t[1] == ' ') {
            body = 2;
        } else {
            size_t d = 0;
            while (d < t.size() && markup::is_digit(t[d])) ++d;
            if (d == 0 || d + 1 >= t.size() || (t[d] != '.' && t[d] != ')') || t[d + 1] != ' ') return std::nullopt;
            body = d + 2;
            ordered = true;
        }
        std::string rest = text::trim(t.substr(body));
        if (rest.size() >= 3 && rest[0] == '[' && rest[2] == ']' &&
            std::string_view(" xX-").find(rest[1]) != std::string_view::npos)
            rest = text::trim(rest.substr(3));
        return ListItem{indent, indent / 2, ordered, rest};
    }

    // ---- figures and assets
    std::string asset_for(const std::string& source, std::string prefix = {}) {
        for (const Asset& a : out_.assets)
            if (a.source == source) return a.name;
        std::string stem = text::slug(files::stem(source)), ext = files::extension(source);
        if (stem.empty()) stem = "figura";
        if (!prefix.empty()) stem = prefix + "-" + stem;
        std::string name = "figuras/" + stem + ext;
        for (int n = 2; names_.count(name); ++n) name = "figuras/" + stem + "-" + std::to_string(n) + ext;
        names_.insert(name);
        out_.assets.push_back({source, name});
        // Metadata of the file itself, where plotting programs and editors leave the path of the script.
        try {
            if (const std::string p = path_in_asset(root_, source); !p.empty())
                critical("caminho local",
                         "Metadados de " + source + " contêm " + text::clip(p, 50) +
                             ". Exporte a figura de novo sem metadados.",
                         source);
        } catch (const std::exception& e) {
            critical("ausente", e.what(), source);
        }
        return name;
    }

    void figure_in_text(const std::string& link, const std::string& from, const std::string& caption, int line) {
        if (link.empty() || link[0] == '/' || link[0] == '~' || link.find(":\\") != std::string::npos) {
            critical("caminho local", "Figura com caminho da máquina: " + link + ". Use um caminho dentro do projeto.",
                     from, locate(from, link));
            return;
        }
        const std::string source = files::normalize(files::join(files::parent(from.substr(0, from.find("::"))), link));
        if (text::starts_with(source, "..") || !project_file(root_, source)) {
            critical("ausente", "Figura não encontrada: " + link + ".", from, locate(from, link));
            return;
        }
        (void)line;
        Node n;
        n.kind = Node::Figure;
        n.text = caption.empty() ? humanize(files::stem(source)) : caption;
        n.asset = asset_for(source);
        node(std::move(n));
    }

    // Results come from experiments that were executed, or the audit says why not.
    void validate_result(const std::string& target) {
        const std::string prefix = "Investigatio/experimentos/";
        if (!text::starts_with(target, prefix)) {
            warning("resultado não registrado", target + " está fora de um experimento do Investigatio.", target);
            return;
        }
        const std::string id =
            text::upper(target.substr(prefix.size(), target.find('/', prefix.size()) - prefix.size()));
        const auto e = std::find_if(sources_.experiments.begin(), sources_.experiments.end(),
                                    [&](const investigatio::Experiment& x) { return text::upper(x.id) == id; });
        if (e == sources_.experiments.end()) {
            warning("resultado não registrado", target + ": experimento sem ficha no Investigatio.", target);
        } else if (e->status != "executado") {
            critical("resultado não validado",
                     id + " está " + e->status + ": publique resultados de experimentos executados.", e->path);
        }
        for (const investigatio::Diary& d : sources_.diary)
            if (d.anomaly && text::upper(d.experiment) == id)
                warning("anomalia registrada",
                        id + ", " + d.date.substr(0, 10) + ": " + text::clip(text::trim(d.text), 60) +
                            ". Diga como ela afeta o resultado.",
                        "Investigatio/diario.org", locate("Investigatio/diario.org", d.text.substr(0, 40)));
    }

    // ---- items
    void include(const std::string& target, int level, int line) {
        const auto it = items_.find(target);
        if (it == items_.end()) {
            warning("fora do pacote",
                    "#+INCLUIR: " + target + " não é um item do pacote e foi ignorado. Inclua com i em STU172.",
                    package_.path, locate(package_.path, "#+INCLUIR: " + target));
            (void)line;
            return;
        }
        placed_.insert(target);
        expand(*it->second, level);
    }

    void expand(const Item& item, int level) {
        const std::string& target = item.target;
        const size_t sep = target.find("::");
        const std::string path = target.substr(0, sep), anchor = sep == std::string::npos ? "" : target.substr(sep + 2);
        const std::string saved = origin_;
        origin_ = path;
        switch (item.kind) {
            case ItemKind::Hypothesis:
            case ItemKind::Objective: {
                const auto h =
                    std::find_if(sources_.hypotheses.begin(), sources_.hypotheses.end(),
                                 [&](const investigatio::Hypothesis& x) { return text::upper(x.id) == anchor; });
                if (h == sources_.hypotheses.end()) {
                    critical("ausente", anchor + " não está em Investigatio/hipoteses.org.", package_.path);
                    break;
                }
                Node n;
                n.text = "*" + h->id + ".* " + h->title;
                if (!n.text.empty() && std::string_view(".!?").find(n.text.back()) == std::string_view::npos)
                    n.text += ".";
                if (!h->objective_record) {
                    n.text += " Situação: " + h->status + ".";
                    if (h->status == "em aberto")
                        warning("hipótese em aberto",
                                h->id + " ainda não foi testada: apresente-a como hipótese, não como resultado.",
                                "Investigatio/hipoteses.org", locate("Investigatio/hipoteses.org", "* " + h->id));
                    std::vector<std::string> tested;
                    for (const investigatio::Experiment& e : sources_.experiments)
                        if (text::upper(e.hypothesis) == text::upper(h->id) && !e.retired)
                            tested.push_back(e.id + ", " + e.status);
                    if (!tested.empty()) n.text += " Experimentos: " + text::join(tested, "; ") + ".";
                } else if (!h->objective.empty()) {
                    n.text += " " + h->objective;
                }
                node(std::move(n));
                break;
            }
            case ItemKind::Figure: {
                if (!project_file(root_, path)) {
                    critical("ausente", "Figura não encontrada: " + path + ".", package_.path);
                    break;
                }
                validate_result(path);
                Node n;
                n.kind = Node::Figure;
                n.text = item.caption.empty() ? humanize(files::stem(path)) : item.caption;
                const std::string prefix = text::starts_with(path, "Investigatio/experimentos/")
                                               ? text::fold(files::name(files::parent(path)))
                                               : std::string();
                n.asset = asset_for(path, prefix);
                node(std::move(n));
                break;
            }
            case ItemKind::Table: {
                std::string raw;
                try {
                    raw = read_project(root_, path);
                } catch (const std::exception& e) {
                    critical("ausente", e.what(), path);
                    break;
                }
                if (raw.empty()) {
                    critical("ausente", "Tabela não encontrada ou vazia: " + path + ".", package_.path);
                    break;
                }
                validate_result(path);
                Node n;
                n.kind = Node::Table;
                n.text = item.caption.empty() ? humanize(files::stem(path)) : item.caption;
                n.rows = csv::parse(raw);
                for (auto& row : n.rows)
                    for (std::string& cell : row) cell = decimal(cell);
                if (n.rows.size() > 61) {
                    warning("tabela longa",
                            path + ": " + std::to_string(n.rows.size() - 1) + " linhas; publicadas as 60 primeiras.",
                            path);
                    n.rows.resize(61);
                }
                node(std::move(n));
                break;
            }
            case ItemKind::Note:
            case ItemKind::Excerpt: text_item(item, path, anchor, level); break;
            case ItemKind::Reference: break;  // the list of references
        }
        origin_ = saved;
    }

    void text_item(const Item& item, const std::string& path, const std::string& anchor, int level) {
        std::string raw;
        try {
            raw = read_project(root_, path);
        } catch (const std::exception& e) {
            critical("ausente", e.what(), path);
            return;
        }
        if (raw.empty()) {
            critical("ausente", "Texto não encontrado ou vazio: " + path + ".", package_.path);
            return;
        }
        const bool md = files::extension(path) == ".md";
        if (item.kind == ItemKind::Note) {
            if (private_visibility(raw))
                critical("nota privada",
                         path + " é uma nota privada. Leve o conteúdo para um texto do Scriptorium, ou "
                                "marque a nota como pública.",
                         path, locate(path, "STUDIUM_VISIBILITY"));
            const auto note = sources_.notes.find(path);
            if (note != sources_.notes.end() && note->second.epistemic == "especulacao")
                critical("especulação", path + " está classificada como especulação.", path);
            else if (note != sources_.notes.end() && note->second.epistemic == "hipotese")
                warning("hipótese", path + " está classificada como hipótese: apresente-a como tal.", path);
        }
        // A section: from its heading to the next one of the same level or above.
        int top = 1;
        if (!anchor.empty()) {
            const std::vector<std::string> lines = text::lines(raw);
            std::string part;
            bool found = false;
            int depth = 0;
            for (const std::string& line : lines) {
                int stars = md ? 0 : level_of(line);
                if (md) {
                    const std::string t = text::trim(line);
                    size_t h = 0;
                    while (h < t.size() && t[h] == '#') ++h;
                    if (h && h < t.size() && t[h] == ' ') stars = int(h);
                }
                if (found && stars && stars <= depth) break;
                if (!found && stars) {
                    const std::string title =
                        md ? text::trim(text::trim(line).substr(size_t(stars))) : heading_title(line);
                    if (text::fold(title) == text::fold(anchor)) {
                        found = true;
                        depth = stars;
                    }
                }
                if (found) part += line + "\n";
            }
            if (!found) {
                critical("ausente", "Seção não encontrada: " + anchor + " em " + path + ".", path);
                return;
            }
            raw = part;
            top = depth;
        }
        anomalies(raw, path);
        std::string cleaned;
        try {
            cleaned = notae::publishable(md ? raw : drop_internal(raw), md ? "markdown" : "org");
        } catch (const std::exception& e) {
            critical("região privada", std::string(e.what()) + " " + path + ".", path);
            return;
        }
        if (md) cleaned = markdown_to_org(cleaned);
        org(cleaned, item.target, level + 1 - top, false);
    }

    void authorize(const Item& item) {
        const std::string key = item.target.substr(1);
        const auto it = sources_.references.find(key);
        if (it == sources_.references.end()) {
            critical("referência ausente", item.target + " não está na Bibliotheca.", package_.path);
            return;
        }
        if (it->second.retired())
            critical("referência retirada", item.target + " foi retirada da Bibliotheca.", package_.path);
        if (std::find(out_.references.begin(), out_.references.end(), key) == out_.references.end())
            out_.references.push_back(key);
        authorized_.insert(key);
    }

    // ---- what the text cites
    void citations() {
        const auto visit = [&](const std::string& s, const std::string& origin) {
            for (const std::string& key : markup::cited_keys(s, false)) cite(key, origin);
            for (const markup::Token& t : markup::citation_groups(s))
                if (t.kind == markup::Token::Citation) cite(std::string(t.key), origin);
        };
        for (const Node& n : out_.nodes) {
            visit(n.text, n.origin);
            for (const auto& row : n.rows)
                for (const std::string& c : row) visit(c, n.origin);
        }
    }

    void cite(const std::string& key, const std::string& origin) {
        if (key.empty() || std::find(out_.references.begin(), out_.references.end(), key) != out_.references.end())
            return;
        const auto it = sources_.references.find(key);
        const std::string where = origin.substr(0, origin.find("::"));
        if (it == sources_.references.end()) {
            critical("citação sem referência", "@" + key + " não está na Bibliotheca.", where,
                     locate(where, "@" + key));
            return;
        }
        if (it->second.retired()) critical("referência retirada", "@" + key + " foi retirada da Bibliotheca.", where);
        if (!authorized_.count(key))
            warning("citação não autorizada",
                    "@" + key + " é citada e entra nas referências; inclua-a no pacote para autorizar.", where,
                    locate(where, "@" + key));
        out_.references.push_back(key);
    }

    // ---- what must not leave the project
    void audit_text() {
        const auto scan = [&](const std::string& s, const std::string& origin) {
            const std::string where = origin.substr(0, origin.find("::"));
            for (const std::string& p : local_paths(s, root_))
                critical("caminho local", text::clip(p, 60) + " revela a máquina e a pasta de quem escreveu.", where,
                         locate(where, p));
            if (s.find("Notae/") != std::string::npos || s.find("[[id:") != std::string::npos ||
                s.find("{{notae:") != std::string::npos)
                critical("nota privada", "Referência a uma nota privada no texto publicado.", where,
                         locate(where, s.find("Notae/") != std::string::npos ? "Notae/" : "[[id:"));
            if (const std::string m = internal_marker(s); !m.empty())
                critical("comentário interno", "Marca " + text::trim(m) + " no texto publicado.", where,
                         locate(where, text::trim(m)));
            for (const std::string& e : emails(s))
                warning("dado pessoal", "Endereço de e-mail no texto: " + e + ".", where, locate(where, e));
            for (size_t at = s.find("[[file:"); at != std::string::npos; at = s.find("[[file:", at + 1))
                warning("vínculo local", "Vínculo para arquivo do projeto: publica-se só a descrição.", where,
                        locate(where, s.substr(at, 20)));
        };
        for (const Node& n : out_.nodes) {
            scan(n.text, n.origin);
            for (const std::string& l : n.lines) scan(l, n.origin);
            for (const auto& row : n.rows)
                for (const std::string& c : row) scan(c, n.origin);
        }
    }

    void close_references() {
        const auto placeholder = std::find_if(out_.nodes.begin(), out_.nodes.end(),
                                              [](const Node& n) { return n.kind == Node::References; });
        if (out_.references.empty()) {
            if (placeholder != out_.nodes.end()) out_.nodes.erase(placeholder);
            return;
        }
        if (placeholder == out_.nodes.end()) {
            Node h;
            h.kind = Node::Heading;
            h.level = 1;
            h.text = "Referências";
            out_.nodes.push_back(std::move(h));
            Node r;
            r.kind = Node::References;
            out_.nodes.push_back(std::move(r));
        }
    }

    // A heading of the outline with nothing below it would go out as an unfinished page.
    void empty_sections() {
        std::vector<std::string> empty;
        for (size_t i = out_.nodes.size(); i-- > 0;) {
            const Node& n = out_.nodes[i];
            if (n.kind != Node::Heading) continue;
            size_t k = i + 1;
            bool content = false;
            for (; k < out_.nodes.size() && !(out_.nodes[k].kind == Node::Heading && out_.nodes[k].level <= n.level);
                 ++k)
                if (out_.nodes[k].kind != Node::Heading) content = true;
            if (content) continue;
            if (n.origin == package_.path) empty.push_back(n.text);
            out_.nodes.erase(out_.nodes.begin() + long(i), out_.nodes.begin() + long(k));
        }
        if (empty.empty()) return;
        std::reverse(empty.begin(), empty.end());
        warning(empty.size() == 1 ? "seção vazia" : "seções vazias",
                text::join(empty, "; ") + (empty.size() == 1 ? ": sem conteúdo, fica" : ": sem conteúdo, ficam") +
                    " de fora da publicação.",
                package_.path, locate(package_.path, "* " + empty.front()));
    }

    std::string project_, root_;
    const Package& package_;
    const Sources& sources_;
    Compiled out_;
    std::map<std::string, const Item*> items_;
    std::set<std::string> placed_, names_, authorized_;
    std::map<std::string, std::string> cache_;
    std::string origin_;
    bool references_placed_ = false;
};

// ================================================================== writing

enum class Out { Markdown, Latex, Html, Plain };

std::string escape(std::string_view s, Out f) {
    if (f == Out::Plain) return std::string(s);
    std::string out;
    for (char c : s) {
        if (f == Out::Html) {
            if (c == '&')
                out += "&amp;";
            else if (c == '<')
                out += "&lt;";
            else if (c == '>')
                out += "&gt;";
            else if (c == '"')
                out += "&quot;";
            else
                out += c;
        } else if (f == Out::Latex) {
            switch (c) {
                case '\\': out += "\\textbackslash{}"; break;
                case '{': out += "\\{"; break;
                case '}': out += "\\}"; break;
                case '$': out += "\\$"; break;
                case '&': out += "\\&"; break;
                case '%': out += "\\%"; break;
                case '#': out += "\\#"; break;
                case '_': out += "\\_"; break;
                case '~': out += "\\textasciitilde{}"; break;
                case '^': out += "\\textasciicircum{}"; break;
                default: out += c;
            }
        } else {
            if (std::string_view("\\`*_[]<>").find(c) != std::string_view::npos) out += '\\';
            out += c;
        }
    }
    return out;
}

// Authors as ABNT writes them: "DAVIS, R. I.; BURNS, A.".
struct Person {
    std::string last, first;
    bool institution = false;
};

std::vector<Person> people(const std::string& authors) {
    std::vector<Person> out;
    std::string left = authors;
    while (!text::trim(left).empty()) {
        const size_t pos = left.find(" and ");
        std::string one = text::trim(left.substr(0, pos));
        left = pos == std::string::npos ? "" : left.substr(pos + 5);
        Person p;
        if (one.size() >= 2 && one.front() == '{' && one.back() == '}') {
            p.last = one.substr(1, one.size() - 2);
            p.institution = true;
        } else if (const size_t comma = one.find(','); comma != std::string::npos) {
            p.last = text::trim(one.substr(0, comma));
            p.first = text::trim(one.substr(comma + 1));
        } else if (const size_t space = one.rfind(' '); space != std::string::npos) {
            p.last = one.substr(space + 1);
            p.first = one.substr(0, space);
        } else {
            p.last = one;
        }
        out.push_back(std::move(p));
    }
    return out;
}

std::string initials(const std::string& first) {
    std::string out;
    for (const std::string& w : text::split(first, ' ')) {
        if (w.empty()) continue;
        size_t i = 0;
        text::decode(w, i);
        out += (out.empty() ? "" : " ") + text::upper(w.substr(0, i)) + ".";
    }
    return out;
}

std::string year_of(const bib::Record& r) {
    const std::string d = r.get("date");
    return d.size() >= 4 ? d.substr(0, 4) : "s.d.";
}

// ================================================================== CSL, through Pandoc

using Keys = std::vector<std::pair<std::string, std::string>>;  // key, locator

// The inside of "[cite:…]" after the colon: "@a, p. 3; @b".
Keys cite_keys(std::string_view inside) {
    Keys keys;
    for (const std::string& part : text::split(inside, ';')) {
        const std::string t = text::trim(part);
        const size_t at = t.find('@');
        if (at == std::string::npos) continue;
        size_t end = at + 1;
        while (end < t.size() &&
               (markup::is_word(t[end]) || std::string_view(".:-/").find(t[end]) != std::string_view::npos))
            ++end;
        while (end > at + 1 && (t[end - 1] == '.' || t[end - 1] == ':')) --end;
        std::string locator = text::trim(t.substr(end));
        if (!locator.empty() && locator.front() == ',') locator = text::trim(locator.substr(1));
        keys.emplace_back(t.substr(at + 1, end - at - 1), locator);
    }
    return keys;
}

std::string signature(const Keys& keys) {
    std::string out;
    for (const auto& [key, locator] : keys) out += key + "\x1f" + locator + "\x1e";
    return out;
}

// Every citation of a text, in order: "[cite:…]" groups, and bare @keys of the authorized references.
void scan_citations(std::string_view s, const std::set<std::string>& known, std::vector<Keys>& out) {
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 5, "[cite") == 0) {
            const size_t colon = s.find(':', i), close = s.find(']', i);
            if (colon != std::string_view::npos && close != std::string_view::npos && colon < close) {
                Keys keys = cite_keys(s.substr(colon + 1, close - colon - 1));
                if (!keys.empty()) out.push_back(std::move(keys));
                i = close;
                continue;
            }
        }
        if (s[i] == '@' && (i == 0 || !markup::is_word(s[i - 1])) && i + 1 < s.size() && markup::is_word(s[i + 1])) {
            size_t end = i + 1;
            while (end < s.size() &&
                   (markup::is_word(s[end]) || std::string_view(".:-/").find(s[end]) != std::string_view::npos))
                ++end;
            while (end > i + 1 && (s[end - 1] == '.' || s[end - 1] == ':')) --end;
            const std::string key(s.substr(i + 1, end - i - 1));
            if (known.count(key)) out.push_back({{key, ""}});
            i = end - 1;
        }
    }
}

// What citeproc writes in HTML (emphasis, small capitals, super- and subscripts, links), in the target format.
std::string from_html(std::string_view html, Out f) {
    std::string out, plain;
    std::vector<std::string> closing;
    const auto flush = [&] {
        if (!plain.empty()) out += escape(plain, f);
        plain.clear();
    };
    const auto attribute = [](std::string_view tag, std::string_view name) -> std::string {
        const size_t at = tag.find(std::string(name) + "=\"");
        if (at == std::string_view::npos) return {};
        const size_t from = at + name.size() + 2, to = tag.find('"', from);
        return to == std::string_view::npos ? std::string() : std::string(tag.substr(from, to - from));
    };
    for (size_t i = 0; i < html.size();) {
        const char c = html[i];
        if (c == '<') {
            const size_t end = html.find('>', i);
            if (end == std::string_view::npos) break;
            const std::string_view tag = html.substr(i + 1, end - i - 1);
            i = end + 1;
            flush();
            const bool close = !tag.empty() && tag[0] == '/';
            std::string name(tag.substr(close ? 1 : 0, tag.find_first_of(" /\t", close ? 1 : 0) - (close ? 1 : 0)));
            name = text::fold(name);
            if (name == "br") {
                plain += ' ';
                continue;
            }
            if (close) {
                if (!closing.empty()) {
                    if (!(closing.back() == " " && !out.empty() && out.back() == ' ')) out += closing.back();
                    closing.pop_back();
                }
                continue;
            }
            std::string open, shut;
            if (name == "em" || name == "i") {
                open = f == Out::Html ? "<em>" : f == Out::Latex ? "\\emph{" : f == Out::Markdown ? "*" : "";
                shut = f == Out::Html ? "</em>" : f == Out::Latex ? "}" : f == Out::Markdown ? "*" : "";
            } else if (name == "strong" || name == "b") {
                open = f == Out::Html ? "<strong>" : f == Out::Latex ? "\\textbf{" : f == Out::Markdown ? "**" : "";
                shut = f == Out::Html ? "</strong>" : f == Out::Latex ? "}" : f == Out::Markdown ? "**" : "";
            } else if (name == "span" && tag.find("small-caps") != std::string_view::npos) {
                open = f == Out::Html ? "<span style=\"font-variant:small-caps\">" : f == Out::Latex ? "\\textsc{" : "";
                shut = f == Out::Html ? "</span>" : f == Out::Latex ? "}" : "";
            } else if (name == "sup" || name == "sub") {
                open = f == Out::Html    ? "<" + name + ">"
                       : f == Out::Latex ? "\\text" + std::string(name == "sup" ? "super" : "sub") + "script{"
                                         : "";
                shut = f == Out::Html ? "</" + name + ">" : f == Out::Latex ? "}" : "";
            } else if (name == "a") {
                const std::string href = attribute(tag, "href");
                const bool web = text::starts_with(href, "http://") || text::starts_with(href, "https://");
                if (web && f == Out::Html) {
                    open = "<a href=\"" + escape(href, f) + "\">";
                    shut = "</a>";
                } else if (web && f == Out::Latex) {
                    open = "\\href{" + escape(href, f) + "}{";
                    shut = "}";
                }
            } else if (name == "div" && tag.find("csl-left-margin") != std::string_view::npos) {
                shut = " ";  // "[1] " before the entry
            }
            out += open;
            closing.push_back(shut);
            continue;
        }
        if (c == '&') {
            const size_t semi = html.find(';', i);
            if (semi != std::string_view::npos && semi - i <= 10) {
                const std::string_view entity = html.substr(i + 1, semi - i - 1);
                i = semi + 1;
                if (entity == "amp")
                    plain += '&';
                else if (entity == "lt")
                    plain += '<';
                else if (entity == "gt")
                    plain += '>';
                else if (entity == "quot")
                    plain += '"';
                else if (entity == "apos" || entity == "#39")
                    plain += '\'';
                else if (entity == "nbsp")
                    plain += "\u00a0";
                else if (!entity.empty() && entity[0] == '#') {
                    const bool hex = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
                    const long code =
                        std::strtol(std::string(entity.substr(hex ? 2 : 1)).c_str(), nullptr, hex ? 16 : 10);
                    if (code > 0 && code < 0x110000) text::encode(static_cast<char32_t>(code), plain);
                }
                continue;
            }
        }
        const char next = c == '\n' || c == '\t' ? ' ' : c;
        // Whitespace between the elements of an entry collapses, as a browser does.
        const bool space_before = plain.empty() ? (!out.empty() && out.back() == ' ') : plain.back() == ' ';
        if (!(next == ' ' && space_before)) plain += next;
        ++i;
    }
    flush();
    while (!closing.empty()) {
        out += closing.back();
        closing.pop_back();
    }
    return text::trim(out);
}

// The inner HTML of the element that starts at `open` (a "<div" or "<span"), up to its matching close.
std::string inner(const std::string& html, size_t open, std::string_view name) {
    const size_t start = html.find('>', open);
    if (start == std::string::npos) return {};
    int depth = 1;
    const std::string opening = "<" + std::string(name), closing = "</" + std::string(name) + ">";
    for (size_t i = start + 1; i < html.size();) {
        const size_t next_open = html.find(opening, i), next_close = html.find(closing, i);
        if (next_close == std::string::npos) return {};
        if (next_open != std::string::npos && next_open < next_close) {
            ++depth;
            i = next_open + opening.size();
            continue;
        }
        if (--depth == 0) return html.substr(start + 1, next_close - start - 1);
        i = next_close + closing.size();
    }
    return {};
}

struct Citeproc {
    std::map<std::string, std::string> groups;   // signature -> HTML
    std::map<std::string, std::string> entries;  // key -> HTML
    std::vector<std::string> order;
    bool ok = false;
};

// One run of Pandoc for the whole package: the citations in the order they appear, then the reference list.
// The result is kept while the bibliography, the style and the citations stay the same.
Citeproc citeproc(const std::string& bibliography, const std::string& csl, const std::vector<Keys>& groups,
                  const std::vector<std::string>& listed) {
    const auto key = [](const std::string& k) { return "@{" + k + "}"; };
    std::string input = "---\nlang: pt-BR\n";
    std::set<std::string> cited;
    for (const Keys& g : groups)
        for (const auto& [k, l] : g) cited.insert(k);
    std::string nocite;
    for (const std::string& k : listed)
        if (!cited.count(k)) nocite += (nocite.empty() ? "" : ", ") + key(k);
    if (!nocite.empty()) input += "nocite: |\n  " + nocite + "\n";
    input += "...\n\n";
    for (size_t i = 0; i < groups.size(); ++i) {
        std::string cite;
        for (const auto& [k, locator] : groups[i])
            cite += (cite.empty() ? "" : "; ") + key(k) + (locator.empty() ? "" : ", " + locator);
        input += "::: {#g" + std::to_string(i) + "}\n[" + cite + "]\n:::\n\n";
    }
    input += "::: {#refs}\n:::\n";
    const auto stamp = [](const std::string& path) {
        const auto st = files::stat(path);
        return st ? std::to_string(st->modified) + ":" + std::to_string(st->size) : std::string();
    };
    const std::string id = sha256(input + "\n" + bibliography + stamp(bibliography) + "\n" + csl + stamp(csl));
    static std::mutex lock;
    static std::map<std::string, Citeproc> cache;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (const auto it = cache.find(id); it != cache.end()) return it->second;
    }
    Citeproc out;
    // In its sandbox, where it has one: it reads the bibliography and the style it is given, and nothing else.
    std::vector<std::string> argv = {
        process::which("pandoc"),         "--from=markdown", "--to=html", "--citeproc", "--wrap=none",
        "--bibliography=" + bibliography, "--csl=" + csl};
    if (process::pandoc_sandbox()) argv.insert(argv.begin() + 1, "--sandbox");
    const process::Output run = process::capture(argv, {}, input, size_t(8) << 20);
    if (run.ok()) {
        const std::string& html = run.out;
        for (size_t i = 0; i < groups.size(); ++i) {
            const size_t div = html.find("<div id=\"g" + std::to_string(i) + "\"");
            if (div == std::string::npos) continue;
            const size_t span = html.find("<span class=\"citation\"", div);
            if (span == std::string::npos) continue;
            out.groups[signature(groups[i])] = inner(html, span, "span");
        }
        for (size_t at = html.find("<div id=\"ref-"); at != std::string::npos;
             at = html.find("<div id=\"ref-", at + 1)) {
            const size_t from = at + 13, to = html.find('"', from);
            if (to == std::string::npos) break;
            const std::string k = html.substr(from, to - from);
            out.entries[k] = inner(html, at, "div");
            out.order.push_back(k);
        }
        out.ok = !out.order.empty() || groups.empty();
    }
    std::lock_guard<std::mutex> guard(lock);
    if (cache.size() > 64) cache.clear();
    cache[id] = out;
    return out;
}

class Bibliography {
public:
    Bibliography(const Sources& s, const Compiled& c) : sources_(s), numeric_(s.numeric()) {
        for (size_t i = 0; i < c.references.size(); ++i) number_[c.references[i]] = int(i) + 1;
        order_ = c.references;
        if (s.csl.empty()) return;
        // The style of the project decides citations and list; the internal ABNT and numeric forms stay as
        // the reserve, used when Pandoc is missing or fails.
        const std::set<std::string> known(c.references.begin(), c.references.end());
        std::vector<Keys> groups;
        for (const Node& n : c.nodes) {
            if (n.kind == Node::Code) continue;
            scan_citations(n.text, known, groups);
            for (const std::string& line : n.lines) scan_citations(line, known, groups);
            for (const auto& row : n.rows)
                for (const std::string& cell : row) scan_citations(cell, known, groups);
        }
        Citeproc run = citeproc(files::join(s.root, "Bibliotheca/referencias.bib"), s.csl, groups, c.references);
        if (!run.ok) return;
        csl_ = std::move(run);
        numeric_ = false;  // the style writes its own numbers into each entry
        order_ = csl_->order;
    }

    bool styled() const { return csl_.has_value(); }

    // "(DAVIS; BURNS, 2007, p. 3)" or "[1, 2]"
    std::string cite(const std::vector<std::pair<std::string, std::string>>& keys, Out f) const {
        if (csl_)
            if (const auto it = csl_->groups.find(signature(keys)); it != csl_->groups.end())
                return from_html(it->second, f);
        std::vector<std::string> parts;
        for (const auto& [key, locator] : keys) {
            const auto it = sources_.references.find(key);
            std::string part;
            if (numeric_) {
                part = number_.count(key) ? std::to_string(number_.at(key)) : "?";
            } else if (it == sources_.references.end()) {
                part = "@" + key;
            } else {
                const auto who = people(it->second.get("author"));
                std::string names;
                if (who.empty())
                    names = text::upper(text::clip(it->second.get("title"), 30));
                else if (who.size() > 3)
                    names = text::upper(who[0].last) + " et al.";
                else
                    for (const Person& p : who) names += (names.empty() ? "" : "; ") + text::upper(p.last);
                part = names + ", " + year_of(it->second);
            }
            if (!locator.empty()) part += ", " + locator;
            parts.push_back(f == Out::Html ? "<a href=\"#ref-" + escape(key, f) + "\">" + escape(part, f) + "</a>"
                                           : escape(part, f));
        }
        return numeric_ ? "[" + text::join(parts, ", ") + "]" : "(" + text::join(parts, "; ") + ")";
    }

    // One entry of the list: ABNT for author-date styles, IEEE for numeric ones.
    std::string entry(const std::string& key, Out f) const {
        if (csl_)
            if (const auto it = csl_->entries.find(key); it != csl_->entries.end()) return from_html(it->second, f);
        const auto it = sources_.references.find(key);
        if (it == sources_.references.end()) return escape("@" + key, f);
        const bib::Record& r = it->second;
        const auto strong = [&](const std::string& s) {
            return f == Out::Html    ? "<strong>" + escape(s, f) + "</strong>"
                   : f == Out::Latex ? "\\textbf{" + escape(s, f) + "}"
                   : f == Out::Plain ? s
                                     : "**" + escape(s, f) + "**";
        };
        const auto who = people(r.get("author"));
        std::string out;
        if (numeric_) {
            std::vector<std::string> names;
            for (const Person& p : who)
                names.push_back(p.institution ? p.last : text::trim(initials(p.first) + " " + p.last));
            out = escape(names.size() > 2 ? names[0] + " et al." : text::join(names, " e "), f);
            out += (out.empty() ? "" : ", ") + escape("“" + r.get("title") + "”", f);
            if (!r.get("journal").empty()) out += ", " + strong(r.get("journal"));
            if (!r.get("volume").empty()) out += escape(", v. " + r.get("volume"), f);
            if (!r.get("number").empty()) out += escape(", n. " + r.get("number"), f);
            if (!r.get("pages").empty()) out += escape(", p. " + r.get("pages"), f);
            out += escape(", " + year_of(r) + ".", f);
        } else {
            std::string names;
            if (who.size() > 3) {
                names =
                    text::upper(who[0].last) + (who[0].first.empty() ? "" : ", " + initials(who[0].first)) + " et al.";
            } else {
                for (const Person& p : who)
                    names += (names.empty() ? "" : "; ") + text::upper(p.last) +
                             (p.first.empty() ? "" : ", " + initials(p.first));
            }
            if (!names.empty()) out = escape(names + (names.back() == '.' ? " " : ". "), f);
            const std::string container = !r.get("journal").empty() ? r.get("journal") : r.get("booktitle");
            if (container.empty()) {
                out += strong(r.get("title")) + escape(". ", f);
                if (!r.get("edition").empty()) out += escape(r.get("edition") + ". ed. ", f);
                std::string place = r.get("address");
                if (!r.get("publisher").empty()) place += (place.empty() ? "" : ": ") + r.get("publisher");
                if (!place.empty()) out += escape(place + ", ", f);
            } else {
                out += escape(r.get("title") + ". ", f) + (r.get("journal").empty() ? escape("In: ", f) : "") +
                       strong(container);
                for (const auto& [field, label] : {std::pair{"volume", "v. "}, {"number", "n. "}, {"pages", "p. "}})
                    if (!r.get(field).empty()) out += escape(", " + std::string(label) + r.get(field), f);
                out += escape(", ", f);
            }
            out += escape(year_of(r) + ".", f);
        }
        if (!r.get("doi").empty())
            out += escape(" DOI: " + r.get("doi") + ".", f);
        else if (!r.get("url").empty())
            out += escape(" Disponível em: " + r.get("url") + ".", f);
        return out;
    }

    const std::vector<std::string>& order() const { return order_; }
    bool numeric() const { return numeric_; }

private:
    const Sources& sources_;
    bool numeric_;
    std::map<std::string, int> number_;
    std::vector<std::string> order_;
    std::optional<Citeproc> csl_;
};

// Inline Org markup into the target format: emphasis, links and citations.
std::string inline_text(std::string_view s, Out f, const Bibliography& b) {
    std::string out;
    const auto wrap = [&](char m, const std::string& inner) -> std::string {
        if (f == Out::Plain) return m == '=' || m == '~' ? inner : inline_text(inner, f, b);
        if (m == '=' || m == '~') {
            const std::string code(inner);
            return f == Out::Html    ? "<code>" + escape(code, f) + "</code>"
                   : f == Out::Latex ? "\\texttt{" + escape(code, f) + "}"
                                     : "`" + code + "`";
        }
        const std::string body = inline_text(inner, f, b);
        if (m == '*')
            return f == Out::Html    ? "<strong>" + body + "</strong>"
                   : f == Out::Latex ? "\\textbf{" + body + "}"
                                     : "**" + body + "**";
        if (m == '+') return f == Out::Html ? "<del>" + body + "</del>" : f == Out::Latex ? body : "~~" + body + "~~";
        return f == Out::Html ? "<em>" + body + "</em>" : f == Out::Latex ? "\\emph{" + body + "}" : "*" + body + "*";
    };
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (s.compare(i, 2, "[[") == 0) {
            const size_t close = s.find("]]", i);
            if (close != std::string_view::npos) {
                const std::string_view inside = s.substr(i + 2, close - i - 2);
                const size_t mid = inside.find("][");
                const std::string target(inside.substr(0, mid));
                const std::string desc(mid == std::string_view::npos ? inside : inside.substr(mid + 2));
                const bool web = text::starts_with(target, "http://") || text::starts_with(target, "https://") ||
                                 text::starts_with(target, "mailto:");
                if (web && f == Out::Plain) {
                    out += mid == std::string_view::npos ? target : inline_text(desc, f, b) + " (" + target + ")";
                } else if (web) {
                    const std::string shown = mid == std::string_view::npos ? target : desc;
                    out += f == Out::Html ? "<a href=\"" + escape(target, f) + "\">" + inline_text(shown, f, b) + "</a>"
                           : f == Out::Latex ? "\\href{" + escape(target, f) + "}{" + inline_text(shown, f, b) + "}"
                                             : "[" + inline_text(shown, f, b) + "](" + target + ")";
                } else {  // a file of the project: its description only
                    out += inline_text(
                        mid == std::string_view::npos ? files::name(target.substr(target.find(':') + 1)) : desc, f, b);
                }
                i = close + 1;
                continue;
            }
        }
        if (s.compare(i, 5, "[cite") == 0) {
            const size_t colon = s.find(':', i), close = s.find(']', i);
            if (colon != std::string_view::npos && close != std::string_view::npos && colon < close) {
                const Keys keys = cite_keys(s.substr(colon + 1, close - colon - 1));
                if (!keys.empty()) {
                    out += b.cite(keys, f);
                    i = close;
                    continue;
                }
            }
        }
        if (c == '@' && (i == 0 || !markup::is_word(s[i - 1])) && i + 1 < s.size() && markup::is_word(s[i + 1])) {
            size_t end = i + 1;
            while (end < s.size() &&
                   (markup::is_word(s[end]) || std::string_view(".:-/").find(s[end]) != std::string_view::npos))
                ++end;
            while (end > i + 1 && (s[end - 1] == '.' || s[end - 1] == ':')) --end;
            const std::string key(s.substr(i + 1, end - i - 1));
            if (std::find(b.order().begin(), b.order().end(), key) != b.order().end()) {
                out += b.cite({{key, ""}}, f);
                i = end - 1;
                continue;
            }
        }
        if (std::string_view("*/=~+_").find(c) != std::string_view::npos &&
            (i == 0 || std::string_view(" \t({'\"-").find(s[i - 1]) != std::string_view::npos) && i + 1 < s.size() &&
            !markup::is_space(s[i + 1])) {
            size_t j = s.find(c, i + 2);
            while (j != std::string_view::npos &&
                   (markup::is_space(s[j - 1]) ||
                    (j + 1 < s.size() && std::string_view(" \t.,;:!?)}'\"-").find(s[j + 1]) == std::string_view::npos)))
                j = s.find(c, j + 1);
            if (j != std::string_view::npos) {
                out += wrap(c == '_' ? '/' : c, std::string(s.substr(i + 1, j - i - 1)));
                i = j;
                continue;
            }
        }
        out += escape(std::string_view(&s[i], 1), f);
    }
    return out;
}

std::string latex_figure(const std::string& asset) {
    return files::extension(asset) == ".svg" ? asset.substr(0, asset.size() - 4) + ".pdf" : asset;
}

struct Writer {
    const Compiled& c;
    const Bibliography& b;
    Out f;
    bool beamer = false;
    int figures = 0, tables = 0;

    std::string inl(std::string_view s) { return inline_text(s, f, b); }

    std::string references() {
        std::string out;
        for (size_t i = 0; i < b.order().size(); ++i) {
            const std::string& key = b.order()[i];
            const std::string number = b.numeric() ? "[" + std::to_string(i + 1) + "] " : "";
            if (f == Out::Html)
                out += "<p id=\"ref-" + escape(key, f) + "\">" + escape(number, f) + b.entry(key, f) + "</p>\n";
            else if (f == Out::Latex)
                out += (beamer ? "\\item " : "\\noindent\\hangindent=2em ") + escape(number, f) + b.entry(key, f) +
                       (beamer ? "\n" : "\\par\\medskip\n");
            else
                out += number + b.entry(key, f) + "\n\n";
        }
        if (f == Out::Html) return "<div class=\"refs\">\n" + out + "</div>\n";
        if (f == Out::Latex && beamer) return "\\begin{itemize}\\small\n" + out + "\\end{itemize}\n";
        return out;
    }

    std::string table(const Node& n) {
        ++tables;
        const std::string caption = "Tabela " + std::to_string(tables) + " — " + n.text;
        size_t columns = 0;
        for (const auto& r : n.rows) columns = std::max(columns, r.size());
        const auto cell = [&](const std::vector<std::string>& r, size_t i) {
            return i < r.size() ? r[i] : std::string();
        };
        std::string out;
        if (f == Out::Markdown) {
            out += "*" + escape(caption, f) + "*\n\n";
            for (size_t k = 0; k < n.rows.size(); ++k) {
                out += "|";
                for (size_t i = 0; i < columns; ++i) {
                    std::string v = inl(cell(n.rows[k], i));
                    for (size_t at = v.find('|'); at != std::string::npos; at = v.find('|', at + 2))
                        v.replace(at, 1, "\\|");
                    out += " " + v + " |";
                }
                out += "\n";
                if (k == 0) out += "|" + text::repeat(" --- |", int(columns)) + "\n";
            }
            return out + "\n";
        }
        if (f == Out::Html) {
            out += "<table>\n<caption>" + escape(caption, f) + "</caption>\n";
            for (size_t k = 0; k < n.rows.size(); ++k) {
                out += k == 0 ? "<thead><tr>" : "<tr>";
                for (size_t i = 0; i < columns; ++i)
                    out += (k == 0 ? "<th>" : "<td>") + inl(cell(n.rows[k], i)) + (k == 0 ? "</th>" : "</td>");
                out += k == 0 ? "</tr></thead>\n<tbody>\n" : "</tr>\n";
            }
            return out + "</tbody>\n</table>\n";
        }
        out += "\\begin{table}[htbp]\n\\centering\\small\n\\caption{" + escape(n.text, f) + "}\n\\begin{tabular}{" +
               text::repeat("l", int(columns)) + "}\n\\hline\n";
        for (size_t k = 0; k < n.rows.size(); ++k) {
            for (size_t i = 0; i < columns; ++i) out += (i ? " & " : "") + inl(cell(n.rows[k], i));
            out += " \\\\\n";
            if (k == 0) out += "\\hline\n";
        }
        return out + "\\hline\n\\end{tabular}\n\\end{table}\n";
    }

    std::string figure(const Node& n) {
        ++figures;
        const std::string caption = "Figura " + std::to_string(figures) + " — " + n.text;
        if (f == Out::Markdown)
            return "![" + escape(n.text, f) + "](" + n.asset + ")\n\n*" + escape(caption, f) + "*\n";
        if (f == Out::Html)
            return "<figure>\n<img src=\"" + escape(n.asset, f) + "\" alt=\"" + escape(n.text, f) +
                   "\">\n<figcaption>" + escape(caption, f) + "</figcaption>\n</figure>\n";
        const std::string size =
            beamer ? "height=0.7\\textheight,width=0.9\\linewidth,keepaspectratio" : "width=0.9\\linewidth";
        return "\\begin{figure}[htbp]\n\\centering\n\\includegraphics[" + size + "]{" + latex_figure(n.asset) +
               "}\n\\caption{" + escape(n.text, f) + "}\n\\end{figure}\n";
    }

    std::string code(const Node& n) {
        if (f == Out::Markdown) return "```\n" + text::join(n.lines, "\n") + "\n```\n";
        if (f == Out::Html) return "<pre><code>" + escape(text::join(n.lines, "\n"), f) + "</code></pre>\n";
        return "\\begin{verbatim}\n" + text::join(n.lines, "\n") + "\n\\end{verbatim}\n";
    }

    std::string quote(const Node& n) {
        std::string body;
        for (const std::string& l : n.lines) body += (body.empty() ? "" : " ") + text::trim(l);
        if (f == Out::Markdown) return "> " + inl(body) + "\n";
        if (f == Out::Html) return "<blockquote><p>" + inl(body) + "</p></blockquote>\n";
        return "\\begin{quote}\n" + inl(body) + "\n\\end{quote}\n";
    }

    // Body of the document, between the title and the end. Lists open and close by depth.
    std::string body(size_t from, size_t to) {
        std::string out;
        std::vector<bool> lists;    // ordered, by depth
        std::vector<int> counters;  // numbers of the ordered items, by depth
        const auto close_lists = [&](int depth) {
            while (int(lists.size()) > depth) {
                const bool ordered = lists.back();
                lists.pop_back();
                if (f == Out::Html) out += ordered ? "</ol>\n" : "</ul>\n";
                if (f == Out::Latex) out += ordered ? "\\end{enumerate}\n" : "\\end{itemize}\n";
            }
        };
        for (size_t i = from; i < to; ++i) {
            const Node& n = c.nodes[i];
            if (n.kind != Node::Item) {
                const bool had = !lists.empty();
                close_lists(0);
                counters.clear();
                if (had && f == Out::Markdown) out += "\n";
            }
            switch (n.kind) {
                case Node::Heading: {
                    const int level = std::min(n.level, 4);
                    if (f == Out::Markdown)
                        out += std::string(size_t(level + 1), '#') + " " + inl(n.text) + "\n\n";
                    else if (f == Out::Html)
                        out += "<h" + std::to_string(level + 1) + ">" + inl(n.text) + "</h" +
                               std::to_string(level + 1) + ">\n";
                    else
                        out += std::string(level == 1   ? "\\section{"
                                           : level == 2 ? "\\subsection{"
                                           : level == 3 ? "\\subsubsection{"
                                                        : "\\paragraph{") +
                               inl(n.text) + "}\n";
                    break;
                }
                case Node::Paragraph:
                    out += f == Out::Html ? "<p>" + inl(n.text) + "</p>\n" : inl(n.text) + "\n\n";
                    break;
                case Node::Item: {
                    const int depth = n.level + 1;
                    close_lists(depth);
                    if (int(lists.size()) == depth && lists.back() != n.ordered) {  // another kind of list, same depth
                        close_lists(depth - 1);
                        counters.resize(size_t(depth - 1));
                    }
                    while (int(lists.size()) < depth) {
                        lists.push_back(n.ordered);
                        if (f == Out::Html) out += n.ordered ? "<ol>\n" : "<ul>\n";
                        if (f == Out::Latex) out += n.ordered ? "\\begin{enumerate}\n" : "\\begin{itemize}\n";
                    }
                    if (int(counters.size()) < depth) counters.resize(size_t(depth), 0);
                    counters.resize(size_t(depth));
                    const int number = ++counters.back();
                    if (f == Out::Markdown)
                        out += std::string(size_t(n.level) * 2, ' ') +
                               (n.ordered ? std::to_string(number) + ". " : "- ") + inl(n.text) + "\n";
                    else if (f == Out::Html)
                        out += "<li>" + inl(n.text) + "</li>\n";
                    else
                        out += "\\item " + inl(n.text) + "\n";
                    break;
                }
                case Node::Code: out += code(n) + (f == Out::Markdown ? "\n" : ""); break;
                case Node::Quote: out += quote(n) + (f == Out::Markdown ? "\n" : ""); break;
                case Node::Table: out += table(n); break;
                case Node::Figure: out += figure(n) + (f == Out::Markdown ? "\n" : ""); break;
                case Node::References: out += references(); break;
            }
        }
        close_lists(0);
        return out;
    }
};

std::string latex_preamble(bool beamer) {
    std::string out = beamer
                          ? "\\documentclass[aspectratio=169,11pt]{beamer}\n\\setbeamertemplate{navigation symbols}{}\n"
                          : "\\documentclass[11pt,a4paper]{article}\n\\usepackage[margin=2.5cm]{geometry}\n";
    // Without babel-portuges (texlive-lang-portuguese), the names LaTeX writes by itself are set by hand.
    out += "\\usepackage[T1]{fontenc}\n\\usepackage[utf8]{inputenc}\n\\usepackage{lmodern}\n"
           "\\IfFileExists{brazil.ldf}{\\usepackage[brazil]{babel}}{\\AtBeginDocument{"
           "\\renewcommand{\\figurename}{Figura}\\renewcommand{\\tablename}{Tabela}}}\n\\usepackage{graphicx}\n";
    if (!beamer) out += "\\usepackage[hidelinks]{hyperref}\n";
    return out;
}

const char* kStyle =
    "body{max-width:46rem;margin:3rem auto;padding:0 1.25rem;font:1.05rem/1.6 Georgia,'Times New Roman',serif;"
    "color:#282828;background:#fbf8f0}\n"
    "h1{font-size:1.7rem;line-height:1.25;margin:0 0 .3rem}\n"
    "h2{font-size:1.25rem;margin:2.2rem 0 .6rem;padding-bottom:.2rem;border-bottom:1px solid #d5c4a1}\n"
    "h3{font-size:1.08rem;margin:1.6rem 0 .4rem}h4,h5{font-size:1rem;margin:1.2rem 0 .3rem}\n"
    ".sub{color:#665c54;margin:0 0 2.2rem;font-size:.95rem}\n"
    "figure{margin:1.8rem 0;text-align:center}figure img{max-width:100%}"
    "figcaption{font-size:.9rem;color:#504945;margin-top:.5rem}\n"
    "table{border-collapse:collapse;margin:1.4rem auto;font-size:.92rem}caption{font-size:.9rem;color:#504945;"
    "margin-bottom:.4rem}th,td{padding:.3rem .7rem;border-bottom:1px solid #d5c4a1;text-align:left}"
    "th{border-bottom:2px solid #7c6f64}\n"
    "pre{background:#f2e5bc;padding:.8rem 1rem;overflow:auto;font-size:.88rem}"
    "code{font-family:'DejaVu Sans Mono',Menlo,monospace;font-size:.9em}\n"
    "blockquote{margin:1rem 0;padding-left:1rem;border-left:3px solid #d5c4a1;color:#504945}\n"
    ".refs p{padding-left:2rem;text-indent:-2rem;margin:.45rem 0}a{color:#076678}\n";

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
int Compiled::warnings() const { return static_cast<int>(findings.size()) - critical(); }

std::string findings_count(const Compiled& c) {
    return text::tally({{c.critical(), "crítico", "críticos"}, {c.warnings(), "aviso", "avisos"}});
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

// ================================================================== public: compilation

Compiled compile(const Workspace& w, const std::string& project, const Package& package) {
    const Sources s(w, project);
    return Composer(w, project, package, s).run();
}

std::vector<Compiled> compile(const Workspace& w, const std::string& project, const std::vector<Package>& packages) {
    std::vector<Compiled> out;
    if (packages.empty()) return out;
    const Sources s(w, project);
    for (const Package& p : packages) out.push_back(Composer(w, project, p, s).run());
    return out;
}

std::string render(const Workspace& w, const std::string& project, const Package& package, const Compiled& c,
                   std::string_view format) {
    const Sources s(w, project);
    const Bibliography b(s, c);
    const std::string date = Moment::now().date.br();
    const std::string subtitle = std::string(purpose(package.destination)) +
                                 (s.project_title.empty() ? "" : " · " + s.project_title) + " · " + date;
    if (format == "md") {
        Writer writer{c, b, Out::Markdown};
        std::string out = "# " + inline_text(c.title, Out::Markdown, b) + "\n\n";
        if (!s.author.empty()) out += escape(s.author, Out::Markdown) + "  \n";
        out += "*" + escape(subtitle, Out::Markdown) + "*\n\n";
        std::string body = writer.body(0, c.nodes.size());
        while (body.size() > 1 && body.back() == '\n' && body[body.size() - 2] == '\n') body.pop_back();
        return out + body;
    }
    if (format == "html") {
        Writer writer{c, b, Out::Html};
        return "<!DOCTYPE html>\n<html lang=\"pt-BR\">\n<head>\n<meta charset=\"utf-8\">\n"
               "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
               "<meta name=\"generator\" content=\"Studium " +
               std::string(kVersion) + "\">\n<title>" + escape(c.title, Out::Html) + "</title>\n<style>\n" + kStyle +
               "</style>\n</head>\n<body>\n<header>\n<h1>" + inline_text(c.title, Out::Html, b) +
               "</h1>\n<p class=\"sub\">" + (s.author.empty() ? "" : escape(s.author, Out::Html) + "<br>") +
               escape(subtitle, Out::Html) + "</p>\n</header>\n<main>\n" + writer.body(0, c.nodes.size()) +
               "</main>\n</body>\n</html>\n";
    }
    if (format != "tex") throw Error("Formato de publicação: md, tex, pdf ou html.");
    const bool beamer = package.layout == "slides-beamer";
    Writer writer{c, b, Out::Latex, beamer};
    std::string out = latex_preamble(beamer);
    out += "\\title{" + inline_text(c.title, Out::Latex, b) + "}\n";
    if (beamer) out += "\\subtitle{" + escape(purpose(package.destination), Out::Latex) + "}\n";
    out += "\\author{" + escape(s.author, Out::Latex) + "}\n\\date{" + escape(beamer ? date : subtitle, Out::Latex) +
           "}\n";
    out += "\\begin{document}\n";
    if (!beamer) {
        out += "\\maketitle\n\n" + writer.body(0, c.nodes.size()) + "\\end{document}\n";
        return out;
    }
    out += "\\begin{frame}\n\\titlepage\n\\end{frame}\n\n";
    // Slides: a level-one heading opens a section, and each heading starts a frame with what is below it.
    for (size_t i = 0; i < c.nodes.size();) {
        const Node& n = c.nodes[i];
        std::string title;
        if (n.kind == Node::Heading) {
            if (n.level == 1) out += "\\section{" + inline_text(n.text, Out::Latex, b) + "}\n";
            title = n.text;
            ++i;
        }
        size_t end = i;
        while (end < c.nodes.size() && !(c.nodes[end].kind == Node::Heading && c.nodes[end].level <= 2)) ++end;
        if (end > i) {
            bool fragile = false, references = false;
            for (size_t k = i; k < end; ++k) {
                fragile = fragile || c.nodes[k].kind == Node::Code;
                references = references || c.nodes[k].kind == Node::References;
            }
            std::string options = fragile ? "fragile" : "";
            if (references) options += std::string(options.empty() ? "" : ",") + "allowframebreaks";
            out += "\\begin{frame}" + (options.empty() ? "" : "[" + options + "]") + "{" +
                   inline_text(title, Out::Latex, b) + "}\n" + writer.body(i, end) + "\\end{frame}\n\n";
        }
        i = std::max(end, i + (n.kind == Node::Heading ? 0 : 1));
    }
    return out + "\\end{document}\n";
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

}  // namespace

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

std::vector<Node> readable(const Workspace& w, const std::string& project, const Compiled& c) {
    const Sources s(w, project);
    const Bibliography b(s, c);
    std::vector<Node> out;
    for (const Node& n : c.nodes) {
        if (n.kind == Node::References) {
            for (size_t i = 0; i < b.order().size(); ++i) {
                Node entry;
                entry.kind = Node::References;
                entry.text =
                    (b.numeric() ? "[" + std::to_string(i + 1) + "] " : "") + b.entry(b.order()[i], Out::Plain);
                entry.origin = n.origin;
                out.push_back(std::move(entry));
            }
            continue;
        }
        Node r = n;
        if (n.kind != Node::Code) {
            r.text = inline_text(n.text, Out::Plain, b);
            for (std::string& l : r.lines) l = inline_text(l, Out::Plain, b);
            for (auto& row : r.rows)
                for (std::string& cell : row) cell = inline_text(cell, Out::Plain, b);
        }
        out.push_back(std::move(r));
    }
    return out;
}

// ================================================================== commands

namespace {

Result changed(std::string message, std::string open = {}) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    r.open = std::move(open);
    return r;
}

Result said(std::string message) {
    Result r;
    r.message = std::move(message);
    return r;
}

std::string root_of(Context& c) { return c.workspace.project_path(c.need_project()); }

std::string check_destination(const std::string& typed) {
    const std::string key = text::plain(typed);
    for (const Choice& d : kDestinations)
        if (d.key == key || text::plain(d.label) == key) return std::string(d.key);
    throw Error("Destino: orientador, reuniao, relatorio ou portfolio.");
}

std::string check_layout(const std::string& typed) {
    const std::string key = text::plain(typed);
    if (key == "md") return "markdown";
    if (key == "latex" || key == "tex" || key == "relatorio") return "latex-relatorio";
    if (key == "beamer" || key == "slides") return "slides-beamer";
    if (key == "html") return "html-estatico";
    for (const Choice& l : kLayouts)
        if (l.key == key) return std::string(l.key);
    throw Error("Formato: markdown, latex-relatorio, slides-beamer ou html-estatico.");
}

std::optional<Date> parse_due(const std::string& typed) {
    if (text::trim(typed).empty()) return std::nullopt;
    const auto d = Date::parse(typed, Moment::now().date);
    if (!d) throw Error("Data não reconhecida: " + typed + ". Exemplos: 05/04/2027, 5 abr, sexta, +10d.");
    return d;
}

bool has_tex() { return !process::which("latexmk").empty() || !process::which("pdflatex").empty(); }

std::string default_format(const Package& p) {
    if (p.layout == "html-estatico") return "html";
    if (p.layout == "markdown") return "md";
    return has_tex() ? "pdf" : "tex";
}

// The outline of a new package from a model: the header Studium writes, then the body of the model with its
// fields filled; the checklist of disclosure when the model has none.
std::string model_outline(const Model& m, const std::string& title, std::optional<Date> due, const Workspace& w,
                          const std::string& project) {
    const Project p = w.project(project);
    const std::string author = origem::authorship_of(w, project);
    const std::vector<std::pair<std::string_view, std::string>> values = {
        {"titulo", title},
        {"title", title},
        {"autor", author},
        {"author", author},
        {"data", Moment::now().date.br()},
        {"date", Moment::now().date.iso()},
        {"projeto", p.title},
        {"project_id", project},
        {"instituicao", p.institution.empty() ? w.setting("institution") : p.institution},
        {"programa", p.programme.empty() ? w.setting("programme") : p.programme},
        {"orientacao", p.advisor},
        {"coorientacao", p.co_advisor}};
    const auto fill = [&](std::string_view source) {
        std::string out;
        for (size_t i = 0; i < source.size();) {
            if (source.compare(i, 2, "{{") == 0) {
                const size_t end = source.find("}}", i);
                if (end != std::string_view::npos) {
                    const std::string key(source.substr(i + 2, end - i - 2));
                    const auto it = std::find_if(values.begin(), values.end(), [&](auto& v) { return v.first == key; });
                    if (it != values.end()) {
                        out += it->second;
                        i = end + 2;
                        continue;
                    }
                }
            }
            out += source[i++];
        }
        return out;
    };
    std::string out = "#+TITLE: " + title + "\n";
    if (!author.empty()) out += "#+AUTHOR: " + author + "\n";
    out += "#+DATE: " + Moment::now().date.iso() + "\n#+STUDIUM_PROJECT: " + project +
           "\n#+STUDIUM_VISIBILITY: private\n#+STUDIUM_MODELO: " + m.slug + "\n\n";
    out += "# Pauta de comunicação científica, do modelo \"" + m.name +
           "\". Publica-se só o que esta pauta escreve\n"
           "# e o que ela inclui com #+INCLUIR:, depois da auditoria. Comentários como este nunca são publicados.\n\n";
    if (due) out += "* TODO Entregar: " + title + " :praesentatio:\nDEADLINE: " + stamp(*due) + "\n\n";
    const genres::Header h = genres::read_header(m.text);
    size_t at = 0;
    for (int n = 1; n < h.body_line && at < m.text.size(); ++n) {
        const size_t next = m.text.find('\n', at);
        at = next == std::string::npos ? m.text.size() : next + 1;
    }
    std::string body = text::trim(fill(std::string_view(m.text).substr(at)));
    out += body + "\n";
    if (body.find(":noexport:") == std::string::npos)
        out += "\n* Revisão de divulgação :noexport:\n"
               "- [ ] Conteúdo selecionado e conferido.\n"
               "- [ ] Dados pessoais, caminhos e metadados revisados.\n"
               "- [ ] Fontes e atribuições conferidas.\n";
    return out;
}

Result models_command(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Modelo", "Nome", "Instituição", "Destino", "Formato", "Arquivo"};
    r.json = Json::array();
    for (const Model& m : models(c.workspace)) {
        r.rows.push_back(
            {m.slug, m.name, m.institution, m.destination, m.layout, m.file.empty() ? "embutido" : m.file});
        r.json.push(Json::object()
                        .set("modelo", m.slug)
                        .set("nome", m.name)
                        .set("instituicao", m.institution)
                        .set("destino", m.destination)
                        .set("formato", m.layout)
                        .set("arquivo", m.file));
    }
    return r;
}

Result model_new_command(Context& c, const Arguments& a) {
    const std::string name = single_line(a.rest(), "Nome do modelo", 120);
    std::string slug = text::slug(name);
    if (slug.empty()) throw Error("Nome do modelo: use ao menos uma letra ou número.");
    if (slug.size() > 60) slug.resize(60);
    const std::string relative = "Templates/Praesentatio/" + slug + ".org";
    const std::string path = files::safe(c.workspace.root(), relative);
    if (files::exists(path)) throw Error("Já existe o modelo " + relative + ". Edite-o no editor.");
    const std::string destination = check_destination(a.get("destino", "relatorio"));
    const std::string layout = a.has("formato") ? check_layout(a.get("formato")) : "";
    std::string body;
    if (a.has("de")) {  // the sections of a package that worked
        const std::string project = c.need_project(), root = c.workspace.project_path(project);
        const Package from = get(root, a.get("de"));
        for (const std::string& line : text::lines(files::read(files::safe(root, from.path))))
            if (level_of(line) == 1 && !has_tag(line, "praesentatio") && !has_tag(line, "noexport"))
                body += "* " + markup::strip_tags(text::trim(std::string_view(line).substr(2))) + "\n\n";
    } else {
        for (std::string_view section : outline_sections(destination)) body += "* " + std::string(section) + "\n\n";
    }
    std::string text = "#+TITLE: {{titulo}}\n#+STUDIUM_MODELO: " + name +
                       "\n#+STUDIUM_INSTITUICAO: " + single_line(a.get("instituicao"), "Instituição", 160, true) +
                       "\n#+STUDIUM_DESTINO: " + destination + "\n#+STUDIUM_SAIDA: " + layout +
                       "\n# Modelo de pauta: as seções seguem as normas da instituição. {{titulo}}, {{autor}},\n"
                       "# {{instituicao}}, {{programa}}, {{orientacao}} e {{projeto}} são preenchidos na criação.\n\n" +
                       body;
    files::make_directories(files::parent(path));
    files::write_new(path, text);
    Result r = changed("Modelo criado: " + relative + ". Ajuste as seções no editor; STU171 já o oferece.");
    return r;
}

Result new_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const std::string title = text::trim(a.rest());
    if (title.empty())
        throw Error("Informe o título do pacote: praesentatio novo \"Relatório parcial\" --destino orientador.");
    if (title.size() > 160 || text::has_control(title)) throw Error("Título: uma linha de até 160 caracteres.");
    std::optional<Model> model;
    if (const std::string wanted = text::slug(a.get("modelo")); !wanted.empty()) {
        for (Model& m : models(c.workspace))
            if (m.slug == wanted || text::slug(m.name) == wanted) model = std::move(m);
        if (!model) throw Error("Modelo desconhecido: " + a.get("modelo") + ". Consulte: praesentatio modelos");
    }
    Package p;
    p.title = title;
    p.destination =
        check_destination(a.get("destino", model && !model->destination.empty() ? model->destination : "orientador"));
    p.layout = check_layout(a.get("formato", model && !model->layout.empty() ? model->layout : "markdown"));
    p.due = parse_due(a.get("data"));
    std::string slug = text::slug(title);
    if (slug.empty()) slug = "pacote";
    if (slug.size() > 60) slug.resize(60);
    while (!slug.empty() && slug.back() == '-') slug.pop_back();
    const std::string base = slug;
    for (int n = 2;
         slug == "publicados" || slug == "rascunhos" || files::exists(files::join(root, outline_path(slug))) ||
         files::exists(files::join(root, manifest_path(slug)));
         ++n)
        slug = base + "-" + std::to_string(n);
    p.slug = slug;
    p.path = outline_path(slug);
    files::make_directories(files::join(root, std::string(kFolder)));
    files::write_new(
        files::safe(root, p.path),
        model ? model_outline(*model, title, p.due, c.workspace, project)
              : new_outline(title, p.destination, p.due, origem::authorship_of(c.workspace, project), project));
    write_manifest(root, p, Json::object(), "criado");
    record_change(c, "Praesentatio: novo pacote " + slug, {p.path, manifest_path(slug)});
    return changed("Pacote criado: " + slug + ", " + choice_label(kDestinations, p.destination) +
                       ". Inclua os itens com i.",
                   c.interactive ? project + "/pacote/" + slug : "");
}

Result list_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const std::vector<Package> all = list(root);
    const std::vector<Compiled> audits =
        a.has("auditoria") ? compile(c.workspace, project, all) : std::vector<Compiled>{};
    Result r;
    r.heads = {"pacote", "título", "destino", "formato", "estado", "prazo", "itens", "publicações"};
    if (!audits.empty()) r.heads.push_back("auditoria");
    r.json = Json::array();
    for (size_t i = 0; i < all.size(); ++i) {
        const Package& p = all[i];
        std::vector<std::string> row = {p.slug,
                                        p.title,
                                        p.destination,
                                        p.layout,
                                        std::string(stage_key(p.stage)),
                                        p.due ? p.due->iso() : "",
                                        std::to_string(p.items.size()),
                                        std::to_string(p.publications.size())};
        if (!audits.empty()) row.push_back(findings_count(audits[i]).empty() ? "limpa" : findings_count(audits[i]));
        r.rows.push_back(std::move(row));
        Json j = Json::object();
        j.set("pacote", p.slug).set("titulo", p.title).set("destino", p.destination).set("formato", p.layout);
        j.set("estado", stage_key(p.stage)).set("prazo", p.due ? p.due->iso() : "").set("itens", items_json(p.items));
        Json pubs = Json::array();
        for (const Publication& pub : p.publications) pubs.push(Json(pub.folder));
        j.set("publicacoes", std::move(pubs));
        r.json.push(std::move(j));
    }
    if (all.empty()) r.message = "Nenhum pacote. Use praesentatio novo <título> --destino orientador.";
    return r;
}

Result available(Context& c, const Package& p, const std::string& kind) {
    Result r;
    r.heads = {"tipo", "item", "descrição"};
    r.json = Json::array();
    for (const Candidate& x : candidates(c.workspace, c.need_project())) {
        if (!kind.empty() && item_key(x.kind) != kind) continue;
        if (std::any_of(p.items.begin(), p.items.end(), [&](const Item& i) { return i.target == x.target; })) continue;
        r.rows.push_back({std::string(item_label(x.kind)), x.target, text::trim(x.title)});
        Json j = Json::object();
        j.set("tipo", item_key(x.kind)).set("alvo", x.target).set("descricao", text::trim(x.title));
        r.json.push(std::move(j));
    }
    if (r.rows.empty())
        r.message =
            "Nada para incluir. Hipóteses, resultados de experimentos executados, textos e referências aparecem aqui.";
    return r;
}

Result include_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    Package p = get(root, a.word(0));
    if (text::trim(a.rest(1)).empty()) return available(c, p, text::plain(a.get("tipo")));
    if (p.stage == Stage::Published)
        throw Error(p.slug + " está publicado. Reabra-o para uma nova edição: praesentatio reabre " + p.slug + ".");
    Item item = resolve(root, a.rest(1));
    if (item.kind == ItemKind::Figure || item.kind == ItemKind::Table) item.caption = text::trim(a.get("legenda"));
    if (std::any_of(p.items.begin(), p.items.end(), [&](const Item& i) { return i.target == item.target; }))
        return said("Já está no pacote: " + item.target + ".");
    const Json manifest = read_manifest(root, p.slug);
    p.items.push_back(item);
    place(root, p, item);
    write_manifest(root, p, manifest);
    record_change(c, "Praesentatio: " + p.slug + " inclui " + item.target, {p.path, manifest_path(p.slug)});
    return changed("Incluído em " + p.slug + ": " + std::string(item_label(item.kind)) + ", " + item.target + ".");
}

Result retire_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    Package p = get(root, a.word(0));
    if (p.stage == Stage::Published) throw Error(p.slug + " está publicado. Reabra-o antes de mudar os itens.");
    std::string target = text::trim(a.rest(1));
    auto it = std::find_if(p.items.begin(), p.items.end(), [&](const Item& i) { return i.target == target; });
    if (it == p.items.end()) {
        try {
            target = resolve(root, target).target;
        } catch (const std::exception&) {}
        it = std::find_if(p.items.begin(), p.items.end(), [&](const Item& i) { return i.target == target; });
    }
    if (it == p.items.end()) throw Error("Não é um item de " + p.slug + ": " + a.rest(1) + ".");
    const Json manifest = read_manifest(root, p.slug);
    p.items.erase(it);
    unplace(root, p, target);
    write_manifest(root, p, manifest);
    record_change(c, "Praesentatio: " + p.slug + " retira " + target, {p.path, manifest_path(p.slug)});
    return changed("Retirado de " + p.slug + ": " + target + ".");
}

Result audit_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Package p = get(root, a.word(0));
    const Compiled compiled = compile(c.workspace, project, p);
    Result r;
    r.heads = {"nível", "categoria", "detalhe", "local"};
    r.json = Json::object();
    Json findings = Json::array();
    for (const Finding& f : compiled.findings) {
        const std::string where = f.path.empty() ? "" : f.path + (f.line ? ":" + std::to_string(f.line) : "");
        r.rows.push_back({f.critical ? "crítico" : "aviso", f.category, f.detail, where});
        Json j = Json::object();
        j.set("nivel", f.critical ? "critico" : "aviso").set("categoria", f.category).set("detalhe", f.detail);
        j.set("arquivo", f.path).set("linha", f.line);
        findings.push(std::move(j));
    }
    r.json.set("pacote", p.slug).set("criticos", compiled.critical()).set("avisos", compiled.warnings());
    r.json.set("achados", std::move(findings));
    if (compiled.critical()) {
        r.status = 1;
        r.message =
            p.slug + ": " + findings_count(compiled) + ". A publicação fica bloqueada até resolver os críticos.";
    } else {
        r.message =
            p.slug + ": " +
            (compiled.warnings() ? findings_count(compiled) + "; nada bloqueia a publicação." : "auditoria limpa.");
    }
    if (c.interactive) {
        Result open;
        open.open = project + "/pacote/" + p.slug;
        open.message = r.message;
        return open;
    }
    return r;
}

Result show_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Package p = get(root, a.word(0));
    Result r;
    if (c.interactive) {
        r.open = project + "/previa/" + p.slug;
        return r;
    }
    const Compiled compiled = compile(c.workspace, project, p);
    r.text = render(c.workspace, project, p, compiled, a.get("formato", "md") == "md" ? "md" : a.get("formato"));
    return r;
}

Result change_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    Package p = get(root, a.word(0));
    const Json manifest = read_manifest(root, p.slug);
    std::vector<std::string> said;
    if (a.has("destino")) {
        p.destination = check_destination(a.get("destino"));
        said.push_back("destino " + choice_label(kDestinations, p.destination));
    }
    if (a.has("formato")) {
        p.layout = check_layout(a.get("formato"));
        said.push_back("formato " + choice_label(kLayouts, p.layout));
    }
    const std::string path = files::safe(root, p.path);
    if (a.has("titulo")) {
        const std::string title = text::trim(a.get("titulo"));
        if (title.empty() || title.size() > 160 || text::has_control(title))
            throw Error("Título: uma linha de até 160 caracteres.");
        const files::Loaded loaded = files::load_for_change(path);
        std::vector<std::string> lines = text::lines(loaded.bytes);
        bool done = false;
        for (std::string& l : lines)
            if (!done && text::starts_with(text::fold(text::trim(l)), "#+title:")) {
                l = "#+TITLE: " + title;
                done = true;
            }
        if (!done) lines.insert(lines.begin(), "#+TITLE: " + title);
        files::replace(path, text::join(lines, "\n") + "\n", loaded);
        said.push_back("título");
    }
    if (a.has("data")) {
        const auto due = parse_due(a.get("data"));
        if (!due) throw Error("Data: informe a nova data prevista, como 05/04/2027.");
        Agenda agenda(root);
        agenda.load();
        const Entry* found = nullptr;
        for (const Entry& e : agenda.entries())
            if (e.path == p.path && std::find(e.tags.begin(), e.tags.end(), "praesentatio") != e.tags.end()) found = &e;
        if (found) {
            agenda.move(*found, *due);
        } else {
            const files::Loaded loaded = files::load_for_change(path);
            std::vector<std::string> lines = text::lines(loaded.bytes);
            size_t at = 0;
            while (at < lines.size() && !level_of(lines[at])) ++at;
            lines.insert(lines.begin() + long(at),
                         {"* TODO Entregar: " + p.title + " :praesentatio:", "DEADLINE: " + stamp(*due), ""});
            files::replace(path, text::join(lines, "\n") + "\n", loaded);
        }
        said.push_back("data prevista " + due->br());
    }
    if (said.empty()) throw Error("Informe o que muda: --titulo, --destino, --formato ou --data.");
    write_manifest(root, p, manifest, "alterado: " + text::join(said, ", "));
    record_change(c, "Praesentatio: " + p.slug + " alterado", {p.path, manifest_path(p.slug)});
    return changed(p.slug + ": " + text::join(said, ", ") + ".");
}

// Writes the publication folder. Every file is written once, read-only, and listed with its SHA-256.
Result publish(Context& c, Package p, std::string format) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    if (p.stage == Stage::Private)
        throw Error(p.slug + " está privado. Promova-o para revisão primeiro: praesentatio promove " + p.slug + ".");
    if (format.empty()) format = default_format(p);
    if (format != "md" && format != "tex" && format != "pdf" && format != "html")
        throw Error("Formato de publicação: md, tex, pdf ou html.");
    const Compiled compiled = compile(c.workspace, project, p);
    if (compiled.critical())
        throw Error("Publicação bloqueada: " + findings_count(compiled) + ". Consulte praesentatio audita " + p.slug +
                    ".");
    const bool latex = format == "tex" || format == "pdf";
    const bool svg = std::any_of(compiled.assets.begin(), compiled.assets.end(),
                                 [](const Asset& x) { return files::extension(x.name) == ".svg"; });
    if (latex && svg && process::which("rsvg-convert").empty())
        throw Error(
            "Figuras SVG em LaTeX precisam do rsvg-convert (pacote librsvg2-bin). Publique em md ou html, ou instale-o.");
    if (format == "pdf" && !has_tex())
        throw Error("PDF precisa do latexmk ou do pdflatex (TeX Live). Publique em tex, md ou html, ou instale-os.");

    const Date today = Moment::now().date;
    std::string folder = std::string(kPublished) + "/" + today.iso() + "-" + p.slug;
    for (int n = 2; files::exists(files::join(root, folder)); ++n)
        folder = std::string(kPublished) + "/" + today.iso() + "-" + p.slug + "-" + std::to_string(n);
    const std::string target = files::join(root, folder);
    // Everything is written and checked in a folder of its own beside the publications, then renamed into place:
    // a publication that exists is whole, and an earlier one is never replaced.
    files::make_directories(files::parent(target));
    const files::Temporary staging(files::parent(target));
    const std::string work = staging.path();
    std::vector<std::pair<std::string, std::string>> written;  // name, content
    const auto keep = [&](const std::string& name, std::string content) {
        files::make_directories(files::parent(files::join(work, name)));
        files::write_atomic(files::join(work, name), content, 0400);
        written.emplace_back(name, std::move(content));
    };
    // Nothing half written stays behind: on any error the staging folder goes with everything in it.
    {
        for (const Asset& x : compiled.assets) {
            keep(x.name, read_project(root, x.source, kMaxAsset));
            if (latex && files::extension(x.name) == ".svg") {
                const std::string pdf = latex_figure(x.name);
                const auto o = process::capture({process::which("rsvg-convert"), "-f", "pdf", "-o",
                                                 files::join(work, pdf), files::join(work, x.name)});
                if (!o.ok()) throw Error("rsvg-convert não converteu " + x.name + ": " + text::trim(o.err) + ".");
                std::string bytes = files::read(files::join(work, pdf), kMaxAsset);
                ::chmod(files::join(work, pdf).c_str(), 0400);
                written.emplace_back(pdf, std::move(bytes));
            }
        }
        const std::string main = p.slug + "." + (format == "pdf" ? "tex" : format);
        keep(main, render(c.workspace, project, p, compiled, format == "pdf" ? "tex" : format));
        if (latex && !compiled.references.empty()) {
            std::string bib;
            for (const bib::Record& r : bib::list(c.workspace, project))
                if (std::find(compiled.references.begin(), compiled.references.end(), r.key) !=
                    compiled.references.end())
                    bib += bib::bibtex_entry(r);
            keep("referencias.bib", bib);
        }
        if (format == "pdf") {
            const std::string latexmk = process::which("latexmk");
            const std::vector<std::string> run =
                !latexmk.empty() ? std::vector<std::string>{latexmk,
                                                            "-pdf",
                                                            "-interaction=nonstopmode",
                                                            "-halt-on-error",
                                                            "-no-shell-escape",
                                                            "-outdir=.compilacao",
                                                            main}
                                 : std::vector<std::string>{
                                       process::which("pdflatex"), "-interaction=nonstopmode",      "-halt-on-error",
                                       "-no-shell-escape",         "-output-directory=.compilacao", main};
            files::make_directories(files::join(work, ".compilacao"));
            for (int pass = 0; pass < (latexmk.empty() ? 2 : 1); ++pass) {
                const auto o = process::capture(run, {}, {}, 1 << 20, work);
                if (!o.ok()) {
                    std::string reason;
                    for (const std::string& line : text::lines(o.out))
                        if (text::starts_with(line, "!")) {
                            reason = text::trim(line.substr(1));
                            break;
                        }
                    throw Error("O LaTeX não compilou " + main + (reason.empty() ? "." : ": " + reason + "."));
                }
            }
            const std::string pdf = files::join(work, ".compilacao/" + p.slug + ".pdf");
            std::string bytes = files::read(pdf, kMaxAsset);
            if (bytes.empty()) throw Error("O LaTeX terminou sem produzir " + p.slug + ".pdf.");
            files::remove_tree(files::join(work, ".compilacao"));
            keep(p.slug + ".pdf", std::move(bytes));
        }
        // The manifest of the publication: what went out, from where, and the fingerprint of each file.
        Json m = Json::object();
        m.set("titulo", compiled.title).set("pacote", p.slug).set("projeto", project).set("destino", p.destination);
        m.set("formato", format).set("data", iso_now()).set("studium", std::string(kVersion));
        m.set("itens", items_json(p.items));
        Json audit = Json::object();
        audit.set("criticos", 0).set("avisos", compiled.warnings());
        Json warnings = Json::array();
        for (const Finding& f : compiled.findings) warnings.push(Json(f.category + ": " + f.detail));
        audit.set("achados", std::move(warnings));
        m.set("auditoria", std::move(audit));
        Json list = Json::array();
        for (const auto& [name, content] : written) {
            Json j = Json::object();
            j.set("arquivo", name).set("bytes", static_cast<long long>(content.size())).set("sha256", sha256(content));
            list.push(std::move(j));
        }
        m.set("arquivos", std::move(list));
        keep("manifesto.json", m.dump(2) + "\n");
    }
    try {
        files::rename_new(work, target);
    } catch (const Error&) {
        if (files::exists(target))
            throw Error("Já existe " + folder + ": outra publicação foi feita ao mesmo tempo. Nada foi substituído.");
        throw;
    }

    const Json manifest = read_manifest(root, p.slug);
    p.stage = Stage::Published;
    const std::string file = p.slug + "." + format;
    p.publications.push_back({today.iso(), folder, format, file});
    write_manifest(root, p, manifest, "publicado em " + folder);
    Agenda agenda(root);
    agenda.load();
    for (const Entry& e : agenda.entries())
        if (e.path == p.path && !e.done && std::find(e.tags.begin(), e.tags.end(), "praesentatio") != e.tags.end()) {
            agenda.toggle_done(e);
            break;
        }
    std::vector<std::string> paths = {p.path, manifest_path(p.slug)};
    for (const auto& [name, content] : written) paths.push_back(folder + "/" + name);
    record_change(c, "Praesentatio: " + p.slug + " publicado em " + format, paths);
    return changed("Publicado: " + folder + "/" + file + ". Os arquivos ficam somente para leitura.");
}

Result publish_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    std::string format = text::plain(a.get("formato"));
    if (format == "markdown") format = "md";
    if (format == "latex") format = "tex";
    return publish(c, get(root, a.word(0)), format);
}

Result promote_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    Package p = get(root, a.word(0));
    if (p.stage == Stage::Published)
        throw Error(p.slug + " já está publicado. Para uma nova edição: praesentatio reabre " + p.slug + ".");
    if (p.stage == Stage::Review) return publish(c, p, a.get("formato"));
    const Compiled compiled = compile(c.workspace, project, p);
    if (compiled.critical())
        throw Error("Revisão bloqueada: " + findings_count(compiled) + ". Consulte praesentatio audita " + p.slug +
                    ".");
    const Json manifest = read_manifest(root, p.slug);
    p.stage = Stage::Review;
    write_manifest(root, p, manifest, "em revisão");
    record_change(c, "Praesentatio: " + p.slug + " em revisão", {manifest_path(p.slug)});
    return changed(p.slug + ": em revisão." +
                   (compiled.warnings() ? " " + findings_count(compiled) + " a conferir." : ""));
}

Result reopen_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    Package p = get(root, a.word(0));
    if (p.stage == Stage::Private) return said(p.slug + " já está privado.");
    const Json manifest = read_manifest(root, p.slug);
    p.stage = Stage::Private;
    write_manifest(root, p, manifest, "reaberto");
    record_change(c, "Praesentatio: " + p.slug + " reaberto", {manifest_path(p.slug)});
    return changed(p.slug + ": privado de novo. As publicações anteriores continuam em " + std::string(kPublished) +
                   ".");
}

Result remove_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    const Package p = get(root, a.word(0));
    if (!c.interactive && !a.has("confirmar"))
        throw Error("Remover apaga a pauta e o manifesto de " + p.slug + ". Repita com --confirmar.");
    files::remove_file(files::safe(root, p.path));
    files::remove_file(files::safe(root, manifest_path(p.slug)));
    record_change(c, "Praesentatio: pacote removido " + p.slug, {p.path, manifest_path(p.slug)});
    return changed("Removido: " + p.slug + ". As publicações continuam em " + std::string(kPublished) +
                   "; a pauta continua no histórico de versões.");
}

}  // namespace

std::vector<Command> commands() {
    const Option json{"json", "", "", "saída em JSON"};
    return {
        {"praesentatio novo",
         "praesentatio nova",
         "<título>",
         "Cria um pacote de comunicação: uma pauta Org e o seu manifesto",
         {{"destino", "", "<destino>", "orientador, reuniao, relatorio ou portfolio"},
          {"formato", "", "<formato>", "markdown, latex-relatorio, slides-beamer ou html-estatico"},
          {"modelo", "", "<modelo>", "pauta de um modelo: praesentatio modelos"},
          {"data", "", "<data>", "data prevista; entra na agenda"}},
         Scope::Everywhere,
         new_command},
        {"praesentatio modelos",
         "",
         "",
         "Lista os modelos de pauta: os embutidos e os das instituições",
         {},
         Scope::Everywhere,
         models_command},
        {"praesentatio modelo novo",
         "praesentatio modelo cria",
         "<nome>",
         "Cria um modelo de pauta em Templates/Praesentatio para uma instituição",
         {{"instituicao", "", "<sigla>", "instituição cujas normas o modelo segue"},
          {"destino", "", "<destino>", "orientador, reuniao, relatorio ou portfolio"},
          {"formato", "", "<formato>", "formato de saída sugerido"},
          {"de", "", "<pacote>", "parte das seções de um pacote existente"}},
         Scope::Everywhere,
         model_new_command},
        {"praesentatio lista",
         "praesentatio listar",
         "",
         "Lista os pacotes e o estado de cada um",
         {json, {"auditoria", "", "", "audita cada pacote"}},
         Scope::Everywhere,
         list_command},
        {"praesentatio inclui",
         "praesentatio incluir",
         "<pacote> [item]",
         "Inclui um item: H01, @chave, um gráfico ou tabela de experimento, um texto ou seção do Scriptorium; "
         "sem item, lista o que pode ser incluído",
         {{"legenda", "", "<texto>", "legenda de figura ou tabela"},
          {"tipo", "", "<tipo>", "sem item: hipotese, objetivo, figura, tabela, trecho ou referencia"},
          json},
         Scope::Everywhere,
         include_command},
        {"praesentatio retira",
         "",
         "<pacote> <item>",
         "Retira um item do pacote",
         {},
         Scope::Everywhere,
         retire_command},
        {"praesentatio audita",
         "praesentatio auditar",
         "<pacote>",
         "Audita o pacote: caminhos locais, notas privadas, especulação, anomalias, fontes ausentes",
         {json},
         Scope::Everywhere,
         audit_command},
        {"praesentatio mostra",
         "",
         "<pacote>",
         "Mostra o texto final, como sairá publicado (STU175)",
         {{"formato", "", "<formato>", "md, tex ou html; padrão: md"}},
         Scope::Everywhere,
         show_command},
        {"praesentatio altera",
         "",
         "<pacote>",
         "Altera título, destino, formato ou data prevista",
         {{"titulo", "", "<título>", "novo título"},
          {"destino", "", "<destino>", "orientador, reuniao, relatorio ou portfolio"},
          {"formato", "", "<formato>", "markdown, latex-relatorio, slides-beamer ou html-estatico"},
          {"data", "", "<data>", "data prevista"}},
         Scope::Everywhere,
         change_command},
        {"praesentatio promove",
         "",
         "<pacote>",
         "Promove o pacote: de privado a revisão, de revisão a publicado, com a auditoria limpa",
         {{"formato", "", "<formato>", "md, tex, pdf ou html, na publicação"}},
         Scope::Everywhere,
         promote_command},
        {"praesentatio reabre",
         "",
         "<pacote>",
         "Devolve o pacote a privado, para uma nova edição",
         {},
         Scope::Everywhere,
         reopen_command},
        {"praesentatio publica",
         "praesentatio publicar",
         "<pacote>",
         "Congela uma versão independente e imutável em Praesentatio/publicados/",
         {{"formato", "", "<formato>", "md, tex, pdf ou html; padrão: o formato do pacote"}},
         Scope::Everywhere,
         publish_command},
        {"praesentatio remove",
         "",
         "<pacote>",
         "Remove a pauta e o manifesto; as publicações ficam",
         {{"confirmar", "", "", "confirma no shell"}},
         Scope::Everywhere,
         remove_command},
    };
}

}  // namespace studium::praesentatio
