// The sources of the Bibliotheca as files that must stay what they were when they came in (BIB-006): every version
// is checked against the SHA-256 its record keeps, at the audit and when it is opened; nothing here ever updates a
// recorded SHA-256, nor removes a reference because its file changed. A version that changed or left can be brought
// back from a verified backup. Web captures keep the page as it came and, beside it, a copy that opens without the
// network, with the resources that could be brought (BIB-005).
#include <algorithm>
#include "core/alteracao.hpp"
#include <cctype>
#include <cstdio>
#include <map>
#include <set>

#include "base/files.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/backup.hpp"
#include "core/bibliotheca_interno.hpp"
#include "core/notae.hpp"

namespace studium::bib {
namespace {

// The SHA-256 of the sources, kept by their identity in the cache (disposable): a file whose size, time and inode
// did not change is not read again. What the cache says is never taken for the recorded SHA-256: it only spares
// reading a file again to find the same sum.
class Sums {
public:
    explicit Sums(const std::string& project, bool fresh = false) : root_(project), fresh_(fresh) {
        file_ = files::join(files::cache_root(), "fontes/" + sha256(files::absolute(project)).substr(0, 16) + ".tsv");
        const files::Loaded l = files::load(file_, 32u << 20);
        if (!l.ok()) return;
        for (const std::string& line : text::lines(l.bytes)) {
            const auto f = text::split(line, '\t');
            if (f.size() != 5 || f[4].size() != 64) continue;
            try {
                known_[f[0]] = {std::stoull(f[1]), std::stoll(f[2]), std::stoull(f[3]), f[4]};
            } catch (const std::exception&) {}
        }
    }
    ~Sums() {
        if (!dirty_) return;
        std::string out;
        for (const auto& [rel, k] : known_)
            out += rel + "\t" + std::to_string(k.size) + "\t" + std::to_string(k.modified) + "\t" +
                   std::to_string(k.inode) + "\t" + k.sha + "\n";
        try {
            files::make_directories(files::parent(file_));
            files::write_atomic(file_, out, 0600);
        } catch (const std::exception&) {}  // a cache that cannot be written is read again next time
    }
    Sums(const Sums&) = delete;
    Sums& operator=(const Sums&) = delete;

