#include "core/edicoes.hpp"
#include "core/catalog.hpp"
#include "core/scriptorium.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include <algorithm>
#include <cctype>

namespace studium::edicoes {
namespace {
constexpr std::uintmax_t kFileLimit = 128ull << 20, kTotalLimit = 512ull << 20;
constexpr size_t kEntries = 2048;
bool format(std::string_view v) {
    return v == "org" || v == "pdf" || v == "tex" || v == "txt" || v == "odt" || v == "docx" || v == "html";
}
std::string directory(const Workspace& w, const std::string& p, const std::string& obra) {
    return files::safe(w.project_path(p), ".studium/edicoes/" + check_id(obra));
}
std::string work_id(const Arguments& a) { return check_id(a.get("obra", "manuscrito")); }
bool file_name(std::string_view path) {
    if (path.starts_with("modelo/")) return resource_path(path.substr(7));
    if (path.empty() || path.size() > 100 || path.starts_with("/") || path.ends_with("/") ||
        path.find("..") != std::string_view::npos)
        return false;
    for (char c : path)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '/')) return false;
    return path.find('/') == std::string_view::npos ||
           (path.starts_with("materiais/") && path.find('/', 10) == std::string_view::npos);
}
std::string load(const std::string& base, const std::string& path, std::uintmax_t limit) {
    const auto f = files::load_beneath(base, path, limit);
    if (!f.ok()) throw Error("Não foi possível ler " + path + ": " + f.reason() + ".");
    return f.bytes;
}
Json manifest(const std::string& folder, const std::string& obra, const std::string& id) {
    const auto bytes = load(folder, "manifesto.json", files::kMaxText);
    const auto m = Json::parse_strict(bytes);
    if (!m.is_object() || m.num("schema") != 1 || m.str("obra") != obra || m.str("id") != id ||
        !format(m.str("formato")) || m.str("arquivo") != "manuscrito." + m.str("formato") || !m.find("arquivos") ||
        m.find("arquivos")->kind() != Json::Kind::Array)
        throw Error("Manifesto inválido.");
    return m;
}
void model_contents(const std::string& folder, const std::string& prefix, std::vector<std::string>& out,
                    int depth = 0) {
    if (depth > 9) throw Error("Modelo da edição excede a profundidade.");
    for (const auto& e : files::list(files::safe(folder, prefix))) {
        const auto path = prefix + "/" + e.name;
        if (!file_name(path) || e.link) throw Error("Recurso de modelo inválido: " + path);
        if (e.directory)
            model_contents(folder, path, out, depth + 1);
        else if (e.regular)
            out.push_back(path);
        else
            throw Error("Recurso de modelo não regular.");
        if (out.size() > kEntries) throw Error("Edição excede o limite de arquivos.");
    }
}
std::vector<std::string> contents(const std::string& folder) {
    std::vector<std::string> names;
    for (const auto& f : files::list(folder)) {
        if (f.name == "modelo" && f.directory && !f.link) {
            model_contents(folder, "modelo", names);
        } else if (f.name == "materiais" && f.directory && !f.link) {
            for (const auto& m : files::list(folder + "/materiais")) {
                if (!m.regular || m.link || !file_name("materiais/" + m.name))
                    throw Error("Material não regular ou nome inválido.");
                names.push_back("materiais/" + m.name);
                if (names.size() > kEntries) throw Error("Edição excede o limite de arquivos.");
            }
        } else {
            if (f.name == "SHA256SUMS") {
                if (!f.regular || f.link) throw Error("Selo inválido.");
                continue;
            }
            if (!f.regular || f.link || !file_name(f.name)) throw Error("Entrada inesperada: " + f.name);
            names.push_back(f.name);
        }
        if (names.size() > kEntries) throw Error("Edição excede o limite de arquivos.");
    }
    std::sort(names.begin(), names.end());
    return names;
}
std::string digest(const std::string& folder, const std::string& name, std::uint64_t& size) {
    const auto data = files::load_beneath(folder, name, kFileLimit);
    if (!data.ok()) throw Error("Arquivo não conferido: " + name + " (" + data.reason() + ").");
    size = data.bytes.size();
    return sha256(data.bytes);
}
Json verify(const std::string& folder, const std::string& obra, const std::string& id, const Context& c) {
    const auto m = manifest(folder, obra, id);
    const auto seal = load(folder, "SHA256SUMS", files::kMaxText);
    std::map<std::string, std::pair<std::string, long long>> wanted;
    for (const auto& f : m.find("arquivos")->items()) {
        const auto path = f.str("arquivo"), hash = f.str("sha256");
        const auto size = f.num("bytes", -1);
        if (!file_name(path) || path == "manifesto.json" || size < 0 || hash.size() != 64 ||
            !wanted.emplace(path, std::pair(hash, size)).second)
            throw Error("Lista de materiais inválida.");
    }
    if (!wanted.count(m.str("arquivo")) || !wanted.count("fonte.org")) throw Error("Manifesto incompleto.");
    std::string sums;
    std::uintmax_t total = 0;
    for (const auto& name : contents(folder)) {
        if (c.stopped()) throw Error("Conferência cancelada.");
        std::uint64_t size = 0;
        const auto hash = digest(folder, name, size);
        total += size;
        if (total > kTotalLimit) throw Error("Edição excede o limite de tamanho.");
        if (name != "manifesto.json") {
            const auto it = wanted.find(name);
            if (it == wanted.end() || it->second.first != hash || it->second.second != static_cast<long long>(size))
                throw Error("Arquivo alterado ou inesperado: " + name + ".");
            wanted.erase(it);
        }
        sums += hash + "  " + name + "\n";
    }
    if (!wanted.empty()) throw Error("Arquivo ausente: " + wanted.begin()->first + ".");
    if (sums != seal) throw Error("Selo SHA-256 divergente.");
    return m;
}
}  // namespace
void Capture::put(const std::string& name, std::string_view bytes) {
    if (!file_name(name) || bytes.size() > kFileLimit || total + bytes.size() > kTotalLimit ||
        inputs.size() >= kEntries)
        throw Error("Limite de materiais da edição excedido: " + name);
    const auto path = files::safe(folder, name);
    files::make_directories(files::parent(path));
    files::write_new(path, bytes);
    total += bytes.size();
    inputs.insert(name);
}
void Capture::copy(const std::string& base, const std::string& path, const std::string& name) {
    put(name, load(base, path, kFileLimit));
}
void validate_svg(std::string_view bytes) {
    // Refuse external resource mechanisms conservatively. This is not an SVG sanitizer.
    auto lower = text::fold(bytes);
    if (lower.find("<!doctype") != std::string::npos || lower.find("<!entity") != std::string::npos ||
        lower.find("<script") != std::string::npos || lower.find("foreignobject") != std::string::npos ||
        lower.find("@import") != std::string::npos || lower.find("xml:base") != std::string::npos)
        throw Error("SVG com dependências ou conteúdo ativo: use uma figura autônoma ou PNG.");
    const auto skip_space = [&](size_t pos) {
        while (pos < lower.size() && std::isspace(static_cast<unsigned char>(lower[pos]))) ++pos;
        return pos;
    };
    for (size_t at = lower.find("href"); at != std::string::npos; at = lower.find("href", at + 4)) {
        auto pos = skip_space(at + 4);
        if (pos == lower.size() || lower[pos] != '=') continue;
        pos = skip_space(pos + 1);
        if (pos == lower.size() || (lower[pos] != '"' && lower[pos] != '\'') || lower.substr(pos + 1, 1) != "#")
            throw Error("SVG com recurso externo.");
    }
    for (size_t at = lower.find("url("); at != std::string::npos; at = lower.find("url(", at + 4)) {
        auto pos = skip_space(at + 4);
        if (pos < lower.size() && (lower[pos] == '"' || lower[pos] == '\'')) ++pos;
        if (lower.substr(pos, 1) != "#") throw Error("SVG com recurso externo.");
    }
}
std::string Capture::figure(const std::string& base, const std::string& path) {
    if (const auto it = figures.find(path); it != figures.end()) return it->second;
    const auto ext = files::extension(path);
    if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".svg")
        throw Error("Formato de figura não suportado na edição: " + path);
    auto bytes = load(base, path, kFileLimit);
    if (ext == ".svg") validate_svg(bytes);
    const auto name = "materiais/figura-" + std::to_string(figures.size() + 1) + ext;
    put(name, bytes);
    figures.emplace(path, name);
    return name;
}
// Read only selected, self-contained BibTeX entries. Retain fields verbatim, except private annotations and
// local attachment fields. Reject macros, cross-record inheritance and ambiguous selected entries.
std::string bibliography(std::string_view raw, const std::set<std::string>& keys) {
    std::set<std::string> remaining = keys;
    std::string result;
    size_t p = 0;
    const auto whitespace = [&] {
        while (p < raw.size() && (std::isspace(static_cast<unsigned char>(raw[p])) || raw[p] == '%')) {
            if (raw[p] == '%')
                while (p < raw.size() && raw[p] != '\n') ++p;
            else
                ++p;
        }
    };
    const auto error = [] {
        return Error("BibTeX não autônomo ou inválido: normalize as referências citadas antes de congelar.");
    };
    const auto balanced = [&](char closing) {
        const size_t start = p++;
        int depth = 0;
        while (p < raw.size()) {
            const char ch = raw[p++];
            if (ch == '\\' && p < raw.size()) {
                ++p;
                continue;
            }
            if (ch == closing && depth == 0) return std::string(raw.substr(start, p - start));
            if (ch == '{') ++depth;
            if (ch == '}') {
                if (!depth) throw error();
                --depth;
            }
        }
        throw error();
    };
    while (p < raw.size()) {
        whitespace();
        if (p == raw.size()) break;
        if (raw[p++] != '@') continue;
        const size_t start = p;
        while (p < raw.size() && std::isalpha(static_cast<unsigned char>(raw[p]))) ++p;
        const auto type = text::fold(raw.substr(start, p - start));
        whitespace();
        if (p == raw.size() || (raw[p] != '{' && raw[p] != '(')) continue;
        const char closing = raw[p] == '{' ? '}' : ')';
        ++p;
        if (type == "comment" || type == "string" || type == "preamble") {
            --p;
            balanced(closing);
            continue;
        }
        const size_t from = p;
        while (p < raw.size() && raw[p] != ',' && raw[p] != closing) ++p;
        if (p == raw.size()) throw error();
        const auto key = text::trim(raw.substr(from, p - from));
        const bool selected = keys.count(key);
        if (selected && !remaining.erase(key)) throw Error("Chave BibTeX duplicada: " + key);
        std::string entry = "@" + type + "{" + key + ",\n";
        while (p < raw.size() && raw[p] != closing) {
            if (raw[p++] != ',') throw error();
            whitespace();
            if (p < raw.size() && raw[p] == closing) break;
            const auto fstart = p;
            while (p < raw.size() &&
                   (std::isalnum(static_cast<unsigned char>(raw[p])) || raw[p] == '_' || raw[p] == '-'))
                ++p;
            auto field = text::fold(raw.substr(fstart, p - fstart));
            whitespace();
            if (field.empty() || p == raw.size() || raw[p++] != '=') throw error();
            whitespace();
            std::string value;
            bool macro = false;
            do {
                if (p == raw.size()) throw error();
                if (raw[p] == '{' || raw[p] == '"')
                    value += balanced(raw[p] == '{' ? '}' : '"');
                else {
                    const auto v = p;
                    while (p < raw.size() && raw[p] != ',' && raw[p] != closing && raw[p] != '#' &&
                           !std::isspace(static_cast<unsigned char>(raw[p])))
                        ++p;
                    if (p == v) throw error();
                    const auto atom = raw.substr(v, p - v);
                    macro |= !std::all_of(atom.begin(), atom.end(), [](char c) { return c >= '0' && c <= '9'; });
                    value += atom;
                }
                whitespace();
                if (p < raw.size() && raw[p] == '#') {
                    macro = true;
                    ++p;
                    whitespace();
                } else
                    break;
            } while (true);
            if (!selected) continue;
            static const std::set<std::string> private_fields = {
                "file",   "localfile", "note",      "annote",  "annotation",    "abstract", "keywords",
                "groups", "owner",     "timestamp", "comment", "mendeley-tags", "pdf",      "attachment"};
            if (private_fields.count(field)) continue;
            if (macro || field == "crossref" || field == "xdata" || field == "related" ||
                text::fold(value).find("file:") != std::string::npos)
                throw error();
            entry += "  " + field + " = " + value + ",\n";
        }
        if (p == raw.size()) throw error();
        ++p;
        if (selected) result += entry + "}\n\n";
    }
    if (!remaining.empty()) throw Error("Chave não encontrada na bibliografia: " + *remaining.begin());
    return result;
}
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

