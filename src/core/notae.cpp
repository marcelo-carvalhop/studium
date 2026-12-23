// Project-local note catalogue. Text bodies remain ordinary editor files.
#include "core/notae.hpp"
#include "core/markup.hpp"
#include "core/bibliotheca.hpp"
#include "base/files.hpp"
#include "base/transaction.hpp"
#include "base/process.hpp"
#include <cstdlib>
#include <charconv>
#include "base/text.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

namespace studium::notae {
namespace {
constexpr std::string_view registry = "Notae/Registros";
constexpr uintmax_t limit = 2 * 1024 * 1024;
std::string metadata(std::string_view id) { return std::string(registry) + "/" + check_id(id) + ".json"; }
std::string safe(const std::string& root, std::string_view path) { return files::safe(root, path); }
std::string project(Context& c) {
    c.project = c.need_project();
    return c.workspace.project_path(c.project);
}
std::string format_for(std::string_view path) {
    auto ext = files::extension(path);
    return ext == ".org"                        ? "org"
           : ext == ".md" || ext == ".markdown" ? "markdown"
           : ext == ".tex"                      ? "latex"
           : ext == ".txt"                      ? "texto"
                                                : "";
}
std::string extension(std::string_view f) {
    if (f == "org") return ".org";
    if (f == "markdown") return ".md";
    if (f == "latex") return ".tex";
    if (f == "texto") return ".txt";
    throw Error("Formato: org, markdown ou latex.");
}
std::string kind(std::string v) {
    v = text::plain(text::trim(v));
    for (const auto& [k, label] : types())
        if (v == k || v == text::plain(label)) return k;
    throw Error("Tipo de nota desconhecido: " + v + ". Consulte notae tipos.");
}
std::string format(std::string v) {
    v = text::plain(text::trim(v));
    if (v == "md") v = "markdown";
    if (v == "tex") v = "latex";
    if (v != "org" && v != "markdown" && v != "latex") throw Error("Formato: org, markdown ou latex.");
    return v;
}
std::string normalize_tags(std::string_view raw) {
    std::set<std::string> seen;
    std::vector<std::string> out;
    for (auto s : text::split(raw, ',')) {
        s = single_line(s, "Etiqueta", 80, true);
        if (!s.empty() && seen.insert(text::plain(s)).second) out.push_back(s);
    }
    if (out.size() > 40) throw Error("Use até 40 etiquetas por nota.");
    return text::join(out, ", ");
}
std::string page_value(std::string_view value) {
    auto p = single_line(value, "Página ou localização", 100, true);
    // Citation locators are inserted into Org/Markdown/TeX citation syntax.
    if (p.find_first_of("[]{}\\%#&$^_~;<>") != std::string::npos)
        throw Error("Localização: use texto simples, sem comandos de marcação.");
    return p;
}
void validate_body_path(const std::string& root, std::string_view path) {
    if (!text::starts_with(path, "Notae/") || format_for(path).empty() ||
        (text::starts_with(path, "Notae/Registros/") || text::starts_with(path, "Notae/Versoes/") ||
         text::starts_with(path, "Notae/Resultados/")))
        throw Error("O arquivo deve estar em Notae e ser Org, Markdown, LaTeX ou texto.");
    (void)safe(root, path);
}
void append(Json& data, std::string action) {
    Json events = Json::array();
    if (auto old = data.find("events")) events = *old;
    if (events.kind() != Json::Kind::Array) throw Error("Histórico da nota inválido.");
    events.push(Json::object().set("date", iso_now()).set("action", std::move(action)));
    data.set("events", events);
}
std::string digest(std::string_view body) {
    auto o = process::capture({"sha256sum"}, {}, body);
    if (!o.ok() || o.out.size() < 64) throw Error("sha256sum indisponível.");
    return o.out.substr(0, 64);
}
std::string file_digest(const std::string& path) {
    auto o = process::capture({"sha256sum", "--", path});
    if (!o.ok() || o.out.size() < 64) throw Error("Não foi possível verificar a integridade da fonte.");
    return o.out.substr(0, 64);
}
std::string read_body(const std::string&, const Note&);
std::string epistemic(std::string v) {
    v = text::plain(text::trim(v));
    for (auto& [id, label] : states())
        if (v == id || v == text::plain(label)) return id;
    throw Error("Estado epistêmico inválido. Consulte notae estados.");
}
Note decode(const std::string& root, const std::string& id, Json data) {
    Note n;
    n.id = check_id(id);
    n.data = std::move(data);
    if (!n.data.is_object() || n.data.str("id") != n.id) throw Error("Registro Notae incompatível: " + id + ".");
    if (n.data.num("schema", 1) > 1)
        throw Error("é de uma versão mais nova do Studium (esquema " + std::to_string(n.data.num("schema")) + ")");
    n.path = n.data.str("path");
    validate_body_path(root, n.path);
    n.title = n.data.str("title");
    n.type = kind(n.data.str("type", "nota"));
    n.format = format_for(n.path);
    n.reference = n.data.str("reference");
    n.tags = n.data.str("tags");
    n.page = n.data.str("page");
    n.created = n.data.str("created");
    n.diary = n.data.str("diary");
    n.archived = n.data.flag("archived");
    auto stat = files::stat(safe(root, n.path));
    n.missing = !stat || !stat->regular || stat->link;
    if (!n.missing) n.modified = stat->modified;
    n.epistemic = epistemic(n.data.str("epistemic", "nao-classificada"));
    if (n.epistemic == "confirmado") {
        try {
            if (n.data.str("confirmed_sha256") != digest(read_body(root, n))) n.epistemic = "em-verificacao";
        } catch (...) {
            n.epistemic = "em-verificacao";
        }
    }
    return n;
}
// A record read for use into `out`, or the reason it cannot be: never an empty record in its place.
std::string try_record(const std::string& root, const std::string& id, Note& out) {
    try {
        const files::Loaded raw = files::load(safe(root, metadata(id)), 16 * 1024 * 1024);
        if (!raw.ok()) return raw.reason();
        out = decode(root, id, Json::parse(raw.bytes));
        return {};
    } catch (const std::exception& e) {
        std::string why = e.what();
        if (!why.empty() && why.back() == '.') why.pop_back();
        return why;
    }
}
std::string unreadable_text(const std::string& id, const std::string& relative, const std::string& why) {
    return "O registro da nota " + id + " (" + relative + ") não pôde ser lido: " + why +
           ". Nada foi alterado; o histórico do projeto guarda as versões anteriores dele: versao lista.";
}
Note read_record(const std::string& root, const std::string& id) {
    Note n;
    if (const std::string why = try_record(root, id, n); !why.empty())
        throw Error(unreadable_text(id, metadata(id), why));
    return n;
}
// Every record of the registry: the readable ones in `result`, each one that is not in `broken`, with the reason.
// A malformed record is never silently ignored nor overwritten, and it does not stop the others.
void scan(const std::string& root, std::vector<Note>& result, std::vector<Note>* broken) {
    auto dir = safe(root, registry);
    for (auto& e : files::list(dir)) {
        if (e.link || !e.regular || files::extension(e.name) != ".json") continue;
        auto id = files::stem(e.name);
        Note read;
        const std::string why = try_record(root, id, read);
        if (why.empty()) {
            result.push_back(std::move(read));
        } else {
            if (!broken) continue;
            Note n;
            try {
                n.id = check_id(id);
            } catch (const Error&) {}  // a name that is no identifier: the record is listed by its file alone
            n.path = std::string(registry) + "/" + e.name;
            n.title = "Registro ilegível: " + id;
            n.problem = why;
            n.missing = true;
            broken->push_back(std::move(n));
        }
    }
}
std::vector<Note> managed(const std::string& root) {
    std::vector<Note> result;
    scan(root, result, nullptr);
    return result;
}
std::string choose_id(const std::string& root, std::string requested, std::string title) {
    if (!requested.empty()) {
        auto id = check_id(requested);
        if (files::exists(safe(root, metadata(id)))) throw Error("Já existe nota com identificador " + id + ".");
        return id;
    }
    auto base = text::slug(title).substr(0, 54);
    if (base.empty() || base.front() == '-') base = "nota";
    for (int i = 1; i < 10000; ++i) {
        auto id = i == 1 ? base : base + "-" + std::to_string(i);
        if (!files::exists(safe(root, metadata(id)))) return id;
    }
    throw Error("Não foi possível gerar identificador de nota.");
}
Json initial(const std::string& id, const std::string& path, const std::string& title, const std::string& type,
             const std::string& ref, const std::string& tags, const std::string& page, const std::string& diary,
             const std::string& author = {}) {
    Json data = Json::object()
                    .set("schema", 1)
                    .set("id", id)
                    .set("path", path)
                    .set("title", title)
                    .set("type", type)
                    .set("reference", ref)
                    .set("tags", tags)
                    .set("page", page)
                    .set("created", iso_now())
                    .set("author", author)  // who created the record: Studium never changes it
                    .set("diary", diary)
                    .set("archived", false)
                    .set("links", Json::array());
    append(data, "Criação do registro");
    return data;
}
void save(const std::string& root, const Note& n, std::string event) {
    auto data = n.data;
    append(data, std::move(event));
    files::write_atomic(safe(root, metadata(n.id)), data.dump() + "\n");
}
Note get_managed(const std::string& root, std::string_view id) {
    auto key = check_id(id);
    auto p = safe(root, metadata(key));
    if (!files::exists(p) && !files::is_link(p)) throw Error("Nota não encontrada: " + key + ". Use notae lista.");
    return read_record(root, key);
}
std::string inferred_reference(std::string_view path) {
    auto parts = text::split(path, '/');
    return parts.size() >= 5 && parts[0] == "Notae" && parts[1] == "Referencias" ? parts[2] : "";
}
std::string inferred_type(std::string_view path) {
    auto parts = text::split(path, '/');
    return parts.size() >= 5 && parts[0] == "Notae" && parts[1] == "Referencias" && parts[3] == "Ensaios" ? "ensaio"
                                                                                                          : "nota";
}
std::string template_body(const std::string& type, const std::string& f) {
    auto section = [&](std::string s) {
        return f == "org" ? "* " + s + "\n\n" : f == "markdown" ? "## " + s + "\n\n" : "\\subsection{" + s + "}\n\n";
    };
    if (type == "citacao") {
        return f == "org"        ? "#+begin_quote\n\n#+end_quote\n"
               : f == "markdown" ? "> \n"
                                 : "\\begin{quote}\n\n\\end{quote}\n";
    }
    if (type == "tabela") {
        return f == "org"        ? "| Coluna | Coluna |\n|--------+--------|\n|        |        |\n"
               : f == "markdown" ? "| Coluna | Coluna |\n| --- | --- |\n|  |  |\n"
                                 : "\\begin{tabular}{ll}\nColuna & Coluna \\\\ \n & \\\\ \n\\end{tabular}\n";
    }
    if (type == "formula") return f == "markdown" ? "$$\n\n$$\n" : "\\[\n\n\\]\n";
    if (type == "codigo")
        return f == "org"        ? "#+begin_src\n\n#+end_src\n"
               : f == "markdown" ? "```\n\n```\n"
                                 : "\\begin{verbatim}\n\n\\end{verbatim}\n";
    if (type == "ensaio")
        return section("Tese") + section("Argumentação") + section("Evidências e discussão") + section("Conclusão");
    if (type == "tecnica") return section("Contexto") + section("Procedimento") + section("Observações");
    if (type == "traducao") return section("Original") + section("Tradução") + section("Observações");
    if (type == "diario")
        return section("Atividades") + section("Observações") + section("Questões") + section("Próximos passos");
    if (type == "fichamento") return section("Síntese") + section("Evidências") + section("Análise crítica");
    if (type == "tarefa") return section("Contexto") + section("Ações");
    return "\n";
}
std::string validate_ref(Context& c, std::string ref) {
    if (ref.empty()) return ref;
    auto r = bib::get(c.workspace, c.project, ref);
    // Only IDs safe to use in filenames and citation syntax are supported.
    (void)bib::directory(ref);
    if (r.legacy) throw Error("Incorpore a referência legada na Bibliotheca antes de vinculá-la.");
    return ref;
}
void validate_citation(const std::string& t, const std::string& ref) {
    if (t == "citacao" && ref.empty()) throw Error("Uma citação exige --referencia com a chave bibliográfica.");
}
std::string agenda_link(const std::string& root, const Note& n) {
    const auto relative = files::relative(safe(root, "Agenda"), safe(root, n.path));
    if (relative.find_first_of("[]\r\n") != std::string::npos) throw Error("Caminho incompatível com vínculo Org.");
    return "[[file:" + relative + "][Notae: " + n.id + "]]";
}
Result done(const Note& n, std::string msg, const std::string& project_id, bool open = false) {
    Result r;
    r.message = std::move(msg);
    r.changed = true;
    r.json = Json::object().set("id", n.id).set("path", n.path).set("type", n.type);
    if (open) r.open = project_id + "/nota-ficha/" + n.id;
    return r;
}
Result create(Context& c, const Arguments& a, std::string diary = {}) {
    auto root = project(c);
    auto title = single_line(a.rest(), "Título", 160);
    auto t = kind(a.get("tipo", "nota")), f = format(a.get("formato", "org"));
    auto ref = validate_ref(c, a.get("referencia")), tags = normalize_tags(a.get("etiquetas")),
         page = page_value(a.get("pagina"));
    validate_citation(t, ref);
    // Validate all inputs before creating a body.
    Agenda agenda(root);
    std::optional<Entry> entry;
    if (a.has("agenda")) {
        agenda.load();
        auto e = agenda.find(a.get("agenda"));
        if (!e) throw Error("Entrada da agenda não encontrada.");
        entry = *e;
    }
    auto id = choose_id(root, a.get("id"), title);
    std::string dir = diary.empty() ? "Notae/Acervo" : "Notae/Diario";
    if (!ref.empty()) dir = "Notae/Referencias/" + ref + (t == "ensaio" ? "/Ensaios" : "/Notas");
    auto path = dir + "/" + id + extension(f);
    auto data = initial(id, path, title, t, ref, tags, page, diary, c.workspace.setting("author"));
    if (t == "indice") {
        auto filter = a.get("filtro");
        if (filter.empty()) throw Error("Índice vivo exige --filtro.");
        auto parsed = parse_filter(filter);
        if (parsed.has("agenda") || parsed.has("arquivadas") || parsed.has("legadas"))
            throw Error("Índice vivo reúne notas gerenciadas ativas; não aceita filtro de agenda.");
        data.set("filter", filter);
    }
    if (t == "decisao") {
        auto choice = a.get("escolha"), reason = single_line(a.get("motivo"), "Motivo", 1000);
        if (choice != "adotar" && choice != "descartar" && choice != "revisar")
            throw Error("Escolha: adotar, descartar ou revisar.");
        auto evidence = a.get("evidencia");
        if (!evidence.empty()) (void)get_managed(root, evidence);
        data.set("decision", Json::object().set("choice", choice).set("reason", reason).set("evidence", evidence));
        if (!evidence.empty()) {
            Json links = Json::array();
            links.push(evidence);
            data.set("links", links);
        }
    }
    auto content = a.has("texto") ? a.get("texto") + "\n" : template_body(t, f);
    if (content.size() > limit || content.find('\0') != std::string::npos)
        throw Error("Texto da nota inválido ou acima de 2 MiB.");
    files::make_directories(safe(root, dir));
    files::make_directories(safe(root, registry));
    files::write_new(safe(root, path), content);
    try {
        files::write_new(safe(root, metadata(id)), data.dump() + "\n");
    } catch (...) {
        files::remove_file(safe(root, path));
        throw;
    }
    auto n = get_managed(root, id);
    std::vector<std::string> changed = {path, metadata(id)};
    if (entry) {
        try {
            agenda.link_note(*entry, id, path);
        } catch (...) {
            files::remove_file(safe(root, metadata(id)));
            files::remove_file(safe(root, path));
            throw;
        }
        changed.push_back(entry->path);
        save(root, n, "Vínculo com agenda: " + entry->title);
        n = get_managed(root, id);
    }
    if (!ref.empty()) {
        auto event = bib::note_created(root, path, title);
        changed.insert(changed.end(), event.begin(), event.end());
    }
    record_change(c, "Notae: criação de " + id, changed);
    auto result = done(n, "Nota criada: " + id + ".", c.project, c.interactive);
    if (a.has("abrir")) result.edit = safe(root, path);
    return result;
}
Result adopt(Context& c, const Arguments& a) {
    auto root = project(c), path = a.word(0);
    validate_body_path(root, path);
    if (!files::is_file(safe(root, path))) throw Error("Arquivo da nota não encontrado.");
    for (auto& n : managed(root))
        if (n.path == path) throw Error("Arquivo já incorporado: " + n.id + ".");
    auto title = single_line(a.get("titulo", document_title(safe(root, path))), "Título", 160);
    auto t = kind(a.get("tipo", inferred_type(path)));
    if (t == "diario" || t == "indice" || t == "decisao")
        throw Error("Use o comando próprio para diário, índice ou decisão.");
    auto ref = validate_ref(c, a.get("referencia", inferred_reference(path)));
    if (!inferred_reference(path).empty() && ref != inferred_reference(path))
        throw Error("O vínculo deve corresponder à referência do diretório original.");
    validate_citation(t, ref);
    auto id = choose_id(root, a.get("id"), title);
    // Incorporated, not created here: who wrote it and when are not known, and are not invented.
    auto data = initial(id, path, title, t, ref, normalize_tags(a.get("etiquetas")), page_value(a.get("pagina")), "");
    data.set("events", Json::array());
    append(data, "Incorporação de arquivo existente; criação original não informada.");
    data.set("created", "");
    files::make_directories(safe(root, registry));
    files::write_new(safe(root, metadata(id)), data.dump() + "\n");
    record_change(c, "Notae: incorporação de " + id, {path, metadata(id)});
    return done(get_managed(root, id), "Nota incorporada: " + id + ".", c.project, c.interactive);
}
Result alter(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto before = n.data.dump();
    if (a.has("titulo")) n.data.set("title", single_line(a.get("titulo"), "Título", 160));
    if (a.has("tipo")) {
        auto type = kind(a.get("tipo"));
        if (type == "diario" || n.type == "diario" || type == "indice" || n.type == "indice" || type == "decisao" ||
            n.type == "decisao") {
            if (type != n.type) throw Error("O tipo do diário é fixo.");
        }
        n.data.set("type", type);
    }
    if (a.has("filtro")) {
        if (n.type != "indice") throw Error("Filtro persistente somente para índice vivo.");
        auto filter = a.get("filtro");
        auto parsed = parse_filter(filter);
        if (filter.empty() || parsed.has("agenda") || parsed.has("arquivadas") || parsed.has("legadas"))
            throw Error("Filtro de índice inválido.");
        n.data.set("filter", filter);
    }
    if (a.has("etiquetas")) n.data.set("tags", normalize_tags(a.get("etiquetas")));
    if (a.has("pagina")) {
        auto page = page_value(a.get("pagina"));
        if (page != n.page && n.data.str("epistemic") == "confirmado") {
            n.data.set("epistemic", "em-verificacao");
            n.data.erase("confirmed_sha256");
        }
        n.data.set("page", page);
    }
    if (a.has("referencia")) {
        auto ref = validate_ref(c, a.get("referencia"));
        // Keep the attachment directory and bibliographic reference consistent.
        if (ref != n.reference)
            throw Error("O vínculo bibliográfico é fixo após a criação. Crie outra nota para outra fonte.");
    }
    validate_citation(n.data.str("type"), n.data.str("reference"));
    if (n.data.dump() == before) {
        Result r;
        r.message = "Nenhum campo alterado.";
        return r;
    }
    save(root, n, "Ficha alterada");
    record_change(c, "Notae: ficha de " + n.id, {metadata(n.id)});
    return done(get_managed(root, n.id), "Ficha atualizada: " + n.id + ".", c.project, c.interactive);
}
Result archive(Context& c, const Arguments& a, bool archived) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    if (n.archived != archived) {
        n.data.set("archived", archived);
        save(root, n, archived ? "Arquivada" : "Restaurada");
        record_change(c, "Notae: " + std::string(archived ? "arquivada " : "restaurada ") + n.id, {metadata(n.id)});
    }
    return done(n, archived ? "Nota arquivada, sem exclusão." : "Nota restaurada.", c.project);
}
Result link_note(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0)), other = get_managed(root, a.word(1));
    if (n.id == other.id) throw Error("Não vincule a nota a si mesma.");
    auto values = links(n);
    auto i = std::find(values.begin(), values.end(), other.id);
    bool changed = false;
    if (a.has("remove")) {
        if (i != values.end()) {
            values.erase(i);
            changed = true;
        }
    } else if (i == values.end()) {
        values.push_back(other.id);
        changed = true;
    }
    if (changed) {
        Json j = Json::array();
        for (auto& v : values) j.push(v);
        n.data.set("links", j);
        save(root, n, std::string(a.has("remove") ? "Vínculo removido: " : "Vínculo criado: ") + other.id);
        record_change(c, "Notae: vínculo de " + n.id, {metadata(n.id)});
    }
    return done(n, "Vínculos atualizados.", c.project);
}
Result link_agenda(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    Agenda agenda(root);
    agenda.load();
    const auto found = agenda.find(a.word(1));
    if (!found) throw Error("Entrada da agenda não encontrada.");
    auto e = *found;
    if (std::find(e.note_links.begin(), e.note_links.end(), n.id) != e.note_links.end()) {
        Result r;
        r.message = "Vínculo já registrado.";
        return r;
    }
    agenda.link_note(e, n.id, n.path);
    save(root, n, "Vínculo com agenda: " + e.title);
    record_change(c, "Notae: vínculo com agenda de " + n.id, {e.path, metadata(n.id)});
    return done(n, "Entrada vinculada: " + e.title + ".", c.project);
}
Result schedule(Context& c, const Arguments& a, bool task) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    if (n.missing || n.archived) throw Error("Nota ausente ou arquivada.");
    auto title = single_line(a.rest(1), "Assunto", 160, true);
    if (title.empty()) title = n.title;
    auto d = Date::parse(a.get("data"), Moment::now().date);
    if (!a.has("data") || !d) throw Error("Informe uma data válida com --data.");
    NewEntry e;
    e.title = title;
    e.date = *d;
    e.kind = task ? EntryKind::Task : EntryKind::Note;
    e.note = agenda_link(root, n);
    if (a.has("tipo")) {
        auto k = parse_kind(a.get("tipo"));
        if (!k || *k == EntryKind::Delivery)
            throw Error("Tipo de entrada inválido; a entrega final pertence ao projeto.");
        e.kind = *k;
    }
    if (task && e.kind != EntryKind::Task) throw Error("Uma tarefa tem tipo tarefa.");
    if (a.has("hora")) {
        e.time = parse_time(a.get("hora"));
        if (!e.time) throw Error("Hora inválida.");
    }
    if (a.has("prazo") && e.kind != EntryKind::Task && e.kind != EntryKind::Milestone)
        throw Error("--prazo destina-se a tarefas e marcos.");
    e.deadline = a.has("prazo");
    Agenda agenda(root);
    agenda.load();
    agenda.add(e);
    save(root, n, "Agendamento: " + title + " para " + d->br());
    record_change(c, "Notae: agendamento de " + n.id, {std::string(Agenda::kFile), metadata(n.id)});
    return done(n, "Entrada agendada para " + d->br() + ".", c.project);
}
Result diary(Context& c, const Arguments& a) {
    auto root = project(c);
    auto d = Date::parse(a.rest().empty() ? "hoje" : a.rest(), Moment::now().date);
    if (!d) throw Error("Data do diário inválida.");
    for (auto& n : managed(root))
        if (n.type == "diario" && n.diary == d->iso()) {
            if (n.missing) throw Error("Arquivo do diário ausente. Restaure a fonte.");
            Result r;
            r.open = c.project + "/nota-ficha/" + n.id;
            r.message = "Diário: " + d->br() + ".";
            if (a.has("abrir")) r.edit = safe(root, n.path);
            return r;
        }
    Arguments args;
    args.words = {"Diário de pesquisa — " + d->br()};
    args.options = {{"id", "diario-" + d->iso()}, {"tipo", "diario"}, {"formato", a.get("formato", "org")}};
    if (a.has("abrir")) args.options["abrir"] = "sim";
    auto r = create(c, args, d->iso());
    return r;
}
std::string read_body(const std::string& root, const Note& n) {
    if (n.missing) throw Error("Arquivo ausente: " + n.id + ".");
    auto p = safe(root, n.path);
    auto st = files::stat(p);
    if (!st || !st->regular || st->link || st->size > limit)
        throw Error("Arquivo indisponível ou acima de 2 MiB: " + n.id + ".");
    auto content = files::read(p, limit);
    if (content.size() != st->size || content.find('\0') != std::string::npos)
        throw Error("Não foi possível ler a nota: " + n.id + ".");
    return content;
}
std::string citation_suffix(const Note& n) {
    const auto key = n.reference, p = page_value(n.page);
    (void)bib::directory(key);
    if (n.format == "org") return "\n[cite:@" + key + (p.empty() ? "" : " " + p) + "]\n";
    if (n.format == "markdown") return "\n[@" + key + (p.empty() ? "" : ", " + p) + "]\n";
    return "\n\\cite" + (p.empty() ? "" : "[" + p + "]") + "{" + key + "}\n";
}
// Private markup is recognized only outside literal code/math environments.
std::string clean_body(std::string_view raw, std::string_view f) {
    std::string result, literal, hidden;
    auto lines = text::split(raw, '\n');
    for (size_t i = 0; i < lines.size(); ++i) {
        auto line = lines[i], t = text::trim(line), low = text::fold(t);
        if (!hidden.empty()) {
            if (low == hidden || (hidden == "-->" && low.find("-->") != std::string::npos)) hidden.clear();
            continue;
        }
        if (literal.empty()) {
            if (f == "org" && (low == "#+begin_comment" || low == "#+begin_studium_private")) {
                hidden = low == "#+begin_comment" ? "#+end_comment" : "#+end_studium_private";
                continue;
            }
            if (f == "org" && low == ":properties:") {
                hidden = ":end:";
                continue;
            }
            if (f == "org" && (text::starts_with(low, "#+filetags:") || text::starts_with(low, "#+title:") ||
                               text::starts_with(low, "#+studium_") || text::starts_with(low, "# ")))
                continue;
            if (f == "markdown" && text::starts_with(t, "<!--")) {
                if (t.find("-->") == std::string::npos) hidden = "-->";
                continue;
            }
            if (f == "latex" && text::starts_with(t, "%")) continue;
            if (f == "latex" && t == "\\begin{comment}") {
                hidden = "\\end{comment}";
                continue;
            }
        }
        bool keep_literal = !literal.empty();
        if (f == "org") {
            if (literal.empty() &&
                (text::starts_with(low, "#+begin_src") || low == "#+begin_example" || low == "#+begin_export")) {
                literal = low.substr(8, low.find(' ') == std::string::npos ? std::string::npos : low.find(' ') - 8);
                keep_literal = true;
            } else if (!literal.empty() && low == "#+end_" + literal) {
                literal.clear();
                keep_literal = true;
            }
        } else if (f == "markdown") {
            if (literal.empty() && (text::starts_with(t, "```") || text::starts_with(t, "~~~"))) {
                size_t n = 0;
                while (n < t.size() && t[n] == t[0]) ++n;
                literal = t.substr(0, n);
                keep_literal = true;
            } else if (!literal.empty() && text::starts_with(t, literal) &&
                       t.find_first_not_of(literal[0]) == std::string::npos) {
                literal.clear();
                keep_literal = true;
            }
            if (text::starts_with(line, "    ") || text::starts_with(line, "\t")) keep_literal = true;
        } else if (f == "latex") {
            for (auto env : {"verbatim", "verbatim*", "lstlisting", "minted"}) {
                if (literal.empty() && text::starts_with(t, "\\begin{" + std::string(env) + "}")) {
                    literal = env;
                    keep_literal = true;
                }
                if (literal == env && text::starts_with(t, "\\end{" + std::string(env) + "}")) {
                    literal.clear();
                    keep_literal = true;
                }
            }
        }
        if (!keep_literal) {
            if (text::starts_with(t, "{{notae:")) throw Error("Chamada Notae aninhada: não há expansão recursiva.");
            if (f == "org" || f == "markdown" || f == "latex") line = markup::strip_note_links(line, f);
            if (f == "org" && text::starts_with(t, "*")) line = markup::strip_tags(line);
        }
        result += line;
        if (i + 1 < lines.size()) result += '\n';
    }
    if (!hidden.empty()) throw Error("Região privada sem fechamento; exportação interrompida.");
    return result;
}
std::string snippet(const Workspace& w, const std::string& p, const std::string& root, const Note& n,
                    std::string_view f, const Arguments& policy = {}) {
    if (n.archived) throw Error("Nota arquivada: " + n.id + ". Restaure antes de reutilizar.");
    if (n.format != f)
        throw Error("Formato incompatível para " + n.id + ": " + n.format +
                    ". Use nota no mesmo formato do manuscrito.");
    if ((n.type == "indice" || n.type == "decisao" || n.type == "post-it" || n.type == "tarefa" ||
         n.type == "diario") &&
        !policy.has("provisorias"))
        throw Error("Material interno: " + n.id + ". Use --provisorias apenas deliberadamente.");
    if (policy.has("rigor") && policy.has("provisorias")) throw Error("Use --rigor ou --provisorias, não ambos.");
    if ((n.epistemic != "confirmado" && (policy.has("rigor") || n.epistemic != "nao-classificada")) &&
        !policy.has("provisorias"))
        throw Error("Estado epistêmico " + state_label(n.epistemic) + ": " + n.id + ". Revise antes da exportação.");
    auto body = clean_body(read_body(root, n), f);
    if (n.type == "citacao") {
        auto ref = bib::get(w, p, n.reference);
        if (ref.retired() || ref.legacy || ref.missing)
            throw Error("Citação com referência indisponível: " + n.reference + ".");
        body += citation_suffix(n);
    }
    if (!body.empty() && body.back() != '\n') body += '\n';
    return body;
}
struct Render {
    std::string content, format;
    int calls;
};
Render render(Context& c, const Arguments& a) {
    auto root = project(c), source = a.word(0);
    if (!text::starts_with(source, "Scriptorium/") || text::starts_with(source, "Scriptorium/Exportacoes/"))
        throw Error("Informe um manuscrito original em Scriptorium.");
    auto f = format_for(source);
    if (f != "org" && f != "markdown" && f != "latex") throw Error("Manuscrito: use Org, Markdown ou LaTeX.");
    auto p = safe(root, source);
    auto st = files::stat(p);
    if (!st || !st->regular || st->link || st->size > limit) throw Error("Manuscrito indisponível ou acima de 2 MiB.");
    auto raw = files::read(p, limit);
    if (raw.size() != st->size) throw Error("Não foi possível ler o manuscrito.");
    std::string out;
    int count = 0;
    std::string block;
    auto lines = text::split(raw, '\n');
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& line = lines[i];
        auto t = text::trim(line), lower = text::fold(t);
        bool inside = !block.empty();
        // Literal source blocks cannot activate a marker. Deliberately handle common block syntax only.
        if (f == "org") {
            if (text::starts_with(lower, "#+begin_") && block.empty()) {
                block = "org";
                inside = true;
            } else if (text::starts_with(lower, "#+end_") && block == "org") {
                block.clear();
                inside = true;
            }
        } else if (f == "markdown") {
            // Four spaces or a leading tab may open an indented literal code block.
            if (text::starts_with(line, "    ") || text::starts_with(line, "\t")) inside = true;
            for (auto fence : {std::string("```"), std::string("~~~")})
                if (text::starts_with(t, fence)) {
                    if (block.empty()) {
                        size_t n = 0;
                        while (n < t.size() && t[n] == fence[0]) ++n;
                        block = t.substr(0, n);
                        inside = true;
                    } else if (text::starts_with(t, block) && t.find_first_not_of(block[0]) == std::string::npos) {
                        block.clear();
                        inside = true;
                    }
                }
        } else if (f == "latex") {
            for (auto env : {"verbatim", "verbatim*", "lstlisting", "minted"}) {
                if (block.empty() && text::starts_with(t, "\\begin{" + std::string(env) + "}")) {
                    block = env;
                    inside = true;
                }
                if (block == env && text::starts_with(t, "\\end{" + std::string(env) + "}")) {
                    block.clear();
                    inside = true;
                }
            }
        }
        if (!inside && text::starts_with(t, "{{notae:") && t.size() > 10 && t.substr(t.size() - 2) == "}}") {
            auto id = t.substr(8, t.size() - 10);
            out += snippet(c.workspace, c.project, root, get_managed(root, id), f, a);
            ++count;
        } else {
            out += line;
            if (i + 1 < lines.size()) out += '\n';
        }
        if (out.size() > limit) throw Error("Resultado acima de 2 MiB.");
    }
    if (!count) throw Error("Nenhuma chamada Notae reconhecida no manuscrito.");
    return {out, f, count};
}
Result compile(Context& c, const Arguments& a) {
    auto root = project(c), source = a.word(0);
    auto rendered = render(c, a);
    auto& out = rendered.content;
    auto& f = rendered.format;
    int count = rendered.calls;
    auto path = a.get("saida", "Scriptorium/Exportacoes/" + files::stem(source) + "-notae-" + Moment::now().date.iso() +
                                   files::extension(source));
    if (!text::starts_with(path, "Scriptorium/Exportacoes/") || format_for(path) != f || path == source)
        throw Error("Saída deve estar em Scriptorium/Exportacoes e manter o formato do manuscrito.");
    auto target = safe(root, path);
    files::make_directories(files::parent(target));
    files::write_new(target, out);
    record_change(c, "Scriptorium: expansão de chamadas Notae em " + files::name(path), {path});
    Result r;
    r.changed = true;
    r.message = text::count(count, "chamada expandida", "chamadas expandidas") + ": " + path + ".";
    r.json = Json::object().set("path", path).set("calls", count);
    return r;
}
Result set_state(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto value = epistemic(a.word(1));
    auto reason = single_line(a.get("motivo"), "Motivo", 500, true);
    n.data.set("epistemic", value);
    if (value == "confirmado")
        n.data.set("confirmed_sha256", digest(read_body(root, n)));
    else
        n.data.erase("confirmed_sha256");
    save(root, n, "Estado epistêmico: " + state_label(value) + (reason.empty() ? "" : " — " + reason));
    record_change(c, "Notae: estado de " + n.id, {metadata(n.id)});
    return done(n, "Estado registrado: " + state_label(value) + ".", c.project);
}
int positive(std::string_view s, bool zero = false) {
    int n = -1;
    auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    if (s.empty() || r.ec != std::errc{} || r.ptr != s.data() + s.size() || n < (zero ? 0 : 1))
        throw Error("Posição inválida.");
    return n;
}
int seconds(std::string s) {
    auto parts = text::split(s, ':');
    if (parts.size() == 1) return positive(s, true);
    if (parts.size() != 3) throw Error("Tempo: segundos ou HH:MM:SS.");
    auto h = positive(parts[0], true), m = positive(parts[1], true), sec = positive(parts[2], true);
    if (h > 999 || m > 59 || sec > 59) throw Error("Tempo inválido.");
    return h * 3600 + m * 60 + sec;
}
struct Paragraph {
    int line;
    std::string text;
};
Paragraph paragraph(const std::string& path, int position) {
    auto st = files::stat(path);
    if (!st || !st->regular || st->size > limit) throw Error("Fonte textual indisponível ou acima de 2 MiB.");
    auto raw = files::read(path, limit);
    if (raw.size() != st->size || raw.find('\0') != std::string::npos) throw Error("Fonte não textual.");
    int number = 0, line = 0;
    bool inside = false;
    Paragraph out{0, ""};
    for (auto& l : text::split(raw, '\n')) {
        ++line;
        if (text::trim(l).empty()) {
            if (number == position && inside) break;
            inside = false;
            continue;
        }
        if (!inside) {
            ++number;
            inside = true;
            if (number == position) out.line = line;
        }
        if (number == position) out.text += l + "\n";
    }
    if (out.line == 0) throw Error("Parágrafo não encontrado.");
    return out;
}
Result anchor(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    if (n.reference.empty()) throw Error("Vincule a nota a uma referência na criação.");
    auto ref = bib::get(c.workspace, c.project, n.reference);
    if (ref.legacy) throw Error("Referência não gerenciada.");
    auto file = ref.get("file"), sha = ref.get("sha256");
    if (a.has("versao")) {
        file.clear();
        if (auto versions = ref.data.find("sources"))
            for (auto& v : versions->items())
                if (files::name(v.str("file")) == a.get("versao")) {
                    file = v.str("file");
                    sha = v.str("sha256");
                }
    }
    if (file.empty() || !text::starts_with(file, bib::directory(n.reference) + "/Fontes/"))
        throw Error("Versão da fonte não encontrada.");
    auto path = safe(root, file);
    if (!files::is_file(path) || sha.empty() || file_digest(path) != sha)
        throw Error("Fonte ausente ou alterada; preserve a versão original.");
    if (int(a.has("pagina")) + int(a.has("paragrafo")) + int(a.has("tempo")) != 1)
        throw Error("Informe exatamente um de --pagina, --paragrafo, --tempo.");
    auto type = a.has("pagina") ? "pagina" : a.has("paragrafo") ? "paragrafo" : "tempo";
    auto ext = files::extension(file);
    int pos = 0;
    if (std::string_view(type) == "pagina") {
        if (ext != ".pdf") throw Error("Âncora de página exige PDF.");
        pos = positive(a.get(type));
        if (!process::which("pdfinfo").empty() && !process::which("timeout").empty()) {
            auto o = process::capture({"timeout", "5", "pdfinfo", path});
            if (!o.ok()) throw Error("PDF não pôde ser inspecionado.");
            for (auto& line : text::split(o.out, '\n'))
                if (text::starts_with(line, "Pages:") && pos > positive(text::trim(line.substr(6))))
                    throw Error("Página fora do PDF.");
        }
    } else if (std::string_view(type) == "paragrafo") {
        if (format_for(file).empty()) throw Error("Parágrafo exige fonte de texto (txt, md, org ou tex).");
        pos = positive(a.get(type));
        (void)paragraph(path, pos);
    } else {
        static const std::set<std::string> media = {".mp3",  ".mp4",  ".mkv",  ".wav", ".ogg",
                                                    ".opus", ".flac", ".webm", ".m4a", ".mov"};
        if (!media.count(ext)) throw Error("Tempo exige arquivo de áudio ou vídeo.");
        pos = seconds(a.get(type));
    }
    if (n.data.str("epistemic") == "confirmado") {
        n.data.set("epistemic", "em-verificacao");
        n.data.erase("confirmed_sha256");
    }
    n.data.set("anchor", Json::object()
                             .set("file", file)
                             .set("sha256", sha)
                             .set("kind", type)
                             .set("position", pos)
                             .set("date", iso_now()));
    if (std::string_view(type) == "pagina") n.data.set("page", "p. " + std::to_string(pos));
    save(root, n, "Âncora de evidência: " + std::string(type) + " " + std::to_string(pos) + " em " + files::name(file));
    record_change(c, "Notae: âncora de " + n.id, {metadata(n.id)});
    return done(n, "Evidência ancorada à versão " + files::name(file) + ".", c.project);
}
Result evidence(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto j = n.data.find("anchor");
    if (!j) throw Error("Nota sem âncora.");
    auto ref = bib::get(c.workspace, c.project, n.reference);
    auto file = j->str("file");
    auto path = safe(root, file);
    bool known = file == ref.get("file") && j->str("sha256") == ref.get("sha256");
    if (auto sources = ref.data.find("sources"))
        for (auto& v : sources->items())
            if (v.str("file") == file && v.str("sha256") == j->str("sha256")) known = true;
    if (!known || !text::starts_with(file, bib::directory(n.reference) + "/Fontes/") || !files::is_file(path) ||
        file_digest(path) != j->str("sha256"))
        throw Error("Versão de evidência ausente ou modificada. Abertura recusada.");
    Result r;
    r.view = path;
    r.view_reference = n.reference;
    auto pos = j->num("position");
    auto type = j->str("kind");
    if (pos < 0 || pos > 2147483647) throw Error("Posição inválida.");
    if (type == "paragrafo") {
        auto p = paragraph(path, int(pos));
        r.view_line = p.line;
        r.text = p.text;
    } else if (type == "pagina") {
        if (pos < 1) throw Error("Página inválida.");
        std::string viewer = process::which("xreader");
        if (viewer.empty()) viewer = process::which("evince");
        if (viewer.empty()) throw Error("Instale Xreader ou Evince para abertura na página.");
        r.view_command = {viewer, "--page-index=" + std::to_string(pos), path};
    } else if (type == "tempo") {
        auto viewer = process::which("mpv");
        if (viewer.empty()) throw Error("Instale mpv para abrir no timestamp.");
        r.view_command = {viewer, "--start=" + std::to_string(pos), "--", path};
    } else
        throw Error("Tipo de âncora inválido.");
    return r;
}
Json versions(const Note& n) {
    auto j = n.data.find("snapshots");
    if (j && j->kind() != Json::Kind::Array) throw Error("Histórico de versões inválido.");
    return j ? *j : Json::array();
}
std::string add_snapshot(const std::string& root, Note& n, std::string label) {
    auto body = read_body(root, n);
    auto hash = digest(body);
    auto list = versions(n);
    auto dir = "Notae/Versoes/" + n.id;
    files::make_directories(safe(root, dir));
    std::string id, path;
    for (int i = 1; i < 10000; ++i) {
        char code[16];
        std::snprintf(code, sizeof code, "v%04d", i);
        id = code;
        path = dir + "/" + id + extension(n.format);
        if (!files::exists(safe(root, path))) break;
        if (i == 9999) throw Error("Limite de versões.");
    }
    files::write_new(safe(root, path), body);
    list.push(
        Json::object().set("id", id).set("label", label).set("date", iso_now()).set("path", path).set("sha256", hash));
    n.data.set("snapshots", list);
    return path;
}
Result snapshot(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto label = single_line(a.rest(1), "Descrição da versão", 160);
    auto path = add_snapshot(root, n, label);
    try {
        save(root, n, "Versão salva: " + files::stem(path) + " — " + label);
    } catch (...) {
        files::remove_file(safe(root, path));
        throw;
    }
    record_change(c, "Notae: versão de " + n.id, {path, metadata(n.id)});
    return done(n, "Versão " + files::stem(path) + " preservada.", c.project);
}
Result snapshot_list(Context& c, const Arguments& a) {
    auto n = get_managed(project(c), a.word(0));
    Result r;
    r.heads = {"Versão", "Data", "Descrição"};
    r.json = versions(n);
    for (auto& v : r.json.items()) r.rows.push_back({v.str("id"), v.str("date"), v.str("label")});
    if (c.interactive) r.open = c.project + "/nota-ficha/" + n.id;
    return r;
}
Result snapshot_open(Context& c, const Arguments& a, bool restore) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto list = versions(n);
    const Json* v = nullptr;
    for (auto& x : list.items())
        if (x.str("id") == a.word(1)) v = &x;
    if (!v) throw Error("Versão não encontrada.");
    auto path = v->str("path");
    if (path != "Notae/Versoes/" + n.id + "/" + check_id(v->str("id")) + extension(n.format))
        throw Error("Caminho de versão inválido.");
    auto full = safe(root, path);
    auto st = files::stat(full);
    if (!st || !st->regular || st->size > limit) throw Error("Versão indisponível.");
    auto body = files::read(full, limit);
    if (body.size() != st->size || digest(body) != v->str("sha256")) throw Error("Versão alterada; operação recusada.");
    Result r;
    if (!restore) {
        if (c.interactive)
            r.open = c.project + "/" + path;
        else
            r.text = body;
        return r;
    }
    if (!a.has("confirmar")) throw Error("Use --confirmar para restaurar. A versão corrente será preservada.");
    if (n.archived) throw Error("Restaure a nota arquivada antes de alterar seu conteúdo.");
    // The current text is kept as a version first; then the text and its record change together, or neither.
    const files::Loaded old_body = files::load_for_change(safe(root, n.path), limit);
    const files::Loaded old_meta = files::load_for_change(safe(root, metadata(n.id)), 16 * 1024 * 1024);
    auto backup = add_snapshot(root, n, "Antes de restaurar " + v->str("id"));
    try {
        n.data.set("epistemic", "em-verificacao");
        n.data.erase("confirmed_sha256");
        auto data = n.data;
        append(data, "Versão restaurada: " + v->str("id"));
        Transaction tx("Notae: " + n.id + " — versão " + v->str("id") + " restaurada", c.project);
        tx.write(safe(root, n.path), body, old_body);
        tx.write(safe(root, metadata(n.id)), data.dump() + "\n", old_meta);
        tx.commit();
    } catch (...) {
        files::remove_file(safe(root, backup));
        throw;
    }
    auto changed = bib::note_edited(root, n.path);
    changed.insert(changed.end(), {n.path, backup, metadata(n.id)});
    record_change(c, "Notae: restauração de " + n.id, changed);
    return done(n, "Versão restaurada; conteúdo anterior preservado.", c.project);
}
std::string mirror_path(const Arguments& a) {
    auto source = a.word(0);
    auto path =
        a.get("saida", "Scriptorium/Exportacoes/" + files::stem(source) + "-espelho" + files::extension(source));
    if (!text::starts_with(path, "Scriptorium/Exportacoes/") || format_for(path) != format_for(source) ||
        path == source)
        throw Error("Espelho deve estar em Scriptorium/Exportacoes, no mesmo formato.");
    return path;
}
Json mirror_metadata(const std::string& source, const std::string& path, const Render& rendered, const Arguments& a) {
    return Json::object()
        .set("schema", 1)
        .set("source", source)
        .set("target", path)
        .set("sha256", digest(rendered.content))
        .set("date", iso_now())
        .set("rigor", a.has("rigor"))
        .set("provisorias", a.has("provisorias"));
}
Arguments mirror_args(const Json& j) {
    Arguments a;
    a.words = {j.str("source")};
    a.options["saida"] = j.str("target");
    if (j.flag("rigor")) a.options["rigor"] = "sim";
    if (j.flag("provisorias")) a.options["provisorias"] = "sim";
    return a;
}
Result mirror(Context& c, const Arguments& a, bool update) {
    auto root = project(c), path = mirror_path(a), manifest = path + ".notae.json";
    auto target = safe(root, path), meta = safe(root, manifest);
    Arguments policy = a;
    std::string previous;
    if (update) {
        auto j = Json::parse(files::read(meta));
        if (mirror_path(mirror_args(j)) != path || j.str("source") != a.word(0)) throw Error("Manifesto incompatível.");
        if (!files::is_file(target) || file_digest(target) != j.str("sha256"))
            throw Error("Espelho alterado manualmente ou ausente; nenhum arquivo sobrescrito.");
        previous = files::read(target, limit);
        policy = mirror_args(j);
    }
    auto rendered = render(c, policy);
    auto j = mirror_metadata(a.word(0), path, rendered, policy);
    files::make_directories(files::parent(target));
    if (update && previous == rendered.content) {
        Result r;
        r.message = "Espelho já atualizado.";
        return r;
    }
    if (update) {
        // The mirror and its manifest change together, or neither (a transaction, with a journal).
        Transaction tx("Notae: espelho " + path + " atualizado", c.project);
        tx.write(target, rendered.content, files::load_for_change(target, limit));
        tx.write(meta, j.dump() + "\n", files::load_for_change(meta));
        tx.commit();
    } else {
        files::write_new(target, rendered.content);
        try {
            files::write_new(meta, j.dump() + "\n");
        } catch (...) {
            files::remove_file(target);
            throw;
        }
    }
    record_change(c, "Scriptorium: espelho Notae de " + a.word(0), {path, manifest});
    Result r;
    r.changed = true;
    r.message = "Espelho atualizado: " + path;
    r.json = j;
    return r;
}
Result verify_mirrors(Context& c, const Arguments& a) {
    auto root = project(c);
    Result r;
    r.heads = {"Espelho", "Situação", "Detalhe"};
    r.json = Json::array();
    // Project-local manifests; recursion limited by Workspace's document traversal.
    std::vector<std::string> manifests;
    auto walk = [&](auto&& self, const std::string& dir, int depth) -> void {
        if (depth > 16) return;
        for (auto& e : files::list(safe(root, dir))) {
            if (e.link) continue;
            auto p = dir + "/" + e.name;
            if (e.directory)
                self(self, p, depth + 1);
            else if (e.regular && e.name.ends_with(".notae.json"))
                manifests.push_back(p);
        }
    };
    walk(walk, "Scriptorium/Exportacoes", 0);
    for (auto& manifest : manifests) {
        std::string status = "atual", detail = "Conteúdo sincronizado.",
                    path = manifest.substr(0, manifest.size() - 11);
        try {
            auto j = Json::parse(files::read(safe(root, manifest)));
            if (!a.words.empty() && j.str("source") != a.word(0)) continue;
            auto args = mirror_args(j);
            if (j.str("target") != path || mirror_path(args) != path) throw Error("Manifesto incompatível.");
            auto target = safe(root, path);
            if (!files::is_file(target) || file_digest(target) != j.str("sha256")) {
                status = "alterado";
                detail = "Derivado ausente ou modificado manualmente.";
            } else if (digest(render(c, args).content) != j.str("sha256")) {
                status = "desatualizado";
                detail = "Execute notae sincroniza com o manuscrito original.";
            }
        } catch (const std::exception& e) {
            status = "bloqueado";
            detail = e.what();
        }
        r.rows.push_back({path, status, detail});
        r.json.push(Json::object().set("path", path).set("status", status).set("detail", detail));
    }
    if (c.interactive) {
        r.message =
            r.rows.empty() ? "Nenhum espelho registrado." : text::count(r.rows.size(), "espelho", "espelhos") + "; ";
        for (auto& row : r.rows) r.message += files::name(row[0]) + ": " + row[1] + "; ";
    }
    return r;
}
Result capture_note(Context& c, const Arguments& a) {
    Arguments copy = a;
    auto type = kind(a.get("tipo", "post-it"));
    if (type != "post-it" && type != "pensamento" && type != "tarefa")
        throw Error("Captura rápida: post-it, pensamento ou tarefa.");
    copy.options["tipo"] = type;
    if (!copy.has("texto")) copy.options["texto"] = a.rest();
    if (a.has("prazo") && !a.has("data")) throw Error("Prazo exige --data.");
    if (a.has("data")) {
        if (type != "tarefa" || !Date::parse(a.get("data"), Moment::now().date))
            throw Error("--data exige tarefa e data válida.");
    }
    auto r = create(c, copy);
    if (type == "tarefa" && a.has("data")) {
        Arguments plan;
        plan.words = {r.json.str("id")};
        plan.options["data"] = a.get("data");
        if (a.has("prazo")) plan.options["prazo"] = "sim";
        schedule(c, plan, true);
    }
    r.open.clear();
    r.message = "Captura registrada: " + r.json.str("id") + ".";
    return r;
}
Result decision(Context& c, const Arguments& a) {
    auto root = project(c);
    auto d = Date::parse(a.get("data", "hoje"), Moment::now().date);
    if (!d) throw Error("Data da decisão inválida.");
    Arguments b = a;
    b.options["tipo"] = "decisao";
    b.options["texto"] = "Decisão: " + a.get("escolha") + "\n\nMotivo: " + a.get("motivo");
    return create(c, b, d->iso());
}

