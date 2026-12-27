// The ways the references go out: CSL JSON and RIS of one record, the CSL styles (listed and installed), and the
// export of a selection in BibTeX, BibLaTeX, RIS, CSL JSON, a bibliography by a style, or CSV.
#include "core/bibliotheca.hpp"
#include "core/alteracao.hpp"
#include "core/bibliotheca_interno.hpp"
#include "core/history.hpp"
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

Json csl(const Record& r) {
    Json out = Json::object();
    std::string type = r.get("type");
    if (type == "article")
        type = "article-journal";
    else if (type == "inproceedings")
        type = "paper-conference";
    else if (type == "incollection")
        type = "chapter";
    else if (type == "manual")
        type = "book";
    else if (type == "misc")
        type = "document";
    out.set("id", r.key).set("type", type);
    for (auto [a, b] : std::vector<std::pair<std::string, std::string>>{{"title", "title"},
                                                                        {"journal", "container-title"},
                                                                        {"booktitle", "container-title"},
                                                                        {"publisher", "publisher"},
                                                                        {"address", "publisher-place"},
                                                                        {"doi", "DOI"},
                                                                        {"isbn", "ISBN"},
                                                                        {"issn", "ISSN"},
                                                                        {"pmid", "PMID"},
                                                                        {"pmcid", "PMCID"},
                                                                        {"url", "URL"},
                                                                        {"volume", "volume"},
                                                                        {"number", "issue"},
                                                                        {"pages", "page"},
                                                                        {"edition", "edition"},
                                                                        {"language", "language"},
                                                                        {"abstract", "abstract"},
                                                                        {"tags", "keyword"},
                                                                        {"series", "collection-title"},
                                                                        {"version", "version"},
                                                                        {"eventtitle", "event-title"},
                                                                        {"location", "event-place"},
                                                                        {"chapter", "chapter-number"},
                                                                        {"note", "note"},
                                                                        {"copyright", "rights"},
                                                                        {"patentnumber", "number"}})
        if (!r.get(a).empty()) out.set(b, r.get(a));
    if (!r.get("arxiv").empty()) out.set("archive", "arXiv").set("archive_location", r.get("arxiv"));
    if (r.get("publisher").empty() && !r.get("institution").empty()) out.set("publisher", r.get("institution"));
    for (auto role : {"author", "editor", "translator"}) {
        Json people = Json::array();
        auto s = r.get(role);
        while (!s.empty()) {
            auto pos = s.find(" and ");
            auto n = text::trim(s.substr(0, pos));
            Json p = Json::object();
            auto comma = n.find(',');
            auto space = n.rfind(' ');
            if (n.size() > 1 && n.front() == '{' && n.back() == '}')
                p.set("literal", n.substr(1, n.size() - 2));
            else if (comma != std::string::npos)
                p.set("family", text::trim(n.substr(0, comma))).set("given", text::trim(n.substr(comma + 1)));
            else if (space != std::string::npos)
                p.set("family", n.substr(space + 1)).set("given", n.substr(0, space));
            else
                p.set("literal", n);
            if (!n.empty()) people.push(p);
            if (pos == std::string::npos) break;
            s = s.substr(pos + 5);
        }
        if (!people.items().empty()) out.set(role, people);
    }
    for (auto [a, b] : std::vector<std::pair<std::string, std::string>>{{"date", "issued"}, {"accessed", "accessed"}}) {
        auto s = r.get(a);
        if (s.empty()) continue;
        Json part = Json::array();
        for (auto& v : text::split(s, '-')) part.push(std::stoi(v));
        Json parts = Json::array();
        parts.push(part);
        out.set(b, Json::object().set("date-parts", parts));
    }
    return out;
}
std::string ris(const Record& r) {
    static const std::map<std::string, std::string> map = {
        {"article", "JOUR"},   {"book", "BOOK"},    {"incollection", "CHAP"}, {"inproceedings", "CPAPER"},
        {"webpage", "ELEC"},   {"thesis", "THES"},  {"report", "RPRT"},       {"patent", "PAT"},
        {"standard", "STAND"}, {"dataset", "DATA"}, {"software", "COMP"}};
    auto t = map.find(r.get("type"));
    std::string out = "TY  - " + (t == map.end() ? "GEN" : t->second) + "\nID  - " + r.key + "\n";
    for (auto [a, b] : std::vector<std::pair<std::string, std::string>>{
             {"title", "TI"},      {"journal", "JO"},  {"booktitle", "T2"}, {"date", "PY"},    {"publisher", "PB"},
             {"doi", "DO"},        {"isbn", "SN"},     {"issn", "SN"},      {"pmid", "AN"},    {"pmcid", "AN"},
             {"url", "UR"},        {"accessed", "Y2"}, {"volume", "VL"},    {"number", "IS"},  {"address", "CY"},
             {"language", "LA"},   {"abstract", "AB"}, {"arxiv", "AN"},     {"edition", "ET"}, {"note", "N1"},
             {"institution", "PB"}})
        if (!r.get(a).empty()) out += b + "  - " + r.get(a) + "\n";
    for (auto [role, code] :
         std::vector<std::pair<std::string, std::string>>{{"author", "AU"}, {"editor", "ED"}, {"translator", "A3"}}) {
        auto people = r.get(role);
        while (!people.empty()) {
            auto i = people.find(" and ");
            out += code + "  - " + people.substr(0, i) + "\n";
            if (i == std::string::npos) break;
            people = people.substr(i + 5);
        }
    }
    for (auto& tag : tags(r.get("tags"))) out += "KW  - " + tag + "\n";
    auto pages = r.get("pages");
    if (!pages.empty()) {
        auto i = pages.find('-');
        out += "SP  - " + pages.substr(0, i) + "\n";
        if (i != std::string::npos) {
            auto e = pages.find_first_not_of('-', i);
            if (e != std::string::npos) out += "EP  - " + pages.substr(e) + "\n";
        }
    }

    return out + "ER  - \n\n";
}
std::string style_id(std::string name) {
    for (auto& [label, id] : styles())
        if (text::plain(label) == text::plain(name)) return id;
    return safe_key(name);
}
Result style_list(Context& c, const Arguments&) {
    const auto r = root(c);
    Result x;
    x.heads = {"Norma", "Estilo CSL", "Situação"};
    for (auto& [name, id] : installed_styles(r))
        x.rows.push_back({name, id,
                          files::is_file(path(r, "Bibliotheca/Estilos/" + id + ".csl")) ? "disponível"
                          : name == "SBC"                                               ? "importação local"
                                                                                        : "não instalado"});
    x.json = Json::array();
    for (auto& row : x.rows)
        x.json.push(Json::object().set("norma", row[0]).set("estilo", row[1]).set("situacao", row[2]));
    if (c.interactive) x.open = c.project + "/referencia-estilos";
    return x;
}
Result style_install(Context& c, const Arguments& a) {
    auto r = root(c), id = style_id(a.word(0));
    std::string dir = "Bibliotheca/Estilos";
    files::make_directories(path(r, dir));
    auto rel = dir + "/" + id + ".csl", dest = path(r, rel);
    std::string data;
    if (a.has("arquivo"))
        data = files::read(local(a.get("arquivo")), limit);
    else {
        if (id == "sociedade-brasileira-de-computacao")
            throw Error("SBC: importe um CSL validado com --arquivo. Não há estilo oficial confirmado no repositório.");
        auto res = process::capture(
            {"curl", "-q", "--fail", "--silent", "--show-error", "--proto", "=https", "--connect-timeout", "10",
             "--max-time", "30", "--max-filesize", "2097152", "--",
             "https://raw.githubusercontent.com/citation-style-language/styles/master/" + id + ".csl"});
        if (!res.ok()) throw Error("Estilo não obtido; importe um arquivo CSL com --arquivo.");
        data = res.out;
    }
    if (data.size() > 2 * 1024 * 1024 || data.find("<style") == std::string::npos ||
        data.find("http://purl.org/net/xbiblio/csl") == std::string::npos)
        throw Error("Arquivo não reconhecido como estilo CSL.");
    files::write_new(dest, data);
    record_change(c, "Bibliotheca: estilo CSL " + id, {rel});
    Result x;
    x.changed = true;
    x.message = "Estilo instalado: " + id;
    return x;
}
// The column of a field in the CSV: its label in lower case, without accents, "_" between words ("Data do evento"
// becomes "data_do_evento"): names a script can use, in the language of the interface.
std::string column(std::string_view label) {
    std::string out;
    for (const char c : text::plain(label)) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            out += c;
        else if (c == ' ' && !out.empty() && out.back() != '_')
            out += '_';
    }
    return out;
}

