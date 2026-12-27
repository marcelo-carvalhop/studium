#include "core/revisao.hpp"
#include "core/alteracao.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

#include "base/csv.hpp"
#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/text.hpp"
#include "core/scriptorium.hpp"
#include "core/workspace.hpp"

namespace studium::revisao {

namespace {

const std::set<std::string> kCategories = {"redação", "conteúdo", "método", "referência", "formatação", "outro"};

std::string collapsed(std::string_view s) {
    std::string out;
    bool space = false;
    for (char ch : s) {
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
            space = !out.empty();
            continue;
        }
        if (space) out += ' ';
        space = false;
        out += ch;
    }
    return out;
}

// The file a target is read in: a text of the Scriptorium, or the main file of a publication of the Praesentatio.
std::string file_of(const std::string& root, const std::string& target) {
    if (text::starts_with(target, "Praesentatio/publicados/")) {
        const files::Loaded l = files::load(files::safe(root, target + "/manifesto.json"), 4u << 20);
        if (!l.ok()) throw Error("Publicação não encontrada: " + target + ".");
        const Json m = Json::parse(l.bytes);
        const std::string format = m.str("formato") == "pdf" ? "tex" : m.str("formato");
        return target + "/" + (m.flag("anonimo") ? "envio/" : "") + m.str("pacote") + "." + format;
    }
    if (!scriptorium::manuscript_path(target))
        throw Error("O comentário vai num texto do Scriptorium ou numa publicação da Praesentatio: " + target + ".");
    return target;
}

std::vector<std::string> read_lines(const std::string& root, const std::string& file) {
    const files::Loaded l = files::load(files::safe(root, file), files::kMaxText);
    if (!l.ok()) throw Error("Arquivo não encontrado: " + file + ".");
    return text::lines(l.bytes);
}

std::string section_above(const std::vector<std::string>& lines, int line) {
    for (int i = std::min(line, int(lines.size())) - 1; i >= 0; --i) {
        const std::string t = text::trim(lines[size_t(i)]);
        if (text::starts_with(t, "* ") || text::starts_with(t, "** ") || text::starts_with(t, "# ") ||
            text::starts_with(t, "## "))
            return text::trim(t.substr(t.find(' ')));
        if (text::starts_with(t, "\\section{") || text::starts_with(t, "\\subsection{"))
            return t.substr(t.find('{') + 1, t.rfind('}') - t.find('{') - 1);
    }
    return {};
}

constexpr std::string_view kFormat = "studium-comentarios";

// The comments of a project: {"formato": "studium-comentarios", "versao_formato": 1, "comentarios": [...]}. One of
// a newer Studium is read and never written; the fields this one does not know stay in every change.
Json load(const std::string& root, files::Loaded* before = nullptr) {
    const files::Loaded l = files::load_for_change(files::safe(root, kFile));
    if (before) *before = l;
    if (l.missing()) return Json::array();
    const Json j = Json::parse(l.bytes);
    const Json* list = j.find("comentarios");
    if (j.str("formato") != kFormat || !list || list->kind() != Json::Kind::Array)
        throw Error("Comentários ilegíveis: " + std::string(kFile) + ".");
    return *list;
}

Comment decode(const Json& j) {
    Comment c;
    if (j.is_object()) c.kept = j;
    c.id = j.str("id");
    c.target = j.str("alvo");
    c.file = j.str("arquivo");
    c.line = int(j.num("linha"));
    c.excerpt = j.str("trecho");
    c.section = j.str("secao");
    c.author = j.str("autor");
    c.date = j.str("data");
    c.category = j.str("categoria", "outro");
    c.state = j.str("estado", "aberto");
    c.text = j.str("texto");
    c.response = j.str("resposta");
    c.responded_by = j.str("respondido_por");
    c.responded_on = j.str("respondido_em");
    c.evidence = j.str("evidencia");
    c.internal = j.str("nota_interna");
    c.recorded_by = j.str("registrado_por");
    return c;
}

Json encode(const Comment& c) {
    Json j = c.kept;
    return j.set("id", c.id)
        .set("alvo", c.target)
        .set("arquivo", c.file)
        .set("linha", c.line)
        .set("trecho", c.excerpt)
        .set("secao", c.section)
        .set("autor", c.author)
        .set("data", c.date)
        .set("categoria", c.category)
        .set("estado", c.state)
        .set("texto", c.text)
        .set("resposta", c.response)
        .set("respondido_por", c.responded_by)
        .set("respondido_em", c.responded_on)
        .set("evidencia", c.evidence)
        .set("nota_interna", c.internal)
        .set("registrado_por", c.recorded_by);
}

std::string root_of(Context& c) { return c.workspace.project_path(c.need_project()); }

void save(Context& c, const std::vector<Comment>& all, const files::Loaded& before, const std::string& why) {
    const std::string root = root_of(c);
    Json top = Json::object();
    if (before.ok()) {
        top = Json::parse(before.bytes);
        if (top.num("versao_formato", 0) > 1)
            throw Error("Os comentários em " + std::string(kFile) +
                        " são de um Studium mais novo: este os mostra, mas não os altera.");
    }
    Json out = Json::array();
    for (const Comment& x : all) out.push(encode(x));
    top.set("formato", std::string(kFormat)).set("versao_formato", 1).set("comentarios", std::move(out));
    const std::string file = files::safe(root, kFile);
    files::make_directories(files::parent(file));
    files::replace(file, top.dump(2) + "\n", before);
    record_change(c, "Revisão: " + why, {std::string(kFile)});
}

std::vector<Comment> all_of(const Json& j) {
    std::vector<Comment> out;
    for (const Json& x : j.items()) out.push_back(decode(x));
    return out;
}

Comment& find(std::vector<Comment>& all, const std::string& id) {
    for (Comment& x : all)
        if (x.id == text::trim(id)) return x;
    throw Error("Comentário não encontrado: " + id + ". Consulte scriptorium comentarios.");
}

std::string next_id(const std::vector<Comment>& all) {
    int n = 0;
    for (const Comment& x : all)
        if (x.id.size() == 5 && x.id[0] == 'c') n = std::max(n, std::atoi(x.id.c_str() + 1));
    char id[16];
    std::snprintf(id, sizeof id, "c%04d", n + 1);
    return id;
}

// A new comment, its passage checked where it is said to be: never a guess of where it might be.
Comment make(const std::string& root, const std::string& target, int line, std::string excerpt, const std::string& said,
             const std::string& category, const std::string& author, const std::string& recorder) {
    Comment c;
    c.target = target;
    c.file = file_of(root, target);
    const std::vector<std::string> lines = read_lines(root, c.file);
    if (line < 1 || size_t(line) > lines.size()) throw Error("Linha fora do texto: " + std::to_string(line) + ".");
    c.line = line;
    c.excerpt = collapsed(excerpt.empty() ? lines[size_t(line - 1)] : excerpt);
    if (c.excerpt.empty())
        throw Error("A linha " + std::to_string(line) + " está vazia: indique o trecho com --trecho.");
    if (collapsed(lines[size_t(line - 1)]).find(c.excerpt) == std::string::npos)
        throw Error("O trecho não está na linha " + std::to_string(line) + " de " + c.file + ".");
    c.section = section_above(lines, line);
    c.text = text::trim(said);
    if (c.text.empty()) throw Error("Comentário vazio: --texto.");
    c.category = category.empty() ? "outro" : category;
    if (!kCategories.count(c.category))
        throw Error("Categoria: redação, conteúdo, método, referência, formatação ou outro.");
    c.author = author.empty() ? recorder : single_line(author, "Autor", 160);
    c.recorded_by = recorder;
    c.date = iso_now();
    return c;
}

std::string target_of(const Context& c, const std::string& word) {
    std::string t = text::trim(word);
    while (!t.empty() && t.back() == '/') t.pop_back();
    (void)c;
    return t;
}

}  // namespace

