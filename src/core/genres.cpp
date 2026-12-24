#include "core/genres.hpp"

#include <algorithm>

#include "base/text.hpp"
#include "core/workspace.hpp"

namespace studium::genres {

namespace {

bool keyword_line(std::string_view t) { return t.size() > 2 && t[0] == '#' && t[1] == '+'; }

// "#+TITLE: x" -> "title", "x". Empty name when the line is not a keyword.
std::pair<std::string, std::string> split_keyword(std::string_view line) {
    const std::string t = text::trim(line);
    if (!keyword_line(t)) return {};
    const size_t colon = t.find(':');
    if (colon == std::string::npos) return {};
    return {text::fold(t.substr(2, colon - 2)), text::trim(t.substr(colon + 1))};
}

bool heading(std::string_view line) {
    size_t n = 0;
    while (n < line.size() && line[n] == '*') ++n;
    return n > 0 && n < line.size() && line[n] == ' ';
}

}  // namespace

const std::vector<Genre>& all() {
    static const std::vector<Genre> list = {
        {"texto", "Texto livre", "texto", "livre;rascunho", Place::Body, false, false,
         "nenhuma forma declarada: nada é exigido do texto."},
        {"capitulo", "Capítulo de livro", "capítulo", "capitulo-livro;capitulo-de-livro;livro", Place::Body, false,
         false, "o título do arquivo nomeia o capítulo; seções em * Seção."},
        {"secao", "Seção de artigo", "seção", "secao-artigo;secao-de-artigo;capitulo-artigo;capitulo-de-artigo;artigo",
         Place::Body, false, false, "introdução, método, resultados ou discussão do artigo."},
        {"diario", "Entrada de diário", "diário", "entrada;entrada-de-diario;journal", Place::Body, false, false,
         "escrita datada, na primeira pessoa."},
        {"ensaio", "Ensaio", "ensaio", "", Place::Body, false, false, "tese, argumentação e fecho, em prosa contínua."},
        {"conto", "Conto", "conto", "narrativa", Place::Body, false, true,
         "cenas separadas por uma linha com cinco hífens (-----)."},
        {"poema", "Poema", "poema", "poesia;verso;versos", Place::Body, true, false,
         "um verso por linha; estrofes separadas por linha em branco."},
        {"resumo", "Resumo", "resumo", "abstract;resumo-abstract", Place::Opening, false, false,
         "parágrafo único; palavras-chave com ponto e vírgula (NBR 6028)."},
        {"dedicatoria", "Dedicatória", "dedicatória", "", Place::Opening, false, false,
         "texto de dedicatória, opcional."},
        {"epigrafe", "Epígrafe", "epígrafe", "", Place::Opening, false, false,
         "trecho selecionado com indicação explícita de autoria."},
        {"agradecimentos", "Agradecimentos", "agradec.", "agradecimento", Place::Opening, false, false,
         "registra agradecimentos, sem conferir autoria."},
        {"prefacio", "Prefácio", "prefácio", "", Place::Opening, false, false, "texto introdutório, opcional."},
        {"resumo-estrangeiro", "Resumo em outro idioma", "resumo ext.", "resumo-ingles", Place::Opening, false, false,
         "resumo e palavras-chave no idioma escolhido; sem tradução automática."},
        {"declaracoes", "Declarações editoriais", "declarações", "", Place::Postscript, false, false,
         "conflitos, financiamento e outras declarações fornecidas pelos autores."},
        {"apendice", "Apêndice", "apêndice", "", Place::Postscript, false, false,
         "material complementar produzido pelos autores."},
        {"anexo", "Anexo", "anexo", "", Place::Postscript, false, false,
         "material complementar de outra origem; indicar a fonte."},
        {"glossario", "Glossário", "glossário", "", Place::Postscript, false, false,
         "termos e definições escritos pelo pesquisador."},
        {"lista-siglas", "Lista de abreviaturas e siglas", "siglas", "abreviaturas", Place::Opening, false, false,
         "siglas e respectivas formas extensas."},
        {"posfacio", "Posfácio", "posfácio", "", Place::Postscript, false, false, "texto posterior ao corpo da obra."},
        {"conclusao", "Conclusão", "conclusão", "conclusoes;consideracoes-finais;fecho", Place::Closing, false, false,
         "fecha a obra: retoma objetivos e resultados, sem material novo."},
        {"capa", "Capa", "capa", "", Place::Opening, false, false,
         "instituição, autoria, título, local e ano, como a norma pede."},
        {"folha-de-rosto", "Folha de rosto", "rosto", "folha-rosto", Place::Opening, false, false,
         "autoria, título, natureza do trabalho, orientação, local e ano."},
        {"introducao", "Introdução", "introdução", "", Place::Body, false, false,
         "abre o corpo: tema, problema, objetivos e o caminho do texto."},
        {"contribuicoes", "Contribuições de autoria", "contribuições", "credit;contribuicao", Place::Postscript, false,
         false, "o que cada pessoa fez, nos termos da taxonomia CRediT."},
    };
    return list;
}

const std::vector<Genre>& elements() {
    static const std::vector<Genre> list = {
        {"capa", "Capa", "capa", "", Place::Opening, false, false, "feita da ficha do projeto"},
        {"folha-de-rosto", "Folha de rosto", "rosto", "", Place::Opening, false, false, "feita da ficha do projeto"},
        {"lista-figuras", "Lista de figuras", "figuras", "", Place::Opening, false, false, "das figuras numeradas"},
        {"lista-tabelas", "Lista de tabelas", "tabelas", "", Place::Opening, false, false, "das tabelas numeradas"},
        {"lista-siglas", "Lista de abreviaturas e siglas", "siglas", "", Place::Opening, false, false,
         "das siglas chamadas, do glossário"},
        {"sumario", "Sumário", "sumário", "", Place::Opening, false, false, "das seções da obra"},
        {"referencias", "Referências", "referências", "", Place::Postscript, false, false, "das obras citadas"},
        {"glossario", "Glossário", "glossário", "", Place::Postscript, false, false, "dos termos chamados"},
        {"indice", "Índice remissivo", "índice", "", Place::Postscript, false, false, "das marcas #+INDEX"},
    };
    return list;
}

const Genre* element(std::string_view key) {
    for (const Genre& g : elements())
        if (g.key == key) return &g;
    return nullptr;
}

const Genre& plain_text() { return all().front(); }

const Genre* find(std::string_view word) {
    const std::string wanted = text::slug(word);
    if (wanted.empty()) return nullptr;
    for (const Genre& g : all()) {
        if (g.key == wanted || text::slug(g.label) == wanted || text::slug(g.brief) == wanted) return &g;
        for (const std::string& alias : text::split(g.aliases, ';'))
            if (!alias.empty() && alias == wanted) return &g;
    }
    return nullptr;
}

std::string_view state_key(State s) {
    switch (s) {
        case State::Review: return "revisao";
        case State::Ready: return "pronto";
        default: return "rascunho";
    }
}

std::string_view state_label(State s) {
    switch (s) {
        case State::Review: return "em revisão";
        case State::Ready: return "pronto";
        default: return "em redação";
    }
}

std::optional<State> parse_state(std::string_view word) {
    const std::string w = text::slug(word);
    if (w == "rascunho" || w == "em-redacao" || w == "redacao" || w == "reaberto") return State::Draft;
    if (w == "revisao" || w == "em-revisao") return State::Review;
    if (w == "pronto" || w == "pronta" || w == "concluido" || w == "concluida" || w == "final") return State::Ready;
    return std::nullopt;
}

// Keywords that belong to the element after them (a figure, a table), not to the file.
bool affiliated(std::string_view name) {
    return name == "caption" || name == "name" || name == "label" || name == "results" || name == "header" ||
           name == "plot" || text::starts_with(name, "attr_") || text::starts_with(name, "begin") ||
           text::starts_with(name, "end");
}

Header read_header(std::string_view content) {
    Header h;
    int n = 0;
    bool leading = true;  // still in the block of keyword lines that opens the file
    h.body_line = 1;
    for (size_t start = 0; start < content.size();) {
        size_t end = content.find('\n', start);
        if (end == std::string_view::npos) end = content.size();
        const std::string_view line = content.substr(start, end - start);
        start = end + 1;
        ++n;
        if (heading(line)) break;
        const std::string t = text::trim(line);
        const auto [name, value] = split_keyword(line);
        const bool file_keyword = !name.empty() && !affiliated(name);
        if (leading) {
            if (file_keyword || (!t.empty() && t[0] == '#' && !keyword_line(t)))
                h.body_line = n + 1;  // keywords and comments: an exporter skips them with the header
            else
                leading = false;
        }
        if (!file_keyword) continue;
        if (name == "title" && h.title_line == 0) {
            h.title = value;
            h.title_line = n;
        } else if (name == "studium_formato") {
            h.form = value;
        } else if (name == "studium_estado") {
            h.state = value;
        } else if (name == "date" && h.date.empty()) {
            h.date = value;
        } else if (name == "bibliography" && !value.empty()) {
            h.bibliographies.push_back(value);
        }
    }
    return h;
}

const Genre& genre_of(const Header& header) {
    const Genre* g = find(header.form);
    return g ? *g : plain_text();
}

State state_of(const Header& header) { return parse_state(header.state).value_or(State::Draft); }

Measure measure(std::string_view content) {
    const Header header = read_header(content);
    const std::vector<std::string> lines = text::lines(content);
    bool blocks = false;  // a verse form written with VERSE blocks counts only what is inside them
    for (const std::string& l : lines)
        if (text::starts_with(text::fold(text::trim(l)), "#+begin_verse")) blocks = true;
    const bool body = genre_of(header).verse && !blocks;
    Measure m;
    std::string block;
    bool drawer = false, stanza = false;
    const auto verse = [&](std::string_view t) {
        if (t.empty()) {
            stanza = false;
            return;
        }
        ++m.verses;
        if (!stanza) ++m.stanzas;
        stanza = true;
    };
    for (size_t i = size_t(std::max(0, header.body_line - 1)); i < lines.size(); ++i) {
        const std::string t = text::trim(lines[i]);
        const std::string low = text::fold(t.substr(0, 24));
        if (!block.empty()) {
            if (text::starts_with(low, "#+end_")) {
                block.clear();
                stanza = false;
            } else if (block == "verse")
                verse(t);
            continue;
        }
        if (text::starts_with(low, "#+begin_")) {
            const size_t space = low.find(' ');
            block = low.substr(8, space == std::string::npos ? std::string::npos : space - 8);
            stanza = false;
            continue;
        }
        if (drawer) {
            drawer = low != ":end:";
            continue;
        }
        if (t.size() > 2 && t.front() == ':' && t.back() == ':' && t.find(' ') == std::string::npos) {
            drawer = true;
            continue;
        }
        if (!t.empty() && t.front() == '#') continue;  // keywords and comments
        if (t.size() >= 5 && t.find_first_not_of('-') == std::string::npos) {
            ++m.breaks;
            stanza = false;
            continue;
        }
        if (heading(lines[i])) {
            stanza = false;
            continue;
        }
        if (body) verse(t);
    }
    return m;
}

std::string measure_text(const Genre& genre, const Measure& m, long words) {
    if (genre.verse && m.verses)
        return text::count(m.verses, "verso", "versos") + " em " + text::count(m.stanzas, "estrofe", "estrofes");
    if (genre.scenes && words) return text::count(m.breaks + 1, "cena", "cenas");
    return {};
}

std::string set_keyword(std::string_view content, std::string_view keyword, std::string_view value) {
    const std::string wanted = text::fold(keyword);
    const std::string line = std::string("#+") + std::string(keyword) + ": " + std::string(value);
    size_t title_end = std::string_view::npos;
    for (size_t start = 0; start < content.size();) {
        size_t end = content.find('\n', start);
        const bool last = end == std::string_view::npos;
        if (last) end = content.size();
        const std::string_view current = content.substr(start, end - start);
        if (heading(current)) break;
        const auto [name, old] = split_keyword(current);
        if (name == wanted) {
            std::string out(content.substr(0, start));
            if (!value.empty()) out += line + (last ? "" : "\n");
            if (!last) out += std::string(content.substr(end + 1));
            return out;
        }
        if (name == "title" && title_end == std::string_view::npos) title_end = last ? end : end + 1;
        start = end + 1;
    }
    if (value.empty()) return std::string(content);
    if (title_end != std::string_view::npos) {
        std::string out(content.substr(0, title_end));
        if (!out.empty() && out.back() != '\n') out += '\n';
        return out + line + "\n" + std::string(content.substr(title_end));
    }
    return line + "\n" + std::string(content);
}

Range abstract_range(std::string_view nature) {
    const std::string n = text::plain(nature);
    if (n == "artigo") return {100, 250, "artigos de periódicos"};
    if (n == "livre") return {50, 100, "documentos não contemplados nas demais alíneas"};
    return {150, 500, "trabalhos acadêmicos e relatórios"};
}

std::string skeleton(const Genre& genre, std::string_view nature) {
    if (genre.key == "poema") return "#+BEGIN_VERSE\n\n#+END_VERSE\n";
    if (genre.key == "conto") return "# Cenas separadas por uma linha com cinco hífens (-----).\n\n";
    if (genre.key == "resumo") {
        const Range r = abstract_range(nature);
        return "# Parágrafo único, de " + std::to_string(r.low) + " a " + std::to_string(r.high) +
               " palavras (NBR 6028, " + std::string(r.work) +
               ").\n# Palavras-chave em minúsculas, separadas por ponto e vírgula e terminadas em ponto.\n\n\n\n"
               "Palavras-chave: .\n";
    }
    return {};
}

std::vector<std::string> abstract_findings(std::string_view content, std::string_view nature) {
    std::vector<std::string> out;
    const Range r = abstract_range(nature);
    std::string prose, keywords;
    int paragraphs = 0;
    bool open = false, block = false;
    for (const std::string& raw : text::lines(content)) {
        const std::string t = text::trim(raw);
        const std::string low = text::plain(t);
        if (text::starts_with(low, "#+begin_")) block = true;
        if (block) {
            if (text::starts_with(low, "#+end_")) block = false;
            continue;
        }
        if (t.empty()) {
            open = false;
            continue;
        }
        if (t[0] == '#' || heading(raw)) continue;
        if (text::starts_with(low, "palavras-chave:") || text::starts_with(low, "keywords:") ||
            text::starts_with(low, "palavras chave:")) {
            keywords = text::trim(t.substr(t.find(':') + 1));
            open = false;
            continue;
        }
        if (!open) ++paragraphs;
        open = true;
        prose += t + "\n";
    }
    const long words = count_words(prose);
    if (words == 0) {
        out.push_back("Resumo ainda sem texto: a NBR 6028 recomenda de " + std::to_string(r.low) + " a " +
                      std::to_string(r.high) + " palavras para " + std::string(r.work) + ".");
        return out;
    }
    if (words < r.low || words > r.high)
        out.push_back("Resumo com " + text::count(words, "palavra", "palavras") + ": a NBR 6028 recomenda de " +
                      std::to_string(r.low) + " a " + std::to_string(r.high) + " para " + std::string(r.work) + ".");
    if (paragraphs > 1)
        out.push_back("Resumo em " + std::to_string(paragraphs) + " parágrafos: a NBR 6028 recomenda parágrafo único.");
    const std::string terms =
        keywords.size() && keywords.back() == '.' ? keywords.substr(0, keywords.size() - 1) : keywords;
    if (text::trim(terms).empty()) {
        out.push_back("Faltam as palavras-chave logo abaixo do resumo.");
    } else {
        if (terms.find(';') == std::string::npos && terms.find('.') != std::string::npos)
            out.push_back("Palavras-chave separadas por ponto: desde 2021 a NBR 6028 pede ponto e vírgula.");
        if (keywords.back() != '.') out.push_back("Termine a lista de palavras-chave com ponto.");
    }
    return out;
}

}  // namespace studium::genres
