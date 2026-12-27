#include "core/promocao.hpp"
#include "core/alteracao.hpp"

#include "base/date.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/genres.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/scriptorium.hpp"
#include <algorithm>
#include <set>

namespace studium::scriptorium {
namespace {
constexpr std::string_view kMarker = "# STUDIUM_PROMOCAO: ";
constexpr std::string_view kSchema = "studium-promocao-1";

bool hex_hash(std::string_view s) { return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos; }
bool identifier(std::string_view s) {
    return !s.empty() && s.size() <= 128 &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == s.npos;
}
bool permitted_type(std::string_view type) {
    return type == "nota" || type == "atomica" || type == "aleatoria" || type == "ensaio" || type == "tecnica" ||
           type == "metodologia" || type == "informacao" || type == "pensamento" || type == "poema";
}
bool permitted_state(std::string_view s) { return s == "confirmado" || s == "nao-classificada"; }
int heading(std::string_view s) {
    const auto first = s.find_first_not_of('*');
    return first > 0 && first != s.npos && s[first] == ' ' ? int(first) : 0;
}
bool private_heading(std::string_view s, int level) {
    const auto low = text::fold(s);
    const auto title = text::trim(low.substr(size_t(level)));
    return title == "comment" || title.starts_with("comment ") || low.find(":private:") != low.npos ||
           low.find(":noexport:") != low.npos || low.find(":studium_private:") != low.npos ||
           low.find(":post-it:") != low.npos || low.find(":postit:") != low.npos;
}
std::string block_name(std::string_view low, std::string_view prefix) {
    if (!low.starts_with(prefix)) return {};
    auto n = low.substr(prefix.size());
    return std::string(n.substr(0, n.find_first_of(" \t")));
}
bool private_block(std::string_view n) {
    return n == "comment" || n == "studium_private" || n == "postit" || n == "post-it" || n == "post_it";
}
bool drawer(std::string_view t) {
    return t.size() > 2 && t.front() == ':' && t.back() == ':' &&
           t.substr(1, t.size() - 2)
                   .find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == t.npos;
}
[[noreturn]] void unsupported(int line) {
    throw Error(
        "Linha " + std::to_string(line) +
        ": elemento não promovível com segurança. Use um trecho de prosa Org ou as transclusões do Scriptorium.");
}
// Local links cannot follow a copy to a different directory. Retain a textual
// description only; reject bare local/ID/object links rather than lose their meaning.
std::string prose(std::string_view s, int line) {
    if (s.find("@@") != s.npos || s.find("{{") != s.npos || s.find('\\') != s.npos || s.find("<<") != s.npos)
        unsupported(line);
    std::string result;
    size_t start = 0;
    for (size_t at = s.find("[["); at != s.npos; at = s.find("[[", start)) {
        result += s.substr(start, at - start);
        const auto last = s.find("]]", at + 2);
        if (last == s.npos) unsupported(line);
        const auto inner = s.substr(at + 2, last - at - 2);
        const auto split = inner.find("][");
        const auto target = inner.substr(0, split);
        if (target.starts_with("https://") || target.starts_with("http://"))
            result += s.substr(at, last + 2 - at);
        else {
            if (split == inner.npos) unsupported(line);
            const auto desc = inner.substr(split + 2);
            if (desc.empty() || desc.find_first_of("[]") != desc.npos) unsupported(line);
            result += desc;
        }
        start = last + 2;
    }
    result += s.substr(start);
    // Org also recognises bare file/ID/attachment links. Never carry a local
    // reference into the publication merely because it lacks brackets.
    const auto folded = text::fold(result);
    if (folded.find("file:") != folded.npos || folded.find("id:") != folded.npos ||
        folded.find("attachment:") != folded.npos || folded.find("elisp:") != folded.npos)
        unsupported(line);
    // A description cannot introduce a keyword, drawer or block at the start of a line.
    if (text::trim(result).starts_with("#+") || (drawer(text::trim(result)) && !drawer(text::trim(s))) ||
        heading(result) != heading(s))
        unsupported(line);
    return result;
}
// Deliberately a bounded, fail-closed subset of Org. It is not a converter or a
// general Org exporter. Preserve prose, headlines, lists, simple tables and
// explicit quote/verse blocks; never expand other files in a promotion.
std::string public_body(std::string_view raw) {
    if (raw.find(char(0)) != raw.npos) throw Error("Nota contém dados binários.");
    std::string out, visible_block;
    bool substantive = false;
    std::vector<std::string> hidden;
    int private_depth = 0, lineno = 0;
    for (const auto& line : text::lines(raw)) {
        ++lineno;
        const auto t = text::trim(line), low = text::fold(t);
        if (!text::valid_utf8(line)) unsupported(lineno);
        auto control_check = line;
        std::replace(control_check.begin(), control_check.end(), '\t', ' ');
        if (text::has_control(control_check)) unsupported(lineno);
        const auto begin = block_name(low, "#+begin_"), end = block_name(low, "#+end_");
        if (!hidden.empty()) {
            if (hidden.back() == ":end:") {
                if (low == ":end:")
                    hidden.pop_back();
                else if (drawer(t))
                    unsupported(lineno);
                continue;
            }
            if (!end.empty()) {
                if (hidden.back() != end) unsupported(lineno);
                hidden.pop_back();
            } else if (!begin.empty()) {
                if (hidden.size() >= 32) unsupported(lineno);
                hidden.push_back(begin);
            }
            continue;
        }
        const int h = heading(line);
        if (private_depth && h && h <= private_depth) private_depth = 0;
        if (!private_depth && h && private_heading(line, h)) private_depth = h;
        if (private_depth) {
            if (!begin.empty())
                hidden.push_back(begin);
            else if (drawer(t) && low != ":end:")
                hidden.push_back(":end:");
            continue;
        }
        if (!begin.empty() && private_block(begin)) {
            hidden.push_back(begin);
            continue;
        }
        if (drawer(t)) {
            if (low == ":end:") unsupported(lineno);
            hidden.push_back(":end:");
            continue;
        }
        if (!begin.empty()) {
            if (!visible_block.empty() || (begin != "quote" && begin != "verse") || low != "#+begin_" + begin)
                unsupported(lineno);
            visible_block = begin;
            out += "#+BEGIN_" + text::upper(begin) + "\n";
            continue;
        }
        if (!end.empty()) {
            if (visible_block != end || low != "#+end_" + end) unsupported(lineno);
            visible_block.clear();
            out += "#+END_" + text::upper(end) + "\n";
            continue;
        }
        if (low == "#" || low.starts_with("# ")) continue;
        if (low.starts_with("#+")) {
            if (low.starts_with("#+filetags:") &&
                (low.find(":noexport:") != low.npos || low.find(":private:") != low.npos))
                throw Error("Nota marcada como não publicável.");
            // Metadata belongs to the note, never to the new manuscript.
            if (low.starts_with("#+studium_") || low.starts_with("#+title:") || low.starts_with("#+filetags:") ||
                low.starts_with("#+tags:") || low.starts_with("#+status:") || low.starts_with("#+author:") ||
                low.starts_with("#+date:") || low.starts_with("#+property:"))
                continue;
            // Do not silently discard scientific labels or unresolved evidence.
            unsupported(lineno);
        }
        if (low.starts_with("scheduled:") || low.starts_with("deadline:") || low.starts_with("closed:")) continue;
        if (h > 6 || (h && !visible_block.empty())) unsupported(lineno);
        const auto cleaned = h ? markup::strip_tags(line) : line;
        out += prose(cleaned, lineno) + "\n";
        if (!h && !t.empty()) substantive = true;
        if (out.size() > files::kMaxText) throw Error("Texto promovido acima do limite.");
    }
    if (!hidden.empty() || !visible_block.empty()) throw Error("Região Org sem fechamento; promoção interrompida.");
    if (!substantive) throw Error("A nota não contém texto publicável.");
    const auto first = out.find_first_not_of('\n');
    if (first != out.npos) out.erase(0, first);
    while (out.ends_with("\n\n")) out.pop_back();
    return out;
}
Json json_of(const PromotionRecord& r) {
    return Json::object()
        .set("formato", std::string(kSchema))
        .set("nota", r.note)
        .set("sha256_fonte", r.source_sha256)
        .set("sha256_texto", r.body_sha256)
        .set("estado", r.state)
        .set("data", r.date);
}
Json json_of(const Promotion& p) {
    return Json::object()
        .set("arquivo", p.path)
        .set("titulo", p.title)
        .set("genero", p.genre)
        .set("revisao", p.revision)
        .set("referencia", p.reference)
        .set("texto", p.body)
        .set("proveniencia", json_of(p.record));
}
std::string marker(const PromotionRecord& r) { return std::string(kMarker) + json_of(r).dump(0); }

Result promote(Context& c, const Arguments& a) {
    const auto project = c.need_project();
    auto p = promotion(c.workspace, project, a);
    Result r;
    r.json = json_of(p);
    if (!a.has("confirmar")) {
        if (c.interactive && (a.has("titulo") || a.has("id") || a.has("formato")))
            throw Error("Confira opções personalizadas pelo comando no shell.");
        r.text = "Destino: " + p.path + "\nTítulo: " + p.title + "\nFonte: " + p.record.note +
                 "\nEstado: " + notae::state_label(p.record.state) +
                 "\nReferência vinculada (não inserida): " + (p.reference.empty() ? "nenhuma" : p.reference) +
                 "\nRevisão: " + p.revision + "\n\n" + p.body + "\nPara gravar, repita com --confirmar --revisao " +
                 p.revision + ".\n";
        r.message = "Prévia de promoção; nada foi gravado.";
        // The default interactive destination displays the same reviewed bytes.
        if (c.interactive && !a.has("titulo") && !a.has("id") && !a.has("formato"))
            r.open = project + "/nota-promocao/" + p.record.note;
        return r;
    }
    if (!a.has("revisao") || a.get("revisao") != p.revision)
        throw Error("A revisão não corresponde à prévia. Confira novamente antes de gravar.");
    const auto root = c.workspace.project_path(project);
    const auto target = files::safe(root, p.path);
    std::string raw = "#+TITLE: " + p.title + "\n";
    if (p.genre != "texto") raw += "#+STUDIUM_FORMATO: " + p.genre + "\n";
    raw += marker(p.record) + "\n\n" + p.body;
    if (raw.size() > files::kMaxText) throw Error("Texto promovido acima do limite.");
    files::write_new(target, raw);  // exclusive, complete write; never reorders or overwrites other texts.
    record_change(c, "Scriptorium: promover nota " + p.record.note, {p.path});
    r.changed = true;
    r.message = "Rascunho criado: " + p.path + ". Inclua-o na obra quando estiver pronto.";
    r.open = project + "/manuscrito/" + p.path;
    return r;
}
}  // namespace

Promotion promotion(const Workspace& w, const std::string& project, const Arguments& args) {
    const auto n = notae::get(w, project, args.word(0));
    if (!n.problem.empty() || n.legacy || n.archived || n.missing || n.format != "org" || !permitted_type(n.type) ||
        !permitted_state(n.epistemic) || !identifier(n.id))
        throw Error("Nota indisponível para promoção: use prosa Org ativa, não classificada ou confirmada.");
    const auto root = w.project_path(project);
    const auto source = files::load_beneath(root, n.path);
    if (!source.ok()) throw Error("Não foi possível ler a nota: " + source.reason());
    const auto hash = sha256(source.bytes);
    const auto latest = notae::get(w, project, n.id);
    if (latest.path != n.path || latest.data.dump(0) != n.data.dump(0) || latest.epistemic != n.epistemic ||
        latest.missing || latest.archived)
        throw Error("A nota mudou durante a conferência. Renove a prévia.");
    if (n.epistemic == "confirmado" && n.data.str("confirmed_sha256") != hash)
        throw Error("A nota mudou desde a confirmação; revise o estado epistêmico.");
    Promotion p;
    p.title = single_line(args.get("titulo", n.title), "Título", 180);
    if (prose(p.title, 1) != p.title || p.title.find("#+") != p.title.npos) throw Error("Título: use texto simples.");
    const auto id = args.get("id", "nota-" + n.id);
    if (id.empty() || id.size() > 100 || id != text::slug(id))
        throw Error("ID de destino: use letras minúsculas ASCII, números e hífens (até 100).");
    p.path = section_path(p.title, id);
    if (!manuscript_path(p.path)) throw Error("Destino de promoção inválido.");
    const auto target = files::safe(root, p.path);
    if (files::exists(target) || files::is_link(target))
        throw Error("Já existe " + p.path + ". Escolha outro --id; o texto existente não será alterado.");
    const auto* genre = genres::find(args.get("formato", n.type == "ensaio" || n.type == "poema" ? n.type : "texto"));
    if (!genre || genres::element(genre->key))
        throw Error("Formato de redação inválido. Consulte scriptorium formatos.");
    p.genre = genre->key;
    p.body = public_body(source.bytes);
    p.reference = n.reference;
    p.record = {n.id, hash, sha256(p.body), n.epistemic, iso_now()};
    // A preview token binds all inputs, including the source record, not just its text.
    // The wall-clock time is deliberately excluded, so a reviewed copy remains valid.
    p.revision = sha256(Json::object()
                            .set("nota", n.id)
                            .set("arquivo_fonte", n.path)
                            .set("registro", n.data.dump())
                            .set("sha256_fonte", hash)
                            .set("sha256_texto", p.record.body_sha256)
                            .set("arquivo", p.path)
                            .set("titulo", p.title)
                            .set("genero", p.genre)
                            .dump());
    return p;
}

std::optional<PromotionRecord> promotion_record(std::string_view raw) {
    std::optional<PromotionRecord> result;
    while (!raw.empty()) {
        const auto nl = raw.find('\n');
        const auto line = raw.substr(0, nl);
        raw = nl == raw.npos ? std::string_view{} : raw.substr(nl + 1);
        if (text::trim(line).empty()) break;
        if (!line.starts_with("#")) break;
        if (!line.starts_with(kMarker)) continue;
        if (result) throw Error("Proveniência de promoção repetida.");
        Json j;
        try {
            j = Json::parse_strict(line.substr(kMarker.size()), 40);
        } catch (const std::exception&) {
            throw Error("Proveniência de promoção inválida.");
        }
        const PromotionRecord r{j.str("nota"), j.str("sha256_fonte"), j.str("sha256_texto"), j.str("estado"),
                                j.str("data")};
        if (!j.is_object() || j.str("formato") != kSchema || !identifier(r.note) || !hex_hash(r.source_sha256) ||
            !hex_hash(r.body_sha256) || !permitted_state(r.state) || r.date.size() < 10 || r.date.size() > 35 ||
            text::has_control(r.date))
            throw Error("Proveniência de promoção inválida.");
        result = r;
    }
    return result;
}

PromotionStatus promotion_status(const Workspace& w, const std::string& project, const PromotionRecord& r) {
    try {
        const auto n = notae::get(w, project, r.note);
        if (n.archived || n.missing || n.legacy || n.format != "org" || !permitted_type(n.type))
            return {"fonte indisponível", "Nota " + r.note + " indisponível; confira a proveniência da cópia.", true};
        const auto source = files::load_beneath(w.project_path(project), n.path);
        if (!source.ok())
            return {"fonte indisponível", "Não foi possível conferir a fonte da promoção " + r.note + ".", true};
        if (!permitted_state(n.epistemic))
            return {"estado alterado", "Nota " + r.note + ": estado atual " + notae::state_label(n.epistemic) + ".",
                    true};
        if (sha256(source.bytes) != r.source_sha256)
            return {"fonte alterada", "Nota " + r.note + " alterada após a promoção; a cópia não foi atualizada.",
                    true};
        if (n.epistemic != "confirmado" || n.data.str("confirmed_sha256") != r.source_sha256)
            return {"não classificada", "Nota " + r.note + " sem confirmação epistêmica.", true};
        return {"conferida", "Fonte da promoção conferida: " + r.note + ".", false};
    } catch (const Error&) {
        return {"fonte indisponível", "Nota " + r.note + " ausente ou ilegível; confira a proveniência.", true};
    }
}

std::vector<Command> promotion_commands() {
    return {
        {"scriptorium promove",
         "",
         "<nota>",
         "Confere e copia prosa de uma nota para um rascunho independente",
         {{"titulo", "", "<texto>", "título editorial (padrão: o da nota)"},
          {"id", "", "<id>", "identificador de destino (padrão: nota-ID)"},
          {"formato", "", "<formato>", "formato de redação"},
          {"confirmar", "", "", "grava a cópia conferida"},
          {"revisao", "", "<sha256>", "revisão exibida na prévia"}},
         Scope::Everywhere,
         promote},
        {"scriptorium promocoes",
         "",
         "",
         "Confere a proveniência dos textos promovidos",
         {{"nota", "", "<id>", "filtra pela nota de origem"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto project = c.need_project();
             const auto root = c.workspace.project_path(project);
             Result r;
             r.heads = {"Texto", "Nota de origem", "Data", "Fonte", "Cópia"};
             r.json = Json::array();
             for (const auto& f : files::list(files::safe(root, "Scriptorium"))) {
                 const auto path = "Scriptorium/" + f.name;
                 if (!f.regular || f.link || !manuscript_path(path)) continue;
                 const auto raw = files::load_beneath(root, path);
                 if (!raw.ok()) continue;
                 try {
                     const auto p = promotion_record(raw.bytes);
                     if (!p || (a.has("nota") && p->note != a.get("nota"))) continue;
                     const auto status = promotion_status(c.workspace, project, *p);
                     const auto separator = raw.bytes.find("\n\n");
                     const bool edited = separator == std::string::npos ||
                                         sha256(std::string_view(raw.bytes).substr(separator + 2)) != p->body_sha256;
                     r.rows.push_back(
                         {path, p->note, p->date.substr(0, 10), status.state, edited ? "revista" : "inicial"});
                     r.json.push(json_of(*p)
                                     .set("arquivo", path)
                                     .set("situacao", status.state)
                                     .set("detalhe", status.detail)
                                     .set("texto_editado", edited));
                 } catch (const Error&) {
                     r.rows.push_back({path, "", "", "proveniência inválida", ""});
                     r.json.push(Json::object().set("arquivo", path).set("situacao", "proveniência inválida"));
                 }
             }
             return r;
         }},
    };
}
}  // namespace studium::scriptorium
