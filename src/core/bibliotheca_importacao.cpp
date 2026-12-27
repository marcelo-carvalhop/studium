// The ways a reference comes in: by identifier (DOI, PMID, ISBN, arXiv) with or without its source, from a PDF,
// from a whole file of another manager (BibTeX, BibLaTeX, RIS, CSL JSON), and the open-access location of a DOI.
#include "core/bibliotheca.hpp"
#include "core/alteracao.hpp"
#include "core/bibliotheca_interno.hpp"
#include "core/history.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "base/csv.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "base/error.hpp"
#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <cctype>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>

namespace studium::bib::detail {

Result preview_identifier(Context& c, const Arguments& a) {
    root(c);
    std::string note;
    auto hit = lookup_kept(c.workspace, a.word(0), a.word(1), a.has("atualiza"), a.has("sem-rede"), &note);
    Result x;
    x.json = hit.data;
    x.heads = {"Campo", "Valor"};
    for (auto& f : fields())
        if (!hit.data.str(f.name).empty()) x.rows.push_back({f.label, hit.data.str(f.name)});
    x.message = hit.provider + ": " + hit.data.str("title") + (note.empty() ? "" : " " + note);
    return x;
}
Result preview_doi(Context& c, const Arguments& a) {
    root(c);
    std::string note;
    auto hit = lookup_kept(c.workspace, "doi", a.word(0), a.has("atualiza"), a.has("sem-rede"), &note);
    Result x;
    x.json = hit.data;
    x.heads = {"Campo", "Valor"};
    for (auto& f : fields())
        if (!hit.data.str(f.name).empty()) x.rows.push_back({f.label, hit.data.str(f.name)});
    x.message = hit.provider + ": " + hit.data.str("title") + (note.empty() ? "" : " " + note);
    return x;
}
// "davis2007controller": the first author's surname, the year and the first word of the title that says something,
// as citation keys are usually written, and short even when the title is long. Without an author, the first words
// of the title.
std::string derived_key(const Record& rec) {
    static const std::set<std::string> small = {"a",  "an",  "and", "as", "da", "das", "de",  "der", "des", "die",
                                                "do", "dos", "e",   "el", "em", "for", "in",  "la",  "le",  "les",
                                                "na", "no",  "o",   "of", "on", "os",  "the", "to",  "um",  "uma"};
    std::string first = rec.get("author");
    if (const size_t joined = first.find(" and "); joined != std::string::npos) first.resize(joined);
    std::string surname =
        first.find(',') != std::string::npos ? first.substr(0, first.find(',')) : first.substr(first.rfind(' ') + 1);
    surname = text::slug(surname);
    surname.erase(std::remove(surname.begin(), surname.end(), '-'), surname.end());
    std::string year;
    const std::string date = rec.get("date");
    for (size_t i = 0; i + 4 <= date.size() && year.empty(); ++i)
        if (std::all_of(date.begin() + static_cast<long>(i), date.begin() + static_cast<long>(i) + 4,
                        [](char c) { return c >= '0' && c <= '9'; }))
            year = date.substr(i, 4);
    const std::vector<std::string> words = text::split(text::slug(rec.get("title")), '-');
    std::string word;
    for (const std::string& w : words)
        if (w.size() >= 3 && !small.count(w)) {
            word = w;
            break;
        }
    if (!surname.empty()) return (surname + year + word).substr(0, 48);
    std::vector<std::string> kept;  // without an author: the first words that say something, numbers included
    for (const std::string& w : words)
        if (!w.empty() && !small.count(w) && kept.size() < 4) kept.push_back(w);
    return text::join(kept, "-");
}
std::string unique_key(const Workspace& w, const std::string& project, std::string candidate, const Record& rec) {
    if (candidate.empty()) candidate = derived_key(rec);
    try {
        safe_key(candidate);
    } catch (const Error&) {
        candidate = text::slug(candidate).substr(0, 70);
    }
    if (candidate.empty()) candidate = "referencia";
    auto base = candidate;
    auto records = list(w, project);
    for (int n = 1; n < 10000; ++n) {
        auto k = n == 1 ? base : base.substr(0, 94) + "-" + std::to_string(n);
        if (std::none_of(records.begin(), records.end(), [&](const auto& r) { return r.key == k; }) &&
            !files::exists(path(w.project_path(project), directory(k))))
            return k;
    }
    throw Error("Não foi possível gerar chave única.");
}
void store_new(Context& c, Record& rec, const Arguments& a, std::string event) {
    auto r = root(c);
    validate(rec);
    for (auto& old : list(c.workspace, c.project))
        if (old.key == rec.key) throw Error("Chave existente: " + rec.key);
    duplicates(c.workspace, c.project, rec, a.has("duplicata"));
    if (!a.get("arquivo").empty() && !a.get("captura").empty()) throw Error("Informe somente uma fonte.");
    rec.data.set("created", iso_now()).set("retired", false).set("reading", "nao-lido");
    auto folder = path(r, directory(rec.key));
    files::make_directories(path(r, catalog));
    if (!files::make_directory(folder)) throw Error("Diretório da referência já existe.");
    try {
        std::vector<std::string> changed;
        if (!a.get("arquivo").empty() || !a.get("captura").empty()) {
            changed.push_back(source(c, rec, a.get("arquivo"), a.get("captura")));
            duplicates(c.workspace, c.project, rec, a.has("duplicata"));
        }
        save(c, rec, event + (rec.get("file").empty() ? " (fonte pendente)" : ""), changed);
    } catch (...) {
        if (!files::exists(path(r, meta(rec.key)))) files::remove_tree(folder);
        throw;
    }
}
Result import_doi(Context& c, const Arguments& a) {
    root(c);
    std::string note;
    auto hit = lookup_kept(c.workspace, "doi", a.word(0), a.has("atualiza"), a.has("sem-rede"), &note);
    Record rec;
    merge_metadata(rec, hit.data, hit.provider, false, "doi:" + a.word(0));
    rec.key = a.has("chave") ? safe_key(a.get("chave")) : unique_key(c.workspace, c.project, "", rec);
    store_new(c, rec, a, "importação por DOI: " + hit.provider);
    return result(c, rec,
                  "DOI importado: " + rec.key + (rec.get("file").empty() ? "; fonte pendente." : ".") +
                      move_away(a, a.get("arquivo")) + (note.empty() ? "" : " " + note));
}
Result import_identifier(Context& c, const Arguments& a) {
    root(c);
    std::string note;
    auto hit = lookup_kept(c.workspace, a.word(0), a.word(1), a.has("atualiza"), a.has("sem-rede"), &note);
    Record rec;
    merge_metadata(rec, hit.data, hit.provider, false, text::plain(a.word(0)) + ":" + a.word(1));
    rec.key = a.has("chave") ? safe_key(a.get("chave")) : unique_key(c.workspace, c.project, "", rec);
    store_new(c, rec, a, "importação por " + a.word(0) + ": " + hit.provider);
    return result(c, rec,
                  "Registro importado: " + rec.key + (rec.get("file").empty() ? "; fonte pendente." : ".") +
                      move_away(a, a.get("arquivo")) + (note.empty() ? "" : " " + note));
}
Result complete_doi(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    std::string kind, id;
    for (auto key : {"doi", "pmid", "isbn", "arxiv"})
        if (a.has(key)) {
            if (!kind.empty()) throw Error("Informe um identificador por consulta.");
            kind = key;
            id = a.get(key);
        }
    if (kind.empty())
        for (auto key : {"doi", "pmid", "isbn", "arxiv"})
            if (!rec.get(key).empty()) {
                kind = key;
                id = rec.get(key);
                break;
            }
    if (id.empty()) throw Error("Informe --doi, --pmid, --isbn ou --arxiv.");
    std::string note;
    auto hit = lookup_kept(c.workspace, kind, id, a.has("atualiza"), a.has("sem-rede"), &note);
    for (auto key : {"doi", "pmid", "isbn", "arxiv"})
        if (!rec.get(key).empty() && !hit.data.str(key).empty() &&
            lower_id(key, rec.get(key)) != lower_id(key, hit.data.str(key)))
            throw Error("Identificador " + std::string(key) +
                        " incompatível com o registro. Confira a ficha antes de complementar.");
    std::vector<std::string> divergent;
    auto count = merge_metadata(rec, hit.data, hit.provider, false, kind + ":" + id, &divergent);
    const std::string differs = divergent.empty()
                                    ? ""
                                    : " " + text::count(divergent.size(), "campo difere", "campos diferem") +
                                          " do que " + hit.provider + " diz (" + text::join(divergent, ", ") +
                                          "): mantidos como estão; referencia proveniencia " + rec.key +
                                          " mostra os dois valores.";
    if (!count && divergent.empty()) {
        Result x;
        x.message = "Nenhum campo vazio preenchido; dados existentes preservados." + (note.empty() ? "" : " " + note);
        return x;
    }
    validate(rec);
    duplicates(c.workspace, c.project, rec, a.has("duplicata"));
    save(c, rec,
         "complementação por " + kind + ": " + hit.provider + " (" + std::to_string(count) + " campos" +
             (divergent.empty() ? "" : ", " + std::to_string(divergent.size()) + " divergentes") + ")");
    return result(c, rec,
                  std::to_string(count) + " campos preenchidos; dados existentes preservados." + differs +
                      (note.empty() ? "" : " " + note));
}
bool valid_web_url(const std::string& url) {
    return url.size() <= 4096 && !text::has_control(url) && url.find_first_of(" \t\r\n") == std::string::npos &&
           ((text::starts_with(url, "https://") && url.size() > 8) ||
            (text::starts_with(url, "http://") && url.size() > 7));
}
Result lookup_open_access(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    auto doi = normalize_doi(rec.get("doi"));
    const char* configured = std::getenv("STUDIUM_UNPAYWALL_EMAIL");
    auto email = a.get("email", configured ? std::string(configured) : c.workspace.setting("email"));
    const size_t at = email.find('@');
    const std::string_view domain =
        at == std::string::npos ? std::string_view{} : std::string_view(email).substr(at + 1);
    const size_t dot = domain.find('.', 1);
    const bool shape = at != std::string::npos && at > 0 && domain.find('@') == std::string_view::npos &&
                       dot != std::string_view::npos && dot + 1 < domain.size() &&
                       std::none_of(email.begin(), email.end(), markup::is_space);
    if (email.size() > 254 || text::has_control(email) || !shape)
        throw Error("Informe --email ou STUDIUM_UNPAYWALL_EMAIL para consultar Unpaywall.");
    // The answer is kept (without the e-mail, which goes only in the request) and reused while valid.
    std::string note;
    const std::optional<cache::Hit> kept =
        cache::get("acesso-aberto", doi, cache::days_for(c.workspace, "acesso-aberto"));
    Json response;
    if (kept && (a.has("sem-rede") || (!kept->expired && !a.has("atualiza")))) {
        response = kept->found.data;
        note = " Dados da consulta guardada de " + kept->at.substr(0, 10) + "; --atualiza consulta de novo.";
    } else if (a.has("sem-rede")) {
        throw Error("Nenhuma consulta guardada do Unpaywall para " + doi + "; sem --sem-rede, a consulta vai à rede.");
    } else
        try {
            response = fetch_json("https://api.unpaywall.org/v2/" + encode_url(doi) + "?email=" + encode_url(email),
                                  "Unpaywall");
            cache::put("acesso-aberto", doi, {response, "Unpaywall"});
        } catch (const Error& e) {
            if (!kept) throw;
            response = kept->found.data;
            note = std::string(" A consulta falhou (") + e.what() + "); valem os dados da consulta de " +
                   kept->at.substr(0, 10) + ".";
        }
    if (!response.is_object() || lower_id("doi", val(response, "doi")) != lower_id("doi", doi) ||
        !response.find("is_oa") || response.find("is_oa")->kind() != Json::Kind::Bool)
        throw Error("Resposta Unpaywall incompatível com o DOI.");
    Json oa = Json::object()
                  .set("doi", doi)
                  .set("checked", iso_now())
                  .set("provider", "Unpaywall")
                  .set("available", response.flag("is_oa"))
                  .set("status", val(response, "oa_status"));
    if (auto best = response.find("best_oa_location"); best && best->is_object() && response.flag("is_oa")) {
        for (auto key : {"url", "url_for_pdf", "url_for_landing_page"}) {
            auto url = val(*best, key);
            if (valid_web_url(url)) oa.set(key, url);
        }
        for (auto key : {"license", "version", "host_type"}) {
            auto value = val(*best, key);
            if (value.size() <= 150) oa.set(key, value);
        }
    }
    rec.data.set("open_access", oa);
    bool located = !oa.str("url").empty() || !oa.str("url_for_pdf").empty() || !oa.str("url_for_landing_page").empty();
    save(c, rec,
         std::string("consulta Unpaywall: ") +
             (located ? "localização encontrada" : "sem localização aberta encontrada"));
    auto x = result(c, rec,
                    (located ? "Localização aberta registrada na ficha. Confira a versão antes de anexar."
                             : "Nenhuma localização aberta encontrada pelo Unpaywall.") +
                        note);
    x.json = oa;
    if (!c.interactive) {
        x.text = "Situação: " + oa.str("status", "não informada") + "\n";
        for (auto [label, field] : std::vector<std::pair<std::string, std::string>>{{"PDF", "url_for_pdf"},
                                                                                    {"Página", "url_for_landing_page"},
                                                                                    {"URL", "url"},
                                                                                    {"Versão", "version"},
                                                                                    {"Licença", "license"}})
            if (!oa.str(field).empty()) x.text += label + ": " + oa.str(field) + "\n";
    }
    return x;
}
Result open_access_location(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    auto oa = current_open_access(rec);
    if (!oa) throw Error("Consulte o Unpaywall para o DOI atual desta referência.");
    auto url = oa->str("url_for_pdf");
    if (url.empty()) url = oa->str("url_for_landing_page");
    if (url.empty()) url = oa->str("url");
    if (!valid_web_url(url)) throw Error("Nenhuma localização aberta disponível.");
    Result x;
    x.view = url;
    x.message = "Abrindo localização externa; a fonte local permanece inalterada.";
    return x;
}
Json pdf_metadata(const std::string& file) {
    Json data = Json::object();
    if (process::which("pdfinfo").empty() && process::which("pdftotext").empty())
        throw Error("Instale poppler-utils (pdfinfo e pdftotext).");
    if (!process::which("pdfinfo").empty()) {
        auto o = process::capture({"pdfinfo", file}, {{"LC_ALL", "C"}});
        if (o.ok())
            for (auto& l : text::lines(o.out)) {
                if (text::starts_with(l, "Title:")) data.set("title", text::trim(text::printable(l.substr(6))));
                if (text::starts_with(l, "Author:")) data.set("author", text::trim(text::printable(l.substr(7))));
            }
    }
    if (!process::which("pdftotext").empty()) {
        auto o = process::capture({"pdftotext", "-f", "1", "-l", "2", "-enc", "UTF-8", file, "-"});
        if (o.ok()) {
            std::set<std::string> found;
            for (std::string doi : markup::dois_in(o.out)) {
                while (!doi.empty() && (doi.back() == '.' || doi.back() == ';' || doi.back() == ':')) doi.pop_back();
                if (!doi.empty()) found.insert(text::fold(doi));
            }
            if (found.size() == 1) data.set("doi", *found.begin());
        }
    }
    return data;
}
Result import_pdf(Context& c, const Arguments& a) {
    root(c);
    auto file = local(a.word(0));
    auto st = files::stat(file);
    if (!st || !st->regular || st->link || !st->size || st->size > limit || files::extension(file) != ".pdf")
        throw Error("Selecione um arquivo PDF regular de até 64 MiB.");
    Record rec;
    if (a.has("titulo")) rec.data.set("title", a.get("titulo"));
    auto data = pdf_metadata(file);
    merge_metadata(rec, data, "PDF local");
    std::string warning;
    if (a.has("online") && !rec.get("doi").empty()) {
        try {
            auto hit = lookup(rec.get("doi"));
            if (a.has("titulo")) hit.data.erase("title");
            merge_metadata(rec, hit.data, hit.provider, true);
        } catch (const Error& e) {
            warning = " " + std::string(e.what());
        }
    }
    bool named = false;  // the title came from the name of the file, given by STU118
    if (rec.get("title").empty() && !text::trim(a.get("titulo-padrao")).empty()) {
        rec.data.set("title", text::clip(text::trim(text::printable(a.get("titulo-padrao"))), 300));
        named = true;
    }
    if (rec.get("title").empty())
        throw Error("Título não encontrado no PDF. Informe --titulo; se houver DOI, experimente --online.");
    if (rec.get("type").empty()) rec.data.set("type", "misc");
    if (a.has("tipo")) rec.data.set("type", a.get("tipo"));
    rec.key = a.has("chave") ? safe_key(a.get("chave")) : unique_key(c.workspace, c.project, "", rec);
    Arguments attach;
    attach.options["arquivo"] = file;
    if (a.has("duplicata")) attach.options["duplicata"] = "sim";
    store_new(c, rec, attach, "importação com extração de PDF");
    return result(c, rec,
                  "PDF importado: " + rec.key + "." + (named ? " O PDF não tem título: veio do nome do arquivo." : "") +
                      " Confira os metadados." + warning + move_away(a, a.word(0)));
}
Result extract_pdf(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    auto r = root(c);
    if (rec.missing || files::extension(rec.get("file")) != ".pdf")
        throw Error("A extração local requer uma fonte PDF vinculada.");
    auto data = pdf_metadata(path(r, rec.get("file")));
    auto count = merge_metadata(rec, data, "PDF local");
    std::string message = std::to_string(count) + " campos preenchidos pelo PDF.";
    if (a.has("online") && !rec.get("doi").empty()) {
        try {
            auto hit = lookup(rec.get("doi"));
            count += merge_metadata(rec, hit.data, hit.provider);
            message = std::to_string(count) + " campos preenchidos pelo PDF/DOI.";
        } catch (const Error& e) {
            message += " " + std::string(e.what());
        }
    }
    if (count) {
        validate(rec);
        duplicates(c.workspace, c.project, rec, a.has("duplicata"));
        save(c, rec, "extração de metadados PDF" + std::string(a.has("online") ? " e consulta DOI solicitada" : ""));
        return result(c, rec, message);
    }
    Result x;
    x.message = message + " Nenhuma alteração; PDF digitalizado ou metadados incompletos exigem revisão manual.";
    return x;
}
Result import_file(Context& c, const Arguments& a) {
    auto r = root(c), input = local(a.word(0));
    const files::Loaded in = files::load(input, 8 * 1024 * 1024);
    if (!in.ok() || in.bytes.empty())
        throw Error("Importação requer arquivo regular de até 8 MiB" +
                    (in.ok() || in.missing() ? std::string(".") : " (" + in.reason() + ")."));
    const std::string& raw = in.bytes;
    remember_brought(input, in);
    auto ext = files::extension(input), format = a.get("formato", ext == ".bib"    ? "biblatex"
                                                                  : ext == ".ris"  ? "ris"
                                                                  : ext == ".json" ? "csljson"
                                                                                   : "");
    if (format == "csl-json") format = "csljson";
    if (format != "bibtex" && format != "biblatex" && format != "ris" && format != "csljson")
        throw Error("Formato: bibtex, biblatex, ris ou csl-json.");
    std::string converted = raw;
    if (format != "csljson") {
        if (process::which("pandoc").empty()) throw Error("Instale pandoc para importar BibTeX, BibLaTeX ou RIS.");
        std::vector<std::string> argv = {"pandoc", "--from=" + format, "--to=csljson"};
        if (process::pandoc_sandbox()) argv.insert(argv.begin() + 1, "--sandbox");  // Pandoc 2.15 and later
        auto o = process::capture(argv, {}, raw);
        if (!o.ok())
            throw Error("Pandoc não conseguiu converter a biblioteca: " + text::clip(text::printable(o.err), 160));
        converted = o.out;
    }
    if (converted.size() > 32 * 1024 * 1024) throw Error("Biblioteca convertida muito grande; divida a importação.");
    auto items = Json::parse(converted);
    if (items.kind() != Json::Kind::Array || items.items().empty() || items.items().size() > 1000)
        throw Error("Importe entre 1 e 1000 referências por arquivo.");
    std::string archive, report;
    int imported = 0, skipped = 0;
    if (!a.has("prever")) {
        files::make_directories(path(r, "Bibliotheca/Importacoes"));
        auto base = text::slug(files::stem(input)).substr(0, 60);
        if (base.empty()) base = "biblioteca";
        std::string suffix = format == "csljson" ? ".json" : format == "ris" ? ".ris" : ".bib";
        for (int n = 1; n <= 9999; ++n) {
            archive = "Bibliotheca/Importacoes/" + base + "-" + std::to_string(n) + suffix;
            if (!files::exists(path(r, archive)) && !files::exists(path(r, archive + ".relatorio.txt"))) break;
            archive.clear();
        }
        if (archive.empty()) throw Error("Limite de importações atingido.");
        files::write_new(path(r, archive), raw);
        record_change(c, "Bibliotheca: arquivo de importação original", {archive});
    }
    Result x;
    x.heads = {"Chave original", "Resultado"};
    x.json = Json::array();
    std::vector<Record> planned;
    const long count = static_cast<long>(items.items().size());
    long seen = 0;
    for (auto& j : items.items()) {
        c.step("registros", seen++, count);
        auto id = val(j, "id");
        Record rec;
        try {
            auto data = from_csl(j);
            merge_metadata(rec, data, "Importação " + format);
            validate(rec);
            rec.key = unique_key(c.workspace, c.project, id, rec);
            auto base = rec.key;
            int suffix = 2;
            while (std::any_of(planned.begin(), planned.end(), [&](auto& old) { return old.key == rec.key; }))
                rec.key = base.substr(0, 94) + "-" + std::to_string(suffix++);
            if (j.dump().size() > 1024 * 1024) throw Error("registro individual excede 1 MiB");
            bool collision =
                std::any_of(x.rows.begin(), x.rows.end(), [&](const auto& row) { return !id.empty() && row[0] == id; });
            if (!a.has("duplicata")) {
                for (auto& old : list(c.workspace, c.project))
                    if (old.key == id) throw Error("chave já existente");
                if (collision) throw Error("chave repetida no arquivo");
                duplicates(c.workspace, c.project, rec, false);
                duplicates_in(planned, rec, false);
            }
            if (!a.has("prever")) {
                rec.data.set("import_archive", archive).set("import_id", id).set("import_metadata", j);
                Arguments no_source;
                if (a.has("duplicata")) no_source.options["duplicata"] = "sim";
                store_new(c, rec, no_source, "importação " + format);
            }
            planned.push_back(rec);
            ++imported;
            x.rows.push_back(
                {id, a.has("prever") ? "candidato: " + rec.key : "importada: " + rec.key + " (sem fonte)"});
        } catch (const Error& e) {
            ++skipped;
            x.rows.push_back({id, "ignorada: " + std::string(e.what())});
        }
        x.json.push(Json::object().set("id", x.rows.back()[0]).set("resultado", x.rows.back()[1]));
        report += text::printable(x.rows.back()[0]) + " | " + text::printable(x.rows.back()[1]) + "\n";
    }
    x.message = (a.has("prever") ? text::count(imported, "candidata", "candidatas")
                                 : text::count(imported, "importada", "importadas") + " sem fonte") +
                ", " + text::count(skipped, "ignorada", "ignoradas") + ".";
    if (!a.has("prever")) {
        auto rel = archive + ".relatorio.txt";
        files::write_new(path(r, rel), x.message + "\n" + report);
        record_change(c, "Bibliotheca: relatório de importação", {rel});
        x.changed = true;
        if (c.interactive) x.open = c.project + "/bibliotheca";
        // Moved, the file and its report are side by side in Importacoes, which says enough in one line.
        const std::string moved = imported > 0 ? move_away(a, a.word(0)) : "";
        if (text::starts_with(moved, " O arquivo saiu"))
            x.message += " O arquivo saiu de " + files::shorten(files::parent(local(a.word(0)))) +
                         " e está em Bibliotheca/Importacoes, com o relatório.";
        else
            x.message += " Relatório: " + rel + "." + moved;
    }
    return x;
}

}  // namespace studium::bib::detail
