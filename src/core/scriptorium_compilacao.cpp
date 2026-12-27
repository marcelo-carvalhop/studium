// Compiling a text of the Scriptorium (SCR-001, SCR-005): Org, Markdown and LaTeX read line by line into blocks, with
// verses, long quotes, scenes, numbered objects, glossary terms, index marks, footnotes and live or pinned
// transclusions.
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

namespace {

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
}  // namespace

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

}  // namespace studium::scriptorium