std::vector<Edition> list(const Workspace& w, const std::string& p, const std::string& obra) {
    std::vector<Edition> result;
    for (const auto& d : files::list(directory(w, p, obra))) {
        if (files::temporary_name(d.name) || !d.directory || d.link) continue;
        Edition e;
        e.id = d.name;
        try {
            const auto m = manifest(files::safe(directory(w, p, obra), check_id(d.name)), obra, d.name);
            e.date = m.str("data");
            e.format = m.str("formato");
            e.revision = m.str("revisao");
        } catch (const Error& err) {
            e.problem = err.what();
        }
        result.push_back(std::move(e));
    }
    std::sort(result.begin(), result.end(),
              [](const Edition& a, const Edition& b) { return a.date == b.date ? a.id < b.id : a.date > b.date; });
    return result;
}
namespace {
Result freeze(Context& c, const Arguments& a) {
    const auto p = c.need_project(), obra = work_id(a), id = check_id(a.word(0));
    const auto parent = directory(c.workspace, p, obra);
    files::make_directories(parent);
    files::sweep(parent);  // abandoned staging directories are not editions
    const auto dest = files::safe(parent, id);
    if (files::exists(dest)) throw Error("A edição já existe; escolha outro identificador.");
    const files::Temporary area(parent);
    Capture cap;
    cap.folder = area.file("edicao");
    files::make_directories(cap.folder);
    const auto r = scriptorium::frozen_export(c, a, cap);
    if (r.failed()) throw Error(r.message);
    Json materials = Json::array();
    std::string revision = cap.info.dump(0);
    std::map<std::string, std::string> hashes;
    std::uintmax_t total = 0;
    for (const auto& name : contents(cap.folder)) {
        if (c.stopped()) throw Error("Congelamento cancelado.");
        std::uint64_t size = 0;
        const auto hash = digest(cap.folder, name, size);
        total += size;
        if (total > kTotalLimit) throw Error("Edição excede o limite de tamanho.");
        materials.push(Json::object()
                           .set("arquivo", name)
                           .set("sha256", hash)
                           .set("bytes", static_cast<long long>(size))
                           .set("insumo", cap.inputs.count(name) != 0));
        hashes.emplace(name, hash);
        if (cap.inputs.count(name)) revision += "\n" + name + " " + hash;
    }
    const auto m = cap.info.set("schema", 1)
                       .set("id", id)
                       .set("obra", obra)
                       .set("data", iso_now())
                       .set("studium", kVersion)
                       .set("revisao", sha256(revision))
                       .set("arquivos", std::move(materials));
    const auto bytes = m.dump() + "\n";
    files::write_new(cap.folder + "/manifesto.json", bytes);
    hashes.emplace("manifesto.json", sha256(bytes));
    std::string seal;
    for (const auto& [name, hash] : hashes) seal += hash + "  " + name + "\n";
    files::write_new(cap.folder + "/SHA256SUMS", seal);
    verify(cap.folder, obra, id, c);
    if (c.stopped()) throw Error("Congelamento cancelado.");
    {
        files::WriteLock lock(dest);
        if (c.stopped()) throw Error("Congelamento cancelado.");
        if (files::exists(dest) || files::is_link(dest))
            throw Error("A edição já existe; escolha outro identificador.");
        files::rename_new(cap.folder, dest);
    }
    Result out;
    out.message = "Edição congelada: " + id + ". " + r.message;
    out.json = m;
    out.changed = true;
    return out;
}
Result check(Context& c, const Arguments& a, bool open) {
    const auto obra = work_id(a), id = check_id(a.word(0));
    Result r;
    try {
        const auto folder = files::safe(directory(c.workspace, c.need_project(), obra), id);
        const auto m = verify(folder, obra, id, c);
        r.json = m;
        r.message = "Edição " + id + ": SHA-256 conferido.";
        if (open) {
            r.view = files::safe(folder, m.str("arquivo"));
            r.view_background = true;
            r.message += " " + files::shorten(r.view);
        }
    } catch (const Error& e) {
        if (open || c.stopped()) throw;
        r.message = e.what();
        r.status = 1;
        r.findings = true;
        r.json = Json::object().set("id", id).set("problema", e.what());
    }
    return r;
}
}  // namespace
std::vector<Command> commands() {
    const Option obra{"obra", "", "<id>", "obra da composição (padrão: manuscrito)"};
    return {{"scriptorium edicao congela",
             "",
             "<id>",
             "Preserva uma nova edição e seus insumos, sem substituir outra",
             {obra,
              {"formato", "", "<formato>", "org, pdf, tex, txt, odt, docx ou html"},
              {"perfil", "", "<id>", "perfil editorial"},
              {"norma", "", "<estilo>", "estilo CSL"},
              {"modelo", "", "<arquivo>", "modelo ODT ou DOCX"},
              {"exemplar", "", "<id/versao/adaptador>", "modelo LaTeX"},
              {"autorizar-modelo", "", "", "autoriza compilação isolada"},
              {"rigor", "", "", "auditoria rigorosa"},
              {"sem-isolamento", "", "", "autoriza conversor sem Bubblewrap"}},
             Scope::Everywhere,
             freeze,
             {.background = always, .cancellable = true}},
            {"scriptorium edicoes",
             "",
             "",
             "Lista edições congeladas da obra",
             {obra},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) {
                 Result r;
                 r.heads = {"Edição", "Data", "Formato", "Revisão", "Estado"};
                 r.json = Json::array();
                 for (const auto& e : list(c.workspace, c.need_project(), work_id(a))) {
                     r.rows.push_back({e.id, e.date, e.format, e.revision.substr(0, 12),
                                       e.problem.empty() ? "Não conferida" : e.problem});
                     r.json.push(Json::object()
                                     .set("id", e.id)
                                     .set("data", e.date)
                                     .set("formato", e.format)
                                     .set("revisao", e.revision)
                                     .set("problema", e.problem));
                 }
                 return r;
             }},
            {"scriptorium edicao confere",
             "",
             "<id>",
             "Confere o manifesto e os materiais da edição",
             {obra},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return check(c, a, false); },
             {.background = always, .cancellable = true}},
            {"scriptorium edicao abre",
             "",
             "<id>",
             "Confere e abre o manuscrito congelado",
             {obra},
             Scope::Everywhere,
             [](Context& c, const Arguments& a) { return check(c, a, true); },
             {.background = always, .cancellable = true}}};
}
}  // namespace studium::edicoes
