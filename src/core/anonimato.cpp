#include "core/anonimato.hpp"

#include <algorithm>
#include <set>

#include "base/text.hpp"
#include "core/workspace.hpp"

namespace studium::anonimato {

namespace {

bool word_char(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || static_cast<unsigned char>(ch) >= 0x80;
}

// `needle` in `hay` (both plain), as whole words.
bool has_word(std::string_view hay, std::string_view needle) {
    if (needle.empty()) return false;
    for (size_t at = hay.find(needle); at != std::string_view::npos; at = hay.find(needle, at + 1)) {
        const bool before = at == 0 || !word_char(hay[at - 1]);
        const bool after = at + needle.size() >= hay.size() || !word_char(hay[at + needle.size()]);
        if (before && after) return true;
    }
    return false;
}

std::string ascii_lower(std::string_view s) {
    std::string out(s);
    for (char& ch : out)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return out;
}

// The surname of a name: its last word, or the one before Filho, Júnior, Neto, Sobrinho.
std::string surname(const std::string& name) {
    static const std::set<std::string> after = {"filho", "junior", "jr", "neto", "sobrinho", "segundo", "terceiro"};
    std::vector<std::string> words = text::split(text::trim(name), ' ');
    std::erase_if(words, [](const std::string& w) { return w.empty(); });
    while (words.size() > 1 && after.count(text::plain(words.back()))) words.pop_back();
    if (words.size() < 2) return {};
    const std::string last = words.back();
    return text::plain(last).size() >= 4 ? last : std::string();
}

bool email_at(std::string_view s, size_t at, std::string& found) {
    const auto local = [](char ch) {
        return word_char(ch) || ch == '.' || ch == '_' || ch == '%' || ch == '+' || ch == '-';
    };
    size_t a = at;
    while (a > 0 && local(s[a - 1]) && static_cast<unsigned char>(s[a - 1]) < 0x80) --a;
    size_t b = at + 1, dot = std::string_view::npos;
    while (b < s.size() && (word_char(s[b]) || s[b] == '.' || s[b] == '-') && static_cast<unsigned char>(s[b]) < 0x80) {
        if (s[b] == '.') dot = b;
        ++b;
    }
    while (b > at + 1 && s[b - 1] == '.') --b;  // the period that ends the sentence
    dot = b > at + 1 ? s.substr(0, b).rfind('.') : std::string_view::npos;
    if (a == at || dot == std::string_view::npos || dot <= at + 1 || dot + 3 > b) return false;
    found = std::string(s.substr(a, b - a));
    return true;
}

bool orcid_at(std::string_view s, size_t at) {  // dddd-dddd-dddd-dddX
    if (at + 19 > s.size() || (at > 0 && word_char(s[at - 1]))) return false;
    for (size_t i = 0; i < 19; ++i) {
        const char ch = s[at + i];
        if (i % 5 == 4) {
            if (ch != '-') return false;
        } else if (!(ch >= '0' && ch <= '9') && !(i == 18 && (ch == 'x' || ch == 'X'))) {
            return false;
        }
    }
    return at + 19 == s.size() || !word_char(s[at + 19]);
}

bool heading(std::string_view line) {
    const std::string t = text::trim(line);
    return text::starts_with(t, "#") || text::starts_with(t, "* ") || text::starts_with(t, "\\section") ||
           text::starts_with(t, "\\chapter") || text::starts_with(t, "\\subsection") ||
           text::starts_with(t, "\\paragraph") ||
           (t.size() > 3 && t[0] == '<' && (t[1] == 'h' || t[1] == 'H') && t[2] >= '1' && t[2] <= '6');
}

}  // namespace

std::vector<Term> terms_of(const Workspace& w, const std::string& project) {
    std::vector<Term> out;
    std::set<std::string> seen;
    const auto add = [&](const std::string& text, const std::string& kind) {
        const std::string t = text::trim(text);
        if (text::plain(t).size() < 3 || !seen.insert(text::plain(t)).second) return;
        out.push_back({t, kind});
    };
    // "Prof. Dr. Heitor Valadares" is written "Heitor Valadares" in a text.
    const auto person = [&](std::string name, const std::string& kind) {
        static const std::set<std::string> titles = {"prof", "prof.", "profa", "profa.", "dr",  "dr.",  "dra", "dra.",
                                                     "me",   "me.",   "ma",    "ma.",    "msc", "msc.", "phd"};
        name = text::trim(name);
        for (size_t space = name.find(' ');
             space != std::string::npos && titles.count(text::plain(name.substr(0, space))); space = name.find(' '))
            name = text::trim(name.substr(space + 1));
        add(name, kind);
        if (const std::string s = surname(name); !s.empty()) add(s, kind);
    };
    Project p;
    try {
        p = w.project(project);
    } catch (const std::exception&) {}
    for (const std::string& a : p.authors) person(a, "nome da autoria");
    person(w.setting("author"), "nome da autoria");
    person(p.advisor, "orientação");
    person(p.co_advisor, "orientação");
    add(p.institution, "instituição");
    if (const size_t open = p.institution.find(" ("); open != std::string::npos)  // the name without "(UFEX)"
        add(p.institution.substr(0, open), "instituição");
    for (const std::string& word : text::split(p.institution, ' ')) {  // the acronym: UFRGS, USP
        std::string t = text::trim(word);
        if (!t.empty() && (t.front() == '(' || t.front() == '[')) t.erase(0, 1);
        while (!t.empty() && (t.back() == ')' || t.back() == ']' || t.back() == ',' || t.back() == '.')) t.pop_back();
        if (t.size() >= 3 && t.size() <= 8 && t == text::upper(t) && t != text::fold(t)) add(t, "instituição");
    }
    // Department and programme only when they name something particular: "Física" alone is everywhere in physics.
    for (const std::string& unit : {p.department, p.programme})
        if (text::split(text::trim(unit), ' ').size() >= 3) add(unit, "instituição");
    return out;
}

std::vector<Hit> scan_text(const std::vector<Term>& terms, std::string_view file, std::string_view text) {
    std::vector<Hit> out;
    std::vector<std::pair<std::string, const Term*>> wanted;
    for (const Term& t : terms) wanted.emplace_back(text::plain(t.text), &t);
    int n = 0;
    for (const std::string& line : text::lines(text)) {
        ++n;
        if (out.size() >= 500) break;
        const std::string plain = text::plain(line);
        std::vector<std::string> matched;  // the surname is not said again where the whole name was
        for (const auto& [needle, term] : wanted) {
            if (!has_word(plain, needle)) continue;
            if (std::any_of(matched.begin(), matched.end(), [&](const std::string& m) { return has_word(m, needle); }))
                continue;
            matched.push_back(needle);
            out.push_back({std::string(file), n, term->kind, term->text});
        }
        for (size_t at = line.find('@'); at != std::string::npos; at = line.find('@', at + 1))
            if (std::string found; email_at(ascii_lower(line), at, found))
                out.push_back({std::string(file), n, "e-mail", found});
        for (size_t at = 0; at + 19 <= line.size(); ++at)
            if (line[at] >= '0' && line[at] <= '9' && orcid_at(line, at)) {
                out.push_back({std::string(file), n, "ORCID", line.substr(at, 19)});
                at += 18;
            }
        if (heading(line))
            for (const char* word : {"agradecimento", "acknowledg", "financiamento", "funding", "dedicatoria"})
                if (plain.find(word) != std::string::npos) {
                    out.push_back({std::string(file), n, "agradecimentos", text::clip(text::trim(line), 60)});
                    break;
                }
    }
    return out;
}

std::vector<Hit> scan_bytes(const std::vector<Term>& terms, std::string_view file, std::string_view bytes) {
    std::vector<Hit> out;
    const std::string hay = ascii_lower(bytes);
    for (const Term& t : terms) {
        // As written, without accents, and in the UTF-16 of PDF strings.
        const std::string plain = text::plain(t.text);
        std::string wide;
        for (char ch : plain) wide += std::string(1, '\0') + ch;
        for (const std::string& needle : {ascii_lower(t.text), plain, wide})
            if (!needle.empty() && hay.find(needle) != std::string::npos) {
                out.push_back({std::string(file), 0, t.kind, t.text});
                break;
            }
    }
    return out;
}

bool cites_authorship(const std::vector<Term>& terms, std::string_view authors) {
    const std::string plain = text::plain(authors);
    for (const Term& t : terms)
        if (t.kind == "nome da autoria" && t.text.find(' ') == std::string::npos &&
            has_word(plain, text::plain(t.text)))
            return true;
    return false;
}

}  // namespace studium::anonimato
