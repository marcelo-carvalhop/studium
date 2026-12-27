// The writing of a composed package: Markdown, LaTeX (article and Beamer) and HTML, with the citations by the CSL of
// the project through Pandoc (citeproc), or in its plain internal form, and the text a screen reads.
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

namespace {

// ================================================================== writing

enum class Out { Markdown, Latex, Html, Plain };

std::string escape(std::string_view s, Out f) {
    if (f == Out::Plain) return std::string(s);
    std::string out;
    for (char c : s) {
        if (f == Out::Html) {
            if (c == '&')
                out += "&amp;";
            else if (c == '<')
                out += "&lt;";
            else if (c == '>')
                out += "&gt;";
            else if (c == '"')
                out += "&quot;";
            else
                out += c;
        } else if (f == Out::Latex) {
            switch (c) {
                case '\\': out += "\\textbackslash{}"; break;
                case '{': out += "\\{"; break;
                case '}': out += "\\}"; break;
                case '$': out += "\\$"; break;
                case '&': out += "\\&"; break;
                case '%': out += "\\%"; break;
                case '#': out += "\\#"; break;
                case '_': out += "\\_"; break;
                case '~': out += "\\textasciitilde{}"; break;
                case '^': out += "\\textasciicircum{}"; break;
                default: out += c;
            }
        } else {
            if (std::string_view("\\`*_[]<>").find(c) != std::string_view::npos) out += '\\';
            out += c;
        }
    }
    return out;
}

// Authors as ABNT writes them: "DAVIS, R. I.; BURNS, A.".
struct Person {
    std::string last, first;
    bool institution = false;
};

std::vector<Person> people(const std::string& authors) {
    std::vector<Person> out;
    std::string left = authors;
    while (!text::trim(left).empty()) {
        const size_t pos = left.find(" and ");
        std::string one = text::trim(left.substr(0, pos));
        left = pos == std::string::npos ? "" : left.substr(pos + 5);
        Person p;
        if (one.size() >= 2 && one.front() == '{' && one.back() == '}') {
            p.last = one.substr(1, one.size() - 2);
            p.institution = true;
        } else if (const size_t comma = one.find(','); comma != std::string::npos) {
            p.last = text::trim(one.substr(0, comma));
            p.first = text::trim(one.substr(comma + 1));
        } else if (const size_t space = one.rfind(' '); space != std::string::npos) {
            p.last = one.substr(space + 1);
            p.first = one.substr(0, space);
        } else {
            p.last = one;
        }
        out.push_back(std::move(p));
    }
    return out;
}

std::string initials(const std::string& first) {
    std::string out;
    for (const std::string& w : text::split(first, ' ')) {
        if (w.empty()) continue;
        size_t i = 0;
        text::decode(w, i);
        out += (out.empty() ? "" : " ") + text::upper(w.substr(0, i)) + ".";
    }
    return out;
}
}  // namespace

namespace composing {

std::string year_of(const bib::Record& r) {
    const std::string d = r.get("date");
    return d.size() >= 4 ? d.substr(0, 4) : "s.d.";
}
}  // namespace composing

namespace {

// ================================================================== CSL, through Pandoc

using Keys = std::vector<std::pair<std::string, std::string>>;  // key, locator

// The inside of "[cite:…]" after the colon: "@a, p. 3; @b".
Keys cite_keys(std::string_view inside) {
    Keys keys;
    for (const std::string& part : text::split(inside, ';')) {
        const std::string t = text::trim(part);
        const size_t at = t.find('@');
        if (at == std::string::npos) continue;
        size_t end = at + 1;
        while (end < t.size() &&
               (markup::is_word(t[end]) || std::string_view(".:-/").find(t[end]) != std::string_view::npos))
            ++end;
        while (end > at + 1 && (t[end - 1] == '.' || t[end - 1] == ':')) --end;
        std::string locator = text::trim(t.substr(end));
        if (!locator.empty() && locator.front() == ',') locator = text::trim(locator.substr(1));
        keys.emplace_back(t.substr(at + 1, end - at - 1), locator);
    }
    return keys;
}

std::string signature(const Keys& keys) {
    std::string out;
    for (const auto& [key, locator] : keys) out += key + "\x1f" + locator + "\x1e";
    return out;
}

// Every citation of a text, in order: "[cite:…]" groups, and bare @keys of the authorized references.
void scan_citations(std::string_view s, const std::set<std::string>& known, std::vector<Keys>& out) {
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 5, "[cite") == 0) {
            const size_t colon = s.find(':', i), close = s.find(']', i);
            if (colon != std::string_view::npos && close != std::string_view::npos && colon < close) {
                Keys keys = cite_keys(s.substr(colon + 1, close - colon - 1));
                if (!keys.empty()) out.push_back(std::move(keys));
                i = close;
                continue;
            }
        }
        if (s[i] == '@' && (i == 0 || !markup::is_word(s[i - 1])) && i + 1 < s.size() && markup::is_word(s[i + 1])) {
            size_t end = i + 1;
            while (end < s.size() &&
                   (markup::is_word(s[end]) || std::string_view(".:-/").find(s[end]) != std::string_view::npos))
                ++end;
            while (end > i + 1 && (s[end - 1] == '.' || s[end - 1] == ':')) --end;
            const std::string key(s.substr(i + 1, end - i - 1));
            if (known.count(key)) out.push_back({{key, ""}});
            i = end - 1;
        }
    }
}

