// UTF-8 text primitives: width, clipping, wrapping, folding. No locale dependency.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace studium::text {

// Decodes the code point at `i` and advances it. Invalid bytes yield U+FFFD.
char32_t decode(std::string_view s, size_t& i);
// Well-formed UTF-8: no overlong form, no surrogate, nothing past U+10FFFF, no sequence cut short.
bool valid_utf8(std::string_view s);
void encode(char32_t c, std::string& out);

int char_width(char32_t c);  // 0, 1 or 2 terminal columns
int width(std::string_view s);

std::string clip(std::string_view s, int columns);  // adds "…" when it cuts
// A long name loses its middle, so that the beginning and the end stay: "Davis_2007_Contro…Revised.pdf".
std::string clip_middle(std::string_view s, int columns);
// "100 dias, 14 semanas" in 10 columns is "100 dias": whole parts leave, words are never cut.
// Empty when not even one part fits. `keep_last` drops from the left instead.
std::string fit(std::string_view parts, int columns, bool keep_last = false);
std::string pad(std::string_view s, int columns);       // clipped, filled on the right
std::string pad_left(std::string_view s, int columns);  // clipped, filled on the left
std::vector<std::string> wrap(std::string_view s, int columns);
std::vector<std::string> lines(std::string_view s);
std::vector<std::string> split(std::string_view s, char separator);

// Words of a command typed by a person. Quotes only count around a whole word: in "copo d'água" the
// apostrophe is a letter, and a quote that never closes is just a character. Never fails.
std::vector<std::string> words(std::string_view line);

std::string trim(std::string_view s);
std::string fold(std::string_view s);   // lower case, accents kept: literal search
std::string plain(std::string_view s);  // lower case, accents removed: fuzzy search
std::string upper(std::string_view s);
std::string slug(std::string_view s);  // "Análise de CAN" -> "analise-de-can"

// Replaces control characters by spaces. Everything shown on screen goes through it.
std::string printable(std::string_view s);
bool has_control(std::string_view s);

std::string repeat(std::string_view s, int times);
bool starts_with(std::string_view s, std::string_view prefix);
bool ends_with(std::string_view s, std::string_view suffix);
std::string join(const std::vector<std::string>& parts, std::string_view separator);

// "1 documento", "3 documentos". The interface never writes "item(ns)".
std::string count(long n, std::string_view singular, std::string_view plural);
std::string number(long n);              // 4.210: the thousands with a point (DESIGN 7.2)
std::string size(std::uintmax_t bytes);  // "1,2 MB": decimal units, as file managers show them
std::string base64(std::string_view bytes, bool padding = true);
bool from_base64(std::string_view text, std::string& out);  // false on anything that is not base64
// "9 abertas, 1 atrasada": the counts that are not zero, in order, joined by ", ". Empty when all are zero.
struct Tally {
    long n;
    std::string_view singular, plural;
};
std::string tally(std::initializer_list<Tally> parts);

// Edit distance, for suggestions after a typing mistake.
int distance(std::string_view a, std::string_view b);

// Subsequence match, accent and case insensitive. Negative when it does not match.
int fuzzy(std::string_view needle, std::string_view haystack);

// A language tag as Pandoc, babel and polyglossia read it (BCP 47, its common form): pt-BR, en, de-CH-1996. An
// empty tag passes: no language said.
bool language_tag(std::string_view tag);

}  // namespace studium::text