    // The sum of `rel` now, or "" with the reason ("ausente", "ilegível").
    std::string of(const std::string& rel, std::string* why) {
        const std::string full = files::safe(root_, rel);
        const std::optional<files::Entry> st = files::stat(full);
        if (!st || files::is_link(full)) {
            *why = "ausente";
            return {};
        }
        if (!st->regular) {
            *why = "ilegível";
            return {};
        }
        const auto it = known_.find(rel);
        if (!fresh_ && it != known_.end() && it->second.size == st->size && it->second.modified == st->modified_ns &&
            it->second.inode == st->inode)
            return it->second.sha;
        std::string sha;
        try {
            const auto before = files::stamp(full);
            sha = files::sha256_of(full);
            if (!before || files::stamp(full) != before || before->inode != st->inode ||
                before->modified != st->modified_ns || before->size != st->size)
                throw Error("Fonte modificada durante a conferência.");
        } catch (const Error&) {
            *why = "ilegível";
            return {};
        }
        known_[rel] = {st->size, st->modified_ns, st->inode, sha};
        dirty_ = true;
        return sha;
    }

private:
    struct Known {
        uintmax_t size = 0;
        long long modified = 0;
        uintmax_t inode = 0;
        std::string sha;
    };
    std::string root_, file_;
    std::map<std::string, Known> known_;
    bool dirty_ = false, fresh_ = false;
};

std::vector<SourceState> states_with(Sums& sums, const Record& rec) {
    std::vector<SourceState> out;
    if (rec.legacy || !rec.problem.empty()) return out;
    std::vector<const Json*> versions;
    if (const Json* v = rec.data.find("sources"); v && v->kind() == Json::Kind::Array)
        for (const Json& x : v->items()) versions.push_back(&x);
    Json single;
    if (versions.empty() && !rec.get("file").empty()) {
        single = Json::object().set("file", rec.get("file")).set("sha256", rec.get("sha256"));
        versions.push_back(&single);
    }
    for (const Json* v : versions) {
        SourceState s;
        s.file = v->str("file");
        s.sha256 = v->str("sha256");
        s.added = v->str("added");
        s.kind = v->str("kind");
        s.url = v->str("url");
        s.original = v->str("original");
        s.current = s.file == rec.get("file");
        std::string why;
        if (!text::starts_with(s.file, directory(rec.key) + "/Fontes/"))
            s.state = "fora do lugar";
        else if (const std::string now = sums.of(s.file, &why); now.empty())
            s.state = why;
        else
            s.state = s.sha256.empty() ? "sem SHA-256 registrado" : now == s.sha256 ? "íntegra" : "alterada";
        out.push_back(std::move(s));
    }
    return out;
}

}  // namespace

std::vector<SourceState> source_states(const Workspace& w, const std::string& p, const Record& rec) {
    Sums sums(w.project_path(p));
    return states_with(sums, rec);
}

std::map<std::string, std::vector<SourceState>> all_source_states(const Workspace& w, const std::string& p,
                                                                  const std::vector<Record>& records, bool fresh) {
    Sums sums(w.project_path(p), fresh);
    std::map<std::string, std::vector<SourceState>> out;
    for (const Record& rec : records) out[rec.key] = states_with(sums, rec);
    return out;
}

std::vector<BrokenAnchor> broken_anchors(const Workspace& w, const std::string& p) {
    std::vector<BrokenAnchor> out;
    std::map<std::string, Record> refs;
    for (Record& r : list(w, p)) refs[r.key] = std::move(r);
    Sums sums(w.project_path(p));
    std::vector<notae::Note> notes;
    try {
        notes = notae::list(w, p);
    } catch (const Error&) {
        return out;
    }
    for (const notae::Note& n : notes) {
        const Json* a = n.data.find("anchor");
        if (!a || !a->is_object() || n.reference.empty()) continue;
        const std::string file = a->str("file"), sha = a->str("sha256");
        const auto it = refs.find(n.reference);
        std::string why;
        if (it == refs.end())
            why = "a referência " + n.reference + " não está no catálogo";
        else {
            bool known = false;
            for (const SourceState& s : states_with(sums, it->second))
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

std::string source_sentence(const SourceState& s) {
    const std::string name = files::name(s.file) + (s.current ? " (a versão em uso)" : "");
    if (s.state == "ausente") return "Fonte " + name + " ausente.";
    if (s.state == "alterada")
        return "Fonte " + name + " alterada desde a incorporação: o SHA-256 não é o registrado. Nada foi atualizado.";
    if (s.state == "ilegível") return "Fonte " + name + " ilegível.";
    return "Fonte " + name + ": " + s.state + ".";
}

namespace {

Result check_sources(Context& c, const Arguments& a) {
    const std::string r = detail::root(c);
    Sums sums(r);
    Result x;
    x.heads = {"Chave", "Versão", "Incorporada", "Situação"};
    x.json = Json::array();
    int problems = 0, checked = 0;
    for (const Record& rec : list(c.workspace, c.project)) {
        if (a.words.size() && rec.key != a.word(0)) continue;
        for (const SourceState& s : states_with(sums, rec)) {
            ++checked;
            const bool bad = s.state != "íntegra";
            problems += bad;
            if (bad || !a.has("problemas"))
                x.rows.push_back(
                    {rec.key, files::name(s.file) + (s.current ? " *" : ""), s.added.substr(0, 10), s.state});
            x.json.push(Json::object()
                            .set("chave", rec.key)
                            .set("arquivo", s.file)
                            .set("em_uso", s.current)
                            .set("sha256", s.sha256)
                            .set("situacao", s.state));
        }
    }
    for (const BrokenAnchor& b : broken_anchors(c.workspace, c.project)) {
        if (a.words.size() && b.reference != a.word(0)) continue;
        ++problems;
        x.rows.push_back({b.reference, "âncora de " + b.note, "", b.why});
    }
    if (a.words.size() && !checked) throw Error("Referência sem fontes gerenciadas: " + a.word(0) + ".");
    x.status = problems ? 1 : 0;
    x.findings = problems != 0;
    x.message = text::count(checked, "versão conferida", "versões conferidas") + "; " +
                (problems ? text::count(problems, "problema", "problemas") +
                                ". Nada foi alterado: importe uma versão nova (referencia atualiza) ou recupere a "
                                "original de uma cópia de segurança (referencia recupera)."
                          : "todas como foram incorporadas.");
    return x;
}

// A version of a source brought back from a verified backup: only when the file there is exactly the one recorded.
// What is in its place now is kept beside it, never removed.
Result recover(Context& c, const Arguments& a) {
    const Record rec = detail::managed(c, a);
    const std::string r = detail::root(c);
    const std::string version = a.get("versao");
    std::vector<SourceState> states = source_states(c.workspace, c.project, rec);
    const auto it = std::find_if(states.begin(), states.end(), [&](const SourceState& s) {
        return version.empty() ? s.current : text::starts_with(files::name(s.file), version + ".");
    });
    if (it == states.end()) throw Error("Versão de fonte não encontrada em " + rec.key + ".");
    if (it->state == "íntegra") return detail::result(c, rec, "A fonte " + files::name(it->file) + " está íntegra.");
    if (!a.has("copia")) throw UsageError("Diga de que cópia de segurança: --copia <arquivo>.");
    const std::string backup_file = files::expand(a.get("copia"));
    const std::string inside = files::relative(c.workspace.root(), r) + "/" + it->file;
    const files::Temporary area;
    const std::string target = files::join(area.path(), "restaurado");
    backup::restore(backup_file, target, a.get("identidade"), inside);
    std::string found;
    for (const std::string& candidate :
         {files::join(target, inside), files::join(target, std::string(backup::kInside) + inside)})
        if (files::is_file(candidate)) found = candidate;
    if (found.empty()) throw Error("A cópia não tem " + it->file + ".");
    const files::Loaded l = files::load(found, detail::limit);
    if (!l.ok() || sha256(l.bytes) != it->sha256)
        throw Error("A versão na cópia não é a registrada (o SHA-256 difere). Nada foi alterado.");
    const std::string place = detail::path(r, it->file);
    std::string kept;
    if (files::exists(place)) {
        kept = it->file + ".alterada-" + Moment::now().date.iso();
        if (files::exists(detail::path(r, kept))) throw Error(kept + " já existe. Nada foi alterado.");
        files::rename_new(place, detail::path(r, kept));
    }
    files::write_new(place, l.bytes);
    detail::append_event(r, rec.key, "fonte " + files::name(it->file) + " recuperada de cópia de segurança");
    record_change(c, "Bibliotheca: " + rec.key + " — fonte recuperada", {timeline(rec.key)});
    return detail::result(c, rec,
                          "Fonte " + files::name(it->file) + " recuperada, conferida pelo SHA-256." +
                              (kept.empty() ? "" : " O arquivo que estava no lugar ficou em " + kept + "."));
}

}  // namespace

std::vector<Command> source_commands() {
    return {
        {"referencia fontes confere",
         "referencia confere-fontes",
         "[chave]",
         "Confere cada versão das fontes pelo SHA-256 registrado, e as âncoras das notas",
         {{"problemas", "", "", "mostra só o que não confere"}},
         Scope::Everywhere,
         check_sources},
        {"referencia recupera",
         "",
         "<chave>",
         "Traz de volta uma versão de fonte de uma cópia de segurança, conferida pelo SHA-256",
         {{"versao", "", "<número>", "versão da fonte, quatro dígitos; a em uso se omitido"},
          {"copia", "", "<arquivo>", "a cópia de segurança"},
          {"identidade", "", "<arquivo>", "a identidade age ou a chave SSH de uma cópia cifrada"}},
         Scope::Everywhere,
         recover},
    };
}

// --- Web captures (BIB-005) ---

namespace detail {
namespace {

constexpr size_t kResources = 40;
constexpr uintmax_t kResource = 8u << 20, kResourcesTotal = 32u << 20;

struct Fetched {
    std::string bytes, type, final_url, why;
    long code = 0;
    bool ok() const { return why.empty(); }
};

Fetched fetch(const std::string& url, uintmax_t max) {
    Fetched f;
    const files::Temporary area;
    const std::string out = area.file("recebido");
    files::write_new(out, "");
    const process::Output res = process::capture({"curl",
                                                  "-q",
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
                                                  std::to_string(max),
                                                  "--output",
                                                  out,
                                                  "--write-out",
                                                  "%{content_type}\n%{url_effective}\n%{http_code}",
                                                  "--",
                                                  url});
    const auto lines = text::split(res.out, '\n');
    f.type = lines.size() > 0 ? text::fold(text::trim(lines[0])) : "";
    f.final_url = lines.size() > 1 && !text::trim(lines[1]).empty() ? text::trim(lines[1]) : url;
    f.code = lines.size() > 2 ? std::atol(text::trim(lines[2]).c_str()) : (res.ok() ? 200 : 0);
    if (!res.ok()) {
        f.why = res.code == 28                   ? "tempo esgotado"
                : res.code == 63                 ? "maior que o limite"
                : res.code == 6 || res.code == 7 ? "sem conexão"
                                                 : "falha na transferência";
        return f;
    }
    if (f.code >= 400) {
        f.why = "HTTP " + std::to_string(f.code);
        return f;
    }
    f.bytes = files::read(out, max);
    if (f.bytes.empty()) f.why = "vazio ou maior que o limite";
    return f;
}

// Where a link of the page points, as an absolute http(s) URL; "" for anything else (data:, javascript:, #...).
std::string absolute_url(const std::string& base, std::string link) {
    link = text::trim(link);
    if (link.empty() || link[0] == '#' || text::starts_with(text::fold(link), "data:") ||
        text::starts_with(text::fold(link), "javascript:") || text::starts_with(text::fold(link), "mailto:") ||
        text::has_control(link))
        return {};
    if (text::starts_with(text::fold(link), "http://") || text::starts_with(text::fold(link), "https://")) return link;
    const auto scheme = base.find("://");
    if (scheme == std::string::npos) return {};
    if (text::starts_with(link, "//")) return base.substr(0, scheme + 1) + link;
    const auto host_end = base.find('/', scheme + 3);
    const std::string origin = host_end == std::string::npos ? base : base.substr(0, host_end);
    if (link[0] == '/') return origin + link;
    std::string dir = host_end == std::string::npos ? origin + "/" : base.substr(0, base.rfind('/') + 1);
    if (const auto q = dir.find('?'); q != std::string::npos) dir = dir.substr(0, dir.rfind('/', q) + 1);
    return dir + link;
}

// The values of src= and href= (of stylesheets and icons) in the page, and of url(...) in its CSS: what a browser
// would fetch to show it. Scripts are left out: they are never brought, and the local copy does not run them.
std::vector<std::pair<size_t, size_t>> resource_spans(const std::string& html) {
    std::vector<std::pair<size_t, size_t>> out;
    const std::string low = text::fold(html);
    const auto attribute = [&](std::string_view name) {
        for (size_t at = low.find(name); at != std::string::npos; at = low.find(name, at + 1)) {
            if (at > 0 && (std::isalnum(static_cast<unsigned char>(low[at - 1])) || low[at - 1] == '-')) continue;
            size_t v = at + name.size();
            while (v < low.size() && low[v] == ' ') ++v;
            if (v >= low.size() || low[v] != '=') continue;
            ++v;
            while (v < low.size() && low[v] == ' ') ++v;
            if (v >= low.size()) break;
            const char quote = low[v] == '"' || low[v] == '\'' ? low[v] : 0;
            const size_t begin = quote ? v + 1 : v;
            size_t end = begin;
            while (end < low.size() && (quote ? low[end] != quote : (low[end] != ' ' && low[end] != '>'))) ++end;
            // Only what a page loads by itself: images, media, stylesheets and icons; never scripts or links.
            const size_t tag = low.rfind('<', at);
            if (tag == std::string::npos) continue;
            const std::string element = low.substr(tag, at - tag);
            const bool loads =
                text::starts_with(element, "<img") || text::starts_with(element, "<source") ||
                text::starts_with(element, "<video") || text::starts_with(element, "<audio") ||
                (text::starts_with(element, "<link") &&
                 (element.find("stylesheet") != std::string::npos || element.find("icon") != std::string::npos));
            if (loads && end > begin) out.emplace_back(begin, end - begin);
        }
    };
    attribute("src");
    attribute("href");
    for (size_t at = low.find("url("); at != std::string::npos; at = low.find("url(", at + 1)) {
        size_t begin = at + 4;
        while (begin < low.size() && (low[begin] == '"' || low[begin] == '\'' || low[begin] == ' ')) ++begin;
        size_t end = begin;
        while (end < low.size() && low[end] != ')' && low[end] != '"' && low[end] != '\'') ++end;
        if (end > begin) out.emplace_back(begin, end - begin);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::string extension_of(const std::string& type, const std::string& url) {
    if (type.find("css") != std::string::npos) return ".css";
    if (type.find("png") != std::string::npos) return ".png";
    if (type.find("jpeg") != std::string::npos || type.find("jpg") != std::string::npos) return ".jpg";
    if (type.find("gif") != std::string::npos) return ".gif";
    if (type.find("svg") != std::string::npos) return ".svg";
    if (type.find("webp") != std::string::npos) return ".webp";
    if (type.find("font") != std::string::npos || type.find("woff") != std::string::npos) return ".woff";
    std::string ext = files::extension(url.substr(0, url.find_first_of("?#")));
    if (ext.size() > 6 || ext.find_first_not_of(".abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos)
        ext = ".bin";
    return ext.empty() ? ".bin" : ext;
}

}  // namespace

Captured capture_page(const std::string& url) {
    Captured c;
    const Fetched page = fetch(url, limit);
    if (!page.ok()) throw Error("Falha na captura web: " + page.why + ".");
    c.bytes = page.bytes;
    c.type = page.type;
    c.final_url = page.final_url;
    c.extension = page.type.find("pdf") != std::string::npos          ? ".pdf"
                  : page.type.find("html") != std::string::npos       ? ".html"
                  : page.type.find("text/plain") != std::string::npos ? ".txt"
                                                                      : ".bin";
    if (c.extension != ".html") return c;
    // The page as it came stays as it came; the copy to read is made beside it, with the resources brought and a
    // policy that forbids the browser to fetch anything else.
    std::string local = page.bytes;
    std::vector<std::pair<size_t, size_t>> spans = resource_spans(page.bytes);
    std::map<std::string, std::string> brought;  // absolute URL -> local name
    uintmax_t total = 0;
    for (const auto& [at, size] : spans) {
        const std::string link = page.bytes.substr(at, size);
        const std::string target = absolute_url(page.final_url, link);
        if (target.empty() || brought.count(target)) continue;
        if (brought.size() >= kResources) {
            c.missing.push_back({target, "além do limite de " + std::to_string(kResources) + " recursos"});
            continue;
        }
        const Fetched f = fetch(target, kResource);
        if (!f.ok()) {
            c.missing.push_back({target, f.why});
            continue;
        }
        if (total + f.bytes.size() > kResourcesTotal) {
            c.missing.push_back({target, "além do limite de 32 MB dos recursos"});
            continue;
        }
        total += f.bytes.size();
        char name[16];
        std::snprintf(name, sizeof name, "r%02zu", brought.size() + 1);
        const std::string file = std::string(name) + extension_of(f.type, target);
        brought[target] = file;
        c.resources.push_back({target, file, sha256(f.bytes), f.type, f.bytes});
    }
    // From the end to the start, so that the positions stay valid.
    for (auto it = spans.rbegin(); it != spans.rend(); ++it) {
        const std::string target = absolute_url(page.final_url, page.bytes.substr(it->first, it->second));
        const auto known = brought.find(target);
        local.replace(it->first, it->second, known != brought.end() ? known->second : "#");
    }
    const std::string policy =
        "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; img-src 'self' data:; "
        "style-src 'self' 'unsafe-inline'; font-src 'self' data:; media-src 'self'\">";
    const std::string low = text::fold(local);
    const size_t head = low.find("<head");
    const size_t close = head == std::string::npos ? std::string::npos : local.find('>', head);
    if (close != std::string::npos)
        local.insert(close + 1, policy);
    else
        local = policy + local;
    c.local = local;
    c.partial = !c.missing.empty();
    return c;
}

}  // namespace detail
}  // namespace studium::bib