// What citeproc writes in HTML (emphasis, small capitals, super- and subscripts, links), in the target format.
std::string from_html(std::string_view html, Out f) {
    std::string out, plain;
    std::vector<std::string> closing;
    const auto flush = [&] {
        if (!plain.empty()) out += escape(plain, f);
        plain.clear();
    };
    const auto attribute = [](std::string_view tag, std::string_view name) -> std::string {
        const size_t at = tag.find(std::string(name) + "=\"");
        if (at == std::string_view::npos) return {};
        const size_t from = at + name.size() + 2, to = tag.find('"', from);
        return to == std::string_view::npos ? std::string() : std::string(tag.substr(from, to - from));
    };
    for (size_t i = 0; i < html.size();) {
        const char c = html[i];
        if (c == '<') {
            const size_t end = html.find('>', i);
            if (end == std::string_view::npos) break;
            const std::string_view tag = html.substr(i + 1, end - i - 1);
            i = end + 1;
            flush();
            const bool close = !tag.empty() && tag[0] == '/';
            std::string name(tag.substr(close ? 1 : 0, tag.find_first_of(" /\t", close ? 1 : 0) - (close ? 1 : 0)));
            name = text::fold(name);
            if (name == "br") {
                plain += ' ';
                continue;
            }
            if (close) {
                if (!closing.empty()) {
                    if (!(closing.back() == " " && !out.empty() && out.back() == ' ')) out += closing.back();
                    closing.pop_back();
                }
                continue;
            }
            std::string open, shut;
            if (name == "em" || name == "i") {
                open = f == Out::Html ? "<em>" : f == Out::Latex ? "\\emph{" : f == Out::Markdown ? "*" : "";
                shut = f == Out::Html ? "</em>" : f == Out::Latex ? "}" : f == Out::Markdown ? "*" : "";
            } else if (name == "strong" || name == "b") {
                open = f == Out::Html ? "<strong>" : f == Out::Latex ? "\\textbf{" : f == Out::Markdown ? "**" : "";
                shut = f == Out::Html ? "</strong>" : f == Out::Latex ? "}" : f == Out::Markdown ? "**" : "";
            } else if (name == "span" && tag.find("small-caps") != std::string_view::npos) {
                open = f == Out::Html ? "<span style=\"font-variant:small-caps\">" : f == Out::Latex ? "\\textsc{" : "";
                shut = f == Out::Html ? "</span>" : f == Out::Latex ? "}" : "";
            } else if (name == "sup" || name == "sub") {
                open = f == Out::Html    ? "<" + name + ">"
                       : f == Out::Latex ? "\\text" + std::string(name == "sup" ? "super" : "sub") + "script{"
                                         : "";
                shut = f == Out::Html ? "</" + name + ">" : f == Out::Latex ? "}" : "";
            } else if (name == "a") {
                const std::string href = attribute(tag, "href");
                const bool web = text::starts_with(href, "http://") || text::starts_with(href, "https://");
                if (web && f == Out::Html) {
                    open = "<a href=\"" + escape(href, f) + "\">";
                    shut = "</a>";
                } else if (web && f == Out::Latex) {
                    open = "\\href{" + escape(href, f) + "}{";
                    shut = "}";
                }
            } else if (name == "div" && tag.find("csl-left-margin") != std::string_view::npos) {
                shut = " ";  // "[1] " before the entry
            }
            out += open;
            closing.push_back(shut);
            continue;
        }
        if (c == '&') {
            const size_t semi = html.find(';', i);
            if (semi != std::string_view::npos && semi - i <= 10) {
                const std::string_view entity = html.substr(i + 1, semi - i - 1);
                i = semi + 1;
                if (entity == "amp")
                    plain += '&';
                else if (entity == "lt")
                    plain += '<';
                else if (entity == "gt")
                    plain += '>';
                else if (entity == "quot")
                    plain += '"';
                else if (entity == "apos" || entity == "#39")
                    plain += '\'';
                else if (entity == "nbsp")
                    plain += "\u00a0";
                else if (!entity.empty() && entity[0] == '#') {
                    const bool hex = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
                    const long code =
                        std::strtol(std::string(entity.substr(hex ? 2 : 1)).c_str(), nullptr, hex ? 16 : 10);
                    if (code > 0 && code < 0x110000) text::encode(static_cast<char32_t>(code), plain);
                }
                continue;
            }
        }
        const char next = c == '\n' || c == '\t' ? ' ' : c;
        // Whitespace between the elements of an entry collapses, as a browser does.
        const bool space_before = plain.empty() ? (!out.empty() && out.back() == ' ') : plain.back() == ' ';
        if (!(next == ' ' && space_before)) plain += next;
        ++i;
    }
    flush();
    while (!closing.empty()) {
        out += closing.back();
        closing.pop_back();
    }
    return text::trim(out);
}

