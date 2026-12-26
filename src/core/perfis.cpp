#include "core/perfis.hpp"

#include <algorithm>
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

}  // namespace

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
    const std::string folder = files::join(w.root(), std::string(kOwn));
    for (const files::Entry& e : files::list(folder)) {
        if (!e.regular || e.link || files::extension(e.name) != ".json" || e.size > files::kMaxText) continue;
        try {
            Profile p = decode(Json::parse(files::read(files::join(folder, e.name))), std::string(kOwn) + "/" + e.name);
            if (p.id.empty()) p.id = files::stem(e.name);
            const auto same = std::find_if(out.begin(), out.end(), [&](const Profile& x) { return x.id == p.id; });
            if (same != out.end())
                *same = std::move(p);  // the person's copy replaces the built-in one
            else
                out.push_back(std::move(p));
        } catch (const std::exception&) {}
    }
    std::sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.id < b.id; });
    return out;
}

Profile profile(const Workspace& w, std::string_view id) {
    for (Profile& p : profiles(w))
        if (p.id == text::slug(id)) return p;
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