std::vector<Comment> list(const std::string& root) { return all_of(load(root)); }

Anchor anchor(const std::string& root, const Comment& c, std::string_view file) {
    const std::string where = file.empty() ? c.file : std::string(file);
    std::vector<std::string> lines;
    try {
        lines = read_lines(root, where);
    } catch (const Error&) {
        return {"deslocado", 0};
    }
    std::vector<int> found;
    for (size_t i = 0; i < lines.size(); ++i)
        if (collapsed(lines[i]).find(c.excerpt) != std::string::npos) found.push_back(int(i + 1));
    if (found.empty()) return {"deslocado", 0};
    int best = found.front();
    for (int n : found)
        if (std::abs(n - c.line) < std::abs(best - c.line)) best = n;
    return {best == c.line && where == c.file ? "no lugar" : "movido", best};
}

std::vector<Command> commands() {
    const std::vector<Option> author = {
        {"autor", "", "<nome>", "quem fez o comentário; a autoria do Studium por padrão"}};
    return {
        {"scriptorium comentario novo",
         "praesentatio parecer novo",
         "<alvo> <linha>",
         "Registra um comentário de revisão num trecho de um texto ou de uma publicação; fica fora do texto",
         {{"texto", "", "<texto>", "o comentário"},
          {"trecho", "", "<trecho>", "a parte da linha a que se refere; a linha inteira por padrão"},
          {"categoria", "", "<categoria>", "redação, conteúdo, método, referência, formatação ou outro"},
          author[0]},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c);
             files::Loaded before;
             std::vector<Comment> all = all_of(load(root, &before));
             Comment x =
                 make(root, target_of(c, a.word(0)), std::atoi(a.word(1).c_str()), a.get("trecho"), a.get("texto"),
                      text::fold(a.get("categoria")), a.get("autor"), c.workspace.setting("author"));
             x.id = next_id(all);
             all.push_back(x);
             save(c, all, before, "comentário " + x.id + " em " + x.file);
             Result r;
             r.changed = true;
             r.message = "Comentário " + x.id + " em " + x.file + ":" + std::to_string(x.line) + ". Fica em " +
                         std::string(kFile) + ", fora do texto: não sai na exportação.";
             return r;
         }},
        {"scriptorium comentarios",
         "praesentatio pareceres",
         "[alvo]",
         "Lista os comentários de revisão, com o lugar do trecho agora: no lugar, movido ou deslocado",
         {{"contra", "", "<arquivo>", "procura os trechos noutro texto ou publicação: a versão seguinte"},
          {"estado", "", "<estado>", "só os abertos, respondidos ou resolvidos"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c);
             const std::string target = target_of(c, a.word(0));
             const std::string against = a.has("contra") ? file_of(root, target_of(c, a.get("contra"))) : std::string();
             Result r;
             r.heads = {"Id", "Estado", "Trecho", "Local", "Autor", "Comentário"};
             r.json = Json::array();
             for (const Comment& x : list(root)) {
                 if (!target.empty() && x.target != target) continue;
                 if (a.has("estado") && text::plain(x.state) != text::plain(a.get("estado"))) continue;
                 const Anchor now = anchor(root, x, against);
                 const std::string where =
                     (against.empty() ? x.file : against) + (now.line ? ":" + std::to_string(now.line) : "");
                 r.rows.push_back({x.id, x.state, now.state, where, x.author, text::clip(x.text, 60)});
                 r.json.push(encode(x).set("ancora", now.state).set("linha_agora", now.line));
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhum comentário.";
             }
             return r;
         }},
        {"scriptorium comentario responde",
         "praesentatio parecer responde",
         "<id>",
         "Responde a um comentário; a resposta e a evidência saem na exportação das respostas",
         {{"texto", "", "<texto>", "a resposta"},
          {"evidencia", "", "<evidência>", "o que a sustenta: versão, referência"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             files::Loaded before;
             std::vector<Comment> all = all_of(load(root_of(c), &before));
             Comment& x = find(all, a.word(0));
             x.response = text::trim(a.get("texto"));
             if (x.response.empty()) throw Error("Resposta vazia: --texto.");
             x.evidence = text::trim(a.get("evidencia", x.evidence));
             x.responded_by = c.workspace.setting("author");
             x.responded_on = iso_now();
             if (x.state == "aberto") x.state = "respondido";
             save(c, all, before, "resposta a " + x.id);
             Result r;
             r.changed = true;
             r.message = x.id + " respondido.";
             return r;
         }},
        {"scriptorium comentario resolve",
         "praesentatio parecer resolve",
         "<id>",
         "Marca o comentário como resolvido; ele continua registrado",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             files::Loaded before;
             std::vector<Comment> all = all_of(load(root_of(c), &before));
             Comment& x = find(all, a.word(0));
             x.state = "resolvido";
             save(c, all, before, x.id + " resolvido");
             Result r;
             r.changed = true;
             r.message = x.id + " resolvido.";
             return r;
         }},
        {"scriptorium comentario reabre",
         "",
         "<id>",
         "Reabre um comentário resolvido",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             files::Loaded before;
             std::vector<Comment> all = all_of(load(root_of(c), &before));
             Comment& x = find(all, a.word(0));
             x.state = x.response.empty() ? "aberto" : "respondido";
             save(c, all, before, x.id + " reaberto");
             Result r;
             r.changed = true;
             r.message = x.id + " reaberto.";
             return r;
         }},
        {"scriptorium comentario reancora",
         "praesentatio parecer reancora",
         "<id> <linha>",
         "Liga de novo o comentário a um trecho, por quem leu: noutra linha ou noutro texto",
         {{"arquivo", "", "<alvo>", "outro texto ou publicação; o mesmo por padrão"},
          {"trecho", "", "<trecho>", "a parte da linha; a linha inteira por padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c);
             files::Loaded before;
             std::vector<Comment> all = all_of(load(root, &before));
             Comment& x = find(all, a.word(0));
             const std::string target = a.has("arquivo") ? target_of(c, a.get("arquivo")) : x.target;
             const Comment fresh = make(root, target, std::atoi(a.word(1).c_str()), a.get("trecho"), x.text, x.category,
                                        x.author, c.workspace.setting("author"));
             x.target = fresh.target;
             x.file = fresh.file;
             x.line = fresh.line;
             x.excerpt = fresh.excerpt;
             x.section = fresh.section;
             save(c, all, before, x.id + " ligado de novo a " + x.file);
             Result r;
             r.changed = true;
             r.message = x.id + " agora em " + x.file + ":" + std::to_string(x.line) + ".";
             return r;
         }},
        {"scriptorium comentario nota",
         "",
         "<id>",
         "Anota algo seu sobre o comentário; a nota nunca sai na exportação",
         {{"texto", "", "<texto>", "a nota interna"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             files::Loaded before;
             std::vector<Comment> all = all_of(load(root_of(c), &before));
             Comment& x = find(all, a.word(0));
             x.internal = text::trim(a.get("texto"));
             save(c, all, before, "nota interna em " + x.id);
             Result r;
             r.changed = true;
             r.message = "Nota interna em " + x.id + ": fica só no projeto.";
             return r;
         }},
        {"scriptorium comentario importa", "praesentatio parecer importa", "<alvo> <arquivo.csv>",
         "Traz os comentários de um parecer: CSV com linha, trecho, comentario e, se houver, categoria e autor", author,
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c);
             const std::string target = target_of(c, a.word(0));
             const files::Loaded raw = files::load(a.word(1), files::kMaxText);
             if (!raw.ok()) throw Error("Arquivo não encontrado: " + a.word(1) + ".");
             const csv::Rows rows = csv::parse(raw.bytes);
             if (rows.empty()) throw Error("Parecer vazio.");
             std::map<std::string, size_t> col;
             for (size_t i = 0; i < rows[0].size(); ++i) col[text::plain(text::trim(rows[0][i]))] = i;
             for (const char* need : {"linha", "comentario"})
                 if (!col.count(need)) throw Error("O parecer precisa das colunas linha e comentario.");
             files::Loaded before;
             std::vector<Comment> all = all_of(load(root, &before));
             const auto cell = [&](const std::vector<std::string>& row, const char* name) {
                 const auto it = col.find(name);
                 return it == col.end() || it->second >= row.size() ? std::string() : text::trim(row[it->second]);
             };
             int added = 0;
             for (size_t i = 1; i < rows.size(); ++i) {
                 Comment x = make(root, target, std::atoi(cell(rows[i], "linha").c_str()), cell(rows[i], "trecho"),
                                  cell(rows[i], "comentario"), text::fold(cell(rows[i], "categoria")),
                                  cell(rows[i], "autor").empty() ? a.get("autor") : cell(rows[i], "autor"),
                                  c.workspace.setting("author"));
                 x.id = next_id(all);
                 all.push_back(x);
                 ++added;
             }
             save(c, all, before, "parecer importado em " + target);
             Result r;
             r.changed = true;
             r.message = text::count(added, "comentário importado", "comentários importados") + " para " + target +
                         ". O projeto não foi aberto a ninguém: o parecer veio num arquivo.";
             return r;
         }},
        {"scriptorium comentario exporta",
         "praesentatio parecer exporta",
         "[alvo]",
         "Escreve as respostas escolhidas num arquivo para enviar; as notas internas nunca vão",
         {{"estado", "", "<estado>", "respondido, resolvido; padrão: os que têm resposta"},
          {"ids", "", "<c0001,c0002>", "só estes comentários"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c);
             const std::string target = target_of(c, a.word(0));
             std::set<std::string> ids;
             for (const std::string& id : text::split(a.get("ids"), ','))
                 if (!text::trim(id).empty()) ids.insert(text::trim(id));
             std::string out = "# Respostas aos comentários\n\n";
             int n = 0;
             for (const Comment& x : list(root)) {
                 if (!target.empty() && x.target != target) continue;
                 if (!ids.empty() && !ids.count(x.id)) continue;
                 if (a.has("estado") ? text::plain(x.state) != text::plain(a.get("estado")) : x.response.empty())
                     continue;
                 ++n;
                 out += "## " + x.id + " — " + x.category + ", " + x.author + "\n\n";
                 out += "> " + x.excerpt + "\n\n" + (x.section.empty() ? "" : "Seção: " + x.section + "\n\n");
                 out += "Comentário: " + x.text + "\n\n";
                 if (!x.response.empty()) out += "Resposta: " + x.response + "\n\n";
                 if (!x.evidence.empty()) out += "Evidência: " + x.evidence + "\n\n";
                 out += "Situação: " + x.state + "\n\n";
             }
             if (n == 0) throw Error("Nenhuma resposta a exportar com esses critérios.");
             const std::string rel = "Scriptorium/Exportacoes/respostas-" + Moment::now().date.iso() + ".md";
             const std::string file = files::safe(root, rel);
             files::make_directories(files::parent(file));
             files::write_atomic(file, out);
             record_change(c, "Revisão: respostas exportadas", {rel});
             Result r;
             r.changed = true;
             r.message = text::count(n, "resposta", "respostas") + " em " + rel + ", sem as notas internas.";
             return r;
         }},
    };
}

}  // namespace studium::revisao
