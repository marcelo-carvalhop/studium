#include "core/workspace.hpp"

#include <algorithm>
#include <cstdlib>
#include <functional>

#include "base/files.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "core/agenda.hpp"
#include "core/origem.hpp"
#include "embedded.hpp"

namespace studium {

namespace {

Json read_json(const std::string& path, bool strict = false) {
    const std::string content = files::read(path);
    if (content.empty()) throw Error("Não foi possível ler " + files::shorten(path) + ".");
    Json value;
    try {
        value = strict ? Json::parse_strict(content) : Json::parse(content);
    } catch (const std::runtime_error& e) {
        throw Error(files::shorten(path) + ": " + e.what() + ".");
    }
    if (!value.is_object()) throw Error("Metadados inválidos em " + files::shorten(path) + ".");
    return value;
}

Project load_project(const std::string& folder) {
    const std::string id = files::name(folder);
    const Json raw = read_json(files::safe(folder, "project.json"));
    Project p;
    p.raw = raw;
    p.id = check_id(raw.str("id"));
    if (p.id != id) throw Error("O identificador em project.json não corresponde ao diretório " + id + ".");
    p.title = single_line(raw.str("title"), "Título");
    p.description = single_line(raw.str("description"), "Descrição", 500, true);
    p.created = raw.str("created");
    p.status = raw.str("status", "ativo");
    p.visibility = raw.str("visibility", "private");
    p.schema = static_cast<int>(raw.num("schema_version", 0));
    if (p.schema < 1 || p.schema > kProjectSchema) {
        throw Error("O projeto " + id + " foi gravado por uma versão mais nova do Studium. Atualize o programa.");
    }
    p.nature = raw.str("nature");
    p.area = raw.str("area");
    p.institution = raw.str("institution");
    p.department = raw.str("department");
    p.programme = raw.str("programme");
    p.advisor = raw.str("advisor");
    p.co_advisor = raw.str("co_advisor");
    p.question = raw.str("question");
    p.keywords = raw.str("keywords");
    p.citation = raw.str("citation_style");
    p.start = raw.str("start_date");
    if (const Json* a = raw.find("authors"); a && a->kind() == Json::Kind::Array)
        for (const Json& name : a->items())
            if (name.kind() == Json::Kind::String && !name.text().empty()) p.authors.push_back(name.text());
    return p;
}

// "{{title}}" and friends, in one pass: text inside a value is never expanded again.
std::string expand(std::string_view source, const std::vector<std::pair<std::string_view, std::string>>& values) {
    std::string out;
    for (size_t i = 0; i < source.size();) {
        if (source.substr(i, 2) == "{{") {
            const size_t end = source.find("}}", i);
            if (end != std::string_view::npos) {
                const std::string_view key = source.substr(i + 2, end - i - 2);
                const auto it =
                    std::find_if(values.begin(), values.end(), [&](const auto& v) { return v.first == key; });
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
}

void walk(const std::string& base, const std::string& relative,
          const std::function<void(const std::string&, const files::Entry&)>& visit) {
    auto entries = files::list(files::join(base, relative));
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    for (const files::Entry& e : entries) {
        if (e.name.front() == '.' || e.link) continue;
        const std::string path = files::join(relative, e.name);
        if (e.directory)
            walk(base, path, visit);
        else if (e.regular)
            visit(path, e);
    }
}

}  // namespace

std::string check_id(std::string_view value) {
    bool ok = !value.empty() && value.size() <= 64 && value.front() != '-';
    for (const char c : value) ok = ok && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-');
    if (!ok) throw Error("Identificador inválido: use até 64 letras minúsculas sem acento, números e hífens.");
    return std::string(value);
}

std::string single_line(std::string_view value, std::string_view label, size_t maximum, bool empty) {
    const std::string clean = text::trim(value);
    if (clean.empty() && !empty) throw Error(std::string(label) + ": preenchimento obrigatório.");
    size_t length = 0;
    for (size_t i = 0; i < clean.size(); ++length) text::decode(clean, i);
    if (length > maximum) throw Error(std::string(label) + ": use até " + std::to_string(maximum) + " caracteres.");
    if (text::has_control(clean))
        throw Error(std::string(label) + ": use uma única linha, sem caracteres de controle.");
    return clean;
}

Date Project::start_date() const {
    if (const auto d = Date::parse(start, Date{0}); d && start.size() == 10) return *d;
    if (created.size() >= 10)
        if (const auto d = Date::parse(created.substr(0, 10), Date{0})) return *d;
    return Moment::now().date;
}

Json Project::json() const {
    Json j = raw.is_object() ? raw : Json::object();
    j.set("id", id).set("title", title).set("description", description).set("created", created);
    j.set("status", status).set("visibility", visibility);
    const std::pair<std::string_view, const std::string*> extended[] = {
        {"nature", &nature},           {"area", &area},           {"institution", &institution},
        {"department", &department},   {"programme", &programme}, {"advisor", &advisor},
        {"co_advisor", &co_advisor},   {"question", &question},   {"keywords", &keywords},
        {"citation_style", &citation}, {"start_date", &start}};
    for (const auto& [key, value] : extended) j.set(key, *value);
    if (!authors.empty()) {
        Json names = Json::array();
        for (const std::string& a : authors) names.push(a);
        j.set("authors", std::move(names));
    }
    j.erase("schema_version");
    j.set("schema_version", kProjectSchema);
    return j;
}

Workspace::Workspace(std::string_view root) {
    std::string chosen(root);
    if (chosen.empty())
        if (const char* env = std::getenv("STUDIUM_HOME")) chosen = env;
    if (chosen.empty()) chosen = "~/Studium";
    root_ = files::expand(chosen);
}

std::string Workspace::config_file() const { return files::safe(root_, ".studium/config.json"); }

bool Workspace::initialized() const { return files::is_file(files::join(root_, ".studium/config.json")); }

Json Workspace::config() const {
    if (!initialized())
        throw Error("Espaço de trabalho não iniciado em " + files::shorten(root_) + ". Execute: studium iniciar");
    Json c = read_json(config_file(), true);  // a repeated key in the configuration is ambiguous: refused
    if (c.num("schema_version") != kWorkspaceSchema)
        throw Error("Este espaço de trabalho usa um formato que esta versão não conhece.");
    return c;
}

std::string Workspace::setting(std::string_view key, std::string_view fallback) const {
    try {
        const std::string v = config().str(key);
        return v.empty() ? std::string(fallback) : v;
    } catch (const Error&) {
        return std::string(fallback);
    }
}

void Workspace::configure(std::string_view key, std::string_view value) const {
    configure({{std::string(key), std::string(value)}});
}

void Workspace::configure(const std::vector<std::pair<std::string, std::string>>& values) const {
    // Read for the change first: a file edited by hand in between is not overwritten (files::replace).
    const files::Loaded before = files::load_for_change(config_file(), 1u << 20);
    Json c = config();
    for (const auto& [key, value] : values) {
        const std::string clean = single_line(value, key, 300, true);
        if (key == "editor" && !clean.empty()) check_editor(clean);
        c.set(key, clean);
    }
    files::replace(config_file(), c.dump() + "\n", before, 0600);
}

void Workspace::init(std::optional<std::string> author, std::optional<std::string> editor) {
    if (author) author = single_line(*author, "Autor", 160, true);
    if (editor && !editor->empty()) check_editor(*editor);
    Json c;
    if (initialized())
        c = config();
    else
        c.set("schema_version", kWorkspaceSchema).set("created", iso_now()).set("author", "").set("editor", "");
    if (author) c.set("author", *author);
    if (editor) c.set("editor", *editor);
    files::make_directories(root_, 0700);
    for (const char* folder : {".studium", "Proiecta", "Bibliotheca", "Templates"}) {
        files::make_directories(files::safe(root_, folder));
    }
    const std::string bib = files::safe(root_, "Bibliotheca/referencias.bib");
    if (!files::exists(bib)) files::write_new(bib, "% Biblioteca compartilhada do Studium.\n");
    for (const Template& t : kTemplates) {
        const std::string target = files::safe(root_, "Templates/" + std::string(t.key) + ".org");
        if (!files::exists(target))
            files::write_new(target, embedded::find("templates/" + std::string(t.key) + ".org"));
    }
    files::write_atomic(config_file(), c.dump() + "\n", 0600);
}

std::string Workspace::project_path(std::string_view id) const {
    if (!initialized()) config();
    const std::string path = files::safe(root_, "Proiecta/" + check_id(id));
    if (!files::is_directory(path))
        throw Error("Projeto não encontrado: " + std::string(id) + ". Consulte: studium projeto lista");
    return path;
}

bool Workspace::has_project(std::string_view id) const {
    try {
        return files::is_file(files::join(project_path(id), "project.json"));
    } catch (const Error&) {
        return false;
    }
}

Project Workspace::project(std::string_view id) const { return load_project(project_path(id)); }

std::vector<Project> Workspace::projects() const {
    config();
    const std::string folder = files::safe(root_, "Proiecta");
    std::vector<Project> out;
    for (const files::Entry& e : files::list(folder)) {
        if (e.link || !e.directory || e.name.front() == '.') continue;
        const std::string path = files::join(folder, e.name);
        if (!files::is_file(files::join(path, "project.json"))) continue;
        try {
            out.push_back(load_project(path));
        } catch (const Error&) {
            // listed by unreadable_projects(), with the reason
        }
    }
    std::sort(out.begin(), out.end(), [](const Project& a, const Project& b) {
        const std::string x = text::plain(a.title), y = text::plain(b.title);
        return x != y ? x < y : a.id < b.id;
    });
    return out;
}

std::vector<Project> Workspace::unreadable_projects() const {
    std::vector<Project> out;
    const std::string folder = files::join(root_, "Proiecta");
    if (!files::is_directory(folder)) return out;
    for (const files::Entry& e : files::list(folder)) {
        if (e.link || !e.directory || e.name.front() == '.') continue;
        const std::string path = files::join(folder, e.name);
        if (!files::is_file(files::join(path, "project.json"))) continue;
        try {
            load_project(path);
        } catch (const Error& error) {
            Project p;
            p.id = text::printable(e.name);
            p.title = "Projeto ilegível";
            // The reason alone, without the path that the listing already shows: "JSON inválido na posição 25".
            std::string why = error.what();
            const std::string prefix = files::shorten(files::join(path, "project.json")) + ": ";
            if (text::starts_with(why, prefix)) why = why.substr(prefix.size());
            p.problem = why;
            p.description = std::string(error.what()) + " Corrija o arquivo à mão: o histórico do projeto guarda as "
                                                        "versões anteriores dele.";
            out.push_back(std::move(p));
        }
    }
    std::sort(out.begin(), out.end(), [](const Project& a, const Project& b) { return a.id < b.id; });
    return out;
}

std::optional<std::string> Workspace::project_at(const std::string& directory) const {
    const std::string base = files::join(root_, "Proiecta/");
    if (!text::starts_with(directory, base)) return std::nullopt;
    const std::string rest = directory.substr(base.size());
    const std::string id = rest.substr(0, rest.find('/'));
    return !id.empty() && has_project(id) ? std::optional(id) : std::nullopt;
}

Project Workspace::create(const Draft& draft) {
    const Json cfg = config();
    Project p;
    p.title = single_line(draft.title, "Título");
    p.description = single_line(draft.description, "Resumo", 500, true);
    const std::string derived = text::slug(p.title);
    if (draft.id.empty() && derived.empty()) throw Error("Título: use ao menos uma letra ou número.");
    p.id = draft.id.empty() ? derived : check_id(draft.id);
    p.created = iso_now();
    p.raw = Json::object().set("composition_explicit", true);
    p.nature = draft.nature;
    p.area = single_line(draft.area, "Área", 160, true);
    p.institution = single_line(draft.institution, "Instituição", 160, true);
    p.department = single_line(draft.department, "Departamento", 160, true);
    p.programme = single_line(draft.programme, "Curso", 160, true);
    p.advisor = single_line(draft.advisor, "Orientação", 160, true);
    p.co_advisor = single_line(draft.co_advisor, "Coorientação", 160, true);
    p.question = single_line(draft.question, "Pergunta", 500, true);
    p.keywords = single_line(draft.keywords, "Palavras-chave", 300, true);
    p.citation = draft.citation;
    if (const std::string me = cfg.str("author"); !me.empty()) p.authors.push_back(me);
    const Date today = Moment::now().date;
    const Date start = draft.start.value_or(today);
    p.start = start.iso();
    if (draft.delivery && *draft.delivery < start) throw Error("Entrega final: a data é anterior ao início.");

    const std::string target = files::safe(root_, "Proiecta/" + p.id);
    const std::string taken = "Já existe um projeto com o identificador " + p.id + ". Nada foi substituído.";
    if (files::exists(target) || files::is_link(target)) throw Error(taken);
    // The project is made whole in a folder of its own beside the others, and renamed into place at the end:
    // a project that exists is complete, and a creation cut short leaves only a temporary that sweep() collects.
    files::make_directories(files::parent(target));
    const files::Temporary staging(files::parent(target));
    const std::string folder = staging.path();
    {
        for (const Module& m : kModules) files::make_directories(files::join(folder, m.name));
        for (const char* sub : {"Bibliotheca/Fichamentos", "Bibliotheca/Anexos", "Investigatio/Hipoteses",
                                "Investigatio/Experimentos", "Investigatio/Dados", "Agenda/Reunioes"}) {
            files::make_directories(files::join(folder, sub));
        }
        files::write_new(files::join(folder, "Bibliotheca/referencias.bib"), "% Referências deste projeto.\n");
        files::write_new(files::join(folder, "Agenda/agenda.org"),
                         "#+TITLE: Agenda — " + p.title +
                             "\n#+STUDIUM_VISIBILITY: private\n\n* Planejamento\n* Atividades\n");
        std::string readme =
            "#+TITLE: " + p.title + "\n#+AUTHOR: " + cfg.str("author") + "\n#+DATE: " + today.iso() + "\n";
        if (!p.keywords.empty()) readme += "#+KEYWORDS: " + p.keywords + "\n";
        readme += "#+BIBLIOGRAPHY: Bibliotheca/referencias.bib\n#+STUDIUM_VISIBILITY: private\n\n";
        readme += "* Contexto\n" + p.description + "\n\n* Problema\n" + p.question + (p.question.empty() ? "" : "\n");
        readme += "\n* Objetivos\n\n* Fundamentação teórica\n\n* Metodologia\n\n* Próximas atividades\n";
        files::write_new(files::join(folder, "projeto.org"), readme);
        files::write_atomic(files::join(folder, "project.json"), p.json().dump() + "\n", 0600);
        origem::begin(*this, p, folder);  // who created it and when: never changed afterwards

        if (draft.delivery) {
            Agenda agenda(folder);
            const Nature* nature = p.nature.empty() ? &research_plan() : find_nature(p.nature);
            if (draft.milestones && nature) {
                for (const auto& [title, date] : suggested_milestones(*nature, start, *draft.delivery)) {
                    agenda.add({EntryKind::Milestone, std::string(title), date, {}, {}});
                }
            }
            agenda.add({EntryKind::Delivery,
                        std::string(nature ? nature->delivery : "Entrega final"),
                        *draft.delivery,
                        {},
                        {}});
        }
    }
    try {
        files::rename_new(folder, target);  // never over a project made there in the meantime
    } catch (const Error&) {
        if (files::exists(target) || files::is_link(target)) throw Error(taken);
        throw;
    }
    return p;
}

void Workspace::save(const Project& project) const {
    single_line(project.title, "Título");
    single_line(project.description, "Resumo", 500, true);
    const std::string file = files::safe(project_path(project.id), "project.json");
    files::write_atomic(file, project.json().dump() + "\n", 0600);
}

Document Workspace::new_document(std::string_view id, std::string_view raw_title, std::string_view kind) {
    const Project p = project(id);
    const std::string title = single_line(raw_title, "Título");
    const Template* t = find_template(kind);
    if (!t) throw Error("Modelo desconhecido: " + std::string(kind) + ". Consulte: studium modelos");
    const std::string root = project_path(id);
    const std::string folder = files::safe(root, t->folder);
    files::make_directories(folder);
    const std::string name = text::slug(title);
    if (name.empty()) throw Error("Título: use ao menos uma letra ou número.");
    const std::string relative = files::join(t->folder, name + ".org");
    const std::string target = files::safe(root, relative);
    if (files::exists(target)) throw Error("Já existe um documento com esse título em " + std::string(t->folder) + ".");

    const std::string model = files::safe(root_, "Templates/" + std::string(t->key) + ".org");
    const std::string source = files::read(model);
    if (source.empty()) throw Error("Modelo vazio ou ausente: " + files::shorten(model) + ".");
    files::write_new(
        target,
        expand(source, {{"title", title},
                        {"date", Moment::now().date.iso()},
                        {"author", setting("author")},
                        {"project_id", p.id},
                        {"project_title", p.title},
                        {"bibliography", files::relative(folder, files::join(root, "Bibliotheca/referencias.bib"))}}));
    const auto stat = files::stat(target);
    return {p.id, relative, title, stat ? stat->size : 0, stat ? stat->modified : 0};
}

std::vector<Item> Workspace::list(std::string_view id, std::string_view relative) const {
    const std::string root = project_path(id);
    const std::string folder = files::safe(root, relative);
    if (!files::is_directory(folder)) throw Error("Diretório não encontrado: " + std::string(relative) + ".");
    std::vector<Item> out;
    for (const files::Entry& e : files::list(folder)) {
        if (e.name.front() == '.' || e.link || !(e.directory || e.regular)) continue;
        if (relative.empty() && e.name == "project.json") continue;  // internal metadata, not research material
        Item item{files::join(relative, e.name), e.name, {},         e.directory,
                  e.regular && is_text(e.name),  e.size, e.modified, 0};
        const std::string full = files::join(folder, e.name);
        if (e.directory) {
            for (const files::Entry& child : files::list(full))
                item.children += child.name.front() != '.' && !child.link;
        } else if (item.readable) {
            item.title = document_title(full);
        }
        out.push_back(std::move(item));
    }
    std::sort(out.begin(), out.end(), [](const Item& a, const Item& b) {
        if (a.directory != b.directory) return a.directory;
        return text::plain(a.name) < text::plain(b.name);
    });
    return out;
}

std::string Workspace::document_path(std::string_view id, std::string_view relative) const {
    const std::string target = files::safe(project_path(id), relative);
    if (!is_text(target) || !files::is_file(target))
        throw Error("Documento de texto não encontrado: " + std::string(relative) + ".");
    return target;
}

std::vector<Document> Workspace::documents(std::string_view id, std::string_view module) const {
    const std::string root = project_path(id);
    std::string start;
    if (!module.empty()) {
        const int index = module_index(module);
        if (index < 0) throw Error("Módulo desconhecido: " + std::string(module) + ".");
        start = kModules[static_cast<size_t>(index)].name;
    }
    std::vector<Document> out;
    walk(root, start, [&](const std::string& path, const files::Entry& e) {
        if (is_text(path))
            out.push_back({std::string(id), path, document_title(files::join(root, path)), e.size, e.modified});
    });
    std::sort(out.begin(), out.end(),
              [](const Document& a, const Document& b) { return text::plain(a.path) < text::plain(b.path); });
    return out;
}

std::vector<Match> Workspace::search(std::string_view raw_query, std::string_view project_id, int limit) const {
    const std::string needle = text::fold(single_line(raw_query, "Busca", 200));
    if (limit < 1 || limit > 1000) throw Error("Limite de busca: use um número entre 1 e 1000.");
    std::vector<std::string> ids;
    if (!project_id.empty())
        ids.push_back(project(project_id).id);
    else
        for (const Project& p : projects()) ids.push_back(p.id);
    std::vector<Match> out;
    for (const std::string& id : ids) {
        const std::string root = project_path(id);
        walk(root, "", [&](const std::string& path, const files::Entry&) {
            if (!is_text(path) || static_cast<int>(out.size()) >= limit) return;
            const std::string content = files::read(files::join(root, path));
            if (text::fold(content).find(needle) == std::string::npos) return;
            int number = 0;
            for (const std::string& line : text::lines(content)) {
                ++number;
                if (text::fold(line).find(needle) == std::string::npos) continue;
                out.push_back({id, path, number, text::clip(text::trim(text::printable(line)), 240)});
                if (static_cast<int>(out.size()) >= limit) return;
            }
        });
    }
    return out;
}

std::vector<Reference> Workspace::references(std::string_view id) const {
    return parse_bibtex(files::read(files::join(project_path(id), "Bibliotheca/referencias.bib")));
}

std::vector<Reference> parse_bibtex(std::string_view source) {
    std::vector<Reference> out;
    const std::string content(source);
    size_t i = 0;
    while ((i = content.find('@', i)) != std::string::npos) {
        if (i > 0 && content[i - 1] != '\n' && content[i - 1] != ' ' && content[i - 1] != '\t') {
            ++i;
            continue;
        }
        const size_t brace = content.find_first_of("{(", i);
        if (brace == std::string::npos) break;
        Reference r;
        r.type = text::fold(text::trim(std::string_view(content).substr(i + 1, brace - i - 1)));
        const size_t comma = content.find(',', brace);
        // The entry ends where its braces balance.
        int depth = 0;
        size_t end = brace;
        for (; end < content.size(); ++end) {
            if (content[end] == '{')
                ++depth;
            else if (content[end] == '}' && --depth <= 0)
                break;
        }
        i = end == content.size() ? end : end + 1;
        if (r.type == "comment" || r.type == "string" || r.type == "preamble" || comma == std::string::npos ||
            comma > end)
            continue;
        r.key = text::trim(std::string_view(content).substr(brace + 1, comma - brace - 1));
        const std::string body = content.substr(comma, end - comma);
        const std::string lower = text::fold(body);
        const auto field = [&](std::string_view name) -> std::string {
            for (size_t at = lower.find(name); at != std::string::npos; at = lower.find(name, at + 1)) {
                const char before = at ? lower[at - 1] : ' ';
                size_t k = at + name.size();
                while (k < body.size() && (body[k] == ' ' || body[k] == '\t')) ++k;
                if ((before != ' ' && before != '\n' && before != '\t' && before != ',') || k >= body.size() ||
                    body[k] != '=')
                    continue;
                ++k;
                while (k < body.size() && (body[k] == ' ' || body[k] == '\t' || body[k] == '\n')) ++k;
                std::string value;
                int level = 0;
                const bool quoted = k < body.size() && body[k] == '"';
                if (quoted) ++k;
                for (; k < body.size(); ++k) {
                    const char c = body[k];
                    if (c == '{') {
                        ++level;
                        continue;
                    }
                    if (c == '}') {
                        --level;
                        if (level <= 0 && !quoted) break;
                        continue;
                    }
                    if (quoted && c == '"' && level == 0) break;
                    if (!quoted && level == 0 && (c == ',' || c == '\n')) break;
                    value += c == '\n' || c == '\t' ? ' ' : c;
                }
                std::string clean;
                for (const char c : text::trim(value))
                    if (!(c == ' ' && !clean.empty() && clean.back() == ' ')) clean += c;
                return text::printable(clean);
            }
            return {};
        };
        r.author = field("author");
        r.title = field("title");
        r.year = field("year").substr(0, 4);
        if (r.year.empty()) r.year = field("date").substr(0, 4);
        if (!r.key.empty()) out.push_back(std::move(r));
    }
    return out;
}

std::vector<std::string> Workspace::check_editor(std::string_view command) {
    const auto argv = process::split_command(command);
    if (argv.empty()) throw Error("Editor: informe um comando, por exemplo: nvim");
    return argv;
}

std::vector<std::string> Workspace::editor_command() const {
    const char* own = std::getenv("STUDIUM_EDITOR");
    if (own && *own) return check_editor(own);
    if (const std::string chosen = setting("editor"); !chosen.empty()) return check_editor(chosen);
    for (const char* variable : {"VISUAL", "EDITOR"}) {
        if (const char* value = std::getenv(variable); value && *value) return check_editor(value);
    }
    for (const std::vector<std::string>& candidate :
         {std::vector<std::string>{"emacs", "-nw"}, {"nvim"}, {"vim"}, {"nano"}}) {
        if (!process::which(candidate[0]).empty()) return candidate;
    }
    throw Error("Nenhum editor encontrado. Defina um com: studium editor define \"nvim\"");
}

std::string document_title(const std::string& path) {
    const std::string head = files::read_head(path, 4096);
    const std::string extension = files::extension(path);
    for (const std::string& line : text::lines(head)) {
        if (extension == ".md") {
            if (text::starts_with(line, "# ")) return text::clip(text::trim(text::printable(line.substr(2))), 160);
        } else if (line.size() > 8 && text::fold(line.substr(0, 8)) == "#+title:") {
            const std::string title = text::trim(text::printable(line.substr(8)));
            if (!title.empty()) return text::clip(title, 160);
        }
    }
    return files::stem(path);
}

long count_words(std::string_view s) {
    // Prose only: keywords, drawers, blocks and planning lines are not counted.
    long words = 0;
    bool block = false;
    for (size_t start = 0; start < s.size();) {
        size_t end = s.find('\n', start);
        if (end == std::string_view::npos) end = s.size();
        std::string_view t = s.substr(start, end - start);
        start = end + 1;
        while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
        if (t.empty()) continue;
        if (t[0] == '#' || t[0] == ':') {
            const std::string lower = text::fold(t.substr(0, 12));
            if (text::starts_with(lower, "#+begin_src") || text::starts_with(lower, "#+begin_exam"))
                block = true;
            else if (text::starts_with(lower, "#+end_"))
                block = false;
            continue;
        }
        if (block || text::starts_with(t, "DEADLINE:") || text::starts_with(t, "SCHEDULED:") ||
            text::starts_with(t, "CLOSED:"))
            continue;
        bool inside = false;
        for (size_t i = 0; i < t.size();) {
            const unsigned char byte = static_cast<unsigned char>(t[i]);
            bool letter;
            if (byte < 0x80) {
                letter = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') || (byte >= '0' && byte <= '9') ||
                         (inside && (byte == '-' || byte == '\'' || byte == '.'));
                ++i;
            } else {
                const char32_t c = text::decode(t, i);
                letter = c >= 0xAA && c != 0xAB && c != 0xB7 && c != 0xBB && !(c >= 0x2000 && c < 0x2C00);
            }
            words += letter && !inside;
            inside = letter;
        }
    }
    return words;
}

}  // namespace studium