// The runner receives exactly one note body. No project directory is mounted.
// All writable files live in a bounded tmpfs; only bounded logs and selected artifacts leave it.
struct Temporary {  // in the private area, not in a /tmp shared by every user
    files::Temporary area;
    const std::string& path = area.path();
};
std::string code_body(const Note& n, const std::string& body, std::string lang) {
    std::string code;
    bool inside = false, found = false;
    std::string end;
    for (auto& line : text::split(body, '\n')) {
        auto t = text::fold(text::trim(line));
        if (inside) {
            if (t == end) {
                inside = false;
                continue;
            }
            code += line + "\n";
            continue;
        }
        bool open = false;
        std::string label;
        if (n.format == "org" && text::starts_with(t, "#+begin_src")) {
            open = true;
            label = text::trim(t.substr(11));
            end = "#+end_src";
        } else if (n.format == "markdown" && (text::starts_with(t, "```") || text::starts_with(t, "~~~"))) {
            size_t len = 0;
            while (len < t.size() && t[len] == t[0]) ++len;
            open = true;
            label = text::trim(t.substr(len));
            end = t.substr(0, len);
        } else if (n.format == "latex" && t == "\\begin{verbatim}") {
            open = true;
            end = "\\end{verbatim}";
        }
        if (open) {
            if (found) throw Error("Use exatamente um bloco de código por execução.");
            if (!label.empty() && label != lang && !(lang == "python" && label == "python3"))
                throw Error("Linguagem do bloco incompatível.");
            found = true;
            inside = true;
        }
    }
    if (inside || !found || text::trim(code).empty())
        throw Error("Crie um único bloco de código completo no formato da nota.");
    return code;
}
std::string latex_body(const Note& n, const std::string& body) {
    auto raw = text::trim(body);
    if (n.format == "markdown" && text::starts_with(raw, "$$") && raw.ends_with("$$") && raw.size() > 4)
        raw = "\\[" + raw.substr(2, raw.size() - 4) + "\\]";
    if (!text::starts_with(raw, "\\[") || !raw.ends_with("\\]"))
        throw Error("A renderização recebe uma fórmula isolada entre \\[ e \\] (ou $$ no Markdown).");
    return "\\documentclass{article}\n\\usepackage{amsmath,amssymb}\n\\pagestyle{empty}\n\\begin{document}\n" + raw +
           "\n\\end{document}\n";
}
std::string unhex(std::string_view s) {
    if (s.size() % 2 || s.size() > 16 * 1024 * 1024) throw Error("Artefato isolado inválido.");
    auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    std::string out;
    out.reserve(s.size() / 2);
    for (size_t i = 0; i < s.size(); i += 2) {
        int a = digit(s[i]), b = digit(s[i + 1]);
        if (a < 0 || b < 0) throw Error("Artefato inválido.");
        out += char(a * 16 + b);
    }
    return out;
}
Result run_note(Context& c, const Arguments& a, bool formula) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    if (n.archived || n.missing || n.type != (formula ? "formula" : "codigo"))
        throw Error("Tipo de nota incompatível ou conteúdo indisponível.");
    auto lang = formula ? "latex" : text::plain(a.get("linguagem", "python"));
    if (lang != "python" && lang != "r" && lang != "latex") throw Error("Linguagem: python ou r.");
    if (!formula && lang == "latex") throw Error("Use notae renderiza para fórmula.");
    auto code = formula ? latex_body(n, read_body(root, n)) : code_body(n, read_body(root, n), lang);
    for (auto tool : {"/usr/bin/bwrap", "/usr/bin/timeout", "/usr/bin/python3"})
        if (process::which(tool).empty())
            throw Error("Execução isolada exige bubblewrap, coreutils e Python 3 do sistema.");
    auto runner = lang == "python" ? "/usr/bin/python3" : lang == "r" ? "/usr/bin/Rscript" : "/usr/bin/pdflatex";
    if (process::which(runner).empty())
        throw Error("Interpretador opcional não instalado: " + std::string(runner) + ".");
    Temporary tmp;
    files::write_new(tmp.path + "/input", code);
    const std::string helper = R"PY(