Result export_records(Context& c, const Arguments& a, const Citing& citing) {
    auto r = root(c);
    auto format = a.word(0, "bibtex");
    std::string data, ext;
    Json arr = Json::array();
    int missing = 0;
    // CSV (ORD-012): the key, every field, the reading and whether the record is retired or without its source.
    csv::Rows table;
    if (format == "csv") {
        table.push_back({"chave"});
        for (const Field& f : fields()) table.back().push_back(column(f.label));
        for (const char* extra : {"leitura", "retirada", "sem_fonte"}) table.back().push_back(extra);
    }
    const Selection chosen = selection(c, a, citing);
    (void)missing;
    // The catalogue's filters narrow what was chosen; --sem-fonte here includes the pending ones, as it did in 0.16,
    // and is not the list's "only the pending ones".
    Arguments filters = a;
    filters.options.erase("sem-fonte");
    for (const Record& rec : chosen.records)
        if (matches(rec, filters)) {
            if (format == "bibtex" || format == "biblatex") {
                data += bibtex(rec, format == "biblatex");
            } else if (format == "ris") {
                data += ris(rec);
            } else if (format == "csv") {
                table.push_back({rec.key});
                for (const Field& f : fields()) table.back().push_back(rec.get(f.name));
                table.back().push_back(rec.reading());
                table.back().push_back(rec.retired() ? "sim" : "");
                table.back().push_back(rec.missing ? "sim" : "");
            } else {
                arr.push(csl(rec));
            }
        }
    csv::Written sheet;
    if (format == "bibtex" || format == "biblatex")
        ext = "bib";
    else if (format == "ris")
        ext = "ris";
    else if (format == "csv") {
        csv::Writing how;
        how.spreadsheet = a.has("planilha");
        const std::string sep = a.get("separador", ",");
        if (sep == "," || sep == ";")
            how.separator = sep[0];
        else if (sep == "tab" || sep == "\t")
            how.separator = '\t';
        else
            throw Error("Separador: \",\", \";\" ou tab.");
        sheet = csv::write(table, how);
        data = sheet.text;
        ext = "csv";
        if (how.spreadsheet) format = "planilha";
    } else if (format == "csl-json") {
        data = arr.dump() + "\n";
        ext = "json";
    } else if (format == "csl") {
        if (process::which("pandoc").empty()) throw Error("Instale pandoc para formatar bibliografias CSL.");
        auto id = style_id(a.get("estilo", "ABNT"));
        auto style = path(r, "Bibliotheca/Estilos/" + id + ".csl");
        if (!files::is_file(style)) throw Error("Estilo não instalado. Use referencia estilo instala " + id + ".");
        auto temp = path(r, "Bibliotheca/.csl-" + std::to_string(::getpid()) + ".json");
        files::write_new(temp, arr.dump());
        try {
            auto out = process::capture(
                {"pandoc", "--from=markdown", "--to=plain", "--citeproc", "--bibliography", temp, "--csl", style}, {},
                "---\nnocite: '@*'\n---\n");
            files::remove_file(temp);
            if (!out.ok()) throw Error("Pandoc: " + text::printable(out.err));
            data = out.out;
        } catch (...) {
            files::remove_file(temp);
            throw;
        }
        ext = "txt";
    } else
        throw Error("Formato: bibtex, biblatex, ris, csl-json, csl ou csv.");
    std::string rel = a.get("saida");
    if (rel.empty()) rel = "Bibliotheca/Exportacoes/referencias-" + format + "-" + Moment::now().date.iso() + "." + ext;
    if (!text::starts_with(rel, "Bibliotheca/Exportacoes/"))
        throw Error("A saída deve ficar em Bibliotheca/Exportacoes/.");
    files::make_directories(path(r, files::parent(rel)));
    files::write_new(path(r, rel), data);
    record_change(c, "Bibliotheca: exportação " + format, {rel});
    Result x;
    x.changed = true;
    x.message = "Exportado: " + rel;
    if (!chosen.notes.empty()) x.message += "; " + text::join(chosen.notes, "; ");
    if (const auto lost = losses(chosen.records, format); !lost.empty())
        x.message += "; o formato " + format + " não guarda: " + text::join(lost, ", ");
    if (format == "csl") {
        const std::string id = style_id(a.get("estilo", "ABNT"));
        x.message += "; estilo " + id + " (SHA-256 " +
                     files::sha256_of(path(r, "Bibliotheca/Estilos/" + id + ".csl")).substr(0, 12) + ")";
    }
    if (sheet.neutralized)
        x.message += "; " + text::count(sheet.neutralized, "campo recebeu", "campos receberam") +
                     " ' na frente, para a planilha não os tomar por fórmula.";
    else if (sheet.risky)
        x.message += "; " + text::count(sheet.risky, "campo começa", "campos começam") +
                     " com =, +, - ou @: para abrir numa planilha, use --planilha.";
    return x;
}

}  // namespace studium::bib::detail

namespace studium::bib {

Result export_references(Context& c, const Arguments& a, const Citing& citing) {
    return detail::export_records(c, a, citing);
}

}  // namespace studium::bib
