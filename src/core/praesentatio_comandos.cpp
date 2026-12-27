// The commands of the Praesentatio: what the shell, the interface and the editors call. The composition, the
// audit and the writing are in praesentatio.cpp.
#include "core/praesentatio.hpp"
#include "core/alteracao.hpp"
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
#include "base/diff.hpp"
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
#include "core/limpeza.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/genres.hpp"
#include "core/history.hpp"
#include "embedded.hpp"

namespace studium::praesentatio {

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
    // A recipient profile gives what the person did not say: destination, format, outline, anonymity (PRE-001).
    std::optional<Recipient> profile;
    if (a.has("perfil")) profile = recipient(c.workspace, a.get("perfil"));
    std::optional<Model> model;
    const std::string asked = a.has("modelo") ? a.get("modelo") : profile ? profile->model : std::string();
    if (const std::string wanted = text::slug(asked); !wanted.empty()) {
        for (Model& m : models(c.workspace))
            if (m.slug == wanted || text::slug(m.name) == wanted) model = std::move(m);
        if (!model) throw Error("Modelo desconhecido: " + asked + ". Consulte: praesentatio modelos");
    }
    Package p;
    p.title = title;
    const std::string destination = profile ? profile->destination : "orientador";
    const std::string layout = profile ? profile->layout : "markdown";
    p.destination =
        check_destination(a.get("destino", model && !model->destination.empty() ? model->destination : destination));
    p.layout = check_layout(a.get("formato", model && !model->layout.empty() ? model->layout : layout));
    p.anonymous = a.has("anonimo") || (profile && profile->anonymous);
    if (profile) p.recipient = profile->id;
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
                       (profile ? ", perfil " + profile->name : std::string()) +
                       ". Inclua os itens com i: o perfil não escolhe nada por você.",
                   c.interactive ? project + "/pacote/" + slug : "");
}

Result recipients_command(Context& c, const Arguments&) {
    Result r;
    r.heads = {"Perfil", "Nome", "Leva", "Detalhe", "Origem"};
    r.json = Json::array();
    for (const Recipient& x : recipients(c.workspace)) {
        r.rows.push_back({x.id, x.name, text::join(x.kinds, ", "), x.detail + (x.anonymous ? ", anônimo" : ""),
                          x.file.empty() ? "embutido" : x.file});
        Json kinds = Json::array();
        for (const std::string& k : x.kinds) kinds.push(Json(k));
        r.json.push(Json::object()
                        .set("id", x.id)
                        .set("nome", x.name)
                        .set("tipos", std::move(kinds))
                        .set("detalhe", x.detail)
                        .set("anonimo", x.anonymous)
                        .set("nota", x.note));
    }
    const std::vector<RefusedRecipient> wrong = refused_recipients(c.workspace);
    for (const RefusedRecipient& x : wrong) {
        r.rows.push_back({x.id, "não pode ser usado: " + x.problem, "", "", x.file});
        r.json.push(Json::object().set("id", x.id).set("arquivo", x.file).set("problema", x.problem));
    }
    if (!wrong.empty()) {
        r.message = text::count(static_cast<long>(wrong.size()), "perfil seu não pode ser usado",
                                "perfis seus não podem ser usados") +
                    ": " + wrong.front().file + ", " + wrong.front().problem + ".";
        r.findings = true;
        r.status = 1;
    }
    return r;
}

