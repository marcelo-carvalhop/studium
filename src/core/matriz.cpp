// Literature matrices (BIB-001): tables whose rows are references of the catalogue, chosen one by one, and whose
// columns the person names. Every cell is written by the person: a short text, or a link to the note where the long
// text is (nota:<id>), with the evidence behind it. A reference retired from the catalogue, or a row taken out of the
// matrix, keeps what was written about it. One file per matrix, Bibliotheca/Matrizes/<id>.json.
#include "core/matriz.hpp"

#include <algorithm>
#include <map>
#include <set>

#include "base/csv.hpp"
#include "base/date.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/alteracao.hpp"
#include "core/bibliotheca.hpp"
#include "core/notae.hpp"

namespace studium::matriz {
namespace {

using bib::Record;

std::string root(Context& c) {
    c.project = c.need_project();
    return c.workspace.project_path(c.project);
}

constexpr const char* kFolder = "Bibliotheca/Matrizes";
constexpr size_t kCell = 500;

std::string file_of(const std::string& id) { return std::string(kFolder) + "/" + id + ".json"; }

struct Matrix {
    std::string id, title, created;
    std::vector<std::pair<std::string, std::string>> columns;  // id, label
    struct Row {
        std::string key, added;
        bool out = false;  // taken out of the matrix, kept
        std::map<std::string, std::string> cells, evidence;
    };
    std::vector<Row> rows;
    Json extra = Json::object();  // what a newer version wrote and this one does not know: kept
};

Matrix parse(const Json& j) {
    if (j.str("formato") != "studium-matriz") throw Error("não é uma matriz de literatura");
    if (j.num("versao_formato", 0) > 1) throw Error("é de um Studium mais novo");
    Matrix m;
    m.id = j.str("id");
    m.title = j.str("titulo");
    m.created = j.str("criada");
    if (const Json* cols = j.find("colunas"); cols && cols->kind() == Json::Kind::Array)
        for (const Json& c : cols->items()) m.columns.emplace_back(c.str("id"), c.str("rotulo"));
    if (const Json* rows = j.find("linhas"); rows && rows->kind() == Json::Kind::Array)
        for (const Json& r : rows->items()) {
            Matrix::Row row;
            row.key = r.str("chave");
            row.added = r.str("incluida");
            row.out = r.flag("retirada");
            if (const Json* cells = r.find("celulas"); cells && cells->is_object())
                for (const auto& [k, v] : cells->members()) row.cells[k] = v.text();
            if (const Json* ev = r.find("evidencias"); ev && ev->is_object())
                for (const auto& [k, v] : ev->members()) row.evidence[k] = v.text();
            m.rows.push_back(std::move(row));
        }
    for (const auto& [k, v] : j.members())
        if (k != "formato" && k != "versao_formato" && k != "id" && k != "titulo" && k != "criada" && k != "colunas" &&
            k != "linhas")
            m.extra.set(k, v);
    return m;
}

Json dump(const Matrix& m) {
    Json cols = Json::array(), rows = Json::array();
    for (const auto& [id, label] : m.columns) cols.push(Json::object().set("id", id).set("rotulo", label));
    for (const Matrix::Row& r : m.rows) {
        Json cells = Json::object(), ev = Json::object();
        for (const auto& [k, v] : r.cells) cells.set(k, v);
        for (const auto& [k, v] : r.evidence) ev.set(k, v);
        Json row =
            Json::object().set("chave", r.key).set("incluida", r.added).set("celulas", cells).set("evidencias", ev);
        if (r.out) row.set("retirada", true);
        rows.push(std::move(row));
    }
    Json j = Json::object()
                 .set("formato", "studium-matriz")
                 .set("versao_formato", 1)
                 .set("id", m.id)
                 .set("titulo", m.title)
                 .set("criada", m.created)
                 .set("colunas", cols)
                 .set("linhas", rows);
    for (const auto& [k, v] : m.extra.members()) j.set(k, v);
    return j;
}

Matrix load(Context& c, const std::string& id, files::Loaded* raw) {
    const std::string r = root(c);
    const std::string safe_id = text::slug(id);
    if (safe_id.empty() || safe_id != id) throw UsageError("Matriz: o identificador que matriz lista mostra.");
    *raw = files::load_for_change(files::safe(r, file_of(id)), 8u << 20);
    if (raw->missing()) throw Error("Matriz não encontrada: " + id + ". matriz lista mostra as do projeto.");
    try {
        return parse(Json::parse_strict(raw->bytes));
    } catch (const Error& e) {
        throw Error(file_of(id) + " não pôde ser lida: " + e.what() + ". Nada foi alterado.");
    }
}
void store(Context& c, const Matrix& m, const files::Loaded& before, const std::string& what) {
    const std::string r = root(c);
    files::make_directories(files::safe(r, kFolder));
    files::replace(files::safe(r, file_of(m.id)), dump(m).dump() + "\n", before);
    record_change(c, "Bibliotheca: matriz " + m.id + " — " + what, {file_of(m.id)});
}
std::string column_of(const Matrix& m, std::string_view written) {
    const std::string w = text::plain(text::trim(written));
    for (const auto& [id, label] : m.columns)
        if (w == id || w == text::plain(label)) return id;
    throw UsageError("Coluna desconhecida: " + std::string(written) + ". Colunas: " + [&] {
        std::vector<std::string> names;
        for (const auto& [id, label] : m.columns) names.push_back(label);
        return text::join(names, ", ");
    }() + ".");
}
Matrix::Row* row_of(Matrix& m, const std::string& key) {
    for (Matrix::Row& r : m.rows)
        if (r.key == key) return &r;
    return nullptr;
}

Result create(Context& c, const Arguments& a) {
    const std::string r = root(c);
    const std::string title = text::trim(a.rest());
    if (title.empty() || title.size() > 200 || text::has_control(title))
        throw UsageError("Título da matriz: uma linha.");
    Matrix m;
    m.id = text::slug(a.get("id", title));
    if (m.id.empty()) throw UsageError("Identificador da matriz: letras e números.");
    m.title = title;
    m.created = iso_now();
    const std::string columns = a.get("colunas", "Tema;Questão;Metodologia;Amostra;Resultados;Limitações;Crítica");
    for (const std::string& col : text::split(columns, ';')) {
        const std::string label = text::trim(col);
        if (label.empty()) continue;
        const std::string id = text::slug(label);
        if (id.empty() || std::any_of(m.columns.begin(), m.columns.end(), [&](auto& x) { return x.first == id; }))
            throw UsageError("Coluna repetida ou sem letras: " + label + ".");
        m.columns.emplace_back(id, label);
    }
    if (m.columns.empty()) throw UsageError("Diga as colunas: --colunas \"Tema;Método;Resultados\".");
    const std::string target = files::safe(r, file_of(m.id));
    if (files::exists(target)) throw Error("Já existe a matriz " + m.id + ".");
    files::make_directories(files::safe(r, kFolder));
    files::write_new(target, dump(m).dump() + "\n");
    record_change(c, "Bibliotheca: matriz " + m.id + " criada", {file_of(m.id)});
    Result x;
    x.changed = true;
    x.message = "Matriz criada: " + m.id + ", com " + text::count(m.columns.size(), "coluna", "colunas") +
                ". As linhas entram uma a uma: matriz inclui " + m.id + " <chave>.";
    return x;
}

Result list_matrices(Context& c, const Arguments&) {
    const std::string r = root(c);
    Result x;
    x.heads = {"Matriz", "Título", "Referências", "Colunas"};
    x.json = Json::array();
    for (const files::Entry& f : files::list(files::safe(r, kFolder))) {
        if (!f.regular || files::extension(f.name) != ".json") continue;
        const files::Loaded l = files::load(files::safe(r, std::string(kFolder) + "/" + f.name), 8u << 20);
        try {
            const Matrix m = parse(Json::parse_strict(l.bytes));
            const long in = std::count_if(m.rows.begin(), m.rows.end(), [](auto& row) { return !row.out; });
            x.rows.push_back({m.id, m.title, std::to_string(in), std::to_string(m.columns.size())});
            x.json.push(Json::object().set("id", m.id).set("titulo", m.title).set("referencias", in));
        } catch (const Error& e) {
            x.rows.push_back({files::stem(f.name), "ilegível: " + std::string(e.what()), "", ""});
        }
    }
    x.message = x.rows.empty()
                    ? "Nenhuma matriz. Para criar: matriz nova \"Revisão\" --colunas \"Tema;Método;Resultados\""
                    : "";
    return x;
}

Result include(Context& c, const Arguments& a) {
    files::Loaded raw;
    Matrix m = load(c, a.word(0), &raw);
    std::vector<std::string> added;
    for (size_t i = 1; i < a.words.size(); ++i) {
        const Record rec = bib::get(c.workspace, c.project, a.words[i]);
        if (rec.legacy) throw Error(rec.key + " é um registro legado: adote-o antes (referencia adota).");
        if (Matrix::Row* r = row_of(m, rec.key)) {
            if (!r->out) throw Error(rec.key + " já está na matriz.");
            r->out = false;
        } else
            m.rows.push_back({rec.key, iso_now(), false, {}, {}});
        added.push_back(rec.key);
    }
    if (added.empty()) throw UsageError("Diga as chaves: matriz inclui " + m.id + " <chave>...");
    store(c, m, raw, "inclusão de " + text::join(added, ", "));
    Result x;
    x.changed = true;
    x.message = text::count(added.size(), "referência incluída", "referências incluídas") + " em " + m.id + ".";
    return x;
}

Result take_out(Context& c, const Arguments& a, bool out) {
    files::Loaded raw;
    Matrix m = load(c, a.word(0), &raw);
    Matrix::Row* r = row_of(m, a.word(1));
    if (!r) throw Error(a.word(1) + " não está na matriz " + m.id + ".");
    if (r->out == out) throw Error(a.word(1) + (out ? " já está fora da matriz." : " já está na matriz."));
    r->out = out;
    store(c, m, raw, (out ? "retirada de " : "volta de ") + r->key);
    Result x;
    x.changed = true;
    x.message = out ? r->key + " saiu da matriz; o que foi escrito sobre ela fica, e volta com matriz restaura."
                    : r->key + " voltou à matriz, com o que tinha.";
    return x;
}

Result define(Context& c, const Arguments& a) {
    files::Loaded raw;
    Matrix m = load(c, a.word(0), &raw);
    Matrix::Row* r = row_of(m, a.word(1));
    if (!r) throw Error(a.word(1) + " não está na matriz " + m.id + ": matriz inclui " + m.id + " " + a.word(1));
    const std::string column = column_of(m, a.word(2));
    std::string value = text::trim(
        a.words.size() > 3 ? text::join(std::vector<std::string>(a.words.begin() + 3, a.words.end()), " ") : "");
    if (text::has_control(value) || value.find('\n') != std::string::npos)
        throw UsageError("Uma célula tem uma linha; o texto longo vai numa nota, ligada com --nota <id>.");
    if (value.size() > kCell)
        throw UsageError("Uma célula tem até 500 caracteres; o texto longo vai numa nota, ligada com --nota <id>.");
    if (a.has("nota")) {
        const notae::Note n = notae::get(c.workspace, c.project, a.get("nota"));
        r->evidence[column] = "nota:" + n.id + (n.page.empty() ? "" : " (" + n.page + ")");
    }
    if (a.has("limpa")) {
        r->cells.erase(column);
        r->evidence.erase(column);
    } else if (!value.empty())
        r->cells[column] = value;
    else if (!a.has("nota"))
        throw UsageError("Diga o texto da célula, --nota <id>, ou --limpa.");
    store(c, m, raw, "célula " + r->key + "/" + column);
    Result x;
    x.changed = true;
    x.message = "Célula de " + r->key + " em " + column + (a.has("limpa") ? " limpa." : " escrita.");
    return x;
}

Result add_column(Context& c, const Arguments& a) {
    files::Loaded raw;
    Matrix m = load(c, a.word(0), &raw);
    const std::string label = text::trim(a.word(1));
    const std::string id = text::slug(label);
    if (id.empty()) throw UsageError("Diga o nome da coluna.");
    if (std::any_of(m.columns.begin(), m.columns.end(), [&](auto& x) { return x.first == id; }))
        throw Error("A matriz já tem a coluna " + label + ".");
    m.columns.emplace_back(id, label);
    store(c, m, raw, "coluna " + label);
    Result x;
    x.changed = true;
    x.message = "Coluna " + label + " acrescentada a " + m.id + ".";
    return x;
}

// The table as it is shown and exported: the key, the reference's title, then the columns, in the order of the
// matrix (or by a column), with the rows a filter keeps.
csv::Rows table_of(Context& c, const Matrix& m, const Arguments& a, std::vector<std::string>* notes) {
    std::map<std::string, Record> refs;
    for (Record& r : bib::list(c.workspace, c.project)) refs[r.key] = std::move(r);
    csv::Rows rows;
    std::vector<std::string> head = {"chave", "referência"};
    for (const auto& [id, label] : m.columns) head.push_back(label);
    std::vector<std::vector<std::string>> body;
    std::string filter_column, filter_text;
    if (a.has("filtro")) {
        const std::string f = a.get("filtro");
        const auto eq = f.find('=');
        if (eq == std::string::npos) throw UsageError("Filtro: coluna=texto.");
        filter_column = column_of(m, f.substr(0, eq));
        filter_text = text::plain(f.substr(eq + 1));
    }
    int retired = 0;
    for (const Matrix::Row& r : m.rows) {
        if (r.out && !a.has("retiradas")) continue;
        const auto ref = refs.find(r.key);
        std::string title = ref == refs.end() ? "(fora do catálogo)" : ref->second.get("title");
        if (ref != refs.end() && ref->second.retired()) {
            title += " (retirada do catálogo)";
            ++retired;
        }
        if (r.out) title += " (fora da matriz)";
        std::vector<std::string> line = {r.key, title};
        for (const auto& [id, label] : m.columns) {
            std::string v;
            if (auto it = r.cells.find(id); it != r.cells.end()) v = it->second;
            if (auto ev = r.evidence.find(id); ev != r.evidence.end())
                v += (v.empty() ? "" : " ") + std::string("[") + ev->second + "]";
            line.push_back(v);
        }
        if (!filter_column.empty()) {
            const auto it = r.cells.find(filter_column);
            if (it == r.cells.end() || text::plain(it->second).find(filter_text) == std::string::npos) continue;
        }
        body.push_back(std::move(line));
    }
    if (a.has("ordem")) {
        const std::string col = column_of(m, a.get("ordem"));
        size_t at = 2;
        for (const auto& [id, label] : m.columns) {
            if (id == col) break;
            ++at;
        }
        // Empty cells go last: a row without the dimension is not the first of it.
        std::stable_sort(body.begin(), body.end(), [&](auto& x, auto& y) {
            if (x[at].empty() != y[at].empty()) return y[at].empty();
            return text::plain(x[at]) < text::plain(y[at]);
        });
    }
    if (notes && retired)
        notes->push_back(text::count(retired, "referência retirada do catálogo continua",
                                     "referências retiradas do catálogo continuam") +
                         " na matriz, com a análise");
    rows.push_back(head);
    rows.insert(rows.end(), body.begin(), body.end());
    return rows;
}

Result show(Context& c, const Arguments& a) {
    files::Loaded raw;
    const Matrix m = load(c, a.word(0), &raw);
    std::vector<std::string> notes;
    const csv::Rows rows = table_of(c, m, a, &notes);
    Result x;
    x.heads = rows.front();
    x.rows.assign(rows.begin() + 1, rows.end());
    x.json = dump(m);
    x.message = m.title + ": " + text::count(x.rows.size(), "referência", "referências") +
                (notes.empty() ? "." : "; " + text::join(notes, "; ") + ".");
    return x;
}

std::string latex_escape(std::string_view s) {
    std::string out;
    for (char ch : s) {
        switch (ch) {
            case '&': out += "\\&"; break;
            case '%': out += "\\%"; break;
            case '$': out += "\\$"; break;
            case '#': out += "\\#"; break;
            case '_': out += "\\_"; break;
            case '{': out += "\\{"; break;
            case '}': out += "\\}"; break;
            case '~': out += "\\textasciitilde{}"; break;
            case '^': out += "\\textasciicircum{}"; break;
            case '\\': out += "\\textbackslash{}"; break;
            default: out += ch;
        }
    }
    return out;
}

Result export_matrix(Context& c, const Arguments& a) {
    files::Loaded raw;
    const Matrix m = load(c, a.word(0), &raw);
    const std::string format = text::fold(a.word(1, "csv"));
    const csv::Rows rows = table_of(c, m, a, nullptr);
    std::string data, ext = format;
    if (format == "csv") {
        csv::Writing how;
        how.spreadsheet = a.has("planilha");
        data = csv::write(rows, how).text;
    } else if (format == "org") {
        data = "#+TITLE: " + m.title + "\n\n" + csv::org(rows);
    } else if (format == "latex" || format == "tex") {
        ext = "tex";
        std::string spec = "l";
        for (size_t i = 1; i < rows.front().size(); ++i) spec += "p{3cm}";
        data = "% " + m.title + " (Studium, matriz " + m.id + ")\n\\begin{tabular}{" + spec + "}\n\\hline\n";
        for (size_t i = 0; i < rows.size(); ++i) {
            std::vector<std::string> cells;
            for (const std::string& cell : rows[i]) cells.push_back(latex_escape(cell));
            data += text::join(cells, " & ") + " \\\\\n";
            if (i == 0) data += "\\hline\n";
        }
        data += "\\hline\n\\end{tabular}\n";
    } else
        throw UsageError("Formato: csv, org ou latex.");
    const std::string r = root(c);
    const std::string rel = "Bibliotheca/Exportacoes/matriz-" + m.id + "." + ext;
    files::make_directories(files::safe(r, "Bibliotheca/Exportacoes"));
    if (files::exists(files::safe(r, rel)) && !a.has("confirmar"))
        throw Error(rel + " já existe; para escrever por cima: --confirmar");
    files::write_atomic(files::safe(r, rel), data);
    record_change(c, "Bibliotheca: matriz " + m.id + " exportada (" + format + ")", {rel});
    Result x;
    x.changed = true;
    x.message = "Matriz exportada: " + rel + ".";
    return x;
}

}  // namespace

std::vector<Command> commands() {
    const Option show_filter = {"filtro", "", "<coluna=texto>", "só as linhas cuja célula tem o texto"};
    const Option show_order = {"ordem", "", "<coluna>", "ordena pela coluna"};
    const Option show_out = {"retiradas", "", "", "inclui as linhas tiradas da matriz"};
    return {
        {"matriz nova",
         "",
         "<título>",
         "Cria uma matriz de literatura com as colunas que a pessoa escolhe",
         {{"colunas", "", "<a;b;c>", "as colunas, separadas por ponto e vírgula"}, {"id", "", "<id>", "identificador"}},
         Scope::Everywhere,
         create},
        {"matriz lista", "", "", "Lista as matrizes de literatura do projeto", {}, Scope::Everywhere, list_matrices},
        {"matriz mostra",
         "",
         "<matriz>",
         "Mostra a matriz, com filtro e ordem",
         {show_filter, show_order, show_out},
         Scope::Everywhere,
         show},
        {"matriz inclui",
         "",
         "<matriz> <chave>...",
         "Inclui referências do catálogo, uma a uma",
         {},
         Scope::Everywhere,
         include},
        {"matriz retira",
         "",
         "<matriz> <chave>",
         "Tira uma referência da matriz; o que foi escrito fica",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return take_out(c, a, true); }},
        {"matriz restaura",
         "",
         "<matriz> <chave>",
         "Traz de volta uma referência tirada da matriz",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return take_out(c, a, false); }},
        {"matriz define",
         "",
         "<matriz> <chave> <coluna> [texto]",
         "Escreve uma célula: um texto curto, uma nota como evidência, ou nada",
         {{"nota", "", "<id>", "a nota do Notae com o texto longo ou a evidência"},
          {"limpa", "", "", "esvazia a célula"}},
         Scope::Everywhere,
         define},
        {"matriz coluna", "", "<matriz> <rótulo>", "Acrescenta uma coluna à matriz", {}, Scope::Everywhere, add_column},
        {"matriz exporta",
         "",
         "<matriz> <csv|org|latex>",
         "Exporta a matriz para Bibliotheca/Exportacoes",
         {show_filter,
          show_order,
          show_out,
          {"planilha", "", "", "CSV para planilha"},
          {"confirmar", "", "", "escreve por cima"}},
         Scope::Everywhere,
         export_matrix},
    };
}

}  // namespace studium::matriz