// The inner HTML of the element that starts at `open` (a "<div" or "<span"), up to its matching close.
std::string inner(const std::string& html, size_t open, std::string_view name) {
    const size_t start = html.find('>', open);
    if (start == std::string::npos) return {};
    int depth = 1;
    const std::string opening = "<" + std::string(name), closing = "</" + std::string(name) + ">";
    for (size_t i = start + 1; i < html.size();) {
        const size_t next_open = html.find(opening, i), next_close = html.find(closing, i);
        if (next_close == std::string::npos) return {};
        if (next_open != std::string::npos && next_open < next_close) {
            ++depth;
            i = next_open + opening.size();
            continue;
        }
        if (--depth == 0) return html.substr(start + 1, next_close - start - 1);
        i = next_close + closing.size();
    }
    return {};
}

struct Citeproc {
    std::map<std::string, std::string> groups;   // signature -> HTML
    std::map<std::string, std::string> entries;  // key -> HTML
    std::vector<std::string> order;
    bool ok = false;
};

// One run of Pandoc for the whole package: the citations in the order they appear, then the reference list.
// The result is kept while the bibliography, the style and the citations stay the same.
Citeproc citeproc(const std::string& bibliography, const std::string& csl, const std::vector<Keys>& groups,
                  const std::vector<std::string>& listed) {
    const auto key = [](const std::string& k) { return "@{" + k + "}"; };
    std::string input = "---\nlang: pt-BR\n";
    std::set<std::string> cited;
    for (const Keys& g : groups)
        for (const auto& [k, l] : g) cited.insert(k);
    std::string nocite;
    for (const std::string& k : listed)
        if (!cited.count(k)) nocite += (nocite.empty() ? "" : ", ") + key(k);
    if (!nocite.empty()) input += "nocite: |\n  " + nocite + "\n";
    input += "...\n\n";
    for (size_t i = 0; i < groups.size(); ++i) {
        std::string cite;
        for (const auto& [k, locator] : groups[i])
            cite += (cite.empty() ? "" : "; ") + key(k) + (locator.empty() ? "" : ", " + locator);
        input += "::: {#g" + std::to_string(i) + "}\n[" + cite + "]\n:::\n\n";
    }
    input += "::: {#refs}\n:::\n";
    const auto stamp = [](const std::string& path) {
        const auto st = files::stat(path);
        return st ? std::to_string(st->modified) + ":" + std::to_string(st->size) : std::string();
    };
    const std::string id = sha256(input + "\n" + bibliography + stamp(bibliography) + "\n" + csl + stamp(csl));
    static std::mutex lock;
    static std::map<std::string, Citeproc> cache;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (const auto it = cache.find(id); it != cache.end()) return it->second;
    }
    Citeproc out;
    // In its sandbox, where it has one: it reads the bibliography and the style it is given, and nothing else.
    std::vector<std::string> argv = {
        process::which("pandoc"),         "--from=markdown", "--to=html", "--citeproc", "--wrap=none",
        "--bibliography=" + bibliography, "--csl=" + csl};
    if (process::pandoc_sandbox()) argv.insert(argv.begin() + 1, "--sandbox");
    const process::Output run = process::capture(argv, {}, input, size_t(8) << 20);
    if (run.ok()) {
        const std::string& html = run.out;
        for (size_t i = 0; i < groups.size(); ++i) {
            const size_t div = html.find("<div id=\"g" + std::to_string(i) + "\"");
            if (div == std::string::npos) continue;
            const size_t span = html.find("<span class=\"citation\"", div);
            if (span == std::string::npos) continue;
            out.groups[signature(groups[i])] = inner(html, span, "span");
        }
        for (size_t at = html.find("<div id=\"ref-"); at != std::string::npos;
             at = html.find("<div id=\"ref-", at + 1)) {
            const size_t from = at + 13, to = html.find('"', from);
            if (to == std::string::npos) break;
            const std::string k = html.substr(from, to - from);
            out.entries[k] = inner(html, at, "div");
            out.order.push_back(k);
        }
        out.ok = !out.order.empty() || groups.empty();
    }
    std::lock_guard<std::mutex> guard(lock);
    if (cache.size() > 64) cache.clear();
    cache[id] = out;
    return out;
}

class Bibliography {
public:
    Bibliography(const Sources& s, const Compiled& c) : sources_(s), numeric_(s.numeric()) {
        for (size_t i = 0; i < c.references.size(); ++i) number_[c.references[i]] = int(i) + 1;
        order_ = c.references;
        if (s.csl.empty()) return;
        // The style of the project decides citations and list; the internal ABNT and numeric forms stay as
        // the reserve, used when Pandoc is missing or fails.
        const std::set<std::string> known(c.references.begin(), c.references.end());
        std::vector<Keys> groups;
        for (const Node& n : c.nodes) {
            if (n.kind == Node::Code) continue;
            scan_citations(n.text, known, groups);
            for (const std::string& line : n.lines) scan_citations(line, known, groups);
            for (const auto& row : n.rows)
                for (const std::string& cell : row) scan_citations(cell, known, groups);
        }
        Citeproc run = citeproc(files::join(s.root, "Bibliotheca/referencias.bib"), s.csl, groups, c.references);
        if (!run.ok) return;
        csl_ = std::move(run);
        numeric_ = false;  // the style writes its own numbers into each entry
        order_ = csl_->order;
    }

    bool styled() const { return csl_.has_value(); }

