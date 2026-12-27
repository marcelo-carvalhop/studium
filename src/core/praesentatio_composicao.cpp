// The composition of a package (PRE-001 to PRE-004): its items read from the modules of the project, with each figure
// checked by the cleaning of its metadata, what is private left out and what could identify the authorship found.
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
#include "core/anonimato.hpp"
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/investigatio.hpp"
#include "core/limpeza.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/origem.hpp"
#include "core/genres.hpp"
#include "embedded.hpp"

namespace studium::praesentatio {

using namespace composing;

namespace composing {

Sources::Sources(const Workspace& w, const std::string& p) {
    const auto attempt = [](auto&& f) {
        try {
            f();
        } catch (const std::exception&) {}
    };
    attempt([&] {
        for (bib::Record& r : bib::list(w, p)) references[r.key] = std::move(r);
    });
    attempt([&] { hypotheses = investigatio::hypotheses(w, p); });
    attempt([&] { experiments = investigatio::experiments(w, p); });
    attempt([&] { diary = investigatio::diary(w, p); });
    attempt([&] {
        for (notae::Note& n : notae::list(w, p)) notes[n.path] = std::move(n);
    });
    attempt([&] {
        const Project project = w.project(p);
        citation = project.citation;
        project_title = project.title;
        root = w.project_path(p);
    });
    author = origem::authorship_of(w, p);  // the project's, wherever it is opened
    // The CSL style of the project, as the export of the Scriptorium finds it (STU116 installs it).
    attempt([&] { csl = csl_of(root, citation); });
    // Numbered or by author and date: what the style itself says (<category citation-format="numeric"/>), when it
    // is installed; for the styles the Studium knows by name, without their file, what each of them is.
    numbered = [&] {
        const std::string file = style_file(root, citation);
        const files::Loaded csl_file = file.empty() ? files::Loaded{} : files::load(file, 4u << 20);
        if (csl_file.ok())
            return csl_file.bytes.find("citation-format=\"numeric\"") != std::string::npos ||
                   csl_file.bytes.find("citation-format='numeric'") != std::string::npos;
        const std::string s = text::plain(citation);
        return s == "ieee" || s == "vancouver" || s == "sbc" || s == "acm";
    }();
}

bool Sources::numeric() const { return numbered; }

}  // namespace composing

namespace composing {

// ================================================================== sources

// What the composition reads from the other modules, once for every package.
// The CSL file of the style a project names, installed by STU116; empty when there is none or no Pandoc.
std::string style_file(const std::string& root, const std::string& citation) {
    if (citation.empty() || root.empty()) return {};
    std::string id = text::plain(citation);
    for (const auto& [label, key] : bib::installed_styles(root))
        if (text::plain(label) == text::plain(citation) || key == citation) id = key;
    const std::string path = files::join(root, "Bibliotheca/Estilos/" + id + ".csl");
    return files::is_file(path) ? path : "";
}

std::string csl_of(const std::string& root, const std::string& citation) {
    if (process::which("pandoc").empty()) return {};
    const std::string path = style_file(root, citation);
    return !path.empty() && files::is_file(files::join(root, "Bibliotheca/referencias.bib")) ? path : "";
}
}  // namespace composing

namespace {

// ================================================================== audit scanners

bool boundary(std::string_view s, size_t i) {  // start of a token
    return i == 0 || markup::is_space(s[i - 1]) ||
           std::string_view("\"'([{<=,;").find(s[i - 1]) != std::string_view::npos;
}

size_t token_end(std::string_view s, size_t i) {
    while (i < s.size() && !markup::is_space(s[i]) && std::string_view("\"'<>)]}").find(s[i]) == std::string_view::npos)
        ++i;
    return i;
}

// Paths of the person's machine: /home/ana/..., C:\Users\..., ~/..., file://...
std::vector<std::string> local_paths(std::string_view s, const std::string& root) {
    std::vector<std::string> out;
    static const std::string_view prefixes[] = {"/home/",        "/Users/",   "/root/", "/tmp/", "/mnt/",  "/media/",
                                                "/var/folders/", "/private/", "/opt/",  "/srv/", "file://"};
    for (size_t i = 0; i < s.size(); ++i) {
        bool hit = false;
        for (std::string_view p : prefixes)
            if (s.substr(i, p.size()) == p) hit = true;
        if (!root.empty() && s.substr(i, root.size()) == root) hit = true;
        if (s.substr(i, 2) == "~/" && boundary(s, i)) hit = true;
        if (i + 2 < s.size() && markup::is_letter(s[i]) && s[i + 1] == ':' && (s[i + 2] == '\\' || s[i + 2] == '/') &&
            boundary(s, i) && i + 3 < s.size() && !markup::is_space(s[i + 3]))
            hit = true;
        if (s.substr(i, 2) == "\\\\" && boundary(s, i) && i + 2 < s.size() && markup::is_word(s[i + 2])) hit = true;
        if (!hit) continue;
        // Inside an address of the web it is not a path of this machine: https://example.org/home/x.
        size_t start = i;
        while (start > 0 && !markup::is_space(s[start - 1]) &&
               std::string_view("\"'([{<").find(s[start - 1]) == std::string_view::npos)
            --start;
        const std::string_view token = s.substr(start, token_end(s, i) - start);
        if (token.find("://") != std::string_view::npos && token.substr(0, 7) != "file://") {
            i = start + token.size();
            continue;
        }
        out.emplace_back(s.substr(i, token_end(s, i) - i));
        i = token_end(s, i);
    }
    return out;
}

// Paths left inside a figure. SVG is text and is read whole. In PNG, JPEG, GIF and PDF only the readable runs
// are read, and only with the long prefixes: the short patterns (~/, C:\) would match compressed bytes by chance.
std::string path_in_bytes(std::string_view bytes, const std::string& root, bool svg) {
    if (svg) {
        const auto paths = local_paths(bytes, root);
        return paths.empty() ? std::string() : paths.front();
    }
    static const std::string_view prefixes[] = {"/home/",   "/Users/",    "/root/",
                                                "/mnt/",    "/media/",    "/var/folders/",
                                                "file:///", ":\\Users\\", ":\\Documents and Settings\\"};
    std::string found;
    size_t run = 0;
    for (size_t i = 0; i <= bytes.size() && found.empty(); ++i) {
        const bool readable = i < bytes.size() && static_cast<unsigned char>(bytes[i]) >= 0x20 &&
                              static_cast<unsigned char>(bytes[i]) < 0x7F;
        if (readable) {
            ++run;
            continue;
        }
        if (run >= 8) {
            const std::string_view text(bytes.data() + i - run, run);
            for (std::string_view p : prefixes)
                if (const size_t at = text.find(p); at != std::string_view::npos) {
                    found = std::string(text.substr(at > 0 && p[0] == ':' ? at - 1 : at, 60));
                    break;
                }
            if (found.empty() && root.size() > 4 && text.find(root) != std::string_view::npos) found = root;
        }
        run = 0;
    }
    return found;
}

// A figure as it would go out (PRE-003): what the cleaning takes off, what it cannot read, what it would run or
// fetch, and a path that stays even without the metadata. The same file, unchanged, is read once.
struct AssetCheck {
    limpeza::Cleaned cleaned;  // without the bytes
    std::string path_left;     // in what goes out
    std::string path_removed;  // in the metadata that the cleaning takes off
};

AssetCheck check_asset(const std::string& root, const std::string& relative) {
    const std::string full = files::safe(root, relative);
    const auto st = files::stat(full);
    if (!st || !st->regular) throw Error("Figura não encontrada: " + relative + ".");
    struct Seen {
        long long modified;
        uintmax_t size;
        AssetCheck check;
    };
    static std::mutex lock;
    static std::map<std::string, Seen> seen;
    {
        const std::lock_guard<std::mutex> guard(lock);
        const auto it = seen.find(full);
        if (it != seen.end() && it->second.modified == st->modified && it->second.size == st->size)
            return it->second.check;
    }
    const std::string bytes = files::read(full, kMaxAsset);
    const bool svg = files::extension(relative) == ".svg";
    AssetCheck check;
    check.cleaned = limpeza::clean(relative, bytes);
    check.path_left = path_in_bytes(check.cleaned.bytes, root, svg);
    if (check.path_left.empty() && check.cleaned.bytes.size() != bytes.size())
        check.path_removed = path_in_bytes(bytes, root, svg);
    check.cleaned.bytes.clear();
    const std::lock_guard<std::mutex> guard(lock);
    if (seen.size() > 4096) seen.clear();  // a bound, like every cache of the program
    seen[full] = {st->modified, st->size, check};
    return check;
}

std::vector<std::string> emails(std::string_view s) {
    std::vector<std::string> out;
    for (size_t at = s.find('@'); at != std::string_view::npos; at = s.find('@', at + 1)) {
        size_t a = at;
        while (a > 0 && (markup::is_word(s[a - 1]) || s[a - 1] == '.' || s[a - 1] == '-' || s[a - 1] == '+')) --a;
        size_t b = at + 1;
        while (b < s.size() && (markup::is_word(s[b]) || s[b] == '.' || s[b] == '-')) ++b;
        while (b > at + 1 && s[b - 1] == '.') --b;  // the full stop of the sentence
        const std::string_view domain = s.substr(at + 1, b - at - 1);
        if (a == at || domain.find('.') == std::string_view::npos || domain.back() == '.') continue;
        out.emplace_back(s.substr(a, b - a));
    }
    return out;
}

// Markers of unfinished, internal text that survived the cleaning.
std::string internal_marker(std::string_view line) {
    const std::string t = text::trim(line);
    for (std::string_view m : {"TODO:", "TODO ", "XXX ", "XXX:", "PENDENTE:"})  // at the start of a line
        if (text::starts_with(t, m)) return std::string(m);
    for (std::string_view m : {"FIXME", "XXX:", "<!--", "#+begin_comment", "#+BEGIN_COMMENT"})  // anywhere
        if (t.find(m) != std::string::npos) return std::string(m);
    return {};
}

bool private_visibility(const std::string& content) {
    const std::string v = text::plain(keyword(content, "STUDIUM_VISIBILITY"));
    return !(v == "public" || v == "publica" || v == "compartilhada" || v == "shared");
}

// ================================================================== composition

// A number of a result table as a report in Portuguese writes it: "0.19235384" -> "0,1924".
std::string decimal(const std::string& cell) {
    const std::string t = text::trim(cell);
    if (t.empty() || t.size() > 40) return cell;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end != t.c_str() + t.size() || t.find_first_of("eE") != std::string::npos ||
        t.find_first_of("0123456789") == std::string::npos)
        return cell;
    if (t.find('.') == std::string::npos) return t;
    char b[48];
    std::snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

std::string humanize(std::string_view stem) {
    std::string s(stem);
    for (char& c : s)
        if (c == '-' || c == '_') c = ' ';
    s = text::trim(s);
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

// A Markdown text as Org, for the few constructs a section of text uses.
std::string markdown_to_org(const std::string& md) {
    std::string out;
    bool fence = false;
    for (const std::string& line : text::lines(md)) {
        const std::string t = text::trim(line);
        if (text::starts_with(t, "```") || text::starts_with(t, "~~~")) {
            out += fence ? "#+end_src\n" : "#+begin_src " + text::trim(t.substr(3)) + "\n";
            fence = !fence;
            continue;
        }
        if (fence) {
            out += line + "\n";
            continue;
        }
        size_t hashes = 0;
        while (hashes < t.size() && t[hashes] == '#') ++hashes;
        if (hashes && hashes < t.size() && t[hashes] == ' ') {
            out += std::string(hashes, '*') + " " + text::trim(t.substr(hashes)) + "\n";
            continue;
        }
        if (text::starts_with(t, "![") && t.back() == ')' && t.find("](") != std::string::npos) {
            const size_t mid = t.find("](");
            out += "#+caption: " + t.substr(2, mid - 2) + "\n[[file:" + t.substr(mid + 2, t.size() - mid - 3) + "]]\n";
            continue;
        }
        std::string converted;
        for (size_t i = 0; i < line.size(); ++i) {
            if (line.compare(i, 2, "**") == 0) {
                converted += '*';
                ++i;
            } else if (line[i] == '`') {
                converted += '=';
            } else if (line[i] == '[' && line.compare(i, 2, "[@") == 0) {
                const size_t close = line.find(']', i);
                if (close == std::string::npos) {
                    converted += line[i];
                    continue;
                }
                converted += "[cite:" + line.substr(i + 1, close - i - 1) + "]";
                i = close;
            } else if (line[i] == '[') {
                const size_t mid = line.find("](", i), close = mid == std::string::npos ? mid : line.find(')', mid);
                if (mid == std::string::npos || close == std::string::npos) {
                    converted += line[i];
                    continue;
                }
                converted +=
                    "[[" + line.substr(mid + 2, close - mid - 2) + "][" + line.substr(i + 1, mid - i - 1) + "]]";
                i = close;
            } else {
                converted += line[i];
            }
        }
        out += (text::starts_with(t, "> ") ? ": " + t.substr(2) : converted) + "\n";
    }
    if (fence) out += "#+end_src\n";
    return out;
}

class Composer {
public:
    Composer(const Workspace& w, const std::string& project, const Package& p, const Sources& s)
        : w_(w), project_(project), root_(w.project_path(project)), package_(p), sources_(s) {}

    Compiled run() {
        out_.title = package_.title;
        if (!package_.problem.empty()) critical("manifesto", package_.problem, manifest_path(package_.slug));
        for (const Item& item : package_.items) items_[item.target] = &item;
        // A recipient profile takes only its kinds (PRE-001): another kind is said, never carried quietly.
        std::optional<Recipient> profile;
        if (!package_.recipient.empty()) try {
                profile = recipient(w_, package_.recipient);
            } catch (const std::exception& e) {
                critical("perfil", e.what(), manifest_path(package_.slug));
            }
        if (profile)
            for (const Item& item : package_.items)
                if (std::find(profile->kinds.begin(), profile->kinds.end(), std::string(item_key(item.kind))) ==
                    profile->kinds.end())
                    critical("fora do perfil",
                             item.target + ": o perfil " + profile->name + " não leva " +
                                 std::string(item_label(item.kind)) + ". Retire o item, ou mude o perfil do pacote.",
                             manifest_path(package_.slug));
        std::string outline;
        try {
            outline = read_project(root_, package_.path);
        } catch (const std::exception& e) {
            critical("ausente", e.what(), package_.path);
        }
        if (outline.empty() && out_.findings.empty())
            critical("ausente", "A pauta está vazia ou não existe.", package_.path);
        anomalies(outline, package_.path);
        try {
            org(notae::publishable(drop_internal(outline), "org"), package_.path, 0, true);
        } catch (const std::exception& e) {
            critical("região privada", e.what(), package_.path);
        }
        // Items without a line of the outline: at the end, so that nothing chosen is lost.
        for (const Item& item : package_.items) {
            if (placed_.count(item.target) || item.kind == ItemKind::Reference) continue;
            warning("sem lugar na pauta", item.target + ": acrescentado ao fim. Mova a linha #+INCLUIR: na pauta.",
                    package_.path);
            expand(item, 1);
        }
        for (const Item& item : package_.items)
            if (item.kind == ItemKind::Reference) authorize(item);
        citations();
        audit_text();
        close_references();
        if (profile && profile->detail == "resumido") summarize();
        empty_sections();
        std::stable_sort(out_.findings.begin(), out_.findings.end(),
                         [](const Finding& a, const Finding& b) { return a.critical && !b.critical; });
        return std::move(out_);
    }

private:
    // The summary of a profile (PRE-001): of each text, its headings and the first paragraph under each.
    void summarize() {
        std::vector<Node> kept;
        bool first = false;
        for (Node& n : out_.nodes) {
            const bool text = text::starts_with(n.origin, "Scriptorium/") || text::starts_with(n.origin, "Notae/");
            if (n.kind == Node::Heading) {
                first = true;
            } else if (text && (n.kind == Node::Paragraph || n.kind == Node::Item || n.kind == Node::Code ||
                                n.kind == Node::Quote)) {
                if (!first || n.kind != Node::Paragraph) continue;
                first = false;
            }
            kept.push_back(std::move(n));
        }
        out_.nodes = std::move(kept);
    }
    // ---- findings
    void critical(std::string category, std::string detail, std::string path = {}, int line = 0) {
        add(true, std::move(category), std::move(detail), std::move(path), line);
    }
    void warning(std::string category, std::string detail, std::string path = {}, int line = 0) {
        add(false, std::move(category), std::move(detail), std::move(path), line);
    }
    void decision(std::string category, std::string detail, std::string path = {}) {
        add(false, std::move(category), std::move(detail), std::move(path), 0, true);
    }
    void add(bool critical, std::string category, std::string detail, std::string path, int line, bool decide = false) {
        for (const Finding& f : out_.findings)
            if (f.category == category && f.detail == detail && f.path == path) return;
        out_.findings.push_back({critical, decide, std::move(category), std::move(detail), std::move(path), line});
    }
    // The line of a file where a piece of text is: findings point at it.
    int locate(const std::string& path, std::string_view needle) {
        if (path.empty() || needle.empty()) return 0;
        auto it = cache_.find(path);
        if (it == cache_.end()) {
            std::string content;
            try {
                content = read_project(root_, path.substr(0, path.find("::")));
            } catch (const std::exception&) {}
            it = cache_.emplace(path, std::move(content)).first;
        }
        const size_t at = it->second.find(needle);
        return at == std::string::npos
                   ? 0
                   : static_cast<int>(std::count(it->second.begin(), it->second.begin() + long(at), '\n')) + 1;
    }

    // "#+ANOMALIA:" marks a deviation the text has not dealt with yet: it never goes out silently.
    void anomalies(const std::string& raw, const std::string& path) {
        const std::vector<std::string> lines = text::lines(raw);
        for (size_t i = 0; i < lines.size(); ++i)
            if (text::starts_with(text::fold(text::trim(lines[i])), "#+anomalia"))
                critical("anomalia",
                         "Anomalia não tratada: " + text::clip(text::trim(text::trim(lines[i]).substr(10)), 60) +
                             ". Descreva-a como limitação e retire a marca, ou deixe o trecho de fora.",
                         path, int(i) + 1);
    }

    // The outline's own agenda heading and the subtrees tagged :noexport: are never content.
    static std::string drop_internal(const std::string& raw) {
        std::string out;
        int skipping = 0;
        for (const std::string& line : text::lines(raw)) {
            const int level = level_of(line);
            if (skipping && level && level <= skipping) skipping = 0;
            if (!skipping && level && (has_tag(line, "praesentatio") || has_tag(line, "noexport"))) skipping = level;
            if (!skipping) out += line + "\n";
        }
        return out;
    }

    // ---- Org into nodes
    void node(Node n) {
        n.origin = origin_;
        out_.nodes.push_back(std::move(n));
    }

    void org(const std::string& cleaned, const std::string& path, int shift, bool outline) {
        const std::string saved = origin_;
        origin_ = path;
        const std::vector<std::string> lines = text::lines(cleaned);
        std::string paragraph, caption;
        int level = shift;
        const auto flush = [&] {
            if (paragraph.empty()) return;
            Node n;
            n.text = paragraph;
            node(std::move(n));
            paragraph.clear();
        };
        for (size_t i = 0; i < lines.size(); ++i) {
            const std::string& line = lines[i];
            const std::string t = text::trim(line);
            const std::string low = text::fold(t);
            if (text::starts_with(low, "#+begin_")) {
                flush();
                std::string block = low.substr(8);
                block = block.substr(0, block.find(' '));
                Node n;
                n.kind = block == "quote" || block == "verse" || block == "center" ? Node::Quote : Node::Code;
                size_t k = i + 1;
                for (; k < lines.size() && !text::starts_with(text::fold(text::trim(lines[k])), "#+end_" + block); ++k)
                    n.lines.push_back(lines[k]);
                i = k;
                if (block != "export" && block != "comment") node(std::move(n));
                continue;
            }
            if (text::starts_with(low, "#+incluir:")) {
                flush();
                if (outline)
                    include(text::trim(t.substr(10)), level, int(i));
                else
                    warning("inclusão aninhada", "Um trecho não inclui outros itens: " + text::trim(t.substr(10)) + ".",
                            path);
                continue;
            }
            if (text::starts_with(low, "#+caption:")) {
                caption = text::trim(t.substr(10));
                continue;
            }
            if (text::starts_with(t, "#+")) continue;
            if (const int stars = level_of(line)) {
                flush();
                Node n;
                n.kind = Node::Heading;
                n.level = stars + shift;
                n.text = heading_title(line);
                level = n.level;
                const bool references = outline && text::starts_with(text::plain(n.text), "referencia");
                node(std::move(n));
                if (references && !references_placed_) {
                    references_placed_ = true;
                    Node r;
                    r.kind = Node::References;
                    node(std::move(r));
                }
                continue;
            }
            if (t.empty()) {
                flush();
                continue;
            }
            if (t[0] == '|') {
                flush();
                Node n;
                n.kind = Node::Table;
                n.text = caption;
                caption.clear();
                bool header = false;
                for (; i < lines.size() && !text::trim(lines[i]).empty() && text::trim(lines[i])[0] == '|'; ++i) {
                    const std::string row = text::trim(lines[i]);
                    if (text::starts_with(row, "|-")) {
                        header = header || n.rows.size() == 1;
                        continue;
                    }
                    std::vector<std::string> cells;
                    for (const std::string& c : text::split(std::string_view(row).substr(1), '|'))
                        cells.push_back(text::trim(c));
                    if (!cells.empty() && cells.back().empty() && row.back() == '|') cells.pop_back();
                    n.rows.push_back(std::move(cells));
                }
                --i;
                if (!header && n.rows.size() > 1)
                    n.rows.insert(n.rows.begin(), std::vector<std::string>(n.rows[0].size()));
                if (!n.rows.empty()) node(std::move(n));
                continue;
            }
            if (t == ":" || text::starts_with(t, ": ")) {
                flush();
                Node n;
                n.kind = Node::Code;
                for (;
                     i < lines.size() && (text::trim(lines[i]) == ":" || text::starts_with(text::trim(lines[i]), ": "));
                     ++i)
                    n.lines.push_back(text::trim(lines[i]).size() > 2 ? text::trim(lines[i]).substr(2) : "");
                --i;
                node(std::move(n));
                continue;
            }
            if (text::starts_with(t, "[[") && t.size() > 4 && t.compare(t.size() - 2, 2, "]]") == 0 &&
                t.find("]]") == t.size() - 2) {
                std::string link = t.substr(2, t.size() - 4);
                link = link.substr(0, link.find("]["));
                if (text::starts_with(link, "file:")) link = link.substr(5);
                if (kImage.count(files::extension(link)) && link.find("://") == std::string::npos) {
                    flush();
                    figure_in_text(link, path, caption, int(i));
                    caption.clear();
                    continue;
                }
            }
            if (const auto item = list_item(line)) {
                flush();
                Node n;
                n.kind = Node::Item;
                n.level = item->depth;
                n.ordered = item->ordered;
                n.text = item->text;
                while (i + 1 < lines.size() && !text::trim(lines[i + 1]).empty() && !list_item(lines[i + 1]) &&
                       !level_of(lines[i + 1]) && indentation(lines[i + 1]) > item->indent)
                    n.text += " " + text::trim(lines[++i]);
                node(std::move(n));
                continue;
            }
            if (t.find_first_not_of('-') == std::string::npos && t.size() >= 5) {
                flush();
                continue;
            }
            paragraph += (paragraph.empty() ? "" : " ") + t;
        }
        flush();
        origin_ = saved;
    }

    static int indentation(std::string_view line) {
        int n = 0;
        while (n < int(line.size()) && (line[size_t(n)] == ' ' || line[size_t(n)] == '\t')) ++n;
        return n;
    }

    struct ListItem {
        int indent, depth;
        bool ordered;
        std::string text;
    };
    static std::optional<ListItem> list_item(std::string_view line) {
        const int indent = indentation(line);
        const std::string_view t = line.substr(size_t(indent));
        size_t body = 0;
        bool ordered = false;
        if (t.size() > 2 && (t[0] == '-' || t[0] == '+' || (t[0] == '*' && indent > 0)) && t[1] == ' ') {
            body = 2;
        } else {
            size_t d = 0;
            while (d < t.size() && markup::is_digit(t[d])) ++d;
            if (d == 0 || d + 1 >= t.size() || (t[d] != '.' && t[d] != ')') || t[d + 1] != ' ') return std::nullopt;
            body = d + 2;
            ordered = true;
        }
        std::string rest = text::trim(t.substr(body));
        if (rest.size() >= 3 && rest[0] == '[' && rest[2] == ']' &&
            std::string_view(" xX-").find(rest[1]) != std::string_view::npos)
            rest = text::trim(rest.substr(3));
        return ListItem{indent, indent / 2, ordered, rest};
    }

    // ---- figures and assets
    std::string asset_for(const std::string& source, std::string prefix = {}) {
        for (const Asset& a : out_.assets)
            if (a.source == source) return a.name;
        std::string stem = text::slug(files::stem(source)), ext = files::extension(source);
        if (stem.empty()) stem = "figura";
        if (!prefix.empty()) stem = prefix + "-" + stem;
        std::string name = "figuras/" + stem + ext;
        for (int n = 2; names_.count(name); ++n) name = "figuras/" + stem + "-" + std::to_string(n) + ext;
        names_.insert(name);
        out_.assets.push_back({source, name});
        // What goes out is a copy without the metadata (PRE-003): what stays, or cannot be read, is said here.
        try {
            const AssetCheck check = check_asset(root_, source);
            const limpeza::Cleaned& c = check.cleaned;
            if (!check.path_left.empty())
                critical("caminho local",
                         source + " contém " + text::clip(check.path_left, 50) +
                             (c.verifiable ? " no próprio desenho, não nos metadados. Retire-o do original."
                                           : ". Exporte a figura de novo sem metadados."),
                         source);
            if (!c.active.empty())
                critical("conteúdo ativo",
                         source + ": " + text::join(c.active, "; ") +
                             ". Uma figura publicada não executa nada nem busca fora; retire do original.",
                         source);
            for (const std::string& note : c.notes) warning("figura", source + ": " + note + ".", source);
            if (!c.verifiable)
                decision("não verificável",
                         source + ": o Studium não lê os metadados de " + text::upper(c.format) +
                             "; autoria, programa e caminhos que o arquivo leve saem com ele. Se conferiu, publique "
                             "com --aceitar-sem-limpeza, e a decisão fica no manifesto.",
                         source);
        } catch (const std::exception& e) {
            critical("ausente", e.what(), source);
        }
        return name;
    }

    void figure_in_text(const std::string& link, const std::string& from, const std::string& caption, int line) {
        if (link.empty() || link[0] == '/' || link[0] == '~' || link.find(":\\") != std::string::npos) {
            critical("caminho local", "Figura com caminho da máquina: " + link + ". Use um caminho dentro do projeto.",
                     from, locate(from, link));
            return;
        }
        const std::string source = files::normalize(files::join(files::parent(from.substr(0, from.find("::"))), link));
        if (text::starts_with(source, "..") || !project_file(root_, source)) {
            critical("ausente", "Figura não encontrada: " + link + ".", from, locate(from, link));
            return;
        }
        (void)line;
        Node n;
        n.kind = Node::Figure;
        n.text = caption.empty() ? humanize(files::stem(source)) : caption;
        n.asset = asset_for(source);
        node(std::move(n));
    }

    // Results come from experiments that were executed, or the audit says why not.
    void validate_result(const std::string& target) {
        const std::string prefix = "Investigatio/experimentos/";
        if (!text::starts_with(target, prefix)) {
            warning("resultado não registrado", target + " está fora de um experimento do Investigatio.", target);
            return;
        }
        const std::string id =
            text::upper(target.substr(prefix.size(), target.find('/', prefix.size()) - prefix.size()));
        const auto e = std::find_if(sources_.experiments.begin(), sources_.experiments.end(),
                                    [&](const investigatio::Experiment& x) { return text::upper(x.id) == id; });
        if (e == sources_.experiments.end()) {
            warning("resultado não registrado", target + ": experimento sem ficha no Investigatio.", target);
        } else {
            // A result of a given run (…/execucoes/runNN/…) stands on that run; the others are the experiment's
            // results, those of its active run, whatever the last run ended as.
            const auto parts = text::split(target, '/');
            if (parts.size() >= 6 && parts[3] == "execucoes") {
                std::optional<investigatio::Manifest> m;
                try {
                    m = investigatio::manifest(w_, project_, *e, parts[4]);
                } catch (const Error&) {}
                if (!m || m->state != "executado")
                    critical("resultado não validado",
                             parts[4] + " de " + id + (m ? " terminou como " + m->state : " não tem manifesto") +
                                 ": publique resultados de execuções bem-sucedidas.",
                             e->path);
            } else if (e->active.empty() && e->status != "executado") {
                critical("resultado não validado",
                         id + " está " + e->status + ": publique resultados de experimentos executados.", e->path);
            } else {
                if (!e->active.empty() && e->status != "executado" && e->status != "em execução")
                    warning("última execução",
                            id + ": a última execução terminou como " + e->status + "; os resultados são os de " +
                                e->active + ".",
                            e->path);
                investigatio::Currency now;
                try {
                    now = investigatio::currency(w_, project_, *e);
                } catch (const Error&) {}
                if (now.stale())
                    warning("resultado desatualizado",
                            id + ", resultados de " + now.active + ": " + text::join(now.changed, "; ") + ".", e->path);
            }
        }
        for (const investigatio::Diary& d : sources_.diary) {
            if (text::upper(d.experiment) != id) continue;
            const char* what = d.kind == "anomalia"             ? "anomalia registrada"
                               : d.kind == "limitação"          ? "limitação registrada"
                               : d.kind == "resultado-negativo" ? "resultado negativo registrado"
                                                                : nullptr;
            if (!what) continue;
            warning(what,
                    id + ", " + d.date.substr(0, 10) + ": " + text::clip(text::trim(d.text), 60) +
                        (d.kind == "resultado-negativo" ? ". Ele acompanha o resultado."
                                                        : ". Diga como ela afeta o resultado."),
                    "Investigatio/diario.org", locate("Investigatio/diario.org", d.text.substr(0, 40)));
        }
    }

    // ---- items
    void include(const std::string& target, int level, int line) {
        const auto it = items_.find(target);
        if (it == items_.end()) {
            warning("fora do pacote",
                    "#+INCLUIR: " + target + " não é um item do pacote e foi ignorado. Inclua com i em STU172.",
                    package_.path, locate(package_.path, "#+INCLUIR: " + target));
            (void)line;
            return;
        }
        placed_.insert(target);
        expand(*it->second, level);
    }

    void expand(const Item& item, int level) {
        const std::string& target = item.target;
        const size_t sep = target.find("::");
        const std::string path = target.substr(0, sep), anchor = sep == std::string::npos ? "" : target.substr(sep + 2);
        const std::string saved = origin_;
        origin_ = path;
        switch (item.kind) {
            case ItemKind::Hypothesis:
            case ItemKind::Objective: {
                const auto h =
                    std::find_if(sources_.hypotheses.begin(), sources_.hypotheses.end(),
                                 [&](const investigatio::Hypothesis& x) { return text::upper(x.id) == anchor; });
                if (h == sources_.hypotheses.end()) {
                    critical("ausente", anchor + " não está em Investigatio/hipoteses.org.", package_.path);
                    break;
                }
                Node n;
                n.text = "*" + h->id + ".* " + h->title;
                if (!n.text.empty() && std::string_view(".!?").find(n.text.back()) == std::string_view::npos)
                    n.text += ".";
                if (!h->objective_record) {
                    n.text += " Situação: " + h->status + ".";
                    if (h->status == "em aberto")
                        warning("hipótese em aberto",
                                h->id + " ainda não foi testada: apresente-a como hipótese, não como resultado.",
                                "Investigatio/hipoteses.org", locate("Investigatio/hipoteses.org", "* " + h->id));
                    std::vector<std::string> tested;
                    for (const investigatio::Experiment& e : sources_.experiments)
                        if (text::upper(e.hypothesis) == text::upper(h->id) && !e.retired)
                            tested.push_back(e.id + ", " + e.status);
                    if (!tested.empty()) n.text += " Experimentos: " + text::join(tested, "; ") + ".";
                } else if (!h->objective.empty()) {
                    n.text += " " + h->objective;
                }
                node(std::move(n));
                break;
            }
            case ItemKind::Figure: {
                if (!project_file(root_, path)) {
                    critical("ausente", "Figura não encontrada: " + path + ".", package_.path);
                    break;
                }
                validate_result(path);
                Node n;
                n.kind = Node::Figure;
                n.text = item.caption.empty() ? humanize(files::stem(path)) : item.caption;
                const std::string prefix = text::starts_with(path, "Investigatio/experimentos/")
                                               ? text::fold(files::name(files::parent(path)))
                                               : std::string();
                n.asset = asset_for(path, prefix);
                node(std::move(n));
                break;
            }
            case ItemKind::Table: {
                std::string raw;
                try {
                    raw = read_project(root_, path);
                } catch (const std::exception& e) {
                    critical("ausente", e.what(), path);
                    break;
                }
                if (raw.empty()) {
                    critical("ausente", "Tabela não encontrada ou vazia: " + path + ".", package_.path);
                    break;
                }
                validate_result(path);
                Node n;
                n.kind = Node::Table;
                n.text = item.caption.empty() ? humanize(files::stem(path)) : item.caption;
                n.rows = csv::parse(raw);
                for (auto& row : n.rows)
                    for (std::string& cell : row) cell = decimal(cell);
                if (n.rows.size() > 61) {
                    warning("tabela longa",
                            path + ": " + std::to_string(n.rows.size() - 1) + " linhas; publicadas as 60 primeiras.",
                            path);
                    n.rows.resize(61);
                }
                node(std::move(n));
                break;
            }
            case ItemKind::Note:
            case ItemKind::Excerpt: text_item(item, path, anchor, level); break;
            case ItemKind::Reference: break;  // the list of references
        }
        origin_ = saved;
    }

    void text_item(const Item& item, const std::string& path, const std::string& anchor, int level) {
        std::string raw;
        try {
            raw = read_project(root_, path);
        } catch (const std::exception& e) {
            critical("ausente", e.what(), path);
            return;
        }
        if (raw.empty()) {
            critical("ausente", "Texto não encontrado ou vazio: " + path + ".", package_.path);
            return;
        }
        const bool md = files::extension(path) == ".md";
        if (item.kind == ItemKind::Note) {
            if (private_visibility(raw))
                critical("nota privada",
                         path + " é uma nota privada. Leve o conteúdo para um texto do Scriptorium, ou "
                                "marque a nota como pública.",
                         path, locate(path, "STUDIUM_VISIBILITY"));
            const auto note = sources_.notes.find(path);
            if (note != sources_.notes.end() && note->second.epistemic == "especulacao")
                critical("especulação", path + " está classificada como especulação.", path);
            else if (note != sources_.notes.end() && note->second.epistemic == "hipotese")
                warning("hipótese", path + " está classificada como hipótese: apresente-a como tal.", path);
        }
        // A section: from its heading to the next one of the same level or above.
        int top = 1;
        if (!anchor.empty()) {
            const std::vector<std::string> lines = text::lines(raw);
            std::string part;
            bool found = false;
            int depth = 0;
            for (const std::string& line : lines) {
                int stars = md ? 0 : level_of(line);
                if (md) {
                    const std::string t = text::trim(line);
                    size_t h = 0;
                    while (h < t.size() && t[h] == '#') ++h;
                    if (h && h < t.size() && t[h] == ' ') stars = int(h);
                }
                if (found && stars && stars <= depth) break;
                if (!found && stars) {
                    const std::string title =
                        md ? text::trim(text::trim(line).substr(size_t(stars))) : heading_title(line);
                    if (text::fold(title) == text::fold(anchor)) {
                        found = true;
                        depth = stars;
                    }
                }
                if (found) part += line + "\n";
            }
            if (!found) {
                critical("ausente", "Seção não encontrada: " + anchor + " em " + path + ".", path);
                return;
            }
            raw = part;
            top = depth;
        }
        anomalies(raw, path);
        std::string cleaned;
        try {
            cleaned = notae::publishable(md ? raw : drop_internal(raw), md ? "markdown" : "org");
        } catch (const std::exception& e) {
            critical("região privada", std::string(e.what()) + " " + path + ".", path);
            return;
        }
        if (md) cleaned = markdown_to_org(cleaned);
        org(cleaned, item.target, level + 1 - top, false);
    }

    void authorize(const Item& item) {
        const std::string key = item.target.substr(1);
        const auto it = sources_.references.find(key);
        if (it == sources_.references.end()) {
            critical("referência ausente", item.target + " não está na Bibliotheca.", package_.path);
            return;
        }
        if (it->second.retired())
            critical("referência retirada", item.target + " foi retirada da Bibliotheca.", package_.path);
        editorial(key, it->second, package_.path);
        if (std::find(out_.references.begin(), out_.references.end(), key) == out_.references.end())
            out_.references.push_back(key);
        authorized_.insert(key);
    }

    // A correction, a retraction or an expression of concern goes with the citation (BIB-008): said, never decided.
    void editorial(const std::string& key, const bib::Record& r, const std::string& where) {
        const Json* e = r.data.find("editorial");
        if (!e || !e->is_object() || e->str("situacao").empty() || e->str("situacao") == "sem-informacao") return;
        if (!warned_.insert(key).second) return;
        warning("situação editorial",
                "@" + key + ": " + bib::editorial_label(e->str("situacao")) + bib::editorial_when(*e) +
                    ". Diga-o ao citar.",
                where);
    }

    // ---- what the text cites
    void citations() {
        const auto visit = [&](const std::string& s, const std::string& origin) {
            for (const std::string& key : markup::cited_keys(s, false)) cite(key, origin);
            for (const markup::Token& t : markup::citation_groups(s))
                if (t.kind == markup::Token::Citation) cite(std::string(t.key), origin);
        };
        for (const Node& n : out_.nodes) {
            visit(n.text, n.origin);
            for (const auto& row : n.rows)
                for (const std::string& c : row) visit(c, n.origin);
        }
    }

    void cite(const std::string& key, const std::string& origin) {
        if (key.empty() || std::find(out_.references.begin(), out_.references.end(), key) != out_.references.end())
            return;
        const auto it = sources_.references.find(key);
        const std::string where = origin.substr(0, origin.find("::"));
        if (it == sources_.references.end()) {
            critical("citação sem referência", "@" + key + " não está na Bibliotheca.", where,
                     locate(where, "@" + key));
            return;
        }
        if (it->second.retired()) critical("referência retirada", "@" + key + " foi retirada da Bibliotheca.", where);
        editorial(key, it->second, where);
        if (!authorized_.count(key))
            warning("citação não autorizada",
                    "@" + key + " é citada e entra nas referências; inclua-a no pacote para autorizar.", where,
                    locate(where, "@" + key));
        out_.references.push_back(key);
    }

    // ---- what must not leave the project
    void audit_text() {
        const auto scan = [&](const std::string& s, const std::string& origin) {
            const std::string where = origin.substr(0, origin.find("::"));
            for (const std::string& p : local_paths(s, root_))
                critical("caminho local", text::clip(p, 60) + " revela a máquina e a pasta de quem escreveu.", where,
                         locate(where, p));
            if (s.find("Notae/") != std::string::npos || s.find("[[id:") != std::string::npos ||
                s.find("{{notae:") != std::string::npos)
                critical("nota privada", "Referência a uma nota privada no texto publicado.", where,
                         locate(where, s.find("Notae/") != std::string::npos ? "Notae/" : "[[id:"));
            if (const std::string m = internal_marker(s); !m.empty())
                critical("comentário interno", "Marca " + text::trim(m) + " no texto publicado.", where,
                         locate(where, text::trim(m)));
            for (const std::string& e : emails(s))
                warning("dado pessoal", "Endereço de e-mail no texto: " + e + ".", where, locate(where, e));
            for (size_t at = s.find("[[file:"); at != std::string::npos; at = s.find("[[file:", at + 1))
                warning("vínculo local", "Vínculo para arquivo do projeto: publica-se só a descrição.", where,
                        locate(where, s.substr(at, 20)));
        };
        for (const Node& n : out_.nodes) {
            scan(n.text, n.origin);
            for (const std::string& l : n.lines) scan(l, n.origin);
            for (const auto& row : n.rows)
                for (const std::string& c : row) scan(c, n.origin);
        }
    }

    void close_references() {
        const auto placeholder = std::find_if(out_.nodes.begin(), out_.nodes.end(),
                                              [](const Node& n) { return n.kind == Node::References; });
        if (out_.references.empty()) {
            if (placeholder != out_.nodes.end()) out_.nodes.erase(placeholder);
            return;
        }
        if (placeholder == out_.nodes.end()) {
            Node h;
            h.kind = Node::Heading;
            h.level = 1;
            h.text = "Referências";
            out_.nodes.push_back(std::move(h));
            Node r;
            r.kind = Node::References;
            out_.nodes.push_back(std::move(r));
        }
    }

    // A heading of the outline with nothing below it would go out as an unfinished page.
    void empty_sections() {
        std::vector<std::string> empty;
        for (size_t i = out_.nodes.size(); i-- > 0;) {
            const Node& n = out_.nodes[i];
            if (n.kind != Node::Heading) continue;
            size_t k = i + 1;
            bool content = false;
            for (; k < out_.nodes.size() && !(out_.nodes[k].kind == Node::Heading && out_.nodes[k].level <= n.level);
                 ++k)
                if (out_.nodes[k].kind != Node::Heading) content = true;
            if (content) continue;
            if (n.origin == package_.path) empty.push_back(n.text);
            out_.nodes.erase(out_.nodes.begin() + long(i), out_.nodes.begin() + long(k));
        }
        if (empty.empty()) return;
        std::reverse(empty.begin(), empty.end());
        warning(empty.size() == 1 ? "seção vazia" : "seções vazias",
                text::join(empty, "; ") + (empty.size() == 1 ? ": sem conteúdo, fica" : ": sem conteúdo, ficam") +
                    " de fora da publicação.",
                package_.path, locate(package_.path, "* " + empty.front()));
    }

    const Workspace& w_;
    std::string project_, root_;
    const Package& package_;
    const Sources& sources_;
    Compiled out_;
    std::map<std::string, const Item*> items_;
    std::set<std::string> placed_, names_, authorized_, warned_;
    std::map<std::string, std::string> cache_;
    std::string origin_;
    bool references_placed_ = false;
};
}  // namespace

// ================================================================== public: compilation

Compiled compile(const Workspace& w, const std::string& project, const Package& package) {
    const Sources s(w, project);
    return Composer(w, project, package, s).run();
}

std::vector<Compiled> compile(const Workspace& w, const std::string& project, const std::vector<Package>& packages) {
    std::vector<Compiled> out;
    if (packages.empty()) return out;
    const Sources s(w, project);
    for (const Package& p : packages) out.push_back(Composer(w, project, p, s).run());
    return out;
}

}  // namespace studium::praesentatio
