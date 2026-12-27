// The texts of the Scriptorium: the calls and the fragments of a composition, the text that is public, the reading
// by pages and where the person stopped, the numbered objects, the terms and the citations.
#include "core/scriptorium.hpp"
#include "core/scriptorium_interno.hpp"
#include "core/alteracao.hpp"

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

using namespace texts;

namespace texts {

int integer(std::string_view s, int fallback) {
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
}  // namespace texts

namespace {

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
}  // namespace

namespace texts {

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
std::string root(const Workspace& w, const std::string& p) { return w.project_path(p); }
}  // namespace texts

namespace {

std::string progress_file(const Workspace& w, const std::string& p) {
    return files::safe(root(w, p), ".studium/transcricao.json");
}
}  // namespace

namespace texts {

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
std::string path_arg(const Arguments& a, bool principal) {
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
}  // namespace texts
   // namespace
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
   // namespace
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
namespace texts {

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
}  // namespace texts
   // namespace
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
   // namespace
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

}  // namespace studium::scriptorium