    // "(DAVIS; BURNS, 2007, p. 3)" or "[1, 2]"
    std::string cite(const std::vector<std::pair<std::string, std::string>>& keys, Out f) const {
        if (csl_)
            if (const auto it = csl_->groups.find(signature(keys)); it != csl_->groups.end())
                return from_html(it->second, f);
        std::vector<std::string> parts;
        for (const auto& [key, locator] : keys) {
            const auto it = sources_.references.find(key);
            std::string part;
            if (numeric_) {
                part = number_.count(key) ? std::to_string(number_.at(key)) : "?";
            } else if (it == sources_.references.end()) {
                part = "@" + key;
            } else {
                const auto who = people(it->second.get("author"));
                std::string names;
                if (who.empty())
                    names = text::upper(text::clip(it->second.get("title"), 30));
                else if (who.size() > 3)
                    names = text::upper(who[0].last) + " et al.";
                else
                    for (const Person& p : who) names += (names.empty() ? "" : "; ") + text::upper(p.last);
                part = names + ", " + year_of(it->second);
            }
            if (!locator.empty()) part += ", " + locator;
            parts.push_back(f == Out::Html ? "<a href=\"#ref-" + escape(key, f) + "\">" + escape(part, f) + "</a>"
                                           : escape(part, f));
        }
        return numeric_ ? "[" + text::join(parts, ", ") + "]" : "(" + text::join(parts, "; ") + ")";
    }

    // One entry of the list: ABNT for author-date styles, IEEE for numeric ones.
    std::string entry(const std::string& key, Out f) const {
        if (csl_)
            if (const auto it = csl_->entries.find(key); it != csl_->entries.end()) return from_html(it->second, f);
        const auto it = sources_.references.find(key);
        if (it == sources_.references.end()) return escape("@" + key, f);
        const bib::Record& r = it->second;
        const auto strong = [&](const std::string& s) {
            return f == Out::Html    ? "<strong>" + escape(s, f) + "</strong>"
                   : f == Out::Latex ? "\\textbf{" + escape(s, f) + "}"
                   : f == Out::Plain ? s
                                     : "**" + escape(s, f) + "**";
        };
        const auto who = people(r.get("author"));
        std::string out;
        if (numeric_) {
            std::vector<std::string> names;
            for (const Person& p : who)
                names.push_back(p.institution ? p.last : text::trim(initials(p.first) + " " + p.last));
            out = escape(names.size() > 2 ? names[0] + " et al." : text::join(names, " e "), f);
            out += (out.empty() ? "" : ", ") + escape("“" + r.get("title") + "”", f);
            if (!r.get("journal").empty()) out += ", " + strong(r.get("journal"));
            if (!r.get("volume").empty()) out += escape(", v. " + r.get("volume"), f);
            if (!r.get("number").empty()) out += escape(", n. " + r.get("number"), f);
            if (!r.get("pages").empty()) out += escape(", p. " + r.get("pages"), f);
            out += escape(", " + year_of(r) + ".", f);
        } else {
            std::string names;
            if (who.size() > 3) {
                names =
                    text::upper(who[0].last) + (who[0].first.empty() ? "" : ", " + initials(who[0].first)) + " et al.";
            } else {
                for (const Person& p : who)
                    names += (names.empty() ? "" : "; ") + text::upper(p.last) +
                             (p.first.empty() ? "" : ", " + initials(p.first));
            }
            if (!names.empty()) out = escape(names + (names.back() == '.' ? " " : ". "), f);
            const std::string container = !r.get("journal").empty() ? r.get("journal") : r.get("booktitle");
            if (container.empty()) {
                out += strong(r.get("title")) + escape(". ", f);
                if (!r.get("edition").empty()) out += escape(r.get("edition") + ". ed. ", f);
                std::string place = r.get("address");
                if (!r.get("publisher").empty()) place += (place.empty() ? "" : ": ") + r.get("publisher");
                if (!place.empty()) out += escape(place + ", ", f);
            } else {
                out += escape(r.get("title") + ". ", f) + (r.get("journal").empty() ? escape("In: ", f) : "") +
                       strong(container);
                for (const auto& [field, label] : {std::pair{"volume", "v. "}, {"number", "n. "}, {"pages", "p. "}})
                    if (!r.get(field).empty()) out += escape(", " + std::string(label) + r.get(field), f);
                out += escape(", ", f);
            }
            out += escape(year_of(r) + ".", f);
        }
        if (!r.get("doi").empty())
            out += escape(" DOI: " + r.get("doi") + ".", f);
        else if (!r.get("url").empty())
            out += escape(" Disponível em: " + r.get("url") + ".", f);
        return out;
    }

    const std::vector<std::string>& order() const { return order_; }
    bool numeric() const { return numeric_; }

private:
    const Sources& sources_;
    bool numeric_;
    std::map<std::string, int> number_;
    std::vector<std::string> order_;
    std::optional<Citeproc> csl_;
};

