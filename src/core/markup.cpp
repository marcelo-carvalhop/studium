#include "core/markup.hpp"

#include <algorithm>
#include <array>

#include "base/text.hpp"

namespace studium::markup {

namespace {

constexpr size_t npos = std::string_view::npos;

bool starts_at(std::string_view s, size_t i, std::string_view prefix) { return s.substr(i, prefix.size()) == prefix; }

// End of the run of characters accepted by `accept`, starting at `i`.
template <class Accept> size_t run(std::string_view s, size_t i, Accept accept) {
    while (i < s.size() && accept(s[i])) ++i;
    return i;
}

size_t run_except(std::string_view s, size_t i, std::string_view stops) {
    return run(s, i, [stops](char c) { return stops.find(c) == npos; });
}

bool manuscript_key_char(char c) { return is_word(c) || c == '.' || c == ':' || c == '/' || c == '-'; }
bool tail_key_char(char c) { return is_word(c) || c == '.' || c == ':' || c == '-'; }

// "Notae/" followed by at least one more character, anywhere in `s`.
bool points_into_notes(std::string_view s) {
    const size_t at = s.find("Notae/");
    return at != npos && at + 6 < s.size();
}

void add_key(std::vector<std::string>& out, std::string_view key) {
    if (!key.empty() && key.back() == '.') key.remove_suffix(1);
    if (citation_key(key)) out.emplace_back(key);
}

// \cite{…} and its relatives, starting at the backslash. Returns the end, or npos.
size_t latex_citation(std::string_view s, size_t i, std::string_view& keys) {
    static constexpr std::array<std::string_view, 8> kCommands = {"cite",      "citep",    "citet",    "autocite",
                                                                  "parencite", "textcite", "footcite", "nocite"};
    for (std::string_view command : kCommands) {
        if (!starts_at(s, i + 1, command)) continue;
        size_t j = i + 1 + command.size();
        if (j < s.size() && s[j] == '*') ++j;
        for (int group = 0; group < 2 && j < s.size() && s[j] == '['; ++group) {
            const size_t end = run_except(s, j + 1, "]\r\n");
            if (end >= s.size() || s[end] != ']') break;
            j = end + 1;
        }
        j = run(s, j, is_space);
        if (j >= s.size() || s[j] != '{') continue;
        const size_t end = run_except(s, j + 1, "{}\r\n");
        if (end == j + 1 || end >= s.size() || s[end] != '}') continue;
        keys = s.substr(j + 1, end - j - 1);
        return end + 1;
    }
    return npos;
}

}  // namespace

bool citation_key(std::string_view s) {
    if (s.empty() || !is_word(s[0])) return false;
    for (char c : s.substr(1))
        if (!tail_key_char(c)) return false;
    return true;
}

std::vector<std::string> cited_keys(std::string_view body, bool latex) {
    std::vector<std::string> out;
    for (size_t i = 0; i < body.size();) {
        if (latex) {
            std::string_view keys;
            const size_t end = body[i] == '\\' ? latex_citation(body, i, keys) : npos;
            if (end == npos) {
                ++i;
                continue;
            }
            size_t from = 0;
            while (from <= keys.size()) {
                const size_t comma = std::min(keys.find(',', from), keys.size());
                add_key(out, text::trim(keys.substr(from, comma - from)));
                from = comma + 1;
            }
            i = end;
            continue;
        }
        // A bracketed group with at least one @: [see @a, p. 2; @b]
        const size_t end = body[i] == '[' ? run_except(body, i + 1, "[]\r\n") : npos;
        if (end == npos || end >= body.size() || body[end] != ']' ||
            body.substr(i + 1, end - i - 1).find('@') == npos) {
            ++i;
            continue;
        }
        const std::string_view group = body.substr(i, end - i + 1);
        for (size_t p = 0; p + 2 < group.size();) {
            const char before = group[p];
            const bool boundary =
                before == '[' || is_space(before) || before == ';' || before == ':' || before == '-' || before == ',';
            if (boundary && group[p + 1] == '@' && is_word(group[p + 2])) {
                const size_t key_end = run(group, p + 3, tail_key_char);
                add_key(out, group.substr(p + 2, key_end - p - 2));
                p = key_end;
            } else {
                ++p;
            }
        }
        i = end + 1;
    }
    return out;
}

std::vector<Token> manuscript_tokens(std::string_view s) {
    std::vector<Token> out;
    for (size_t i = 0; i < s.size();) {
        if (starts_at(s, i, "[[fig:")) {
            const size_t end = s.find(']', i + 6);
            if (end != npos && end > i + 6 && end + 1 < s.size() && s[end + 1] == ']') {
                out.push_back({Token::Figure, i, end + 2 - i, s.substr(i + 6, end - i - 6), {}});
                i = end + 2;
                continue;
            }
        }
        if (starts_at(s, i, "[[gls:")) {
            const size_t end = s.find(']', i + 6);
            if (end != npos && end > i + 6 && end + 1 < s.size() && s[end + 1] == ']' &&
                s.substr(i + 6, end - i - 6).find_first_of(" \n[") == npos) {
                out.push_back({Token::Term, i, end + 2 - i, s.substr(i + 6, end - i - 6), {}});
                i = end + 2;
                continue;
            }
        }
        if (starts_at(s, i, "[[tab:") || starts_at(s, i, "[[eq:") || starts_at(s, i, "[[cod:")) {
            const size_t end = s.find(']', i + 2);
            const size_t colon = s.find(':', i + 2);
            if (end != npos && end > colon + 1 && end + 1 < s.size() && s[end + 1] == ']' &&
                s.substr(i + 2, end - i - 2).find_first_of(" \n[") == npos) {
                out.push_back({Token::Object, i, end + 2 - i, s.substr(i + 2, end - i - 2), {}});
                i = end + 2;
                continue;
            }
        }
        if (starts_at(s, i, "[cite:@")) {
            const size_t key_end = run(s, i + 7, manuscript_key_char);
            const size_t close = key_end > i + 7 ? s.find(']', key_end) : npos;
            if (close != npos) {
                out.push_back({Token::BracketCitation, i, close + 1 - i, s.substr(i + 7, key_end - i - 7),
                               s.substr(key_end, close - key_end)});
                i = close + 1;
                continue;
            }
        }
        // A bare @key starts a word: the @ of an e-mail, marina@ufex.br, is not a citation.
        const bool starts = i == 0 || !(is_word(s[i - 1]) || std::string_view("._%+-").find(s[i - 1]) != npos);
        if (s[i] == '@' && starts) {
            size_t key_end = run(s, i + 1, manuscript_key_char);
            while (key_end > i + 1 && !is_word(s[key_end - 1])) --key_end;  // the period that ends the sentence
            if (key_end > i + 1) {
                out.push_back({Token::Citation, i, key_end - i, s.substr(i + 1, key_end - i - 1), {}});
                i = key_end;
                continue;
            }
        }
        ++i;
    }
    return out;
}

std::vector<Token> citation_groups(std::string_view s) {
    std::vector<Token> out;
    for (size_t i = 0; i < s.size();) {
        if (starts_at(s, i, "[cite:")) {
            const size_t close = s.find(']', i + 6);
            if (close != npos && close > i + 6) {
                out.push_back({Token::CiteGroup, i, close + 1 - i, {}, {}});
                i = close + 1;
                continue;
            }
        }
        // A bare @key starts a word: the @ of an e-mail, marina@ufex.br, is not a citation.
        const bool starts = i == 0 || !(is_word(s[i - 1]) || std::string_view("._%+-").find(s[i - 1]) != npos);
        if (s[i] == '@' && starts) {
            size_t key_end = run(s, i + 1, manuscript_key_char);
            while (key_end > i + 1 && !is_word(s[key_end - 1])) --key_end;  // the period that ends the sentence
            if (key_end > i + 1) {
                out.push_back({Token::Citation, i, key_end - i, s.substr(i + 1, key_end - i - 1), {}});
                i = key_end;
                continue;
            }
        }
        ++i;
    }
    return out;
}

std::vector<std::string> figure_references(std::string_view s) {
    std::vector<std::string> out;
    for (size_t i = s.find("[[fig:"); i != npos; i = s.find("[[fig:", i)) {
        const size_t end = s.find(']', i + 6);
        if (end != npos && end > i + 6 && end + 1 < s.size() && s[end + 1] == ']') {
            out.emplace_back(s.substr(i + 2, end - i - 2));
            i = end + 2;
        } else {
            ++i;
        }
    }
    return out;
}

std::string strip_note_links(std::string_view s, std::string_view format) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        size_t description = npos, description_end = 0, end = 0;
        if (format == "org" && starts_at(s, i, "[[file:")) {
            const size_t target_end = run_except(s, i + 7, "]\n");
            if (target_end + 1 < s.size() && s[target_end] == ']' && s[target_end + 1] == '[' &&
                points_into_notes(s.substr(i + 7, target_end - i - 7))) {
                const size_t d_end = run_except(s, target_end + 2, "]\n");
                if (d_end + 1 < s.size() && s[d_end] == ']' && s[d_end + 1] == ']') {
                    description = target_end + 2, description_end = d_end, end = d_end + 2;
                }
            }
        } else if (format == "markdown" && s[i] == '[') {
            const size_t d_end = run_except(s, i + 1, "]\n");
            if (d_end + 1 < s.size() && s[d_end] == ']' && s[d_end + 1] == '(') {
                const size_t target_end = run_except(s, d_end + 2, ")\n");
                if (target_end < s.size() && s[target_end] == ')' &&
                    points_into_notes(s.substr(d_end + 2, target_end - d_end - 2))) {
                    description = i + 1, description_end = d_end, end = target_end + 1;
                }
            }
        } else if (format == "latex" && starts_at(s, i, "\\href{")) {
            const size_t target_end = run_except(s, i + 6, "{}");
            if (target_end + 1 < s.size() && s[target_end] == '}' && s[target_end + 1] == '{' &&
                points_into_notes(s.substr(i + 6, target_end - i - 6))) {
                const size_t d_end = run_except(s, target_end + 2, "{}");
                if (d_end < s.size() && s[d_end] == '}')
                    description = target_end + 2, description_end = d_end, end = d_end + 1;
            }
        }
        if (description == npos) {
            out += s[i++];
            continue;
        }
        out.append(s.substr(description, description_end - description));
        i = end;
    }
    return out;
}

