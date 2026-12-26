#include "core/scriptorium.hpp"

#include "core/espaco.hpp"
#include "core/markup.hpp"
#include "base/diff.hpp"
#include "base/files.hpp"
#include "base/csv.hpp"
#include "base/sha256.hpp"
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
#include <sys/stat.h>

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
    const auto title = h ? text::trim(low.substr(h)) : std::string();
    return low.find(":noexport:") != low.npos || low.find(":private:") != low.npos ||
           low.find(":post-it:") != low.npos || low.find(":postit:") != low.npos ||
           low.find(":studium_private:") != low.npos || (h && (title == "comment" || begins(title, "comment ")));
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
    std::string section_title;               // of the heading above, for the index
    std::vector<std::string> pending_index;  // marks waiting for the block below them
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
        b.index_marks = std::move(pending_index);
        pending_index.clear();
        m.blocks.push_back(std::move(b));
    }
    void fail(const std::string& path, int line, const std::string& message) { add(Kind::Error, path, line, message); }
    // The #+LABEL and #+CAPTION written above a table, a formula or a code become the object's (SCR-001).
    void take_object(Figure& pending) {
        if (pending.id.empty() && pending.caption.empty()) return;
        m.blocks.back().label = pending.id;
        m.blocks.back().caption = pending.caption;
        pending = {};
    }
    // Managed Notae retains its existing reuse policy, including epistemic and archive checks.
    // A version pinned in a text is judged by the state its text had when it was preserved (`state`).
    std::string checked_note(const std::string& path, const std::string& id, const std::string* state = nullptr) {
        for (const auto& n : notae::list(w, project))
            if (!n.legacy && (n.path == path || (!id.empty() && n.id == id))) {
                const std::string& epistemic = state && !state->empty() ? *state : n.epistemic;
                if (n.archived || n.missing || n.format != "org" ||
                    (epistemic != "confirmado" && epistemic != "nao-classificada") || n.type == "indice" ||
                    n.type == "decisao" || n.type == "post-it" || n.type == "tarefa" || n.type == "diario")
                    throw Error("Nota indisponível para reutilização: " + n.id + ".");
                return n.path;
            }
        if (!id.empty()) throw Error("Nota não encontrada: " + id + ".");
        return path;
    }
    // A note pinned to one of its versions (SCR-005): the copy in Notae/Versoes, as it was preserved, and what is
    // newer now. Never the current text in its place.
    std::string pinned_note(const std::string& id, const std::string& version, Transclusion& x) {
        for (const auto& n : notae::list(w, project))
            if (!n.legacy && n.id == id) {
                x.epistemic = n.epistemic;
                const Json* list = n.data.find("snapshots");
                const Json* chosen = nullptr;
                std::string last;
                if (list && list->kind() == Json::Kind::Array)
                    for (const Json& v : list->items()) {
                        if (v.str("id") == version) chosen = &v;
                        last = v.str("id");
                    }
                const std::string copy = "Notae/Versoes/" + id + "/" + version + files::extension(n.path);
                if (chosen && !chosen->str("epistemic").empty()) x.epistemic = chosen->str("epistemic");
                if (!chosen || chosen->str("path") != copy)
                    throw Error("Versão " + version + " de " + id + " não existe: scriptorium transclusao atualiza.");
                const files::Loaded bytes = files::load(files::safe(root, copy), files::kMaxText);
                if (!bytes.ok() || sha256(bytes.bytes) != chosen->str("sha256"))
                    throw Error("A versão " + version + " de " + id + " foi alterada fora do Studium.");
                if (last != version)
                    x.newer = last;
                else if (const files::Loaded now = files::load(files::safe(root, n.path), files::kMaxText);
                         !now.ok() || sha256(now.bytes) != chosen->str("sha256"))
                    x.newer = "atual";
                return copy;
            }
        throw Error("Nota não encontrada: " + id + ".");
    }
    // A file pinned to a copy (SCR-005): Scriptorium/Fixadas/<12 dígitos do SHA-256>, and whether it changed since.
    std::string pinned_file(const std::string& path, const std::string& pin, Transclusion& x) {
        bool hex = pin.size() == 12;
        for (char ch : pin) hex = hex && ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'));
        if (!hex) throw Error("Fixação inválida: " + pin + ". Use scriptorium transclusao fixa.");
        const std::string copy = std::string(kPinned) + "/" + pin + files::extension(path);
        const files::Loaded bytes = files::load(files::safe(root, copy), files::kMaxText);
        if (!bytes.ok() || sha256(bytes.bytes).substr(0, 12) != pin)
            throw Error("A cópia fixada " + copy + " falta ou foi alterada.");
        const files::Loaded now = files::load(files::safe(root, path), files::kMaxText);
        if (!now.ok() || sha256(now.bytes).substr(0, 12) != pin)
            x.newer = now.ok() ? sha256(now.bytes).substr(0, 12) : "ausente";
        return copy;
    }
    void include(const std::string& path, const std::string& fragment = {}, int depth = 0,
                 const std::string& read_from = {}, bool editorial = false) {
        if (depth > 16) throw Error("Profundidade máxima de transclusão excedida.");
        auto identity = path + "#" + fragment;
        if (std::find(stack.begin(), stack.end(), identity) != stack.end())
            throw Error("Transclusão circular: " + identity);
        auto full = files::safe(root, read_from.empty() ? path : read_from);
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
            if (read_from.empty()) checked_note(path, {});  // a pinned version was judged by its own state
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
        const auto raw = files::read(full);
        auto ls = text::lines(raw);
        std::string header_block;
        for (size_t i = 0; i < ls.size(); ++i) {
            const auto low = text::fold(text::trim(ls[i]));
            if (!header_block.empty()) {
                if (low == header_block) header_block.clear();
                continue;
            }
            if (heading(low)) break;
            if (const auto close = block_end(low); !close.empty()) {
                header_block = close;
                continue;
            }
            if (begins(low, "#+filetags:") && private_heading(low)) {
                fail(path, int(i + 1), "Documento marcado como privado; retire sua chamada da obra.");
                return;
            }
        }
        size_t start = 0, end = ls.size();
        if (editorial) {
            const auto f = find_fragment(raw, fragment);
            if (!f.problem.empty()) throw Error(f.problem + " " + fragment);
            start = size_t(f.body - 1);
            end = size_t(f.end - 1);
            if (depth == 0 && m.path == path + "::#" + fragment) {
                m.title = f.title;
                const auto header = genres::read_header(raw);
                m.state = std::string(genres::state_key(genres::state_of(header)));
                add(Kind::Heading, path, f.line, f.title);
                m.blocks.back().heading_level = 1;
            }
        } else if (!fragment.empty()) {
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
                if (!h || h > private_depth) {
                    if (auto close = block_end(low); !close.empty()) hidden = close;
                    if (low == ":properties:" || low == ":logbook:") hidden = ":end:";
                    continue;
                }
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
                if (depth == 0 && !editorial) m.title = value(t);
                continue;
            }
            if (begins(low, "#+ordem:")) {
                if (depth == 0 && !editorial) m.order = integer(value(t));
                continue;
            }
            if (begins(low, "#+studium_formato:")) {
                const genres::Genre* g = genres::find(value(t));
                verse = g && g->verse;
                if (depth == 0 && !editorial) m.genre = g ? std::string(g->key) : "texto";
                continue;
            }
            if (begins(low, "#+studium_estado:")) {
                if (depth == 0 && !editorial)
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
            if (begins(low, "#+index:")) {  // a mark of the index (SCR-002): where it is, never text
                if (m.index.size() < 20000 && !value(t).empty()) {
                    m.index.push_back({value(t), section_title, {path, lineno}});
                    pending_index.push_back(value(t));
                }
                continue;
            }
            if (begins(low, "#+pendente:")) {  // never part of the text; the audit lists it (SCR-004)
                if (m.pending.size() < 10000) m.pending.push_back({path, lineno, value(t)});
                continue;
            }
            if (begins(low, "#+transcluir:") || (begins(t, "{{notae:") && t.ends_with("}}"))) {
                flush();
                const size_t index = m.transclusions.size();
                if (index < 10000) m.transclusions.push_back({path, lineno, {}, {}, {}, {}, {}, {}, {}});
                Transclusion x{path, lineno, {}, {}, {}, {}, {}, {}, {}};
                try {
                    if (begins(t, "{{notae:")) {
                        const Call call = parse_call(t);
                        x.note = call.target;
                        x.version = call.pin;
                        if (!call.pin.empty()) {
                            const std::string copy = pinned_note(call.target, call.pin, x);
                            x.target = checked_note({}, call.target, &x.epistemic);
                            include(x.target, {}, depth + 1, copy);
                        } else {
                            x.target = checked_note({}, call.target);
                            for (const auto& n : notae::list(w, project))
                                if (!n.legacy && n.id == call.target) x.epistemic = n.epistemic;
                            include(x.target, {}, depth + 1);
                        }
                    } else {
                        const Call call = parse_call(t);
                        auto hash = call.target.find('#');
                        x.target = resolve(root, path, call.target.substr(0, hash));
                        x.fragment = hash == std::string::npos ? "" : call.target.substr(hash + 1);
                        x.version = call.pin;
                        if (!call.pin.empty())
                            include(x.target, x.fragment, depth + 1, pinned_file(x.target, call.pin, x));
                        else
                            include(x.target, x.fragment, depth + 1);
                        if (begins(x.target, "Notae/"))
                            for (const auto& n : notae::list(w, project))
                                if (!n.legacy && n.path == x.target) x.note = n.id, x.epistemic = n.epistemic;
                    }
                } catch (const std::exception& e) {
                    x.problem = e.what();
                    fail(path, lineno, e.what());
                }
                if (index < m.transclusions.size()) m.transclusions[index] = std::move(x);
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
                if (!closed) {
                    fail(path, lineno, "Bloco sem fechamento.");
                } else {
                    add(kind, path, lineno, std::move(data));
                    if (kind == Kind::Formula || kind == Kind::Code) take_object(pending);
                }
                continue;
            }
            if (begins(t, "|")) {
                flush();
                std::string table = line;
                while (i + 1 < end && begins(text::trim(ls[i + 1]), "|")) table += "\n" + ls[++i];
                add(Kind::Table, path, lineno, std::move(table));
                take_object(pending);
                continue;
            }
            if (begins(low, "#+filetags:") && private_heading(low)) {
                flush();
                fail(path, lineno, "Documento marcado como privado; retire sua chamada da obra.");
                break;
            }
            if (begins(low, "#+include:") || begins(low, "#+setupfile:") || begins(low, "#+latex_header:") ||
                begins(low, "#+html_head:") || begins(low, "#+call:") || begins(low, "#+bind:")) {
                flush();
                fail(path, lineno, "Diretiva de inclusão de outro arquivo ou execução externa: revise o texto.");
                continue;
            }
            if (begins(low, "#+") || begins(t, "# ") || t == "#" || begins(low, ":studium_")) continue;
            if (h) {
                flush();
                auto title = markup::strip_tags(text::trim(line.substr(h)));
                section_title = title;
                add(Kind::Heading, path, lineno, title);
                m.blocks.back().heading_level = h;
                continue;
            }
            // A named definition starts a new Org paragraph even without an empty separator.
            if (foot_definition(line)) flush();
            if (para.empty()) {
                first = lineno;
                // A #+LABEL or #+CAPTION above a paragraph is the paragraph's, as in Org: no later object takes it.
                pending = {};
            } else {
                para += '\n';
            }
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
    item.set("origem", pr.origin).set("linha", pr.line).set("trecho", pr.excerpt);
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
    if (!(principal && !p.empty() && p.front() == '@') && !manuscript_path(p) &&
        !(principal && fragment_address(p)))  // "@principal", "@artigo": a work
        throw Error("Informe uma seção Org em Scriptorium.");
    return p;
}
Result said_result(std::string message) {
    Result r;
    r.message = std::move(message);
    return r;
}
Result changed(std::string message) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    return r;
}
}  // namespace
Call parse_call(std::string_view raw) {
    const std::string t = text::trim(raw);
    Call c;
    if (begins(t, "{{notae:") && t.size() > 10 && t.ends_with("}}")) {
        c.note = true;
        const std::string inner = t.substr(8, t.size() - 10);
        const size_t at = inner.find('@');
        c.target = inner.substr(0, at);
        if (at != std::string::npos) {
            c.pin = inner.substr(at + 1);
            bool ok = c.pin.size() == 5 && c.pin[0] == 'v';
            for (size_t i = 1; ok && i < c.pin.size(); ++i) ok = c.pin[i] >= '0' && c.pin[i] <= '9';
            if (!ok) throw Error("Versão inválida em " + t + ": use {{notae:id@v0002}}.");
        }
        check_id(c.target);
        return c;
    }
    if (!begins(text::fold(t), "#+transcluir:")) throw Error("A linha não é uma transclusão.");
    std::string target = value(t);
    if (const size_t k = target.find(" :fixada "); k != std::string::npos) {
        c.pin = text::trim(target.substr(k + 9));
        target = text::trim(target.substr(0, k));
    }
    if (target.empty()) throw Error("Transclusão sem arquivo.");
    c.target = target;
    return c;
}
std::string call_line(const Call& c) {
    if (c.note) return "{{notae:" + c.target + (c.pin.empty() ? "" : "@" + c.pin) + "}}";
    return "#+TRANSCLUIR: " + c.target + (c.pin.empty() ? "" : " :fixada " + c.pin);
}
bool manuscript_path(std::string_view p) {
    return begins(p, "Scriptorium/") && p.find('/', 12) == p.npos && files::extension(p) == ".org" && p.size() > 16 &&
           p.find_first_of("\\\"\r\n\t") == p.npos && p.find(char(0)) == p.npos && p.find("::#") == p.npos &&
           p[12] != '.';
}
namespace {
constexpr std::string_view kAnchor = "::#";
bool valid_anchor(std::string_view id) {
    return !id.empty() && id.size() <= 128 &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == id.npos;
}
}  // namespace
std::string source_path(std::string_view address) {
    const auto pos = address.rfind(kAnchor);
    return std::string(address.substr(0, pos));
}
std::string anchor_id(std::string_view address) {
    const auto pos = address.rfind(kAnchor);
    return pos == address.npos ? "" : std::string(address.substr(pos + kAnchor.size()));
}
bool fragment_address(std::string_view address) {
    const auto path = source_path(address);
    return manuscript_path(path) && !text::has_control(path) && path.find("::") == path.npos &&
           valid_anchor(anchor_id(address));
}
std::vector<Fragment> fragments(std::string_view raw) {
    const auto ls = text::lines(raw);
    struct Open {
        int depth;
        bool hidden;
        std::vector<size_t> anchors;
    };
    std::vector<Open> stack;
    std::vector<Fragment> out;
    std::map<std::string, int> counts;
    std::string literal;
    for (size_t i = 0; i < ls.size(); ++i) {
        const auto low = text::fold(text::trim(ls[i]));
        if (!literal.empty()) {
            if (low == literal) literal.clear();
            continue;
        }
        if (auto close = block_end(low); !close.empty()) {
            literal = close;
            continue;
        }
        const int depth = heading(ls[i]);
        if (!depth) {
            if (low == ":properties:" || low == ":logbook:") literal = ":end:";
            continue;
        }
        while (!stack.empty() && stack.back().depth >= depth) {
            for (auto n : stack.back().anchors) out[n].end = int(i + 1);
            stack.pop_back();
        }
        const bool hidden = private_heading(low) || (!stack.empty() && stack.back().hidden);
        stack.push_back({depth, hidden, {}});
        const int line = int(i + 1);
        const auto title = text::trim(ls[i].substr(size_t(depth)));
        size_t j = i + 1;
        while (j < ls.size()) {
            const auto planning = text::fold(text::trim(ls[j]));
            if (!(planning.starts_with("scheduled:") || planning.starts_with("deadline:") ||
                  planning.starts_with("closed:")))
                break;
            ++j;
        }
        if (j >= ls.size() || text::fold(text::trim(ls[j])) != ":properties:") continue;
        std::vector<std::string> ids;
        bool malformed = false;
        ++j;
        for (; j < ls.size(); ++j) {
            const auto t = text::trim(ls[j]);
            const auto prop = text::fold(t);
            if (prop == ":end:") break;
            const auto key_end = prop.find(':', 1);
            if (!prop.empty() && (!prop.starts_with(":") || key_end == prop.npos || prop == ":properties:" ||
                                  prop == ":logbook:" || key_end == 1))
                malformed = true;
            if (prop.starts_with(":custom_id:")) ids.push_back(text::trim(t.substr(11)));
        }
        const bool closed = j < ls.size();
        for (const auto& id : ids) {
            std::string problem;
            if (!valid_anchor(id))
                problem = "CUSTOM_ID inválido.";
            else if (!closed || malformed || ids.size() != 1)
                problem = "Gaveta de propriedades inválida.";
            else if (hidden)
                problem = "Âncora em região privada.";
            else if (title.empty() || text::has_control(title))
                problem = "Título da âncora inválido.";
            stack.back().anchors.push_back(out.size());
            out.push_back({id, hidden ? "" : title, problem, line, int(j + 2), int(ls.size() + 1)});
            ++counts[id];
        }
        i = closed ? j : ls.size();
    }
    for (auto& f : out)
        if (counts[f.id] > 1) f.problem = "CUSTOM_ID ambíguo.";
    return out;
}
Fragment find_fragment(std::string_view raw, std::string_view id) {
    for (auto& f : fragments(raw))
        if (f.id == id) return f;
    return {std::string(id), "", "CUSTOM_ID não encontrado.", 0, 0, 0};
}
std::string section_bytes(const Workspace& w, const std::string& p, const Section& section) {
    const auto raw = files::read(files::safe(w.project_path(p), source_path(section.path)));
    if (!fragment_address(section.path)) return raw;
    const auto f = find_fragment(raw, anchor_id(section.path));
    if (!f.problem.empty()) throw Error(f.problem + " " + section.path);
    const auto ls = text::lines(raw);
    std::string result;
    for (int i = f.body; i < f.end; ++i) result += ls[size_t(i - 1)] + "\n";
    return result;
}
std::string overlap_problem(const Work& work) {
    std::map<std::string, std::vector<const Section*>> by_source;
    for (const auto& s : work.sections)
        if (s.included && (manuscript_path(s.path) || fragment_address(s.path)))
            by_source[source_path(s.path)].push_back(&s);
    for (auto& [path, calls] : by_source) {
        std::sort(calls.begin(), calls.end(),
                  [](const Section* a, const Section* b) { return a->title_line < b->title_line; });
        if (calls.size() < 2) continue;
        if (std::any_of(calls.begin(), calls.end(), [](const Section* s) { return !fragment_address(s->path); }))
            return "Texto integral e fragmento sobrepostos: " + path;
        int end = 0;
        for (const auto* s : calls) {
            if (s->missing) continue;
            if (s->title_line < end) return "Fragmentos sobrepostos: " + s->path;
            end = s->fragment_end;
        }
    }
    return {};
}
Manuscript compile(const Workspace& w, const std::string& p, const std::string& path) {
    const bool whole = !path.empty() && path.front() == '@';  // a work: "@principal", "@artigo"
    if (!whole && !manuscript_path(path) && !fragment_address(path)) throw Error("Seção inválida.");
    Compiler c{w, p, root(w, p), {}, {}, {}, 0, {}, {}};
    c.m.path = path;
    c.m.title = files::stem(path);
    c.m.citations = w.references(p);
    bool book = false;
    std::set<size_t> chapter_starts;
    if (whole) {
        const Work final_work = work(w, p, path == "@principal" ? kMainWork : std::string_view(path).substr(1));
        book = final_work.kind == "livro";
        const bool explicit_chapters =
            std::any_of(final_work.sections.begin(), final_work.sections.end(),
                        [](const Section& s) { return s.included && s.editorial_role() == "capitulo"; });
        for (const auto& [line, detail] : final_work.problems) c.fail(final_work.file, line, detail);
        if (const auto problem = overlap_problem(final_work); !problem.empty()) c.fail(final_work.file, 1, problem);
        for (auto& s : final_work.sections)
            if (s.included) {
                if (s.missing) {
                    c.fail(final_work.file, std::max(1, s.composition_line),
                           s.source_problem.empty() ? "Seção ausente: " + s.path : s.source_problem);
                    continue;
                }
                if (element_path(s.path)) {  // made at the export (SCR-003): here only its place and its title
                    c.add(Kind::Heading, s.path, 1, s.display_title());
                    c.m.blocks.back().heading_level = 1;
                    c.m.blocks.back().unnumbered = true;
                    c.m.blocks.back().key = s.path;
                    continue;
                }
                c.add(Kind::Heading, group_path(s.path) ? final_work.file : source_path(s.path),
                      group_path(s.path)         ? s.composition_line
                      : fragment_address(s.path) ? s.title_line
                                                 : 1,
                      s.display_title());
                c.section_title = s.display_title();
                c.m.blocks.back().heading_level = s.level;
                if (!s.id.empty()) c.m.blocks.back().key = s.id;
                const auto* genre = genres::find(s.editorial_role());
                c.m.blocks.back().unnumbered =
                    genre && (genre->place == genres::Place::Opening || genre->place == genres::Place::Postscript);
                if (book && !c.m.blocks.back().unnumbered &&
                    (explicit_chapters ? s.editorial_role() == "capitulo" : s.level == 1 && s.role != "parte"))
                    chapter_starts.insert(c.m.blocks.size() - 1);
                if (group_path(s.path)) continue;
                auto start = c.m.blocks.size();
                try {
                    c.include(source_path(s.path), anchor_id(s.path), 0, {}, fragment_address(s.path));
                } catch (const std::exception& e) {
                    c.fail(source_path(s.path), std::max(1, s.title_line), e.what());
                }
                // Match Org INCLUDE :minlevel semantics: the shallowest heading becomes a child of the call.
                int min_level = 0;
                for (size_t i = start; i < c.m.blocks.size(); ++i)
                    if (c.m.blocks[i].kind == Kind::Heading && (!min_level || c.m.blocks[i].heading_level < min_level))
                        min_level = c.m.blocks[i].heading_level;
                bool too_deep = false;
                for (size_t i = start; i < c.m.blocks.size(); ++i)
                    if (c.m.blocks[i].kind == Kind::Heading) {
                        c.m.blocks[i].heading_level += s.level + 1 - min_level;
                        too_deep = too_deep || c.m.blocks[i].heading_level > 6;
                    }
                if (too_deep)
                    c.fail(source_path(s.path), std::max(1, s.title_line),
                           "Hierarquia interna ultrapassa seis níveis editoriais.");
            }
        c.m.title = final_work.title;
        c.m.authors = final_work.authors;
        c.m.genre = "texto";  // each text declared its own; the composition has none
        c.m.state = "rascunho";
    } else
        try {
            c.include(source_path(path), anchor_id(path), 0, {}, fragment_address(path));
            if (fragment_address(path)) {
                int min_level = 0;
                for (size_t i = 1; i < c.m.blocks.size(); ++i)
                    if (c.m.blocks[i].kind == Kind::Heading && (!min_level || c.m.blocks[i].heading_level < min_level))
                        min_level = c.m.blocks[i].heading_level;
                for (size_t i = 1; i < c.m.blocks.size(); ++i)
                    if (c.m.blocks[i].kind == Kind::Heading) {
                        c.m.blocks[i].heading_level += 2 - min_level;
                        if (c.m.blocks[i].heading_level > 6)
                            throw Error("Hierarquia interna ultrapassa seis níveis editoriais.");
                    }
            }
        } catch (const std::exception& e) {
            c.fail(source_path(path), 1, e.what());
        }
    // The objects, numbered in the order of the work (SCR-001): chapter by chapter in a book. A label is one
    // object; a second one with it, and a call to none, are errors at their line.
    std::map<std::string, Source> ids;
    std::map<std::string, int> counters;
    int chapter = 0;
    std::vector<std::pair<Source, std::string>> problems;
    for (size_t i = 0; i < c.m.blocks.size(); ++i) {
        auto& b = c.m.blocks[i];
        if (chapter_starts.count(i)) {
            ++chapter;
            counters.clear();
        }
        if (b.kind == Kind::Figure) b.label = b.figure.id, b.caption = b.figure.caption;
        const bool object = b.kind == Kind::Figure ||
                            (b.kind == Kind::Table && !(b.label.empty() && b.caption.empty())) ||
                            (b.kind == Kind::Formula && !b.label.empty()) ||
                            (b.kind == Kind::Code && !(b.label.empty() && b.caption.empty()));
        if (!object) continue;
        const int n = ++counters[std::to_string(int(b.kind))];
        b.number = book && chapter ? std::to_string(chapter) + "." + std::to_string(n) : std::to_string(n);
        if (b.label.empty()) continue;
        if (const auto [it, fresh] = ids.emplace(b.label, b.origin); !fresh) {
            c.m.error = true;
            if (b.kind == Kind::Figure) b.figure.duplicate = true;
            problems.push_back({b.origin, "Rótulo repetido: " + b.label + ", já usado em " + it->second.path + ":" +
                                              std::to_string(it->second.line) + "."});
        }
    }
    for (auto& b : c.m.blocks) {
        if (b.kind != Kind::Text && b.kind != Kind::Heading && b.kind != Kind::Verse && b.kind != Kind::Quote &&
            b.kind != Kind::Table)
            continue;
        for (const markup::Token& t : markup::manuscript_tokens(b.content)) {
            if (t.kind != markup::Token::Figure && t.kind != markup::Token::Object) continue;
            const std::string label = (t.kind == markup::Token::Figure ? "fig:" : "") + std::string(t.key);
            if (ids.count(label)) continue;
            c.m.error = true;
            problems.push_back({{b.origin.path, b.origin.line + int(std::count(b.content.begin(),
                                                                               b.content.begin() + long(t.at), '\n'))},
                                "Chamada a um objeto que não existe: [[" + label + "]]."});
        }
    }
    // The glossary (SCR-002): every term once; a call to a term that is not there is an error at its line.
    if (const files::Loaded g = files::load(files::safe(c.root, kGlossary), files::kMaxText); g.ok()) {
        const std::vector<std::string> ls = text::lines(g.bytes);
        Term* current = nullptr;
        bool drawer = false;
        for (size_t i = 0; i < ls.size(); ++i) {
            const std::string t = text::trim(ls[i]), low = text::fold(t);
            if (begins(low, "#+ordem:")) {
                c.m.glossary_order = text::plain(value(t)) == "uso" ? "uso" : "alfabetica";
                continue;
            }
            if (heading(ls[i]) == 1) {
                c.m.glossary.push_back({});
                current = &c.m.glossary.back();
                current->term = markup::strip_tags(text::trim(ls[i].substr(2)));
                current->line = int(i + 1);
                drawer = false;
                continue;
            }
            if (!current) continue;
            if (low == ":properties:") {
                drawer = true;
                continue;
            }
            if (drawer) {
                if (low == ":end:") {
                    drawer = false;
                    continue;
                }
                const size_t colon = t.find(':', 1);
                if (t.empty() || t[0] != ':' || colon == std::string::npos) continue;
                const std::string key = text::plain(t.substr(1, colon - 1)), val = text::trim(t.substr(colon + 1));
                if (key == "id") current->id = val;
                if (key == "sigla") current->abbreviation = val;
                if (key == "idioma") current->language = val;
                if (key == "sinonimos") current->synonyms = val;
                if (key == "fonte") current->source = val;
                if (key == "incluir") current->include = text::plain(val) == "t" || text::plain(val) == "sim";
                continue;
            }
            if (!t.empty() && !begins(low, "#+")) current->definition += (current->definition.empty() ? "" : " ") + t;
        }
        std::map<std::string, const Term*> seen_id, seen_term;
        for (Term& term : c.m.glossary) {
            if (term.id.empty()) term.id = text::slug(term.term);
            const auto [a, fresh_id] = seen_id.emplace(term.id, &term);
            const auto [b, fresh_term] = seen_term.emplace(text::plain(term.term), &term);
            if (!fresh_id || !fresh_term) {
                const Term* first = !fresh_id ? a->second : b->second;
                problems.push_back({{std::string(kGlossary), term.line},
                                    "Termo repetido no glossário: " + term.term + ", já na linha " +
                                        std::to_string(first->line) + "."});
            }
        }
    }
    for (auto& b : c.m.blocks) {
        if (b.kind != Kind::Text && b.kind != Kind::Heading && b.kind != Kind::Verse && b.kind != Kind::Quote &&
            b.kind != Kind::Table)
            continue;
        for (const markup::Token& t : markup::manuscript_tokens(b.content)) {
            if (t.kind != markup::Token::Term) continue;
            Term* found = nullptr;
            for (Term& term : c.m.glossary)
                if (term.id == t.key) found = &term;
            if (found) {
                ++found->uses;
                continue;
            }
            c.m.error = true;
            problems.push_back({{b.origin.path, b.origin.line + int(std::count(b.content.begin(),
                                                                               b.content.begin() + long(t.at), '\n'))},
                                "Termo fora do glossário: [[gls:" + std::string(t.key) + "]]."});
        }
    }
    for (const auto& [where, message] : problems) c.fail(where.path, where.line, message);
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
std::vector<bool> editorial_lines(std::string_view raw) {
    const auto lines = text::lines(raw);
    std::vector<bool> visible(lines.size(), false);
    std::string hidden;
    int private_depth = 0;
    bool header = true;
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto t = text::trim(lines[i]), low = text::fold(t);
        if (!hidden.empty()) {
            if (low == hidden) hidden.clear();
            continue;
        }
        const int level = heading(lines[i]);
        if (header && begins(low, "#+filetags:") && private_heading(low)) return std::vector<bool>(lines.size(), false);
        if (level) header = false;
        if (private_depth && level && level <= private_depth) private_depth = 0;
        if (level && !private_depth && private_heading(low)) private_depth = level;
        if (low == ":properties:" || low == ":logbook:" || private_block(low)) {
            hidden = low == ":properties:" || low == ":logbook:" ? ":end:" : block_end(low);
            continue;
        }
        if (auto end = block_end(low); !end.empty()) {
            visible[i] = !private_depth;
            hidden = end;
            continue;
        }
        visible[i] = !private_depth && !begins(t, "# ") && t != "#";
    }
    return visible;
}