import os, stat, sys, json, subprocess, resource
resource.setrlimit(resource.RLIMIT_CPU, (10, 10))
resource.setrlimit(resource.RLIMIT_AS, (768*1024*1024, 768*1024*1024))
resource.setrlimit(resource.RLIMIT_FSIZE, (8*1024*1024, 8*1024*1024))
resource.setrlimit(resource.RLIMIT_NOFILE, (64, 64))
resource.setrlimit(resource.RLIMIT_NPROC, (64, 64))
language=sys.argv[1]
os.chdir('/work')
if language=='python':
    cmd=['/usr/bin/python3','-I','-B','/input']
elif language=='r':
    cmd=['/usr/bin/Rscript','--vanilla','/input']
else:
    cmd=['/usr/bin/pdflatex','-no-shell-escape','-halt-on-error','-interaction=nonstopmode','-jobname=formula','/input.tex']
with open('/work/stdout.log','wb') as out, open('/work/stderr.log','wb') as err:
    p=subprocess.run(cmd,stdin=subprocess.DEVNULL,stdout=out,stderr=err,timeout=10)
def read_file(path, maximum):
    fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
    with os.fdopen(fd,'rb') as f:
        info=os.fstat(f.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_size>maximum:
            raise ValueError('arquivo excessivo ou não regular')
        return f.read(maximum+1)
report={'code':p.returncode,'stdout':'','stderr':'','files':[]}
for name in ('stdout','stderr'):
    try:
        fd=os.open('/work/'+name+'.log',os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
        with os.fdopen(fd,'rb') as f:
            if stat.S_ISREG(os.fstat(f.fileno()).st_mode):
                report[name]=f.read(65536).decode('utf-8','replace')
    except OSError: pass
total=0
if p.returncode==0:
    for name in sorted(os.listdir('/work')):
        if not (name.endswith('.png') or (language=='latex' and name=='formula.pdf')): continue
        if len(report['files'])>=8: break
        try:
            data=read_file('/work/'+name,8*1024*1024)
            if not (data.startswith(b'\x89PNG\r\n\x1a\n') and name.endswith('.png') or data.startswith(b'%PDF-') and name=='formula.pdf'): continue
            total+=len(data)
            if total>8*1024*1024: break
            report['files'].append({'name':name,'hex':data.hex()})
        except (OSError, ValueError): pass
print(json.dumps(report,ensure_ascii=True))
)PY";
    files::write_new(tmp.path + "/runner.py", helper);
    std::vector<std::string> cmd = {"/usr/bin/timeout",
                                    "-k",
                                    "2s",
                                    "15s",
                                    "/usr/bin/bwrap",
                                    "--unshare-all",
                                    "--unshare-user",
                                    "--disable-userns",
                                    "--die-with-parent",
                                    "--new-session",
                                    "--clearenv",
                                    "--ro-bind",
                                    "/usr",
                                    "/usr"};
    for (auto p :
         {"/bin", "/lib", "/lib64", "/etc/fonts", "/etc/R", "/etc/texmf", "/var/lib/texmf", "/var/cache/fontconfig"})
        if (files::is_directory(p)) {
            cmd.insert(cmd.end(), {"--ro-bind", p, p});
        }
    cmd.insert(cmd.end(), {"--proc",
                           "/proc",
                           "--dev",
                           "/dev",
                           "--size",
                           "33554432",
                           "--tmpfs",
                           "/work",
                           "--size",
                           "16777216",
                           "--tmpfs",
                           "/tmp",
                           "--ro-bind",
                           tmp.path + "/runner.py",
                           "/runner.py",
                           "--ro-bind",
                           tmp.path + "/input",
                           formula ? "/input.tex" : "/input",
                           "--chdir",
                           "/work",
                           "--setenv",
                           "PATH",
                           "/usr/bin:/bin",
                           "--setenv",
                           "HOME",
                           "/tmp",
                           "--setenv",
                           "LC_ALL",
                           "C.UTF-8",
                           "--setenv",
                           "MPLBACKEND",
                           "Agg",
                           "--setenv",
                           "OPENBLAS_NUM_THREADS",
                           "1",
                           "--setenv",
                           "OMP_NUM_THREADS",
                           "1",
                           "--",
                           "/usr/bin/python3",
                           "-I",
                           "-B",
                           "/runner.py",
                           lang});
    auto o = process::capture(cmd, {}, {}, 18 * 1024 * 1024);
    if (!o.ok() || o.truncated)
        throw Error(
            "Isolamento/execução indisponível ou limite excedido; nenhum código foi executado fora da sandbox. " +
            text::clip(text::printable(o.err), 240));
    Json report;
    try {
        report = Json::parse(o.out);
    } catch (...) {
        throw Error("Resposta inválida do executor isolado.");
    }
    if (!report.is_object() || !report.has("code")) throw Error("Resposta do executor incompleta.");
    // Prepare and validate artifact contents before writing any project files.
    std::vector<std::pair<std::string, std::string>> assets;
    if (auto j = report.find("files")) {
        if (j->items().size() > 8) throw Error("Muitos artefatos.");
        size_t total = 0;
        for (auto& v : j->items()) {
            auto name = v.str("name"), data = unhex(v.str("hex"));
            if (name != files::name(name) || name.empty() || name.front() == '.' ||
                name.find_first_of("/\\\r\n") != std::string::npos)
                throw Error("Nome de artefato inválido.");
            if (!(files::extension(name) == ".png" && data.starts_with("\x89PNG\r\n\x1a\n")) &&
                !(formula && name == "formula.pdf" && data.starts_with("%PDF-")))
                throw Error("Tipo de artefato inválido.");
            total += data.size();
            if (total > 8 * 1024 * 1024) throw Error("Limite de dados excedido.");
            assets.emplace_back(name, std::move(data));
        }
    }
    auto stdout_text = report.str("stdout"), stderr_text = report.str("stderr");
    if (stdout_text.size() > 262144 || stderr_text.size() > 262144) throw Error("Log excessivo.");
    auto base = "Notae/Resultados/" + n.id;
    files::make_directories(safe(root, base));
    std::string dir;
    for (int i = 1; i <= 9999; ++i) {
        dir = base + "/exec-" + std::to_string(i);
        if (files::make_directory(safe(root, dir))) break;
        if (i == 9999) throw Error("Limite de execuções.");
    }
    std::vector<std::string> paths;
    auto write = [&](std::string file, std::string data) {
        auto rel = dir + "/" + file;
        files::write_new(safe(root, rel), data);
        paths.push_back(rel);
    };
    try {
        write("stdout.txt", stdout_text);
        write("stderr.txt", stderr_text);
        Json produced = Json::array();
        for (auto& [name, data] : assets) {
            write(name, data);
            produced.push(dir + "/" + name);
        }
        auto j = Json::object()
                     .set("date", iso_now())
                     .set("language", lang)
                     .set("code", report.num("code"))
                     .set("note_sha256", digest(read_body(root, n)))
                     .set("files", produced);
        write("execucao.json", j.dump() + "\n");
        Json history = Json::array();
        if (auto prev = n.data.find("runs")) history = *prev;
        history.push(j.set("path", dir));
        n.data.set("runs", history);
        save(root, n, "Execução isolada " + lang + ": " + dir + " (código " + std::to_string(report.num("code")) + ")");
    } catch (...) {
        files::remove_tree(safe(root, dir));
        throw;
    }
    paths.push_back(metadata(n.id));
    record_change(c, "Notae: execução isolada de " + n.id, paths);
    Result r;
    r.changed = true;
    r.message = "Execução isolada " + std::string(report.num("code") == 0 ? "concluída" : "com erro") +
                "; resultados em " + dir;
    r.text = stdout_text;
    r.status = report.num("code") == 0 ? 0 : 1;
    r.json = Json::object().set("path", dir).set("code", report.num("code"));
    if (formula && a.has("abrir") && r.status == 0 && files::is_file(safe(root, dir + "/formula.pdf")))
        r.view = safe(root, dir + "/formula.pdf");
    return r;
}

