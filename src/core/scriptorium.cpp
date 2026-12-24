#include "core/scriptorium.hpp"

#include "core/espaco.hpp"
#include "core/markup.hpp"
#include "base/files.hpp"
#include "base/csv.hpp"
#include "base/text.hpp"
#include "core/notae.hpp"
#include "core/bibliotheca.hpp"
#include "core/genres.hpp"
#include "core/history.hpp"
#include <algorithm>
#include <cstdio>
#include <charconv>
#include <limits>
#include <climits>
#include <map>

namespace studium::scriptorium {
namespace {
int integer(std::string_view s, int fallback = 0) {
    int n = 0;
    auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() ? n : fallback;
}
std::string fingerprint(std::string_view s) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    char hex[24];
    std::snprintf(hex, sizeof hex, "%llx", static_cast<unsigned long long>(h));
    return hex;
}
bool begins(std::string_view s, std::string_view p) { return text::starts_with(s, p); }
std::string value(std::string_view s) {
    auto i = s.find(':');
    return i == s.npos ? "" : text::trim(s.substr(i + 1));
}
std::string resolve(const std::string& root, const std::string& origin, const std::string& relative) {
    if (relative.empty() || relative.front() == '/' || relative.find("://") != std::string::npos ||
        text::has_control(relative))
        throw Error("Caminho de inclusão inválido.");
    auto path = (begins(relative, "Scriptorium/") || begins(relative, "Notae/") || begins(relative, "Bibliotheca/") ||
                 begins(relative, "Investigatio/"))
                    ? relative
                    : files::join(files::parent(origin), relative);
    path = files::normalize(path);
    if (!(begins(path, "Scriptorium/") || begins(path, "Notae/") || begins(path, "Bibliotheca/") ||
          begins(path, "Investigatio/")))
        throw Error("Inclusão fora das áreas de pesquisa.");
    files::safe(root, path);
    return path;
}
int heading(std::string_view s) {
    size_t n = 0;
    while (n < s.size() && s[n] == '*') ++n;
    return n > 0 && n < s.size() && s[n] == ' ' ? static_cast<int>(n) : 0;
}
bool private_heading(const std::string& low) {
    int h = heading(low);
    return low.find(":noexport:") != low.npos || low.find(":private:") != low.npos ||
           low.find(":post-it:") != low.npos || low.find(":postit:") != low.npos ||
           low.find(":studium_private:") != low.npos || (h && begins(text::trim(low.substr(h)), "comment "));
}
std::string block_end(const std::string& t) {
    if (begins(t, "#+begin_")) {
        auto end = t.find_first_of(" \t");
        return "#+end_" + t.substr(8, end == t.npos ? t.npos : end - 8);
    }
    if (t == "\\[") return "\\]";
    if (t == "$$") return "$$";
    if (begins(t, "\\begin{") && t.ends_with("}")) return "\\end" + t.substr(6);
    return {};
}
bool private_block(const std::string& t) {
    return begins(t, "#+begin_comment") || begins(t, "#+begin_studium_private") || begins(t, "#+begin_postit") ||
           begins(t, "#+begin_post-it") || begins(t, "#+begin_post_it");
}
// The value of an attribute of an SVG tag: name="value" or name='value'. The name must start the
// attribute, so "stroke-width" is not "width". Empty when absent.
std::string svg_attribute(std::string_view tag, std::string_view name) {
    for (size_t at = tag.find(name); at != std::string_view::npos; at = tag.find(name, at + 1)) {
        if (at == 0 || !markup::is_space(tag[at - 1])) continue;
        size_t i = at + name.size();
        while (i < tag.size() && markup::is_space(tag[i])) ++i;
        if (i >= tag.size() || tag[i] != '=') continue;
        ++i;
        while (i < tag.size() && markup::is_space(tag[i])) ++i;
        if (i >= tag.size() || (tag[i] != '"' && tag[i] != '\'')) continue;
        const size_t close = tag.find(tag[i], i + 1);
        if (close == std::string_view::npos) return {};
        return std::string(tag.substr(i + 1, close - i - 1));
    }
    return {};
}
void image_info(const std::string& full, Figure& f) {
    auto st = files::stat(full);
    if (!st || !st->regular) {
        f.missing = true;
        return;
    }
    f.bytes = st->size;
    auto s = files::read_head(full, 1024 * 1024);
    auto b = [&](size_t i) { return static_cast<unsigned char>(s[i]); };
    auto be16 = [&](size_t i) { return int(b(i)) * 256 + b(i + 1); };
    auto be32 = [&](size_t i) {
        return uint32_t(b(i)) * 16777216u + uint32_t(b(i + 1)) * 65536u + uint32_t(b(i + 2)) * 256u + b(i + 3);
    };
    auto ext = files::extension(full);
    if (ext == ".png") {
        f.format = "PNG";
        if (s.size() >= 24 && s.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0 && s.substr(12, 4) == "IHDR") {
            auto w = be32(16), h = be32(20);
            if (w <= INT_MAX && h <= INT_MAX) {
                f.width = int(w);
                f.height = int(h);
            }
        }
    } else if (ext == ".jpg" || ext == ".jpeg") {
        f.format = "JPEG";
        if (s.size() >= 2 && b(0) == 255 && b(1) == 216)
            for (size_t i = 2; i + 3 < s.size();) {
                if (b(i++) != 255) break;
                while (i < s.size() && b(i) == 255) ++i;
                if (i >= s.size()) break;
                int marker = b(i++);
                if (marker == 217 || marker == 218) break;
                if (marker == 1 || (marker >= 208 && marker <= 215)) continue;
                if (i + 2 > s.size()) break;
                int len = be16(i);
                if (len < 2 || i + size_t(len) > s.size()) break;
                if ((marker >= 192 && marker <= 195) || (marker >= 197 && marker <= 199) ||
                    (marker >= 201 && marker <= 203) || (marker >= 205 && marker <= 207)) {
                    if (len >= 7) {
                        f.height = be16(i + 3);
                        f.width = be16(i + 5);
                    }
                    break;
                }
                i += len;
            }
    } else if (ext == ".svg") {
        f.format = "SVG";
        auto start = s.find("<svg");
        auto end = start == s.npos ? s.npos : s.find('>', start);
        if (end != s.npos && end - start < 65536) {
            auto tag = s.substr(start, end - start);
            auto attr = [&](const char* name) {
                const std::string value = svg_attribute(tag, name);
                if (value.empty()) return 0;
                // A number, with an optional "px": width="640", height="480.5px".
                size_t end = 0;
                while (end < value.size() && markup::is_digit(value[end])) ++end;
                if (end == 0) return 0;
                if (end + 1 < value.size() && value[end] == '.' && markup::is_digit(value[end + 1])) {
                    ++end;
                    while (end < value.size() && markup::is_digit(value[end])) ++end;
                }
                if (value.substr(end) != "" && value.substr(end) != "px") return 0;
                const double n = std::strtod(value.c_str(), nullptr);
                return n > 0 && n < INT_MAX ? int(n + 0.5) : 0;
            };
            try {
                f.width = attr("width");
                f.height = attr("height");
                if (std::string box = svg_attribute(tag, "viewBox"); (!f.width || !f.height) && !box.empty()) {
                    double x, y, w, h;
                    std::replace(box.begin(), box.end(), ',', ' ');
                    if (std::sscanf(box.c_str(), "%lf %lf %lf %lf", &x, &y, &w, &h) == 4 && w > 0 && h > 0 &&
                        w < INT_MAX && h < INT_MAX) {
                        if (!f.width) f.width = int(w + 0.5);
                        if (!f.height) f.height = int(h + 0.5);
                    }
                }
            } catch (const std::exception&) {}
        }
    } else
        f.format = text::upper(ext.empty() ? "arquivo" : ext.substr(1));
}
// Org named footnotes, not inline literals or escaped brackets. Labels use the portable Org alphabet.
struct FootMark {
    size_t at, size;
    std::string label;
};
bool foot_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}
std::vector<FootMark> foot_marks(std::string_view content, bool* inline_note = nullptr) {
    std::vector<FootMark> out;
    char literal = 0;
    for (size_t i = 0; i < content.size();) {
        const char ch = content[i];
        if (ch == '\\' && i + 1 < content.size()) {
            i += 2;
            continue;
        }
        if (literal) {
            if (ch == literal || ch == '\n') literal = 0;
            ++i;
            continue;
        }
        if ((ch == '=' || ch == '~') &&
            (i == 0 || content[i - 1] == ' ' || content[i - 1] == '\n' || content[i - 1] == '(')) {
            const auto close = content.find(ch, i + 1);
            if (close != content.npos && close > i + 1 && content.substr(i, close - i).find('\n') == content.npos)
                literal = ch;
        }
        if (!literal && content.substr(i).starts_with("[[")) {
            const auto end = content.find("]]", i + 2);
            if (end != content.npos) {
                i = end + 2;
                continue;
            }
        }
        if (!literal && content.substr(i).starts_with("[fn:")) {
            size_t end = i + 4;
            while (end < content.size() && foot_char(content[end])) ++end;
            if (end < content.size() && content[end] == ':' && inline_note) *inline_note = true;
            if (end > i + 4 && end < content.size() && content[end] == ']') {
                out.push_back({i, end + 1 - i, std::string(content.substr(i + 4, end - i - 4))});
                i = end + 1;
                continue;
            }
        }
        ++i;
    }
    return out;
}
bool foot_definition(std::string_view line) {
    if (!line.starts_with("[fn:")) return false;
    size_t end = 4;
    while (end < line.size() && foot_char(line[end])) ++end;
    return end > 4 && end < line.size() && line[end] == ']';
}
bool foot_prose(Kind k) { return k == Kind::Text || k == Kind::Heading || k == Kind::Verse || k == Kind::Quote; }
struct Compiler {
    const Workspace& w;
    std::string project, root;
    Manuscript m;
    std::vector<std::string> stack;
    std::map<std::string, int> occurrences;
    size_t bytes = 0;
    void add(Kind kind, const std::string& path, int line, std::string content, Figure f = {}) {
        if (m.blocks.size() >= 10000) throw Error("Limite de blocos do manuscrito excedido.");
        Block b;
        b.kind = kind;
        b.origin = {path, line};
        b.content = std::move(content);
        b.figure = std::move(f);
        b.words = kind == Kind::Figure || kind == Kind::Error || kind == Kind::Rule ? 0 : int(count_words(b.content));
        b.rows = int(text::lines(b.content).size());
        if (kind == Kind::Table) {
            b.rows = 0;
            for (auto& row : text::lines(b.content)) {
                auto t = text::trim(row);
                if (t.find_first_not_of("|-+: ") == t.npos) continue;
                ++b.rows;
                b.cols = std::max(b.cols, int(std::count(t.begin(), t.end(), '|')) - 1);
            }
        }
        std::string base =
            path + ":" +
            fingerprint(b.content + b.figure.id + b.figure.path + b.figure.caption + b.figure.source +
                        std::to_string(b.figure.lines) + std::to_string(b.figure.bytes) + std::to_string(int(kind)));
        b.key = base + ":" + std::to_string(++occurrences[base]);
        m.words += b.words;
        if (kind == Kind::Verse) {
            bool open = false;
            for (const auto& line : text::lines(b.content)) {
                const auto t = text::trim(line);
                if (begins(t, "#+")) continue;  // the delimiters of the block
                if (t.empty()) {
                    open = false;
                    continue;
                }
                ++m.verses;
                if (!open) ++m.stanzas;
                open = true;
            }
        }
        if (kind == Kind::Rule) ++m.rules;
        if (kind == Kind::Error) m.error = true;
        if (kind == Kind::Figure) {
            b.figure.number = ++m.figures;
            if (b.figure.missing) m.error = true;
        }
        m.blocks.push_back(std::move(b));
    }
    void fail(const std::string& path, int line, const std::string& message) { add(Kind::Error, path, line, message); }
    // Managed Notae retains its existing reuse policy, including epistemic and archive checks.
    std::string checked_note(const std::string& path, const std::string& id) {
        for (const auto& n : notae::list(w, project))
            if (!n.legacy && (n.path == path || (!id.empty() && n.id == id))) {
                if (n.archived || n.missing || n.format != "org" ||
                    (n.epistemic != "confirmado" && n.epistemic != "nao-classificada") || n.type == "indice" ||
                    n.type == "decisao" || n.type == "post-it" || n.type == "tarefa" || n.type == "diario")
                    throw Error("Nota indisponível para reutilização: " + n.id + ".");
                return n.path;
            }
        if (!id.empty()) throw Error("Nota não encontrada: " + id + ".");
        return path;
    }
    void include(const std::string& path, const std::string& fragment = {}, int depth = 0) {
        if (depth > 16) throw Error("Profundidade máxima de transclusão excedida.");
        auto identity = path + "#" + fragment;
        if (std::find(stack.begin(), stack.end(), identity) != stack.end())
            throw Error("Transclusão circular: " + identity);
        auto full = files::safe(root, path);
        auto st = files::stat(full);
        if (st && st->regular && st->size <= files::kMaxText && files::extension(path) == ".csv" &&
            begins(path, "Investigatio/") && fragment.empty()) {
            bytes += st->size;
            if (bytes > 8 * files::kMaxText) throw Error("Limite de transclusões excedido.");
            add(Kind::Table, path, 1, csv::org(csv::parse(files::read(full))));
            return;
        }
        if (!st || !st->regular || st->size > files::kMaxText || files::extension(path) != ".org")
            throw Error("Documento Org ausente ou acima do limite: " + path);
        std::optional<notae::Note> note;
        if (depth && (begins(path, "Notae/") || begins(path, "Bibliotheca/"))) {
            checked_note(path, {});
            for (const auto& n : notae::list(w, project))
                if (!n.legacy && n.path == path) {
                    note = n;
                    break;
                }
            if (note && note->type == "citacao") {
                auto ref = bib::get(w, project, note->reference);
                if (ref.retired() || ref.legacy || ref.missing)
                    throw Error("Citação com referência indisponível: " + note->reference);
            }
        }
        bytes += st->size;
        if (bytes > 8 * files::kMaxText) throw Error("Limite de transclusões excedido.");
        auto ls = text::lines(files::read(full));
        size_t start = 0, end = ls.size();
        if (!fragment.empty()) {
            bool found = false;
            int level = 0;
            size_t anchor = 0;
            std::string literal;
            int private_level = 0;
            size_t current_heading = 0;
            int current_level = 0;
            for (size_t i = 0; i < ls.size(); ++i) {
                auto t = text::trim(ls[i]);
                auto low = text::fold(t);
                if (!literal.empty()) {
                    if (low == literal) literal.clear();
                    continue;
                }
                if (auto close = block_end(low); !close.empty()) {
                    literal = close;
                    continue;
                }
                int h = heading(ls[i]);
                if (h) {
                    current_heading = i;
                    current_level = h;
                    if (private_level && h <= private_level) private_level = 0;
                    if (private_heading(low)) private_level = h;
                }
                bool prop = begins(low, ":custom_id:") || begins(low, ":id:");
                bool match = ((begins(low, "#+name:") || begins(low, "#+label:") || begins(low, "#+id:")) &&
                              value(t) == fragment) ||
                             (prop && text::trim(t.substr(t.find(':', 1) + 1)) == fragment);
                if (match) {
                    if (private_level) throw Error("Fragmento pertence a uma região privada: " + fragment);
                    if (found) throw Error("Identificador ambíguo: " + fragment);
                    found = true;
                    anchor = prop && current_level ? current_heading : i;
                    level = prop ? current_level : 0;
                }
            }
            if (!found) throw Error("Identificador não encontrado: " + fragment);
            start = level ? anchor : anchor + 1;
            end = ls.size();
            if (!level) {
                // A named block may contain empty lines, source code, or formulas.
                while (start < ls.size() && text::trim(ls[start]).empty()) ++start;
                size_t first = start;
                while (first < ls.size() && (begins(text::fold(text::trim(ls[first])), "#+caption:") ||
                                             begins(text::fold(text::trim(ls[first])), "#+attr_studium:") ||
                                             begins(text::fold(text::trim(ls[first])), "#+label:")))
                    ++first;
                auto close = first < ls.size() ? block_end(text::fold(text::trim(ls[first]))) : std::string{};
                if (!close.empty()) {
                    end = ls.size();
                    for (size_t i = first + 1; i < ls.size(); ++i)
                        if (text::fold(text::trim(ls[i])) == close) {
                            end = i + 1;
                            break;
                        }
                } else
                    for (size_t i = first + 1; i < ls.size(); ++i) {
                        auto low = text::fold(text::trim(ls[i]));
                        if (heading(ls[i]) > 0 || begins(low, "#+name:") || begins(low, "#+label:") ||
                            begins(low, "#+id:") || low.empty()) {
                            end = i;
                            break;
                        }
                    }
            } else {
                std::string close;
                for (size_t i = start + 1; i < ls.size(); ++i) {
                    auto low = text::fold(text::trim(ls[i]));
                    if (!close.empty()) {
                        if (low == close) close.clear();
                        continue;
                    }
                    close = block_end(low);
                    if (!close.empty()) continue;
                    if (heading(ls[i]) > 0 && heading(ls[i]) <= level) {
                        end = i;
                        break;
                    }
                }
            }
        }
        stack.push_back(identity);
        struct Pop {
            std::vector<std::string>& stack;
            ~Pop() { stack.pop_back(); }
        } pop{stack};
        std::string para, hidden;
        int first = 1, private_depth = 0;
        bool verse = false;  // a poem: each paragraph is a stanza and keeps its lines
        Figure pending;
        auto flush = [&] {
            if (!para.empty()) {
                if (verse && !foot_definition(para))
                    add(Kind::Verse, path, first, "#+BEGIN_VERSE\n" + para + "\n#+END_VERSE");
                else
                    add(Kind::Text, path, first, std::move(para));
                para.clear();
            }
        };
        for (size_t i = start; i < end; ++i) {
            auto line = ls[i], t = text::trim(line), low = text::fold(t);
            int lineno = int(i + 1), h = heading(line);
            if (!hidden.empty()) {
                if (low == hidden) hidden.clear();
                continue;
            }
            if (private_depth) {
                if (!h || h > private_depth) continue;
                private_depth = 0;
            }
            if (h && private_heading(low)) {
                flush();
                private_depth = h;
                continue;
            }
            if (private_block(low) || low == ":properties:" || low == ":logbook:") {
                flush();
                hidden = low == ":properties:" || low == ":logbook:" ? ":end:" : block_end(low);
                continue;
            }
            if (t.empty()) {
                flush();
                continue;
            }
            if (begins(low, "#+title:")) {
                if (depth == 0) m.title = value(t);
                continue;
            }
            if (begins(low, "#+ordem:")) {
                if (depth == 0) m.order = integer(value(t));
                continue;
            }
            if (begins(low, "#+studium_formato:")) {
                const genres::Genre* g = genres::find(value(t));
                verse = g && g->verse;
                if (depth == 0) m.genre = g ? std::string(g->key) : "texto";
                continue;
            }
            if (begins(low, "#+studium_estado:")) {
                if (depth == 0)
                    m.state =
                        std::string(genres::state_key(genres::parse_state(value(t)).value_or(genres::State::Draft)));
                continue;
            }
            if (t.size() >= 5 && t.find_first_not_of('-') == std::string::npos) {  // Org horizontal rule
                flush();
                add(Kind::Rule, path, lineno, "-----");
                continue;
            }
            if (begins(low, "#+caption:")) {
                flush();
                pending.caption = value(t);
                continue;
            }
            if (begins(low, "#+label:")) {
                flush();
                pending.id = value(t);
                continue;
            }
            if (begins(low, "#+attr_studium:")) {
                auto args = text::words(value(t));
                for (size_t a = 0; a + 1 < args.size(); ++a) {
                    if (args[a] == ":caderno-linhas")
                        pending.lines = std::clamp(integer(args[++a], 10), 1, 1000);
                    else if (args[a] == ":fonte") {
                        pending.source = args[++a];
                        while (a + 1 < args.size() && !begins(args[a + 1], ":")) pending.source += " " + args[++a];
                    }
                }
                continue;
            }
            if (begins(low, "#+transcluir:") || (begins(t, "{{notae:") && t.ends_with("}}"))) {
                flush();
                try {
                    if (begins(t, "{{notae:")) {
                        auto id = t.substr(8, t.size() - 10);
                        include(checked_note({}, id), {}, depth + 1);
                    } else {
                        auto target = value(t);
                        auto hash = target.find('#');
                        auto file = resolve(root, path, target.substr(0, hash));
                        include(file, hash == target.npos ? "" : target.substr(hash + 1), depth + 1);
                    }
                } catch (const std::exception& e) {
                    fail(path, lineno, e.what());
                }
                continue;
            }
            if (begins(t, "[[file:") && t.ends_with("]]")) {
                auto link = t.substr(7, t.size() - 9);
                auto desc = link.find("][");
                if (desc != link.npos) link.resize(desc);
                auto ext = files::extension(link);
                if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".svg" || !pending.id.empty() ||
                    !pending.caption.empty()) {
                    flush();
                    try {
                        pending.path = resolve(root, path, link);
                        image_info(files::safe(root, pending.path), pending);
                        add(Kind::Figure, path, lineno, "", pending);
                    } catch (const std::exception& e) {
                        fail(path, lineno, e.what());
                    }
                    pending = {};
                    continue;
                }
            }
            if (begins(low, "#+begin_") || t == "\\[" || t == "$$" || (begins(t, "\\begin{") && t.ends_with("}"))) {
                flush();
                std::string terminator;
                Kind kind = Kind::Code;
                if (begins(low, "#+begin_")) {
                    auto name = low.substr(8, low.find(' ') == low.npos ? low.npos : low.find(' ') - 8);
                    terminator = "#+end_" + name;
                    if (name == "equation" || name == "latex" || name == "formula") kind = Kind::Formula;
                    if (name == "verse") kind = Kind::Verse;
                    if (name == "quote") kind = Kind::Quote;
                } else {
                    kind = Kind::Formula;
                    terminator = t == "\\[" ? "\\]" : t == "$$" ? "$$" : "\\end" + t.substr(6);
                }
                std::string data = line;
                bool closed = false;
                for (size_t j = i + 1; j < end; ++j) {
                    data += "\n" + ls[j];
                    i = j;
                    if (text::fold(text::trim(ls[j])) == terminator) {
                        closed = true;
                        break;
                    }
                }
                if (!closed)
                    fail(path, lineno, "Bloco sem fechamento.");
                else
                    add(kind, path, lineno, std::move(data));
                continue;
            }
            if (begins(t, "|")) {
                flush();
                std::string table = line;
                while (i + 1 < end && begins(text::trim(ls[i + 1]), "|")) table += "\n" + ls[++i];
                add(Kind::Table, path, lineno, std::move(table));
                continue;
            }
            if (begins(low, "#+") || begins(t, "# ") || t == "#" || begins(low, ":studium_")) continue;
            if (h) {
                flush();
                auto title = markup::strip_tags(text::trim(line.substr(h)));
                add(Kind::Heading, path, lineno, title);
                m.blocks.back().heading_level = h;
                continue;
            }
            // A named definition starts a new Org paragraph even without an empty separator.
            if (foot_definition(line)) flush();
            if (para.empty())
                first = lineno;
            else
                para += '\n';
            para += markup::strip_note_links(line, "org");
        }
        flush();
        if (!hidden.empty()) fail(path, int(end), "Região interna sem fechamento.");
        if (note && note->type == "citacao")
            add(Kind::Text, path, int(end ? end : 1),
                "[cite:@" + note->reference + (note->page.empty() ? "" : " " + note->page) + "]");
    }
};
std::string root(const Workspace& w, const std::string& p) { return w.project_path(p); }
std::string progress_file(const Workspace& w, const std::string& p) {
    return files::safe(root(w, p), ".studium/transcricao.json");
}
Json state(const Workspace& w, const std::string& p) {
    auto file = progress_file(w, p);
    const files::Loaded raw = files::load_for_change(file);
    if (raw.missing()) return Json::object();
    auto j = Json::parse(raw.bytes);
    if (!j.is_object()) throw Error("Estado de transcrição inválido.");
    return j;
}
void save(const Workspace& w, const std::string& p, const std::string& path, const Progress& pr) {
    auto file = progress_file(w, p);
    const files::Loaded before = files::load_for_change(file);
    auto j = before.missing() ? Json::object() : Json::parse(before.bytes);
    if (!j.is_object()) throw Error("Estado de transcrição inválido.");
    Json item = Json::object(), done = Json::array();
    for (const auto& d : pr.done) done.push(d);
    item.set("formato", pr.format).set("ancora", pr.anchor).set("indice", pr.index).set("concluidos", done);
    j.set(path, item);
    files::make_directories(files::parent(file));
    files::replace(file, j.dump() + "\n", before);
}
std::vector<const Piece*> flat(const std::vector<Page>& pages) {
    std::vector<const Piece*> v;
    for (auto& p : pages)
        for (auto& b : p) v.push_back(&b);
    return v;
}
std::string path_arg(const Arguments& a, bool principal = false) {
    auto p = a.word(0);
    if (!(principal && !p.empty() && p.front() == '@') && !manuscript_path(p))  // "@principal", "@artigo": a work
        throw Error("Informe uma seção Org em Scriptorium.");
    return p;
}
Result changed(std::string message) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    return r;
}
}  // namespace
bool manuscript_path(std::string_view p) {
    return begins(p, "Scriptorium/") && p.find('/', 12) == p.npos && files::extension(p) == ".org";
}
Manuscript compile(const Workspace& w, const std::string& p, const std::string& path) {
    const bool whole = !path.empty() && path.front() == '@';  // a work: "@principal", "@artigo"
    if (!whole && !manuscript_path(path)) throw Error("Seção inválida.");
    Compiler c{w, p, root(w, p), {}, {}, {}, 0};
    c.m.path = path;
    c.m.title = files::stem(path);
    c.m.citations = w.references(p);
    if (whole) {
        const Work final_work = work(w, p, path == "@principal" ? kMainWork : std::string_view(path).substr(1));
        for (auto& s : final_work.sections)
            if (s.included) {
                if (s.missing) {
                    c.fail(s.path, 1, "Seção ausente: " + s.path);
                    continue;
                }
                c.add(Kind::Heading, s.path, 1, s.title);
                c.m.blocks.back().heading_level = 1;
                const auto* genre = genres::find(s.genre);
                c.m.blocks.back().unnumbered =
                    genre && (genre->place == genres::Place::Opening || genre->place == genres::Place::Postscript);
                auto start = c.m.blocks.size();
                try {
                    c.include(s.path);
                } catch (const std::exception& e) {
                    c.fail(s.path, 1, e.what());
                }
                for (size_t i = start; i < c.m.blocks.size(); ++i)
                    if (c.m.blocks[i].kind == Kind::Heading) ++c.m.blocks[i].heading_level;
            }
        c.m.title = final_work.title;
        c.m.authors = final_work.authors;
        c.m.genre = "texto";  // each text declared its own; the composition has none
        c.m.state = "rascunho";
    } else
        try {
            c.include(path);
        } catch (const std::exception& e) {
            c.fail(path, 1, e.what());
        }
    std::set<std::string> ids;
    for (auto& b : c.m.blocks)
        if (b.kind == Kind::Figure && !b.figure.id.empty() && !ids.insert(b.figure.id).second) {
            c.m.error = true;
            b.figure.duplicate = true;
        }
    for (auto& b : c.m.blocks)
        if (b.kind == Kind::Text || b.kind == Kind::Heading)
            for (const std::string& id : markup::figure_references(b.content))
                if (!ids.count(id)) c.m.error = true;
    // Scoped labels avoid collisions when different sections use the same local name. No source is rewritten.
    struct Location {
        std::string path;
        int line;
    };
    std::map<std::string, Location> definitions, calls;
    // Scope by source file, not by its position in the work (reordering preserves the compiled label).
    auto label_for = [&](const Block& b, std::string_view label) {
        return whole ? "stu-" + fingerprint(b.origin.path) + "-" + std::string(label) : std::string(label);
    };
    std::vector<std::pair<Location, std::string>> errors;
    for (auto& b : c.m.blocks) {
        if (!foot_prose(b.kind)) continue;
        auto markers = foot_marks(b.content, &c.m.inline_footnotes);
        if (markers.empty()) continue;
        std::string rewritten;
        size_t pos = 0;
        for (const auto& marker : markers) {
            const auto id = label_for(b, marker.label);
            Location loc{b.origin.path,
                         b.origin.line + int(std::count(b.content.begin(), b.content.begin() + marker.at, '\n'))};
            const bool definition = b.kind == Kind::Text && marker.at == 0;
            if (definition) {
                if (!definitions.emplace(id, loc).second)
                    errors.push_back({loc, "Nota de rodapé duplicada: " + marker.label});
            } else {
                if (calls.emplace(id, loc).second)
                    c.m.footnotes.emplace(id, int(c.m.footnotes.size()) + 1);
                else
                    c.m.repeated_footnotes = true;
            }
            rewritten += b.content.substr(pos, marker.at - pos) + "[fn:" + id + "]";
            pos = marker.at + marker.size;
        }
        rewritten += b.content.substr(pos);
        b.content = std::move(rewritten);
    }
    for (const auto& [id, loc] : calls)
        if (!definitions.count(id)) errors.push_back({loc, "Nota de rodapé sem definição: " + id});
    for (const auto& [id, loc] : definitions)
        if (!calls.count(id)) errors.push_back({loc, "Nota de rodapé sem chamada: " + id});
    if (c.m.inline_footnotes && (!calls.empty() || !definitions.empty()))
        c.fail(path, 1, "Rodapés inline e nomeados no mesmo documento: use definições nomeadas separadas.");
    for (const auto& [loc, message] : errors) c.fail(loc.path, loc.line, message);
    return std::move(c.m);
}
bool public_note_excerpt(const Workspace& w, const std::string& p, const std::string& path, std::string_view snippet) {
    Compiler c{w, p, root(w, p), {}, {}, {}, 0};
    c.include(path, {}, 1);
    if (c.m.error) return false;
    for (const auto& block : c.m.blocks)
        if (block.origin.path == path && block.kind == Kind::Text && block.content.find(snippet) != block.content.npos)
            return true;
    return false;
}
std::string display_footnotes(const Manuscript& m, std::string_view content) {
    std::string out;
    size_t pos = 0;
    for (const auto& mark : foot_marks(content)) {
        out += content.substr(pos, mark.at - pos);
        const auto it = m.footnotes.find(mark.label);
        out += it == m.footnotes.end() ? std::string(content.substr(mark.at, mark.size))
                                       : "[" + std::to_string(it->second) + "]";
        pos = mark.at + mark.size;
    }
    out += content.substr(pos);
    return out;
}
namespace {
// Where a new text goes when no position is given: an abstract after the texts that open the work, a conclusion
// at the end, anything else before the first text that closes it.
int position_by_form(const std::vector<Manuscript>& docs, const genres::Genre& genre) {
    const auto place = [](const Manuscript& m) {
        const genres::Genre* g = genres::find(m.genre);
        return g ? g->place : genres::Place::Body;
    };
    size_t at = 0;
    while (at < docs.size() && place(docs[at]) <= genre.place) ++at;
    return int(at) + 1;
}
}  // namespace
std::vector<Manuscript> list(const Workspace& w, const std::string& p) {
    std::vector<Manuscript> v;
    for (auto& e : files::list(files::safe(root(w, p), "Scriptorium")))
        if (e.regular && !e.link && files::extension(e.name) == ".org")
            v.push_back(compile(w, p, "Scriptorium/" + e.name));
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) {
        int x = a.order > 0 ? a.order : INT_MAX, y = b.order > 0 ? b.order : INT_MAX;
        return x != y ? x < y : a.path < b.path;
    });
    return v;
}
Format format(const Workspace& w, const std::string& p, std::string name) {
    if (name.empty()) name = w.setting("caderno", "");
    Json j;
    auto cfg = files::safe(root(w, p), ".studium/config");
    if (files::is_file(cfg)) {
        auto s = files::read(cfg);
        try {
            j = Json::parse(s);
        } catch (const std::exception&) {
            for (auto& line : text::lines(s)) {
                auto eq = line.find('=');
                if (eq != line.npos) j.set(text::trim(line.substr(0, eq)), text::trim(line.substr(eq + 1)));
            }
        }
    }
    if (name.empty()) name = j.str("caderno", "A4");
    if (name != "A4" && name != "B5") throw Error("Caderno: use A4 ou B5.");
    int default_words = name == "A4" ? 420 : 280, default_lines = name == "A4" ? 35 : 24;
    auto val = [&](const std::string& key, int fallback) {
        return int(std::clamp(j.num(key, integer(j.str(key), fallback)), 1LL, 10000LL));
    };
    return {name, val(name + "_palavras", default_words), val(name + "_linhas", default_lines)};
}
std::vector<Page> paginate(const Manuscript& m, const Format& f) {
    std::vector<Page> pages;
    int used = 0;
    auto push = [&](Piece piece) {
        if (pages.empty() || used + piece.weight > f.words) {
            pages.emplace_back();
            used = 0;
        }
        used += piece.weight;
        pages.back().push_back(std::move(piece));
    };
    for (size_t i = 0; i < m.blocks.size(); ++i) {
        const auto& b = m.blocks[i];
        int weight = std::max(1, b.words);
        auto line_weight = [&](int n) { return int((static_cast<long long>(n) * f.words + f.lines - 1) / f.lines); };
        if (b.kind == Kind::Figure)
            weight = line_weight(b.figure.lines);
        else if (b.kind == Kind::Table || b.kind == Kind::Code || b.kind == Kind::Formula || b.kind == Kind::Verse)
            weight = std::max(weight, line_weight(int(text::lines(b.content).size())));
        int part = 0;
        auto piece = [&](std::string text, int n, int line) {
            const auto key = b.key + ":" + std::to_string(part) + ":" + fingerprint(text);
            push({i, part++, std::move(text), key, n, {b.origin.path, line}});
        };
        if (weight <= f.words) {
            piece(b.content, weight, b.origin.line);
            continue;
        }
        if (b.kind == Kind::Figure) {
            for (int left = weight; left > 0; left -= f.words) piece("", std::min(left, f.words), b.origin.line);
            continue;
        }
        // Divide only a block that exceeds an entire leaf. Preserve the source line of every fragment.
        const bool literal =
            b.kind == Kind::Table || b.kind == Kind::Code || b.kind == Kind::Formula || b.kind == Kind::Verse;
        auto lines = text::lines(b.content);
        std::string chunk;
        int n = 0, first = 0;
        auto flush = [&] {
            if (!chunk.empty()) {
                piece(std::move(chunk), std::max(1, n), b.origin.line + first);
                chunk.clear();
                n = 0;
            }
        };
        for (size_t j = 0; j < lines.size(); ++j) {
            int cost = std::max(1, int(count_words(lines[j])));
            if (literal) cost = std::max(cost, line_weight(1));
            if (cost > f.words) {
                flush();
                const auto& line = lines[j];
                size_t start = 0;
                int words = 0;
                bool inword = false;
                for (size_t pos = 0; pos < line.size();) {
                    size_t at = pos;
                    auto ch = text::decode(line, pos);
                    bool space = ch == ' ' || ch == '\t';
                    if (!space && !inword) {
                        if (words == f.words) {
                            piece(line.substr(start, at - start), f.words, b.origin.line + int(j));
                            start = at;
                            words = 0;
                        }
                        ++words;
                    }
                    inword = !space;
                }
                if (start < line.size()) piece(line.substr(start), std::max(1, words), b.origin.line + int(j));
                continue;
            }
            if (n + cost > f.words) flush();
            if (chunk.empty())
                first = int(j);
            else
                chunk += '\n';
            chunk += lines[j];
            n += cost;
        }
        flush();
    }
    return pages;
}
Progress progress(const Workspace& w, const std::string& p, const std::string& path) {
    Progress pr;
    pr.format = format(w, p).name;
    auto j = state(w, p);
    if (auto* i = j.find(path)) {
        pr.format = i->str("formato", pr.format);
        pr.anchor = i->str("ancora");
        pr.index = int(std::clamp(i->num("indice"), 0LL, 100000LL));
        if (auto* d = i->find("concluidos"))
            for (auto& item : d->items()) pr.done.insert(item.text());
    }
    return pr;
}
int locate(const std::vector<Page>& pages, const Progress& pr) {
    auto v = flat(pages);
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i]->key == pr.anchor) return int(i);
    return std::clamp(pr.index, 0, std::max(0, int(v.size()) - 1));
}
std::string figure_number(int n) {
    std::string s = std::to_string(n);
    return s.size() < 2 ? "0" + s : s;
}
std::string citation(const Manuscript& m, std::string_view key) {
    for (auto& r : m.citations)
        if (r.key == key) {
            auto author = r.author;
            auto andpos = author.find(" and ");
            if (andpos != author.npos) author.resize(andpos);
            auto comma = author.find(',');
            if (comma != author.npos)
                author.resize(comma);
            else {
                auto pos = author.find_last_of(' ');
                if (pos != author.npos) author = author.substr(pos + 1);
            }
            return text::upper(author.empty() ? r.key : author) + ", " + (r.year.empty() ? "s.d." : r.year);
        }
    if (!key.empty() && (key.back() == '.' || key.back() == ':')) {
        auto base = citation(m, key.substr(0, key.size() - 1));
        return base + std::string(1, key.back());
    }
    return "@" + std::string(key);
}
std::string section_path(std::string_view title, std::string_view id) {
    auto slug = text::slug(id.empty() ? title : id);
    return "Scriptorium/" + slug + ".org";
}
std::vector<Command> commands() {
    const std::vector<Option> config = {
        {"caderno", "", "<A4|B5>", "formato de caderno"},
        {"origem", "", "<arquivo>", "arquivo de origem"},
        {"linha", "", "<n>", "linha de origem"},
        {"bloco", "", "<n>", "bloco compilado"},
        {"acao", "", "<ação>", "avancar, recuar, concluir, anterior, seguinte ou alternar"}};
    return {
        {"scriptorium listar",
         "",
         "",
         "Lista seções do manuscrito",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             Result r;
             r.heads = {"Arquivo", "Título", "Palavras", "Figuras", "A4", "B5"};
             auto p = c.need_project();
             for (auto& m : list(c.workspace, p))
                 r.rows.push_back({m.path, m.title, std::to_string(m.words), std::to_string(m.figures),
                                   std::to_string(paginate(m, format(c.workspace, p, "A4")).size()),
                                   std::to_string(paginate(m, format(c.workspace, p, "B5")).size())});
             return r;
         }},
        {"scriptorium nova",
         "",
         "<título>",
         "Cria uma seção Org",
         {{"id", "", "<id>", "identificador"},
          {"posicao", "", "<n>", "ordem da seção"},
          {"formato", "", "<formato>", "texto, capitulo, secao, diario, ensaio, conto, poema, resumo, conclusao"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), title = single_line(a.word(0), "Título"),
                  path = section_path(title, a.get("id"));
             const genres::Genre* genre = genres::find(a.get("formato", "texto"));
             if (!genre) throw Error("Formato desconhecido: " + a.get("formato") + ". Consulte: scriptorium formatos");
             if (files::stem(path).empty() || path == "Scriptorium/.org") throw Error("Identificador inválido.");
             auto order = integer(a.get("posicao", "0"), -1);
             if (order < 0) throw Error("Posição: informe um inteiro não negativo.");
             auto dir = files::safe(root(c.workspace, p), "Scriptorium");
             files::make_directories(dir);
             auto docs = list(c.workspace, p);
             if (order > int(docs.size()) + 1) throw Error("Posição fora da estrutura.");
             if (!order) order = position_by_form(docs, *genre);
             auto target = files::safe(root(c.workspace, p), path);
             if (files::exists(target)) throw Error("Já existe uma seção com esse identificador.");
             std::vector<std::pair<std::string, std::string>> updates;
             for (size_t i = 0; i < docs.size(); ++i) {
                 int rank = int(i) + 1 + (int(i) + 1 >= order ? 1 : 0);
                 if (docs[i].order == rank) continue;
                 auto full = files::safe(root(c.workspace, p), docs[i].path);
                 auto st = files::stat(full);
                 if (!st || st->size > files::kMaxText)
                     throw Error("Seção existente não pode ser reordenada: " + docs[i].path);
                 auto raw = files::read(full);
                 auto ls = text::lines(raw);
                 bool found = false;
                 std::string out;
                 for (auto& l : ls) {
                     if (!found && begins(text::fold(text::trim(l)), "#+ordem:")) {
                         l = "#+ORDEM: " + std::to_string(rank);
                         found = true;
                     }
                     out += l + "\n";
                 }
                 if (!found) out = "#+ORDEM: " + std::to_string(rank) + "\n" + raw;
                 updates.emplace_back(docs[i].path, std::move(out));
             }
             std::string head = "#+TITLE: " + title + "\n#+ORDEM: " + std::to_string(order) + "\n";
             if (genre->key != "texto") head += "#+STUDIUM_FORMATO: " + std::string(genre->key) + "\n";
             files::write_new(target, head + "\n" + genres::skeleton(*genre, c.workspace.project(p).nature));
             std::vector<std::string> paths{path};
             for (auto& [file, content] : updates) {
                 files::write_atomic(files::safe(root(c.workspace, p), file), content);
                 paths.push_back(file);
             }
             record_change(c, "Scriptorium: nova seção, " + title, paths);
             auto r = changed("Seção criada: " + path);
             r.open = p + "/manuscrito/" + path;
             return r;
         }},
        {"scriptorium formatos",
         "",
         "",
         "Lista os formatos de texto e como cada um se escreve",
         {},
         Scope::Everywhere,
         [](Context&, const Arguments&) {
             Result r;
             r.heads = {"Formato", "Nome", "Convenção"};
             r.json = Json::array();
             for (const genres::Genre& g : genres::all()) {
                 r.rows.push_back({std::string(g.key), std::string(g.label), std::string(g.help)});
                 r.json.push(Json::object()
                                 .set("formato", std::string(g.key))
                                 .set("nome", std::string(g.label))
                                 .set("convencao", std::string(g.help)));
             }
             return r;
         }},
        {"scriptorium formato",
         "",
         "<arquivo> <formato>",
         "Declara o formato de um texto: capítulo, poema, resumo",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a);
             const genres::Genre* g = genres::find(a.rest(1));
             if (!g) throw Error("Formato desconhecido: " + a.rest(1) + ". Consulte: scriptorium formatos");
             auto full = files::safe(root(c.workspace, p), path);
             const files::Loaded before = files::load_for_change(full);
             if (before.missing()) throw Error("Arquivo ausente: " + path);
             const std::string& raw = before.bytes;
             const std::string next =
                 genres::set_keyword(raw, "STUDIUM_FORMATO", g->key == "texto" ? "" : std::string(g->key));
             if (next == raw) return changed(files::name(path) + " já é " + text::fold(g->label) + ".");
             files::replace(full, next, before);
             record_change(c, "Scriptorium: formato de " + files::name(path), {path});
             return changed(files::name(path) + ": " + text::fold(g->label) + ".");
         }},
        {"scriptorium estado",
         "",
         "<arquivo> <estado>",
         "Marca um texto como em redação, em revisão ou pronto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a);
             const auto state = genres::parse_state(a.rest(1));
             if (!state) throw Error("Estado: rascunho, revisao ou pronto.");
             auto full = files::safe(root(c.workspace, p), path);
             const files::Loaded before = files::load_for_change(full);
             if (before.missing()) throw Error("Arquivo ausente: " + path);
             const std::string& raw = before.bytes;
             const std::string next = genres::set_keyword(
                 raw, "STUDIUM_ESTADO", *state == genres::State::Draft ? "" : std::string(genres::state_key(*state)));
             const std::string label(genres::state_label(*state));
             if (next == raw) return changed(files::name(path) + " já está " + label + ".");
             files::replace(full, next, before);
             record_change(c, "Scriptorium: " + files::name(path) + " " + label, {path});
             return changed(files::name(path) + ": " + label + ".");
         }},
        {"scriptorium remover",
         "",
         "<arquivo>",
         "Retira uma seção sem excluir seu conteúdo",
         {{"confirmar", "", "", "confirma retirada"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             if (!a.has("confirmar")) throw Error("Confirme com --confirmar.");
             auto p = c.need_project(), path = path_arg(a), base = root(c.workspace, p);
             auto from = files::safe(base, path), dest = "Scriptorium/Retiradas/" + files::name(path),
                  to = files::safe(base, dest);
             if (!files::is_file(from) || files::exists(to)) throw Error("Seção ausente ou retirada já existente.");
             files::make_directories(files::parent(to));
             files::rename(from, to);
             espaco::drop_companions(from);  // the editor's copies of the section go with it
             record_change(c, "Scriptorium: retirar " + files::name(path), {path, dest});
             return changed("Seção retirada. Use scriptorium restaurar para recuperar.");
         }},
        {"scriptorium restaurar",
         "",
         "<arquivo>",
         "Recupera seção retirada",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a), base = root(c.workspace, p),
                  src = "Scriptorium/Retiradas/" + files::name(path);
             auto from = files::safe(base, src), to = files::safe(base, path);
             if (!files::is_file(from) || files::exists(to))
                 throw Error("Seção retirada ausente ou nome já existente.");
             files::rename(from, to);
             record_change(c, "Scriptorium: restaurar " + files::name(path), {src, path});
             return changed("Seção restaurada.");
         }},
        {"scriptorium versao",
         "",
         "<arquivo>",
         "Registra versão da seção",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a);
             c.workspace.document_path(p, path);
             History h(root(c.workspace, p));
             if (!h.active()) throw Error("Projeto sem histórico. Execute versao inicia.");
             auto id = h.record("Scriptorium: versão de " + files::name(path), c.workspace.setting("author"), {path});
             return changed(id.empty() ? "Nenhuma alteração a registrar." : "Versão registrada: " + id);
         }},
        {"scriptorium ler",
         "",
         "<arquivo>",
         "Abre o leitor compilado",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.open = c.need_project() + "/manuscrito/" + path_arg(a, true);
             return r;
         }},
        {"scriptorium transcricao", "", "<arquivo>", "Abre ou posiciona uma sessão de transcrição", config,
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a, true);
             if (path.front() != '@') c.workspace.document_path(p, path);
             auto m = compile(c.workspace, p, path);
             auto pr = progress(c.workspace, p, path);
             auto old = paginate(m, format(c.workspace, p, pr.format));
             auto oldflat = flat(old);
             int idx = locate(old, pr);
             size_t block = oldflat.empty() ? 0 : oldflat[idx]->block;
             int line = oldflat.empty() ? 1 : oldflat[idx]->origin.line;
             if (a.has("caderno")) pr.format = format(c.workspace, p, a.get("caderno")).name;
             auto action = a.get("acao");
             if (action == "alternar") pr.format = pr.format == "A4" ? "B5" : "A4";
             auto pages = paginate(m, format(c.workspace, p, pr.format));
             auto v = flat(pages);
             idx = locate(pages, pr);
             if (action == "alternar" || a.has("caderno")) {
                 for (size_t i = 0; i < v.size(); ++i)
                     if (v[i]->block == block && v[i]->origin.line <= line) {
                         idx = int(i);
                         if (v[i]->origin.line == line) break;
                     }
             }
             if (a.has("bloco")) {
                 auto requested = integer(a.get("bloco"), -1);
                 for (size_t i = 0; i < v.size(); ++i)
                     if (int(v[i]->block) == requested) {
                         idx = int(i);
                         break;
                     }
             }
             if (a.has("linha")) {
                 int target = integer(a.get("linha"), 1);
                 auto origin = a.get("origem", path);
                 for (size_t i = 0; i < v.size(); ++i)
                     if (v[i]->origin.path == origin && v[i]->origin.line <= target) idx = int(i);
             }
             if (!v.empty()) {
                 int page = 0, begin = 0;
                 while (page + 1 < int(pages.size()) && idx >= begin + int(pages[page].size()))
                     begin += int(pages[page++].size());
                 if (action == "avancar") {
                     pr.done.insert(v[idx]->key);
                     idx = std::min(idx + 1, int(v.size()) - 1);
                 } else if (action == "recuar")
                     idx = std::max(0, idx - 1);
                 else if (action == "concluir") {
                     for (auto& b : pages[page]) pr.done.insert(b.key);
                     idx = std::min(begin + int(pages[page].size()), int(v.size()) - 1);
                 } else if (action == "anterior") {
                     if (page > 0) idx = begin - int(pages[page - 1].size());
                 } else if (action == "seguinte") {
                     if (page + 1 < int(pages.size())) idx = begin + int(pages[page].size());
                 } else if (!action.empty() && action != "alternar" && action != "posicionar")
                     throw Error("Ação de transcrição inválida.");
                 pr.anchor = v[idx]->key;
                 pr.index = idx;
             }
             if (!action.empty() || a.has("caderno") || a.has("bloco") || a.has("linha")) {
                 save(c.workspace, p, path, pr);
                 if (action == "concluir")
                     record_change(c, "Scriptorium: folha concluída", {".studium/transcricao.json"});
             }
             Result r;
             r.changed = !action.empty() || a.has("caderno") || a.has("bloco") || a.has("linha");
             if (action.empty()) r.open = p + "/transcricao/" + path;
             return r;
         }},
        {"scriptorium figura",
         "",
         "<arquivo> <número>",
         "Abre figura no visualizador externo",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             auto m = compile(c.workspace, p, path_arg(a, true));
             int n = integer(a.word(1));
             for (auto& b : m.blocks)
                 if (b.kind == Kind::Figure && b.figure.number == n) {
                     if (b.figure.missing) throw Error("Arquivo ausente: " + b.figure.path);
                     Result r;
                     r.view = files::safe(root(c.workspace, p), b.figure.path);
                     r.view_background = true;
                     return r;
                 }
             throw Error("Figura não encontrada.");
         }},
        {"scriptorium exportar",
         "",
         "<arquivo>",
         "Exporta compilação Org sem metadados internos",
         {{"confirmar", "", "", "confirma sobrescrita"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = path_arg(a);
             auto m = compile(c.workspace, p, path);
             if (m.error) throw Error("Resolva os erros de compilação antes de exportar.");
             auto dest = "Scriptorium/Exportacoes/" + files::name(path);
             auto base = root(c.workspace, p);
             std::string out = "#+TITLE: " + m.title + "\n\n";
             for (auto& b : m.blocks) {
                 if (b.kind == Kind::Figure) {
                     auto& f = b.figure;
                     out += "#+CAPTION: " + f.caption + "\n#+LABEL: " + f.id + "\n#+ATTR_STUDIUM: :caderno-linhas " +
                            std::to_string(f.lines) + " :fonte " + f.source + "\n[[file:" +
                            files::relative(files::safe(base, "Scriptorium/Exportacoes"), files::safe(base, f.path)) +
                            "]]\n\n";
                 } else
                     out += (b.kind == Kind::Heading ? text::repeat("*", std::max(1, b.heading_level)) + " " : "") +
                            b.content + "\n\n";
             }
             auto target = files::safe(base, dest);
             if (files::exists(target) && !a.has("confirmar"))
                 throw Error("Exportação já existe. Use --confirmar para sobrescrever.");
             files::make_directories(files::parent(target));
             files::write_atomic(target, out);
             record_change(c, "Scriptorium: exportar " + files::name(path), {dest});
             return changed("Exportação: " + dest);
         }}};
}
}  // namespace studium::scriptorium
