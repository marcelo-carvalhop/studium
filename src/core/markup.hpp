// The pieces of Org, Markdown and LaTeX that the Studium recognizes, found by hand-written scanners:
// linear time, no recursion, no locale, no allocation beyond the result. One place knows this syntax;
// Notae, Scriptorium, Bibliotheca, Memoria and Praesentatio call it. The Studium does not use std::regex
// (docs/ARCHITECTURE.md, "Texto da pessoa").
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace studium::markup {

// --- Character classes: ASCII only, as the formats define them ---
inline bool is_digit(char c) { return c >= '0' && c <= '9'; }
inline bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool is_word(char c) { return is_digit(c) || is_letter(c) || c == '_'; }
inline bool is_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

// --- Citations ---

// A citation key as the Studium accepts it: [A-Za-z0-9_][A-Za-z0-9_.:-]*
bool citation_key(std::string_view s);

// Keys cited in a manuscript, in order of occurrence. Org and Markdown: @keys inside brackets, as in
// "[@a; @b, p. 3]" and "[cite:@a]". LaTeX: \cite, \citep, \citet, \autocite, \parencite, \textcite,
// \footcite and \nocite, with optional * and up to two [options]. Nothing is evaluated.
std::vector<std::string> cited_keys(std::string_view body, bool latex);

// One recognized piece of manuscript text.
struct Token {
    enum Kind { Figure, BracketCitation, Citation, CiteGroup, Object, Term };
    Kind kind = Citation;
    size_t at = 0, length = 0;  // the whole token
    std::string_view key;       // figure id without "fig:"; an Object's whole label, "tab:x"; or the citation key
    std::string_view suffix;    // BracketCitation: what follows the key, up to "]"
};
// Reader and exporter: [[fig:id]] (Figure), [[tab:id]], [[eq:id]] and [[cod:id]] (Object), [[gls:id]] (Term, the
// key without "gls:"), [cite:@key suffix]
// (BracketCitation) and bare @key
// (Citation), left to right. Key characters: [A-Za-z0-9_.:/-].
std::vector<Token> manuscript_tokens(std::string_view text);
// Exporter: every "[cite:…]" group as a whole (CiteGroup) and every bare @key (Citation).
std::vector<Token> citation_groups(std::string_view text);
// The ids of every [[fig:id]], with the "fig:" prefix: "fig:distribuicao".
std::vector<std::string> figure_references(std::string_view text);

// --- Links into the private notes ---

// Replaces each link that points into Notae/ by its description, in one line:
//   org       [[file:../Notae/x.org][texto]]
//   markdown  [texto](../Notae/x.md)
//   latex     \href{../Notae/x.tex}{texto}
std::string strip_note_links(std::string_view line, std::string_view format);

// "Resultados :revisar:interno:" -> "Resultados". Only a final block of Org tags preceded by a space.
std::string strip_tags(std::string_view heading);

// --- Identifiers ---

bool doi(std::string_view s);                             // the whole string: 10.NNNN/suffix
std::vector<std::string> dois_in(std::string_view text);  // each DOI written in a text

}  // namespace studium::markup
