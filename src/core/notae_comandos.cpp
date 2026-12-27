// The commands of the Notae: notae nova, adota, altera, arquiva, liga, agenda, diario, ancora, evidencia, versoes,
// espelho, captura, decisao and their kin.
#include "core/notae.hpp"
#include "core/alteracao.hpp"
#include "core/notae_interno.hpp"
#include "core/bibliotheca.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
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

using namespace records;

namespace {

Result create(Context& c, const Arguments& a, std::string diary = {}) {
    auto root = project(c);
    auto title = single_line(a.rest(), "Título", 160);
    auto t = kind(a.get("tipo", "nota")), f = format(a.get("formato", "org"));
    // The model the text starts from (NOT-005): named, or the person's own for the type. Chosen before anything is
    // written, so that a model that cannot be used leaves everything as it was.
    std::optional<Model> model;
    if (a.has("modelo")) {
        if (a.has("texto")) throw UsageError("Use --modelo ou --texto, não os dois.");
        model = named_model(c.workspace, a.get("modelo"), a.has("formato") ? f : "");
        if (a.has("tipo") && t != model->type)
            throw Error("O modelo " + model->name + " faz notas do tipo " + type_label(model->type) + ".");
        t = model->type;
        f = model->format;
        if (model->file.empty()) model.reset();  // the Studium's own text: written below as always
    } else if (!a.has("texto")) {
        model = type_model(c.workspace, t, f);
    }
    auto ref = validate_ref(c, a.get("referencia")), tags = normalize_tags(a.get("etiquetas")),
         page = page_value(a.get("pagina"));
    validate_citation(t, ref);
    // Where a quick capture was taken from (NOT-007): a text of the project, kept as written.
    std::string origin;
    if (a.has("origem")) {
        origin = single_line(a.get("origem"), "Origem", 400);
        if (origin.find("..") != std::string::npos || origin.front() == '/' || !files::exists(safe(root, origin)))
            throw Error("Origem: um arquivo do projeto, como Scriptorium/capitulo-1.org.");
    }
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
    std::optional<Date> due;
    if (t == "decisao") {
        auto choice = a.get("escolha"), reason = single_line(a.get("motivo"), "Motivo", 1000);
        if (choice != "adotar" && choice != "descartar" && choice != "revisar")
            throw Error("Escolha: adotar, descartar ou revisar.");
        auto evidence = a.get("evidencia");
        if (!evidence.empty()) (void)get_managed(root, evidence);
        Json decided = Json::object().set("choice", choice).set("reason", reason).set("evidence", evidence);
        // What else the decision weighed and what it bears on (NOT-007).
        if (a.has("alternativas"))
            decided.set("alternatives", single_line(a.get("alternativas"), "Alternativas", 1000));
        if (a.has("hipotese")) decided.set("hypothesis", investigatio_id(a, "hipotese"));
        if (a.has("objetivo")) decided.set("objective", investigatio_id(a, "objetivo"));
        if (a.has("experimento")) decided.set("experiment", investigatio_id(a, "experimento"));
        if (a.has("prazo")) {
            due = Date::parse(a.get("prazo"), Moment::now().date);
            if (!due) throw UsageError("Prazo não reconhecido: " + a.get("prazo") + ".");
            decided.set("due", due->iso());
        }
        data.set("decision", decided);
        if (!evidence.empty()) {
            Json links = Json::array();
            links.push(evidence);
            data.set("links", links);
        }
    }
    if (!origin.empty()) data.set("captured_from", origin);
    std::string content;
    if (a.has("texto"))
        content = a.get("texto") + "\n";
    else if (model) {
        content = fill(*model, {{"titulo", title},
                                {"data", Moment::now().date.br()},
                                {"data_iso", Moment::now().date.iso()},
                                {"autoria", c.workspace.setting("author")},
                                {"tipo", type_label(t)},
                                {"referencia", ref},
                                {"etiquetas", tags},
                                {"pagina", page},
                                {"projeto", c.project}});
        // Which model, and which text of it: editing the model later changes no note made before.
        data.set("model",
                 Json::object().set("name", model->name).set("file", model->file).set("sha256", digest(model->text)));
    } else
        content = builtin_body(t, f);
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
    if (due) {
        try {
            changed.push_back(decision_due(root, n, *due));
        } catch (...) {
            files::remove_file(safe(root, metadata(id)));
            files::remove_file(safe(root, path));
            throw;
        }
        save(root, n, "Prazo para rever: " + due->br());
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
}  // namespace

namespace records {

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
}  // namespace records

namespace {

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
    list.push(Json::object()
                  .set("id", id)
                  .set("label", label)
                  .set("date", iso_now())
                  .set("path", path)
                  .set("sha256", hash)
                  .set("epistemic", n.epistemic));  // the state of this text: a pinned version is judged by it
    n.data.set("snapshots", list);
    return path;
}
}  // namespace
   // namespace
std::pair<std::string, std::vector<std::string>> version_for_pin(const Workspace& w, const std::string& project,
                                                                 const std::string& id, const std::string& label) {
    const std::string root = w.project_path(project);
    Note n = get_managed(root, id);
    const std::string now = digest(read_body(root, n));
    const Json list = versions(n);
    // The last version serves when it is this text in this state; a state that changed is a version of its own.
    if (!list.items().empty() && list.items().back().str("sha256") == now &&
        list.items().back().str("epistemic", n.epistemic) == n.epistemic)
        return {list.items().back().str("id"), {}};
    const std::string path = add_snapshot(root, n, label);
    try {
        save(root, n, "Versão salva: " + files::stem(path) + " — " + label);
    } catch (...) {
        files::remove_file(safe(root, path));
        throw;
    }
    return {files::stem(path), {path, metadata(n.id)}};
}

std::vector<bib::BrokenAnchor> broken_anchors(const Workspace& w, const std::string& p) {
    std::vector<bib::BrokenAnchor> out;
    std::map<std::string, bib::Record> refs;
    for (bib::Record& r : bib::list(w, p)) refs.emplace(r.key, std::move(r));
    std::vector<Note> notes;
    try {
        notes = list(w, p);
    } catch (const Error&) {
        return out;
    }
    const auto anchored = [](const Note& n) {
        const Json* a = n.data.find("anchor");
        return a && a->is_object() && !n.reference.empty() ? a : nullptr;
    };
    // The sums of the sources are read once, and only for the references some note is anchored to.
    std::set<std::string> keys;
    std::vector<bib::Record> sources;
    for (const Note& n : notes)
        if (const auto it = refs.find(n.reference); anchored(n) && it != refs.end() && keys.insert(it->first).second)
            sources.push_back(it->second);
    const auto states = bib::all_source_states(w, p, sources);
    for (const Note& n : notes) {
        const Json* a = anchored(n);
        if (!a) continue;
        const std::string file = a->str("file"), sha = a->str("sha256");
        std::string why;
        if (!refs.count(n.reference))
            why = "a referência " + n.reference + " não está no catálogo";
        else {
            bool known = false;
            for (const bib::SourceState& s : states.at(n.reference))
                if (s.file == file && s.sha256 == sha) {
                    known = true;
                    if (s.state != "íntegra") why = "a versão " + files::name(file) + " está " + s.state;
                }
            if (!known) why = "a versão " + files::name(file) + " não está entre as fontes da referência";
        }
        if (!why.empty()) out.push_back({n.id, n.reference, file, why});
    }
    return out;
}

Result linked_note(Context& c, const Arguments& a, bool essay) {
    const std::string r = project(c);
    const bib::Record rec = bib::get(c.workspace, c.project, a.word(0));
    if (rec.legacy) throw Error("Registro legado sem fonte. Use referencia adota <chave> --arquivo <caminho>.");
    auto title = a.rest(1);
    if (title.empty() || text::has_control(title)) throw Error("Informe o título do texto.");
    auto dir = "Notae/Referencias/" + rec.key + (essay ? "/Ensaios" : "/Notas");
    files::make_directories(files::safe(r, dir));
    auto slug = text::slug(title);
    if (slug.empty()) throw Error("Título sem identificador válido.");
    auto rel = dir + "/" + slug + ".org";
    files::write_new(files::safe(r, rel),
                     "#+TITLE: " + title + "\n#+STUDIUM_REFERENCE: " + rec.key +
                         "\n#+STUDIUM_KIND: " + (essay ? "ensaio" : "nota") + "\n#+STUDIUM_VISIBILITY: private\n\n" +
                         (essay ? "* Tese\n\n* Argumentação\n\n* Evidências e discussão\n\n* Conclusão\n"
                                : "* Observações\n\n* Questões\n") +
                         "\n");
    std::string registration;
    try {
        registration = register_linked(r, rel, title, essay ? "ensaio" : "nota", rec.key);
    } catch (...) {
        files::remove_file(files::safe(r, rel));
        throw;
    }
    // The line of the reference's history ("nota criada: ..."), as for a note made by notae nova --referencia.
    std::vector<std::string> changed = {rel};
    for (std::string& timeline : bib::note_created(r, rel, title)) changed.push_back(std::move(timeline));
    changed.push_back(registration);
    record_change(c, "Notae: " + title, changed);
    Result x;
    x.changed = true;
    x.message = "Texto vinculado: " + rel;
    if (a.has("abrir")) x.edit = files::safe(r, rel);
    return x;
}

namespace {

Result snapshot(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto label = single_line(a.rest(1), "Descrição da versão", 160);
    auto path = add_snapshot(root, n, label);
    // NOT-004: why this version, when the person says it.
    if (a.has("motivo")) {
        Json list = versions(n);
        Json kept = Json::array();
        for (size_t i = 0; i < list.items().size(); ++i) {
            Json v = list.items()[i];
            if (i + 1 == list.items().size()) v.set("reason", single_line(a.get("motivo"), "Motivo", 500));
            kept.push(std::move(v));
        }
        n.data.set("snapshots", kept);
    }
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
    r.heads = {"Versão", "Data", "Descrição", "Motivo", "SHA-256", "Nos espelhos"};
    r.json = versions(n);
    const auto mirrors = mirrors_using(c.workspace.project_path(c.project), n.id);
    for (auto& v : r.json.items()) {
        std::vector<std::string> where;
        for (const auto& [mirror, sha] : mirrors)
            if (sha == v.str("sha256")) where.push_back(mirror);
        const std::optional<Date> d = Date::parse(v.str("date").substr(0, 10), Moment::now().date);
        const std::string when =
            d ? d->br() + (v.str("date").size() >= 16 ? " " + v.str("date").substr(11, 5) : "") : v.str("date");
        r.rows.push_back({v.str("id"), when, v.str("label"), v.str("reason"), v.str("sha256").substr(0, 12),
                          text::join(where, ", ")});
    }
    // The text in use now: the mirrors made from it, and those made from a text that is no version.
    const std::string now = digest(read_body(c.workspace.project_path(c.project), n));
    std::vector<std::string> other;
    for (const auto& [mirror, sha] : mirrors) {
        bool versioned = sha == now;
        for (auto& v : r.json.items()) versioned = versioned || v.str("sha256") == sha;
        if (!versioned) other.push_back(mirror);
    }
    std::vector<std::string> current;
    for (const auto& [mirror, sha] : mirrors)
        if (sha == now) current.push_back(mirror);
    r.rows.push_back({"atual", "", "o texto de agora", "", now.substr(0, 12), text::join(current, ", ")});
    if (!other.empty())
        r.message = "Espelhos feitos de um texto que não é versão nem o atual: " + text::join(other, ", ") +
                    ". notae verifica mostra o que mudou.";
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
    // Which text of each note went in (NOT-004): the versions of a note say which mirror used them.
    Json notes = Json::array();
    for (const auto& [id, sha] : rendered.used) notes.push(Json::object().set("id", id).set("sha256", sha));
    return Json::object()
        .set("schema", 1)
        .set("source", source)
        .set("target", path)
        .set("sha256", digest(rendered.content))
        .set("date", iso_now())
        .set("rigor", a.has("rigor"))
        .set("provisorias", a.has("provisorias"))
        .set("notas", std::move(notes));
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
}  // namespace

namespace records {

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
                // Which notes changed since, and which of their versions the mirror has (NOT-004).
                std::vector<std::string> moved;
                if (const Json* used = j.find("notas"))
                    for (const Json& u : used->items()) {
                        try {
                            const Note called = get_managed(root, u.str("id"));
                            if (digest(read_body(root, called)) == u.str("sha256")) continue;
                            std::string version = "um texto sem versão";
                            if (const Json* vs = called.data.find("snapshots"))
                                for (const Json& v : vs->items())
                                    if (v.str("sha256") == u.str("sha256")) version = v.str("id");
                            moved.push_back(called.id + " (o espelho tem " + version + ")");
                        } catch (const Error&) {
                            moved.push_back(u.str("id") + " (ausente)");
                        }
                    }
                if (!moved.empty()) detail = "Mudaram desde então: " + text::join(moved, ", ") + ". " + detail;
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
}  // namespace records

namespace {

Result capture_note(Context& c, const Arguments& a) {
    Arguments copy = a;
    auto type = kind(a.get("tipo", "post-it"));
    if (type != "post-it" && type != "pensamento" && type != "tarefa" && type != "fichamento")
        throw Error("Captura rápida: post-it, pensamento, tarefa ou fichamento.");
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
}  // namespace

namespace records {

Result decision(Context& c, const Arguments& a) {
    auto root = project(c);
    auto d = Date::parse(a.get("data", "hoje"), Moment::now().date);
    if (!d) throw Error("Data da decisão inválida.");
    Arguments b = a;
    b.options["tipo"] = "decisao";
    // The text says what the record says, once; afterwards it is the person's (notae decisao altera changes the
    // record, and a line of the text only while it is still as written here).
    std::string body = "Decisão: " + a.get("escolha") + "\n\nMotivo: " + a.get("motivo");
    if (a.has("alternativas")) body += "\n\nAlternativas: " + a.get("alternativas");
    if (a.has("hipotese")) body += "\n\nHipótese: " + text::upper(text::trim(a.get("hipotese")));
    if (a.has("objetivo")) body += "\n\nObjetivo: " + text::upper(text::trim(a.get("objetivo")));
    if (a.has("experimento")) body += "\n\nExperimento: " + text::upper(text::trim(a.get("experimento")));
    if (a.has("prazo"))
        if (const auto due = Date::parse(a.get("prazo"), Moment::now().date)) body += "\n\nRever em: " + due->br();
    b.options["texto"] = body;
    return create(c, b, d->iso());
}
}  // namespace records

namespace {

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
// The commands up to the 0.17.0; those of the 0.18.0 are in notae_conhecimento.cpp.
std::vector<Command> base_commands() {
    const std::vector<Option> common = {{"id", "", "<id>", "identificador estável"},
                                        {"tipo", "", "<tipo>", "tipo da nota"},
                                        {"etiquetas", "", "<lista>", "etiquetas separadas por vírgulas"},
                                        {"referencia", "", "<chave>", "referência da Bibliotheca"},
                                        {"pagina", "", "<local>", "página ou localização de citação"}};
    auto create_opts = common;
    create_opts.insert(create_opts.end(), {{"formato", "", "<formato>", "org, markdown ou latex"},
                                           {"agenda", "", "<id>", "vincula à entrada existente"},
                                           {"texto", "", "<texto>", "conteúdo inicial"},
                                           {"modelo", "", "<nome>", "um modelo seu, de notae modelos"},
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
             {{"motivo", "", "<texto>", "por que esta versão"}},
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
             {{"tipo", "", "<tipo>", "post-it, pensamento, tarefa, fichamento"},
              {"texto", "", "<texto>", "corpo opcional"},
              {"etiquetas", "", "<lista>", "etiquetas"},
              {"referencia", "", "<chave>", "referência em leitura"},
              {"origem", "", "<arquivo>", "texto do projeto de onde veio"},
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
              {"alternativas", "", "<texto>", "o que se considerou"},
              {"data", "", "<data>", "data do diário"},
              {"evidencia", "", "<id>", "nota relacionada"},
              {"hipotese", "", "<id>", "H01"},
              {"objetivo", "", "<id>", "O01"},
              {"experimento", "", "<id>", "EXP01"},
              {"prazo", "", "<data>", "quando rever: uma tarefa na agenda"},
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
              {"hipotese", "", "<id>", "decisões sobre a hipótese"},
              {"objetivo", "", "<id>", "decisões sobre o objetivo"},
              {"experimento", "", "<id>", "decisões sobre o experimento"},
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
}  // namespace
   // namespace
std::vector<Command> commands() {
    std::vector<Command> all = base_commands();
    for (Command& c : knowledge_commands()) all.push_back(std::move(c));
    return all;
}

}  // namespace studium::notae
