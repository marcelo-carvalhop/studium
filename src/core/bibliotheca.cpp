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

namespace studium::bib {
namespace {
constexpr uintmax_t limit = 64 * 1024 * 1024;
constexpr const char* catalog = "Bibliotheca/Referencias";
constexpr const char* bibliography = "Bibliotheca/referencias.bib";
constexpr const char* begin_marker = "% BEGIN STUDIUM BIBLIOTHECA\n";
constexpr const char* end_marker = "% END STUDIUM BIBLIOTHECA\n";
std::string root(Context& c) {
    c.project = c.need_project();
    return c.workspace.project_path(c.project);
}
std::string safe_key(std::string key) {
    if (key.empty() || key.size() > 100 || key == "." || key == ".." ||
        key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.:") !=
            std::string::npos)
        throw Error("Chave inválida: use letras ASCII, números, hífen, ponto, dois-pontos ou sublinhado.");
    return key;
}
std::string path(const std::string& r, const std::string& rel) { return files::safe(r, rel); }
std::string meta(const std::string& key) { return directory(key) + "/registro.json"; }
// What to say when a record cannot be read: which file, why, and how to have it back.
std::string unreadable(const Record& rec) {
    return "O registro de " + rec.key + " não pôde ser lido (" + rec.problem + "): Bibliotheca/Referencias/" + rec.key +
           "/registro.json. Nada foi alterado. Corrija o arquivo, ou recupere a última versão boa: "
           "versao lista, e então versao restaura <versão> Bibliotheca/Referencias/" +
           rec.key + "/registro.json";
}
constexpr uintmax_t kRecordLimit = 16 * 1024 * 1024;
// What referencias.bib has outside the region the Bibliotheca writes: the person's own lines, kept byte for byte.
std::string legacy_part(std::string content) {
    const auto a = content.find(begin_marker), b = content.find(end_marker);
    if (a == std::string::npos && b == std::string::npos) return content;
    if (a == std::string::npos || b == std::string::npos || b < a ||
        content.find(begin_marker, a + 1) != std::string::npos || content.find(end_marker, b + 1) != std::string::npos)
        throw Error("Marcadores da Bibliotheca inconsistentes em referencias.bib.");
    content.erase(a, b + std::string(end_marker).size() - a);
    return content;
}
std::string escape_bib(std::string_view value) {
    // Values are literal Unicode, not executable LaTeX.
    std::string out;
    for (char ch : value) {
        if (ch == '\\')
            out += "\\textbackslash{}";
        else if (ch == '{' || ch == '}' || ch == '%' || ch == '&' || ch == '#' || ch == '_' || ch == '$') {
            out += '\\';
            out += ch;
        } else if (ch == '\n' || ch == '\r' || ch == '\t')
            out += ' ';
        else
            out += ch;
    }
    return out;
}
std::string bibtex(const Record& rec, bool latex) {
    std::string type = rec.get("type");
    if (type == "webpage") type = latex ? "online" : "misc";
    if (type == "report") type = latex ? "report" : "techreport";
    if (type == "thesis") type = latex ? "thesis" : "phdthesis";
    if (type == "dataset" || type == "software" || type == "standard" || type == "patent") {
        if (!latex) type = "misc";
    }
    std::string s = "@" + type + "{" + rec.key + ",\n";
    auto add = [&](std::string k, std::string v) {
        if (!v.empty()) {
            const bool literal = k == "url" || k == "doi" || k == "eprint" || k == "isbn" || k == "issn" || k == "pmid";
            std::string encoded;
            if (k == "author" || k == "editor" || k == "translator") {
                std::string left = v;
                while (!left.empty()) {
                    auto pos = left.find(" and ");
                    auto person = text::trim(left.substr(0, pos));
                    if (!encoded.empty()) encoded += " and ";
                    if (person.size() >= 2 && person.front() == '{' && person.back() == '}')
                        encoded += "{" + escape_bib(person.substr(1, person.size() - 2)) + "}";
                    else
                        encoded += escape_bib(person);
                    if (pos == std::string::npos) break;
                    left = left.substr(pos + 5);
                }
            } else
                encoded = literal && v.find_first_of("{}\\") == std::string::npos ? v : escape_bib(v);
            s += "  " + k + " = {" + encoded + "},\n";
        }
    };
    for (const auto& f : fields()) {
        std::string k = f.name, v = rec.get(k);
        if (k == "type" || k == "tags" || k == "arxiv" || k == "date" || k == "journal" || k == "publisher" ||
            k == "institution")
            continue;
        add(k, v);
    }
    add(latex ? "journaltitle" : "journal", rec.get("journal"));
    add("publisher", rec.get("publisher"));
    add("institution", rec.get("institution"));
    auto date = rec.get("date");
    if (latex) add("date", date);
    if (!date.empty()) add("year", date.substr(0, 4));
    if (!rec.get("arxiv").empty()) {
        add("eprint", rec.get("arxiv"));
        add("archiveprefix", "arXiv");
        if (latex) add("eprinttype", "arxiv");
    }
    add("keywords", rec.get("tags"));
    add("urldate", rec.get("accessed"));
    return s + "}\n\n";
}
// referencias.bib as it must be: the person's lines, then the active references that have their source.
std::string bibliography_text(std::string content, const std::vector<Record>& records) {
    if (!content.empty() && content.back() != '\n') content += '\n';
    content += begin_marker;
    for (const auto& rec : records)
        if (!rec.legacy && !rec.retired() && !rec.missing) content += bibtex(rec, false);
    content += end_marker;
    return content;
}
std::string compact_isbn(std::string value) {
    value = text::fold(text::trim(value));
    if (text::starts_with(value, "isbn:")) value = value.substr(5);
    value.erase(std::remove_if(value.begin(), value.end(), [](char c) { return c == '-' || c == ' '; }), value.end());
    if (!value.empty() && value.back() == 'x') value.back() = 'X';
    return value;
}
std::string canonical_isbn(std::string value) {
    value = compact_isbn(value);
    if (value.size() == 10) {
        int sum = 0;
        for (size_t i = 0; i < 10; ++i) {
            if (i == 9 && value[i] == 'X')
                sum += 10;
            else if (value[i] >= '0' && value[i] <= '9')
                sum += (10 - int(i)) * (value[i] - '0');
            else
                return {};
        }
        if (sum % 11) return {};
        value = "978" + value.substr(0, 9);
        sum = 0;
        for (size_t i = 0; i < 12; ++i) sum += (i % 2 ? 3 : 1) * (value[i] - '0');
        return value + char('0' + (10 - sum % 10) % 10);
    }
    if (value.size() != 13 || (!text::starts_with(value, "978") && !text::starts_with(value, "979"))) return {};
    int sum = 0;
    for (size_t i = 0; i < 13; ++i) {
        if (value[i] < '0' || value[i] > '9') return {};
        sum += (i % 2 ? 3 : 1) * (value[i] - '0');
    }
    return sum % 10 ? std::string{} : value;
}
std::string lower_id(std::string key, std::string value) {
    value = text::fold(text::trim(value));
    for (const auto& prefix : {"https://doi.org/", "http://doi.org/", "doi:", "https://arxiv.org/abs/", "arxiv:"})
        if (text::starts_with(value, prefix)) value = value.substr(std::string(prefix).size());
    if (key == "isbn") {
        auto normalized = canonical_isbn(value);
        if (!normalized.empty()) return normalized;
    }
    if (key == "isbn" || key == "issn")
        value.erase(std::remove_if(value.begin(), value.end(), [](char c) { return c == '-' || c == ' '; }),
                    value.end());
    return text::trim(value);
}
std::string digest(const std::string& file) {
    auto o = process::capture({"sha256sum", "--", file});
    if (!o.ok() || o.out.size() < 64) throw Error("Não foi possível calcular SHA-256 da fonte (instale coreutils).");
    return o.out.substr(0, 64);
}
std::vector<std::string> tags(const std::string& value) {
    std::set<std::string> seen;
    std::vector<std::string> out;
    for (auto& t : text::split(value, ',')) {
        auto label = text::trim(t);
        if (!label.empty() && seen.insert(text::plain(label)).second) out.push_back(label);
    }
    return out;
}
void validate(Record& rec) {
    if (text::trim(rec.get("title")).empty()) throw Error("Título obrigatório.");
    if (std::none_of(types().begin(), types().end(), [&](auto& t) { return t.first == rec.get("type"); }))
        throw Error("Tipo de referência desconhecido.");
    for (auto& f : fields()) {
        if (text::has_control(rec.get(f.name))) throw Error(std::string(f.label) + ": não use caracteres de controle.");
        if (rec.get(f.name).size() > 12000) throw Error(std::string(f.label) + ": campo muito longo.");
    }
    rec.data.set("tags", text::join(tags(rec.get("tags")), ", "));
    auto d = rec.get("date");
    if (!d.empty()) {
        bool valid = (d.size() == 4 || d.size() == 7 || d.size() == 10);
        for (size_t i = 0; i < d.size(); ++i)
            valid = valid && ((i == 4 || i == 7) ? d[i] == '-' : d[i] >= '0' && d[i] <= '9');
        if (valid && d.size() >= 7) valid = std::stoi(d.substr(5, 2)) >= 1 && std::stoi(d.substr(5, 2)) <= 12;
        if (valid && d.size() == 10)
            valid = Date::valid(std::stoi(d.substr(0, 4)), std::stoi(d.substr(5, 2)), std::stoi(d.substr(8, 2)));
        if (!valid) throw Error("Publicação: use AAAA, AAAA-MM ou AAAA-MM-DD.");
    }
}
void duplicates_in(const std::vector<Record>& records, const Record& rec, bool allow) {
    std::vector<std::string> matches;
    for (auto& old : records) {
        if (old.key == rec.key) continue;
        std::string reason;
        for (auto k : {"doi", "isbn", "pmid", "pmcid", "arxiv", "url", "sha256"})
            if (!lower_id(k, rec.get(k)).empty() && lower_id(k, old.get(k)) == lower_id(k, rec.get(k))) {
                reason = k;
                break;
            }
        if (reason.empty() && !rec.get("sha256").empty()) {
            if (auto versions = old.data.find("sources"); versions && versions->kind() == Json::Kind::Array)
                for (auto& v : versions->items())
                    if (v.str("sha256") == rec.get("sha256")) {
                        reason = "sha256 (versão anterior)";
                        break;
                    }
        }
        if (reason.empty() && !rec.get("author").empty() && !rec.get("date").empty() &&
            text::plain(old.get("title")) == text::plain(rec.get("title")) &&
            text::plain(old.get("author")) == text::plain(rec.get("author")) &&
            old.get("date").substr(0, 4) == rec.get("date").substr(0, 4))
            reason = "título/autoria/ano";
        if (!reason.empty()) matches.push_back(old.key + " (" + reason + ")");
    }
    if (!matches.empty() && !allow)
        throw Error("Possível duplicata: " + text::join(matches, ", ") + ". Confira antes de usar --duplicata.");
}
void duplicates(const Workspace& w, const std::string& p, const Record& rec, bool allow) {
    duplicates_in(list(w, p), rec, allow);
}
std::string timeline_with(const files::Loaded& before, const std::string& key, std::string_view what) {
    const std::string start = before.missing() ? "#+TITLE: Histórico — " + key + "\n\n" : before.bytes;
    return start + "- " + iso_now() + " | " + text::printable(what) + "\n";
}
void append_event(const std::string& r, const std::string& key, std::string what) {
    const auto p = path(r, timeline(key));
    const files::Loaded before = files::load_for_change(p, kRecordLimit);
    files::replace(p, timeline_with(before, key, what), before);
}
std::string local(const std::string& typed) {
    std::string s = typed;
    if (text::starts_with(s, "~/")) s = files::home() + s.substr(1);
    auto p = files::absolute(s);
    return files::safe("/", p.substr(1));
}
// What an import read from outside the project, as it was read: removed later only if it is still that file.
struct Brought {
    files::Stamp stamp;
    std::string sha256;
};
thread_local std::map<std::string, Brought> brought;
void remember_brought(const std::string& from, const files::Loaded& read) {
    if (brought.size() > 64) brought.clear();
    brought[from] = {read.stamp, sha256(read.bytes)};
}
// With --mover the file given leaves the folder it came from, once everything it brought is in the project and
// recorded: what the person chose to bring is in the project, and nothing is left behind in Downloads. Only the
// file that was read goes: the same identity, size, time and bytes; a file put in its place meanwhile, or one
// that changed, stays where it is. Says where it went, and never that it moved when it did not.
std::string move_away(const Arguments& a, const std::string& typed) {
    if (!a.has("mover") || typed.empty()) return {};
    const std::string from = local(typed);
    const std::string where = files::shorten(files::parent(from));
    const auto known = brought.find(from);
    if (known == brought.end()) return " O original continua em " + where + ": esta importação não o leu.";
    const Brought was = known->second;
    brought.erase(known);
    const auto now = files::stamp(from);
    const files::Loaded again = files::load(from, limit);
    if (!now || !(*now == was.stamp) || !again.ok() || sha256(again.bytes) != was.sha256)
        return " O original continua em " + where + ": mudou durante a importação.";
    if (files::remove_file(from)) return " O arquivo saiu de " + where + " e ficou no projeto.";
    return " O original continua em " + where + ": não foi possível removê-lo.";
}
std::string source(Context& c, Record& rec, const std::string& file, const std::string& url) {
    auto r = root(c);
    const auto folder = directory(rec.key) + "/Fontes";
    files::make_directories(path(r, folder));
    int n = 1;
    for (auto& e : files::list(path(r, folder))) {
        if (e.name.size() > 5 &&
            std::all_of(e.name.begin(), e.name.begin() + 4, [](char ch) { return ch >= '0' && ch <= '9'; }))
            n = std::max(n, std::stoi(e.name.substr(0, 4)) + 1);
    }
    if (n > 9999) throw Error("Limite de versões de fonte atingido.");
    char seq[12];
    std::snprintf(seq, sizeof seq, "%04d", n);
    std::string rel, data;
    if (!file.empty()) {
        auto src = local(file);
        const files::Loaded in = files::load(src, limit);
        if (!in.ok() || in.bytes.empty())
            throw Error("Selecione um arquivo regular, não vazio, de até 64 MiB, sem links simbólicos" +
                        (in.ok() || in.missing() ? std::string(".") : " (" + in.reason() + ")."));
        data = in.bytes;
        remember_brought(src, in);
        auto ext = files::extension(src);
        if (ext.size() > 12 || ext.find_first_not_of(".abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos)
            ext = ".bin";
        rel = folder + "/" + seq + (ext.empty() ? ".bin" : ext);
    } else {
        if (!(text::starts_with(url, "https://") || text::starts_with(url, "http://")) || text::has_control(url))
            throw Error("Use uma URL http:// ou https:// válida.");
        if (process::which("curl").empty()) throw Error("Instale curl para capturar fontes web.");
        const std::string tmp = folder + "/" + seq + ".download";
        const auto temp = path(r, tmp);
        files::write_new(temp, "");
        try {
            auto res = process::capture({"curl",
                                         "-q",
                                         "--fail",
                                         "--silent",
                                         "--show-error",
                                         "--globoff",
                                         "--location",
                                         "--max-redirs",
                                         "5",
                                         "--proto",
                                         "=http,https",
                                         "--proto-redir",
                                         "=http,https",
                                         "--connect-timeout",
                                         "10",
                                         "--max-time",
                                         "45",
                                         "--max-filesize",
                                         std::to_string(limit),
                                         "--output",
                                         temp,
                                         "--write-out",
                                         "%{content_type}",
                                         "--",
                                         url});
            if (!res.ok()) throw Error("Falha na captura web: " + text::printable(res.err));
            data = files::read(temp, limit);
            if (data.empty()) throw Error("Captura vazia ou superior a 64 MiB.");
            auto ct = text::fold(res.out);
            std::string ext = ct.find("pdf") != std::string::npos          ? ".pdf"
                              : ct.find("html") != std::string::npos       ? ".html"
                              : ct.find("text/plain") != std::string::npos ? ".txt"
                                                                           : ".bin";
            rel = folder + "/" + seq + ext;
            files::remove_file(temp);
        } catch (...) {
            files::remove_file(temp);
            throw;
        }
        rec.data.set("url", url).set("accessed", Moment::now().date.iso()).set("web", true);
    }
    files::write_new(path(r, rel), data);
    try {
        auto sha = digest(path(r, rel));
        Json versions = Json::array();
        if (auto old = rec.data.find("sources"); old && old->kind() == Json::Kind::Array)
            versions = *old;
        else if (!rec.get("file").empty())
            versions.push(Json::object().set("file", rec.get("file")).set("sha256", rec.get("sha256")));
        versions.push(
            Json::object()
                .set("file", rel)
                .set("sha256", sha)
                .set("added", iso_now())
                .set("kind", file.empty() ? "web" : "local")
                .set("url", file.empty() ? url : "")
                // As it came, often a long name from a publisher: the folder keeps only the number.
                .set("original", file.empty() ? "" : text::clip(text::printable(files::name(local(file))), 240)));
        rec.data.set("file", rel).set("sha256", sha).set("sources", versions);
    } catch (...) {
        files::remove_file(path(r, rel));
        throw;
    }
    return rel;
}
// The sources stay in the folder and in the copy, out of the history: the ficha keeps their SHA-256. A project of an
// older version learns it at its first change in the Bibliotheca, in a version of its own.
void leave_sources_out(Context& c) {
    if (!History::available()) return;
    History h(root(c));
    if (!h.active() || c.workspace.setting("versoes", "automatico") != "automatico") return;
    h.leave_out(History::kSources, "Fontes da Bibliotheca: ficam na pasta e na cópia; a ficha guarda o SHA-256",
                "Bibliotheca: fontes fora do histórico; ficam na pasta, com o SHA-256 na ficha",
                c.workspace.setting("author"));
}
void save(Context& c, const Record& rec, std::string event, std::vector<std::string> extra = {}) {
    const auto r = root(c);
    // The record, its line in the timeline and referencias.bib change together, or none of them: one transaction.
    // No files from earlier captures are deleted.
    const auto m = path(r, meta(rec.key)), h = path(r, timeline(rec.key)), b = path(r, bibliography);
    const files::Loaded old_meta = files::load_for_change(m, kRecordLimit);
    const files::Loaded old_hist = files::load_for_change(h, kRecordLimit);
    const files::Loaded old_bib = files::load_for_change(b, kRecordLimit);
    // The catalogue as it will be: every other reference as it is on disk, this one as it is now.
    std::vector<Record> records;
    for (Record& other : list(c.workspace, c.project)) {
        // referencias.bib would lose the entry of a record it cannot read: nothing is written until it is fixed.
        if (!other.problem.empty() && other.key != rec.key)
            throw Error("A Bibliotheca não grava enquanto houver um registro ilegível, para que referencias.bib "
                        "não perca a entrada dele. " +
                        unreadable(other));
        if (other.key != rec.key) records.push_back(std::move(other));
    }
    Record now = rec;
    const std::string source = now.get("file");
    now.missing = source.empty() || !text::starts_with(source, directory(now.key) + "/Fontes/") ||
                  !files::is_file(path(r, source));
    records.push_back(std::move(now));
    std::sort(records.begin(), records.end(), [](const Record& a, const Record& b) { return a.key < b.key; });
    Transaction tx("Bibliotheca: " + rec.key + " — " + event, c.project);
    tx.write(m, rec.data.dump() + "\n", old_meta);
    tx.write(h, timeline_with(old_hist, rec.key, event), old_hist);
    tx.write(b, bibliography_text(legacy_part(old_bib.bytes), records), old_bib);
    tx.commit();
    extra.insert(extra.end(), {meta(rec.key), timeline(rec.key), bibliography});
    leave_sources_out(c);
    record_change(c, "Bibliotheca: " + rec.key + " — " + event, extra);
}
}  // namespace

std::string expected_bibliography(const Workspace& w, const std::string& project) {
    const std::string r = w.project_path(project);
    const files::Loaded current = files::load_for_change(files::safe(r, bibliography), kRecordLimit);
    std::vector<Record> records = list(w, project);
    for (const Record& rec : records)
        if (!rec.problem.empty()) throw Error("A Bibliotheca tem um registro ilegível: " + unreadable(rec));
    std::sort(records.begin(), records.end(), [](const Record& a, const Record& b) { return a.key < b.key; });
    return bibliography_text(legacy_part(current.bytes), records);
}

bool bibliography_current(const Workspace& w, const std::string& project) {
    const files::Loaded current = files::load(files::safe(w.project_path(project), bibliography), kRecordLimit);
    const std::string expected = expected_bibliography(w, project);
    if (current.ok() && current.bytes == expected) return true;
    // Nothing to write and no block of the Bibliotheca yet: a new project, or a bibliography written all by hand.
    const std::string as_is = current.ok() ? current.bytes : std::string();
    return (current.ok() || current.missing()) && as_is.find(begin_marker) == std::string::npos &&
           as_is.find(end_marker) == std::string::npos && expected == bibliography_text(as_is, {});
}

std::string regenerate_bibliography(Context& c) {
    const std::string r = c.workspace.project_path(c.project);
    const std::string file = files::safe(r, bibliography);
    const files::Loaded before = files::load_for_change(file, kRecordLimit);
    const std::string text = expected_bibliography(c.workspace, c.project);
    if (!before.missing() && before.bytes == text) return {};
    files::replace(file, text, before);
    record_change(c, "Bibliotheca: referencias.bib refeito a partir dos registros", {bibliography});
    return bibliography;
}

namespace {

std::string_view option_name(std::string_view field) {
    static const std::map<std::string_view, std::string_view> names = {{"type", "tipo"},
                                                                       {"title", "titulo"},
                                                                       {"author", "autor"},
                                                                       {"date", "data"},
                                                                       {"publisher", "publicador"},
                                                                       {"journal", "periodico"},
                                                                       {"booktitle", "obra"},
                                                                       {"editor", "editor"},
                                                                       {"translator", "tradutor"},
                                                                       {"edition", "edicao"},
                                                                       {"volume", "volume"},
                                                                       {"number", "numero"},
                                                                       {"pages", "paginas"},
                                                                       {"series", "serie"},
                                                                       {"institution", "instituicao"},
                                                                       {"address", "local"},
                                                                       {"language", "idioma"},
                                                                       {"doi", "doi"},
                                                                       {"isbn", "isbn"},
                                                                       {"issn", "issn"},
                                                                       {"pmid", "pmid"},
                                                                       {"arxiv", "arxiv"},
                                                                       {"url", "url"},
                                                                       {"howpublished", "meio"},
                                                                       {"version", "versao"},
                                                                       {"organization", "organizacao"},
                                                                       {"chapter", "capitulo"},
                                                                       {"school", "universidade"},
                                                                       {"patentnumber", "patente"},
                                                                       {"lccn", "lccn"},
                                                                       {"oclc", "oclc"},
                                                                       {"isrn", "isrn"},
                                                                       {"eventtitle", "evento"},
                                                                       {"eventdate", "data-evento"},
                                                                       {"location", "local-evento"},
                                                                       {"copyright", "direitos"},
                                                                       {"abstract", "resumo"},
                                                                       {"tags", "etiquetas"},
                                                                       {"note", "observacao"}};
    auto i = names.find(field);
    return i == names.end() ? field : i->second;
}
void apply_fields(Record& r, const Arguments& a) {
    for (auto& f : fields()) {
        auto option = option_name(f.name);
        if (a.has(option))
            r.data.set(f.name, text::trim(a.get(option)));
        else if (a.has(f.name))
            r.data.set(f.name, text::trim(a.get(f.name)));
    }
}
Result result(Context& c, const Record& r, std::string msg) {
    Result x;
    x.changed = true;
    x.message = std::move(msg);
    if (c.interactive) x.open = c.project + "/referencia/" + r.key;
    return x;
}
// A legacy entry is removed from the active BibTeX only after its exact bytes are saved.
std::pair<size_t, size_t> legacy_span(const std::string& content, const std::string& key) {
    for (size_t i = 0; i < content.size(); ++i) {
        if (content[i] == '%' && (i == 0 || content[i - 1] != '\\')) {
            auto end = content.find('\n', i);
            if (end == std::string::npos) break;
            i = end;
            continue;
        }
        if (content[i] != '@') continue;
        auto brace = content.find_first_of("{(", i + 1);
        if (brace == std::string::npos) break;
        auto comma = content.find(',', brace + 1);
        if (comma == std::string::npos) break;
        auto k = text::trim(std::string_view(content).substr(brace + 1, comma - brace - 1));
        char close = content[brace] == '{' ? '}' : ')';
        int depth = 1;
        int inner = 0;
        bool quoted = false;
        size_t end = brace + 1;
        for (; end < content.size(); ++end) {
            char ch = content[end];
            if (ch == '\\') {
                ++end;
                continue;
            }
            if (ch == '"' && inner == 0) quoted = !quoted;
            if (content[brace] == '(') {
                if (ch == '{')
                    ++inner;
                else if (ch == '}' && inner > 0)
                    --inner;
                else if (!quoted && inner == 0 && ch == '(')
                    ++depth;
                else if (!quoted && inner == 0 && ch == close && --depth == 0)
                    break;
            } else {
                if (ch == '{')
                    ++depth;
                else if (ch == '}' && --depth == 0)
                    break;
            }
        }
        if (end >= content.size()) break;
        if (k == key && comma < end) return {i, end + 1};
        i = end;
    }
    throw Error("Não foi possível isolar com segurança o registro BibTeX legado.");
}
Result adopt(Context& c, const Arguments& a) {
    auto r = root(c);
    auto rec = get(c.workspace, c.project, a.word(0));
    if (!rec.legacy) throw Error("A referência já possui cadastro gerenciado.");
    safe_key(rec.key);
    if (a.get("arquivo").empty() == a.get("captura").empty()) throw Error("Informe --arquivo ou --captura.");
    const auto original = files::read(path(r, bibliography), 16 * 1024 * 1024);
    const auto [from, to] = legacy_span(original, rec.key);
    // Original legacy fields are preserved separately; recognized fields are imported.
    auto raw = original.substr(from, to - from);
    rec.data.set("legacy_raw", raw).set("created", iso_now()).set("retired", false);
    auto comma = raw.find(',');
    if (comma != std::string::npos) {
        size_t i = comma + 1;
        while (i < raw.size()) {
            while (i < raw.size() && (std::isspace(static_cast<unsigned char>(raw[i])) || raw[i] == ',')) ++i;
            size_t first = i;
            while (i < raw.size() &&
                   (std::isalnum(static_cast<unsigned char>(raw[i])) || raw[i] == '_' || raw[i] == '-'))
                ++i;
            auto field = text::fold(raw.substr(first, i - first));
            while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
            if (i >= raw.size() || raw[i] != '=') break;
            ++i;
            while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
            if (i >= raw.size()) break;
            size_t begin = i;
            std::string val;
            if (raw[i] == '{' || raw[i] == '"') {
                char open = raw[i++], close = open == '{' ? '}' : '"';
                begin = i;
                int depth = 1;
                while (i < raw.size()) {
                    if (raw[i] == '\\') {
                        i += 2;
                        continue;
                    }
                    if (open == '{' && raw[i] == '{') ++depth;
                    if (raw[i] == close && --depth == 0) break;
                    ++i;
                }
                val = raw.substr(begin, i - begin);
                if (i < raw.size()) ++i;
            } else {
                while (i < raw.size() && raw[i] != ',' && raw[i] != '}' && raw[i] != ')') ++i;
                val = text::trim(raw.substr(begin, i - begin));
            }
            if (field == "year") field = "date";
            if (field == "journaltitle") field = "journal";
            if (field == "keywords") field = "tags";
            for (auto& f : fields())
                if (field == f.name && !val.empty()) rec.data.set(field, text::printable(val));
        }
    }
    if (std::none_of(types().begin(), types().end(), [&](const auto& t) { return t.first == rec.get("type"); }))
        rec.data.set("type", "misc");
    rec.legacy = false;
    apply_fields(rec, a);
    validate(rec);
    const auto folder = path(r, directory(rec.key));
    files::make_directories(path(r, catalog));
    if (!files::make_directory(folder)) throw Error("Diretório da referência já existe.");
    try {
        auto rel = source(c, rec, a.get("arquivo"), a.get("captura"));
        duplicates(c.workspace, c.project, rec, a.has("duplicata"));
        files::write_new(path(r, directory(rec.key) + "/legado.bib"), raw + "\n");
        auto remaining = original;
        remaining.erase(from, to - from);
        files::write_atomic(path(r, bibliography), remaining);
        save(c, rec, "incorporação de referência legada", {rel, directory(rec.key) + "/legado.bib"});
    } catch (...) {
        if (!files::exists(path(r, meta(rec.key)))) {
            files::write_atomic(path(r, bibliography), original);
            files::remove_tree(folder);
        }
        throw;
    }
    return result(c, rec,
                  "Referência incorporada com a mesma chave; BibTeX original preservado." +
                      move_away(a, a.get("arquivo")));
}
Result create(Context& c, const Arguments& a) {
    auto r = root(c);
    Record rec;
    rec.data.set("type", "article")
        .set("title", a.rest())
        .set("created", iso_now())
        .set("retired", false)
        .set("reading", "nao-lido");
    apply_fields(rec, a);
    validate(rec);
    auto generated = text::slug(rec.get("title")).substr(0, 70);
    rec.key = safe_key(a.get("chave", generated.empty() ? "referencia" : generated));
    const auto folder = path(r, directory(rec.key));
    for (const auto& old : list(c.workspace, c.project))
        if (old.key == rec.key) throw Error("Chave existente: " + rec.key + ". Escolha outra chave.");
    if (a.get("arquivo").empty() == a.get("captura").empty())
        throw Error("Informe exatamente uma fonte: --arquivo ou --captura.");
    duplicates(c.workspace, c.project, rec, a.has("duplicata"));
    if (!files::make_directory(path(r, catalog))) {
        if (!files::is_directory(path(r, catalog))) throw Error("Catálogo indisponível.");
    }
    if (!files::make_directory(folder)) throw Error("Diretório da referência já existe.");
    std::string rel;
    try {
        rel = source(c, rec, a.get("arquivo"), a.get("captura"));
        duplicates(c.workspace, c.project, rec, a.has("duplicata"));
        save(c, rec, "criação", {rel});
    } catch (...) {
        if (!files::exists(path(r, meta(rec.key)))) files::remove_tree(folder);
        throw;
    }
    return result(c, rec, "Referência criada: " + rec.key + "." + move_away(a, a.get("arquivo")));
}
Record managed(Context& c, const Arguments& a) {
    root(c);
    auto r = get(c.workspace, c.project, a.word(0));
    if (r.legacy) throw Error("Registro legado sem fonte. Use referencia adota <chave> --arquivo <caminho>.");
    return r;
}
Result edit(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    if (a.options.empty() || (a.options.size() == 1 && a.has("projeto"))) {
        Result x;
        x.open = c.project + "/referencia-alterar/" + rec.key;
        return x;
    }
    auto old_url = rec.get("url");
    auto before = rec.data;
    apply_fields(rec, a);
    if (auto p = before.find("provenance"); p && p->is_object()) {
        auto prov = *p;
        for (auto& f : fields())
            if (before.str(f.name) != rec.get(f.name)) prov.erase(f.name);
        rec.data.set("provenance", prov);
    }
    validate(rec);
    duplicates(c.workspace, c.project, rec, a.has("duplicata"));
    if (rec.get("url") != old_url) rec.data.erase("accessed");
    save(c, rec, "metadados alterados");
    return result(c, rec, "Referência alterada.");
}
Result update(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    std::string url = a.get("captura", rec.get("url")), file = a.get("arquivo");
    if (file.empty() && url.empty()) throw Error("Informe --arquivo ou --captura.");
    if (!file.empty() && a.has("captura")) throw Error("Informe apenas uma fonte.");
    auto rel = source(c, rec, file, file.empty() ? url : "");
    try {
        duplicates(c.workspace, c.project, rec, a.has("duplicata"));
        save(c, rec, file.empty() ? "fonte web capturada" : "nova versão do arquivo", {rel});
    } catch (...) {
        if (get(c.workspace, c.project, rec.key).get("file") != rel) files::remove_file(path(root(c), rel));
        throw;
    }
    return result(c, rec, "Fonte atualizada; versões anteriores conservadas." + move_away(a, file));
}
Result state(Context& c, const Arguments& a, bool retired) {
    auto rec = managed(c, a);
    if (rec.retired() != retired) {
        rec.data.set("retired", retired);
        save(c, rec, retired ? "retirada do projeto" : "restaurada ao projeto");
    }
    Result x;
    x.changed = true;
    x.message = retired ? "Referência retirada, sem exclusão." : "Referência restaurada.";
    return x;
}
std::string reading_code(std::string state) {
    state = text::plain(text::trim(state));
    std::replace(state.begin(), state.end(), ' ', '-');
    for (auto& [key, label] : reading_states())
        if (state == key || text::plain(label) == text::plain(state)) return key;
    throw Error("Leitura: nao-lido, em-leitura, lido, analisado ou nao-informado.");
}
Result set_reading(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    auto next = reading_code(a.rest(1));
    if (rec.reading() == next) {
        Result x;
        x.message = "Estado de leitura já registrado: " + reading_label(rec) + ".";
        return x;
    }
    auto previous = reading_label(rec);
    rec.data.set("reading", next).set("reading_changed", iso_now());
    save(c, rec, "leitura: " + previous + " para " + reading_label(rec));
    Result x;
    x.changed = true;
    x.message = rec.key + ": " + reading_label(rec) + ".";
    return x;
}
Result open_source(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    auto r = root(c);
    std::string file = rec.get("file");
    if (a.has("versao")) {
        auto n = a.get("versao");
        if (n.size() != 4 || n.find_first_not_of("0123456789") != std::string::npos)
            throw Error("Versão: quatro dígitos.");
        file.clear();
        for (auto& e : files::list(path(r, directory(rec.key) + "/Fontes")))
            if (e.regular && !e.link && text::starts_with(e.name, n + "."))
                file = directory(rec.key) + "/Fontes/" + e.name;
    }
    if (file.empty() || !text::starts_with(file, directory(rec.key) + "/Fontes/") || !files::is_file(path(r, file)))
        throw Error("Fonte não encontrada.");
    Result x;
    x.view = path(r, file);
    x.view_reference = rec.key;
    return x;
}
Result set_tag(Context& c, const Arguments& a) {
    auto rec = managed(c, a);
    auto value = text::trim(a.rest(1));
    if (value.empty() || value.find(',') != std::string::npos || text::has_control(value))
        throw Error("Informe uma etiqueta por comando.");
    auto values = tags(rec.get("tags"));
    auto pos =
        std::find_if(values.begin(), values.end(), [&](const auto& t) { return text::plain(t) == text::plain(value); });
    if (a.has("remove")) {
        if (pos != values.end()) values.erase(pos);
    } else if (pos == values.end())
        values.push_back(value);
    rec.data.set("tags", text::join(values, ", "));
    validate(rec);
    save(c, rec, std::string(a.has("remove") ? "etiqueta removida: " : "etiqueta adicionada: ") + value);
    return result(c, rec, "Etiquetas atualizadas.");
}
Result list_tags(Context& c, const Arguments&) {
    root(c);
    std::map<std::string, std::pair<std::string, int>> counts;
    for (auto& rec : list(c.workspace, c.project))
        if (!rec.retired() && !rec.legacy)
            for (auto& tag : tags(rec.get("tags"))) {
                auto& entry = counts[text::plain(tag)];
                if (entry.first.empty()) entry.first = tag;
                ++entry.second;
            }
    Result r;
    r.heads = {"Etiqueta", "Referências"};
    r.json = Json::array();
    std::vector<std::string> labels;
    for (auto& [key, value] : counts) {
        (void)key;
        r.rows.push_back({value.first, std::to_string(value.second)});
        r.json.push(Json::object().set("etiqueta", value.first).set("referencias", value.second));
        labels.push_back(value.first);
    }
    if (c.interactive) r.message = labels.empty() ? "Nenhuma etiqueta." : text::join(labels, ", ");
    return r;
}
Result linked(Context& c, const Arguments& a, bool essay) {
    auto rec = managed(c, a);
    auto title = a.rest(1);
    if (title.empty() || text::has_control(title)) throw Error("Informe o título do texto.");
    auto dir = "Notae/Referencias/" + rec.key + (essay ? "/Ensaios" : "/Notas");
    const auto r = root(c);
    files::make_directories(path(r, dir));
    auto slug = text::slug(title);
    if (slug.empty()) throw Error("Título sem identificador válido.");
    auto rel = dir + "/" + slug + ".org";
    files::write_new(path(r, rel), "#+TITLE: " + title + "\n#+STUDIUM_REFERENCE: " + rec.key + "\n#+STUDIUM_KIND: " +
                                       (essay ? "ensaio" : "nota") + "\n#+STUDIUM_VISIBILITY: private\n\n" +
                                       (essay ? "* Tese\n\n* Argumentação\n\n* Evidências e discussão\n\n* Conclusão\n"
                                              : "* Observações\n\n* Questões\n") +
                                       "\n");
    std::string registration;
    try {
        registration = notae::register_linked(r, rel, title, essay ? "ensaio" : "nota", rec.key);
    } catch (...) {
        files::remove_file(path(r, rel));
        throw;
    }
    append_event(r, rec.key, std::string(essay ? "ensaio criado: " : "nota criada: ") + title);
    record_change(c, "Notae: " + title, {rel, timeline(rec.key), registration});
    Result x;
    x.changed = true;
    x.message = "Texto vinculado: " + rel;
    if (a.has("abrir")) x.edit = path(r, rel);
    return x;
}
// External metadata is a suggestion, not a substitute for an attached source.
std::string scalar(const Json& j) {
    if (j.kind() == Json::Kind::String || j.kind() == Json::Kind::Number) return text::trim(text::printable(j.text()));
    if (j.kind() == Json::Kind::Array && !j.items().empty()) return scalar(j.items().front());
    return {};
}
std::string val(const Json& j, std::string_view k) {
    auto x = j.find(k);
    return x ? scalar(*x) : "";
}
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
int merge_metadata(Record& rec, const Json& data, const std::string& provider, bool replace = false) {
    Json provenance = Json::object();
    if (auto p = rec.data.find("provenance"); p && p->is_object()) provenance = *p;
    int count = 0;
    for (auto& [field, value] : data.members()) {
        if (value.kind() != Json::Kind::String || value.text().empty()) continue;
        if (!replace && !rec.get(field).empty()) continue;
        if (rec.get(field) == value.text()) continue;
        rec.data.set(field, value);
        provenance.set(field, Json::object().set("source", provider).set("retrieved", iso_now()));
        ++count;
    }
    rec.data.set("provenance", provenance);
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
Json fetch_json(const std::string& url, const std::string& service) {
    if (process::which("curl").empty()) throw Error("Instale curl para consultar " + service + ".");
    auto res = process::capture({"curl",
                                 "-q",
                                 "--fail",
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
                                 "Studium/0.4.0",
                                 "--header",
                                 "Accept: application/json",
                                 "--",
                                 url});
    if (!res.ok() || res.out.size() > 2097152)
        throw Error("Consulta a " + service + " indisponível. Verifique o identificador e a conexão.");
    try {
        return Json::parse(res.out);
    } catch (const std::exception&) {
        throw Error("Resposta JSON inválida de " + service + ".");
    }
}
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
struct Lookup {
    Json data;
    std::string provider;
};
Lookup lookup(std::string doi) {
    doi = normalize_doi(doi);
    if (process::which("curl").empty()) throw Error("Instale curl para consultar DOI.");
    const auto request = [&](const std::string& url, bool resolver) {
        std::vector<std::string> cmd = {"curl",
                                        "-q",
                                        "--fail",
                                        "--silent",
                                        "--show-error",
                                        "--globoff",
                                        "--path-as-is",
                                        "--proto",
                                        "=https",
                                        "--proto-redir",
                                        "=https",
                                        "--connect-timeout",
                                        "5",
                                        "--max-time",
                                        "15",
                                        "--max-filesize",
                                        "2097152",
                                        "--user-agent",
                                        "Studium/0.4.0"};
        if (resolver)
            cmd.insert(cmd.end(), {"--location", "--max-redirs", "5", "--header",
                                   "Accept: application/vnd.citationstyles.csl+json"});
        cmd.insert(cmd.end(), {"--", url});
        return process::capture(cmd);
    };
    for (bool resolver : {false, true}) {
        if (!resolver && text::starts_with(text::fold(doi), "10.48550/arxiv.")) continue;
        auto res =
            request((resolver ? "https://doi.org/" : "https://api.crossref.org/works/") + encode_url(doi), resolver);
        if (!res.ok() || res.out.size() > 2097152) continue;
        try {
            auto j = Json::parse(res.out);
            if (!resolver) {
                auto m = j.find("message");
                if (!m) continue;
                j = Json(*m);
            }
            auto data = from_csl(j);
            if (data.str("title").empty() || lower_id("doi", data.str("doi")) != lower_id("doi", doi)) continue;
            // Metadata access isn't a full-text access.
            data.erase("accessed");
            return {std::move(data), resolver ? "DOI (CSL JSON)" : "Crossref"};
        } catch (const std::exception&) {
            continue;
        }
    }
    throw Error(
        "Não foi possível recuperar metadados desse DOI. Verifique o identificador, a conexão e os limites dos serviços.");
}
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
Result preview_identifier(Context& c, const Arguments& a) {
    root(c);
    auto hit = lookup_identifier(a.word(0), a.word(1));
    Result x;
    x.json = hit.data;
    x.heads = {"Campo", "Valor"};
    for (auto& f : fields())
        if (!hit.data.str(f.name).empty()) x.rows.push_back({f.label, hit.data.str(f.name)});
    x.message = hit.provider + ": " + hit.data.str("title");
    return x;
}
Result preview_doi(Context& c, const Arguments& a) {
    root(c);
    auto hit = lookup(a.word(0));
    Result x;
    x.json = hit.data;
    x.heads = {"Campo", "Valor"};
    for (auto& f : fields())
        if (!hit.data.str(f.name).empty()) x.rows.push_back({f.label, hit.data.str(f.name)});
    x.message = hit.provider + ": " + hit.data.str("title");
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
    auto hit = lookup(a.word(0));
    Record rec;
    merge_metadata(rec, hit.data, hit.provider);
    rec.key = a.has("chave") ? safe_key(a.get("chave")) : unique_key(c.workspace, c.project, "", rec);
    store_new(c, rec, a, "importação por DOI: " + hit.provider);
    return result(c, rec,
                  "DOI importado: " + rec.key + (rec.get("file").empty() ? "; fonte pendente." : ".") +
                      move_away(a, a.get("arquivo")));
}
Result import_identifier(Context& c, const Arguments& a) {
    root(c);
    auto hit = lookup_identifier(a.word(0), a.word(1));
    Record rec;
    merge_metadata(rec, hit.data, hit.provider);
    rec.key = a.has("chave") ? safe_key(a.get("chave")) : unique_key(c.workspace, c.project, "", rec);
    store_new(c, rec, a, "importação por " + a.word(0) + ": " + hit.provider);
    return result(c, rec,
                  "Registro importado: " + rec.key + (rec.get("file").empty() ? "; fonte pendente." : ".") +
                      move_away(a, a.get("arquivo")));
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
    auto hit = lookup_identifier(kind, id);
    for (auto key : {"doi", "pmid", "isbn", "arxiv"})
        if (!rec.get(key).empty() && !hit.data.str(key).empty() &&
            lower_id(key, rec.get(key)) != lower_id(key, hit.data.str(key)))
            throw Error("Identificador " + std::string(key) +
                        " incompatível com o registro. Confira a ficha antes de complementar.");
    auto count = merge_metadata(rec, hit.data, hit.provider);
    if (!count) {
        Result x;
        x.message = "Nenhum campo vazio preenchido; dados existentes preservados.";
        return x;
    }
    validate(rec);
    duplicates(c.workspace, c.project, rec, a.has("duplicata"));
    save(c, rec, "complementação por " + kind + ": " + hit.provider + " (" + std::to_string(count) + " campos)");
    return result(c, rec, std::to_string(count) + " campos preenchidos; dados existentes preservados.");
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
    auto response =
        fetch_json("https://api.unpaywall.org/v2/" + encode_url(doi) + "?email=" + encode_url(email), "Unpaywall");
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
                    located ? "Localização aberta registrada na ficha. Confira a versão antes de anexar."
                            : "Nenhuma localização aberta encontrada pelo Unpaywall.");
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
    for (auto& j : items.items()) {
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
Result export_records(Context& c, const Arguments& a) {
    auto r = root(c);
    auto format = a.word(0, "bibtex");
    std::string data, ext;
    Json arr = Json::array();
    int missing = 0;
    for (auto& rec : list(c.workspace, c.project))
        if (!rec.legacy && (!rec.retired() || a.has("retiradas"))) {
            if (rec.missing && !a.has("sem-fonte")) {
                ++missing;
                continue;
            }
            if (format == "bibtex" || format == "biblatex")
                data += bibtex(rec, format == "biblatex");
            else if (format == "ris")
                data += ris(rec);
            else
                arr.push(csl(rec));
        }
    if (format == "bibtex" || format == "biblatex")
        ext = "bib";
    else if (format == "ris")
        ext = "ris";
    else if (format == "csl-json") {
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
        throw Error("Formato: bibtex, biblatex, ris, csl-json ou csl.");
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
    if (missing) x.message += "; " + std::to_string(missing) + " sem fonte omitidas (use --sem-fonte para incluir).";
    return x;
}
}  // namespace

std::string bibtex_entry(const Record& record, bool biblatex) { return bibtex(record, biblatex); }
const std::vector<Field>& fields() {
    static const std::vector<Field> v = {{"type", "Tipo", "IDENTIFICAÇÃO"},
                                         {"title", "Título", ""},
                                         {"author", "Autoria", ""},
                                         {"date", "Publicação", ""},
                                         {"publisher", "Publicador", ""},
                                         {"journal", "Periódico", ""},
                                         {"booktitle", "Obra coletiva", ""},
                                         {"editor", "Editor", ""},
                                         {"translator", "Tradutor", ""},
                                         {"edition", "Edição", ""},
                                         {"volume", "Volume", ""},
                                         {"number", "Número", ""},
                                         {"pages", "Páginas", ""},
                                         {"series", "Série", ""},
                                         {"institution", "Instituição", ""},
                                         {"address", "Local", ""},
                                         {"language", "Idioma", ""},
                                         {"doi", "DOI", "IDENTIFICADORES"},
                                         {"isbn", "ISBN", ""},
                                         {"issn", "ISSN", ""},
                                         {"pmid", "PMID", ""},
                                         {"pmcid", "PMCID", ""},
                                         {"arxiv", "arXiv", ""},
                                         {"url", "URL", ""},
                                         {"howpublished", "Meio", ""},
                                         {"version", "Versão", ""},
                                         {"organization", "Organização", ""},
                                         {"chapter", "Capítulo", ""},
                                         {"school", "Universidade", ""},
                                         {"patentnumber", "Nº de patente", ""},
                                         {"lccn", "LCCN", ""},
                                         {"oclc", "OCLC", ""},
                                         {"isrn", "ISRN", ""},
                                         {"eventtitle", "Evento", ""},
                                         {"eventdate", "Data do evento", ""},
                                         {"location", "Local do evento", ""},
                                         {"copyright", "Direitos", ""},
                                         {"abstract", "Resumo", "CLASSIFICAÇÃO"},
                                         {"tags", "Etiquetas", ""},
                                         {"note", "Observação", ""}};
    return v;
}
const std::vector<std::pair<std::string, std::string>>& types() {
    static const std::vector<std::pair<std::string, std::string>> v = {{"article", "Artigo"},
                                                                       {"book", "Livro"},
                                                                       {"incollection", "Capítulo"},
                                                                       {"inproceedings", "Congresso"},
                                                                       {"thesis", "Tese / dissertação"},
                                                                       {"report", "Relatório"},
                                                                       {"webpage", "Página web"},
                                                                       {"standard", "Norma"},
                                                                       {"patent", "Patente"},
                                                                       {"dataset", "Dados"},
                                                                       {"software", "Software"},
                                                                       {"manual", "Manual"},
                                                                       {"misc", "Outro"}};
    return v;
}
std::vector<std::pair<std::string, std::string>> styles() {
    return {{"ABNT", "associacao-brasileira-de-normas-tecnicas"},
            {"APA", "apa"},
            {"IEEE", "ieee"},
            {"Vancouver", "vancouver"},
            {"Chicago", "chicago-author-date"},
            {"SBC", "sociedade-brasileira-de-computacao"},
            {"ACM", "association-for-computing-machinery"}};
}
std::vector<std::pair<std::string, std::string>> installed_styles(const std::string& root) {
    auto out = styles();
    for (auto& entry : files::list(path(root, "Bibliotheca/Estilos"))) {
        if (!entry.regular || entry.link || files::extension(entry.name) != ".csl") continue;
        auto id = files::stem(entry.name);
        if (std::none_of(out.begin(), out.end(), [&](const auto& p) { return p.second == id; }))
            out.emplace_back(id, id);
    }
    return out;
}
std::string directory(const std::string& key) { return std::string(catalog) + "/" + safe_key(key); }
std::string timeline(const std::string& key) { return directory(key) + "/historico.org"; }
std::vector<Record> list(const Workspace& w, const std::string& p) {
    std::vector<Record> out;
    std::set<std::string> keys;
    auto r = w.project_path(p);
    for (auto& d : files::list(path(r, catalog))) {
        if (!d.directory || d.link) continue;
        auto m = path(r, meta(d.name));
        if (!files::is_file(m)) continue;
        Record rec;
        rec.key = d.name;
        // One record that cannot be read is listed as such, with the reason; the others stay usable.
        try {
            const files::Loaded raw = files::load(m, kRecordLimit);
            if (!raw.ok()) throw Error(raw.reason());
            rec.data = Json::parse(raw.bytes);
            if (!rec.data.is_object()) throw Error("não é um objeto JSON");
            // A record of a newer Studium may mean something this one does not know: read-only for it.
            if (rec.data.num("schema", 1) > 1)
                throw Error("é de uma versão mais nova do Studium (esquema " + std::to_string(rec.data.num("schema")) +
                            ")");
        } catch (const std::exception& e) {
            rec.problem = e.what();
            rec.data = Json::object().set("title", "Registro ilegível: " + text::printable(rec.problem));
            keys.insert(rec.key);
            out.push_back(std::move(rec));
            continue;
        }
        auto source = rec.get("file");
        rec.missing = source.empty() || !text::starts_with(source, directory(rec.key) + "/Fontes/") ||
                      !files::is_file(path(r, source));
        for (auto& line : text::lines(files::read(path(r, timeline(rec.key)), 16 * 1024 * 1024))) {
            auto sep = line.find(" | consulta local: ");
            if (text::starts_with(line, "- ") && sep != std::string::npos) {
                ++rec.consultations;
                rec.last_consulted = line.substr(2, sep - 2);
            }
        }
        keys.insert(rec.key);
        out.push_back(std::move(rec));
    }
    for (auto& old : w.references(p))
        if (!keys.count(old.key)) {
            Record rec;
            rec.key = old.key;
            rec.legacy = true;
            rec.data.set("type", old.type).set("title", old.title).set("author", old.author).set("date", old.year);
            out.push_back(std::move(rec));
        }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) {
        if (a.retired() != b.retired()) return !a.retired();
        if (a.legacy != b.legacy) return !a.legacy;
        return a.key < b.key;
    });
    return out;
}
Record get(const Workspace& w, const std::string& p, const std::string& key) {
    for (auto& rec : list(w, p))
        if (rec.key == key) {
            if (!rec.problem.empty()) throw Error(unreadable(rec));
            return rec;
        }
    throw Error("Referência não encontrada: " + key + ".");
}
std::vector<std::string> note_created(const std::string& r, const std::string& rel, const std::string& title) {
    if (!text::starts_with(rel, "Notae/Referencias/")) return {};
    auto parts = text::split(rel, '/');
    if (parts.size() != 5 || (parts[3] != "Notas" && parts[3] != "Ensaios") || !files::is_file(path(r, meta(parts[2]))))
        return {};
    append_event(r, parts[2], std::string(parts[3] == "Ensaios" ? "ensaio criado: " : "nota criada: ") + title);
    return {timeline(parts[2])};
}
std::vector<std::string> note_edited(const std::string& r, const std::string& rel) {
    if (!text::starts_with(rel, "Notae/Referencias/")) return {};
    auto parts = text::split(rel, '/');
    if (parts.size() != 5 || (parts[3] != "Notas" && parts[3] != "Ensaios") || !files::is_file(path(r, meta(parts[2]))))
        return {};
    append_event(r, parts[2], std::string(parts[3] == "Ensaios" ? "ensaio editado: " : "nota editada: ") + parts[4]);
    return {timeline(parts[2])};
}
void record_access(Context& c, const std::string& key, const std::string& file) {
    auto r = root(c);
    auto rec = get(c.workspace, c.project, key);
    if (rec.legacy) throw Error("Registro legado sem fonte.");
    auto rel = files::relative(r, file);
    if (!text::starts_with(rel, directory(key) + "/Fontes/") || !files::is_file(path(r, rel)))
        throw Error("Fonte não encontrada.");
    append_event(r, key, "consulta local: " + files::name(rel));
    record_change(c, "Bibliotheca: consulta local de " + key, {timeline(key)});
}
const std::vector<std::pair<std::string, std::string>>& reading_states() {
    // Situations are written in lower case, like every other situation (docs/DESIGN.md, 3.3).
    static const std::vector<std::pair<std::string, std::string>> states = {{"nao-informado", "não informado"},
                                                                            {"nao-lido", "não lido"},
                                                                            {"em-leitura", "em leitura"},
                                                                            {"lido", "lido"},
                                                                            {"analisado", "analisado"}};
    return states;
}
std::string reading_label(const Record& rec) {
    for (auto& [key, label] : reading_states())
        if (rec.reading() == key) return label;
    return "não informado";
}
const Json* current_open_access(const Record& rec) {
    auto oa = rec.data.find("open_access");
    return oa && oa->is_object() && !rec.get("doi").empty() &&
                   lower_id("doi", oa->str("doi")) == lower_id("doi", rec.get("doi"))
               ? oa
               : nullptr;
}
Audit audit(const Workspace& w, const std::string& project) {
    Audit out;
    auto records = list(w, project);
    auto r = w.project_path(project);
    std::map<std::string, const Record*> by_key;
    for (auto& rec : records) by_key[rec.key] = &rec;
    auto issue = [&](const Record& rec, std::string category, std::string detail) {
        out.issues.push_back({rec.key, std::move(category), std::move(detail), {}, true});
    };
    // Only assess active or pending records. Retired records still participate in
    // citation checks, and duplicate candidates never trigger automatic edits.
    for (auto& rec : records) {
        if (rec.retired()) continue;
        if (rec.legacy) {
            issue(rec, "Fonte", "Registro legado: fonte não vinculada.");
            continue;
        }
        if (rec.missing) issue(rec, "Fonte", "Arquivo original ausente.");
        std::vector<std::string> empty;
        if (rec.get("title").empty()) empty.push_back("título");
        if (rec.get("author").empty() && rec.get("editor").empty() && rec.get("organization").empty() &&
            rec.get("institution").empty())
            empty.push_back("autoria");
        if (rec.get("date").empty()) empty.push_back("data");
        auto type = rec.get("type");
        if (type == "article" && rec.get("journal").empty()) empty.push_back("periódico");
        if ((type == "incollection" || type == "inproceedings") && rec.get("booktitle").empty())
            empty.push_back("obra/evento");
        if (type == "book" && rec.get("publisher").empty()) empty.push_back("publicador");
        if (type == "thesis" && rec.get("school").empty() && rec.get("institution").empty())
            empty.push_back("instituição");
        if (type == "webpage" && rec.get("url").empty()) empty.push_back("URL");
        if (!empty.empty()) issue(rec, "Metadados", "Conferir: " + text::join(empty, ", ") + ".");
        if (!rec.get("doi").empty()) try {
                normalize_doi(rec.get("doi"));
            } catch (const Error&) {
                issue(rec, "Identificador", "DOI com formato inválido.");
            }
        if (!rec.get("isbn").empty() && canonical_isbn(rec.get("isbn")).empty())
            issue(rec, "Identificador", "ISBN com formato ou dígito inválido.");
        if (!rec.get("pmid").empty()) try {
                pmid_id(rec.get("pmid"));
            } catch (const Error&) {
                issue(rec, "Identificador", "PMID com formato inválido.");
            }
        // An arXiv version suffix can be valid in a manually recorded citation.
        try {
            duplicates_in(records, rec, false);
        } catch (const Error& e) {
            issue(rec, "Duplicata", e.what());
        }
    }
    // Deliberately limited citation recognition: bracketed Org/Pandoc citations
    // and common LaTeX cite commands. No evaluation of macros, markup or PDF.
    std::map<std::string, std::set<std::string>> seen;
    for (const auto& doc : w.documents(project, "Scriptorium")) {
        const auto ext = files::extension(doc.path);
        if (ext != ".org" && ext != ".md" && ext != ".tex" && ext != ".markdown") continue;
        ++out.documents;
        constexpr size_t max_doc = 2 * 1024 * 1024;
        auto file = path(r, doc.path), body = files::read(file, max_doc);
        if (doc.size > max_doc || body.size() != doc.size) {
            out.complete = false;
            out.issues.push_back({{}, "Documento", "Não verificado: " + doc.path, doc.path, false});
            continue;
        }
        for (const std::string& key : markup::cited_keys(body, ext == ".tex")) {
            ++out.citations;
            seen[key].insert(doc.path);
        }
    }
    for (auto& [key, docs] : seen)
        for (const auto& doc : docs) {
            auto it = by_key.find(key);
            if (it == by_key.end())
                out.issues.push_back({key, "Citação", "Chave não cadastrada: " + doc, doc, false});
            else if (it->second->retired())
                out.issues.push_back({key, "Citação", "Referência retirada citada: " + doc, doc, true});
            else if (it->second->missing && !it->second->legacy)
                out.issues.push_back({key, "Citação", "Referência sem fonte citada: " + doc, doc, true});
        }
    // Don't infer "unused" when part of the manuscript wasn't checked.
    if (out.complete && out.documents > 0)
        for (const auto& rec : records)
            if (!rec.retired() && !seen.count(rec.key)) issue(rec, "Uso", "Sem citação reconhecida no Scriptorium.");
    return out;
}

Arguments parse_filter(std::string_view expression) {
    Arguments a;
    for (auto part : text::split(expression, ';')) {
        part = text::trim(part);
        if (part.empty()) continue;
        auto eq = part.find('=');
        if (eq == std::string::npos) {
            if (part == "sem-fonte" || part == "nao-consultadas" || part == "ativas")
                a.options[part] = "sim";
            else
                a.options["busca"] = part;
        } else {
            auto k = text::plain(text::trim(part.substr(0, eq))), v = text::trim(part.substr(eq + 1));
            if (k != "autor" && k != "periodico" && k != "tipo" && k != "ano" && k != "de" && k != "ate" &&
                k != "etiqueta" && k != "busca" && k != "leitura")
                throw Error("Filtro desconhecido: " + k);
            if (v.empty()) throw Error("Informe o valor de " + k);
            a.options[k] = v;
        }
    }
    return a;
}
bool matches(const Record& r, const Arguments& a) {
    auto has = [&](std::string_view key, std::string value) {
        return !a.has(key) || text::plain(value).find(text::plain(a.get(key))) != std::string::npos;
    };
    if (a.has("leitura") && reading_code(a.get("leitura")) != r.reading()) return false;
    if (a.has("ativas") && r.retired()) return false;
    if (a.has("sem-fonte") && !r.missing && !r.legacy) return false;
    if (a.has("nao-consultadas") && r.consultations > 0) return false;
    if (!has("autor", r.get("author")) || !has("periodico", r.get("journal")) || !has("etiqueta", r.get("tags")) ||
        !has("busca", r.key + " " + r.get("title") + " " + r.get("author") + " " + r.get("tags")))
        return false;
    if (a.has("tipo")) {
        auto t = text::plain(a.get("tipo"));
        bool ok = t == text::plain(r.get("type"));
        for (auto& [k, label] : types())
            if (k == r.get("type") && text::plain(label).find(t) != std::string::npos) ok = true;
        if (!ok) return false;
    }
    auto date = r.get("date");
    if (a.has("ano") && date.substr(0, 4) != a.get("ano")) return false;
    for (auto k : {"de", "ate"})
        if (a.has(k)) {
            auto bound = a.get(k);
            bool valid = (bound.size() == 4 || bound.size() == 7 || bound.size() == 10);
            for (size_t i = 0; i < bound.size(); ++i)
                valid = valid && ((i == 4 || i == 7) ? bound[i] == '-' : bound[i] >= '0' && bound[i] <= '9');
            if (!valid) throw Error("Filtro de data: use AAAA, AAAA-MM ou AAAA-MM-DD.");
            if (date.empty()) return false;
            auto d = date.substr(0, bound.size());
            if (std::string(k) == "de" ? d < bound : d > bound) return false;
        }
    return true;
}
std::vector<Command> commands() {
    std::vector<Option> opts;
    for (auto& f : fields()) {
        auto name = option_name(f.name);
        opts.push_back({name, name == f.name ? std::string_view{} : std::string_view(f.name), "<valor>", f.label});
    }
    opts.push_back({"duplicata", "", "", "permite duplicata após verificação"});
    auto new_opts = opts;
    new_opts.insert(new_opts.end(), {{"chave", "", "<chave>", "chave de citação"},
                                     {"arquivo", "", "<caminho>", "fonte local"},
                                     {"captura", "", "<url>", "captura web"},
                                     {"mover", "", "", "o original sai da pasta de origem e fica só no projeto"}});
    return {
        {"referencia nova", "", "<título>", "Cadastra referência com fonte obrigatória", new_opts, Scope::Everywhere,
         create},
        {"referencia adota", "", "<chave>", "Incorpora BibTeX legado com fonte e mesma chave", new_opts,
         Scope::Everywhere, adopt},
        {"referencia altera", "", "<chave>", "Altera os metadados", opts, Scope::Everywhere, edit},
        {"referencia ficha",
         "",
         "<chave>",
         "Abre a ficha bibliográfica",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             root(c);
             auto rec = get(c.workspace, c.project, a.word(0));
             Result x;
             x.open = c.project + "/referencia/" + rec.key;
             return x;
         }},
        {"referencia fonte",
         "",
         "<chave>",
         "Abre uma fonte local",
         {{"versao", "", "<número>", "versão da fonte, quatro dígitos"}},
         Scope::Everywhere,
         open_source},
        {"referencia atualiza",
         "",
         "<chave>",
         "Captura novamente a URL ou acrescenta arquivo",
         {{"arquivo", "", "<caminho>", "nova fonte local"},
          {"captura", "", "<url>", "nova captura web"},
          {"duplicata", "", "", "permite duplicata"},
          {"mover", "", "", "o original sai da pasta de origem e fica só no projeto"}},
         Scope::Everywhere,
         update},
        {"referencia retira",
         "",
         "<chave>",
         "Retira sem apagar",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return state(c, a, true); }},
        {"referencia restaura",
         "",
         "<chave>",
         "Restaura referência retirada",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return state(c, a, false); }},
        {"referencia historico",
         "",
         "<chave>",
         "Exibe a linha do tempo",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto rec = managed(c, a);
             Result x;
             if (c.interactive)
                 x.open = c.project + "/referencia-historico/" + rec.key;
             else
                 x.text = files::read(path(root(c), timeline(rec.key)));
             return x;
         }},
        {"referencia etiqueta",
         "",
         "<chave> <etiqueta>",
         "Adiciona ou remove uma etiqueta",
         {{"remove", "", "", "remove esta etiqueta"}},
         Scope::Everywhere,
         set_tag},
        {"referencia etiquetas", "", "", "Lista etiquetas das referências ativas", {}, Scope::Everywhere, list_tags},
        {"referencia nota",
         "",
         "<chave> <título>",
         "Cria nota vinculada",
         {{"abrir", "", "", "abre no editor"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return linked(c, a, false); }},
        {"referencia ensaio",
         "",
         "<chave> <título>",
         "Cria ensaio vinculado",
         {{"abrir", "", "", "abre no editor"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return linked(c, a, true); }},
        {"referencia leitura",
         "",
         "<chave> <estado>",
         "Registra estado de leitura informado pelo pesquisador",
         {},
         Scope::Everywhere,
         set_reading},
        {"referencia auditoria",
         "",
         "",
         "Verifica fontes, metadados, duplicatas e citações locais",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             root(c);
             auto a = audit(c.workspace, c.project);
             Result x;
             x.heads = {"Chave", "Categoria", "Constatação"};
             x.json = Json::object();
             Json findings = Json::array();
             for (auto& i : a.issues) {
                 x.rows.push_back({i.key, i.category, i.detail});
                 findings.push(Json::object()
                                   .set("key", i.key)
                                   .set("category", i.category)
                                   .set("detail", i.detail)
                                   .set("document", i.document));
             }
             x.json.set("documents", a.documents)
                 .set("citations", a.citations)
                 .set("complete", a.complete)
                 .set("findings", findings);
             x.message = text::count(a.issues.size(), "constatação", "constatações") + ", " +
                         text::count(a.documents, "documento", "documentos") + " do Scriptorium.";
             if (c.interactive) x.open = c.project + "/referencia-auditoria";
             return x;
         }},
        {"referencia consulta-id",
         "",
         "<tipo> <identificador>",
         "Consulta DOI, PMID, ISBN ou arXiv sem cadastrar",
         {},
         Scope::Shell,
         preview_identifier},
        {"referencia importa-id",
         "",
         "<tipo> <identificador>",
         "Importa por identificador exato",
         {{"chave", "", "<chave>", "chave de citação"},
          {"arquivo", "", "<caminho>", "fonte local"},
          {"duplicata", "", "", "permite duplicata"},
          {"mover", "", "", "o original sai da pasta de origem e fica só no projeto"}},
         Scope::Everywhere,
         import_identifier},
        {"referencia acesso-aberto",
         "",
         "<chave>",
         "Consulta uma localização aberta pelo DOI já cadastrado",
         {{"email", "", "<email>", "e-mail exigido pelo Unpaywall"}},
         Scope::Everywhere,
         lookup_open_access},
        {"referencia abre-acesso-aberto",
         "",
         "<chave>",
         "Abre localização aberta registrada",
         {},
         Scope::Everywhere,
         open_access_location},
        {"referencia consulta-doi", "", "<doi>", "Consulta metadados sem cadastrar", {}, Scope::Shell, preview_doi},
        {"referencia importa-doi",
         "",
         "<doi>",
         "Importa metadados por DOI, com fonte opcional",
         {{"chave", "", "<chave>", "chave de citação"},
          {"arquivo", "", "<caminho>", "fonte local"},
          {"duplicata", "", "", "permite duplicata"},
          {"mover", "", "", "o original sai da pasta de origem e fica só no projeto"}},
         Scope::Everywhere,
         import_doi},
        {"referencia completa",
         "",
         "<chave>",
         "Preenche campos vazios por identificador",
         {{"doi", "", "<doi>", "DOI"},
          {"pmid", "", "<pmid>", "PMID"},
          {"isbn", "", "<isbn>", "ISBN"},
          {"arxiv", "", "<arxiv>", "arXiv"},
          {"duplicata", "", "", "permite duplicata"}},
         Scope::Everywhere,
         complete_doi},
        {"referencia importa-pdf",
         "",
         "<arquivo>",
         "Cadastra PDF por extração de metadados",
         {{"online", "", "", "consulta DOI identificado"},
          {"titulo", "", "<título>", "título manual"},
          {"tipo", "", "<tipo>", "tipo manual"},
          {"chave", "", "<chave>", "chave de citação"},
          {"duplicata", "", "", "permite duplicata"},
          {"mover", "", "", "o original sai da pasta de origem e fica só no projeto"},
          {"titulo-padrao", "", "<título>", "título usado quando o PDF não tiver um"}},
         Scope::Everywhere,
         import_pdf},
        {"referencia extrai",
         "",
         "<chave>",
         "Extrai metadados de PDF local",
         {{"online", "", "", "consulta o DOI identificado"}, {"duplicata", "", "", "permite duplicata"}},
         Scope::Everywhere,
         extract_pdf},
        {"referencia importa",
         "",
         "<arquivo>",
         "Importa BibTeX, BibLaTeX, RIS ou CSL JSON",
         {{"formato", "", "<formato>", "formato da biblioteca"},
          {"prever", "", "", "simula sem gravar"},
          {"duplicata", "", "", "permite duplicatas com novas chaves"},
          {"mover", "", "", "o original sai da pasta de origem e fica só no projeto"}},
         Scope::Everywhere,
         import_file},
        {"referencia lista",
         "",
         "",
         "Lista e filtra referências gerenciadas e legadas",
         {{"ativas", "", "", "oculta retiradas"},
          {"etiqueta", "", "<texto>", "filtra por etiqueta"},
          {"busca", "", "<texto>", "busca livre"},
          {"autor", "", "<texto>", "autoria"},
          {"periodico", "", "<texto>", "periódico"},
          {"tipo", "", "<tipo>", "tipo documental"},
          {"ano", "", "<AAAA>", "ano"},
          {"de", "", "<data>", "publicação inicial"},
          {"ate", "", "<data>", "publicação final"},
          {"sem-fonte", "", "", "fontes pendentes"},
          {"nao-consultadas", "", "", "sem consulta registrada"},
          {"leitura", "", "<estado>", "estado de leitura"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             root(c);
             Result x;
             x.heads = {"Chave", "Título", "Autoria", "Ano", "Estado", "Última consulta", "Consultas", "Leitura"};
             x.json = Json::array();
             for (auto& r : list(c.workspace, c.project)) {
                 if (!matches(r, a)) continue;
                 auto state = r.legacy ? "legada" : r.retired() ? "retirada" : r.missing ? "sem fonte" : "ativa";
                 x.rows.push_back({r.key, r.get("title"), r.get("author"), r.get("date").substr(0, 4), state,
                                   r.last_consulted, std::to_string(r.consultations), reading_label(r)});
                 auto j = r.data;
                 j.set("key", r.key)
                     .set("state", state)
                     .set("missing", r.missing || r.legacy)
                     .set("last_consulted", r.last_consulted)
                     .set("consultations", r.consultations)
                     .set("reading", r.reading())
                     .set("reading_label", reading_label(r));
                 x.json.push(j);
             }
             if (c.interactive) {
                 x.open = c.project + "/bibliotheca";
                 x.bibliography_filter = a;
             }
             return x;
         }},
        {"referencia exporta",
         "",
         "<formato>",
         "Exporta BibTeX, BibLaTeX, RIS, CSL JSON ou CSL",
         {{"saida", "", "<caminho>", "arquivo em Bibliotheca/Exportacoes"},
          {"estilo", "", "<norma>", "estilo CSL"},
          {"retiradas", "", "", "inclui retiradas"},
          {"sem-fonte", "", "", "inclui fontes pendentes deliberadamente"}},
         Scope::Everywhere,
         export_records},
        {"referencia estilos", "", "", "Lista repositório de estilos", {}, Scope::Everywhere, style_list},
        {"referencia estilo instala",
         "",
         "<norma>",
         "Instala estilo CSL local ou do repositório oficial",
         {{"arquivo", "", "<caminho>", "arquivo CSL local"}},
         Scope::Everywhere,
         style_install}};
}
}  // namespace studium::bib
