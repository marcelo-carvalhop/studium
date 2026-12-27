// Text forms shared by the Scriptorium and the Diarium. What a text is decides its skeleton, what is counted,
// how it is read and where it belongs in a composition. The form and the state are two keyword lines of the
// file, read by any Org tool and ignored by every exporter:
//   #+STUDIUM_FORMATO: poema
//   #+STUDIUM_ESTADO: pronto
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace studium::genres {

// Where a text goes in a final composition: the abstract opens it, the conclusion closes it.
enum class Place { Opening, Body, Closing, Postscript };

struct Genre {
    std::string_view key;      // written in the file: "poema"
    std::string_view label;    // "Poema"
    std::string_view brief;    // narrow columns: "poema"
    std::string_view aliases;  // other words that name it, separated by ';'
    Place place = Place::Body;
    bool verse = false;     // line breaks belong to the text: nothing is reflowed
    bool scenes = false;    // "-----" separates scenes
    std::string_view help;  // one line for forms: how the form is written
};

const std::vector<Genre>& all();           // in the order of the choice fields
const Genre* find(std::string_view word);  // key, alias or label; case and accents ignored
const Genre& plain_text();                 // "texto": a text without a declared form
// The elements the Studium makes when a work is exported (SCR-003): the cover and the title page from the record
// of the project, the lists, the contents, the references and the index. A work places them like its texts, as
// "elemento:sumario"; the person never writes them.
const std::vector<Genre>& elements();
const Genre* element(std::string_view key);

enum class State { Draft, Review, Ready };
std::string_view state_key(State state);                  // rascunho, revisao, pronto
std::string_view state_label(State state);                // em redação, em revisão, pronto
std::optional<State> parse_state(std::string_view word);  // also "em redação", "revisão", "concluido"

// The keyword lines before the first heading.
struct Header {
    std::string title, form, state, date;
    std::vector<std::string> bibliographies;
    int title_line = 0;  // 1-based line of #+TITLE; 0 when there is none
    int body_line = 1;   // first line after the keyword lines (and comments) that open the file
};
Header read_header(std::string_view content);
const Genre& genre_of(const Header& header);  // the declared form, or plain_text() when unknown
State state_of(const Header& header);         // Draft when absent or unknown

// What the form of a text counts beyond words. The verses of a poem are the lines of its VERSE blocks or,
// in a verse form written without the block, the lines of its body; a scene break is a line of five dashes.
struct Measure {
    long verses = 0, stanzas = 0, breaks = 0;
};
Measure measure(std::string_view content);
// "24 versos em 3 estrofes", "4 cenas" (for a text with words), or empty when the form counts nothing more.
std::string measure_text(const Genre& genre, const Measure& measure, long words);

// Sets one keyword of the header ("STUDIUM_ESTADO", "pronto"): the line is rewritten if it exists, or added after
// #+TITLE, or at the top. An empty value removes the line. Every other byte of the file is kept.
std::string set_keyword(std::string_view content, std::string_view keyword, std::string_view value);

// Body of a new text of this form, after the header. `nature` is the project's (docs/modulos/SCRIPTORIUM.md):
// the abstract states the length its norm asks for.
std::string skeleton(const Genre& genre, std::string_view nature = {});

// NBR 6028:2021, 4.1.8: words an abstract should have, by the kind of work.
struct Range {
    int low, high;
    std::string_view work;  // "trabalhos acadêmicos e relatórios"
};
Range abstract_range(std::string_view nature);

// Problems an abstract has against NBR 6028: length, a single paragraph, the line of keywords.
std::vector<std::string> abstract_findings(std::string_view content, std::string_view nature);

}  // namespace studium::genres
