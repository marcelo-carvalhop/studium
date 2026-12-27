// Reading a note: its body as an editor wrote it, the text that may be published, the excerpt a transclusion takes,
// the rendering of a note with its citations, and its epistemic state.
#include "core/notae.hpp"
#include "core/alteracao.hpp"
#include "core/notae_interno.hpp"
#include "core/isolamento.hpp"
#include "core/markup.hpp"
#include "core/bibliotheca.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "base/process.hpp"
#include <cstdlib>
#include <charconv>
#include "base/text.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

namespace studium::notae {

using namespace records;
// namespace
std::string read_body(const std::string& root, const Note& n) {
    if (n.missing) throw Error("Arquivo ausente: " + n.id + ".");
    auto p = safe(root, n.path);
    auto st = files::stat(p);
    if (!st || !st->regular || st->link || st->size > limit)
        throw Error("Arquivo indisponível ou acima de 2 MiB: " + n.id + ".");
    auto content = files::read(p, limit);
    if (content.size() != st->size || content.find('\0') != std::string::npos)
        throw Error("Não foi possível ler a nota: " + n.id + ".");
    return content;
}
namespace {

std::string citation_suffix(const Note& n) {
    const auto key = n.reference, p = page_value(n.page);
    (void)bib::directory(key);
    if (n.format == "org") return "\n[cite:@" + key + (p.empty() ? "" : " " + p) + "]\n";
    if (n.format == "markdown") return "\n[@" + key + (p.empty() ? "" : ", " + p) + "]\n";
    return "\n\\cite" + (p.empty() ? "" : "[" + p + "]") + "{" + key + "}\n";
}
}  // namespace

namespace records {

// Private markup is recognized only outside literal code/math environments.
std::string clean_body(std::string_view raw, std::string_view f) {
    std::string result, literal, hidden;
    auto lines = text::split(raw, '\n');
    for (size_t i = 0; i < lines.size(); ++i) {
        auto line = lines[i], t = text::trim(line), low = text::fold(t);
        if (!hidden.empty()) {
            if (low == hidden || (hidden == "-->" && low.find("-->") != std::string::npos)) hidden.clear();
            continue;
        }
        if (literal.empty()) {
            if (f == "org" && (low == "#+begin_comment" || low == "#+begin_studium_private")) {
                hidden = low == "#+begin_comment" ? "#+end_comment" : "#+end_studium_private";
                continue;
            }
            if (f == "org" && low == ":properties:") {
                hidden = ":end:";
                continue;
            }
            if (f == "org" && (text::starts_with(low, "#+filetags:") || text::starts_with(low, "#+title:") ||
                               text::starts_with(low, "#+studium_") || text::starts_with(low, "# ")))
                continue;
            if (f == "markdown" && text::starts_with(t, "<!--")) {
                if (t.find("-->") == std::string::npos) hidden = "-->";
                continue;
            }
            if (f == "latex" && text::starts_with(t, "%")) continue;
            if (f == "latex" && t == "\\begin{comment}") {
                hidden = "\\end{comment}";
                continue;
            }
        }
        bool keep_literal = !literal.empty();
        if (f == "org") {
            if (literal.empty() &&
                (text::starts_with(low, "#+begin_src") || low == "#+begin_example" || low == "#+begin_export")) {
                literal = low.substr(8, low.find(' ') == std::string::npos ? std::string::npos : low.find(' ') - 8);
                keep_literal = true;
            } else if (!literal.empty() && low == "#+end_" + literal) {
                literal.clear();
                keep_literal = true;
            }
        } else if (f == "markdown") {
            if (literal.empty() && (text::starts_with(t, "```") || text::starts_with(t, "~~~"))) {
                size_t n = 0;
                while (n < t.size() && t[n] == t[0]) ++n;
                literal = t.substr(0, n);
                keep_literal = true;
            } else if (!literal.empty() && text::starts_with(t, literal) &&
                       t.find_first_not_of(literal[0]) == std::string::npos) {
                literal.clear();
                keep_literal = true;
            }
            if (text::starts_with(line, "    ") || text::starts_with(line, "\t")) keep_literal = true;
        } else if (f == "latex") {
            for (auto env : {"verbatim", "verbatim*", "lstlisting", "minted"}) {
                if (literal.empty() && text::starts_with(t, "\\begin{" + std::string(env) + "}")) {
                    literal = env;
                    keep_literal = true;
                }
                if (literal == env && text::starts_with(t, "\\end{" + std::string(env) + "}")) {
                    literal.clear();
                    keep_literal = true;
                }
            }
        }
        if (!keep_literal) {
            if (text::starts_with(t, "{{notae:")) throw Error("Chamada Notae aninhada: não há expansão recursiva.");
            if (f == "org" || f == "markdown" || f == "latex") line = markup::strip_note_links(line, f);
            if (f == "org" && text::starts_with(t, "*")) line = markup::strip_tags(line);
        }
        result += line;
        if (i + 1 < lines.size()) result += '\n';
    }
    if (!hidden.empty()) throw Error("Região privada sem fechamento; exportação interrompida.");
    return result;
}
std::string snippet(const Workspace& w, const std::string& p, const std::string& root, const Note& n,
                    std::string_view f, const Arguments& policy) {
    if (n.archived) throw Error("Nota arquivada: " + n.id + ". Restaure antes de reutilizar.");
    if (n.format != f)
        throw Error("Formato incompatível para " + n.id + ": " + n.format +
                    ". Use nota no mesmo formato do manuscrito.");
    if ((n.type == "indice" || n.type == "decisao" || n.type == "post-it" || n.type == "tarefa" ||
         n.type == "diario") &&
        !policy.has("provisorias"))
        throw Error("Material interno: " + n.id + ". Use --provisorias apenas deliberadamente.");
    if (policy.has("rigor") && policy.has("provisorias")) throw Error("Use --rigor ou --provisorias, não ambos.");
    if ((n.epistemic != "confirmado" && (policy.has("rigor") || n.epistemic != "nao-classificada")) &&
        !policy.has("provisorias"))
        throw Error("Estado epistêmico " + state_label(n.epistemic) + ": " + n.id + ". Revise antes da exportação.");
    auto body = clean_body(read_body(root, n), f);
    if (n.type == "citacao") {
        auto ref = bib::get(w, p, n.reference);
        if (ref.retired() || ref.legacy || ref.missing)
            throw Error("Citação com referência indisponível: " + n.reference + ".");
        body += citation_suffix(n);
    }
    if (!body.empty() && body.back() != '\n') body += '\n';
    return body;
}
Render render(Context& c, const Arguments& a) {
    auto root = project(c), source = a.word(0);
    if (!text::starts_with(source, "Scriptorium/") || text::starts_with(source, "Scriptorium/Exportacoes/"))
        throw Error("Informe um manuscrito original em Scriptorium.");
    auto f = format_for(source);
    if (f != "org" && f != "markdown" && f != "latex") throw Error("Manuscrito: use Org, Markdown ou LaTeX.");
    auto p = safe(root, source);
    auto st = files::stat(p);
    if (!st || !st->regular || st->link || st->size > limit) throw Error("Manuscrito indisponível ou acima de 2 MiB.");
    auto raw = files::read(p, limit);
    if (raw.size() != st->size) throw Error("Não foi possível ler o manuscrito.");
    std::string out;
    int count = 0;
    std::vector<std::pair<std::string, std::string>> used;
    std::string block;
    auto lines = text::split(raw, '\n');
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& line = lines[i];
        auto t = text::trim(line), lower = text::fold(t);
        bool inside = !block.empty();
        // Literal source blocks cannot activate a marker. Deliberately handle common block syntax only.
        if (f == "org") {
            if (text::starts_with(lower, "#+begin_") && block.empty()) {
                block = "org";
                inside = true;
            } else if (text::starts_with(lower, "#+end_") && block == "org") {
                block.clear();
                inside = true;
            }
        } else if (f == "markdown") {
            // Four spaces or a leading tab may open an indented literal code block.
            if (text::starts_with(line, "    ") || text::starts_with(line, "\t")) inside = true;
            for (auto fence : {std::string("```"), std::string("~~~")})
                if (text::starts_with(t, fence)) {
                    if (block.empty()) {
                        size_t n = 0;
                        while (n < t.size() && t[n] == fence[0]) ++n;
                        block = t.substr(0, n);
                        inside = true;
                    } else if (text::starts_with(t, block) && t.find_first_not_of(block[0]) == std::string::npos) {
                        block.clear();
                        inside = true;
                    }
                }
        } else if (f == "latex") {
            for (auto env : {"verbatim", "verbatim*", "lstlisting", "minted"}) {
                if (block.empty() && text::starts_with(t, "\\begin{" + std::string(env) + "}")) {
                    block = env;
                    inside = true;
                }
                if (block == env && text::starts_with(t, "\\end{" + std::string(env) + "}")) {
                    block.clear();
                    inside = true;
                }
            }
        }
        if (!inside && text::starts_with(t, "{{notae:") && t.size() > 10 && t.substr(t.size() - 2) == "}}") {
            auto id = t.substr(8, t.size() - 10);
            const Note called = get_managed(root, id);
            out += snippet(c.workspace, c.project, root, called, f, a);
            used.emplace_back(called.id, digest(read_body(root, called)));
            ++count;
        } else {
            out += line;
            if (i + 1 < lines.size()) out += '\n';
        }
        if (out.size() > limit) throw Error("Resultado acima de 2 MiB.");
    }
    if (!count) throw Error("Nenhuma chamada Notae reconhecida no manuscrito.");
    return {out, f, count, used};
}
Result compile(Context& c, const Arguments& a) {
    auto root = project(c), source = a.word(0);
    auto rendered = render(c, a);
    auto& out = rendered.content;
    auto& f = rendered.format;
    int count = rendered.calls;
    auto path = a.get("saida", "Scriptorium/Exportacoes/" + files::stem(source) + "-notae-" + Moment::now().date.iso() +
                                   files::extension(source));
    if (!text::starts_with(path, "Scriptorium/Exportacoes/") || format_for(path) != f || path == source)
        throw Error("Saída deve estar em Scriptorium/Exportacoes e manter o formato do manuscrito.");
    auto target = safe(root, path);
    files::make_directories(files::parent(target));
    files::write_new(target, out);
    record_change(c, "Scriptorium: expansão de chamadas Notae em " + files::name(path), {path});
    Result r;
    r.changed = true;
    r.message = text::count(count, "chamada expandida", "chamadas expandidas") + ": " + path + ".";
    r.json = Json::object().set("path", path).set("calls", count);
    return r;
}
Result set_state(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto value = epistemic(a.word(1));
    auto reason = single_line(a.get("motivo"), "Motivo", 500, true);
    n.data.set("epistemic", value);
    if (value == "confirmado")
        n.data.set("confirmed_sha256", digest(read_body(root, n)));
    else
        n.data.erase("confirmed_sha256");
    save(root, n, "Estado epistêmico: " + state_label(value) + (reason.empty() ? "" : " — " + reason));
    record_change(c, "Notae: estado de " + n.id, {metadata(n.id)});
    return done(n, "Estado registrado: " + state_label(value) + ".", c.project);
}
int positive(std::string_view s, bool zero) {
    int n = -1;
    auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    if (s.empty() || r.ec != std::errc{} || r.ptr != s.data() + s.size() || n < (zero ? 0 : 1))
        throw Error("Posição inválida.");
    return n;
}
int seconds(std::string s) {
    auto parts = text::split(s, ':');
    if (parts.size() == 1) return positive(s, true);
    if (parts.size() != 3) throw Error("Tempo: segundos ou HH:MM:SS.");
    auto h = positive(parts[0], true), m = positive(parts[1], true), sec = positive(parts[2], true);
    if (h > 999 || m > 59 || sec > 59) throw Error("Tempo inválido.");
    return h * 3600 + m * 60 + sec;
}
}  // namespace records

namespace {}  // namespace

namespace records {

Paragraph paragraph(const std::string& path, int position) {
    auto st = files::stat(path);
    if (!st || !st->regular || st->size > limit) throw Error("Fonte textual indisponível ou acima de 2 MiB.");
    auto raw = files::read(path, limit);
    if (raw.size() != st->size || raw.find('\0') != std::string::npos) throw Error("Fonte não textual.");
    int number = 0, line = 0;
    bool inside = false;
    Paragraph out{0, ""};
    for (auto& l : text::split(raw, '\n')) {
        ++line;
        if (text::trim(l).empty()) {
            if (number == position && inside) break;
            inside = false;
            continue;
        }
        if (!inside) {
            ++number;
            inside = true;
            if (number == position) out.line = line;
        }
        if (number == position) out.text += l + "\n";
    }
    if (out.line == 0) throw Error("Parágrafo não encontrado.");
    return out;
}
}  // namespace records

}  // namespace studium::notae