// The profile of a package changes what its next previews take; what was published stays as it was.
Result recipient_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    Package p = get(root, a.word(0));
    const std::string wanted = text::slug(a.word(1));
    if (wanted.empty()) throw Error("Diga o perfil, ou nenhum: praesentatio destinatarios.");
    std::string said;
    if (wanted == "nenhum") {
        p.recipient.clear();
        said = p.slug + " sem perfil de destinatário.";
    } else {
        const Recipient r = recipient(c.workspace, wanted);
        p.recipient = r.id;
        p.anonymous = p.anonymous || r.anonymous;
        said = p.slug + ": perfil " + r.name + ".";
    }
    const Json manifest = read_manifest(root, p.slug);
    write_manifest(root, p, manifest, "perfil " + (p.recipient.empty() ? std::string("nenhum") : p.recipient));
    record_change(c, "Praesentatio: perfil de " + p.slug, {manifest_path(p.slug)});
    return changed(said + " As publicações anteriores continuam como foram feitas.");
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
    Compiled compiled = compile(c.workspace, project, p);
    if (p.anonymous || a.has("anonimo"))  // what may identify the authorship, as an anonymous edition would carry it
        for (Finding& f : identifiers(c.workspace, project, p, compiled)) compiled.findings.push_back(std::move(f));
    Result r;
    r.heads = {"nível", "categoria", "detalhe", "local"};
    r.json = Json::object();
    Json findings = Json::array();
    for (const Finding& f : compiled.findings) {
        const std::string where = f.path.empty() ? "" : f.path + (f.line ? ":" + std::to_string(f.line) : "");
        const std::string level = f.critical ? "crítico" : f.decision ? "decisão" : "aviso";
        r.rows.push_back({level, f.category, f.detail, where});
        Json j = Json::object();
        j.set("nivel", f.critical ? "critico" : f.decision ? "decisao" : "aviso").set("categoria", f.category);
        j.set("detalhe", f.detail);
        j.set("arquivo", f.path).set("linha", f.line);
        findings.push(std::move(j));
    }
    r.json.set("pacote", p.slug).set("criticos", compiled.critical()).set("decisoes", compiled.decisions());
    r.json.set("avisos", compiled.warnings());
    r.json.set("achados", std::move(findings));
    r.findings = compiled.critical() || compiled.decisions() || compiled.warnings();
    if (compiled.critical()) {
        r.status = 1;
        r.message =
            p.slug + ": " + findings_count(compiled) + ". A publicação fica bloqueada até resolver os críticos.";
    } else if (compiled.decisions()) {
        r.message =
            p.slug + ": " + findings_count(compiled) +
            ". A publicação espera a decisão sobre os arquivos que o Studium não confere (--aceitar-sem-limpeza).";
    } else {
        r.message =
            p.slug + ": " +
            (compiled.warnings() ? findings_count(compiled) + "; nada bloqueia a publicação." : "auditoria limpa.");
    }
    if (c.interactive) {
        Result open;
        open.open = project + "/pacote/" + p.slug;
        open.message = r.message;
        open.status = r.status;
        open.findings = r.findings;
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
// Where the preview of a package is: what would go out, written whole, for the person to look at (PRE-004).
std::string preview_folder(const std::string& slug) { return std::string(kFolder) + "/previas/" + slug; }

// The files a project gives a publication come from these: their SHA-256 at the preview says whether they changed.
Json sources_of(const Workspace& w, const std::string& project, const Package& p, const Compiled& compiled) {
    const std::string root = w.project_path(project);
    std::set<std::string> paths = {p.path, manifest_path(p.slug)};
    // An origin may carry the section after "::": the file is what is fingerprinted.
    for (const Node& n : compiled.nodes)
        if (!n.origin.empty()) paths.insert(n.origin.substr(0, n.origin.find("::")));
    for (const Asset& x : compiled.assets) paths.insert(x.source.substr(0, x.source.find("::")));
    for (const std::string& key : compiled.references)
        paths.insert("Bibliotheca/Referencias/" + key + "/registro.json");
    Json out = Json::array();
    for (const std::string& path : paths) {
        const files::Loaded l = files::load(files::join(root, path), kMaxAsset);
        out.push(Json::object().set("arquivo", path).set("sha256", l.ok() ? sha256(l.bytes) : "ausente"));
    }
    return out;
}

// How a publication is made: anonymous for blind review (PRE-002), and the files the Studium cannot clean accepted
// by the person (PRE-003).
struct Options {
    bool anonymous = false;
    bool accept_unverified = false;
};

// Where the files that go out are, inside a publication: anonymous ones in envio/, away from the manifest, which
// names the authorship and the project and stays with the person.
std::string deliverable(const Options& o) { return o.anonymous ? "envio/" : ""; }

struct Made {
    std::vector<std::pair<std::string, std::string>> files;  // name, content
    Json cleaning = Json::array();                           // what was taken off each figure
};

// Every file of a publication, made in `work`: the assets as cleaned copies, the text, the references and the PDF.
Made make_files(Context& c, const Package& p, const Compiled& compiled, const std::string& format,
                const std::string& work, const Options& o) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const bool latex = format == "tex" || format == "pdf";
    const std::string base = files::join(work, deliverable(o).empty() ? "" : "envio");
    Made made;
    const auto keep = [&](const std::string& name, std::string content) {
        files::make_directories(files::parent(files::join(base, name)));
        files::write_atomic(files::join(base, name), content, 0400);
        made.files.emplace_back(deliverable(o) + name, std::move(content));
    };
    long cleaned_assets = 0;
    for (const Asset& x : compiled.assets) {
        c.step("limpeza das figuras", cleaned_assets++, static_cast<long>(compiled.assets.size()));
        const std::string original = read_project(root, x.source, kMaxAsset);
        limpeza::Cleaned cleaned = limpeza::clean(x.name, original);
        Json j = Json::object();
        j.set("arquivo", deliverable(o) + x.name).set("origem", x.source).set("sha256_origem", sha256(original));
        j.set("sha256", sha256(cleaned.bytes)).set("verificavel", cleaned.verifiable);
        j.set("leitor", cleaned.verifiable ? std::string(limpeza::reader(cleaned.format)) : "nenhum");
        Json removed = Json::array();
        for (const std::string& r : cleaned.removed) removed.push(Json(r));
        j.set("retirado", std::move(removed));
        if (!cleaned.verifiable)
            j.set("decisao", Json::object()
                                 .set("texto", "publicar sem limpeza verificada")
                                 .set("por", c.workspace.setting("author"))
                                 .set("em", iso_now()));
        made.cleaning.push(std::move(j));
        keep(x.name, std::move(cleaned.bytes));
        if (latex && files::extension(x.name) == ".svg") {
            const std::string pdf = latex_figure(x.name);
            const auto out = process::capture(
                {process::which("rsvg-convert"), "-f", "pdf", "-o", files::join(base, pdf), files::join(base, x.name)});
            if (!out.ok()) throw Error("rsvg-convert não converteu " + x.name + ": " + text::trim(out.err) + ".");
            std::string bytes = files::read(files::join(base, pdf), kMaxAsset);
            ::chmod(files::join(base, pdf).c_str(), 0400);
            made.files.emplace_back(deliverable(o) + pdf, std::move(bytes));
        }
    }
    const std::string main = p.slug + "." + (format == "pdf" ? "tex" : format);
    c.step("escrita em " + std::string(format == "pdf" ? "LaTeX" : format));
    keep(main, render(c.workspace, project, p, compiled, format == "pdf" ? "tex" : format, o.anonymous));
    if (latex && !compiled.references.empty()) {
        std::string bib;
        for (const bib::Record& r : bib::list(c.workspace, project))
            if (std::find(compiled.references.begin(), compiled.references.end(), r.key) != compiled.references.end())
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
        files::make_directories(files::join(base, ".compilacao"));
        c.step(latexmk.empty() ? "compilação pelo pdflatex" : "compilação pelo latexmk");
        for (int pass = 0; pass < (latexmk.empty() ? 2 : 1); ++pass) {
            const auto out = process::capture(run, {}, {}, 1 << 20, base);
            if (!out.ok()) {
                std::string reason;
                for (const std::string& line : text::lines(out.out))
                    if (text::starts_with(line, "!")) {
                        reason = text::trim(line.substr(1));
                        break;
                    }
                throw Error("O LaTeX não compilou " + main + (reason.empty() ? "." : ": " + reason + "."));
            }
        }
        const std::string pdf = files::join(base, ".compilacao/" + p.slug + ".pdf");
        std::string bytes = files::read(pdf, kMaxAsset);
        if (bytes.empty()) throw Error("O LaTeX terminou sem produzir " + p.slug + ".pdf.");
        files::remove_tree(files::join(base, ".compilacao"));
        keep(p.slug + ".pdf", std::move(bytes));
    }
    return made;
}