Result open_result(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto runs = n.data.find("runs");
    const Json* found = nullptr;
    if (runs)
        for (auto& j : runs->items())
            if (files::name(j.str("path")) == a.word(1)) found = &j;
    if (!found) throw Error("Execução não encontrada.");
    auto dir = found->str("path");
    if (dir != "Notae/Resultados/" + n.id + "/" + check_id(a.word(1))) throw Error("Caminho de execução inválido.");
    auto name = a.word(2, "stdout.txt");
    if (name != files::name(name) || name.empty()) throw Error("Nome de arquivo inválido.");
    auto path = dir + "/" + name;
    bool allowed = name == "stdout.txt" || name == "stderr.txt" || name == "execucao.json";
    if (auto files = found->find("files"))
        for (auto& f : files->items())
            if (f.text() == path) allowed = true;
    if (!allowed || !files::is_file(safe(root, path))) throw Error("Resultado indisponível.");
    Result r;
    if (name.ends_with(".txt") || name.ends_with(".json")) {
        if (c.interactive && name.ends_with(".txt"))
            r.open = c.project + "/" + path;
        else
            r.text = files::read(safe(root, path));
    } else
        r.view = safe(root, path);
    return r;
}
Json json_note(const Note& n) {
    return Json::object()
        .set("id", n.id)
        .set("path", n.path)
        .set("title", n.title)
        .set("type", n.type)
        .set("format", n.format)
        .set("reference", n.reference)
        .set("tags", n.tags)
        .set("created", n.created)
        .set("diary", n.diary)
        .set("page", n.page)
        .set("epistemic", n.epistemic)
        .set("legacy", n.legacy)
        .set("missing", n.missing)
        .set("problema", n.problem)
        .set("archived", n.archived)
        .set("modified", n.modified);
}
}  // namespace

