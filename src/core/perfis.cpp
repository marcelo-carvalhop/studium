#include "core/perfis.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <set>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/anonimato.hpp"
#include "core/genres.hpp"
#include "core/markup.hpp"
#include "core/scriptorium.hpp"
#include "core/workspace.hpp"
#include "embedded.hpp"

namespace studium::perfis {

namespace {

constexpr std::string_view kOwn = "Templates/Perfis";

Profile decode(const Json& j, std::string file) {
    Profile p;
    p.id = j.str("id");
    p.name = j.str("nome", p.id);
    p.version = j.str("versao", "1");
    p.norm = j.str("norma");
    p.source = j.str("fonte");
    p.consulted = j.str("consultada_em");
    p.csl = j.str("csl");
    p.paper = j.str("papel", "a4");
    p.size = j.str("tamanho");
    p.spacing = j.str("entrelinha");
    p.language = j.str("idioma");
    p.indent = j.str("recuo");
    p.font_latex = j.str("fonte_latex");
    if (const Json* m = j.find("margens"); m && m->is_object()) {
        p.top = m->str("superior");
        p.bottom = m->str("inferior");
        p.left = m->str("esquerda");
        p.right = m->str("direita");
    }
    if (const Json* r = j.find("regras"); r && r->kind() == Json::Kind::Array) p.rules = *r;
    p.file = std::move(file);
    return p;
}

// A LaTeX length as a profile may write it: "3cm", "1in", "1,25cm".
std::string length(std::string v) {
    std::replace(v.begin(), v.end(), ',', '.');
    for (char ch : v)
        if (!((ch >= '0' && ch <= '9') || ch == '.' || (ch >= 'a' && ch <= 'z'))) return {};
    return v;
}

std::string label_of(std::string_view genre) {
    if (const genres::Genre* g = genres::find(genre)) return std::string(g->label);
    return std::string(genre);
}

// The line of keywords of a text, "Palavras-chave:" or "Keywords:": its number, or 0.
int keywords_line(const std::string& raw) {
    int n = 0;
    for (const std::string& line : text::lines(raw)) {
        ++n;
        const std::string plain = text::plain(text::trim(line));
        for (const char* start : {"palavras-chave:", "palavras chave:", "keywords:", "palabras clave:", "mots-cles:"})
            if (text::starts_with(plain, start)) return n;
    }
    return 0;
}
// The keywords of a text: the items of its line "Palavras-chave:" (or "Keywords:"), and the line.
std::pair<int, int> keywords_in(const std::string& raw) {
    int n = 0;
    for (const std::string& line : text::lines(raw)) {
        ++n;
        const std::string plain = text::plain(text::trim(line));
        for (const char* start : {"palavras-chave:", "palavras chave:", "keywords:", "palabras clave:", "mots-cles:"})
            if (text::starts_with(plain, start)) {
                const std::string rest = text::trim(line.substr(line.find(':') + 1));
                int count = 0;
                std::string item;
                for (char ch : rest + ".") {
                    if (ch == '.' || ch == ';') {
                        count += !text::trim(item).empty();
                        item.clear();
                    } else {
                        item += ch;
                    }
                }
                return {count, n};
            }
    }
    return {-1, 0};
}

// A length as LaTeX reads it in a profile: a number and a unit, "3cm", "2,5cm", "25mm", "1in", "12pt".
bool strict_length(std::string_view v) {
    size_t i = 0, digits = 0;
    while (i < v.size() && (std::isdigit(static_cast<unsigned char>(v[i])) || v[i] == '.' || v[i] == ','))
        digits += std::isdigit(static_cast<unsigned char>(v[i++])) ? 1 : 0;
    const std::string_view unit = v.substr(i);
    return digits > 0 && (unit == "cm" || unit == "mm" || unit == "in" || unit == "pt" || unit == "em");
}

bool word_of(std::string_view v) {  // an identifier, a CSL style, a font package: a-z, 0-9 and "-"
    return !v.empty() && std::all_of(v.begin(), v.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

// A file of the person: the profile, or what keeps it from being used.
struct Read {
    std::optional<Profile> profile;
    Refused refused;
};

std::vector<Read> own_profiles(const Workspace& w) {
    std::vector<Read> out;
    const std::string folder = files::join(w.root(), std::string(kOwn));
    for (const files::Entry& e : files::list(folder)) {
        if (!e.regular || e.link || files::extension(e.name) != ".json") continue;
        Read r;
        r.refused.file = std::string(kOwn) + "/" + e.name;
        r.refused.id = files::stem(e.name);
        try {
            if (e.size > files::kMaxText) throw Error("o arquivo passa de " + text::size(files::kMaxText));
            const Json j = Json::parse(files::read(files::join(folder, e.name)));
            if (j.is_object() && !j.str("id").empty()) r.refused.id = j.str("id");
            const std::vector<std::string> wrong = problems(j);
            if (!wrong.empty()) throw Error(wrong.front());
            r.profile = decode(j, r.refused.file);
            if (r.profile->id.empty()) r.profile->id = files::stem(e.name);
        } catch (const std::exception& x) {
            r.refused.problem = x.what();
        }
        out.push_back(std::move(r));
    }
    return out;
}

}  // namespace

std::vector<std::string> problems(const Json& j) {
    std::vector<std::string> out;
    if (!j.is_object()) return {"um perfil é um objeto JSON"};
    static const std::set<std::string> keys = {
        "id",      "nome",    "versao",     "norma",  "fonte", "consultada_em", "csl",   "papel",
        "margens", "tamanho", "entrelinha", "idioma", "recuo", "fonte_latex",   "regras"};
    for (const auto& [key, value] : j.members()) {
        if (!keys.count(key)) {
            out.push_back("chave desconhecida: " + key);
            continue;
        }
        if (key == "margens" || key == "regras") continue;
        if (value.kind() != Json::Kind::String) out.push_back(key + ": um texto entre aspas");
    }
    if (!out.empty()) return out;
    const auto text_of = [&](const char* key) { return j.str(key); };
    if (j.find("id") && !word_of(text_of("id"))) out.push_back("id: só letras minúsculas, algarismos e hífen");
    // An empty value says nothing: the profile leaves that part as the export has it.
    const auto said = [&](const char* key) { return j.find(key) && !text_of(key).empty(); };
    if (said("papel") && text_of("papel") != "a4" && text_of("papel") != "letter")
        out.push_back("papel: a4 ou letter, os que a exportação aplica");
    for (const char* key : {"tamanho", "recuo"})
        if (said(key) && !strict_length(text_of(key)))
            out.push_back(std::string(key) + ": uma medida, como 12pt ou 1,25cm");
    if (said("entrelinha")) {
        const std::string v = text_of("entrelinha");
        const bool number = !v.empty() && v.find_first_not_of("0123456789.,") == std::string::npos &&
                            std::isdigit(static_cast<unsigned char>(v.front()));
        if (!number) out.push_back("entrelinha: um número, como 1,5 ou 2");
    }
    if (said("idioma") && !text::language_tag(text_of("idioma"))) out.push_back("idioma: uma etiqueta como pt-BR");
    for (const char* key : {"csl", "fonte_latex"})
        if (j.find(key) && !text_of(key).empty() && !word_of(text_of(key)))
            out.push_back(std::string(key) + ": só letras minúsculas, algarismos e hífen");
    if (const Json* m = j.find("margens")) {
        if (!m->is_object()) {
            out.push_back("margens: um objeto com superior, inferior, esquerda e direita");
        } else {
            for (const auto& [side, value] : m->members()) {
                if (side != "superior" && side != "inferior" && side != "esquerda" && side != "direita")
                    out.push_back("margens: lado desconhecido: " + side);
                else if (value.kind() != Json::Kind::String || (!value.text().empty() && !strict_length(value.text())))
                    out.push_back("margens." + side + ": uma medida, como 3cm, 25mm ou 1in");
            }
        }
    }
    if (const Json* rules = j.find("regras")) {
        if (rules->kind() != Json::Kind::Array) return out.push_back("regras: uma lista"), out;
        static const std::set<std::string> types = {"secao",       "palavras-secao", "palavras-obra", "palavras-chave",
                                                    "referencias", "figuras-max",    "tabelas-max",   "metadado",
                                                    "anonimo",     "layout",         "manual"};
        static const std::set<std::string> fields = {"id",  "texto",       "tipo", "formato", "min",
                                                     "max", "obrigatoria", "obra", "como"};
        std::set<std::string> seen;
        int n = 0;
        for (const Json& r : rules->items()) {
            ++n;
            const std::string name =
                "regra " + std::to_string(n) + (r.str("id").empty() ? "" : " (" + r.str("id") + ")");
            if (!r.is_object()) {
                out.push_back(name + ": um objeto");
                continue;
            }
            for (const auto& [key, value] : r.members()) {
                if (!fields.count(key)) out.push_back(name + ": chave desconhecida: " + key);
                const bool number = key == "min" || key == "max", flag = key == "obrigatoria";
                const Json::Kind want = number ? Json::Kind::Number : flag ? Json::Kind::Bool : Json::Kind::String;
                if (fields.count(key) && value.kind() != want)
                    out.push_back(name + ": " + key +
                                  (number ? ": um número"
                                   : flag ? ": true ou false"
                                          : ": um texto"));
            }
            const std::string type = r.str("tipo", "manual");
            if (!word_of(r.str("id"))) out.push_back(name + ": falta o id, em letras minúsculas, algarismos e hífen");
            if (!seen.insert(r.str("id")).second) out.push_back(name + ": id repetido");
            if (text::trim(r.str("texto")).empty()) out.push_back(name + ": falta o texto");
            if (!types.count(type)) out.push_back(name + ": tipo desconhecido: " + type);
            if ((type == "secao" || type == "palavras-secao" || type == "palavras-chave") && r.str("formato").empty())
                out.push_back(name + ": falta o formato do texto que a regra procura");
            const bool counted = type == "palavras-secao" || type == "palavras-obra" || type == "palavras-chave" ||
                                 type == "referencias" || type == "figuras-max" || type == "tabelas-max";
            const long long min = r.num("min", -1), max = r.num("max", -1);
            if (counted && min < 0 && max < 0) out.push_back(name + ": falta min ou max");
            if ((r.find("min") && min < 0) || (r.find("max") && max < 0))
                out.push_back(name + ": min e max não são negativos");
            if (min >= 0 && max >= 0 && min > max) out.push_back(name + ": min maior que max");
            if (!r.str("obra").empty() && !scriptorium::find_work_kind(r.str("obra")))
                out.push_back(name + ": tipo de obra desconhecido: " + r.str("obra"));
        }
    }
    return out;
}

std::vector<Refused> refused(const Workspace& w) {
    std::vector<Refused> out;
    for (Read& r : own_profiles(w))
        if (!r.profile) out.push_back(std::move(r.refused));
    return out;
}

std::vector<Profile> profiles(const Workspace& w) {
    std::vector<Profile> out;
    const std::string prefix = "templates/perfis/";
    for (unsigned i = 0; i < embedded::kCount; ++i) {
        const auto& [path, content] = embedded::kFiles[i];
        if (!text::starts_with(path, prefix) || files::extension(path) != ".json") continue;
        try {
            out.push_back(decode(Json::parse(content), ""));
        } catch (const std::exception&) {}
    }
    // The person's copy replaces the built-in one of the same name; a copy that cannot be used takes it away.
    for (Read& r : own_profiles(w)) {
        const std::string id = r.profile ? r.profile->id : r.refused.id;
        const auto same = std::find_if(out.begin(), out.end(), [&](const Profile& x) { return x.id == id; });
        if (same != out.end()) out.erase(same);
        if (r.profile) out.push_back(std::move(*r.profile));
    }
    std::sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.id < b.id; });
    return out;
}

Profile profile(const Workspace& w, std::string_view id) {
    for (Profile& p : profiles(w))
        if (p.id == text::slug(id)) return p;
    for (const Refused& r : refused(w))
        if (r.id == text::slug(id))
            throw Error("O perfil " + r.id + " (" + r.file + ") não pode ser usado: " + r.problem +
                        ". Corrija o arquivo; até lá, nenhum perfil " + r.id + " é aplicado.");
    throw Error("Perfil não encontrado: " + std::string(id) + ". Consulte scriptorium perfis.");
}

std::vector<std::string> latex_variables(const Profile& p) {
    std::vector<std::string> v;
    const auto add = [&](const std::string& value) {
        v.push_back("-V");
        v.push_back(value);
    };
    add("papersize:" + std::string(p.paper == "letter" ? "letter" : "a4"));
    std::vector<std::string> margins;
    for (const auto& [name, value] : {std::pair<const char*, std::string>{"top", p.top},
                                      {"bottom", p.bottom},
                                      {"left", p.left},
                                      {"right", p.right}})
        if (!length(value).empty()) margins.push_back(std::string(name) + "=" + length(value));
    if (!margins.empty()) add("geometry:" + text::join(margins, ","));
    if (!length(p.size).empty()) add("fontsize:" + length(p.size));
    if (!length(p.spacing).empty()) add("linestretch:" + length(p.spacing));
    if (!p.language.empty()) add("lang:" + p.language);
    if (!p.font_latex.empty() && length(p.font_latex) == p.font_latex) add("fontfamily:" + p.font_latex);
    if (!length(p.indent).empty()) {
        add("indent:true");
        add("header-includes:\\setlength{\\parindent}{" + length(p.indent) + "}");
    }
    return v;
}

std::vector<std::string> legacy_variables(std::string_view norm) {
    static const std::vector<std::pair<std::string_view, std::vector<std::string_view>>> kLegacy = {
        {"abnt", {"geometry:top=3cm,bottom=2cm,left=3cm,right=2cm", "fontsize:12pt", "linestretch:1.5"}},
        {"associacao-brasileira-de-normas-tecnicas",
         {"geometry:top=3cm,bottom=2cm,left=3cm,right=2cm", "fontsize:12pt", "linestretch:1.5"}},
        {"apa", {"geometry:margin=1in", "fontsize:12pt", "linestretch:2"}}};
    std::vector<std::string> out = {"-V", "papersize:a4"};
    const std::string n = text::plain(norm);
    for (const auto& [name, values] : kLegacy)
        if (name == n)
            for (const std::string_view v : values) out.insert(out.end(), {"-V", std::string(v)});
    return out;
}

std::vector<Check> check(const Workspace& w, const std::string& project, const Profile& p, std::string_view slug) {
    const scriptorium::Work work = scriptorium::work(w, project, slug);
    const scriptorium::Manuscript m = scriptorium::compile(w, project, scriptorium::work_address(slug));
    std::vector<const scriptorium::Section*> in;
    for (const scriptorium::Section& s : work.sections)
        if (s.included && !s.missing && (scriptorium::manuscript_path(s.path) || scriptorium::fragment_address(s.path)))
            in.push_back(&s);
    // A part is the text of its format or, where the work has none, a text whose title names it: most works have
    // the introduction as a chapter called "Introdução" and the abstract as a section called "Abstract".
    const auto titles = [](const std::string& form) -> std::vector<std::string_view> {
        if (form == "introducao") return {"introducao", "introduction", "introduccion"};
        if (form == "conclusao")
            return {"conclusao", "conclusoes", "consideracoes finais", "conclusion", "conclusions", "conclusiones"};
        if (form == "resumo") return {"resumo"};
        if (form == "resumo-estrangeiro") return {"abstract", "resumen", "resume", "riassunto", "zusammenfassung"};
        if (form == "agradecimentos") return {"agradecimentos", "acknowledgements", "acknowledgments"};
        if (form == "referencias") return {"referencias", "references", "referencias bibliograficas", "bibliografia"};
        return {};
    };
    const auto of_form = [&](const std::string& form) {
        std::vector<const scriptorium::Section*> out, titled;
        const auto named = titles(form);
        for (const scriptorium::Section* s : in)
            if (s->editorial_role() == form)
                out.push_back(s);
            else if (std::find(named.begin(), named.end(), text::plain(text::trim(s->title))) != named.end())
                titled.push_back(s);
        return out.empty() ? titled : out;
    };
    const auto& ed = work.editorial;
    const auto lang = text::fold(ed.language.substr(0, ed.language.find('-')));
    const auto from_ficha = [&](const std::string& form) {
        return !ed.abstract.empty() && form == (lang.empty() || lang == "pt" ? "resumo" : "resumo-estrangeiro");
    };
    const auto where = [&](const scriptorium::Section* s, const std::string& form) {
        return s->path + (s->editorial_role() == form ? "" : ", pelo título");
    };
    std::vector<Check> out;
    for (const Json& r : p.rules.items()) {
        Check c{r.str("id"), r.str("texto"), "automática", "", ""};
        const std::string type = r.str("tipo", "manual"), form = r.str("formato");
        const long long min = r.num("min", -1), max = r.num("max", -1);
        const auto bounds = [&](long long n) {
            return (min >= 0 && n < min)   ? "o mínimo é " + std::to_string(min)
                   : (max >= 0 && n > max) ? "o máximo é " + std::to_string(max)
                                           : std::string();
        };
        if (!r.str("obra").empty() && r.str("obra") != work.kind) {
            c.result = "não se aplica";
            c.detail = "a regra é para " + r.str("obra") + "s";
        } else if (type == "secao") {
            const auto found = of_form(form);
            if (from_ficha(form)) {
                c.result = "cumpre";
                c.detail = "ficha editorial";
            } else if (!found.empty()) {
                c.result = "cumpre";
                c.detail = where(found.front(), form);
            } else {
                c.result = r.flag("obrigatoria") ? "viola" : "não se aplica";
                c.detail = r.flag("obrigatoria") ? "a obra não tem " + text::fold(label_of(form)) +
                                                       "; inclua um texto com esse formato, ou com esse título"
                                                 : "opcional; a obra não o tem";
            }
        } else if (type == "palavras-secao") {
            const auto found = of_form(form);
            if (from_ficha(form)) {
                const long words = count_words(ed.abstract);
                const auto wrong = bounds(words);
                c.result = wrong.empty() ? "cumpre" : "viola";
                c.detail = "ficha editorial: " + text::count(words, "palavra", "palavras") +
                           (wrong.empty() ? "" : "; " + wrong);
            } else if (found.empty()) {
                c.result = "não se aplica";
                c.detail = "a obra não tem " + text::fold(label_of(form));
            } else {
                c.result = "cumpre";
                for (const scriptorium::Section* s : found) {
                    // The words of the text, without its line of keywords: what a limit of an abstract counts.
                    const std::string raw = scriptorium::section_bytes(w, project, *s);
                    long words = scriptorium::compile(w, project, s->path).words;
                    if (const int k = keywords_line(raw)) words -= count_words(text::lines(raw)[size_t(k - 1)]);
                    const std::string wrong = bounds(words);
                    c.detail += (c.detail.empty() ? "" : "; ") + where(s, form) + ": " +
                                text::count(words, "palavra", "palavras") + (wrong.empty() ? "" : "; " + wrong);
                    if (!wrong.empty()) c.result = "viola";
                }
            }
        } else if (type == "palavras-obra") {
            const std::string wrong = bounds(m.words);
            c.result = wrong.empty() ? "cumpre" : "viola";
            c.detail = text::count(m.words, "palavra", "palavras") + (wrong.empty() ? "" : "; " + wrong);
        } else if (type == "palavras-chave") {
            const auto found = of_form(form);
            if (from_ficha(form)) {
                long count = 0;
                for (const auto& keyword : text::split(ed.keywords, ';')) count += !text::trim(keyword).empty();
                const auto wrong = bounds(count);
                c.result = count > 0 && wrong.empty() ? "cumpre" : "viola";
                c.detail = "ficha editorial: " + text::count(count, "palavra-chave", "palavras-chave") +
                           (wrong.empty() ? "" : "; " + wrong);
            } else if (found.empty()) {
                c.result = "não se aplica";
                c.detail = "a obra não tem " + text::fold(label_of(form));
            } else {
                c.result = "cumpre";
                for (const scriptorium::Section* s : found) {
                    const auto [count, line] = keywords_in(scriptorium::section_bytes(w, project, *s));
                    if (count < 0) {
                        c.result = "viola";
                        c.detail += (c.detail.empty() ? "" : "; ") + s->path + ": sem a linha de palavras-chave";
                        continue;
                    }
                    const std::string wrong = bounds(count);
                    if (!wrong.empty()) c.result = "viola";
                    c.detail += (c.detail.empty() ? "" : "; ") + s->path + ":" + std::to_string(line) + ": " +
                                std::to_string(count) + (wrong.empty() ? "" : "; " + wrong);
                }
            }
        } else if (type == "referencias") {
            std::set<std::string> cited;
            for (const scriptorium::Block& b : m.blocks)
                for (const markup::Token& t : markup::citation_groups(b.content)) {
                    if (t.kind == markup::Token::Citation) cited.insert(std::string(t.key));
                    if (t.kind == markup::Token::CiteGroup)
                        for (const std::string& k : markup::cited_keys(b.content.substr(t.at, t.length), false))
                            cited.insert(k);
                }
            const std::string wrong = bounds(static_cast<long long>(cited.size()));
            c.result = wrong.empty() ? "cumpre" : "viola";
            c.detail = text::count(static_cast<long>(cited.size()), "obra citada", "obras citadas") +
                       (wrong.empty() ? "" : "; " + wrong);
        } else if (type == "figuras-max" || type == "tabelas-max") {
            long n = 0;
            for (const scriptorium::Object& o : scriptorium::objects(m))
                n += o.kind == (type == "figuras-max" ? "Figura" : "Tabela");
            const std::string wrong = bounds(n);
            c.result = wrong.empty() ? "cumpre" : "viola";
            c.detail = std::to_string(n) + (wrong.empty() ? "" : "; " + wrong);
        } else if (type == "metadado") {
            c.result = !m.title.empty() && !m.authors.empty() ? "cumpre" : "viola";
            c.detail = m.title.empty()     ? "a obra não tem título"
                       : m.authors.empty() ? "a obra não tem autoria"
                                           : m.title;
        } else if (type == "anonimo") {
            const std::vector<anonimato::Term> terms = anonimato::terms_of(w, project);
            c.result = "cumpre";
            for (const scriptorium::Block& b : m.blocks)
                for (const anonimato::Hit& h : anonimato::scan_text(terms, b.origin.path, b.content)) {
                    c.result = "viola";
                    if (c.detail.size() < 400)
                        c.detail += (c.detail.empty() ? "" : "; ") + b.origin.path + ":" +
                                    std::to_string(b.origin.line + h.line - 1) + ": " + h.kind + " (" + h.found + ")";
                }
            if (c.result == "cumpre") c.detail = "nenhum nome da autoria no texto; confira à mão o que o texto revela";
        } else if (type == "layout") {
            c.kind = "aplicada na exportação";
            c.result = "aplicada";
            c.detail = "em LaTeX e PDF, por scriptorium exportar-manuscrito --perfil " + p.id +
                       "; em DOCX e ODT, só por um modelo de documento em Templates/Perfis/" + p.id + ".docx ou .odt";
        } else {
            c.kind = "manual";
            c.result = "conferir à mão";
            c.detail = r.str("como");
        }
        out.push_back(std::move(c));
    }
    return out;
}

std::vector<Command> commands() {
    const Option work = {"obra", "", "<obra>", "outra obra do projeto; a principal por padrão"};
    return {
        {"scriptorium perfis",
         "",
         "",
         "Lista os perfis de formatação: ABNT, APA, IEEE, Vancouver, Chicago, SBC, ACM, Abakós e os seus",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             Result r;
             r.heads = {"Perfil", "Nome", "Versão", "Estilo CSL", "Origem"};
             for (const Profile& p : profiles(c.workspace))
                 r.rows.push_back({p.id, p.name, p.version, p.csl, p.file.empty() ? "embutido" : p.file});
             const std::vector<Refused> wrong = refused(c.workspace);
             for (const Refused& x : wrong)
                 r.rows.push_back({x.id, "não pode ser usado: " + x.problem, "", "", x.file});
             if (!wrong.empty()) {
                 r.message = text::count(static_cast<long>(wrong.size()), "perfil seu não pode ser usado",
                                         "perfis seus não podem ser usados") +
                             ": " + wrong.front().file + ", " + wrong.front().problem + ".";
                 r.findings = true;
                 r.status = 1;
             }
             return r;
         }},
        {"scriptorium perfil mostra",
         "",
         "<perfil>",
         "Mostra a norma, a versão, onde foi lida e as regras de um perfil",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Profile p = profile(c.workspace, a.word(0));
             Result r;
             r.heads = {"Campo", "Valor"};
             for (const auto& [label, value] : std::vector<std::pair<std::string, std::string>>{
                      {"Nome", p.name},
                      {"Versão", p.version},
                      {"Norma", p.norm},
                      {"Fonte", p.source},
                      {"Consultada em", p.consulted},
                      {"Estilo CSL", p.csl},
                      {"Papel", p.paper},
                      {"Margens", text::join({p.top, p.bottom, p.left, p.right}, " ")},
                      {"Corpo", p.size},
                      {"Entrelinha", p.spacing},
                      {"Idioma", p.language}})
                 if (!text::trim(value).empty()) r.rows.push_back({label, value});
             for (const Json& rule : p.rules.items())
                 r.rows.push_back({"Regra " + rule.str("id"), rule.str("texto") + " (" + rule.str("tipo") + ")"});
             return r;
         }},
        {"scriptorium perfil confere",
         "",
         "<perfil>",
         "Ficha de conformidade da obra com um perfil: o que se conta, o que a exportação aplica e o que é à mão",
         {work},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Profile p = profile(c.workspace, a.word(0));
             const std::string slug = a.get("obra", std::string(scriptorium::kMainWork));
             Result r;
             r.heads = {"Regra", "Verificação", "Resultado", "Detalhe"};
             r.json = Json::array();
             int violations = 0, manual = 0, automatic = 0;
             for (const Check& x : check(c.workspace, c.need_project(), p, slug)) {
                 r.rows.push_back({x.text, x.kind, x.result, x.detail});
                 r.json.push(Json::object()
                                 .set("regra", x.rule)
                                 .set("texto", x.text)
                                 .set("verificacao", x.kind)
                                 .set("resultado", x.result)
                                 .set("detalhe", x.detail));
                 violations += x.result == "viola";
                 manual += x.result == "conferir à mão";
                 automatic += x.kind == "automática" && x.result != "não se aplica";
             }
             r.status = violations ? 1 : 0;
             r.findings = violations || manual;
             r.message = p.name + ", versão " + p.version + (p.norm.empty() ? "" : "; " + p.norm) +
                         ". Fonte: " + (p.source.empty() ? "não informada" : p.source) +
                         (p.consulted.empty() ? "" : " (consultada em " + p.consulted + ")") + ". " +
                         text::count(automatic, "regra conferida pelo Studium", "regras conferidas pelo Studium") +
                         ", " + text::count(violations, "violação", "violações") + "; " +
                         text::count(manual, "pede", "pedem") +
                         " conferência à mão. Esta ficha não certifica a "
                         "conformidade nem substitui a avaliação editorial.";
             return r;
         }},
        {"scriptorium perfil copia",
         "",
         "<perfil>",
         "Copia um perfil para Templates/Perfis, para ajustar às regras do seu destino",
         {{"como", "", "<id>", "o nome do perfil novo; o mesmo por padrão, que substitui o embutido"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Profile p = profile(c.workspace, a.word(0));
             const std::string id = a.has("como") ? check_id(a.get("como")) : p.id;
             std::string source;
             for (unsigned i = 0; i < embedded::kCount; ++i) {
                 const auto& [path, content] = embedded::kFiles[i];
                 if (path == "templates/perfis/" + p.id + ".json") source = std::string(content);
             }
             if (!p.file.empty()) source = files::read(files::join(c.workspace.root(), p.file));
             Json j = Json::parse(source);
             j.set("id", id).set("versao", p.version + "-local");
             const std::string rel = std::string(kOwn) + "/" + id + ".json";
             files::make_directories(files::join(c.workspace.root(), std::string(kOwn)));
             files::write_new(files::join(c.workspace.root(), rel), j.dump(2) + "\n");
             Result r;
             r.changed = true;
             r.message = "Perfil copiado para " + rel +
                         ": ajuste as regras e a versão; a fonte das regras é sua de "
                         "dizer no campo fonte.";
             return r;
         }},
    };
}

}  // namespace studium::perfis