Json files_json(const std::vector<std::pair<std::string, std::string>>& written) {
    Json list = Json::array();
    for (const auto& [name, content] : written)
        list.push(Json::object()
                      .set("arquivo", name)
                      .set("bytes", static_cast<long long>(content.size()))
                      .set("sha256", sha256(content)));
    return list;
}

void check_publishable(const Package& p, const std::string& format, const Compiled& compiled, const Options& o) {
    if (p.stage == Stage::Private)
        throw Error(p.slug + " está privado. Promova-o para revisão primeiro: praesentatio promove " + p.slug + ".");
    if (format != "md" && format != "tex" && format != "pdf" && format != "html")
        throw Error("Formato de publicação: md, tex, pdf ou html.");
    if (compiled.critical())
        throw Error("Publicação bloqueada: " + findings_count(compiled) + ". Consulte praesentatio audita " + p.slug +
                    ".");
    if (compiled.decisions() && !o.accept_unverified) {
        std::vector<std::string> names;
        for (const Finding& f : compiled.findings)
            if (f.decision) names.push_back(f.path);
        throw Error("Publicação à espera de decisão: o Studium não confere os metadados de " + text::join(names, ", ") +
                    ". Se conferiu, prepare com --aceitar-sem-limpeza; a decisão fica no manifesto.");
    }
    const bool latex = format == "tex" || format == "pdf";
    const bool svg = std::any_of(compiled.assets.begin(), compiled.assets.end(),
                                 [](const Asset& x) { return files::extension(x.name) == ".svg"; });
    if (latex && svg && process::which("rsvg-convert").empty())
        throw Error(
            "Figuras SVG em LaTeX precisam do rsvg-convert (pacote librsvg2-bin). Publique em md ou html, ou instale-o.");
    if (format == "pdf" && !has_tex())
        throw Error("PDF precisa do latexmk ou do pdflatex (TeX Live). Publique em tex, md ou html, ou instale-os.");
}

// The state each text of the Scriptorium in the package declares, as it was at the preview (PRE-009).
Json text_states(const std::string& root, const Package& p) {
    Json out = Json::object();
    for (const Item& x : p.items) {
        const std::string file = x.target.substr(0, x.target.find("::"));
        if (!text::starts_with(file, "Scriptorium/")) continue;
        try {
            const auto h = genres::read_header(files::read(files::join(root, file)));
            out.set(file, std::string(genres::state_key(genres::state_of(h))));
        } catch (const std::exception&) {}
    }
    return out;
}

// The preview (PRE-004): the files as they would go out and the manifest of what they came from, replacing the
// previous preview of the package. Nothing is published, and the history does not keep it.
Result prepare(Context& c, Package p, std::string format, Options o) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    if (format.empty()) format = default_format(p);
    c.step("composição e auditoria do pacote");
    const Compiled audited = compile(c.workspace, project, p);
    check_publishable(p, format, audited, o);
    const Compiled compiled = o.anonymous ? anonymized(audited) : audited;
    const std::string folder = preview_folder(p.slug), target = files::join(root, folder);
    files::make_directories(files::parent(target));
    const files::Temporary staging(files::parent(target));
    const std::string work = staging.path();
    const Made made = make_files(c, p, compiled, format, work, o);
    std::vector<Finding> found = compiled.findings;
    std::vector<Finding> ids;
    if (o.anonymous) {
        ids = identifiers(c.workspace, project, compiled, made.files);  // the files as they are written
        for (const Finding& f : ids)
            if (f.critical) throw Error("Prévia anônima bloqueada: " + f.detail);
        found.insert(found.end(), ids.begin(), ids.end());
    }
    Json m = Json::object();
    m.set("titulo", compiled.title).set("pacote", p.slug).set("projeto", project).set("destino", p.destination);
    m.set("formato", format).set("preparado_em", iso_now()).set("studium", std::string(kVersion));
    m.set("anonimo", o.anonymous);
    m.set("itens", items_json(p.items));
    Json audit = Json::object();
    audit.set("criticos", 0).set("decisoes", audited.decisions()).set("avisos", audited.warnings());
    Json warnings = Json::array();
    for (const Finding& f : found)
        warnings.push(Json(f.category + ": " + f.detail +
                           (f.path.empty() ? "" : " (" + f.path + (f.line ? ":" + std::to_string(f.line) : "") + ")")));
    audit.set("achados", std::move(warnings));
    m.set("auditoria", std::move(audit));
    m.set("arquivos", files_json(made.files));
    m.set("limpeza", made.cleaning);
    m.set("fontes", sources_of(c.workspace, project, p, compiled));
    m.set("estados", text_states(root, p));
    files::write_atomic(files::join(work, "manifesto.json"), m.dump(2) + "\n", 0400);
    // The previous preview goes, the new one takes its place.
    if (files::exists(target)) files::remove_tree(target);
    files::rename_new(work, target);
    try {
        History h(root);
        if (h.active())
            h.leave_out("/" + std::string(kFolder) + "/previas/",
                        "Prévias da Praesentatio: refeitas a cada preparo, nunca publicadas",
                        "Praesentatio: prévias fora do histórico", c.workspace.setting("author"));
    } catch (const Error&) {}
    long long bytes = 0;
    int cleaned = 0;
    for (const auto& [name, content] : made.files) bytes += static_cast<long long>(content.size());
    for (const Json& x : made.cleaning.items()) cleaned += !x.find("retirado")->items().empty();
    Result r;
    if (o.anonymous) {
        r.heads = {"Arquivo", "Linha", "Possível identificador"};
        for (const Finding& f : ids) r.rows.push_back({f.path, f.line ? std::to_string(f.line) : "", f.detail});
    }
    r.message =
        std::string(o.anonymous ? "Prévia anônima em " : "Prévia em ") + folder + ": " +
        text::count(static_cast<long>(made.files.size()), "arquivo", "arquivos") + ", " + std::to_string(bytes) +
        " bytes, de " + text::count(static_cast<long>(m.find("fontes")->items().size()), "fonte", "fontes") +
        (cleaned ? "; metadados retirados de " + text::count(cleaned, "figura", "figuras") : "") +
        (audited.warnings() ? "; " + findings_count(audited) + " a conferir" : "") +
        (o.anonymous
             ? "; " +
                   text::count(static_cast<long>(ids.size()), "possível identificador", "possíveis identificadores") +
                   " para conferir à mão. Nenhum anonimato é absoluto: o texto e o assunto ainda podem "
                   "dizer quem escreveu"
             : "") +
        ". Confira e publique com: praesentatio publica " + p.slug + " --confirmar.";
    if (r.rows.empty()) r.heads.clear();
    r.json = m;
    return r;
}