std::string publishable(std::string_view raw, std::string_view format) { return clean_body(raw, format); }

const std::vector<std::pair<std::string, std::string>>& types() {
    static const std::vector<std::pair<std::string, std::string>> t = {{"nota", "Nota"},
                                                                       {"atomica", "Nota atômica"},
                                                                       {"aleatoria", "Nota avulsa"},
                                                                       {"post-it", "Post-it"},
                                                                       {"citacao", "Citação"},
                                                                       {"tabela", "Tabela"},
                                                                       {"formula", "Fórmula"},
                                                                       {"codigo", "Código"},
                                                                       {"ensaio", "Ensaio"},
                                                                       {"tecnica", "Nota técnica"},
                                                                       {"informacao", "Informação"},
                                                                       {"pensamento", "Pensamento"},
                                                                       {"traducao", "Tradução"},
                                                                       {"poema", "Poema"},
                                                                       {"fichamento", "Fichamento"},
                                                                       {"tarefa", "Lista de tarefas"},
                                                                       {"diario", "Diário de pesquisa"},
                                                                       {"indice", "Índice vivo"},
                                                                       {"decisao", "Decisão metodológica"}};
    return t;
}
const std::vector<std::pair<std::string, std::string>>& states() {
    // Situations are written in lower case, like every other situation (docs/DESIGN.md, 3.3).
    static const std::vector<std::pair<std::string, std::string>> values = {{"nao-classificada", "não classificada"},
                                                                            {"hipotese", "hipótese"},
                                                                            {"em-verificacao", "em verificação"},
                                                                            {"confirmado", "confirmado"},
                                                                            {"refutado", "refutado"},
                                                                            {"especulacao", "especulação"}};
    return values;
}
std::string state_label(std::string_view code) {
    for (auto& [id, label] : states())
        if (id == code) return label;
    return std::string(code);
}
std::vector<Note> diary_decisions(const Workspace& w, const std::string& p, const Note& n) {
    std::vector<Note> out;
    if (n.type != "diario" || n.diary.empty()) return out;
    for (auto& other : list(w, p))
        if (other.type == "decisao" && other.diary == n.diary && !other.archived) out.push_back(other);
    return out;
}
std::vector<Note> index_members(const Workspace& w, const std::string& p, const Note& n) {
    if (n.type != "indice") return {};
    auto filter = parse_filter(n.data.str("filter"));
    std::vector<Note> out;
    for (auto& other : list(w, p))
        if (!other.legacy && !other.missing && !other.archived && other.type != "indice" && other.id != n.id &&
            matches(other, filter)) {
            if (filter.has("etiqueta")) {
                bool exact = false;
                for (auto& tag : text::split(other.tags, ','))
                    if (text::plain(text::trim(tag)) == text::plain(filter.get("etiqueta"))) exact = true;
                if (!exact) continue;
            }
            out.push_back(other);
        }
    return out;
}
std::string mirror_notice(const Workspace& w, const std::string& p) {
    try {
        Context c{const_cast<Workspace&>(w), p, false};
        auto r = verify_mirrors(c, {});
        int stale = 0;
        for (auto& row : r.rows)
            if (row.size() > 1 && row[1] != "atual") ++stale;
        return stale ? text::count(stale, "espelho", "espelhos") + " Notae " + (stale == 1 ? "requer" : "requerem") +
                           " revisão. notae verifica"
                     : "";
    } catch (const std::exception&) {
        return "Espelhos Notae: verificação indisponível. notae verifica";
    }
}
const std::vector<std::pair<std::string, std::string>>& formats() {
    static const std::vector<std::pair<std::string, std::string>> f = {
        {"org", "Org"}, {"markdown", "Markdown"}, {"latex", "LaTeX"}};
    return f;
}
std::string type_label(std::string_view key) {
    for (auto& [k, label] : types())
        if (k == key) return label;
    return std::string(key);
}
std::string format_label(std::string_view key) {
    for (auto& [k, label] : formats())
        if (k == key) return label;
    return key == "texto" ? "Texto" : std::string(key);
}
std::vector<Note> list(const Workspace& w, const std::string& p) {
    auto root = w.project_path(p);
    auto result = managed(root);
    std::set<std::string> paths;
    for (auto& n : result) paths.insert(n.path);
    for (auto& d : w.documents(p, "Notae")) {
        if (paths.count(d.path) || format_for(d.path).empty() || text::starts_with(d.path, "Notae/Versoes/") ||
            text::starts_with(d.path, "Notae/Resultados/"))
            continue;
        Note n;
        n.legacy = true;
        n.path = d.path;
        n.title = d.title;
        n.type = inferred_type(d.path);
        n.reference = inferred_reference(d.path);
        n.format = format_for(d.path);
        n.modified = d.modified;
        result.push_back(std::move(n));
    }
    std::sort(result.begin(), result.end(), [](auto& a, auto& b) {
        if (a.archived != b.archived) return !a.archived;
        return a.path < b.path;
    });
    return result;
}
std::vector<Note> unreadable(const Workspace& w, const std::string& p) {
    std::vector<Note> valid, broken;
    scan(w.project_path(p), valid, &broken);
    return broken;
}
Note get(const Workspace& w, const std::string& p, std::string_view id) { return get_managed(w.project_path(p), id); }
std::vector<std::string> links(const Note& n) {
    std::vector<std::string> out;
    if (auto j = n.data.find("links"))
        for (auto& x : j->items())
            if (x.kind() == Json::Kind::String) out.push_back(x.text());
    return out;
}
std::vector<Note> backlinks(const Workspace& w, const std::string& p, std::string_view id) {
    std::vector<Note> out;
    for (auto& n : managed(w.project_path(p))) {
        auto all = links(n);
        if (std::find(all.begin(), all.end(), id) != all.end()) out.push_back(n);
    }
    return out;
}
std::vector<Task> tasks(const Workspace& w, const std::string& p, std::string_view id) {
    Agenda agenda(w.project_path(p));
    agenda.load();
    std::vector<Task> out;
    for (auto& e : agenda.entries()) {
        if (e.note_links.empty()) continue;
        if (!id.empty() && std::find(e.note_links.begin(), e.note_links.end(), id) == e.note_links.end()) continue;
        out.push_back({e, e.note_links});
    }
    return out;
}
std::vector<Event> history(const Workspace& w, const std::string& p, std::string_view id) {
    std::vector<Event> out;
    for (auto& n : managed(w.project_path(p))) {
        if (!id.empty() && id != n.id) continue;
        if (auto events = n.data.find("events"))
            for (auto& e : events->items()) out.push_back({e.str("date"), n.id, n.title, e.str("action")});
    }
    // Current dates are derived from the actual Agenda, never copied into metadata.
    for (auto& t : tasks(w, p, id))
        for (auto& n : t.notes)
            if (id.empty() || id == n)
                out.push_back({t.entry.date.iso() + (t.entry.time ? "T" + format_time(*t.entry.time) : ""), n,
                               t.entry.title,
                               std::string(t.entry.done       ? "Agenda concluída: "
                                           : t.entry.deadline ? "Data limite: "
                                                              : "Agenda prevista: ") +
                                   t.entry.title});
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.date > b.date; });
    return out;
}
bool matches(const Note& n, const Arguments& a) {
    auto contains = [&](std::string_view opt, std::string value) {
        return !a.has(opt) || text::plain(value).find(text::plain(a.get(opt))) != std::string::npos;
    };
    if (a.has("tipo") && n.type != kind(a.get("tipo"))) return false;
    if (a.has("formato") && n.format != (a.get("formato") == "texto" ? "texto" : format(a.get("formato"))))
        return false;
    if (a.has("referencia") && n.reference != a.get("referencia")) return false;
    if (a.has("ativas") && n.archived) return false;
    if (a.has("arquivadas") && !n.archived) return false;
    if (a.has("legadas") && !n.legacy) return false;
    if (a.has("estado") && n.epistemic != epistemic(a.get("estado"))) return false;
    const auto date = n.diary.empty() ? n.created.substr(0, 10) : n.diary;
    if (a.has("de")) {
        auto d = Date::parse(a.get("de"), Moment::now().date);
        if (!d) throw Error("Data inicial inválida.");
        if (date.empty() || date < d->iso()) return false;
    }
    if (a.has("ate")) {
        auto d = Date::parse(a.get("ate"), Moment::now().date);
        if (!d) throw Error("Data final inválida.");
        if (date.empty() || date > d->iso()) return false;
    }
    if (a.has("escolha")) {
        auto d = n.data.find("decision");
        if (!d || d->str("choice") != a.get("escolha")) return false;
    }
    return contains("etiqueta", n.tags) && contains("busca", n.title + " " + n.id + " " + n.path + " " + n.tags);
}
Arguments parse_filter(std::string_view expr) {
    Arguments a;
    for (auto part : text::split(expr, ';')) {
        part = text::trim(part);
        if (part.empty()) continue;
        auto eq = part.find('=');
        if (eq == std::string::npos) {
            if (part == "ativas" || part == "arquivadas" || part == "legadas")
                a.options[part] = "sim";
            else
                a.options["busca"] = part;
        } else {
            auto key = text::plain(text::trim(part.substr(0, eq))), val = text::trim(part.substr(eq + 1));
            if (key != "tipo" && key != "formato" && key != "referencia" && key != "etiqueta" && key != "busca" &&
                key != "agenda" && key != "estado" && key != "de" && key != "ate" && key != "escolha")
                throw Error("Filtro Notae desconhecido: " + key + ".");
            if (val.empty()) throw Error("Informe " + key + ".");
            if (key == "estado") epistemic(val);
            if ((key == "de" || key == "ate") && !Date::parse(val, Moment::now().date)) throw Error("Data inválida.");
            if (key == "tipo") kind(val);
            if (key == "formato" && val != "texto") format(val);
            a.options[key] = val;
        }
    }
    return a;
}
std::string marker(std::string_view id) { return "{{notae:" + check_id(id) + "}}"; }
std::vector<std::string> agenda_event(const std::string& root, const Entry& e, std::string action) {
    std::vector<std::string> changed;
    for (const auto& id : e.note_links) {
        if (!files::is_file(safe(root, metadata(id)))) continue;
        auto n = get_managed(root, id);
        save(root, n, action);
        changed.push_back(metadata(id));
    }
    return changed;
}
std::vector<std::string> note_edited(const std::string& root, const std::string& path) {
    if (!text::starts_with(path, "Notae/")) return {};
    for (auto& n : managed(root))
        if (n.path == path) {
            if (n.data.str("epistemic") == "confirmado" && n.epistemic != "confirmado") {
                n.data.set("epistemic", "em-verificacao");
                n.data.erase("confirmed_sha256");
            }
            save(root, n, "Edição do conteúdo");
            return {metadata(n.id)};
        }
    return {};
}
std::string register_linked(const std::string& root, const std::string& path, const std::string& title,
                            const std::string& type, const std::string& ref) {
    validate_body_path(root, path);
    auto id = choose_id(root, "", title);
    auto data = initial(id, path, title, type, ref, "", "", "");
    files::make_directories(safe(root, registry));
    files::write_new(safe(root, metadata(id)), data.dump() + "\n");
    return metadata(id);
}
std::vector<Command> commands() {
    const std::vector<Option> common = {{"id", "", "<id>", "identificador estável"},
                                        {"tipo", "", "<tipo>", "tipo da nota"},
                                        {"etiquetas", "", "<lista>", "etiquetas separadas por vírgulas"},
                                        {"referencia", "", "<chave>", "referência da Bibliotheca"},
                                        {"pagina", "", "<local>", "página ou localização de citação"}};
    auto create_opts = common;
    create_opts.insert(create_opts.end(), {{"formato", "", "<formato>", "org, markdown ou latex"},
                                           {"agenda", "", "<id>", "vincula à entrada existente"},
                                           {"texto", "", "<texto>", "conteúdo inicial"},
                                           {"abrir", "", "", "abre no editor"}});
    auto adopt_opts = common;
    adopt_opts.push_back({"titulo", "", "<título>", "título do registro"});
    std::vector<Option> calendar = {{"data", "", "<data>", "data da entrada"},
                                    {"hora", "", "<hora>", "hora"},
                                    {"prazo", "", "", "prazo em vez de agendamento"}};
    auto event = calendar;
    event.push_back({"tipo", "", "<tipo>", "nota, tarefa, reunião, marco, evento"});
    const std::vector<Option> policy = {{"rigor", "", "", "somente notas confirmadas"},
                                        {"provisorias", "", "", "aceita material não validado explicitamente"}};
    auto output = policy;
    output.push_back({"saida", "", "<caminho>", "arquivo novo em Scriptorium/Exportacoes"});
    return {{"notae resultado",
             "",
             "<id> <execução> [arquivo]",
             "Abre log ou artefato produzido",
             {},
             Scope::Everywhere,
             open_result},
            {"notae executa",
             "",
             "<id>",
             "Executa um bloco Python ou R em sandbox local",
             {{"linguagem", "", "<linguagem>", "python ou r"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return run_note(c, a, false); }},
            {"notae renderiza",
             "",
             "<id>",
             "Renderiza uma fórmula LaTeX em PDF isolado",
             {{"abrir", "", "", "abre o PDF após renderização"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return run_note(c, a, true); }},
            {"notae estado",
             "",
             "<id> <estado>",
             "Registra estado epistêmico e motivo",
             {{"motivo", "", "<texto>", "justificativa da avaliação"}},
             Scope::Everywhere,
             set_state},
            {"notae estados",
             "",
             "",
             "Lista os estados epistêmicos",
             {},
             Scope::Everywhere,
             [](Context&, const Arguments&) {
                 Result r;
                 r.heads = {"Código", "Estado"};
                 r.json = Json::array();
                 for (auto& [id, label] : states()) {
                     r.rows.push_back({id, label});
                     r.json.push(Json::object().set("id", id).set("label", label));
                 }
                 return r;
             }},
            {"notae ancora",
             "",
             "<id>",
             "Ancora nota a uma versão preservada da fonte",
             {{"pagina", "", "<n>", "página física do PDF"},
              {"paragrafo", "", "<n>", "parágrafo de texto separado por linhas vazias"},
              {"tempo", "", "<segundos>", "segundos ou HH:MM:SS"},
              {"versao", "", "<arquivo>", "nome de versão anterior"}},
             Scope::Everywhere,
             anchor},
            {"notae evidencia",
             "",
             "<id>",
             "Abre a evidência ancorada e verifica integridade",
             {},
             Scope::Everywhere,
             evidence},
            {"notae versao salva",
             "",
             "<id> <descrição>",
             "Preserva uma versão do conteúdo",
             {},
             Scope::Everywhere,
             snapshot},
            {"notae versao lista", "", "<id>", "Lista versões preservadas", {}, Scope::Everywhere, snapshot_list},
            {"notae versao abre",
             "",
             "<id> <versão>",
             "Lê uma versão preservada",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return snapshot_open(c, a, false); }},
            {"notae versao restaura",
             "",
             "<id> <versão>",
             "Restaura preservando o conteúdo corrente",
             {{"confirmar", "", "", "autoriza restauração"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return snapshot_open(c, a, true); }},
            {"notae espelha", "", "<manuscrito>", "Cria espelho rastreável de chamadas Notae", output,
             Scope::Everywhere, [](Context& c, const Arguments& a) { return mirror(c, a, false); }},
            {"notae verifica",
             "",
             "[manuscrito]",
             "Verifica atualização e integridade dos espelhos",
             {},
             Scope::Everywhere,
             verify_mirrors},
            {"notae sincroniza",
             "",
             "<manuscrito>",
             "Atualiza um espelho gerenciado sem alterar original",
             {{"saida", "", "<caminho>", "espelho registrado"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return mirror(c, a, true); }},
            {"notae indice",
             "",
             "<título>",
             "Cria índice vivo de notas",
             {{"id", "", "<id>", "identificador"}, {"filtro", "", "<expressão>", "tipo, etiqueta, estado, período"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto b = a;
                 b.options["tipo"] = "indice";
                 return create(c, b);
             }},
            {"notae indice lista",
             "",
             "<id>",
             "Avalia os membros atuais de um índice vivo",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto n = get_managed(project(c), a.word(0));
                 if (n.type != "indice") throw Error("Não é índice vivo.");
                 Result r;
                 r.heads = {"ID", "Título", "Estado"};
                 r.json = Json::array();
                 for (auto& m : index_members(c.workspace, c.project, n)) {
                     r.rows.push_back({m.id, m.title, state_label(m.epistemic)});
                     r.json.push(Json::object().set("id", m.id).set("title", m.title).set("epistemic", m.epistemic));
                 }
                 if (c.interactive) r.open = c.project + "/nota-ficha/" + n.id;
                 return r;
             }},
            {"notae captura",
             "",
             "<texto>",
             "Captura pensamento, post-it ou tarefa sem navegar",
             {{"tipo", "", "<tipo>", "post-it, pensamento, tarefa"},
              {"texto", "", "<texto>", "corpo opcional"},
              {"etiquetas", "", "<lista>", "etiquetas"},
              {"referencia", "", "<chave>", "referência em leitura"},
              {"data", "", "<data>", "data para tarefa"},
              {"prazo", "", "", "marca tarefa como prazo"}},
             Scope::Everywhere,
             capture_note},
            {"notae decisao",
             "",
             "<título>",
             "Registra decisão metodológica datada",
             {{"escolha", "", "<escolha>", "adotar, descartar ou revisar"},
              {"motivo", "", "<texto>", "justificativa obrigatória"},
              {"data", "", "<data>", "data do diário"},
              {"evidencia", "", "<id>", "nota relacionada"},
              {"etiquetas", "", "<lista>", "etiquetas"}},
             Scope::Everywhere,
             decision},
            {"notae nova", "", "<título>", "Cria nota gerenciada com conteúdo em arquivo de texto", create_opts,
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 if (kind(a.get("tipo", "nota")) == "diario" || kind(a.get("tipo", "nota")) == "decisao" ||
                     kind(a.get("tipo", "nota")) == "indice")
                     throw Error("Use notae diario, notae decisao ou notae indice.");
                 return create(c, a);
             }},
            {"notae adota", "", "<caminho>", "Incorpora uma nota anterior, sem alterar seu conteúdo", adopt_opts,
             Scope::Everywhere, adopt},
            {"notae altera",
             "",
             "<id>",
             "Altera a ficha da nota",
             {{"titulo", "", "<título>", "título"},
              {"tipo", "", "<tipo>", "tipo"},
              {"etiquetas", "", "<lista>", "etiquetas"},
              {"pagina", "", "<local>", "localização da citação"},
              {"filtro", "", "<expressão>", "filtro persistente do índice"}},
             Scope::Everywhere,
             alter},
            {"notae lista",
             "",
             "",
             "Lista e filtra notas do projeto",
             {{"tipo", "", "<tipo>", "tipo da nota"},
              {"formato", "", "<formato>", "formato"},
              {"referencia", "", "<chave>", "fonte bibliográfica"},
              {"etiqueta", "", "<texto>", "etiqueta"},
              {"busca", "", "<texto>", "título, ID ou caminho"},
              {"ativas", "", "", "oculta arquivadas"},
              {"arquivadas", "", "", "somente arquivadas"},
              {"legadas", "", "", "somente legadas"},
              {"estado", "", "<estado>", "estado epistêmico"},
              {"de", "", "<data>", "início do período"},
              {"ate", "", "<data>", "fim do período"},
              {"escolha", "", "<escolha>", "decisão metodológica"},
              {"agenda", "", "<id>", "vinculadas à entrada"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 project(c);
                 Result r;
                 r.heads = {"ID", "Tipo", "Título", "Formato", "Situação", "Estado epistêmico", "Etiquetas", "Arquivo"};
                 r.json = Json::array();
                 std::set<std::string> filter;
                 if (a.has("agenda")) {
                     Agenda agenda(c.workspace.project_path(c.project));
                     agenda.load();
                     auto e = agenda.find(a.get("agenda"));
                     if (!e) throw Error("Entrada não encontrada.");
                     filter.insert(e->note_links.begin(), e->note_links.end());
                 }
                 std::vector<Note> all = list(c.workspace, c.project);
                 if (!a.has("agenda"))
                     for (Note& n : unreadable(c.workspace, c.project)) all.push_back(std::move(n));
                 for (auto& n : all)
                     if ((!n.problem.empty() || matches(n, a)) && (!a.has("agenda") || filter.count(n.id))) {
                         r.rows.push_back({n.id, type_label(n.type), n.title, format_label(n.format),
                                           !n.problem.empty() ? "ilegível"
                                           : n.legacy         ? "legada"
                                           : n.missing        ? "ausente"
                                           : n.archived       ? "arquivada"
                                                              : "ativa",
                                           n.problem.empty() ? state_label(n.epistemic) : "", n.tags, n.path});
                         r.json.push(json_note(n));
                     }
                 if (c.interactive) {
                     r.message = text::count(r.rows.size(), "nota", "notas") + ". Use b para filtrar no catálogo.";
                     r.open = c.project + "/notae";
                     r.notae_filter = a;
                 }
                 return r;
             }},
            {"notae ficha",
             "",
             "<id>",
             "Abre a ficha da nota",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto root = project(c);
                 auto n = get_managed(root, a.word(0));
                 Result r;
                 r.open = c.project + "/nota-ficha/" + n.id;
                 return r;
             }},
            {"notae abre",
             "",
             "<id>",
             "Abre o conteúdo no leitor",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto root = project(c);
                 auto n = get_managed(root, a.word(0));
                 if (n.missing) throw Error("Arquivo ausente.");
                 Result r;
                 r.open = c.project + "/" + n.path;
                 return r;
             }},
            {"notae edita",
             "",
             "<id>",
             "Edita o conteúdo no editor configurado",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto root = project(c);
                 auto n = get_managed(root, a.word(0));
                 if (n.missing) throw Error("Arquivo ausente.");
                 Result r;
                 r.edit = safe(root, n.path);
                 return r;
             }},
            {"notae arquiva",
             "",
             "<id>",
             "Arquiva sem excluir a nota",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return archive(c, a, true); }},
            {"notae restaura",
             "",
             "<id>",
             "Restaura a nota arquivada",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return archive(c, a, false); }},
            {"notae vincula",
             "",
             "<id> <outra-nota>",
             "Vincula duas notas",
             {{"remove", "", "", "remove vínculo"}},
             Scope::Everywhere,
             link_note},
            {"notae vincula-agenda",
             "",
             "<id> <entrada>",
             "Vincula a nota a uma entrada existente",
             {},
             Scope::Everywhere,
             link_agenda},
            {"notae tarefa", "", "<id> [assunto]", "Agenda uma tarefa associada à nota", calendar, Scope::Everywhere,
             [](Context& c, const Arguments& a) { return schedule(c, a, true); }},
            {"notae agenda", "", "<id> [assunto]", "Cria compromisso vinculado à nota", event, Scope::Everywhere,
             [](Context& c, const Arguments& a) { return schedule(c, a, false); }},
            {"notae tarefas",
             "",
             "[id]",
             "Lista as entradas vinculadas do projeto",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 project(c);
                 Result r;
                 r.heads = {"Entrada", "Data", "Nota", "Assunto", "Situação"};
                 r.json = Json::array();
                 for (auto& t : tasks(c.workspace, c.project, a.word(0))) {
                     r.rows.push_back({t.entry.id, t.entry.date.br(), text::join(t.notes, ", "), t.entry.title,
                                       t.entry.done     ? "concluída"
                                       : t.entry.open() ? "aberta"
                                                        : "prevista"});
                     r.json.push(Json::object()
                                     .set("id", t.entry.id)
                                     .set("date", t.entry.date.iso())
                                     .set("notes", text::join(t.notes, ", "))
                                     .set("title", t.entry.title)
                                     .set("kind", std::string(kind_label(t.entry.kind)))
                                     .set("deadline", t.entry.deadline)
                                     .set("done", t.entry.done));
                 }
                 if (c.interactive) r.open = c.project + "/nota-tarefas" + (a.words.empty() ? "" : "/" + a.word(0));
                 return r;
             }},
            {"notae historico",
             "",
             "[id]",
             "Lista a linha do tempo do Notae",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 project(c);
                 Result r;
                 r.heads = {"Data", "Nota", "Evento"};
                 r.json = Json::array();
                 for (auto& e : history(c.workspace, c.project, a.word(0))) {
                     r.rows.push_back({e.date, e.id, e.action});
                     r.json.push(Json::object().set("date", e.date).set("id", e.id).set("action", e.action));
                 }
                 if (c.interactive) r.open = c.project + "/nota-historico" + (a.words.empty() ? "" : "/" + a.word(0));
                 return r;
             }},
            {"notae diario",
             "",
             "[data]",
             "Abre ou cria a entrada diária da pesquisa",
             {{"formato", "", "<formato>", "org, markdown ou latex"}, {"abrir", "", "", "abre no editor"}},
             Scope::Everywhere,
             diary},
            {"notae registra",
             "",
             "<id>",
             "Registra uma edição feita fora do Studium",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto root = project(c);
                 auto n = get_managed(root, a.word(0));
                 (void)read_body(root, n);
                 if (n.data.str("epistemic") == "confirmado" && n.epistemic != "confirmado") {
                     n.data.set("epistemic", "em-verificacao");
                     n.data.erase("confirmed_sha256");
                 }
                 save(root, n, "Edição externa registrada");
                 auto paths = bib::note_edited(root, n.path);
                 paths.push_back(n.path);
                 paths.push_back(metadata(n.id));
                 record_change(c, "Notae: edição de " + n.id, paths);
                 return done(n, "Edição registrada.", c.project);
             }},
            {"notae chamada",
             "",
             "<id>",
             "Mostra o identificador de inclusão no manuscrito",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto root = project(c);
                 auto n = get_managed(root, a.word(0));
                 Result r;
                 r.text = marker(n.id);
                 r.message = c.interactive ? r.text : "";
                 return r;
             }},
            {"notae trecho", "", "<id>", "Mostra o conteúdo reutilizável no formato original", policy, Scope::Shell,
             [](Context& c, const Arguments& a) {
                 auto root = project(c);
                 auto n = get_managed(root, a.word(0));
                 Result r;
                 r.text = snippet(c.workspace, c.project, root, n, n.format, a);
                 return r;
             }},
            {"notae compila", "", "<manuscrito>", "Expande chamadas Notae em uma cópia, sem executar código", output,
             Scope::Everywhere, compile},
            {"notae tipos", "", "", "Lista os tipos de nota", {}, Scope::Everywhere, [](Context&, const Arguments&) {
                 Result r;
                 r.heads = {"Código", "Tipo"};
                 r.json = Json::array();
                 for (auto& [k, l] : types()) {
                     r.rows.push_back({k, l});
                     r.json.push(Json::object().set("id", k).set("label", l));
                 }
                 return r;
             }}};
}
}  // namespace studium::notae