// Inline Org markup into the target format: emphasis, links and citations.
std::string inline_text(std::string_view s, Out f, const Bibliography& b) {
    std::string out;
    const auto wrap = [&](char m, const std::string& inner) -> std::string {
        if (f == Out::Plain) return m == '=' || m == '~' ? inner : inline_text(inner, f, b);
        if (m == '=' || m == '~') {
            const std::string code(inner);
            return f == Out::Html    ? "<code>" + escape(code, f) + "</code>"
                   : f == Out::Latex ? "\\texttt{" + escape(code, f) + "}"
                                     : "`" + code + "`";
        }
        const std::string body = inline_text(inner, f, b);
        if (m == '*')
            return f == Out::Html    ? "<strong>" + body + "</strong>"
                   : f == Out::Latex ? "\\textbf{" + body + "}"
                                     : "**" + body + "**";
        if (m == '+') return f == Out::Html ? "<del>" + body + "</del>" : f == Out::Latex ? body : "~~" + body + "~~";
        return f == Out::Html ? "<em>" + body + "</em>" : f == Out::Latex ? "\\emph{" + body + "}" : "*" + body + "*";
    };
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (s.compare(i, 2, "[[") == 0) {
            const size_t close = s.find("]]", i);
            if (close != std::string_view::npos) {
                const std::string_view inside = s.substr(i + 2, close - i - 2);
                const size_t mid = inside.find("][");
                const std::string target(inside.substr(0, mid));
                const std::string desc(mid == std::string_view::npos ? inside : inside.substr(mid + 2));
                const bool web = text::starts_with(target, "http://") || text::starts_with(target, "https://") ||
                                 text::starts_with(target, "mailto:");
                if (web && f == Out::Plain) {
                    out += mid == std::string_view::npos ? target : inline_text(desc, f, b) + " (" + target + ")";
                } else if (web) {
                    const std::string shown = mid == std::string_view::npos ? target : desc;
                    out += f == Out::Html ? "<a href=\"" + escape(target, f) + "\">" + inline_text(shown, f, b) + "</a>"
                           : f == Out::Latex ? "\\href{" + escape(target, f) + "}{" + inline_text(shown, f, b) + "}"
                                             : "[" + inline_text(shown, f, b) + "](" + target + ")";
                } else {  // a file of the project: its description only
                    out += inline_text(
                        mid == std::string_view::npos ? files::name(target.substr(target.find(':') + 1)) : desc, f, b);
                }
                i = close + 1;
                continue;
            }
        }
        if (s.compare(i, 5, "[cite") == 0) {
            const size_t colon = s.find(':', i), close = s.find(']', i);
            if (colon != std::string_view::npos && close != std::string_view::npos && colon < close) {
                const Keys keys = cite_keys(s.substr(colon + 1, close - colon - 1));
                if (!keys.empty()) {
                    out += b.cite(keys, f);
                    i = close;
                    continue;
                }
            }
        }
        if (c == '@' && (i == 0 || !markup::is_word(s[i - 1])) && i + 1 < s.size() && markup::is_word(s[i + 1])) {
            size_t end = i + 1;
            while (end < s.size() &&
                   (markup::is_word(s[end]) || std::string_view(".:-/").find(s[end]) != std::string_view::npos))
                ++end;
            while (end > i + 1 && (s[end - 1] == '.' || s[end - 1] == ':')) --end;
            const std::string key(s.substr(i + 1, end - i - 1));
            if (std::find(b.order().begin(), b.order().end(), key) != b.order().end()) {
                out += b.cite({{key, ""}}, f);
                i = end - 1;
                continue;
            }
        }
        if (std::string_view("*/=~+_").find(c) != std::string_view::npos &&
            (i == 0 || std::string_view(" \t({'\"-").find(s[i - 1]) != std::string_view::npos) && i + 1 < s.size() &&
            !markup::is_space(s[i + 1])) {
            size_t j = s.find(c, i + 2);
            while (j != std::string_view::npos &&
                   (markup::is_space(s[j - 1]) ||
                    (j + 1 < s.size() && std::string_view(" \t.,;:!?)}'\"-").find(s[j + 1]) == std::string_view::npos)))
                j = s.find(c, j + 1);
            if (j != std::string_view::npos) {
                out += wrap(c == '_' ? '/' : c, std::string(s.substr(i + 1, j - i - 1)));
                i = j;
                continue;
            }
        }
        out += escape(std::string_view(&s[i], 1), f);
    }
    return out;
}
}  // namespace
   // namespace

std::string latex_figure(const std::string& asset) {
    return files::extension(asset) == ".svg" ? asset.substr(0, asset.size() - 4) + ".pdf" : asset;
}
namespace {

struct Writer {
    const Compiled& c;
    const Bibliography& b;
    Out f;
    bool beamer = false;
    int figures = 0, tables = 0;

    std::string inl(std::string_view s) { return inline_text(s, f, b); }

    std::string references() {
        std::string out;
        for (size_t i = 0; i < b.order().size(); ++i) {
            const std::string& key = b.order()[i];
            const std::string number = b.numeric() ? "[" + std::to_string(i + 1) + "] " : "";
            if (f == Out::Html)
                out += "<p id=\"ref-" + escape(key, f) + "\">" + escape(number, f) + b.entry(key, f) + "</p>\n";
            else if (f == Out::Latex)
                out += (beamer ? "\\item " : "\\noindent\\hangindent=2em ") + escape(number, f) + b.entry(key, f) +
                       (beamer ? "\n" : "\\par\\medskip\n");
            else
                out += number + b.entry(key, f) + "\n\n";
        }
        if (f == Out::Html) return "<div class=\"refs\">\n" + out + "</div>\n";
        if (f == Out::Latex && beamer) return "\\begin{itemize}\\small\n" + out + "\\end{itemize}\n";
        return out;
    }