// Publication of the approved preview (PRE-004): its bytes, checked, never the files made again. Any change of a
// source, of the preview or of what the package would give now asks for a new preview.
Result publish(Context& c, Package p, std::string format, bool confirmed, Options o) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    if (format.empty()) format = default_format(p);
    if (!confirmed) return prepare(c, p, format, o);
    const std::string preview = files::join(root, preview_folder(p.slug));
    const files::Loaded mf = files::load(files::join(preview, "manifesto.json"), 4u << 20);
    if (!mf.ok())
        throw Error("Não há prévia de " + p.slug + ". Prepare-a e confira: praesentatio prepara " + p.slug + ".");
    const Json approved = Json::parse(mf.bytes);
    if (approved.str("formato") != format)
        throw Error("A prévia é em " + approved.str("formato") + ", não em " + format + ". Prepare de novo em " +
                    format + ".");
    // The way the preview was made is the way it goes out.
    o.anonymous = approved.flag("anonimo");
    o.accept_unverified = false;
    if (const Json* list = approved.find("limpeza"))
        for (const Json& x : list->items()) o.accept_unverified = o.accept_unverified || x.find("decisao");
    // 1. The preview is as it was made.
    std::vector<std::pair<std::string, std::string>> files_out;
    for (const Json& f : approved.find("arquivos")->items()) {
        const std::string name = f.str("arquivo");
        if (name.find("..") != std::string::npos || name.empty() || name.front() == '/')
            throw Error("Manifesto da prévia inválido.");
        const files::Loaded l = files::load(files::join(preview, name), kMaxAsset);
        if (!l.ok() || sha256(l.bytes) != f.str("sha256"))
            throw Error("A prévia foi alterada (" + name + "). Prepare de novo: praesentatio prepara " + p.slug + ".");
        files_out.emplace_back(name, l.bytes);
    }
    // 2. The sources are as they were.
    for (const Json& f : approved.find("fontes")->items()) {
        const files::Loaded l = files::load(files::join(root, f.str("arquivo")), kMaxAsset);
        if ((l.ok() ? sha256(l.bytes) : std::string("ausente")) != f.str("sha256"))
            throw Error(f.str("arquivo") + " mudou desde a prévia. Prepare de novo e confira: praesentatio prepara " +
                        p.slug + ".");
    }
    // 3. What the package gives now is what was approved: the audit again, and the bytes again.
    c.step("composição e auditoria do pacote");
    const Compiled audited = compile(c.workspace, project, p);
    check_publishable(p, format, audited, o);
    const Compiled compiled = o.anonymous ? anonymized(audited) : audited;
    const std::string again = render(c.workspace, project, p, compiled, format == "pdf" ? "tex" : format, o.anonymous);
    const std::string main = deliverable(o) + p.slug + "." + (format == "pdf" ? "tex" : format);
    for (const auto& [name, content] : files_out)
        if (name == main && content != again)
            throw Error("O que o pacote daria agora difere da prévia aprovada. Prepare de novo: praesentatio prepara " +
                        p.slug + ".");

    const Date today = Moment::now().date;
    std::string folder = std::string(kPublished) + "/" + today.iso() + "-" + p.slug;
    for (int n = 2; files::exists(files::join(root, folder)); ++n)
        folder = std::string(kPublished) + "/" + today.iso() + "-" + p.slug + "-" + std::to_string(n);
    const std::string target = files::join(root, folder);
    files::make_directories(files::parent(target));
    const files::Temporary staging(files::parent(target));
    const std::string work = staging.path();
    for (const auto& [name, content] : files_out) {
        files::make_directories(files::parent(files::join(work, name)));
        files::write_atomic(files::join(work, name), content, 0400);
        // What is in the publication is checked byte by byte against what was approved.
        if (sha256(files::read(files::join(work, name), kMaxAsset)) != sha256(content))
            throw Error("A cópia de " + name + " não conferiu; nada foi publicado.");
    }
    Json m = approved;
    m.set("data", iso_now());
    m.set("aprovado", Json::object()
                          .set("previa", approved.str("preparado_em"))
                          .set("manifesto_sha256", sha256(mf.bytes))
                          .set("autoria", c.workspace.setting("author")));
    files::write_atomic(files::join(work, "manifesto.json"), m.dump(2) + "\n", 0400);
    try {
        files::rename_new(work, target);
    } catch (const Error&) {
        if (files::exists(target))
            throw Error("Já existe " + folder + ": outra publicação foi feita ao mesmo tempo. Nada foi substituído.");
        throw;
    }
    files::remove_tree(preview);  // used: the publication is what stays

    const Json manifest = read_manifest(root, p.slug);
    p.stage = Stage::Published;
    const std::string file = deliverable(o) + p.slug + "." + format;
    p.publications.push_back({today.iso(), folder, format, file});
    write_manifest(root, p, manifest, "publicado em " + folder);
    Agenda agenda(root);
    agenda.load();
    for (const Entry& e : agenda.entries())
        if (e.path == p.path && !e.done && std::find(e.tags.begin(), e.tags.end(), "praesentatio") != e.tags.end()) {
            agenda.toggle_done(e);
            break;
        }
    std::vector<std::string> paths = {p.path, manifest_path(p.slug), folder + "/manifesto.json"};
    for (const auto& [name, content] : files_out) paths.push_back(folder + "/" + name);
    record_change(c, "Praesentatio: " + p.slug + " publicado em " + format + (o.anonymous ? ", anônimo" : ""), paths);
    return changed("Publicado: " + folder + "/" + file + ", byte a byte o que a prévia mostrou." +
                   (o.anonymous ? " Envie só o que está em " + folder +
                                      "/envio: o manifesto ao lado nomeia a autoria e o projeto e fica com você."
                                : " Os arquivos ficam somente para leitura."));
}

