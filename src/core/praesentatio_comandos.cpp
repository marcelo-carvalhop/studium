// The commands of the Praesentatio: what the shell, the interface and the editors call. The composition, the
// audit and the writing are in praesentatio.cpp.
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
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/investigatio.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/genres.hpp"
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
