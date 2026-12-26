#include "core/exemplaria.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

#include "base/files.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/catalog.hpp"
#include "core/isolamento.hpp"

namespace studium::exemplaria {
namespace {
constexpr std::uintmax_t kFile = 32ull << 20, kTotal = 128ull << 20;
constexpr size_t kEntries = 512;
constexpr std::string_view kRoot = "Templates/Exemplaria";
const std::set<std::string> extensions = {".tex", ".cls", ".sty", ".bib", ".bst", ".bbx",  ".cbx", ".lbx",
                                          ".def", ".cfg", ".clo", ".png", ".jpg", ".jpeg", ".pdf", ".eps",
                                          ".svg", ".otf", ".ttf", ".txt", ".md",  ".json"};
const std::set<std::string> fields = {"TITULO",         "AUTORES", "AFILIACOES",   "RESUMO",
                                      "PALAVRAS_CHAVE", "CORPO",   "BIBLIOGRAFIA", "ANEXOS"};
bool id(std::string_view s) {
    return !s.empty() && s.size() <= 64 && s.front() >= 'a' && s.front() <= 'z' &&
           std::all_of(
               s.begin(), s.end(),
               [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.'; }) &&
           s.find("..") == std::string_view::npos && !s.ends_with(".");
}
bool version(std::string_view s) {
    return !s.empty() && s.size() <= 32 &&
           std::all_of(
               s.begin(), s.end(),
               [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '.' || c == '-'; }) &&
           !s.starts_with(".") && !s.ends_with(".") && s.find("..") == std::string_view::npos;
}
std::string root(const Workspace& w) { return files::safe(w.root(), kRoot); }
std::string version_path(const Workspace& w, std::string_view selector) {
    auto p = text::split(selector, '/');
    if (p.size() != 2 || !id(p[0]) || !version(p[1])) throw Error("Modelo: informe id/versao.");
    return files::safe(root(w), selector);
}
std::string read(const std::string& base, const std::string& path, std::uintmax_t limit = files::kMaxText) {
    auto f = files::load_beneath(base, path, limit);
    if (!f.ok()) throw Error("Não foi possível ler " + path + ": " + f.reason() + ".");
    return std::move(f.bytes);
}
void put(const std::string& base, const std::string& path, std::string_view bytes) {
    const auto file = files::safe(base, path);
    files::make_directories(files::parent(file));
    files::write_new(file, bytes);
}
std::string clean(std::string value, std::string_view label, size_t max = 400) {
    value = text::trim(value);
    if (value.empty() || value.size() > max || text::has_control(value))
        throw Error("Campo inválido: " + std::string(label));
    return value;
}
bool engine(std::string_view s) { return s == "pdflatex" || s == "xelatex" || s == "lualatex"; }
void inventory(const std::string& base, const std::string& prefix, std::vector<std::string>& out, std::uintmax_t& total,
               size_t& entries, int depth = 0) {
    if (depth > 8) throw Error("Modelo excede oito níveis de diretórios.");
    for (const auto& e : files::list(files::safe(base, prefix))) {
        if (++entries > kEntries) throw Error("Modelo excede 512 entradas.");
        const auto path = prefix.empty() ? e.name : prefix + "/" + e.name;
        if (!resource_path(path) || e.link) throw Error("Entrada de modelo recusada: " + path);
        if (e.directory)
            inventory(base, path, out, total, entries, depth + 1);
        else {
            if (!e.regular || !extensions.count(files::extension(path)) || e.size > kFile || total > kTotal - e.size)
                throw Error("Recurso inválido ou acima do limite: " + path);
            total += e.size;
            out.push_back(path);
        }
    }
}
std::vector<std::string> paths(const std::string& base) {
    if (!files::is_directory(base) || files::is_link(base)) throw Error("Diretório de modelo ausente.");
    std::vector<std::string> out;
    std::uintmax_t total = 0;
    size_t n = 0;
    inventory(base, "", out, total, n);
    std::sort(out.begin(), out.end());
    if (out.empty()) throw Error("Modelo sem arquivos.");
    return out;
}
Json resources(const std::string& base, const std::vector<std::string>& entries) {
    Json arr = Json::array();
    std::uintmax_t total = 0;
    for (const auto& name : entries) {
        const auto b = read(base, name, kFile);
        total += b.size();
        if (total > kTotal) throw Error("Modelo excede 128 MiB.");
        arr.push(
            Json::object().set("arquivo", name).set("bytes", static_cast<long>(b.size())).set("sha256", sha256(b)));
    }
    return arr;
}
// An inspection is deliberately lexical. Dynamic TeX is never interpreted here.
Json inspect(const std::string& base, const std::vector<std::string>& entries, const std::string& main) {
    if (!resource_path(main) || files::extension(main) != ".tex" ||
        std::find(entries.begin(), entries.end(), main) == entries.end())
        throw Error("Arquivo principal .tex ausente.");
    Json report = Json::object(), packages = Json::array(), bibliography = Json::array(), inputs = Json::array();
    std::set<std::string> pkg, bib, inp;
    std::string cls, opts;
    std::set<std::string> classes;
    bool ambiguous = false;
    const auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    for (const auto& name : entries) {
        const auto ext = files::extension(name);
        if (ext != ".tex" && ext != ".cls" && ext != ".sty" && ext != ".bst" && ext != ".bib") continue;
        auto raw = read(base, name, kFile);
        // Only the initial text is inspected; the complete resource is hashed and retained.
        if (raw.size() > files::kMaxText) raw.resize(files::kMaxText);
        for (const auto& line : text::lines(raw)) {
            const std::string_view plain(line.data(), std::min(line.size(), line.find('%')));
            if (plain.size() > 2048) continue;
            size_t pos = 0;
            while ((pos = plain.find('\\', pos)) != std::string_view::npos) {
                const auto start = ++pos;
                while (pos < plain.size() && alpha(plain[pos])) ++pos;
                const auto command = plain.substr(start, pos - start);
                if (command != "documentclass" && command != "LoadClass" && command != "usepackage" &&
                    command != "RequirePackage" && command != "bibliography" && command != "bibliographystyle" &&
                    command != "addbibresource" && command != "input" && command != "include" &&
                    command != "includegraphics")
                    continue;
                auto space = [&] {
                    while (pos < plain.size() && (plain[pos] == ' ' || plain[pos] == '\t')) ++pos;
                };
                space();
                std::string options;
                if (pos < plain.size() && plain[pos] == '[') {
                    auto stop = plain.find(']', pos + 1);
                    if (stop == std::string_view::npos) break;
                    options = plain.substr(pos + 1, stop - pos - 1);
                    pos = stop + 1;
                    space();
                }
                if (pos >= plain.size() || plain[pos] != '{') continue;
                const auto end = plain.find('}', pos + 1);
                if (end == std::string_view::npos) break;
                const auto value = text::trim(plain.substr(pos + 1, end - pos - 1));
                pos = end + 1;
                if (value.empty() || value.find_first_of("{\\}") != std::string::npos) continue;
                if (command == "documentclass" || command == "LoadClass") {
                    if (!resource_path(value) || value.find('/') != std::string::npos) continue;
                    classes.insert(value);
                    if (name == main && command == "documentclass") {
                        if (!cls.empty()) ambiguous = true;
                        cls = value;
                        opts = options;
                    }
                } else if (command == "usepackage" || command == "RequirePackage") {
                    for (const auto& p : text::split(value, ','))
                        if (!text::trim(p).empty()) pkg.insert(text::trim(p));
                } else if (command == "bibliography" || command == "bibliographystyle" || command == "addbibresource")
                    bib.insert(value);
                else
                    inp.insert(value);
            }
        }
    }
    if (ambiguous) cls.clear();
    Json class_list = Json::array();
    for (const auto& c : classes) class_list.push(c);
    for (const auto& p : pkg) packages.push(p);
    for (const auto& p : bib) bibliography.push(p);
    for (const auto& p : inp) inputs.push(p);
    return report.set("classe", cls)
        .set("opcoes", opts)
        .set("classes", class_list)
        .set("pacotes", packages)
        .set("bibliografia", bibliography)
        .set("recursos", inputs)
        .set("limite", "Inspeção lexical; não executa TeX e não resolve macros.");
}
// ZIP extraction uses Python's standard library, not an archive's executables or extractall.
// Inputs and outputs are bounded independently; all paths are revalidated in C++.
const char* zip_code = R"PY(
import os, pathlib, stat, sys, zipfile
src, dst = sys.argv[1:3]
seen = set()
total = 0
with zipfile.ZipFile(src) as z:
    infos = z.infolist()
    if len(infos) > 512:
        raise ValueError("too many entries")
    for f in infos:
        name = f.orig_filename
        parts = name.rstrip("/").split("/")
        if not name or name.startswith("/") or "\\" in name or ":" in name or len(name) > 240 or len(parts) > 9 or any(
                not p or p in (".", "..") or p.startswith(".") or any(not(c.isascii() and (c.isalnum() or c in " ._-")) for c in p)
                or p.endswith(" ") for p in parts):
            raise ValueError("unsafe archive path")
        key = "/".join(parts)
        if key in seen or f.flag_bits & 1:
            raise ValueError("duplicate/encrypted archive entry")
        seen.add(key)
        mode = f.external_attr >> 16
        t = stat.S_IFMT(mode)
        if t not in (0, stat.S_IFREG, stat.S_IFDIR) or (t == stat.S_IFDIR and not f.is_dir()) or (t == stat.S_IFREG and f.is_dir()):
            raise ValueError("non-regular archive entry")
        dest = pathlib.Path(dst, *parts)
        if f.is_dir():
            dest.mkdir(parents=True, exist_ok=True)
            continue
        if f.file_size > 32 * 1024**2 or total + f.file_size > 128 * 1024**2:
            raise ValueError("archive exceeds size limit")
        dest.parent.mkdir(parents=True, exist_ok=True)
        written = 0
        with z.open(f) as r, dest.open("xb") as w:
            while True:
                b = r.read(65536)
                if not b: break
                written += len(b)
                if written > f.file_size or total + written > 128 * 1024**2:
                    raise ValueError("expanded size exceeded")
                w.write(b)
        if written != f.file_size: raise ValueError("incomplete entry")
        total += written
)PY";
void copy_source(const std::string& source, const std::string& destination, Context& c) {
    if (files::is_link(source)) throw Error("Modelo não pode ser um link.");
    if (files::is_directory(source)) {
        const auto entries = paths(source);
        std::uintmax_t total = 0;
        for (const auto& p : entries) {
            if (c.stopped()) throw Error("Importação cancelada.");
            auto b = read(source, p, kFile);
            total += b.size();
            if (total > kTotal) throw Error("Modelo excede 128 MiB.");
            put(destination, p, b);
        }
    } else if (files::extension(source) == ".zip") {
        const auto python = process::which("python3"), limit = process::which("prlimit");
        if (python.empty() || limit.empty()) throw Error("ZIP requer python3 e prlimit.");
        const files::Temporary stage;
        auto raw = files::load(source, kTotal);
        if (!raw.ok()) throw Error("ZIP não legível: " + raw.reason());
        files::write_new(stage.file("modelo.zip"), raw.bytes);
        raw.bytes.clear();
        process::Options o;
        o.cancel = c.stop;
        o.timeout = std::chrono::seconds(60);
        o.max_output = 4096;
        const auto r = process::run({limit, "--as=536870912", "--cpu=45", "--fsize=33554432", "--core=0", "--", python,
                                     "-I", "-c", zip_code, stage.file("modelo.zip"), destination},
                                    o);
        if (!r.ok()) throw Error("ZIP recusado: " + text::clip(r.err.empty() ? r.reason() : r.err, 240));
        paths(destination);
    } else {
        const auto name = files::name(source);
        if (!resource_path(name) || files::extension(name) != ".tex") throw Error("Importe .tex, diretório ou ZIP.");
        auto b = files::load(source);
        if (!b.ok()) throw Error("Modelo não legível: " + b.reason());
        put(destination, name, b.bytes);
    }
}
Json map_fields(std::string_view raw, std::string_view bib) {
    if (raw.size() > files::kMaxText || raw.find('\0') != std::string_view::npos) throw Error("Adaptador inválido.");
    std::set<std::string> found;
    size_t pos = 0;
    while ((pos = raw.find("@@", pos)) != std::string_view::npos) {
        const auto end = raw.find("@@", pos + 2);
        if (end == std::string_view::npos) throw Error("Marcador incompleto.");
        const auto line_start = raw.rfind('\n', pos);
        const auto start = line_start == std::string_view::npos ? 0 : line_start + 1;
        if (raw.substr(start, pos - start).find('%') != std::string_view::npos)
            throw Error("Marcador em comentário TeX.");
        const std::string field(raw.substr(pos + 2, end - pos - 2));
        if (field == "CORPO" && !(raw.find("\\begin{document}") < pos && pos < raw.find("\\end{document}")))
            throw Error("CORPO deve estar dentro do documento.");
        if (!fields.count(field) || !found.insert(field).second) throw Error("Marcador inválido ou repetido: " + field);
        pos = end + 2;
    }
    for (const auto* f : {"TITULO", "AUTORES", "CORPO"})
        if (!found.count(f)) throw Error("Marcador obrigatório ausente: " + std::string(f));
    if (bib == "biblatex" && !found.count("BIBLIOGRAFIA")) throw Error("BibLaTeX exige @@BIBLIOGRAFIA@@.");
    if (raw.find("\\begin{document}") == std::string_view::npos ||
        raw.find("\\end{document}") == std::string_view::npos)
        throw Error("O adaptador deve conter um documento LaTeX completo.");
    Json map = Json::object();
    for (const auto& f : fields) map.set(f, found.count(f) ? "marcador" : f == "BIBLIOGRAFIA" ? "corpo-csl" : "corpo");
    return map;
}
Json verified_manifest(const std::string& folder) {
    auto m = Json::parse_strict(read(folder, "manifesto.json"));
    if (!m.is_object() || m.num("schema") != 1 || !engine(m.str("motor")) || !id(m.str("id")) ||
        !version(m.str("versao")) || m.str("licenca").empty() || m.str("origem").empty())
        throw Error("Manifesto de modelo inválido.");
    const auto originals = files::safe(folder, "originais");
    const auto actual = resources(originals, paths(originals));
    const auto* stored = m.find("arquivos");
    if (!stored || stored->dump(0) != actual.dump(0) || m.str("sha256") != sha256(actual.dump(0)))
        throw Error("Originais alterados; importe outra versão.");
    return m;
}
std::string esc(std::string_view value) {
    std::string s;
    for (char c : value) {
        switch (c) {
            case '\\': s += "\\textbackslash{}"; break;
            case '{':
            case '}':
            case '$':
            case '&':
            case '%':
            case '#':
            case '_':
                s += '\\';
                s += c;
                break;
            case '~': s += "\\textasciitilde{}"; break;
            case '^': s += "\\textasciicircum{}"; break;
            case '\n':
            case '\r': s += ' '; break;
            default: s += c;
        }
    }
    return s;
}
std::string render_map(std::string_view raw, const std::map<std::string, std::string>& values) {
    std::string out;
    size_t pos = 0;
    for (;;) {
        const auto at = raw.find("@@", pos);
        if (at == std::string_view::npos) {
            out += raw.substr(pos);
            return out;
        }
        const auto end = raw.find("@@", at + 2);
        if (end == std::string_view::npos) throw Error("Marcador incompleto.");
        out += raw.substr(pos, at - pos);
        out += values.at(std::string(raw.substr(at + 2, end - at - 2)));
        pos = end + 2;
    }
}
// Minimal preamble for the three original, libre examples. A third-party adapter must
// provide the packages/macros its Pandoc fragment actually needs.
std::string generic(const std::string& family) {
    const bool academic = family == "academico";
    const bool article = family == "artigo";
    return std::string("\\documentclass") +
           (article    ? "[a4paper,twocolumn,10pt]{article}"
            : academic ? "[a4paper,12pt]{report}"
                       : "[a4paper,11pt]{article}") +
           R"TEX(
\usepackage[T1]{fontenc}
\usepackage[utf8]{inputenc}
\usepackage{lmodern}
\usepackage{graphicx,longtable,booktabs,array,amsmath,amssymb,hyperref,makeidx,xcolor}
\makeindex
\providecommand{\tightlist}{\setlength{\itemsep}{0pt}\setlength{\parskip}{0pt}}
\providecommand{\pandocbounded}[1]{#1}
\providecommand{\passthrough}[1]{#1}
\providecommand{\citeproctext}{}
\newlength{\cslhangindent}
\setlength{\cslhangindent}{1.5em}
\newlength{\csllabelwidth}
\setlength{\csllabelwidth}{3em}
\newenvironment{CSLReferences}[2]{%
\begin{list}{}{\setlength{\leftmargin}{\cslhangindent}\setlength{\itemindent}{-\cslhangindent}}%
\def\bibitem[##1]##2{\item}}{\end{list}}
\providecommand{\CSLBlock}[1]{#1\par}
\providecommand{\CSLLeftMargin}[1]{#1}
\providecommand{\CSLRightInline}[1]{#1}
\providecommand{\CSLIndent}[1]{\hspace{\cslhangindent}#1}
\title{@@TITULO@@}
\author{@@AUTORES@@}
\date{}
\begin{document}
\maketitle
@@AFILIACOES@@

@@RESUMO@@

@@PALAVRAS_CHAVE@@

@@CORPO@@
\end{document}
)TEX";
}
void save_import(Context& c, const std::string& selector, const Arguments& a, bool builtin) {
    const auto target = version_path(c.workspace, selector), parent = files::parent(target);
    if (files::exists(target) || files::is_link(target)) throw Error("Versão de modelo já existe.");
    const auto ids = text::split(selector, '/');
    files::make_directories(parent);
    const files::Temporary stage(parent);
    const auto dir = stage.file("versao"), originals = dir + "/originais";
    files::make_directories(originals);
    if (builtin)
        put(originals, "modelo.tex", generic(ids[0]));
    else {
        const auto source = files::absolute(a.word(1));  // do not resolve symlinks before checking
        if (a.word(1).empty()) throw Error("Informe o arquivo ou diretório local.");
        copy_source(source, originals, c);
    }
    const auto entries = paths(originals);
    auto meta = a;
    if (!builtin && a.has("manifesto")) {
        const auto community = Json::parse_strict(read(originals, "exemplaria.json"));
        if (!community.is_object() || community.num("schema") != 1 || community.str("id") != ids[0] ||
            community.str("versao") != ids[1])
            throw Error("Manifesto comunitário inválido ou identidade divergente.");
        for (const auto* key : {"nome", "tipo", "idioma", "motor", "licenca", "origem", "principal"}) {
            const auto value = community.str(key);
            if (value.empty() || (a.has(key) && a.get(key) != value))
                throw Error("Campo de manifesto ausente ou divergente: " + std::string(key));
            meta.options[key] = value;
        }
        if (const auto* expected = community.find("arquivos")) {
            auto payload = entries;
            payload.erase(std::remove(payload.begin(), payload.end(), "exemplaria.json"), payload.end());
            if (expected->dump(0) != resources(originals, payload).dump(0))
                throw Error("Checksums comunitários divergentes.");
        }
    }
    const auto e = meta.get("motor", "pdflatex");
    if (!engine(e)) throw Error("Motor: pdflatex, xelatex ou lualatex.");
    const auto kind = meta.get("tipo", "texto");
    if (!scriptorium::find_work_kind(kind)) throw Error("Tipo de obra inválido.");
    auto main = builtin ? "modelo.tex" : meta.get("principal");
    if (main.empty()) {
        std::vector<std::string> tex;
        for (const auto& p : entries)
            if (files::extension(p) == ".tex") tex.push_back(p);
        if (tex.size() != 1) throw Error("Escolha o .tex principal explicitamente com --principal.");
        main = tex.front();
    }
    const auto report = inspect(originals, entries, main), hashes = resources(originals, entries);
    auto m = Json::object()
                 .set("schema", 1)
                 .set("id", ids[0])
                 .set("versao", ids[1])
                 .set("nome", clean(meta.get("nome", ids[0]), "nome"))
                 .set("tipo", kind)
                 .set("idioma", clean(meta.get("idioma", "pt-BR"), "idioma", 32))
                 .set("motor", e)
                 .set("licenca", clean(meta.get("licenca"), "licença"))
                 .set("origem", clean(meta.get("origem"), "origem"))
                 .set("principal", main)
                 .set("arquivos", hashes)
                 .set("sha256", sha256(hashes.dump(0)))
                 .set("inspecao", report);
    put(dir, "manifesto.json", m.dump() + "\n");
    if (builtin) {
        const auto raw = generic(ids[0]);
        const auto mapping = map_fields(raw, "csl");
        auto ad = Json::object()
                      .set("schema", 1)
                      .set("id", "padrao")
                      .set("licenca", "GPL-3.0-or-later")
                      .set("origem", "Studium: exemplo genérico")
                      .set("modelo_sha256", m.str("sha256"))
                      .set("sha256", sha256(raw))
                      .set("bibliografia", "csl")
                      .set("divisao", ids[0] == "academico" ? "chapter" : "section")
                      .set("mapa", mapping);
        put(dir, "adaptadores/padrao/modelo.tex", raw);
        put(dir, "adaptadores/padrao/adaptador.json", ad.dump() + "\n");
    }
    if (c.stopped()) throw Error("Importação cancelada.");
    files::WriteLock lock(target);
    files::rename_new(dir, target);
}
Result said(std::string message, Json json = {}) {
    Result r;
    r.message = std::move(message);
    r.json = std::move(json);
    return r;
}
Result adapt(Context& c, const Arguments& a) {
    const auto selector = a.word(0);
    if (!valid_selector(selector)) throw Error("Adaptador: informe id/versao/adaptador.");
    const auto pos = selector.rfind('/');
    const auto folder = version_path(c.workspace, selector.substr(0, pos));
    const auto adapter_id = selector.substr(pos + 1);
    const auto m = verified_manifest(folder);
    const auto source = files::load(files::absolute(a.word(1)));
    if (!source.ok()) throw Error("Forneça uma cópia .tex adaptada legível.");
    const auto bib = a.get("bibliografia", "csl"), division = a.get("divisao", "section");
    if ((bib != "csl" && bib != "biblatex") || (division != "section" && division != "chapter" && division != "part"))
        throw Error("Bibliografia: csl/biblatex; divisão: section/chapter/part.");
    const auto mapping = map_fields(source.bytes, bib);
    const files::Temporary inspection;
    put(inspection.path(), "modelo.tex", source.bytes);
    const auto scanned = inspect(inspection.path(), {"modelo.tex"}, "modelo.tex");
    if (scanned.str("classe").empty()) throw Error("Declare a classe LaTeX explicitamente no adaptador.");
    const auto* original = m.find("inspecao");
    if (original && !original->str("classe").empty() && original->str("classe") != scanned.str("classe"))
        throw Error("A classe do adaptador difere da variante original; importe outra variante.");

    auto ad = Json::object()
                  .set("schema", 1)
                  .set("id", adapter_id)
                  .set("licenca", clean(a.get("licenca"), "licença"))
                  .set("origem", clean(a.get("origem"), "origem"))
                  .set("modelo_sha256", m.str("sha256"))
                  .set("sha256", sha256(source.bytes))
                  .set("bibliografia", bib)
                  .set("divisao", division)
                  .set("mapa", mapping)
                  .set("inspecao", scanned);
    ad.set("plano_sha256", sha256(ad.dump(0)));
    if (!a.has("confirmar"))
        return said("Plano sem gravação. Confira os campos; repita com --confirmar e --sha256 " +
                        ad.str("plano_sha256") + ".",
                    ad);
    if (a.get("sha256") != ad.str("plano_sha256")) throw Error("Confirme o SHA-256 do plano mostrado no plano.");
    const auto parent = files::safe(folder, "adaptadores"), dest = files::safe(parent, adapter_id);
    files::make_directories(parent);
    const files::Temporary stage(parent);
    put(stage.path(), "modelo.tex", source.bytes);
    put(stage.path(), "adaptador.json", ad.dump() + "\n");
    files::WriteLock lock(dest);
    files::rename_new(stage.path(), dest);
    return said("Adaptador registrado; originais preservados.", ad);
}
}  // namespace

bool resource_path(std::string_view path) {
    if (path.empty() || path.size() > 240 || path.starts_with("/") || path.ends_with("/")) return false;
    const auto parts = text::split(path, '/');
    if (parts.size() > 9) return false;
    for (const auto& p : parts) {
        if (p.empty() || p.starts_with(".") || p.ends_with(" ") ||
            !std::all_of(p.begin(), p.end(), [](unsigned char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                       c == '-' || c == '_' || c == ' ';
            }))
            return false;
    }
    return true;
}
bool valid_selector(std::string_view s) {
    const auto p = text::split(s, '/');
    return p.size() == 3 && id(p[0]) && version(p[1]) && id(p[2]);
}
bool Choice::maps(std::string_view field) const {
    const auto* map = adapter.find("mapa");
    return map && map->str(field) == "marcador";
}
Choice choice(const Workspace& w, std::string_view s) {
    if (!valid_selector(s)) throw Error("Informe exemplar id/versao/adaptador.");
    Choice q;
    q.selector = s;
    const auto pos = s.rfind('/');
    q.folder = version_path(w, s.substr(0, pos));
    q.manifest = verified_manifest(q.folder);
    if (q.manifest.str("id") + "/" + q.manifest.str("versao") != s.substr(0, pos))
        throw Error("Identidade do manifesto diverge do caminho.");
    const auto a = files::safe(q.folder, "adaptadores/" + std::string(s.substr(pos + 1)));
    q.adapter = Json::parse_strict(read(a, "adaptador.json"));
    q.adapted = read(a, "modelo.tex");
    if (q.adapter.has("plano_sha256")) {
        auto plan = q.adapter;
        const auto expected = plan.str("plano_sha256");
        plan.erase("plano_sha256");
        if (sha256(plan.dump(0)) != expected) throw Error("Plano do adaptador alterado.");
    }
    q.engine = q.manifest.str("motor");
    q.bibliography = q.adapter.str("bibliografia");
    q.division = q.adapter.str("divisao");
    if (q.adapter.num("schema") != 1 || q.adapter.str("id") != s.substr(pos + 1) ||
        q.adapter.str("modelo_sha256") != q.manifest.str("sha256") || q.adapter.str("sha256") != sha256(q.adapted) ||
        (q.bibliography != "csl" && q.bibliography != "biblatex") ||
        (q.division != "section" && q.division != "chapter" && q.division != "part") || !q.adapter.find("mapa") ||
        q.adapter.find("mapa")->dump(0) != map_fields(q.adapted, q.bibliography).dump(0))
        throw Error("Adaptador alterado ou inválido; registre nova revisão.");
    q.paths = paths(files::safe(q.folder, "originais"));
    return q;
}
std::vector<Entry> list(const Workspace& w) {
    std::vector<Entry> out;
    for (const auto& model : files::list(root(w)))
        if (model.directory && !model.link && id(model.name))
            for (const auto& v : files::list(files::join(root(w), model.name)))
                if (v.directory && !v.link && version(v.name)) {
                    const auto selector = model.name + "/" + v.name;
                    const auto folder = version_path(w, selector);
                    try {
                        // Listing reads metadata only, full hash checking is an explicit operation.
                        const auto m = Json::parse_strict(read(folder, "manifesto.json"));
                        bool any = false;
                        for (const auto& a : files::list(files::safe(folder, "adaptadores")))
                            if (a.directory && !a.link && id(a.name)) {
                                any = true;
                                out.push_back({selector + "/" + a.name, m.str("nome"), m.str("motor"), m.str("tipo"),
                                               m.str("licenca"), "não conferido"});
                            }
                        if (!any)
                            out.push_back({selector, m.str("nome"), m.str("motor"), m.str("tipo"), m.str("licenca"),
                                           "sem adaptador"});
                    } catch (const Error&) {
                        out.push_back({selector, "", "", "", "", "ilegível"});
                    }
                }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.selector < b.selector; });
    return out;
}
namespace {
std::string tool(std::string_view name) {
    const auto path = process::which(name), real = files::resolved(path);
    if (path.empty() || !(real.starts_with("/usr/") || real.starts_with("/bin/")))
        throw Error("Ferramenta do sistema indisponível: " + std::string(name));
    return path;
}
void check_pdf(std::string_view pdf) {
    if (!pdf.starts_with("%PDF-") || pdf.size() < 100 || pdf.rfind("%%EOF") == std::string_view::npos)
        throw Error("O motor não produziu PDF completo.");
}
// A fixed recipe; no value supplied by TeX becomes a shell argument. All writes of
// the untrusted engine are on the 512 MiB private tmpfs, never in the host package.
const char* pdf_recipe = R"SH(
set -eu
mkdir /tmp/obra
cp -R -- "$1/." /tmp/obra/
cd /tmp/obra
export TEXINPUTS='.:./modelo//:'
export BIBINPUTS='.:./modelo//:'
export TEXMFHOME=/tmp/texhome TEXMFVAR=/tmp/texvar TEXMFCONFIG=/tmp/texconfig
export openin_any=p openout_any=p
run_tex() { "$2" -no-shell-escape -interaction=nonstopmode -halt-on-error -file-line-error -jobname=manuscrito manuscrito.tex >&2; }
# Use positional expansion in the function with explicit arguments.
run_tex "$1" "$2"
if [ "$3" = biblatex ] && [ -s manuscrito.bcf ]; then
    /usr/bin/biber manuscrito >&2
fi
if [ -s manuscrito.idx ]; then
    /usr/bin/makeindex manuscrito.idx >&2
fi
run_tex "$1" "$2"
run_tex "$1" "$2"
if grep -E 'There were undefined references|There were undefined citations|Citation .* undefined|Reference .* undefined' manuscrito.log >&2; then
    exit 9
fi
test -s manuscrito.pdf
cat manuscrito.pdf
)SH";
std::string compile_pdf(Context& c, const Choice& q, const std::string& folder, std::string& logs) {
    if (!isolamento::missing().empty())
        throw Error("Modelo LaTeX exige Bubblewrap operacional. " + isolamento::missing());
    tool("bwrap");
    tool("prlimit");
    const auto executable = tool(q.engine);
    if (q.bibliography == "biblatex") tool("biber");
    isolamento::Job job;
    job.argv = {"/bin/sh", "-c", pdf_recipe, "studium-exemplaria", folder, executable, q.bibliography};
    job.work = folder;
    job.work_read_only = true;
    job.read_only = {"/var/lib/texmf", "/etc/texmf"};
    job.limits.wall = std::chrono::seconds(180);
    job.limits.cpu_seconds = 120;
    job.limits.memory = 2ull << 30;
    job.limits.file = 64ull << 20;
    job.limits.descriptors = 256;
    job.max_output = 64ull << 20;
    job.cancel = c.stop;
    const auto res = isolamento::run(job);
    if (!res.ok() || res.truncated) {
        const auto detail = res.err.size() > 1200 ? res.err.substr(res.err.size() - 1200) : res.err;
        std::string diagnostic;
        try {
            const auto directory = files::safe(c.workspace.root(), ".studium/exemplaria-falhas/" + c.need_project());
            files::make_directories(directory);
            const auto path = directory + "/ultimo.log";
            files::write_atomic(path, res.err);
            diagnostic = " Log privado: " + files::shorten(path) + ".";
        } catch (const Error&) {
            diagnostic = " Não foi possível guardar o log.";
        }
        throw Error("Compilação isolada recusada: " + res.reason() + ". " + text::clip(text::printable(detail), 500) +
                    diagnostic);
    }
    check_pdf(res.out);
    logs = res.err;
    return res.out;
}
void seal_bundle(edicoes::Capture& cap) {
    std::string seal;
    Json items = Json::array();
    auto names = cap.inputs;
    if (files::is_file(cap.folder + "/manuscrito.pdf")) names.insert("manuscrito.pdf");
    for (const auto& name : names) {
        const auto data = read(cap.folder, name, 128ull << 20);
        auto hash = sha256(data);
        items.push(
            Json::object().set("arquivo", name).set("bytes", static_cast<long>(data.size())).set("sha256", hash));
        seal += hash + "  " + name + "\n";
    }
    const auto manifest = cap.info.set("schema", 1).set("arquivos", items).dump() + "\n";
    put(cap.folder, "manifesto.json", manifest);
    put(cap.folder, "SHA256SUMS", seal + sha256(manifest) + "  manifesto.json\n");
}
}  // namespace

Result render(Context& c, const Arguments& a, edicoes::Capture& cap, const Choice& q, const scriptorium::Work& wk,
              const scriptorium::Manuscript& m, bool cite, bool placed, bool paged_index) {
    if (!a.has("autorizar-modelo")) throw Error("Exemplar requer --autorizar-modelo para esta operação.");
    const auto fmt = cap.info.str("formato");
    if (fmt != "tex" && fmt != "pdf") throw Error("Exemplaria aplica-se apenas a LaTeX e PDF.");
    if (q.bibliography == "csl" && placed && q.maps("BIBLIOGRAFIA"))
        throw Error("Bibliografia já posicionada pela composição; use adaptador CSL sem @@BIBLIOGRAFIA@@.");
    if (q.bibliography == "biblatex" && (!cap.info.str("norma").empty() || placed))
        throw Error(
            "BibLaTeX não combina com CSL selecionado nem com elemento Referências no corpo. Retire a norma/elemento ou use adaptador CSL.");
    if (q.bibliography == "biblatex" && cite &&
        (q.adapted.find("biblatex") == std::string::npos || q.adapted.find("referencias.bib") == std::string::npos))
        throw Error("Adaptador BibLaTeX deve carregar biblatex e referencias.bib explicitamente.");
    if (q.engine == "pdflatex" && q.adapted.find("{fontspec}") != std::string::npos)
        throw Error("fontspec exige XeLaTeX ou LuaLaTeX.");
    if (paged_index && q.adapted.find("makeidx") == std::string::npos)
        throw Error("O índice da obra exige suporte a makeidx no adaptador.");
    if (!wk.kind.empty() && q.manifest.str("tipo") != "texto" && q.manifest.str("tipo") != wk.kind)
        throw Error("Tipo editorial incompatível com esta variante. Escolha outro exemplar.");
    if (std::any_of(cap.figures.begin(), cap.figures.end(),
                    [](const auto& f) { return files::extension(f.second) == ".svg"; }))
        throw Error(
            "Para Exemplaria, converta as figuras SVG para PNG antes de exportar; nenhum gráfico será descartado.");
    if (!cite) cap.put("referencias.bib", "");
    // No template has yet been passed to any program. The converter sees only the
    // audited standalone Org and the retained bibliography/style. Its own sandbox
    // is mandatory if Bubblewrap isn't usable; no TeX is executed in this step.
    const auto pandoc = tool("pandoc");
    std::vector<std::string> cmd{pandoc,        "--from=org", "--to=latex", "--top-level-division=" + q.division,
                                 "--wrap=none", "fonte.org"};
    if (cite) {
        if (q.bibliography == "csl" && !files::is_file(cap.folder + "/estilo.csl")) {
            process::Options o;
            o.timeout = std::chrono::seconds(10);
            o.max_output = 2 << 20;
            const auto style = process::run({pandoc, "--print-default-data-file", "default.csl"}, o);
            if (!style.ok() || style.truncated || style.out.empty()) throw Error("CSL padrão não disponível.");
            cap.put("estilo.csl", style.out);
        }
        if (placed) {
            cap.put("referencias.lua",
                    "function Div(el) if el.classes:includes('refs') then el.identifier = 'refs' end return el end\n");
            cmd.push_back("--lua-filter=referencias.lua");
        }
        cmd.push_back("--bibliography=referencias.bib");
        cmd.push_back(q.bibliography == "csl" ? "--citeproc" : "--biblatex");
        if (q.bibliography == "csl" && files::is_file(cap.folder + "/estilo.csl")) cmd.push_back("--csl=estilo.csl");
    }
    process::Output converted;
    if (isolamento::missing().empty() && !process::which("prlimit").empty()) {
        tool("bwrap");
        tool("prlimit");
        isolamento::Job job;
        job.argv = cmd;
        job.work = cap.folder;
        job.work_read_only = true;
        job.limits.wall = std::chrono::seconds(60);
        job.limits.cpu_seconds = 45;
        job.limits.memory = 2ull << 30;
        job.max_output = 16ull << 20;
        job.cancel = c.stop;
        converted = isolamento::run(job);
    } else {
        if (!process::pandoc_sandbox()) throw Error("Conversão de fontes requer Pandoc com --sandbox ou Bubblewrap.");
        cmd.push_back("--sandbox");
        process::Options opt;
        opt.directory = cap.folder;
        opt.timeout = std::chrono::seconds(60);
        opt.max_output = 16ull << 20;
        opt.cancel = c.stop;
        opt.drop = {"HOME", "XDG_*", "PANDOC_*"};
        opt.extra = {{"HOME", cap.folder}, {"XDG_DATA_HOME", cap.folder}};
        converted = process::run(cmd, opt);
    }
    if (!converted.ok() || converted.truncated || converted.out.empty())
        throw Error("Pandoc não converteu o corpo: " + text::clip(text::printable(converted.err), 360));
    const auto diagnostic = text::fold(converted.err);
    if (diagnostic.find("not found") != std::string::npos || diagnostic.find("could not fetch") != std::string::npos)
        throw Error("Conversão com recurso ausente: " + text::clip(text::printable(converted.err), 360));
    std::vector<std::string> authors, affiliations;
    for (const auto& name : m.authors) {
        authors.push_back(esc(name));
        if (const auto i = wk.editorial.affiliations.find(name); i != wk.editorial.affiliations.end())
            affiliations.push_back(esc(name + ": " + i->second));
    }
    std::string fragment = converted.out, bibliography, annexes;
    if (q.bibliography == "biblatex" && cite) bibliography = "\\printbibliography";
    if (q.bibliography == "csl" && cite && q.maps("BIBLIOGRAFIA")) {
        const auto start = fragment.find("\\begin{CSLReferences}");
        const std::string close = "\\end{CSLReferences}";
        const auto end = fragment.find(close, start);
        if (start == std::string::npos || end == std::string::npos ||
            fragment.find("\\begin{CSLReferences}", start + 1) != std::string::npos)
            throw Error("Bibliografia CSL não reconhecida no fragmento; mantenha-a no corpo.");
        auto from = start;
        constexpr std::string_view anchor = "\\phantomsection\\label{refs}\n";
        if (start >= anchor.size() && fragment.substr(start - anchor.size(), anchor.size()) == anchor)
            from -= anchor.size();
        bibliography = fragment.substr(from, end + close.size() - from);
        fragment.erase(from, end + close.size() - from);
    }
    const std::string boundary = "\\studiumannexboundary";
    if (const auto at = fragment.find(boundary); at != std::string::npos) {
        if (!q.maps("ANEXOS") || fragment.find(boundary, at + boundary.size()) != std::string::npos)
            throw Error("Marcador de anexos ambíguo.");
        annexes = fragment.substr(at + boundary.size());
        fragment.erase(at);
        auto org = read(cap.folder, "fonte.org");
        const std::string directive = "#+LATEX: " + boundary + "\n";
        const auto marker = org.find(directive);
        if (marker == std::string::npos || org.find(directive, marker + directive.size()) != std::string::npos)
            throw Error("Origem do marcador de anexos não reconhecida.");
        org.erase(marker, directive.size());
        files::write_atomic(cap.folder + "/fonte.org", org);
    }
    const auto body = render_map(q.adapted, {{"TITULO", esc(m.title)},
                                             {"AUTORES", text::join(authors, "; ")},
                                             {"AFILIACOES", text::join(affiliations, "\\par\n")},
                                             {"RESUMO", esc(wk.editorial.abstract)},
                                             {"PALAVRAS_CHAVE", esc(wk.editorial.keywords)},
                                             {"CORPO", fragment},
                                             {"ANEXOS", annexes},
                                             {"BIBLIOGRAFIA", bibliography}});
    // Copy exactly the original versions read and verified now. A second SHA check
    // is made on the copied bytes, not on a later read of the source.
    for (const auto& f : q.manifest.find("arquivos")->items()) {
        const auto name = f.str("arquivo");
        const auto raw = read(q.folder + "/originais", name, kFile);
        if (sha256(raw) != f.str("sha256") || static_cast<long>(raw.size()) != f.num("bytes"))
            throw Error("Recurso alterado durante exportação: " + name);
        cap.put("modelo/" + name, raw);
    }
    cap.put("modelo-manifesto.json", q.manifest.dump() + "\n");
    cap.put("modelo-adaptador.json", q.adapter.dump() + "\n");
    cap.put("modelo-adaptador.tex", q.adapted);
    cap.put("manuscrito.tex", body);
    cap.put("compilacao.txt",
            "Execute em sandbox isolado. TEXINPUTS=.:./modelo//: BIBINPUTS=.:./modelo//: " + q.engine +
                " -no-shell-escape -interaction=nonstopmode -halt-on-error manuscrito.tex\n"
                "Execute biber se BibLaTeX, makeindex se houver índice, e repita o motor duas vezes.\n");
    cap.info.set("exemplar", q.selector)
        .set("modelo_sha256", q.manifest.str("sha256"))
        .set("adaptador_sha256", q.adapter.str("sha256"))
        .set("motor", q.engine)
        .set("bibliografia", q.bibliography)
        .set("compilacao_isolada", fmt == "pdf")
        .set("certificacao", false);
    if (fmt == "pdf") {
        std::string log;
        const auto pdf = compile_pdf(c, q, cap.folder, log);
        cap.put("compilacao.log", log);
        files::write_new(cap.folder + "/manuscrito.pdf", pdf);
    }
    return said("Modelo aplicado; conformidade editorial exige conferência humana.");
}
Result publish(Context& c, const Arguments& a, bool preview) {
    const auto p = c.need_project(), slug = a.get("obra", "manuscrito");
    const auto wk = scriptorium::work(c.workspace, p, slug);
    const auto selector = a.get("exemplar", wk.editorial.exemplar);
    if (!valid_selector(selector)) throw Error("Selecione um exemplar id/versao/adaptador.");
    if (!a.has("autorizar-modelo"))
        throw Error("Confirme o uso local com --autorizar-modelo; execução sempre isolada.");
    const auto fmt = preview ? "pdf" : text::fold(a.get("formato", "tex"));
    if (fmt != "pdf" && fmt != "tex" && fmt != "latex") throw Error("Exemplaria exporta tex ou pdf.");
    const auto package_id = a.get("pacote", slug + "-exemplar");
    if (!exemplaria::valid_selector(selector) || !id(package_id)) throw Error("Identificador de pacote inválido.");
    const auto parent = preview ? files::safe(c.workspace.root(), ".studium/previas/" + p)
                                : files::safe(c.workspace.project_path(p), "Scriptorium/Exportacoes");
    files::make_directories(parent);
    const auto target = files::safe(parent, preview ? slug + ".pdf" : package_id);
    const auto before = files::stamp(target);
    if (!preview && (before || files::is_link(target))) throw Error("Pacote já existe; escolha --pacote <novo-id>.");
    const files::Temporary stage(parent);
    edicoes::Capture cap;
    cap.folder = stage.file("pacote");
    files::make_directories(cap.folder);
    auto opts = a;
    opts.options["formato"] = fmt == "latex" ? "tex" : fmt;
    opts.options["exemplar"] = selector;
    const auto r = scriptorium::frozen_export(c, opts, cap);
    if (r.failed()) throw Error(r.message);
    seal_bundle(cap);
    if (c.stopped()) throw Error("Exportação cancelada.");
    {
        files::WriteLock lock(target);
        if (files::stamp(target) != before) throw Error("O destino mudou durante a conversão.");
        if (preview) {
            if (before)
                files::rename(cap.folder + "/manuscrito.pdf", target);
            else
                files::rename_new(cap.folder + "/manuscrito.pdf", target);
        } else
            files::rename_new(cap.folder, target);
    }
    Result result = said((preview ? "Prévia PDF: " : "Pacote LaTeX: ") + files::shorten(target) +
                             ". Modelo aplicado; confira a publicação. " + r.message,
                         cap.info);
    result.json.set("arquivo", preview ? target : target + "/manuscrito." + (fmt == "pdf" ? "pdf" : "tex"))
        .set("pacote", target);
    if (preview && (a.has("abrir") || c.interactive)) {
        result.view = target;
        result.view_background = true;
    }
    if (!preview) {
        record_change(c, "Scriptorium: pacote Exemplaria", {files::relative(c.workspace.project_path(p), target)});
        result.changed = true;
    }
    return result;
}

std::vector<Command> commands() {
    const Option license{"licenca", "", "<licença>", "licença informada pelo pesquisador"};
    const Option origin{"origem", "", "<fonte>", "proveniência do modelo/adaptador"};
    const Option obra{"obra", "", "<id>", "obra editorial"};
    return {{"scriptorium exemplaria lista",
             "",
             "",
             "Lista versões e adaptadores locais de publicação",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments&) {
                 Result r;
                 r.heads = {"Exemplar", "Nome", "Motor", "Tipo", "Licença", "Estado"};
                 r.json = Json::array();
                 for (const auto& e : list(c.workspace)) {
                     r.rows.push_back({e.selector, e.name, e.engine, e.kind, e.license, e.state});
                     r.json.push(Json::object()
                                     .set("id", e.selector)
                                     .set("nome", e.name)
                                     .set("motor", e.engine)
                                     .set("tipo", e.kind)
                                     .set("licenca", e.license)
                                     .set("estado", e.state));
                 }
                 return r;
             }},
            {"scriptorium exemplaria instala",
             "",
             "<generico|artigo|academico>",
             "Instala um exemplo livre e seu adaptador",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto family = a.word(0);
                 if (family != "generico" && family != "artigo" && family != "academico")
                     throw Error("Escolha generico, artigo ou academico.");
                 Arguments opt;
                 opt.options = {
                     {"nome", family}, {"tipo", "texto"}, {"licenca", "GPL-3.0-or-later"}, {"origem", "Studium"}};
                 save_import(c, family + "/1", opt, true);
                 auto r = said("Exemplar instalado: " + family + "/1/padrao.");
                 r.changed = true;
                 return r;
             }},
            {"scriptorium exemplaria importa",
             "",
             "<id/versao> <arquivo>",
             "Importa arquivo, diretório ou ZIP local sem executar TeX",
             {license,
              origin,
              {"principal", "", "<tex>", "arquivo principal relativo"},
              {"nome", "", "<nome>", "nome do modelo"},
              {"tipo", "", "<tipo>", "tipo de obra"},
              {"idioma", "", "<idioma>", "idioma da variante"},
              {"motor", "", "<motor>", "pdflatex, xelatex, lualatex"},
              {"manifesto", "", "", "usa exemplaria.json incluído no pacote"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 save_import(c, a.word(0), a, false);
                 auto r = said("Modelo importado. Confira a inspeção e registre um adaptador.");
                 r.changed = true;
                 return r;
             }},
            {"scriptorium exemplaria inspeciona",
             "",
             "<id/versao>",
             "Confere originais e apresenta análise lexical",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 const auto manifest = verified_manifest(version_path(c.workspace, a.word(0)));
                 Result r = said("Inspeção lexical; não executa o modelo.", manifest);
                 r.text = manifest.dump();
                 return r;
             }},
            {"scriptorium exemplaria adapta",
             "",
             "<id/versao/adaptador> <arquivo.tex>",
             "Mostra mapa ou registra uma cópia adaptada",
             {license,
              origin,
              {"bibliografia", "", "<modo>", "csl ou biblatex"},
              {"divisao", "", "<nível>", "section, chapter, part"},
              {"confirmar", "", "", "registra o plano conferido"},
              {"sha256", "", "<hash>", "hash do plano conferido"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto r = adapt(c, a);
                 r.text = r.json.dump();
                 r.changed = a.has("confirmar");
                 return r;
             }},
            {"scriptorium exemplaria confere",
             "",
             "<id/versao/adaptador>",
             "Confere integridade, mapa e ferramentas disponíveis",
             {},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 const auto q = choice(c.workspace, a.word(0));
                 Result r;
                 r.heads = {"Item", "Situação"};
                 r.rows = {{"Originais", "SHA-256 conferido"},
                           {"Adaptador", "SHA-256 e mapa conferidos"},
                           {"Motor " + q.engine, process::which(q.engine).empty() ? "ausente" : "encontrado"},
                           {"Pandoc", process::which("pandoc").empty() ? "ausente" : "encontrado"},
                           {"Bubblewrap", isolamento::missing().empty() ? "operacional" : isolamento::missing()},
                           {"Conformidade", "Conferir à mão"}};
                 Json dependencies = Json::array();
                 std::set<std::string> required, resources_needed;
                 for (const auto* report : {q.manifest.find("inspecao"), q.adapter.find("inspecao")}) {
                     if (!report) continue;
                     if (!report->str("classe").empty()) required.insert(report->str("classe") + ".cls");
                     if (const auto* classes = report->find("classes"))
                         for (const auto& cls : classes->items()) required.insert(cls.text() + ".cls");
                     if (const auto* paths = report->find("recursos"))
                         for (const auto& path : paths->items()) resources_needed.insert(path.text());
                     if (const auto* pkgs = report->find("pacotes"))
                         for (const auto& pkg : pkgs->items()) required.insert(pkg.text() + ".sty");
                 }
                 for (const auto& dep : required) {
                     if (dep.size() > 128 || !resource_path(dep) || dep.starts_with("-")) continue;
                     bool local = std::any_of(q.paths.begin(), q.paths.end(),
                                              [&](const auto& name) { return files::name(name) == dep; });
                     std::string state = local ? "local" : "ausente ou não resolvido";
                     const auto kpse = process::which("kpsewhich");
                     if (!local && !kpse.empty()) {
                         process::Options o;
                         o.timeout = std::chrono::seconds(2);
                         o.max_output = 4096;
                         o.cancel = c.stop;
                         if (process::run({kpse, dep}, o).ok()) state = "encontrado";
                     }
                     r.rows.push_back({dep, state});
                     dependencies.push(Json::object().set("arquivo", dep).set("estado", state));
                 }
                 for (const auto& resource : resources_needed) {
                     bool found = std::any_of(q.paths.begin(), q.paths.end(), [&](const auto& p) {
                         const auto stem = p.substr(0, p.size() - files::extension(p).size());
                         return p == resource || stem == resource || files::name(p) == resource;
                     });
                     r.rows.push_back({text::printable(resource), found ? "local" : "verificar recurso"});
                     dependencies.push(
                         Json::object().set("arquivo", resource).set("estado", found ? "local" : "verificar recurso"));
                 }
                 if (q.engine == "pdflatex" && required.count("fontspec.sty"))
                     r.rows.push_back({"fontspec", "incompatível com pdfLaTeX"});
                 if (q.bibliography == "biblatex")
                     r.rows.push_back({"Biber", process::which("biber").empty() ? "ausente" : "encontrado"});
                 r.json = Json::object()
                              .set("modelo", q.manifest)
                              .set("adaptador", q.adapter)
                              .set("dependencias", dependencies)
                              .set("isolamento", isolamento::missing());
                 return r;
             }},
            {"scriptorium exemplaria exporta",
             "",
             "<id/versao/adaptador>",
             "Publica pacote LaTeX com insumos e manifesto",
             {obra,
              {"pacote", "", "<id>", "novo identificador do pacote"},
              {"formato", "", "<formato>", "tex ou pdf"},
              {"norma", "", "<estilo>", "CSL da obra (vazio: nenhum)"},
              {"rigor", "", "", "auditoria de submissão"},
              {"autorizar-modelo", "", "", "autoriza uso local e compilação isolada"}},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 auto opts = a;
                 opts.options["exemplar"] = a.word(0);
                 return publish(c, opts, false);
             }}};
}
}  // namespace studium::exemplaria