Options options_of(const Package& p, const Arguments& a) {
    Options o;
    o.anonymous = a.has("anonimo") || p.anonymous;
    o.accept_unverified = a.has("aceitar-sem-limpeza");
    return o;
}

Result publish_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    std::string format = text::plain(a.get("formato"));
    if (format == "markdown") format = "md";
    if (format == "latex") format = "tex";
    const Package p = get(root, a.word(0));
    return publish(c, p, format, a.has("confirmar"), options_of(p, a));
}

// A factual report of what changed since a publication of the package (PRE-009): its items, its sources, the text
// it would carry, the runs of its experiments, the milestones, the state of its texts, its notes. Only what the
// package itself takes: nothing of the project that it does not include, and no judgment of any of it.
Result changes_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Package p = get(root, a.word(0));
    if (p.publications.empty()) throw Error(p.slug + " ainda não foi publicado: o relatório parte de uma publicação.");
    const Publication* base = &p.publications.back();
    if (a.has("desde")) {
        base = nullptr;
        for (const Publication& x : p.publications)
            if (files::name(x.folder) == a.get("desde") || text::ends_with(x.folder, a.get("desde"))) base = &x;
        if (!base) throw Error("Publicação não encontrada: " + a.get("desde") + ".");
    }
    const Json then = Json::parse(files::read(files::join(root, base->folder + "/manifesto.json"), 4u << 20));
    const std::string since = then.str("data").substr(0, 10);
    std::set<std::string> wanted;
    for (const std::string& x :
         text::split(a.get("inclui", "itens,fontes,texto,experimentos,marcos,manuscritos,notas"), ','))
        wanted.insert(text::plain(text::trim(x)));
    const Compiled compiled = compile(c.workspace, project, p);
    Result r;
    r.heads = {"Parte", "Mudança", "O quê"};
    const auto row = [&](const char* part, const std::string& change, const std::string& what) {
        r.rows.push_back({part, change, what});
    };
    // Items: entered and left.
    std::set<std::string> before, now;
    for (const Json& x : then.find("itens")->items()) before.insert(x.str("alvo"));
    for (const Item& x : p.items) now.insert(x.target);
    if (wanted.count("itens")) {
        for (const std::string& x : now)
            if (!before.count(x)) row("itens", "entrou", x);
        for (const std::string& x : before)
            if (!now.count(x)) row("itens", "saiu", x);
    }
    // Sources: what changed since, by its fingerprint.
    std::map<std::string, std::string> old_sources;
    if (const Json* f = then.find("fontes"))
        for (const Json& x : f->items()) old_sources[x.str("arquivo")] = x.str("sha256");
    const Json current = sources_of(c.workspace, project, p, compiled);
    if (wanted.count("fontes"))
        for (const Json& x : current.items()) {
            if (x.str("arquivo") == p.path || x.str("arquivo") == manifest_path(p.slug)) continue;
            const auto it = old_sources.find(x.str("arquivo"));
            if (it == old_sources.end())
                row("fontes", "nova", x.str("arquivo"));
            else if (it->second != x.str("sha256"))
                row("fontes", x.str("sha256") == "ausente" ? "não existe mais" : "mudou", x.str("arquivo"));
        }
    // The text it would carry now, against the one published.
    if (wanted.count("texto")) {
        const std::string format = base->format == "pdf" ? "tex" : base->format;
        const std::string main = base->file.substr(0, base->file.rfind('.')) + "." + format;
        const files::Loaded published = files::load(files::join(root, base->folder + "/" + main));
        if (published.ok()) {
            const bool anonymous = then.flag("anonimo");
            const std::string again =
                render(c.workspace, project, p, anonymous ? anonymized(compiled) : compiled, format, anonymous);
            const auto lines = diff::lines(published.bytes, again);
            int plus = 0, minus = 0;
            for (const diff::Line& l : lines) {
                plus += l.op == '+';
                minus += l.op == '-';
            }
            if (plus || minus) {
                row("texto", std::to_string(plus) + " linhas entram, " + std::to_string(minus) + " saem", main);
                r.text = diff::unified(lines, 2);
            }
        }
    }
    // The runs of the experiments the package takes, since then: each with how it ended.
    std::set<std::string> experiments;
    for (const Item& x : p.items) {
        const std::string prefix = "Investigatio/experimentos/";
        if (text::starts_with(x.target, prefix))
            experiments.insert(
                text::upper(x.target.substr(prefix.size(), x.target.find('/', prefix.size()) - prefix.size())));
    }
    if (wanted.count("experimentos"))
        for (const investigatio::Experiment& e : investigatio::experiments(c.workspace, project))
            if (experiments.count(text::upper(e.id)))
                for (const investigatio::Manifest& m : investigatio::run_manifests(c.workspace, project, e))
                    if (m.started.substr(0, 10) >= since)
                        row("experimentos", m.state, e.id + ", " + m.run + " em " + m.started.substr(0, 10));
    // Milestones reached since then.
    if (wanted.count("marcos")) {
        Agenda agenda(root);
        agenda.load();
        for (const Entry& e : agenda.entries())
            if ((e.kind == EntryKind::Milestone || e.kind == EntryKind::Delivery) && e.done && e.closed &&
                e.closed->iso() >= since)
                row("marcos", "concluído em " + e.closed->br(), e.title);
    }
    // The state of the texts it takes, as they declare it now, and the notes it takes that changed.
    for (const Item& x : p.items) {
        const std::string file = x.target.substr(0, x.target.find("::"));
        if (wanted.count("manuscritos") && text::starts_with(file, "Scriptorium/")) {
            try {
                const auto h = genres::read_header(files::read(files::join(root, file)));
                const genres::State now_state = genres::state_of(h);
                const Json* states = then.find("estados");
                const std::string was = states ? states->str(file) : std::string();
                const auto label = [](std::string_view key) {
                    return std::string(genres::state_label(genres::parse_state(key).value_or(genres::State::Draft)));
                };
                if (was.empty())
                    row("manuscritos", "agora " + std::string(genres::state_label(now_state)), file);
                else if (was != genres::state_key(now_state))
                    row("manuscritos", "de " + label(was) + " para " + std::string(genres::state_label(now_state)),
                        file);
            } catch (const std::exception&) {}
        }
        if (wanted.count("notas") && text::starts_with(file, "Notae/")) {
            const auto it = old_sources.find(file);
            for (const Json& y : current.items())
                if (y.str("arquivo") == file && it != old_sources.end() && it->second != y.str("sha256"))
                    row("notas", "mudou", file);
        }
    }
    const std::string context = text::trim(a.get("contexto"));
    r.message = std::to_string(r.rows.size()) + " mudanças em " + p.slug + " desde " + files::name(base->folder) +
                ". Fatos das versões, das execuções e da agenda; o relatório não julga nenhum deles.";
    if (r.rows.empty()) {
        r.heads.clear();
        r.message = "Nada mudou em " + p.slug + " desde " + files::name(base->folder) + ".";
    }
    if (a.has("grava")) {
        std::string out = "# Mudanças em " + p.title + "\n\nDesde " + files::name(base->folder) + ", publicado em " +
                          since + ".\n\n## Contexto\n\n" +
                          (context.empty() ? "(escreva aqui o que estas mudanças querem dizer)" : context) + "\n";
        std::string part;
        for (const auto& x : r.rows) {
            if (x[0] != part) out += "\n## " + (part = x[0]) + "\n\n";
            out += "- " + x[1] + ": " + x[2] + "\n";
        }
        if (!r.text.empty()) out += "\n## Diferença do texto\n\n```diff\n" + r.text + "```\n";
        const std::string rel =
            std::string(kFolder) + "/relatorios/" + Moment::now().date.iso() + "-" + p.slug + "-mudancas.md";
        files::make_directories(files::parent(files::join(root, rel)));
        files::write_atomic(files::join(root, rel), out);
        record_change(c, "Praesentatio: relatório de mudanças de " + p.slug, {rel});
        r.changed = true;
        r.message += " Gravado em " + rel + ": escreva o contexto ali e escolha o que compartilhar.";
    }
    return r;
}