    std::string table(const Node& n) {
        ++tables;
        const std::string caption = "Tabela " + std::to_string(tables) + " — " + n.text;
        size_t columns = 0;
        for (const auto& r : n.rows) columns = std::max(columns, r.size());
        const auto cell = [&](const std::vector<std::string>& r, size_t i) {
            return i < r.size() ? r[i] : std::string();
        };
        std::string out;
        if (f == Out::Markdown) {
            out += "*" + escape(caption, f) + "*\n\n";
            for (size_t k = 0; k < n.rows.size(); ++k) {
                out += "|";
                for (size_t i = 0; i < columns; ++i) {
                    std::string v = inl(cell(n.rows[k], i));
                    for (size_t at = v.find('|'); at != std::string::npos; at = v.find('|', at + 2))
                        v.replace(at, 1, "\\|");
                    out += " " + v + " |";
                }
                out += "\n";
                if (k == 0) out += "|" + text::repeat(" --- |", int(columns)) + "\n";
            }
            return out + "\n";
        }
        if (f == Out::Html) {
            out += "<table>\n<caption>" + escape(caption, f) + "</caption>\n";
            for (size_t k = 0; k < n.rows.size(); ++k) {
                out += k == 0 ? "<thead><tr>" : "<tr>";
                for (size_t i = 0; i < columns; ++i)
                    out += (k == 0 ? "<th>" : "<td>") + inl(cell(n.rows[k], i)) + (k == 0 ? "</th>" : "</td>");
                out += k == 0 ? "</tr></thead>\n<tbody>\n" : "</tr>\n";
            }
            return out + "</tbody>\n</table>\n";
        }
        out += "\\begin{table}[htbp]\n\\centering\\small\n\\caption{" + escape(n.text, f) + "}\n\\begin{tabular}{" +
               text::repeat("l", int(columns)) + "}\n\\hline\n";
        for (size_t k = 0; k < n.rows.size(); ++k) {
            for (size_t i = 0; i < columns; ++i) out += (i ? " & " : "") + inl(cell(n.rows[k], i));
            out += " \\\\\n";
            if (k == 0) out += "\\hline\n";
        }
        return out + "\\hline\n\\end{tabular}\n\\end{table}\n";
    }

    std::string figure(const Node& n) {
        ++figures;
        const std::string caption = "Figura " + std::to_string(figures) + " — " + n.text;
        if (f == Out::Markdown)
            return "![" + escape(n.text, f) + "](" + n.asset + ")\n\n*" + escape(caption, f) + "*\n";
        if (f == Out::Html)
            return "<figure>\n<img src=\"" + escape(n.asset, f) + "\" alt=\"" + escape(n.text, f) +
                   "\">\n<figcaption>" + escape(caption, f) + "</figcaption>\n</figure>\n";
        const std::string size =
            beamer ? "height=0.7\\textheight,width=0.9\\linewidth,keepaspectratio" : "width=0.9\\linewidth";
        return "\\begin{figure}[htbp]\n\\centering\n\\includegraphics[" + size + "]{" + latex_figure(n.asset) +
               "}\n\\caption{" + escape(n.text, f) + "}\n\\end{figure}\n";
    }

    std::string code(const Node& n) {
        if (f == Out::Markdown) return "```\n" + text::join(n.lines, "\n") + "\n```\n";
        if (f == Out::Html) return "<pre><code>" + escape(text::join(n.lines, "\n"), f) + "</code></pre>\n";
        return "\\begin{verbatim}\n" + text::join(n.lines, "\n") + "\n\\end{verbatim}\n";
    }

    std::string quote(const Node& n) {
        std::string body;
        for (const std::string& l : n.lines) body += (body.empty() ? "" : " ") + text::trim(l);
        if (f == Out::Markdown) return "> " + inl(body) + "\n";
        if (f == Out::Html) return "<blockquote><p>" + inl(body) + "</p></blockquote>\n";
        return "\\begin{quote}\n" + inl(body) + "\n\\end{quote}\n";
    }

