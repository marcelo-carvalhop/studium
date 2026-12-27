// The exchange with Anki (MEM-005), by its documented text format, "Notes in Plain Text": a header that names the
// separator and the columns, and one note a line. Only cards go and come; the scheduling of each program is its
// own, and neither the history nor the due dates cross. docs/requisitos/ERUDITIO.md has the format and what is lost.
#include <algorithm>
#include "core/alteracao.hpp"
#include <map>
#include <set>

#include "base/csv.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/text.hpp"
#include "core/memoria.hpp"

namespace studium::memoria {

namespace {

constexpr size_t kFileLimit = 8u << 20;
constexpr size_t kNotesLimit = 20000;

// Text for a field of the file: Anki reads HTML (#html:true), and the line breaks of a card become <br>.
std::string to_html(std::string_view t) {
    std::string out;
    for (const char c : t) {
        if (c == '&')
            out += "&amp;";
        else if (c == '<')
            out += "&lt;";
        else if (c == '>')
            out += "&gt;";
        else if (c == '\n')
            out += "<br>";
        else if (c != '\r')
            out += c;
    }
    return out;
}

// What a field of Anki holds, as text: <br> and the ends of blocks become line breaks, the other tags go, the
// entities are read. `media` counts what pointed to a file (an image, a sound), which does not come.
std::string from_html(std::string_view t, int& media) {
    std::string out;
    for (size_t i = 0; i < t.size();) {
        if (t[i] == '<') {
            const size_t close = t.find('>', i);
            if (close == std::string_view::npos) {
                out += t.substr(i);
                break;
            }
            const std::string tag = text::fold(t.substr(i + 1, close - i - 1));
            if (text::starts_with(tag, "br") || text::starts_with(tag, "/div") || text::starts_with(tag, "/p") ||
                text::starts_with(tag, "/li"))
                out += '\n';
            if (text::starts_with(tag, "img") || text::starts_with(tag, "audio") || text::starts_with(tag, "video"))
                ++media;
            i = close + 1;
            continue;
        }
        if (t.substr(i, 7) == "[sound:") {
            const size_t close = t.find(']', i);
            ++media;
            i = close == std::string_view::npos ? t.size() : close + 1;
            continue;
        }
        if (t[i] == '&') {
            static const std::pair<std::string_view, std::string_view> entities[] = {
                {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&nbsp;", " "}};
            bool found = false;
            for (const auto& [e, c] : entities)
                if (t.substr(i, e.size()) == e) {
                    out += c;
                    i += e.size();
                    found = true;
                    break;
                }
            if (found) continue;
        }
        out += t[i++];
    }
    // Lines trimmed, and no more than one empty line in a row.
    std::string clean;
    bool blank = false;
    for (const std::string& line : text::lines(out)) {
        const std::string l = text::trim(line);
        if (l.empty() && (blank || clean.empty())) continue;
        blank = l.empty();
        clean += (clean.empty() ? "" : "\n") + l;
    }
    return text::trim(clean);
}

Result export_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Deck deck = load(root);
    const std::string rel = a.get("saida", "Memoria/Exportacoes/anki-" + project + ".txt");
    if (!text::starts_with(rel, "Memoria/Exportacoes/") || files::extension(rel) != ".txt")
        throw Error("A exportação fica em Memoria/Exportacoes/, num arquivo .txt.");
    const std::string target = files::safe(root, rel);
    if (files::exists(target) && !a.has("confirmar"))
        throw Error(rel + " já existe; para escrever por cima: --confirmar");
    const std::string subject = a.get("assunto");
    csv::Rows rows;
    std::set<std::string> done;  // a cloze text once, whatever its gaps
    int cards = 0, cloze = 0, suspended = 0, references = 0;
    for (const Card& card : deck.cards) {
        if (!subject.empty() && std::none_of(card.tags.begin(), card.tags.end(), [&](const std::string& t) {
                return text::plain(t) == text::plain(subject);
            }))
            continue;
        const std::string guid = card.gap ? card.base : card.id;
        if (!done.insert(guid).second) continue;
        suspended += deck.state(card.id).suspended.has_value();
        references += !card.reference.empty() || !card.origin.empty();
        std::vector<std::string> tags = card.tags;
        tags.insert(tags.begin(), "studium");
        if (card.gap) {
            ++cloze;
            rows.push_back({guid, "Cloze", "Studium::" + project, to_html(card.text), "", text::join(tags, " ")});
        } else {
            ++cards;
            rows.push_back({guid, "Basic", "Studium::" + project, to_html(card.question), to_html(card.answer),
                            text::join(tags, " ")});
        }
    }
    if (rows.empty()) throw Error("Nenhum cartão a exportar.");
    csv::Writing how;
    how.separator = '\t';
    std::string data =
        "#separator:tab\n#html:true\n#guid column:1\n#notetype column:2\n#deck column:3\n#tags column:6\n";
    data += csv::write(rows, how).text;
    files::make_directories(files::parent(target));
    files::write_atomic(target, data);
    record_change(c, "Memoria: exportação para o Anki", {rel});
    Result r;
    r.changed = true;
    std::vector<std::string> lost = {"o agendamento e o histórico de revisões (o Anki agenda à maneira dele)"};
    if (references) lost.push_back("a origem e a referência de " + text::count(references, "cartão", "cartões"));
    if (suspended) lost.push_back("a suspensão de " + text::count(suspended, "cartão", "cartões"));
    r.message = text::count(cards, "nota básica", "notas básicas") + " e " +
                text::count(cloze, "de lacunas", "de lacunas") + " em " + rel +
                ". Não saem: " + text::join(lost, "; ") + ".";
    return r;
}

struct Note {
    int line = 0;
    Draft draft;
    std::string state;  // "entra", or why not
};

Result import_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const std::string file = a.word(0);
    if (file.empty()) throw UsageError("Uso: memoria importa <arquivo> [--confirmar]");
    const files::Loaded l = files::load(file, kFileLimit);
    if (!l.ok()) throw Error(file + " não pôde ser lido (" + l.reason() + ").");
    // The header: lines that begin with "#" and say "chave:valor", before the notes.
    std::string body = l.bytes;
    if (text::starts_with(body, "\xEF\xBB\xBF")) body.erase(0, 3);
    std::map<std::string, std::string> header;
    while (!body.empty() && body[0] == '#') {
        const size_t end = body.find('\n');
        const std::string line = text::trim(body.substr(1, end == std::string::npos ? std::string::npos : end - 1));
        const size_t colon = line.find(':');
        if (colon != std::string::npos) header[text::plain(line.substr(0, colon))] = text::trim(line.substr(colon + 1));
        body.erase(0, end == std::string::npos ? body.size() : end + 1);
    }
    csv::Reading how;
    const std::string separator = text::plain(header.count("separator") ? header["separator"] : "");
    how.separator = separator == "tab" || separator == "\t"                                ? '\t'
                    : separator == "comma" || separator == ","                             ? ','
                    : separator == "semicolon" || separator == ";"                         ? ';'
                    : separator == "pipe" || separator == "|"                              ? '|'
                    : separator == "space"                                                 ? ' '
                    : files::extension(file) == ".txt" || files::extension(file) == ".tsv" ? '\t'
                                                                                           : char(0);
    how.max_rows = kNotesLimit + 1;
    csv::Rows rows;
    try {
        rows = csv::parse(body, how);
    } catch (const Error& e) {
        throw Error(file + ": " + e.what());
    }
    if (rows.size() > kNotesLimit) throw Error(file + ": mais de " + std::to_string(kNotesLimit) + " notas.");
    const bool html = !header.count("html") || text::plain(header["html"]) != "false";
    const auto column = [&](const std::string& key) -> int {  // 1-based in the header; 0 when absent
        const auto it = header.find(key + " column");
        return it == header.end() ? 0 : std::atoi(it->second.c_str());
    };
    const int guid_at = column("guid"), type_at = column("notetype"), deck_at = column("deck"),
              tags_at = column("tags");
    // The fields: the columns that are none of those, in order; or what --campos names.
    std::vector<std::string> names = text::split(a.get("campos", "frente,verso,etiquetas"), ',');
    for (std::string& n : names) n = text::plain(text::trim(n));
    for (const std::string& n : names)
        if (n != "frente" && n != "verso" && n != "etiquetas" && n != "ignora")
            throw UsageError("Campos: frente, verso, etiquetas ou ignora, separados por vírgula.");

    const Deck deck = load(root);
    std::set<std::string> ids, questions;
    for (const Card& card : deck.cards) {
        ids.insert(card.gap ? card.base : card.id);
        questions.insert(text::plain(card.gap ? card.text : card.question));
    }
    for (const auto& [id, state] : deck.states) ids.insert(id);
    std::vector<Note> notes;
    int media = 0, repeated = 0, invalid = 0, html_notes = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        Note n;
        n.line = static_cast<int>(i + 1);
        std::vector<std::string> fields;
        for (size_t k = 0; k < row.size(); ++k) {
            const int at = static_cast<int>(k + 1);
            if (at == guid_at || at == type_at || at == deck_at || at == tags_at) continue;
            fields.push_back(row[k]);
        }
        std::string front, back, tags = tags_at > 0 && size_t(tags_at) <= row.size() ? row[size_t(tags_at - 1)] : "";
        for (size_t k = 0; k < fields.size() && k < names.size(); ++k) {
            if (names[k] == "frente") front = fields[k];
            if (names[k] == "verso") back = fields[k];
            if (names[k] == "etiquetas" && tags_at == 0) tags = fields[k];
        }
        const int before = media;
        if (html) {
            front = from_html(front, media);
            back = from_html(back, media);
            html_notes += front.find('<') != std::string::npos;
        }
        const std::string type =
            type_at > 0 && size_t(type_at) <= row.size() ? text::plain(row[size_t(type_at - 1)]) : "";
        n.draft.kind = type.find("cloze") != std::string::npos || front.find("{{c") != std::string::npos ? Kind::Cloze
                                                                                                         : Kind::Card;
        n.draft.question = text::trim(front);
        n.draft.answer = text::trim(back);
        n.draft.origin = "Anki: " + files::name(file);
        if (guid_at > 0 && size_t(guid_at) <= row.size()) n.draft.id = text::fold(text::trim(row[size_t(guid_at - 1)]));
        for (const std::string& t : text::split(tags, ' '))
            if (const std::string clean = org_tag(t); !clean.empty() && text::plain(clean) != "studium")
                n.draft.tags.push_back(clean);
        n.state = "entra";
        if (n.draft.question.empty())
            n.state = "sem pergunta";
        else if (n.draft.kind == Kind::Cloze) {
            try {
                if (gaps(n.draft.question).empty()) n.state = "lacunas sem lacuna";
            } catch (const Error& e) {
                n.state = std::string("lacunas: ") + e.what();
            }
        }
        if (n.state == "entra" && !n.draft.id.empty() && ids.count(n.draft.id))
            n.state = "já existe (identificador " + n.draft.id + ")";
        else if (n.state == "entra" && questions.count(text::plain(n.draft.question)))
            n.state = "pergunta repetida";
        if (n.state == "entra") {
            questions.insert(text::plain(n.draft.question));
            if (!n.draft.id.empty()) ids.insert(n.draft.id);
        } else if (n.state == "pergunta repetida" || text::starts_with(n.state, "já existe")) {
            ++repeated;
        } else {
            ++invalid;
        }
        (void)before;
        notes.push_back(std::move(n));
    }
    std::vector<Draft> drafts;
    for (const Note& n : notes)
        if (n.state == "entra") drafts.push_back(n.draft);
    std::vector<std::string> lost = {"o agendamento do Anki não é importado: os cartões entram como novos"};
    if (media) lost.push_back(text::count(media, "imagem ou som não vem", "imagens ou sons não vêm") + " (anexos)");
    if (html_notes)
        lost.push_back(
            text::count(html_notes, "nota tinha HTML, lido como texto", "notas tinham HTML, lidas como texto"));
    if (html) lost.push_back("a formatação HTML vira texto");
    const std::string summary = text::count(static_cast<long>(drafts.size()), "nota entra", "notas entram") + "; " +
                                text::count(repeated, "repetida", "repetidas") + " e " +
                                text::count(invalid, "recusada", "recusadas") + ". " + text::join(lost, "; ") + ".";
    Result r;
    const std::string target = a.get("arquivo", "Memoria/importados.org");
    if (!a.has("confirmar")) {
        r.heads = {"Linha", "Tipo", "Pergunta", "Etiquetas", "Situação"};
        for (const Note& n : notes)
            r.rows.push_back({std::to_string(n.line), std::string(kind_label(n.draft.kind)),
                              text::clip(text::lines(n.draft.question.empty() ? "" : n.draft.question).front(), 60),
                              text::join(n.draft.tags, " "), n.state});
        r.message = summary + " Para importar em " + target + ": --confirmar.";
        return r;
    }
    if (drafts.empty()) throw Error("Nada a importar: " + summary);
    add_many(root, drafts, target);
    record_change(c, "Memoria: importação do Anki (" + files::name(file) + ")", {target});
    r.changed = true;
    r.message = summary + " Em " + target + ".";
    return r;
}

}  // namespace

std::vector<Command> anki_commands() {
    return {
        {"memoria exporta anki",
         "",
         "",
         "Exporta os cartões para o Anki, como texto (Notes in Plain Text)",
         {{"saida", "", "<caminho>", "arquivo .txt em Memoria/Exportacoes"},
          {"assunto", "", "<etiqueta>", "só os cartões com esta etiqueta"},
          {"confirmar", "", "", "escreve por cima de uma exportação"}},
         Scope::Everywhere,
         export_command},
        {"memoria importa",
         "",
         "<arquivo>",
         "Importa cartões de um texto do Anki ou de um CSV; sem --confirmar, só mostra",
         {{"campos", "", "<lista>", "as colunas: frente, verso, etiquetas ou ignora"},
          {"arquivo", "", "<caminho>", "o arquivo .org de Memoria/ que recebe os cartões"},
          {"confirmar", "", "", "importa de fato"}},
         Scope::Everywhere,
         import_command,
         {.summary = true}},
    };
}

}  // namespace studium::memoria