// Each publication against its manifest (PRE-005): a file changed, missing or added outside the Studium is said.
Result verify_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c), base = files::join(root, std::string(kPublished));
    const std::string only = a.word(0).empty() ? "" : get(root, a.word(0)).slug;
    Result r;
    r.heads = {"Publicação", "Arquivos", "Situação"};
    r.json = Json::array();
    int bad = 0;
    std::vector<files::Entry> folders = files::is_directory(base) ? files::list(base) : std::vector<files::Entry>{};
    std::sort(folders.begin(), folders.end(),
              [](const files::Entry& x, const files::Entry& y) { return x.name < y.name; });
    for (const files::Entry& e : folders) {
        if (!e.directory || e.link) continue;
        const std::string dir = files::join(base, e.name);
        const files::Loaded l = files::load(files::join(dir, "manifesto.json"), 4u << 20);
        Json m;
        try {
            if (!l.ok()) throw Error("ilegível");
            m = Json::parse(l.bytes);
        } catch (const std::exception&) {
            if (only.empty()) {
                r.rows.push_back({e.name, "", "manifesto ilegível"});
                ++bad;
            }
            continue;
        }
        if (!only.empty() && m.str("pacote") != only) continue;
        std::vector<std::string> problems;
        std::set<std::string> listed = {"manifesto.json"};
        int count = 0;
        if (const Json* list = m.find("arquivos"))
            for (const Json& f : list->items()) {
                ++count;
                const std::string name = f.str("arquivo");
                listed.insert(name);
                const files::Loaded x = files::load(files::join(dir, name), kMaxAsset);
                if (!x.ok())
                    problems.push_back("falta " + name);
                else if (sha256(x.bytes) != f.str("sha256"))
                    problems.push_back("alterado " + name);
            }
        const std::function<void(const std::string&, const std::string&)> walk = [&](const std::string& d,
                                                                                     const std::string& prefix) {
            for (const files::Entry& f : files::list(d)) {
                const std::string name = prefix.empty() ? f.name : prefix + "/" + f.name;
                if (f.directory && !f.link)
                    walk(files::join(d, f.name), name);
                else if (!listed.count(name))
                    problems.push_back("a mais " + name);
            }
        };
        walk(dir, "");
        bad += !problems.empty();
        r.rows.push_back({e.name, std::to_string(count), problems.empty() ? "íntegra" : text::join(problems, "; ")});
        r.json.push(Json::object()
                        .set("publicacao", e.name)
                        .set("arquivos", count)
                        .set("problemas", static_cast<long long>(problems.size())));
    }
    r.status = bad ? 1 : 0;
    r.findings = bad != 0;
    if (r.rows.empty()) {
        r.heads.clear();
        r.message = "Nenhuma publicação.";
    } else
        r.message =
            bad ? text::count(bad, "publicação não confere", "publicações não conferem") +
                      " com o manifesto. O Studium não corrige uma publicação: publique de novo, ou restaure a cópia."
                : "Todas conferem com o manifesto, arquivo por arquivo. Somente leitura ajuda; não é proteção criptográfica.";
    return r;
}