    // Body of the document, between the title and the end. Lists open and close by depth.
    std::string body(size_t from, size_t to) {
        std::string out;
        std::vector<bool> lists;    // ordered, by depth
        std::vector<int> counters;  // numbers of the ordered items, by depth
        const auto close_lists = [&](int depth) {
            while (int(lists.size()) > depth) {
                const bool ordered = lists.back();
                lists.pop_back();
                if (f == Out::Html) out += ordered ? "</ol>\n" : "</ul>\n";
                if (f == Out::Latex) out += ordered ? "\\end{enumerate}\n" : "\\end{itemize}\n";
            }
        };
        for (size_t i = from; i < to; ++i) {
            const Node& n = c.nodes[i];
            if (n.kind != Node::Item) {
                const bool had = !lists.empty();
                close_lists(0);
                counters.clear();
                if (had && f == Out::Markdown) out += "\n";
            }
            switch (n.kind) {
                case Node::Heading: {
                    const int level = std::min(n.level, 4);
                    if (f == Out::Markdown)
                        out += std::string(size_t(level + 1), '#') + " " + inl(n.text) + "\n\n";
                    else if (f == Out::Html)
                        out += "<h" + std::to_string(level + 1) + ">" + inl(n.text) + "</h" +
                               std::to_string(level + 1) + ">\n";
                    else
                        out += std::string(level == 1   ? "\\section{"
                                           : level == 2 ? "\\subsection{"
                                           : level == 3 ? "\\subsubsection{"
                                                        : "\\paragraph{") +
                               inl(n.text) + "}\n";
                    break;
                }
                case Node::Paragraph:
                    out += f == Out::Html ? "<p>" + inl(n.text) + "</p>\n" : inl(n.text) + "\n\n";
                    break;
                case Node::Item: {
                    const int depth = n.level + 1;
                    close_lists(depth);
                    if (int(lists.size()) == depth && lists.back() != n.ordered) {  // another kind of list, same depth
                        close_lists(depth - 1);
                        counters.resize(size_t(depth - 1));
                    }
                    while (int(lists.size()) < depth) {
                        lists.push_back(n.ordered);
                        if (f == Out::Html) out += n.ordered ? "<ol>\n" : "<ul>\n";
                        if (f == Out::Latex) out += n.ordered ? "\\begin{enumerate}\n" : "\\begin{itemize}\n";
                    }
                    if (int(counters.size()) < depth) counters.resize(size_t(depth), 0);
                    counters.resize(size_t(depth));
                    const int number = ++counters.back();
                    if (f == Out::Markdown)
                        out += std::string(size_t(n.level) * 2, ' ') +
                               (n.ordered ? std::to_string(number) + ". " : "- ") + inl(n.text) + "\n";
                    else if (f == Out::Html)
                        out += "<li>" + inl(n.text) + "</li>\n";
                    else
                        out += "\\item " + inl(n.text) + "\n";
                    break;
                }
                case Node::Code: out += code(n) + (f == Out::Markdown ? "\n" : ""); break;
                case Node::Quote: out += quote(n) + (f == Out::Markdown ? "\n" : ""); break;
                case Node::Table: out += table(n); break;
                case Node::Figure: out += figure(n) + (f == Out::Markdown ? "\n" : ""); break;
                case Node::References: out += references(); break;
            }
        }
        close_lists(0);
        return out;
    }
};

std::string latex_preamble(bool beamer) {
    std::string out = beamer
                          ? "\\documentclass[aspectratio=169,11pt]{beamer}\n\\setbeamertemplate{navigation symbols}{}\n"
                          : "\\documentclass[11pt,a4paper]{article}\n\\usepackage[margin=2.5cm]{geometry}\n";
    // Without babel-portuges (texlive-lang-portuguese), the names LaTeX writes by itself are set by hand.
    out += "\\usepackage[T1]{fontenc}\n\\usepackage[utf8]{inputenc}\n\\usepackage{lmodern}\n"
           "\\IfFileExists{brazil.ldf}{\\usepackage[brazil]{babel}}{\\AtBeginDocument{"
           "\\renewcommand{\\figurename}{Figura}\\renewcommand{\\tablename}{Tabela}}}\n\\usepackage{graphicx}\n";
    if (!beamer) out += "\\usepackage[hidelinks]{hyperref}\n";
    return out;
}

const char* kStyle =
    "body{max-width:46rem;margin:3rem auto;padding:0 1.25rem;font:1.05rem/1.6 Georgia,'Times New Roman',serif;"
    "color:#282828;background:#fbf8f0}\n"
    "h1{font-size:1.7rem;line-height:1.25;margin:0 0 .3rem}\n"
    "h2{font-size:1.25rem;margin:2.2rem 0 .6rem;padding-bottom:.2rem;border-bottom:1px solid #d5c4a1}\n"
    "h3{font-size:1.08rem;margin:1.6rem 0 .4rem}h4,h5{font-size:1rem;margin:1.2rem 0 .3rem}\n"
    ".sub{color:#665c54;margin:0 0 2.2rem;font-size:.95rem}\n"
    "figure{margin:1.8rem 0;text-align:center}figure img{max-width:100%}"
    "figcaption{font-size:.9rem;color:#504945;margin-top:.5rem}\n"
    "table{border-collapse:collapse;margin:1.4rem auto;font-size:.92rem}caption{font-size:.9rem;color:#504945;"
    "margin-bottom:.4rem}th,td{padding:.3rem .7rem;border-bottom:1px solid #d5c4a1;text-align:left}"
    "th{border-bottom:2px solid #7c6f64}\n"
    "pre{background:#f2e5bc;padding:.8rem 1rem;overflow:auto;font-size:.88rem}"
    "code{font-family:'DejaVu Sans Mono',Menlo,monospace;font-size:.9em}\n"
    "blockquote{margin:1rem 0;padding-left:1rem;border-left:3px solid #d5c4a1;color:#504945}\n"
    ".refs p{padding-left:2rem;text-indent:-2rem;margin:.45rem 0}a{color:#076678}\n";
}  // namespace