std::string strip_tags(std::string_view heading) {
    const size_t space = heading.rfind(' ');
    if (space == npos || heading.empty() || heading.back() != ':') return std::string(heading);
    const std::string_view tags = heading.substr(space + 1);
    if (tags.size() < 3 || tags.front() != ':') return std::string(heading);
    for (size_t from = 1; from < tags.size();) {
        const size_t colon = tags.find(':', from);
        if (colon == from) return std::string(heading);  // "::": an empty tag
        from = colon + 1;
    }
    std::string_view kept = heading.substr(0, space);
    while (!kept.empty() && kept.back() == ' ') kept.remove_suffix(1);
    return std::string(kept);
}

namespace {

// "10." followed by 4 to 9 digits and "/", at `i`. Returns the index after the "/", or npos.
size_t doi_prefix(std::string_view s, size_t i) {
    if (!starts_at(s, i, "10.")) return npos;
    const size_t digits = run(s, i + 3, is_digit);
    const size_t n = digits - i - 3;
    if (n < 4 || n > 9 || digits >= s.size() || s[digits] != '/') return npos;
    return digits + 1;
}

bool doi_char(char c) {
    return is_letter(c) || is_digit(c) || c == '-' || c == '.' || c == '_' || c == ';' || c == '(' || c == ')' ||
           c == '/' || c == ':';
}

}  // namespace

bool doi(std::string_view s) {
    const size_t suffix = doi_prefix(s, 0);
    if (suffix == npos || suffix >= s.size()) return false;
    for (char c : s.substr(suffix))
        if (is_space(c)) return false;
    return true;
}

std::vector<std::string> dois_in(std::string_view s) {
    std::vector<std::string> out;
    for (size_t i = s.find("10."); i != npos; i = s.find("10.", i)) {
        const size_t suffix = doi_prefix(s, i);
        const size_t end = suffix == npos ? npos : run(s, suffix, doi_char);
        if (end == npos || end == suffix) {
            ++i;
            continue;
        }
        out.emplace_back(s.substr(i, end - i));
        i = end;
    }
    return out;
}

}  // namespace studium::markup