// Two editions of a package side by side (PRE-005): the items, the files by their fingerprints, and the text.
Result compare_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    const Package p = get(root, a.word(0));
    if (p.publications.size() < 2 && (a.word(1).empty() || a.word(2).empty()))
        throw Error(p.slug + " tem " +
                    text::count(static_cast<long>(p.publications.size()), "publicação", "publicações") +
                    "; a comparação pede duas.");
    const auto pick = [&](const std::string& typed, size_t fallback) -> const Publication& {
        if (typed.empty()) return p.publications[fallback];
        for (const Publication& x : p.publications)
            if (text::ends_with(x.folder, typed) || files::name(x.folder) == typed) return x;
        throw Error("Publicação não encontrada: " + typed + ".");
    };
    const Publication& older = pick(a.word(1), p.publications.size() - 2);
    const Publication& newer = pick(a.word(2), p.publications.size() - 1);
    const auto manifest = [&](const Publication& x) {
        return Json::parse(files::read(files::join(root, x.folder + "/manifesto.json"), 4u << 20));
    };
    const Json ma = manifest(older), mb = manifest(newer);
    Result r;
    r.heads = {"Mudança", "Tipo", "O quê"};
    const auto set_of = [](const Json& m, const char* field, const char* key) {
        std::map<std::string, std::string> out;
        if (const Json* list = m.find(field))
            for (const Json& x : list->items()) out[x.str(key)] = x.dump();
        return out;
    };
    const auto items_a = set_of(ma, "itens", "alvo"), items_b = set_of(mb, "itens", "alvo");
    for (const auto& [k, v] : items_b)
        if (!items_a.count(k)) r.rows.push_back({"entrou", "item", k});
    for (const auto& [k, v] : items_a)
        if (!items_b.count(k)) r.rows.push_back({"saiu", "item", k});
    std::map<std::string, std::string> fa, fb;
    for (const Json& x : ma.find("arquivos")->items()) fa[x.str("arquivo")] = x.str("sha256");
    for (const Json& x : mb.find("arquivos")->items()) fb[x.str("arquivo")] = x.str("sha256");
    for (const auto& [k, v] : fb)
        if (!fa.count(k))
            r.rows.push_back({"entrou", "arquivo", k});
        else if (fa[k] != v)
            r.rows.push_back({"mudou", "arquivo", k});
    for (const auto& [k, v] : fa)
        if (!fb.count(k)) r.rows.push_back({"saiu", "arquivo", k});
    // The text itself, line by line, when both are text.
    const auto main = [&](const Publication& x) {
        return files::join(root, x.folder + "/" + p.slug + "." + (x.format == "pdf" ? "tex" : x.format));
    };
    const files::Loaded ta = files::load(main(older)), tb = files::load(main(newer));
    if (ta.ok() && tb.ok()) {
        const auto lines = diff::lines(ta.bytes, tb.bytes);
        r.text = "--- " + older.folder + "\n+++ " + newer.folder + "\n" + diff::unified(lines, 2);
    }
    r.message = r.rows.empty() ? "As duas edições são iguais."
                               : text::count(static_cast<long>(r.rows.size()), "diferença", "diferenças") + " entre " +
                                     files::name(older.folder) + " e " + files::name(newer.folder) +
                                     "; a anterior continua como era.";
    return r;
}

Result prepare_command(Context& c, const Arguments& a) {
    const std::string root = root_of(c);
    std::string format = text::plain(a.get("formato"));
    if (format == "markdown") format = "md";
    if (format == "latex") format = "tex";
    const Package p = get(root, a.word(0));
    return prepare(c, p, format, options_of(p, a));
}

Result promote_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    Package p = get(root, a.word(0));
    if (p.stage == Stage::Published)
        throw Error(p.slug + " já está publicado. Para uma nova edição: praesentatio reabre " + p.slug + ".");
    if (p.stage == Stage::Review) return publish(c, p, a.get("formato"), a.has("confirmar"), options_of(p, a));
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