std::string render(const Workspace& w, const std::string& project, const Package& package, const Compiled& c,
                   std::string_view format, bool anonymous) {
    const Sources s(w, project);
    const Bibliography b(s, c);
    const std::string date = Moment::now().date.br();
    const std::string subtitle = std::string(purpose(package.destination)) +
                                 (s.project_title.empty() ? "" : " · " + s.project_title) + " · " + date;
    const std::string author = anonymous ? std::string() : s.author;
    if (format == "md") {
        Writer writer{c, b, Out::Markdown};
        std::string out = "# " + inline_text(c.title, Out::Markdown, b) + "\n\n";
        if (!author.empty()) out += escape(author, Out::Markdown) + "  \n";
        out += "*" + escape(subtitle, Out::Markdown) + "*\n\n";
        std::string body = writer.body(0, c.nodes.size());
        while (body.size() > 1 && body.back() == '\n' && body[body.size() - 2] == '\n') body.pop_back();
        return out + body;
    }
    if (format == "html") {
        Writer writer{c, b, Out::Html};
        return "<!DOCTYPE html>\n<html lang=\"pt-BR\">\n<head>\n<meta charset=\"utf-8\">\n"
               "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
               "<meta name=\"generator\" content=\"Studium " +
               std::string(kVersion) + "\">\n<title>" + escape(c.title, Out::Html) + "</title>\n<style>\n" + kStyle +
               "</style>\n</head>\n<body>\n<header>\n<h1>" + inline_text(c.title, Out::Html, b) +
               "</h1>\n<p class=\"sub\">" + (author.empty() ? "" : escape(author, Out::Html) + "<br>") +
               escape(subtitle, Out::Html) + "</p>\n</header>\n<main>\n" + writer.body(0, c.nodes.size()) +
               "</main>\n</body>\n</html>\n";
    }
    if (format != "tex") throw Error("Formato de publicação: md, tex, pdf ou html.");
    const bool beamer = package.layout == "slides-beamer";
    Writer writer{c, b, Out::Latex, beamer};
    std::string out = latex_preamble(beamer);
    if (anonymous)  // the fields pdfTeX writes by itself: dates, the trailer id, the paths of the files it read
        out += "\\ifdefined\\pdfinfoomitdate\\pdfinfoomitdate=1\\fi\n\\ifdefined\\pdftrailerid\\pdftrailerid{}\\fi\n"
               "\\ifdefined\\pdfsuppressptexinfo\\pdfsuppressptexinfo=-1\\fi\n";
    out += "\\title{" + inline_text(c.title, Out::Latex, b) + "}\n";
    if (beamer) out += "\\subtitle{" + escape(purpose(package.destination), Out::Latex) + "}\n";
    out +=
        "\\author{" + escape(author, Out::Latex) + "}\n\\date{" + escape(beamer ? date : subtitle, Out::Latex) + "}\n";
    out += "\\begin{document}\n";
    if (!beamer) {
        out += "\\maketitle\n\n" + writer.body(0, c.nodes.size()) + "\\end{document}\n";
        return out;
    }
    out += "\\begin{frame}\n\\titlepage\n\\end{frame}\n\n";
    // Slides: a level-one heading opens a section, and each heading starts a frame with what is below it.
    for (size_t i = 0; i < c.nodes.size();) {
        const Node& n = c.nodes[i];
        std::string title;
        if (n.kind == Node::Heading) {
            if (n.level == 1) out += "\\section{" + inline_text(n.text, Out::Latex, b) + "}\n";
            title = n.text;
            ++i;
        }
        size_t end = i;
        while (end < c.nodes.size() && !(c.nodes[end].kind == Node::Heading && c.nodes[end].level <= 2)) ++end;
        if (end > i) {
            bool fragile = false, references = false;
            for (size_t k = i; k < end; ++k) {
                fragile = fragile || c.nodes[k].kind == Node::Code;
                references = references || c.nodes[k].kind == Node::References;
            }
            std::string options = fragile ? "fragile" : "";
            if (references) options += std::string(options.empty() ? "" : ",") + "allowframebreaks";
            out += "\\begin{frame}" + (options.empty() ? "" : "[" + options + "]") + "{" +
                   inline_text(title, Out::Latex, b) + "}\n" + writer.body(i, end) + "\\end{frame}\n\n";
        }
        i = std::max(end, i + (n.kind == Node::Heading ? 0 : 1));
    }
    return out + "\\end{document}\n";
}

std::vector<Node> readable(const Workspace& w, const std::string& project, const Compiled& c) {
    const Sources s(w, project);
    const Bibliography b(s, c);
    std::vector<Node> out;
    for (const Node& n : c.nodes) {
        if (n.kind == Node::References) {
            for (size_t i = 0; i < b.order().size(); ++i) {
                Node entry;
                entry.kind = Node::References;
                entry.text =
                    (b.numeric() ? "[" + std::to_string(i + 1) + "] " : "") + b.entry(b.order()[i], Out::Plain);
                entry.origin = n.origin;
                out.push_back(std::move(entry));
            }
            continue;
        }
        Node r = n;
        if (n.kind != Node::Code) {
            r.text = inline_text(n.text, Out::Plain, b);
            for (std::string& l : r.lines) l = inline_text(l, Out::Plain, b);
            for (auto& row : r.rows)
                for (std::string& cell : row) cell = inline_text(cell, Out::Plain, b);
        }
        out.push_back(std::move(r));
    }
    return out;
}

}  // namespace studium::praesentatio