bool public_note_excerpt(const Workspace& w, const std::string& p, const std::string& path, std::string_view snippet) {
    Compiler c{w, p, root(w, p), {}, {}, {}, 0, {}, {}};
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
        pr.origin = i->str("origem");
        pr.excerpt = i->str("trecho");
        pr.line = int(std::clamp(i->num("linha"), 0LL, 10000000LL));
        if (auto* d = i->find("concluidos"))
            for (auto& item : d->items()) pr.done.insert(item.text());
    }
    return pr;
}
std::string excerpt_of(std::string_view text) {
    std::string words;
    int n = 0;
    for (const std::string& w : text::words(text::plain(text.substr(0, 400)))) {
        if (n++ == 4) break;  // the start alone: an edit at the end of a short block keeps it
        words += (words.empty() ? "" : " ") + w;
    }
    return words;
}
int locate(const std::vector<Page>& pages, const Progress& pr) {
    auto v = flat(pages);
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i]->key == pr.anchor) return int(i);
    // The text of the anchor changed: the piece of the same file that starts the same way, then the one at or just
    // above the same line, and only without either the old position (SCR-006).
    if (!pr.origin.empty()) {
        if (!pr.excerpt.empty())
            for (size_t i = 0; i < v.size(); ++i)
                if (v[i]->origin.path == pr.origin && excerpt_of(v[i]->content) == pr.excerpt) return int(i);
        int best = -1;
        for (size_t i = 0; i < v.size(); ++i)
            if (v[i]->origin.path == pr.origin && v[i]->origin.line <= pr.line &&
                (best < 0 || v[i]->origin.line >= v[size_t(best)]->origin.line))
                best = int(i);
        if (best >= 0) return best;
    }
    return std::clamp(pr.index, 0, std::max(0, int(v.size()) - 1));
}
namespace {
std::string_view object_kind(const Block& b) {
    switch (b.kind) {
        case Kind::Figure: return "Figura";
        case Kind::Table: return "Tabela";
        case Kind::Formula: return "Equação";
        case Kind::Code: return "Código";
        default: return {};
    }
}
}  // namespace
std::vector<Object> objects(const Manuscript& m) {
    std::vector<Object> out;
    std::map<std::string, size_t> at;
    for (const Block& b : m.blocks)
        if (!b.number.empty()) {
            if (!b.label.empty()) at.emplace(b.label, out.size());
            out.push_back({std::string(object_kind(b)), b.label, b.number, b.caption, b.origin, 0});
        }
    for (const Block& b : m.blocks)
        for (const markup::Token& t : markup::manuscript_tokens(b.content))
            if (t.kind == markup::Token::Figure || t.kind == markup::Token::Object)
                if (const auto it = at.find((t.kind == markup::Token::Figure ? "fig:" : "") + std::string(t.key));
                    it != at.end())
                    ++out[it->second].calls;
    return out;
}
std::string object_call(const Manuscript& m, std::string_view label) {
    for (const Block& b : m.blocks)
        if (!b.number.empty() && b.label == label) {
            // A figure keeps the two digits the reader has always shown: "Figura 03".
            const std::string number = b.kind == Kind::Figure && b.number.find('.') == std::string::npos
                                           ? figure_number(b.figure.number)
                                           : b.number;
            return std::string(object_kind(b)) + " " + (b.kind == Kind::Formula ? "(" + number + ")" : number);
        }
    return {};
}
std::string term_call(const Term& t, bool first) {
    if (t.abbreviation.empty()) return t.term;
    return first ? t.term + " (" + t.abbreviation + ")" : t.abbreviation;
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
namespace {
// The text and the line of a transclusion call (SCR-005): what the commands below change, and only that line.
struct CallAt {
    std::string path, file, indent;
    std::vector<std::string> lines;
    size_t index = 0;
    Call call;
    files::Loaded before;
};
CallAt call_at(const Workspace& w, const std::string& p, const Arguments& a) {
    CallAt at;
    at.path = path_arg(a);
    at.file = files::safe(root(w, p), at.path);
    at.before = files::load_for_change(at.file);
    if (!at.before.ok()) throw Error("Texto não encontrado: " + at.path + ".");
    at.lines = text::split(at.before.bytes, '\n');
    const int n = integer(a.word(1));
    if (n < 1 || size_t(n) > at.lines.size()) throw Error("Linha fora do texto: " + a.word(1) + ".");
    at.index = size_t(n - 1);
    const std::string& line = at.lines[at.index];
    at.indent = line.substr(0, line.find_first_not_of(" \t") == std::string::npos ? 0 : line.find_first_not_of(" \t"));
    at.call = parse_call(line);
    return at;
}
// Pins the call to what its target is now: a version of the note, or a copy of the file in Scriptorium/Fixadas.
std::vector<std::string> pin_now(Context& c, const std::string& p, CallAt& at) {
    if (at.call.note) {
        auto [version, written] = notae::version_for_pin(c.workspace, p, at.call.target,
                                                         "Fixada em " + at.path + ":" + std::to_string(at.index + 1));
        at.call.pin = version;
        return written;
    }
    const std::string base = root(c.workspace, p);
    const std::string target = resolve(base, at.path, at.call.target.substr(0, at.call.target.find('#')));
    const files::Loaded bytes = files::load(files::safe(base, target), files::kMaxText);
    if (!bytes.ok()) throw Error("Arquivo da transclusão ausente: " + target + ".");
    at.call.pin = sha256(bytes.bytes).substr(0, 12);
    const std::string copy = std::string(kPinned) + "/" + at.call.pin + files::extension(target);
    const std::string full = files::safe(base, copy);
    if (const files::Loaded kept = files::load(full, files::kMaxText); kept.ok()) {
        if (sha256(kept.bytes) != sha256(bytes.bytes)) throw Error("A cópia fixada " + copy + " foi alterada.");
        return {};
    }
    files::make_directories(files::parent(full));
    files::write_new(full, bytes.bytes);
    ::chmod(full.c_str(), 0400);
    return {copy};
}
Result rewrite_call(Context& c, const std::string& p, CallAt& at, std::vector<std::string> paths,
                    const std::string& said) {
    const bool crlf = !at.lines[at.index].empty() && at.lines[at.index].back() == '\r';
    at.lines[at.index] = at.indent + call_line(at.call) + (crlf ? "\r" : "");
    files::replace(at.file, text::join(at.lines, "\n"), at.before);
    paths.insert(paths.begin(), at.path);
    record_change(c, "Scriptorium: " + said + " em " + files::name(at.path), paths);
    (void)p;
    return changed(said + ": " + at.path + ":" + std::to_string(at.index + 1) + ", " + call_line(at.call) +
                   ". Só essa linha mudou; o original incluído continua como está.");
}
}  // namespace
std::vector<Command> commands() {
    const std::vector<Option> config = {
        {"caderno", "", "<A4|B5>", "formato de caderno"},
        {"origem", "", "<arquivo>", "arquivo de origem"},
        {"linha", "", "<n>", "linha de origem"},
        {"bloco", "", "<n>", "bloco compilado"},
        {"acao", "", "<ação>", "avancar, recuar, concluir, anterior, seguinte ou alternar"}};
    return {
        {"scriptorium compara",
         "",
         "<texto|@obra> [versão] [outra]",
         "Compara duas versões de um texto, ou dos textos de uma obra; a última versão gravada e o atual por padrão",
         {{"conteudo", "", "", "separa o que mudou no conteúdo do que é só formatação"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string base = root(c.workspace, p);
             History h(base);
             if (!h.active()) throw Error("O projeto não tem versões para comparar.");
             h.load(200);
             std::vector<std::string> paths;
             const std::string what = a.word(0);
             if (!what.empty() && what.front() == '@') {
                 for (const Section& sec :
                      work(c.workspace, p, what == "@principal" ? kMainWork : what.substr(1)).sections)
                     if (sec.included && (manuscript_path(sec.path) || fragment_address(sec.path))) {
                         const auto source = source_path(sec.path);
                         if (std::find(paths.begin(), paths.end(), source) == paths.end()) paths.push_back(source);
                     }
             } else {
                 paths.push_back(path_arg(a));
             }
             // A version by its id, as `versoes` lists it; "atual" is the file as it is now.
             const auto label = [&](const std::string& id) {
                 if (id == "atual") return std::string("atual");
                 for (const Version& v : h.versions())
                     if (text::starts_with(v.id, id) || text::starts_with(id, v.id))
                         return v.id + " (" + v.when.date.br() + ", " + v.summary + ")";
                 return id;
             };
             const std::string first =
                 a.word(1).empty() ? (h.versions().empty() ? "" : h.versions().front().id) : a.word(1);
             const std::string second = a.word(2).empty() ? "atual" : a.word(2);
             if (first.empty()) throw Error("Nenhuma versão gravada ainda.");
             const auto at = [&](const std::string& id, const std::string& path) -> std::string {
                 if (id == "atual") {
                     const files::Loaded l = files::load(files::safe(base, path), files::kMaxText);
                     return l.ok() ? l.bytes : std::string();
                 }
                 if (id.find_first_not_of("0123456789abcdef") != std::string::npos)
                     throw Error("Versão inválida: " + id + ".");
                 bool ok = false;
                 const std::string out = h.ask({"show", id + ":" + path}, &ok);
                 return ok ? out : std::string();  // the text did not exist in that version
             };
             // The content alone: Org's marks of emphasis out, one sentence per line, the spaces of no account.
             const auto content = [](const std::string& raw) {
                 std::string flat;
                 for (const std::string& line : text::lines(raw)) {
                     const std::string t = text::trim(line);
                     if (t.empty() || text::starts_with(t, "#+")) {
                         flat += "\n";
                         continue;
                     }
                     for (char ch : t)
                         if (ch != '*' && ch != '/' && ch != '=' && ch != '~' && ch != '_') flat += ch;
                     flat += ' ';
                 }
                 std::string out, sentence;
                 for (size_t i = 0; i < flat.size(); ++i) {
                     const char ch = flat[i];
                     if (ch == '\n') {
                         if (!text::trim(sentence).empty()) out += text::trim(sentence) + "\n";
                         sentence.clear();
                         continue;
                     }
                     if (ch == ' ' && !sentence.empty() && sentence.back() == ' ') continue;
                     sentence += ch;
                     if ((ch == '.' || ch == '?' || ch == '!') && i + 1 < flat.size() && flat[i + 1] == ' ') {
                         out += text::trim(sentence) + "\n";
                         sentence.clear();
                     }
                 }
                 if (!text::trim(sentence).empty()) out += text::trim(sentence) + "\n";
                 return out;
             };
             Result r;
             r.heads = {"Texto", "Acrescentado", "Removido", "Mudou"};
             r.json = Json::array();
             int changed_texts = 0;
             for (const std::string& path : paths) {
                 const std::string before = at(first, path), after = at(second, path);
                 const bool only_content = a.has("conteudo");
                 const auto lines =
                     only_content ? diff::lines(content(before), content(after)) : diff::lines(before, after);
                 int plus = 0, minus = 0;
                 for (const diff::Line& l : lines) (l.op == '+' ? plus : l.op == '-' ? minus : plus) += l.op != ' ';
                 const bool format_only = before != after && content(before) == content(after);
                 const std::string kind = before == after ? "nada"
                                          : format_only   ? "só a formatação"
                                          : only_content  ? "o conteúdo"
                                                          : "o texto";
                 changed_texts += before != after;
                 r.rows.push_back({path, std::to_string(plus), std::to_string(minus), kind});
                 r.json.push(Json::object()
                                 .set("arquivo", path)
                                 .set("acrescentado", plus)
                                 .set("removido", minus)
                                 .set("mudou", kind));
                 if (before != after && !(only_content && format_only))
                     r.text += "--- " + path + " em " + label(first) + "\n+++ " + path + " em " + label(second) + "\n" +
                               diff::unified(lines, 2) + "\n";
             }
             r.message = changed_texts ? text::count(changed_texts, "texto mudou", "textos mudaram") + " entre " +
                                             label(first) + " e " + label(second) + "."
                                       : "Nada mudou entre " + label(first) + " e " + label(second) + ".";
             return r;
         }},
        {"scriptorium objetos",
         "",
         "[texto]",
         "Lista figuras, tabelas, equações e códigos da obra, com número, rótulo, legenda e chamadas",
         {{"obra", "", "<obra>", "os de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string address =
                 !a.word(0).empty() ? path_arg(a, true) : work_address(a.get("obra", std::string(kMainWork)));
             const Manuscript m = compile(c.workspace, p, address);
             Result r;
             r.heads = {"Objeto", "Rótulo", "Legenda", "Origem", "Chamadas"};
             r.json = Json::array();
             for (const Object& o : objects(m)) {
                 const std::string call = o.label.empty() ? o.kind + " " + o.number : object_call(m, o.label);
                 r.rows.push_back({call, o.label, o.caption, o.origin.path + ":" + std::to_string(o.origin.line),
                                   std::to_string(o.calls)});
                 r.json.push(Json::object()
                                 .set("tipo", o.kind)
                                 .set("numero", o.number)
                                 .set("rotulo", o.label)
                                 .set("legenda", o.caption)
                                 .set("arquivo", o.origin.path)
                                 .set("linha", o.origin.line)
                                 .set("chamadas", o.calls));
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhum objeto numerado.";
             }
             return r;
         }},
        {"scriptorium glossario",
         "",
         "",
         "Lista os termos do glossário, com sigla e chamadas na obra; o glossário é Scriptorium/Glossario/glossario.org",
         {{"obra", "", "<obra>", "as chamadas de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const Manuscript m = compile(c.workspace, p, work_address(a.get("obra", std::string(kMainWork))));
             Result r;
             r.heads = {"Id", "Termo", "Sigla", "Chamadas", "Linha"};
             r.json = Json::array();
             for (const Term& t : m.glossary) {
                 r.rows.push_back({t.id, t.term, t.abbreviation,
                                   std::to_string(t.uses) + (t.include ? ", incluído" : ""),
                                   std::string(kGlossary) + ":" + std::to_string(t.line)});
                 r.json.push(Json::object()
                                 .set("id", t.id)
                                 .set("termo", t.term)
                                 .set("sigla", t.abbreviation)
                                 .set("idioma", t.language)
                                 .set("sinonimos", t.synonyms)
                                 .set("fonte", t.source)
                                 .set("definicao", t.definition)
                                 .set("chamadas", t.uses)
                                 .set("incluir", t.include));
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhum termo. O glossário é " + std::string(kGlossary) +
                             ": um título por termo, com :ID: e :SIGLA: nas propriedades e a definição abaixo.";
             }
             return r;
         }},
        {"scriptorium indice",
         "",
         "",
         "Lista as marcas do índice remissivo (#+INDEX) da obra, com as seções onde caem",
         {{"obra", "", "<obra>", "as de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const Manuscript m = compile(c.workspace, p, work_address(a.get("obra", std::string(kMainWork))));
             std::map<std::string, std::vector<const IndexEntry*>> by;
             for (const IndexEntry& e : m.index) by[text::plain(e.term)].push_back(&e);
             Result r;
             r.heads = {"Termo", "Seções", "Locais"};
             for (const auto& [key, list] : by) {
                 std::vector<std::string> sections, places;
                 for (const IndexEntry* e : list) {
                     if (std::find(sections.begin(), sections.end(), e->section) == sections.end())
                         sections.push_back(e->section);
                     places.push_back(e->origin.path + ":" + std::to_string(e->origin.line));
                 }
                 r.rows.push_back({list.front()->term, text::join(sections, "; "), text::join(places, ", ")});
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhuma marca de índice. Escreva #+INDEX: termo acima do parágrafo.";
             } else {
                 r.message = "As páginas só existem no LaTeX e no PDF; nos outros formatos o índice diz as seções.";
             }
             return r;
         }},
        {"scriptorium transclusoes",
         "",
         "[texto]",
         "Lista as transclusões de um texto, ou da obra principal: vivas, fixadas e o que há de mais novo",
         {{"obra", "", "<obra>", "as de outra obra do projeto"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string address =
                 !a.word(0).empty() ? path_arg(a, true) : work_address(a.get("obra", std::string(kMainWork)));
             const Manuscript m = compile(c.workspace, p, address);
             Result r;
             r.heads = {"Chamada", "Inclui", "Estado", "Situação"};
             r.json = Json::array();
             for (const Transclusion& x : m.transclusions) {
                 const std::string what =
                     x.note.empty() ? x.target + (x.fragment.empty() ? "" : "#" + x.fragment) : "nota " + x.note;
                 const std::string state = x.version.empty() ? "viva" : "fixada " + x.version;
                 const std::string situation = !x.problem.empty()     ? x.problem
                                               : x.newer.empty()      ? "atual"
                                               : x.newer == "atual"   ? "o texto mudou depois"
                                               : x.newer == "ausente" ? "o original não existe mais"
                                                                      : "há " + x.newer;
                 r.rows.push_back({x.from + ":" + std::to_string(x.line), what, state, situation});
                 r.json.push(Json::object()
                                 .set("arquivo", x.from)
                                 .set("linha", x.line)
                                 .set("alvo", x.target)
                                 .set("nota", x.note)
                                 .set("fixada", x.version)
                                 .set("mais_nova", x.newer)
                                 .set("problema", x.problem));
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhuma transclusão.";
             }
             return r;
         }},
        {"scriptorium transclusao fixa",
         "",
         "<texto> <linha>",
         "Fixa a transclusão da linha no que ela é agora: uma versão da nota, ou uma cópia do arquivo",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             CallAt at = call_at(c.workspace, p, a);
             if (!at.call.pin.empty())
                 throw Error("Já está fixada em " + at.call.pin +
                             ". Para trazer o atual: scriptorium transclusao atualiza.");
             auto written = pin_now(c, p, at);
             return rewrite_call(c, p, at, written, "Transclusão fixada");
         }},
        {"scriptorium transclusao atualiza",
         "",
         "<texto> <linha>",
         "Leva a transclusão fixada da linha à versão atual do que ela inclui",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             CallAt at = call_at(c.workspace, p, a);
             if (at.call.pin.empty()) throw Error("A transclusão é viva: já mostra o atual.");
             const std::string old = at.call.pin;
             auto written = pin_now(c, p, at);
             if (at.call.pin == old) return said_result("Já está na versão atual: " + old + ".");
             return rewrite_call(c, p, at, written, "Transclusão atualizada de " + old);
         }},
        {"scriptorium transclusao viva",
         "",
         "<texto> <linha>",
         "Solta a transclusão fixada da linha: volta a mostrar sempre o atual",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             CallAt at = call_at(c.workspace, p, a);
             if (at.call.pin.empty()) return said_result("A transclusão já é viva.");
             at.call.pin.clear();
             return rewrite_call(c, p, at, {}, "Transclusão viva");
         }},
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
             if (path.front() != '@') c.workspace.document_path(p, source_path(path));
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
                 pr.origin = v[idx]->origin.path;
                 pr.line = v[idx]->origin.line;
                 pr.excerpt = excerpt_of(v[idx]->content);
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
             auto p = c.need_project(), path = path_arg(a, true);
             if (path.starts_with("@")) throw Error("Use scriptorium exportar-manuscrito para a obra.");
             auto m = compile(c.workspace, p, path);
             if (m.error) throw Error("Resolva os erros de compilação antes de exportar.");
             auto dest =
                 "Scriptorium/Exportacoes/" +
                 (fragment_address(path) ? "fragmento-" + sha256(path).substr(0, 24) + ".org" : files::name(path));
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
