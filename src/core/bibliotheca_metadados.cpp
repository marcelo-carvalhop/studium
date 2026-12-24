// The metadata that comes from outside (Crossref and DataCite by DOI, PubMed, Open Library, arXiv) and its
// conversion from CSL JSON: a suggestion for the record, never a substitute for its source.
#include "core/bibliotheca.hpp"
#include "core/history.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "base/error.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <cctype>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>

#include "core/bibliotheca_interno.hpp"
#include "base/json.hpp"

namespace studium::bib {

// External metadata is a suggestion, not a substitute for an attached source.
namespace {
std::string scalar(const Json& j) {
    if (j.kind() == Json::Kind::String || j.kind() == Json::Kind::Number) return text::trim(text::printable(j.text()));
    if (j.kind() == Json::Kind::Array && !j.items().empty()) return scalar(j.items().front());
    return {};
}
}  // namespace
std::string val(const Json& j, std::string_view k) {
    auto x = j.find(k);
    return x ? scalar(*x) : "";
}
namespace {
std::string date_parts(const Json& j, std::string_view key) {
    auto d = j.find(key);
    if (!d) return {};
    auto parts = d->find("date-parts");
    if (!parts || parts->items().empty()) return {};
    const auto& v = parts->items().front().items();
    if (v.empty()) return {};
    auto yr = scalar(v[0]);
    if (yr.size() != 4 || yr.find_first_not_of("0123456789") != std::string::npos) return {};
    if (v.size() < 2) return yr;
    auto month = scalar(v[1]);
    if (month.empty() || month.size() > 2 || month.find_first_not_of("0123456789") != std::string::npos) return yr;
    int m = std::stoi(month);
    if (m < 1 || m > 12) return yr;
    auto out = yr + "-" + (m < 10 ? "0" : "") + std::to_string(m);
    if (v.size() < 3) return out;
    auto day = scalar(v[2]);
    if (day.empty() || day.size() > 2 || day.find_first_not_of("0123456789") != std::string::npos) return out;
    int n = std::stoi(day);
    if (!Date::valid(std::stoi(yr), m, n)) return out;
    return out + "-" + (n < 10 ? "0" : "") + std::to_string(n);
}
}  // namespace
namespace {
std::string type_from_csl(std::string t) {
    static const std::map<std::string, std::string> map = {{"article-journal", "article"},
                                                           {"journal-article", "article"},
                                                           {"article", "article"},
                                                           {"article-magazine", "article"},
                                                           {"article-newspaper", "article"},
                                                           {"chapter", "incollection"},
                                                           {"book-chapter", "incollection"},
                                                           {"paper-conference", "inproceedings"},
                                                           {"proceedings-article", "inproceedings"},
                                                           {"proceedings", "book"},
                                                           {"edited-book", "book"},
                                                           {"monograph", "book"},
                                                           {"dissertation", "thesis"},
                                                           {"webpage", "webpage"},
                                                           {"posted-content", "misc"},
                                                           {"report", "report"},
                                                           {"standard", "standard"},
                                                           {"patent", "patent"},
                                                           {"dataset", "dataset"},
                                                           {"software", "software"},
                                                           {"book", "book"},
                                                           {"thesis", "thesis"},
                                                           {"manual", "manual"}};
    auto i = map.find(t);
    return i == map.end() ? "misc" : i->second;
}
}  // namespace
Json from_csl(const Json& j) {
    if (!j.is_object()) throw Error("Registro bibliográfico não é um objeto.");
    Json data = Json::object();
    auto put = [&](std::string k, std::string v) {
        if (!v.empty() && v.size() <= 12000) data.set(k, text::trim(text::printable(v)));
    };
    auto type = type_from_csl(val(j, "type"));
    put("type", type);
    for (auto [a, b] : std::vector<std::pair<std::string, std::string>>{{"title", "title"},
                                                                        {"publisher", "publisher"},
                                                                        {"publisher-place", "address"},
                                                                        {"DOI", "doi"},
                                                                        {"ISBN", "isbn"},
                                                                        {"ISSN", "issn"},
                                                                        {"PMID", "pmid"},
                                                                        {"PMCID", "pmcid"},
                                                                        {"URL", "url"},
                                                                        {"volume", "volume"},
                                                                        {"issue", "number"},
                                                                        {"page", "pages"},
                                                                        {"edition", "edition"},
                                                                        {"language", "language"},
                                                                        {"abstract", "abstract"},
                                                                        {"keyword", "tags"},
                                                                        {"collection-title", "series"},
                                                                        {"version", "version"},
                                                                        {"event-title", "eventtitle"},
                                                                        {"event-place", "location"},
                                                                        {"note", "note"},
                                                                        {"rights", "copyright"}})
        put(b, val(j, a));
    put(type == "incollection" || type == "inproceedings" ? "booktitle" : "journal", val(j, "container-title"));
    if (text::plain(val(j, "archive")) == "arxiv") put("arxiv", val(j, "archive_location"));
    for (auto role : {"author", "editor", "translator"}) {
        auto people = j.find(role);
        if (!people) continue;
        std::vector<std::string> names;
        for (auto& p : people->items()) {
            auto literal = val(p, "literal"), family = val(p, "family"), given = val(p, "given"),
                 particle = val(p, "non-dropping-particle"), suffix = val(p, "suffix");
            if (!particle.empty()) family = particle + " " + family;
            auto name = !literal.empty() ? "{" + literal + "}"
                        : family.empty()
                            ? given
                            : family + (given.empty() ? "" : ", " + given) + (suffix.empty() ? "" : ", " + suffix);
            if (!name.empty()) names.push_back(name);
        }
        put(role, text::join(names, " and "));
    }
    for (auto k : {"issued", "published", "published-print", "published-online"}) {
        auto d = date_parts(j, k);
        if (!d.empty()) {
            put("date", d);
            break;
        }
    }
    // Keep bibliographic web access distinct from actual Studium consultations.
    put("accessed", date_parts(j, "accessed"));
    return data;
}
int merge_metadata(Record& rec, const Json& data, const std::string& provider, bool replace,
                   const std::string& identifier, std::vector<std::string>* divergent) {
    Json provenance = Json::object(), divergences = Json::object();
    if (auto p = rec.data.find("provenance"); p && p->is_object()) provenance = *p;
    if (auto d = rec.data.find("divergencias"); d && d->is_object()) divergences = *d;
    int count = 0;
    const std::string now = iso_now();
    for (auto& [field, value] : data.members()) {
        if (value.kind() != Json::Kind::String || value.text().empty()) continue;
        if (rec.get(field) == value.text()) continue;
        if (!replace && !rec.get(field).empty()) {
            // What the record says stays; what the service says is kept beside it, for the person to choose.
            Json d = Json::object().set("valor", value.text()).set("fonte", provider).set("consultado", now);
            if (!identifier.empty()) d.set("identificador", identifier);
            divergences.set(field, d);
            if (divergent) divergent->push_back(field);
            continue;
        }
        rec.data.set(field, value);
        Json origin = Json::object().set("source", provider).set("retrieved", now).set("original", value.text());
        if (!identifier.empty()) origin.set("identificador", identifier);
        provenance.set(field, origin);
        divergences.erase(field);
        ++count;
    }
    rec.data.set("provenance", provenance);
    if (divergences.members().empty())
        rec.data.erase("divergencias");
    else
        rec.data.set("divergencias", divergences);
    return count;
}
std::string normalize_doi(std::string doi) {
    doi = text::trim(doi);
    auto l = text::fold(doi);
    for (auto prefix : {"https://doi.org/", "http://doi.org/", "https://dx.doi.org/", "doi:"})
        if (text::starts_with(l, prefix)) {
            doi = text::trim(doi.substr(std::string(prefix).size()));
            break;
        }
    if (doi.size() > 1024 || text::has_control(doi) || !markup::doi(doi))
        throw Error("DOI inválido. Exemplo: 10.1145/359545.359563.");
    return doi;
}
std::string encode_url(const std::string& s) {
    const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~' || c == '/')
            out += char(c);
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}
namespace {
// The first letter in upper case, for a reason that opens a sentence ("o endereço…" -> "O endereço…").
std::string opening(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}
}  // namespace
Answer ask(const std::string& url, const std::string& accept, bool follow) {
    std::vector<std::string> cmd = {"curl",
                                    "-q",
                                    "--silent",
                                    "--show-error",
                                    "--globoff",
                                    "--path-as-is",
                                    "--proto",
                                    "=https",
                                    "--connect-timeout",
                                    "5",
                                    "--max-time",
                                    "15",
                                    "--max-filesize",
                                    "2097152",
                                    "--user-agent",
                                    "Studium",
                                    "--header",
                                    "Accept: " + accept,
                                    "--write-out",
                                    "\n%{http_code}"};
    if (follow) cmd.insert(cmd.end(), {"--location", "--max-redirs", "5", "--proto-redir", "=https"});
    cmd.insert(cmd.end(), {"--", url});
    const process::Output res = process::capture(cmd);
    Answer a;
    a.exit = res.code;
    a.err = res.err;
    a.body = res.out;
    // The status comes last, after a line break; a program that only prints the body leaves 200 for success.
    const auto nl = a.body.rfind('\n');
    const std::string tail = nl == std::string::npos ? a.body : a.body.substr(nl + 1);
    if (tail.size() == 3 && std::all_of(tail.begin(), tail.end(), markup::is_digit)) {
        a.code = std::stol(tail);
        a.body.resize(nl == std::string::npos ? 0 : nl);
    } else
        a.code = res.ok() ? 200 : 0;
    return a;
}

std::string failure(const Answer& a, const std::string& service) {
    if (a.exit == 0 && a.code >= 200 && a.code < 300) return {};
    if (a.code == 404) return service + " não encontrou o identificador (HTTP 404)";
    if (a.code == 429) return service + " limitou as consultas (HTTP 429): tente mais tarde";
    if (a.code >= 400) return service + " respondeu HTTP " + std::to_string(a.code);
    switch (a.exit) {
        case 22: return service + " recusou a consulta (HTTP 4xx ou 5xx)";
        case 28: return service + " não respondeu em 15 segundos";
        case 6: return "o endereço de " + service + " não foi encontrado (sem rede ou sem DNS)";
        case 7: return "a conexão com " + service + " foi recusada";
        case 35:
        case 51:
        case 53:
        case 54:
        case 58:
        case 59:
        case 60:
        case 77:
        case 80:
        case 83:
        case 90:
        case 91: return "a conexão segura com " + service + " falhou (TLS ou certificado)";
        case 63: return "a resposta de " + service + " passa de 2 MiB";
        default: return "a consulta a " + service + " falhou (curl, código " + std::to_string(a.exit) + ")";
    }
}

Json fetch_json(const std::string& url, const std::string& service) {
    if (process::which("curl").empty()) throw Error("Instale curl para consultar " + service + ".");
    const Answer a = ask(url, "application/json", false);
    if (const std::string why = failure(a, service); !why.empty()) throw Error(opening(why) + ".");
    if (a.body.size() > 2097152) throw Error("A resposta de " + service + " passa de 2 MiB.");
    try {
        return Json::parse_strict(a.body);
    } catch (const std::exception&) {
        throw Error("A resposta de " + service + " não é JSON válido.");
    }
}
namespace {
std::string publication_year(std::string_view value) {
    // Year only if unambiguous; don't invent month/day for informal dates.
    // A year is a run of exactly four digits beginning with 1 or 2. Two different years in a row: ambiguous.
    std::vector<std::string_view> years;
    for (size_t i = 0; i < value.size() && years.size() < 2;) {
        if (!markup::is_digit(value[i])) {
            ++i;
            continue;
        }
        size_t end = i;
        while (end < value.size() && markup::is_digit(value[end])) ++end;
        if (end - i == 4 && (value[i] == '1' || value[i] == '2')) years.push_back(value.substr(i, 4));
        i = end;
    }
    if (years.empty() || (years.size() == 2 && years[1] != years[0])) return {};
    return std::string(years[0]);
}
}  // namespace
std::string pmid_id(std::string value) {
    value = text::trim(value);
    auto lower = text::fold(value);
    for (auto prefix : {"pmid:", "https://pubmed.ncbi.nlm.nih.gov/"})
        if (text::starts_with(lower, prefix)) {
            value = text::trim(value.substr(std::string(prefix).size()));
            break;
        }
    if (!value.empty() && value.back() == '/') value.pop_back();
    const bool digits = !value.empty() && value.size() <= 10 && value[0] != '0' &&
                        std::all_of(value.begin(), value.end(), markup::is_digit);
    if (!digits) throw Error("PMID inválido. Informe o número do PubMed.");
    return value;
}
namespace {
std::string arxiv_id(std::string value) {
    value = text::trim(value);
    auto lower = text::fold(value);
    for (auto prefix : {"arxiv:", "https://arxiv.org/abs/"})
        if (text::starts_with(lower, prefix)) {
            value = text::trim(value.substr(std::string(prefix).size()));
            break;
        }
    // New scheme: 2101.01234. Old scheme: hep-th/9901001.
    const auto all = [](std::string_view s, auto accept) { return std::all_of(s.begin(), s.end(), accept); };
    const size_t slash = value.find('/');
    const bool modern = (value.size() == 9 || value.size() == 10) && value[4] == '.' &&
                        all(std::string_view(value).substr(0, 4), markup::is_digit) &&
                        all(std::string_view(value).substr(5), markup::is_digit);
    const bool old = slash != std::string::npos && slash > 0 && markup::is_letter(value[0]) &&
                     all(std::string_view(value).substr(1, slash - 1),
                         [](char c) { return markup::is_letter(c) || markup::is_digit(c) || c == '.' || c == '-'; }) &&
                     value.size() - slash - 1 == 7 && all(std::string_view(value).substr(slash + 1), markup::is_digit);
    if (!modern && !old) throw Error("arXiv inválido. Informe o identificador sem sufixo de versão (v1, v2...).");
    return value;
}
}  // namespace
Lookup lookup(std::string doi) {
    doi = normalize_doi(doi);
    if (process::which("curl").empty()) throw Error("Instale curl para consultar DOI.");
    std::vector<std::string> reasons;
    for (bool resolver : {false, true}) {
        if (!resolver && text::starts_with(text::fold(doi), "10.48550/arxiv.")) continue;
        const std::string service = resolver ? "doi.org" : "Crossref";
        const Answer a =
            resolver ? ask("https://doi.org/" + encode_url(doi), "application/vnd.citationstyles.csl+json", true)
                     : ask("https://api.crossref.org/works/" + encode_url(doi), "application/json", false);
        if (const std::string why = failure(a, service); !why.empty()) {
            reasons.push_back(why);
            continue;
        }
        if (a.body.size() > 2097152) {
            reasons.push_back("a resposta de " + service + " passa de 2 MiB");
            continue;
        }
        try {
            auto j = Json::parse(a.body);
            if (!resolver) {
                auto m = j.find("message");
                if (!m) {
                    reasons.push_back(service + " respondeu sem os metadados");
                    continue;
                }
                j = Json(*m);
            }
            auto data = from_csl(j);
            if (data.str("title").empty() || lower_id("doi", data.str("doi")) != lower_id("doi", doi)) {
                reasons.push_back(service + " devolveu outro registro");
                continue;
            }
            // Metadata access isn't a full-text access.
            data.erase("accessed");
            // Corrections, retractions and expressions of concern, as Crossref lists them (BIB-008).
            if (const Json* updates = j.find("updated-by"); updates && updates->kind() == Json::Kind::Array)
                data.set("atualizacoes", *updates);
            return {std::move(data), resolver ? "DOI (CSL JSON)" : "Crossref"};
        } catch (const std::exception&) {
            reasons.push_back("a resposta de " + service + " não é JSON válido");
            continue;
        }
    }
    throw Error("Não foi possível recuperar metadados desse DOI: " + text::join(reasons, "; ") + ".");
}
namespace {
Lookup lookup_pmid(std::string id) {
    id = pmid_id(id);
    auto j = fetch_json("https://eutils.ncbi.nlm.nih.gov/entrez/eutils/esummary.fcgi?db=pubmed&retmode=json&id=" + id,
                        "PubMed");
    auto result = j.find("result");
    auto rec = result ? result->find(id) : nullptr;
    if (!rec || !rec->is_object() || val(*rec, "uid") != id || val(*rec, "title").empty())
        throw Error("PMID não encontrado ou resposta incompatível.");
    Json data =
        Json::object().set("pmid", id).set("type", "article").set("url", "https://pubmed.ncbi.nlm.nih.gov/" + id + "/");
    auto put = [&](std::string key, std::string value) {
        if (!value.empty() && value.size() <= 12000) data.set(key, text::trim(text::printable(value)));
    };
    for (auto [field, key] : std::vector<std::pair<std::string, std::string>>{{"title", "title"},
                                                                              {"fulljournalname", "journal"},
                                                                              {"volume", "volume"},
                                                                              {"issue", "number"},
                                                                              {"pages", "pages"},
                                                                              {"issn", "issn"},
                                                                              {"lang", "language"}})
        put(key, val(*rec, field));
    if (data.str("journal").empty()) put("journal", val(*rec, "source"));
    put("date", publication_year(val(*rec, "pubdate")));
    if (data.str("date").empty()) put("date", publication_year(val(*rec, "epubdate")));
    if (auto authors = rec->find("authors")) {
        std::vector<std::string> names;
        for (const auto& author : authors->items()) {
            auto name = val(author, "name");
            if (!name.empty()) names.push_back(name);
        }
        put("author", text::join(names, " and "));
    }
    if (auto ids = rec->find("articleids"))
        for (const auto& item : ids->items()) {
            const auto kind = val(item, "idtype"), value = val(item, "value");
            if (kind == "doi") {
                try {
                    put("doi", normalize_doi(value));
                } catch (const Error&) {}
            } else if (kind == "pmc")
                put("pmcid", value);
        }
    if (data.str("title").empty()) throw Error("Título não recuperado do PubMed.");
    return {data, "PubMed (NCBI)"};
}
}  // namespace
namespace {
Lookup lookup_isbn(std::string id) {
    id = compact_isbn(id);
    auto normalized = canonical_isbn(id);
    if (normalized.empty()) throw Error("ISBN inválido. Informe ISBN-10 ou ISBN-13 com dígito verificador correto.");
    auto j =
        fetch_json("https://openlibrary.org/api/books?bibkeys=ISBN:" + id + "&jscmd=data&format=json", "Open Library");
    auto rec = j.find("ISBN:" + id);
    if (!rec || !rec->is_object() || val(*rec, "title").empty()) throw Error("ISBN não encontrado na Open Library.");
    Json data = Json::object().set("type", "book").set("isbn", id);
    auto put = [&](std::string key, std::string value) {
        if (!value.empty() && value.size() <= 12000) data.set(key, text::trim(text::printable(value)));
    };
    auto names = [&](std::string_view field) {
        std::vector<std::string> out;
        if (auto a = rec->find(field))
            for (auto& item : a->items()) {
                auto n = val(item, "name");
                if (!n.empty()) out.push_back(n);
            }
        return out;
    };
    auto title = val(*rec, "title"), subtitle = val(*rec, "subtitle");
    if (!subtitle.empty() && title.find(subtitle) == std::string::npos) title += ": " + subtitle;
    put("title", title);
    put("author", text::join(names("authors"), " and "));
    put("publisher", text::join(names("publishers"), "; "));
    put("address", text::join(names("publish_places"), "; "));
    put("date", publication_year(val(*rec, "publish_date")));
    put("url", val(*rec, "url"));
    if (auto ids = rec->find("identifiers")) {
        bool found = false, has = false;
        for (auto key : {"isbn_10", "isbn_13"})
            if (auto a = ids->find(key))
                for (auto& item : a->items()) {
                    auto other = canonical_isbn(scalar(item));
                    if (!other.empty()) {
                        has = true;
                        if (other == normalized) found = true;
                    }
                }
        if (has && !found) throw Error("A edição devolvida não corresponde ao ISBN solicitado.");
    }
    if (data.str("title").empty()) throw Error("Título não recuperado da Open Library.");
    return {data, "Open Library"};
}
}  // namespace
Lookup lookup_identifier(std::string kind, const std::string& id) {
    kind = text::plain(kind);
    if (kind == "doi") return lookup(id);
    if (kind == "pmid") return lookup_pmid(id);
    if (kind == "isbn") return lookup_isbn(id);
    if (kind == "arxiv") {
        auto key = arxiv_id(id);
        auto hit = lookup("10.48550/arXiv." + key);
        hit.data.set("arxiv", key).set("type", "misc").set("howpublished", "Preprint arXiv");
        return {hit.data, "arXiv via " + hit.provider};
    }
    throw Error("Identificador: doi, pmid, isbn ou arxiv.");
}

}  // namespace studium::bib