std::string preview_format(const std::string& root, std::string_view slug) {
    const files::Loaded l = files::load(
        files::join(root, std::string(kFolder) + "/previas/" + std::string(slug) + "/manifesto.json"), 4u << 20);
    if (!l.ok()) return "";
    try {
        return Json::parse(l.bytes).str("formato");
    } catch (const std::exception&) {
        return "";
    }
}

std::vector<Command> commands() {
    const Option json{"json", "", "", "saída em JSON"};
    std::vector<Command> all = {
        {"praesentatio novo",
         "praesentatio nova",
         "<título>",
         "Cria um pacote de comunicação: uma pauta Org e o seu manifesto",
         {{"destino", "", "<destino>", "orientador, reuniao, relatorio ou portfolio"},
          {"formato", "", "<formato>", "markdown, latex-relatorio, slides-beamer ou html-estatico"},
          {"modelo", "", "<modelo>", "pauta de um modelo: praesentatio modelos"},
          {"data", "", "<data>", "data prevista; entra na agenda"},
          {"anonimo", "", "", "toda prévia do pacote sai anônima, para avaliação cega"},
          {"perfil", "", "<perfil>", "perfil de destinatário: praesentatio destinatarios"}},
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
         {json, {"anonimo", "", "", "inclui o que pode identificar a autoria numa edição anônima"}},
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
         "Promove o pacote, com a auditoria limpa: de privado a revisão; de revisão, prepara a prévia, que --confirmar publica",
         {{"formato", "", "<formato>", "md, tex, pdf ou html, na publicação"},
          {"confirmar", "", "", "de revisão a publicado: publica a prévia conferida"},
          {"anonimo", "", "", "para avaliação cega: sem autoria, com a lista de possíveis identificadores"},
          {"aceitar-sem-limpeza", "", "", "publica figuras cujos metadados o Studium não confere; fica no manifesto"}},
         Scope::Everywhere,
         promote_command,
         {.background = [](const Arguments& a) { return a.get("formato") != "md" && a.get("formato") != "html"; },
          .summary = true}},
        {"praesentatio reabre",
         "",
         "<pacote>",
         "Devolve o pacote a privado, para uma nova edição",
         {},
         Scope::Everywhere,
         reopen_command},
        {"praesentatio mudancas",
         "",
         "<pacote>",
         "Relatório factual do que mudou no pacote desde a última publicação, ou desde a indicada",
         {{"desde", "", "<publicação>", "a publicação de partida; a última por padrão"},
          {"inclui", "", "<partes>", "itens, fontes, texto, experimentos, marcos, manuscritos, notas"},
          {"contexto", "", "<texto>", "o que a pessoa quer dizer sobre as mudanças"},
          {"grava", "", "", "grava em Praesentatio/relatorios, para editar e compartilhar"}},
         Scope::Everywhere,
         changes_command},
        {"praesentatio destinatarios",
         "",
         "",
         "Lista os perfis de destinatário: orientação, banca, coautoria, relatório técnico, avaliação anônima, "
         "instituição e os seus",
         {json},
         Scope::Everywhere,
         recipients_command},
        {"praesentatio perfil",
         "",
         "<pacote> <perfil|nenhum>",
         "Dá ao pacote um perfil de destinatário; as publicações anteriores não mudam",
         {},
         Scope::Everywhere,
         recipient_command},
        {"praesentatio verifica",
         "",
         "[pacote]",
         "Confere cada publicação com o seu manifesto, arquivo por arquivo",
         {},
         Scope::Everywhere,
         verify_command,
         {.summary = true}},
        {"praesentatio compara",
         "",
         "<pacote> [publicação] [outra]",
         "Compara duas edições: itens, arquivos e o texto; as duas últimas por padrão",
         {},
         Scope::Everywhere,
         compare_command,
         {.summary = true}},
        {"praesentatio prepara",
         "praesentatio previa",
         "<pacote>",
         "Prepara a prévia: o que sairia, inteiro, em Praesentatio/previas, com o manifesto das fontes",
         {{"formato", "", "<formato>", "md, tex, pdf ou html; padrão: o formato do pacote"},
          {"anonimo", "", "", "para avaliação cega: sem autoria, com a lista de possíveis identificadores"},
          {"aceitar-sem-limpeza", "", "", "publica figuras cujos metadados o Studium não confere; fica no manifesto"}},
         Scope::Everywhere,
         prepare_command,
         {.background = [](const Arguments& a) { return a.get("formato") != "md" && a.get("formato") != "html"; },
          .summary = true}},
        {"praesentatio publica",
         "praesentatio publicar",
         "<pacote>",
         "Publica a prévia aprovada, byte a byte, em Praesentatio/publicados; sem --confirmar, prepara a prévia",
         {{"formato", "", "<formato>", "md, tex, pdf ou html; padrão: o formato do pacote"},
          {"confirmar", "", "", "publica a prévia conferida"},
          {"anonimo", "", "", "para avaliação cega: sem autoria, com a lista de possíveis identificadores"},
          {"aceitar-sem-limpeza", "", "", "publica figuras cujos metadados o Studium não confere; fica no manifesto"}},
         Scope::Everywhere,
         publish_command,
         {.background = [](const Arguments& a) { return a.get("formato") != "md" && a.get("formato") != "html"; },
          .summary = true}},
        {"praesentatio remove",
         "",
         "<pacote>",
         "Remove a pauta e o manifesto; as publicações ficam",
         {{"confirmar", "", "", "confirma no shell"}},
         Scope::Everywhere,
         remove_command},
    };
    for (Command& x : meeting_commands()) all.push_back(std::move(x));
    return all;
}

}  // namespace studium::praesentatio
