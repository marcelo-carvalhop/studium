#include "core/memoria.hpp"
#include "core/alteracao.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>

#include "base/error.hpp"
#include "base/files.hpp"
#include "base/transaction.hpp"
#include "base/json.hpp"
#include "base/text.hpp"
#include "core/catalog.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/resultados.hpp"

namespace studium::memoria {

namespace {

// ------------------------------------------------------------------ vocabulary

struct KindName {
    Kind kind;
    std::string_view tag, label;
};
constexpr KindName kKinds[] = {{Kind::Card, "cartao", "cartão"},           {Kind::Question, "questao", "questão"},
                               {Kind::Exercise, "exercicio", "exercício"}, {Kind::Definition, "definicao", "definição"},
                               {Kind::Formula, "formula", "fórmula"},      {Kind::Cloze, "lacunas", "lacunas"}};

// "{{c" not after a backslash: where a gap may start.
size_t gap_start(std::string_view t, size_t from) {
    for (size_t at = t.find("{{c", from); at != std::string_view::npos; at = t.find("{{c", at + 1))
        if (at == 0 || t[at - 1] != '\\') return at;
    return std::string_view::npos;
}
bool has_gaps(std::string_view t) { return gap_start(t, 0) != std::string_view::npos; }

// The file's subjects: "#+FILETAGS: :can:rede:" in its header.
std::vector<std::string> file_tags(std::string_view content) {
    std::vector<std::string> out;
    for (const std::string& line : text::lines(content.substr(0, std::min<size_t>(content.size(), 4096)))) {
        const std::string t = text::trim(line);
        if (!text::starts_with(text::fold(t), "#+filetags:")) continue;
        for (const std::string& tag : text::split(t.substr(11), ':'))
            if (!text::trim(tag).empty()) out.push_back(text::trim(tag));
    }
    return out;
}

// ------------------------------------------------------------------ Org

int heading_level(std::string_view line) {
    size_t n = 0;
    while (n < line.size() && line[n] == '*') ++n;
    return n > 0 && n < line.size() && line[n] == ' ' ? static_cast<int>(n) : 0;
}

// Tags of a heading: "Título :a:b:" -> {"a", "b"}.
std::vector<std::string> heading_tags(std::string_view heading) {
    const std::string title = text::trim(heading), kept = markup::strip_tags(title);
    if (kept.size() == title.size()) return {};
    std::vector<std::string> out;
    for (std::string& t : text::split(text::trim(std::string_view(title).substr(kept.size())), ':'))
        if (!t.empty()) out.push_back(text::plain(t));
    return out;
}

// "Para hoje" and "para  hoje" are the same question.
std::string normal(std::string_view s) {
    std::string out;
    for (const std::string& w : text::split(text::plain(s), ' '))
        if (!w.empty()) out += (out.empty() ? "" : " ") + w;
    return out;
}

std::string hash8(std::string_view s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619u;
    }
    char out[12];
    std::snprintf(out, sizeof out, "%08x", h);
    return out;
}

bool valid_id(std::string_view id) {
    if (id.size() < 4 || id.size() > 16) return false;
    return std::all_of(id.begin(), id.end(),
                       [](char c) { return markup::is_digit(c) || (c >= 'a' && c <= 'z') || c == '-'; });
}

std::string trim_block(const std::vector<std::string>& lines, size_t from, size_t to) {
    while (from < to && text::trim(lines[from]).empty()) ++from;
    while (to > from && text::trim(lines[to - 1]).empty()) --to;
    std::string out;
    for (size_t i = from; i < to; ++i) out += (i == from ? "" : "\n") + lines[i];
    return out;
}

// Cards written as headings of a file in Memoria/.
void read_card_file(const std::string& path, const std::string& content, std::vector<Card>& out,
                    std::vector<std::string>& problems) {
    const std::vector<std::string> lines = text::lines(content);
    const std::vector<std::string> filetags = file_tags(content);
    for (size_t i = 0; i < lines.size(); ++i) {
        const int level = heading_level(lines[i]);
        if (!level) continue;
        const std::string_view title = std::string_view(lines[i]).substr(static_cast<size_t>(level) + 1);
        std::optional<Kind> kind;
        std::vector<std::string> subjects = filetags;
        for (const std::string& tag : heading_tags(title)) {
            if (const std::optional<Kind> k = parse_kind(tag)) {
                if (!kind) kind = k;
            } else if (std::find(subjects.begin(), subjects.end(), tag) == subjects.end()) {
                subjects.push_back(tag);
            }
        }
        if (!kind) continue;

        Card card;
        card.kind = *kind;
        card.path = path;
        card.line = static_cast<int>(i);
        card.tags = std::move(subjects);
        const std::string heading = text::trim(markup::strip_tags(title));
        // The block: until a heading of the same level or above.
        size_t end = i + 1;
        while (end < lines.size() && (heading_level(lines[end]) == 0 || heading_level(lines[end]) > level)) ++end;
        size_t body = i + 1;
        if (body < end && (text::starts_with(text::trim(lines[body]), "SCHEDULED:") ||
                           text::starts_with(text::trim(lines[body]), "DEADLINE:")))
            ++body;
        if (body < end && text::fold(text::trim(lines[body])) == ":properties:") {
            size_t k = body + 1;
            for (; k < end && text::fold(text::trim(lines[k])) != ":end:"; ++k) {
                const std::string p = text::trim(lines[k]);
                const size_t colon = p.find(':', 1);
                if (p.empty() || p[0] != ':' || colon == std::string::npos) continue;
                const std::string key = text::plain(p.substr(1, colon - 1)), value = text::trim(p.substr(colon + 1));
                if (key == "id") card.id = text::fold(value);
                if (key == "origem") card.origin = value;
                if (key == "ref" || key == "referencia")
                    card.reference = value.size() && value[0] == '@' ? value.substr(1) : value;
            }
            body = k < end ? k + 1 : end;
        }
        // "** Resposta" separates a long statement from its answer.
        size_t answer = end;
        for (size_t k = body; k < end; ++k) {
            const int sub = heading_level(lines[k]);
            if (sub == level + 1) {
                const std::string name =
                    text::plain(text::trim(markup::strip_tags(std::string_view(lines[k]).substr(size_t(sub) + 1))));
                if (name == "resposta" || name == "gabarito" || name == "solucao") {
                    answer = k;
                    break;
                }
            }
        }
        if (card.kind == Kind::Cloze) {
            // The text with the gaps is the body, or the heading when the body is empty; load() makes one card of
            // each gap. Until then the text stands in the question, as the identifier plan reads it.
            const std::string block = trim_block(lines, body, end);
            card.question = block.empty() ? heading : block;
        } else if (answer < end) {
            const std::string statement = trim_block(lines, body, answer);
            card.question = statement.empty() ? heading : heading + "\n" + statement;
            card.answer = trim_block(lines, answer + 1, end);
        } else {
            card.question = heading;
            card.answer = trim_block(lines, body, end);
        }
        if (!card.id.empty() && !valid_id(card.id)) {
            problems.push_back(path + ", linha " + std::to_string(i + 1) + ": identificador inválido, " + card.id +
                               ".");
            card.id.clear();
            card.refused = "inválido";
        }
        if (card.question.empty()) continue;
        out.push_back(std::move(card));
        i = end - 1;
    }
}

// Cards written inside a note, an experiment or a text: "#+MEMORIA: pergunta", or "#+MEMORIA[id]: pergunta" with
// the identifier. An Org keyword either way, which no export shows.
void read_inline(const std::string& path, const std::string& content, std::vector<Card>& out,
                 const std::set<std::string>& known, std::vector<std::string>* problems = nullptr) {
    if (content.find("#+MEMORIA") == std::string::npos && content.find("#+memoria") == std::string::npos) return;
    const std::string reference = reference_of(path, content, known);  // a fichamento names its reference once
    const std::vector<std::string> lines = text::lines(content);
    const std::vector<std::string> filetags = file_tags(content);
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string t = text::trim(lines[i]);
        const std::string start = text::fold(t.substr(0, 10));
        if (start != "#+memoria:" && start != "#+memoria[") continue;
        Card card;
        card.inline_card = true;
        card.path = path;
        card.origin = path;
        card.reference = reference;
        card.tags = filetags;
        card.line = static_cast<int>(i);
        size_t text_at = 10;
        if (start.back() == '[') {
            const size_t close = t.find("]:", 10);
            if (close == std::string::npos) continue;  // not the keyword: "#+MEMORIA[" alone is text
            card.id = text::fold(t.substr(10, close - 10));
            text_at = close + 2;
            if (!valid_id(card.id)) {
                if (problems)
                    problems->push_back(path + ", linha " + std::to_string(i + 1) + ": identificador inválido, " +
                                        t.substr(10, close - 10) + ".");
                card.id.clear();
                card.refused = "inválido";
            }
        }
        const std::string rest = text::trim(t.substr(text_at));
        if (has_gaps(rest)) {
            // A cloze text written in a note: the line, and the paragraph below it when there is one.
            card.kind = Kind::Cloze;
            size_t end = i + 1;
            while (end < lines.size()) {
                const std::string next = text::trim(lines[end]);
                if (next.empty() || text::starts_with(next, "#+") || heading_level(lines[end])) break;
                ++end;
            }
            const std::string more = trim_block(lines, i + 1, end);
            card.question = more.empty() ? rest : rest + "\n" + more;
        } else if (const size_t sep = rest.find(" :: "); sep != std::string::npos) {
            card.question = text::trim(rest.substr(0, sep));
            card.answer = text::trim(rest.substr(sep + 4));
        } else {
            card.question = rest;
            size_t end = i + 1;
            while (end < lines.size()) {
                const std::string next = text::trim(lines[end]);
                if (next.empty() || text::starts_with(next, "#+") || heading_level(lines[end])) break;
                ++end;
            }
            card.answer = trim_block(lines, i + 1, end);
        }
        if (!card.question.empty()) out.push_back(std::move(card));
    }
}

// Directories that hold copies of the person's text, not the text itself.
bool copies(const std::string& path) {
    return path == "Notae/Versoes" || path == "Notae/Resultados" || path == "Scriptorium/Exportacoes" ||
           (text::starts_with(path, "Investigatio/experimentos/") && files::name(path) == "execucoes");
}

// Visits each text file under `relative`. With `problems`, a text file that cannot be read (too large, no
// permission) is said there, never passed over in silence: its cards would vanish from the deck without a word.
void walk(const std::string& root, const std::string& relative,
          const std::function<void(const std::string&, const std::string&)>& visit,
          std::vector<std::string>* problems = nullptr) {
    const std::string full = files::join(root, relative);
    if (!files::is_directory(full) || files::is_link(full)) return;
    std::vector<files::Entry> entries = files::list(full);
    std::sort(entries.begin(), entries.end(),
              [](const files::Entry& a, const files::Entry& b) { return a.name < b.name; });
    for (const files::Entry& e : entries) {
        if (e.name.empty() || e.name[0] == '.' || e.link) continue;
        const std::string path = files::join(relative, e.name);
        if (e.directory) {
            if (!copies(path)) walk(root, path, visit, problems);
        } else if (e.regular && is_text(e.name)) {
            if (!problems && e.size > files::kMaxText) continue;
            const files::Loaded l = files::load(files::join(root, path));
            if (l.ok())
                visit(path, l.bytes);
            else if (problems && !l.missing() && files::extension(path) == ".org")
                problems->push_back(path + " não pôde ser lido (" + l.reason() + "); os cartões dele não aparecem.");
        }
    }
}

// ------------------------------------------------------------------ state file

double real(const Json& j, std::string_view key, double fallback = 0) {
    const Json* v = j.find(key);
    return v && v->kind() == Json::Kind::Number ? std::strtod(v->text().c_str(), nullptr) : fallback;
}

Json number(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    while (s.size() > 1 && s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return Json::number_literal(s);
}

// "2027-03-22", strictly: the file is written by the Studium.
std::optional<Date> day(const Json& j, std::string_view key) {
    const std::string s = j.str(key);
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return std::nullopt;
    for (size_t i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (!markup::is_digit(s[i])) return std::nullopt;
    const int y = std::atoi(s.c_str()), m = std::atoi(s.c_str() + 5), d = std::atoi(s.c_str() + 8);
    if (!Date::valid(y, m, d)) return std::nullopt;
    return Date::from(y, m, d);
}

// A number as the state keeps it: the shortest text that reads back as the same double, so that a review
// computed from the file is the one computed in memory (MEM-001). Until 0.17 the file kept four decimals.
Json exact(double v) { return Json::number_literal(resultados::exact(v)); }

State read_state(const Json& j) {
    State s;
    s.stability = real(j, "estabilidade");
    s.difficulty = real(j, "dificuldade");
    s.due = day(j, "proxima");
    s.last = day(j, "ultima");
    s.reviews = static_cast<int>(j.num("revisoes"));
    s.lapses = static_cast<int>(j.num("lapsos"));
    s.suspended = day(j, "suspenso");
    s.suspend_reason = j.str("motivo_suspensao");
    s.replaced_by = j.str("substituido_por");
    s.removed = day(j, "removido");
    if (const Json* h = j.find("historico"); h && h->kind() == Json::Kind::Array)
        for (const Json& r : h->items()) {
            const auto d = day(r, "data");
            if (!d) continue;
            Review review;
            review.date = *d;
            review.grade = static_cast<int>(r.num("nota"));
            review.interval = static_cast<int>(r.num("intervalo"));
            review.parameters = r.str("parametros");
            review.retention = real(r, "retencao");
            review.stability = real(r, "estabilidade");
            review.difficulty = real(r, "dificuldade");
            if (const Json* p = r.find("recordacao"); p && p->kind() == Json::Kind::Number)
                review.recall = real(r, "recordacao");
            s.history.push_back(std::move(review));
        }
    return s;
}

// The state of a card over what the file had for it: what this version does not know stays as it was.
Json write_state(const State& s, const Json* before = nullptr) {
    Json j = before && before->is_object() ? *before : Json::object();
    j.set("estabilidade", exact(s.stability)).set("dificuldade", exact(s.difficulty));
    if (s.due) j.set("proxima", s.due->iso());
    if (s.last) j.set("ultima", s.last->iso());
    j.set("revisoes", s.reviews).set("lapsos", s.lapses);
    if (s.suspended) {
        j.set("suspenso", s.suspended->iso());
        if (!s.suspend_reason.empty()) j.set("motivo_suspensao", s.suspend_reason);
    } else {
        j.erase("suspenso");
        j.erase("motivo_suspensao");
    }
    if (!s.replaced_by.empty()) j.set("substituido_por", s.replaced_by);
    const Json* old = before ? before->find("historico") : nullptr;
    Json history = Json::array();
    for (size_t i = 0; i < s.history.size(); ++i) {
        const Review& r = s.history[i];
        Json item = old && old->kind() == Json::Kind::Array && i < old->items().size() && old->items()[i].is_object()
                        ? old->items()[i]
                        : Json::object();
        item.set("data", r.date.iso()).set("nota", r.grade).set("intervalo", r.interval);
        if (!r.parameters.empty()) {
            item.set("parametros", r.parameters).set("retencao", exact(r.retention));
            item.set("estabilidade", exact(r.stability)).set("dificuldade", exact(r.difficulty));
            if (r.recall) item.set("recordacao", exact(*r.recall));
        }
        history.push(std::move(item));
    }
    j.set("historico", std::move(history));
    return j;
}

// The state file, read for a change: what it had, and the file as it was, so that the change is written only over
// that (files::replace). Never overwritten when it could not be read, nor when it is of a newer format.
struct Opened {
    Json data;
    files::Loaded before;
};
Opened open_state(const std::string& root) {
    const std::string path = files::safe(root, std::string(kStateFile));
    Opened o;
    o.before = files::load_for_change(path);
    if (o.before.missing()) {
        o.data = Json::object();
        o.data.set("formato", 1)
            .set("algoritmo", "FSRS-6")
            .set("retencao", number(kRetention))
            .set("cartoes", Json::object());
        return o;
    }
    try {
        o.data = Json::parse(o.before.bytes);
        if (!o.data.is_object()) throw Error("não é um objeto");
        if (o.data.num("formato", 1) > 1)
            throw Error("é de uma versão mais nova do Studium (formato " + std::to_string(o.data.num("formato")) + ")");
        if (!o.data.has("cartoes")) o.data.set("cartoes", Json::object());
        if (!o.data.find("cartoes")->is_object()) throw Error("\"cartoes\" não é um objeto");
        return o;
    } catch (const std::exception& e) {
        throw Error(std::string(kStateFile) + " não pôde ser lido: " + e.what() + ". Nada foi alterado.");
    }
}

void store_state(const std::string& root, const Opened& o, const Json& j) {
    const std::string path = files::safe(root, std::string(kStateFile));
    files::make_directories(files::parent(path));
    files::replace(path, j.dump(2) + "\n", o.before);
}

// ------------------------------------------------------------------ FSRS-6

}  // namespace

// ------------------------------------------------------------------ public

std::string_view kind_label(Kind kind) {
    for (const KindName& k : kKinds)
        if (k.kind == kind) return k.label;
    return "cartão";
}

std::string_view kind_tag(Kind kind) {
    for (const KindName& k : kKinds)
        if (k.kind == kind) return k.tag;
    return "cartao";
}

std::optional<Kind> parse_kind(std::string_view s) {
    const std::string p = text::plain(text::trim(s));
    if (p == "flashcard") return Kind::Card;
    if (p == "cloze" || p == "lacuna") return Kind::Cloze;
    for (const KindName& k : kKinds)
        if (p == k.tag) return k.kind;
    return std::nullopt;
}

std::vector<Gap> gaps(std::string_view t) {
    std::vector<Gap> out;
    for (size_t at = gap_start(t, 0); at != std::string_view::npos; at = gap_start(t, at)) {
        size_t n = at + 3;
        int number = 0;
        while (n < t.size() && markup::is_digit(t[n]) && number < 1000) number = number * 10 + (t[n++] - '0');
        if (n == at + 3 || number < 1 || number > 99 || t.substr(n, 2) != "::")
            throw Error("lacuna sem número de 1 a 99: escreva {{c1::resposta}}");
        const size_t close = t.find("}}", n + 2);
        const size_t nested = t.find("{{", n + 2);
        if (close == std::string_view::npos || (nested != std::string_view::npos && nested < close))
            throw Error("lacuna c" + std::to_string(number) + " sem fechamento }}");
        const std::string_view inside = t.substr(n + 2, close - n - 2);
        Gap g;
        g.number = number;
        const size_t hint = inside.find("::");
        g.answer = text::trim(inside.substr(0, hint));
        if (hint != std::string_view::npos) g.hint = text::trim(inside.substr(hint + 2));
        if (g.answer.empty()) throw Error("lacuna c" + std::to_string(number) + " vazia");
        out.push_back(std::move(g));
        at = close + 2;
    }
    return out;
}

namespace {

// The text with each gap replaced by what `show` says, and "\{{" written as "{{".
std::string fill(std::string_view t, const std::function<std::string(const Gap&)>& show) {
    std::string out;
    size_t from = 0;
    for (size_t at = gap_start(t, 0); at != std::string_view::npos; at = gap_start(t, from)) {
        out.append(t.substr(from, at - from));
        const size_t close = t.find("}}", at);
        const std::vector<Gap> one = gaps(t.substr(at, close + 2 - at));
        out += show(one.front());
        from = close + 2;
    }
    out.append(t.substr(from));
    for (size_t at = out.find("\\{{"); at != std::string::npos; at = out.find("\\{{", at)) out.erase(at, 1);
    return out;
}

}  // namespace

std::string cloze_question(std::string_view t, int number) {
    return fill(t, [&](const Gap& g) {
        return g.number != number ? g.answer : g.hint.empty() ? std::string("[…]") : "[" + g.hint + "]";
    });
}
std::string cloze_answer(std::string_view t, int number) {
    return fill(t, [&](const Gap& g) { return g.number == number ? "[" + g.answer + "]" : g.answer; });
}

const Card* Deck::find(std::string_view id) const {
    const std::string wanted = text::fold(text::trim(id));
    if (wanted.empty()) return nullptr;
    const Card* found = nullptr;
    for (const Card& c : cards) {
        if (c.id == wanted) return &c;
        if (text::starts_with(c.id, wanted)) {
            if (found) return nullptr;  // ambiguous
            found = &c;
        }
    }
    return found;
}

const State& Deck::state(const std::string& id) const {
    static const State fresh;
    const auto it = states.find(id);
    return it == states.end() ? fresh : it->second;
}

Deck load(const std::string& root) {
    Deck deck;
    walk(
        root, "Memoria",
        [&](const std::string& path, const std::string& content) {
            if (files::extension(path) == ".org") read_card_file(path, content, deck.cards, deck.problems);
        },
        &deck.problems);
    std::set<std::string> known;
    for (const Reference& r : parse_bibtex(files::read(files::join(root, "Bibliotheca/referencias.bib"))))
        known.insert(r.key);
    for (const char* area : {"Bibliotheca", "Notae", "Investigatio", "Scriptorium"})
        walk(root, area, [&](const std::string& path, const std::string& content) {
            if (files::name(path) != "historico.org") read_inline(path, content, deck.cards, known, &deck.problems);
        });

    // Identifiers: the one written in the card, or, while it has none, one made from the question (memoria ids
    // writes it in place). A written one already taken is refused, never shared: whose reviews are whose is the
    // person's to say.
    std::map<std::string, std::string> owner;  // identifier: where it was first written
    for (Card& c : deck.cards) {
        if (c.id.empty()) continue;
        const std::string where = c.path + ", linha " + std::to_string(c.line + 1);
        if (const auto [it, fresh] = owner.emplace(c.id, where); !fresh) {
            deck.problems.push_back(where + ": identificador repetido, " + c.id + " (também em " + it->second + ").");
            c.id.clear();
            c.refused = "repetido";
        }
    }
    for (Card& c : deck.cards) {
        if (!c.id.empty()) continue;
        std::string id = hash8(normal(c.question));
        for (int salt = 1; owner.count(id); ++salt)
            id = hash8(normal(c.question) + "\n" + c.path + std::to_string(salt));
        c.id = id;
        c.derived = true;
        owner.emplace(id, c.path);
    }
    // A cloze text becomes one card for each gap number, each with its own reviews (MEM-004). Marks that cannot be
    // read are said, and the text gives no card until they are fixed: a session never stops on them.
    std::vector<Card> expanded;
    expanded.reserve(deck.cards.size());
    for (Card& c : deck.cards) {
        if (c.kind != Kind::Cloze) {
            expanded.push_back(std::move(c));
            continue;
        }
        const std::string where = c.path + ", linha " + std::to_string(c.line + 1);
        std::vector<Gap> found;
        try {
            found = gaps(c.question);
        } catch (const Error& e) {
            deck.problems.push_back(where + ": " + e.what() + ".");
            continue;
        }
        if (found.empty()) {
            deck.problems.push_back(where + ": cartão de lacunas sem lacuna; escreva {{c1::resposta}}.");
            continue;
        }
        std::set<int> numbers;
        for (const Gap& g : found) numbers.insert(g.number);
        for (const int n : numbers) {
            Card gap = c;
            gap.base = c.id;
            gap.text = c.question;
            gap.gap = n;
            gap.id = c.id + "-c" + std::to_string(n);
            gap.question = cloze_question(c.question, n);
            gap.answer = cloze_answer(c.question, n);
            expanded.push_back(std::move(gap));
        }
    }
    deck.cards = std::move(expanded);

    const std::string state_path = files::join(root, std::string(kStateFile));
    if (files::is_file(state_path)) {
        try {
            const Json j = Json::parse(files::read(state_path));
            if (const Json* cards = j.find("cartoes"); cards && cards->is_object())
                for (const auto& [id, value] : cards->members()) deck.states[id] = read_state(value);
        } catch (const std::exception& e) {
            deck.problems.push_back(std::string(kStateFile) + " não pôde ser lido: " + e.what() + ".");
        }
    }
    return deck;
}

std::string_view grade_label(int grade) {
    switch (grade) {
        case 1: return "não lembrado";
        case 2: return "difícil";
        case 3: return "bom";
        case 4: return "fácil";
        default: return "";
    }
}

double retrievability(const State& s, Date today, const Parameters& p) {
    if (s.fresh() || !s.last || s.stability <= 0) return 0;
    return fsrs::retrievability(p.w, std::max(0, today - *s.last), s.stability);
}

State schedule(const State& before, int grade, Date today, const Parameters& p) {
    if (grade < 1 || grade > 4) throw Error("Avaliação: 1 não lembrado, 2 difícil, 3 bom ou 4 fácil.");
    State s = before;
    if (s.fresh()) {
        s.stability = fsrs::initial_stability(p.w, grade);
        s.difficulty = fsrs::initial_difficulty(p.w, grade);
    } else if (s.last && *s.last >= today) {  // again on the same day
        s.stability = fsrs::same_day_stability(p.w, s.stability, grade);
        s.difficulty = fsrs::next_difficulty(p.w, s.difficulty, grade);
    } else {
        const double r = retrievability(s, today, p);
        s.stability = grade == 1 ? fsrs::forget_stability(p.w, s.difficulty, s.stability, r)
                                 : fsrs::recall_stability(p.w, s.difficulty, s.stability, r, grade);
        s.difficulty = fsrs::next_difficulty(p.w, s.difficulty, grade);
        if (grade == 1) ++s.lapses;
    }
    s.stability = std::max(s.stability, fsrs::kStabilityMin);
    const int days = grade == 1 ? 0 : fsrs::interval(p.w, s.stability, p.retention);  // forgotten: again today
    Review review;
    review.date = today;
    review.grade = grade;
    review.interval = days;
    review.parameters = p.id();
    review.retention = p.retention;
    review.stability = s.stability;
    review.difficulty = s.difficulty;
    if (!before.fresh()) review.recall = retrievability(before, today, p);
    s.due = today + days;
    s.last = today;
    ++s.reviews;
    s.history.push_back(std::move(review));
    return s;
}

bool difficult(const State& s) { return !s.fresh() && (s.lapses >= 2 || s.difficulty >= 7); }
bool forgotten(const State& s, int threshold) { return !s.fresh() && s.lapses >= std::max(1, threshold); }
int forgotten_threshold(const std::string& workspace_root) {
    try {
        const std::string chosen =
            Json::parse(files::read(files::join(workspace_root, ".studium/config.json"))).str("memoria_lapsos");
        for (const int n : {3, 4, 6, 8})
            if (chosen == std::to_string(n)) return n;
    } catch (const std::exception&) {}
    return kForgotten;
}
bool consolidated(const State& s) { return !s.fresh() && s.stability >= kConsolidated; }

std::vector<const Card*> by_due(const Deck& deck) {
    std::vector<const Card*> order;
    for (const Card& card : deck.cards) order.push_back(&card);
    const auto rank = [&](const Card* c) {
        const State& s = deck.state(c->id);
        return s.suspended ? std::pair(2, 0)
               : s.fresh() ? std::pair(1, 0)
                           : std::pair(0, s.due ? s.due->days : INT_MIN);
    };
    std::stable_sort(order.begin(), order.end(), [&](const Card* x, const Card* y) { return rank(x) < rank(y); });
    return order;
}

std::vector<std::string> queue(const Deck& deck, Date today, int new_per_day) {
    std::vector<const Card*> due, fresh;
    int introduced = 0;  // new cards already seen today
    for (const Card& c : deck.cards) {
        const State& s = deck.state(c.id);
        if (s.suspended) continue;  // out of the sessions until resumed (MEM-003)
        if (s.fresh()) {
            fresh.push_back(&c);
        } else {
            if (!s.history.empty() && s.history.front().date == today) ++introduced;
            if (s.due && *s.due <= today) due.push_back(&c);
        }
    }
    std::stable_sort(due.begin(), due.end(),
                     [&](const Card* a, const Card* b) { return *deck.state(a->id).due < *deck.state(b->id).due; });
    std::vector<std::string> out;
    for (const Card* c : due) out.push_back(c->id);
    for (const Card* c : fresh)
        if (introduced++ < new_per_day) out.push_back(c->id);
    return out;
}

std::string situation(const State& s, Date today) {
    if (s.suspended) return "suspenso";
    if (s.fresh()) return "novo";
    if (!s.due || *s.due == today) return "hoje";
    if (*s.due < today) return "atrasado " + text::count(today - *s.due, "dia", "dias");
    return "em " + text::count(*s.due - today, "dia", "dias");
}

Summary summarize(const Deck& deck, Date today) {
    Summary out;
    out.cards = static_cast<int>(deck.cards.size());
    std::map<Date, int> ahead;
    for (const Card& c : deck.cards) {
        const State& s = deck.state(c.id);
        if (s.suspended) {
            ++out.suspended;
            continue;
        }
        if (difficult(s)) ++out.difficult;
        if (consolidated(s)) ++out.consolidated;
        if (s.fresh() || !s.due) continue;
        if (*s.due <= today) {
            ++out.due;
            if (*s.due < today) ++out.late;
        } else {
            ++ahead[*s.due];
        }
    }
    const std::vector<std::string> q = queue(deck, today);
    out.fresh_today = static_cast<int>(q.size()) - out.due;
    if (!out.today() && !ahead.empty()) {
        out.next = ahead.begin()->first;
        out.next_count = ahead.begin()->second;
    }
    return out;
}

// ------------------------------------------------------------------ changes

namespace {

std::string card_block(Kind kind, const std::string& q, const std::string& answer, const std::string& origin,
                       const std::string& reference, const std::string& id, const std::vector<std::string>& tags = {}) {
    const std::vector<std::string> question_lines = text::lines(q);
    std::string tag_text = ":" + std::string(kind_tag(kind)) + ":";
    for (const std::string& t : tags)
        if (const std::string clean = org_tag(t); !clean.empty() && clean != kind_tag(kind)) tag_text += clean + ":";
    if (kind == Kind::Cloze) {
        // The heading names the text by its beginning, the gaps shown; the text itself, marks and all, is the body.
        std::string title = text::trim(text::lines(cloze_answer(q, 0)).front());
        title = text::clip(title, 60);
        std::string block = "* " + title + " " + tag_text + "\n:PROPERTIES:\n:ID:       " + id + "\n";
        if (!text::trim(origin).empty()) block += ":ORIGEM:   " + text::trim(origin) + "\n";
        if (!text::trim(reference).empty()) {
            const std::string key = text::trim(reference);
            block += ":REF:      " + (key[0] == '@' ? key.substr(1) : key) + "\n";
        }
        block += ":END:\n";
        for (const std::string& line : text::lines(text::trim(q)))
            block += (heading_level(line) ? " " : "") + line + "\n";
        return block;
    }
    std::string block = "* " + text::trim(question_lines.front()) + " " + tag_text + "\n";
    block += ":PROPERTIES:\n:ID:       " + id + "\n";
    if (!text::trim(origin).empty()) block += ":ORIGEM:   " + text::trim(origin) + "\n";
    if (!text::trim(reference).empty()) {
        const std::string key = text::trim(reference);
        block += ":REF:      " + (key[0] == '@' ? key.substr(1) : key) + "\n";
    }
    block += ":END:\n";
    // An answer line that starts with "*" would become a heading: one space keeps it text.
    const auto body = [](const std::string& s) {
        std::string out;
        for (const std::string& line : text::lines(text::trim(s)))
            out += (heading_level(line) ? " " : "") + line + "\n";
        return out;
    };
    if (question_lines.size() > 1) {
        std::string statement;
        for (size_t i = 1; i < question_lines.size(); ++i) statement += question_lines[i] + "\n";
        block += body(statement) + "** Resposta\n";
    }
    return block + body(answer);
}

}  // namespace

std::string org_tag(std::string_view t) {
    std::string out;
    for (size_t i = 0; i < t.size();) {
        const size_t at = i;
        const char32_t ch = text::decode(t, i);
        const bool ok = ch == '_' || ch == '@' || ch == '#' || ch == '%' || (ch >= '0' && ch <= '9') ||
                        (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch >= 0xC0;
        out += ok ? std::string(t.substr(at, i - at)) : std::string("_");
    }
    while (!out.empty() && out.front() == '_') out.erase(out.begin());
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

std::vector<std::string> add_many(const std::string& root, const std::vector<Draft>& drafts, const std::string& file) {
    for (const Draft& d : drafts) {
        if (text::trim(d.question).empty()) throw Error("Pergunta: preenchimento obrigatório.");
        if (d.kind == Kind::Cloze) {
            if (gaps(d.question).empty()) throw Error("Cartão de lacunas sem lacuna: escreva {{c1::resposta}}.");
        }
        for (const std::string& line : text::lines(d.question + "\n" + d.answer))
            if (text::has_control(line)) throw Error("Pergunta e resposta: caracteres de controle.");
        if (text::has_control(d.origin) || text::has_control(d.reference))
            throw Error("Origem e referência: uma única linha.");
    }
    const Deck deck = load(root);
    std::set<std::string> taken;
    for (const Card& c : deck.cards) taken.insert(c.id);
    for (const auto& [id, state] : deck.states) taken.insert(id);  // a removed card keeps its history
    std::vector<std::string> ids;
    std::string blocks;
    for (const Draft& d : drafts) {
        const std::string q = text::trim(d.question);
        std::string id = text::fold(text::trim(d.id));
        if (id.empty() || !valid_id(id) || taken.count(id)) {
            id = hash8(normal(q) + iso_now());
            for (int salt = 1; taken.count(id); ++salt) id = hash8(normal(q) + iso_now() + std::to_string(salt));
        }
        taken.insert(id);
        ids.push_back(id);
        blocks += "\n" + card_block(d.kind, q, d.answer, d.origin, d.reference, id, d.tags);
    }
    if (drafts.empty()) return ids;
    const std::string target = file.empty() ? std::string(kCardsFile) : file;
    if (!text::starts_with(target, "Memoria/") || files::extension(target) != ".org")
        throw Error("Os cartões ficam num arquivo .org de Memoria/.");
    const std::string path = files::safe(root, target);
    const files::Loaded before = files::load_for_change(path);
    std::string content =
        before.missing() ? "#+TITLE: Cartões de revisão\n#+STUDIUM_VISIBILITY: private\n" : before.bytes;
    if (!content.empty() && content.back() != '\n') content += '\n';
    content += blocks;
    files::make_directories(files::parent(path));
    files::replace(path, content, before);
    return ids;
}

std::string add(const std::string& root, Kind kind, const std::string& question, const std::string& answer,
                const std::string& origin, const std::string& reference) {
    return add_many(root, {{kind, question, answer, origin, reference, {}, {}}}).front();
}

std::string reference_of(const std::string& path, std::string_view content, const std::set<std::string>& known) {
    // Bibliotheca/Referencias/<chave>/... and Notae/Referencias/<chave>/... belong to that reference.
    for (const std::string_view area : {"Bibliotheca/Referencias/", "Notae/Referencias/"})
        if (text::starts_with(path, area)) {
            const std::string rest = path.substr(area.size());
            const std::string key = rest.substr(0, rest.find('/'));
            if (!key.empty() && rest.find('/') != std::string::npos) return key;
        }
    for (const std::string& line : text::lines(content.substr(0, std::min<size_t>(content.size(), 8192)))) {
        const std::string t = text::trim(line);
        if (text::starts_with(text::fold(t), "#+studium_referencia:")) {
            std::string key = text::trim(t.substr(21));
            if (!key.empty() && key[0] == '@') key = key.substr(1);
            if (markup::citation_key(key)) return key;
        }
    }
    for (const std::string& key : markup::cited_keys(content, false))
        if (known.count(key)) return key;
    return {};
}

namespace {

// "Lamport (1978)", "Davis e Burns (2007)", "Silva et al. (2020)": the reference as a sentence names it.
std::string narrative(const Reference& r) {
    std::vector<std::string> names;
    std::string left = r.author;
    while (!text::trim(left).empty()) {
        const size_t at = left.find(" and ");
        std::string one = text::trim(left.substr(0, at));
        left = at == std::string::npos ? "" : left.substr(at + 5);
        if (one.size() >= 2 && one.front() == '{' && one.back() == '}')
            one = one.substr(1, one.size() - 2);
        else if (const size_t comma = one.find(','); comma != std::string::npos)
            one = text::trim(one.substr(0, comma));
        else if (const size_t space = one.rfind(' '); space != std::string::npos)
            one = one.substr(space + 1);
        names.push_back(one);
    }
    std::string who = names.empty()       ? text::clip(r.title, 40)
                      : names.size() > 3  ? names.front() + " et al."
                      : names.size() == 1 ? names.front()
                                          : text::join({names.begin(), names.end() - 1}, ", ") + " e " + names.back();
    return who + " (" + (r.year.empty() ? "s.d." : r.year) + ")";
}

// The question a section of a fichamento answers, by the words of its title; empty for the reference itself.
std::string question_for(const std::string& heading, const std::string& who) {
    const std::string h = text::plain(heading);
    const auto is = [&](std::string_view w) { return text::starts_with(h, w); };
    if (is("referencia") || is("revisao de")) return {};
    if (is("problema")) return "Que problema " + who + " investiga?";
    if (is("fundamentacao")) return "Em que fundamentação teórica " + who + " se apoia?";
    if (is("metodologia") || is("metodo")) return "Qual é o método de " + who + "?";
    if (is("resultados")) return "Quais são os resultados e as evidências de " + who + "?";
    if (is("evidencias")) return "Que evidências " + who + " apresenta?";
    if (is("limitacoes")) return "Quais são as limitações de " + who + "?";
    if (is("aplicacao")) return "Como " + who + " se aplica à minha pesquisa?";
    if (is("questoes")) return "Que questões " + who + " deixa em aberto?";
    if (is("tese")) return "Qual é a tese de " + who + "?";
    if (is("argumentacao")) return "Como " + who + " sustenta a tese?";
    if (is("conclusao")) return "A que conclusão " + who + " chega?";
    return heading + ": o que diz " + who + "?";
}

// What a line of a fichamento says, without planning, drawers or keywords.
bool prose(const std::string& t) {
    return !t.empty() && t[0] != '#' && t[0] != ':' && !text::starts_with(t, "DEADLINE:") &&
           !text::starts_with(t, "SCHEDULED:") && !text::starts_with(t, "CLOSED:");
}

}  // namespace

std::vector<Draft> drafts(const std::string& path, std::string_view content, const std::string& reference,
                          const std::string& who) {
    std::vector<Draft> out;
    const std::vector<std::string> lines = text::lines(content);
    std::string title = files::stem(path);
    for (const std::string& line : lines)
        if (text::starts_with(text::fold(text::trim(line)), "#+title:")) {
            title = text::trim(text::trim(line).substr(8));
            break;
        }
    const std::string name = who.empty() ? title : who;
    for (size_t i = 0; i < lines.size(); ++i) {
        // A definition, anywhere: "- termo :: definição".
        const std::string t = text::trim(lines[i]);
        if ((text::starts_with(t, "- ") || text::starts_with(t, "+ ")) && t.find(" :: ") != std::string::npos) {
            const size_t sep = t.find(" :: ");
            const std::string term = text::trim(t.substr(2, sep - 2)), meaning = text::trim(t.substr(sep + 4));
            if (!term.empty() && !meaning.empty()) {
                size_t first = 0;
                text::decode(term, first);  // the term opens the question: its first letter in capitals
                out.push_back({Kind::Card,
                               text::upper(term.substr(0, first)) + term.substr(first) + ", segundo " + name,
                               meaning,
                               path,
                               reference,
                               {},
                               {}});
            }
            continue;
        }
        if (heading_level(lines[i]) != 1) continue;
        const std::string heading = markup::strip_tags(text::trim(std::string_view(lines[i]).substr(2)));
        const std::vector<std::string> tags = heading_tags(std::string_view(lines[i]).substr(2));
        if (std::find(tags.begin(), tags.end(), "noexport") != tags.end() ||
            std::find(tags.begin(), tags.end(), "privado") != tags.end())
            continue;
        size_t end = i + 1;
        while (end < lines.size() && heading_level(lines[end]) != 1) ++end;
        std::string answer;
        bool open = false;
        for (size_t j = i + 1; j < end; ++j) {
            const std::string u = text::trim(lines[j]);
            if (text::starts_with(text::fold(u), "#+begin_")) open = true;
            if (open) {
                if (text::starts_with(text::fold(u), "#+end_")) open = false;
                continue;
            }
            if (heading_level(lines[j])) {
                answer += markup::strip_tags(u.substr(size_t(heading_level(lines[j])) + 1)) + "\n";
                continue;
            }
            if ((text::starts_with(u, "- ") || text::starts_with(u, "+ ")) && u.find(" :: ") != std::string::npos)
                continue;  // definitions are cards of their own
            if (prose(u) || u.empty()) answer += lines[j] + "\n";
        }
        answer = text::trim(answer);
        const std::string question = question_for(heading, name);
        if (!question.empty() && !answer.empty())
            out.push_back({Kind::Question, question, answer, path, reference, {}, {}});
    }
    return out;
}

Parameters parameters(const std::string& workspace_root) {
    Parameters p;
    // The retention chosen in the general configuration: the chance of recall on the day of the review.
    try {
        const std::string chosen =
            Json::parse(files::read(files::join(workspace_root, ".studium/config.json"))).str("retencao");
        if (chosen == "85" || chosen == "95") p.retention = chosen == "85" ? 0.85 : 0.95;
    } catch (const std::exception&) {}
    const std::string path = files::join(workspace_root, std::string(kParametersFile));
    if (!files::is_file(path)) return p;
    try {
        const Json j = Json::parse(files::read(path));
        if (j.num("formato", 1) > 1) return p;  // of a newer Studium: its parameters are not understood here
        const Json* list = j.find("parametros");
        if (!list || list->kind() != Json::Kind::Array || list->items().size() != size_t(fsrs::kCount)) return p;
        fsrs::Weights w{};
        for (size_t i = 0; i < w.size(); ++i) {
            const Json& item = list->items()[i];
            if (item.kind() != Json::Kind::Number) return p;
            w[i] = std::strtod(item.text().c_str(), nullptr);
        }
        p.w = fsrs::clip(w);
        p.fitted = true;
        p.mode = j.str("ajuste");
        p.date = j.str("ajustado_em");
        p.reviews = static_cast<int>(j.num("revisoes"));
        p.cards = static_cast<int>(j.num("cartoes"));
        p.loss_before = real(j, "perda_padrao");
        p.loss_after = real(j, "perda_ajustada");
        p.rmse_before = real(j, "rmse_padrao");
        p.rmse_after = real(j, "rmse_ajustado");
        if (const Json* v = j.find("validacao"); v && v->is_object()) {
            p.cutoff = v->str("data_de_corte");
            p.train = static_cast<int>(v->num("revisoes_de_treino"));
            p.validation = static_cast<int>(v->num("revisoes_de_validacao"));
            p.baseline = v->str("comparado_com");
            p.brier_before = real(*v, "brier_antes");
            p.brier_after = real(*v, "brier_depois");
        }
    } catch (const std::exception&) {
        Parameters plain;  // a file that cannot be read never changes how cards are scheduled
        plain.retention = p.retention;
        return plain;
    }
    return p;
}

Parameters parameters_of(const std::string& project_root) {
    return parameters(files::parent(files::parent(project_root)));  // <workspace>/Proiecta/<id>
}

void save_parameters(const std::string& workspace_root, const Parameters& p) {
    Json j = Json::object();
    Json list = Json::array();
    for (const double x : p.w) {
        char b[32];
        std::snprintf(b, sizeof b, "%.6g", x);
        list.push(Json::number_literal(b));
    }
    j.set("formato", 1).set("algoritmo", "FSRS-6").set("ajuste", p.mode).set("ajustado_em", p.date);
    j.set("revisoes", p.reviews).set("cartoes", p.cards);
    j.set("perda_padrao", number(p.loss_before)).set("perda_ajustada", number(p.loss_after));
    j.set("rmse_padrao", number(p.rmse_before)).set("rmse_ajustado", number(p.rmse_after));
    if (p.validation) {  // MEM-007: what was judged, and how
        Json v = Json::object();
        v.set("metodo", "corte temporal: treino antes da data, validação a partir dela (o último quinto)");
        v.set("data_de_corte", p.cutoff).set("revisoes_de_treino", p.train).set("revisoes_de_validacao", p.validation);
        v.set("comparado_com", p.baseline);
        v.set("perda_antes", number(p.loss_before)).set("perda_depois", number(p.loss_after));
        v.set("brier_antes", number(p.brier_before)).set("brier_depois", number(p.brier_after));
        j.set("validacao", std::move(v));
    }
    j.set("parametros", std::move(list));
    const std::string path = files::join(workspace_root, std::string(kParametersFile));
    const files::Loaded before = files::load_for_change(path);
    if (before.ok()) {
        long long format = 1;
        try {
            format = Json::parse(before.bytes).num("formato", 1);
        } catch (const Error&) {}  // not JSON: the fit of nobody, and the new fit takes its place
        if (format > 1)
            throw Error(std::string(kParametersFile) +
                        " é de uma versão mais nova do Studium. Nada foi alterado; o ajuste fica para ela.");
    }
    files::make_directories(files::parent(path));
    files::replace(path, j.dump(2) + "\n", before);
}

void grade(const std::string& root, const Card& card, int value, Date today) {
    const Opened opened = open_state(root);
    Json j = opened.data;
    Json cards = *j.find("cartoes");
    const Json* current = cards.find(card.id);
    const State before = current ? read_state(*current) : State{};
    if (before.suspended)
        throw Error("Cartão suspenso desde " + before.suspended->br() + ": memoria retoma " + card.id + ".");
    cards.set(card.id, write_state(schedule(before, value, today, parameters_of(root)), current));
    j.set("cartoes", std::move(cards));
    store_state(root, opened, j);
}

void suspend(const std::string& root, const Card& card, const std::string& reason, Date today) {
    if (text::has_control(reason)) throw Error("Motivo: uma linha só.");
    const Opened opened = open_state(root);
    Json j = opened.data;
    Json cards = *j.find("cartoes");
    const Json* current = cards.find(card.id);
    State s = current ? read_state(*current) : State{};
    if (s.suspended) throw Error("O cartão já está suspenso desde " + s.suspended->br() + ".");
    s.suspended = today;
    s.suspend_reason = text::trim(reason);
    cards.set(card.id, write_state(s, current));
    j.set("cartoes", std::move(cards));
    store_state(root, opened, j);
}

Resumed resume(const std::string& root, const Card& card, Date today) {
    const Opened opened = open_state(root);
    Json j = opened.data;
    Json cards = *j.find("cartoes");
    const Json* current = cards.find(card.id);
    State s = current ? read_state(*current) : State{};
    if (!s.suspended) throw Error("O cartão não está suspenso.");
    Resumed out;
    out.state = s;
    const Parameters p = parameters_of(root);
    if (!s.fresh() && s.due) {
        out.recall_then = retrievability(s, *s.due, p);
        out.recall_now = retrievability(s, today, p);
    }
    s.suspended.reset();
    s.suspend_reason.clear();
    cards.set(card.id, write_state(s, current));
    j.set("cartoes", std::move(cards));
    store_state(root, opened, j);
    return out;
}

void remove(const std::string& root, const Card& card) {
    if (card.inline_card)
        throw Error("O cartão está escrito em " + card.path + ", linha " + std::to_string(card.line + 1) +
                    ". Tecle e para alterar a nota.");
    const std::string path = files::safe(root, card.path);
    const files::Loaded before = files::load_for_change(path);
    std::vector<std::string> lines = text::lines(before.bytes);
    const size_t at = static_cast<size_t>(card.line);
    const int level = at < lines.size() ? heading_level(lines[at]) : 0;
    // The heading is where the deck read it: its title, or for a cloze text the tag of its kind.
    const std::string title =
        level ? text::trim(markup::strip_tags(std::string_view(lines[at]).substr(size_t(level) + 1))) : "";
    bool same = level && title == text::trim(text::lines(card.question).front());
    if (level && card.gap) {
        same = false;
        for (const std::string& tag : heading_tags(std::string_view(lines[at]).substr(size_t(level) + 1)))
            same = same || parse_kind(tag) == Kind::Cloze;
    }
    if (!same) throw Error(card.path + " mudou fora do Studium. Atualize com r e repita a operação.");
    size_t end = at + 1;
    while (end < lines.size() && (heading_level(lines[end]) == 0 || heading_level(lines[end]) > level)) ++end;
    lines.erase(lines.begin() + static_cast<long>(at), lines.begin() + static_cast<long>(end));
    // The card and the mark on its reviews go together, or neither (a transaction, with a journal). The reviews stay
    // in the state, marked as removed: a removed card is not a card never studied (MEM-002).
    Transaction tx("Memoria: cartão " + card.id + " removido", files::name(root));
    tx.write(path, text::join(lines, "\n") + "\n", before);
    const std::string state_path = files::join(root, std::string(kStateFile));
    if (files::is_file(state_path)) {
        const Opened opened = open_state(root);
        Json j = opened.data;
        Json cards = *j.find("cartoes");
        const std::string prefix = card.gap ? card.base + "-c" : "";
        Json marked = Json::object();
        for (const auto& [id, value] : cards.members()) {
            Json v = value;
            if ((id == card.id || (!prefix.empty() && text::starts_with(id, prefix))) && v.is_object())
                v.set("removido", Moment::now().date.iso());
            marked.set(id, std::move(v));
        }
        j.set("cartoes", std::move(marked));
        files::make_directories(files::parent(state_path));
        tx.write(files::safe(root, std::string(kStateFile)), j.dump(2) + "\n", opened.before);
    }
    tx.commit();
}

namespace {

// Writes `id` as the identifier of the card at `line`: in place of the one written, or where memoria ids would
// write it. False when the line is not the card any more.
bool rewrite_id(std::vector<std::string>& lines, const Card& card, const std::string& id) {
    const size_t at = static_cast<size_t>(card.line);
    if (at >= lines.size()) return false;
    const std::string cr = !lines[at].empty() && lines[at].back() == '\r' ? "\r" : "";
    if (card.inline_card) {
        const size_t start = lines[at].find_first_not_of(" \t");
        if (start == std::string::npos) return false;
        const std::string head = text::fold(lines[at].substr(start, 10));
        if (head == "#+memoria:") {
            lines[at].insert(start + 9, "[" + id + "]");
            return true;
        }
        const size_t close = lines[at].find("]:", start + 10);
        if (head != "#+memoria[" || close == std::string::npos) return false;
        lines[at].replace(start + 10, close - start - 10, id);
        return true;
    }
    if (!heading_level(lines[at])) return false;
    size_t body = at + 1;
    if (body < lines.size() && (text::starts_with(text::trim(lines[body]), "SCHEDULED:") ||
                                text::starts_with(text::trim(lines[body]), "DEADLINE:")))
        ++body;
    const std::string field = ":ID:       " + id + cr;
    if (body < lines.size() && text::fold(text::trim(lines[body])) == ":properties:") {
        for (size_t k = body + 1; k < lines.size() && text::fold(text::trim(lines[k])) != ":end:"; ++k)
            if (text::fold(text::trim(lines[k])).starts_with(":id:")) {
                lines[k] = field;
                return true;
            }
        lines.insert(lines.begin() + static_cast<long>(body) + 1, field);
    } else {
        lines.insert(lines.begin() + static_cast<long>(body), {":PROPERTIES:" + cr, field, ":END:" + cr});
    }
    return true;
}

}  // namespace

std::string restart(const std::string& root, const Card& card) {
    const Deck deck = load(root);
    std::set<std::string> taken;
    for (const Card& c : deck.cards) taken.insert(c.gap ? c.base : c.id);
    for (const auto& [id, state] : deck.states) taken.insert(id);
    const std::string written = card.gap ? card.text : card.question;
    std::string fresh = hash8(normal(written) + iso_now());
    for (int salt = 1; taken.count(fresh) || !valid_id(fresh); ++salt)
        fresh = hash8(normal(written) + iso_now() + std::to_string(salt));
    const std::string old = card.gap ? card.base : card.id;
    const std::string path = files::safe(root, card.path);
    const files::Loaded before = files::load_for_change(path);
    if (!before.ok()) throw Error(card.path + " não pôde ser lido (" + before.reason() + "). Nada foi alterado.");
    std::vector<std::string> lines = text::split(before.bytes, '\n');
    if (!rewrite_id(lines, card, fresh))
        throw Error(card.path + " mudou fora do Studium. Atualize com r e repita a operação.");
    Transaction tx("Memoria: cartão " + old + " recomeçado como " + fresh, files::name(root));
    tx.write(path, text::join(lines, "\n"), before);
    const Opened opened = open_state(root);
    Json j = opened.data;
    Json cards = *j.find("cartoes");
    Json marked = Json::object();
    for (const auto& [id, value] : cards.members()) {
        Json v = value;
        if (v.is_object() && (id == old || text::starts_with(id, old + "-c")))
            v.set("substituido_por", fresh + id.substr(old.size()));
        marked.set(id, std::move(v));
    }
    j.set("cartoes", std::move(marked));
    files::make_directories(files::parent(files::safe(root, std::string(kStateFile))));
    tx.write(files::safe(root, std::string(kStateFile)), j.dump(2) + "\n", opened.before);
    tx.commit();
    return fresh;
}

// ------------------------------------------------------------------ identifiers written in place

int IdPlan::writable() const {
    return static_cast<int>(std::count_if(items.begin(), items.end(), [](const Item& i) { return i.problem.empty(); }));
}

IdPlan id_plan(const Deck& deck) {
    IdPlan plan;
    // The cards without an identifier written, by question: a question asked twice cannot say whose reviews are
    // whose once any of the two has them.
    // A cloze text is one card in its file, whatever its gaps: its identifier is the base, and the question is the
    // text as written.
    const auto written = [](const Card& c) -> const std::string& { return c.gap ? c.text : c.question; };
    const auto own = [](const Card& c) -> const std::string& { return c.gap ? c.base : c.id; };
    std::map<std::string, std::vector<const Card*>> same;
    std::set<std::pair<std::string, int>> seen;
    for (const Card& c : deck.cards)
        if (c.derived && seen.insert({c.path, c.line}).second) same[normal(written(c))].push_back(&c);
    std::set<std::string> held;
    for (const Card& c : deck.cards) held.insert(c.id);
    for (const auto& [id, state] : deck.states)
        if (!held.count(id) && state.replaced_by.empty() && !state.removed) ++plan.orphans;
    std::map<std::pair<std::string, int>, int> totals;  // the reviews of all the gaps of a text, once
    for (const Card& other : deck.cards)
        totals[{other.path, other.line}] += static_cast<int>(deck.state(other.id).history.size());
    const auto reviews_of = [&](const Card& c) { return totals[{c.path, c.line}]; };
    seen.clear();
    for (const Card& c : deck.cards) {
        if (!c.derived || !seen.insert({c.path, c.line}).second) continue;
        IdPlan::Item item;
        item.id = own(c);
        item.path = c.path;
        item.question = written(c);
        item.line = c.line;
        item.inline_card = c.inline_card;
        item.reviews = reviews_of(c);
        const auto& group = same[normal(written(c))];
        const bool reviewed =
            std::any_of(group.begin(), group.end(), [&](const Card* other) { return reviews_of(*other) > 0; }) ||
            deck.states.count(hash8(normal(written(c)))) > 0;
        if (c.refused == "repetido")
            item.problem = "identificador repetido no arquivo: escolha outro à mão";
        else if (c.refused == "inválido")
            item.problem = "identificador inválido no arquivo: corrija-o à mão";
        else if (group.size() > 1 && reviewed)
            item.problem = "pergunta repetida em " + std::to_string(group.size()) +
                           " cartões, com revisões: escreva à mão o identificador de cada um";
        plan.items.push_back(std::move(item));
    }
    return plan;
}

namespace {

// Writes the identifier of one card into the lines of its file; false when the card is not there as planned.
bool write_id(std::vector<std::string>& lines, const IdPlan::Item& item, const Card& found) {
    const size_t at = static_cast<size_t>(item.line);
    if (at >= lines.size() || found.line != item.line || !found.id.empty() || !found.refused.empty() ||
        normal(found.question) != normal(item.question))
        return false;
    const std::string cr = !lines[at].empty() && lines[at].back() == '\r' ? "\r" : "";
    if (item.inline_card) {
        // "#+MEMORIA:" becomes "#+MEMORIA[id]:", in the case it was written; nothing else of the line changes.
        const size_t start = lines[at].find_first_not_of(" \t");
        if (start == std::string::npos || text::fold(lines[at].substr(start, 10)) != "#+memoria:") return false;
        lines[at].insert(start + 9, "[" + item.id + "]");
        return true;
    }
    // A heading: ":ID:" first in its drawer, or a drawer after the heading and its planning line.
    size_t body = at + 1;
    if (body < lines.size() && (text::starts_with(text::trim(lines[body]), "SCHEDULED:") ||
                                text::starts_with(text::trim(lines[body]), "DEADLINE:")))
        ++body;
    const std::string field = ":ID:       " + item.id + cr;
    if (body < lines.size() && text::fold(text::trim(lines[body])) == ":properties:") {
        lines.insert(lines.begin() + static_cast<long>(body) + 1, field);
    } else {
        lines.insert(lines.begin() + static_cast<long>(body), {":PROPERTIES:" + cr, field, ":END:" + cr});
    }
    return true;
}

}  // namespace

std::vector<std::string> write_ids(const std::string& root, const IdPlan& plan) {
    std::map<std::string, std::vector<const IdPlan::Item*>> by_file;
    for (const IdPlan::Item& item : plan.items)
        if (item.problem.empty()) by_file[item.path].push_back(&item);
    std::vector<std::string> changed;
    if (by_file.empty()) return changed;
    Transaction tx("Memoria: identificadores escritos", files::name(root));
    for (auto& [path, items] : by_file) {
        const std::string full = files::safe(root, path);
        const files::Loaded before = files::load_for_change(full);
        if (!before.ok()) throw Error(path + " não pôde ser lido (" + before.reason() + "). Nada foi alterado.");
        // The cards of the file as it is now, read the same way the deck reads them.
        std::vector<Card> now;
        std::vector<std::string> ignored;
        if (items.front()->inline_card)
            read_inline(path, before.bytes, now, {});
        else
            read_card_file(path, before.bytes, now, ignored);
        // The lines as they are: the "\r" of a CRLF file kept, and after the last "\n" what follows it (empty when
        // the file ends with one). Joined again with "\n", the same bytes but the identifiers.
        std::vector<std::string> lines = text::split(before.bytes, '\n');
        // From the last line up, so that the lines written do not move those still to write.
        std::sort(items.begin(), items.end(),
                  [](const IdPlan::Item* a, const IdPlan::Item* b) { return a->line > b->line; });
        for (const IdPlan::Item* item : items) {
            const auto found =
                std::find_if(now.begin(), now.end(), [&](const Card& c) { return c.line == item->line; });
            if (found == now.end() || !write_id(lines, *item, *found))
                throw Error(path + " mudou depois da leitura (linha " + std::to_string(item->line + 1) +
                            "). Nada foi alterado; repita memoria ids.");
        }
        tx.write(full, text::join(lines, "\n"), before);
        changed.push_back(path);
    }
    tx.commit();
    return changed;
}

// ------------------------------------------------------------------ commands

namespace {

std::string decimal(double x, int places) {
    char b[32];
    std::snprintf(b, sizeof b, "%.*f", places, x);
    std::string s = b;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

Result changed(std::string message, std::string open = {}) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    r.open = std::move(open);
    return r;
}

Card need(const Deck& deck, const std::string& id) {
    if (const Card* c = deck.find(id)) return *c;
    throw Error("Cartão não encontrado: " + id + ". Consulte memoria lista.");
}

Result add_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const auto kind = parse_kind(a.get("tipo", "cartao"));
    if (!kind) throw Error("Tipo: cartao, questao ou exercicio.");
    const std::string question = a.rest();
    const std::string id = add(root, *kind, question, a.get("resposta"), a.get("origem"), a.get("ref"));
    const std::string_view noun = *kind == Kind::Question   ? "nova questão"
                                  : *kind == Kind::Exercise ? "novo exercício"
                                                            : "novo cartão";
    record_change(c, "Memoria: " + std::string(noun) + " " + id, {std::string(kCardsFile)});
    return changed("Cartão criado: " + id + ", " + std::string(kind_label(*kind)) + ".",
                   c.interactive ? project + "/memoria" : "");
}

Result review_command(Context& c, const Arguments&) {
    const std::string project = c.need_project();
    Result r;
    r.open = project + "/revisao";
    return r;
}

Result grade_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Deck deck = load(root);
    const Card card = need(deck, a.word(0));
    const std::string typed = text::plain(a.word(1));
    int value = typed.size() == 1 && typed[0] >= '1' && typed[0] <= '4' ? typed[0] - '0' : 0;
    for (int g = 1; g <= 4 && !value; ++g)
        if (typed == text::plain(grade_label(g))) value = g;
    if (!value) throw Error("Avaliação: 1 não lembrado, 2 difícil, 3 bom ou 4 fácil.");
    const Date today = Moment::now().date;
    grade(root, card, value, today);
    if (!a.has("sessao")) record_change(c, "Memoria: revisão de " + card.id, {std::string(kStateFile)});
    const State after = load(root).state(card.id);
    Result r = changed(card.id + ": " + std::string(grade_label(value)) + "; próxima revisão " +
                       (after.due && *after.due == today ? "hoje." : relative(*after.due, today) + "."));
    // Inside a session the panel reads the cards again by itself, and the version comes at the end.
    if (a.has("sessao")) r.changed = false;
    return r;
}

// The filters of memoria lista (MEM-003): situation, subject, origin and reference, all of them at once.
bool chosen(const Card& card, const State& s, Date today, const Arguments& a, int threshold) {
    if (a.has("dificeis") && !difficult(s)) return false;
    if (a.has("esquecidos") && !forgotten(s, threshold)) return false;
    if (a.has("hoje") && (s.suspended || (!s.fresh() && s.due && *s.due > today))) return false;
    if (a.has("situacao")) {
        const std::string want = text::plain(a.get("situacao"));
        const std::string now = text::plain(situation(s, today));
        const bool ok = want == "consolidado" ? consolidated(s)
                        : want == "dificil"   ? difficult(s)
                        : want == "esquecido" ? forgotten(s, threshold)
                        : want == "atrasado"  ? text::starts_with(now, "atrasado")
                        : want == "devido"    ? (!s.suspended && !s.fresh() && s.due && *s.due <= today)
                        : want == "agendado"  ? text::starts_with(now, "em ")
                                              : now == want;
        if (!ok) return false;
    }
    if (a.has("assunto")) {
        const std::string want = text::plain(a.get("assunto"));
        if (std::none_of(card.tags.begin(), card.tags.end(),
                         [&](const std::string& t) { return text::plain(t) == want; }))
            return false;
    }
    if (a.has("origem") &&
        text::plain(card.origin + " " + card.path).find(text::plain(a.get("origem"))) == std::string::npos)
        return false;
    if (a.has("ref") && text::fold(card.reference) != text::fold(a.get("ref"))) return false;
    return true;
}

Result list_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project();
    const Deck deck = load(c.workspace.project_path(project));
    const Date today = Moment::now().date;
    const int threshold = forgotten_threshold(c.workspace.root());
    if (a.has("situacao")) {
        static const std::set<std::string> known = {"novo",     "hoje",        "atrasado", "devido",   "agendado",
                                                    "suspenso", "consolidado", "dificil",  "esquecido"};
        if (!known.count(text::plain(a.get("situacao"))))
            throw UsageError(
                "Situação: novo, hoje, atrasado, devido, agendado, suspenso, consolidado, difícil ou esquecido.");
    }
    Result r;
    r.heads = {"cartão", "tipo", "pergunta", "próxima", "situação", "lapsos", "estabilidade", "dificuldade", "origem"};
    r.json = Json::array();
    int forgotten_cards = 0;
    for (const Card* card : by_due(deck)) {
        const State& s = deck.state(card->id);
        if (!chosen(*card, s, today, a, threshold)) continue;
        forgotten_cards += forgotten(s, threshold);
        char stability[16], difficulty[16];
        std::snprintf(stability, sizeof stability, "%.1f", s.stability);
        std::snprintf(difficulty, sizeof difficulty, "%.1f", s.difficulty);
        const std::string first = text::lines(card->question).front();
        r.rows.push_back({card->id, std::string(kind_label(card->kind)), first, s.due ? s.due->iso() : "",
                          situation(s, today), std::to_string(s.lapses), s.fresh() ? "" : stability,
                          s.fresh() ? "" : difficulty, card->origin});
        Json item = Json::object();
        item.set("id", card->id).set("tipo", kind_tag(card->kind)).set("pergunta", card->question);
        item.set("resposta", card->answer).set("arquivo", card->path).set("linha", card->line + 1);
        item.set("origem", card->origin).set("referencia", card->reference).set("situacao", situation(s, today));
        Json subjects = Json::array();
        for (const std::string& t : card->tags) subjects.push(t);
        item.set("assuntos", std::move(subjects));
        if (card->gap) item.set("texto", card->text).set("lacuna", card->gap);
        if (!s.fresh() || s.suspended) item.set("estado", write_state(s));
        r.json.push(std::move(item));
    }
    const bool filtered = a.has("dificeis") || a.has("esquecidos") || a.has("situacao") || a.has("assunto") ||
                          a.has("origem") || a.has("ref") || a.has("hoje");
    if (r.rows.empty())
        r.message = a.has("dificeis") ? "Nenhum cartão difícil."
                    : filtered        ? "Nenhum cartão com esses filtros."
                                      : "Nenhum cartão. Use memoria novo.";
    else if (forgotten_cards)
        r.message = text::count(forgotten_cards, "cartão esquecido", "cartões esquecidos") + " " +
                    std::to_string(threshold) + " vezes ou mais: reveja a formulação de " +
                    (forgotten_cards == 1 ? "dele" : "deles") + " (memoria lista --esquecidos).";
    for (const std::string& p : deck.problems) r.text += "Aviso: " + p + "\n";
    return r;
}

Result show_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project();
    const Deck deck = load(c.workspace.project_path(project));
    const Card card = need(deck, a.word(0));
    Result r;
    if (c.interactive) {
        r.open = project + "/cartao/" + card.id;
        return r;
    }
    const State& s = deck.state(card.id);
    r.text = card.question + "\n\n" + card.answer + "\n";
    if (s.suspended)
        r.text +=
            "\nSuspenso desde " + s.suspended->iso() + (s.suspend_reason.empty() ? "" : ": " + s.suspend_reason) + "\n";
    for (const Review& h : s.history)
        r.text +=
            "\n" + h.date.iso() + "  " + std::string(grade_label(h.grade)) + "  " +
            text::count(h.interval, "dia", "dias") +
            (h.parameters.empty() ? "" : "  " + h.parameters + ", retenção " + decimal(h.retention * 100, 0) + " %");
    if (!s.history.empty()) r.text += "\n";
    return r;
}

Result generate_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    std::map<std::string, Reference> refs;
    std::set<std::string> known;
    for (Reference& r : c.workspace.references(project)) {
        known.insert(r.key);
        refs.emplace(r.key, std::move(r));
    }
    std::vector<std::string> sources;
    std::string wanted = a.get("ref");
    if (!wanted.empty() && wanted[0] == '@') wanted = wanted.substr(1);
    if (!wanted.empty()) {
        if (!known.count(wanted)) throw Error("Referência fora da bibliografia do projeto: " + wanted + ".");
        const std::string folder = "Bibliotheca/Referencias/" + wanted;
        for (const files::Entry& e : files::list(files::join(root, folder)))
            if (e.regular && !e.link && files::extension(e.name) == ".org" && e.name != "historico.org")
                sources.push_back(folder + "/" + e.name);
        for (const notae::Note& n : notae::list(c.workspace, project))
            if (n.reference == wanted && !n.archived && !n.missing && n.format == "org") sources.push_back(n.path);
        for (const files::Entry& e : files::list(files::join(root, "Bibliotheca/Fichamentos"))) {
            const std::string path = "Bibliotheca/Fichamentos/" + e.name;
            if (e.regular && !e.link && files::extension(e.name) == ".org" &&
                reference_of(path, files::read(files::join(root, path)), known) == wanted)
                sources.push_back(path);
        }
    } else {
        const std::string path = text::trim(a.rest());
        if (path.empty()) throw Error("Informe o fichamento, ou a referência com --ref.");
        c.workspace.document_path(project, path);  // inside the project, not a link, a text file
        if (files::extension(path) != ".org") throw Error("Fichamento em Org: " + path + ".");
        sources.push_back(path);
    }
    std::sort(sources.begin(), sources.end());
    sources.erase(std::unique(sources.begin(), sources.end()), sources.end());
    if (sources.empty()) throw Error("Nenhum fichamento ou nota de " + wanted + ". Crie um com n em STU112.");
    std::set<std::string> existing;
    for (const Card& card : load(root).cards) existing.insert(normal(card.question));
    std::vector<Draft> all;
    for (const std::string& path : sources) {
        const std::string content = files::read(files::join(root, path));
        const std::string key = wanted.empty() ? reference_of(path, content, known) : wanted;
        const auto it = refs.find(key);
        for (Draft& d : drafts(path, content, key, it == refs.end() ? "" : narrative(it->second)))
            if (existing.insert(normal(d.question)).second) all.push_back(std::move(d));
    }
    const std::string from =
        sources.size() == 1 ? sources.front() : text::count(long(sources.size()), "arquivo", "arquivos");
    if (all.empty()) return changed("Nenhum cartão novo em " + from + ": cada seção com texto já tem o seu.");
    add_many(root, all);
    record_change(c, "Memoria: cartões de " + (wanted.empty() ? files::name(sources.front()) : wanted),
                  {std::string(kCardsFile)});
    return changed(text::count(long(all.size()), "cartão criado", "cartões criados") + " a partir de " + from +
                       ". Confira-os em STU150.",
                   c.interactive ? project + "/memoria" : "");
}

Result suspend_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Deck deck = load(root);
    const Card card = need(deck, a.word(0));
    suspend(root, card, a.get("motivo"), Moment::now().date);
    record_change(c, "Memoria: cartão " + card.id + " suspenso", {std::string(kStateFile)});
    return changed(card.id + " suspenso: fica fora das sessões, com o histórico, até memoria retoma " + card.id + ".");
}

Result resume_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Deck deck = load(root);
    const Card card = need(deck, a.word(0));
    const Date today = Moment::now().date;
    const Resumed back = resume(root, card, today);
    record_change(c, "Memoria: cartão " + card.id + " retomado", {std::string(kStateFile)});
    std::string said = card.id + " retomado; suspenso em " + back.state.suspended->br() + ".";
    if (back.state.fresh()) return changed(said + " Ainda não revisado: entra como novo.");
    const int interval = back.state.history.empty() ? 0 : back.state.history.back().interval;
    said += " O intervalo anterior era de " + text::count(interval, "dia", "dias") + ", até " + back.state.due->br();
    if (back.recall_then && back.recall_now && *back.state.due < today)
        said += "; a retenção estimada, " + decimal(*back.recall_then * 100, 0) + " % naquela data, é hoje " +
                decimal(*back.recall_now * 100, 0) + " %, e a revisão está atrasada " +
                text::count(today - *back.state.due, "dia", "dias") + ".";
    else
        said += ".";
    return changed(said);
}

Result restart_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Deck deck = load(root);
    const Card card = need(deck, a.word(0));
    const State& s = deck.state(card.id);
    if (!a.has("confirmar"))
        throw Error("Recomeçar dá a " + card.id + " um identificador novo, escrito em " + card.path + ", linha " +
                    std::to_string(card.line + 1) + ": o cartão volta a ser novo, e as " +
                    text::count(static_cast<long>(s.history.size()), "revisão", "revisões") +
                    " ficam com o identificador antigo. Repita com --confirmar.");
    const std::string fresh = restart(root, card);
    record_change(c, "Memoria: cartão " + card.id + " recomeçado", {card.path, std::string(kStateFile)});
    return changed(card.id + " recomeçado como " + fresh + (card.gap ? "-c" + std::to_string(card.gap) : "") +
                   "; o histórico fica com " + card.id + ".");
}

Result remove_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const Deck deck = load(root);
    const Card card = need(deck, a.word(0));
    if (!c.interactive && !a.has("confirmar"))
        throw Error("Remover apaga o cartão de " + card.path + ". Repita com --confirmar.");
    remove(root, card);
    record_change(c, "Memoria: cartão removido " + card.id, {card.path, std::string(kStateFile)});
    return changed("Cartão removido: " + card.id + ". As revisões ficam no estado, e a versão anterior no histórico.");
}

// memoria ids: the identifiers made from the questions, written in the cards, so that editing a question or moving
// the card keeps its reviews (ORD-004). Without --confirmar, what would be written and what is left to the person.
Result ids_command(Context& c, const Arguments& a) {
    const std::string project = c.need_project(), root = c.workspace.project_path(project);
    const IdPlan plan = id_plan(load(root));
    const int writable = plan.writable(), pending = static_cast<int>(plan.items.size()) - writable;
    Result r;
    r.heads = {"cartão", "arquivo", "linha", "revisões", "situação", "pergunta"};
    const bool writing = a.has("confirmar") && writable > 0;
    Json items = Json::array();
    for (const IdPlan::Item& item : plan.items) {
        r.rows.push_back({item.id, item.path, std::to_string(item.line + 1), std::to_string(item.reviews),
                          !item.problem.empty() ? item.problem
                          : writing             ? "escrito"
                                                : "a escrever",
                          text::lines(item.question).front()});
        Json j = Json::object();
        j.set("id", item.id).set("arquivo", item.path).set("linha", item.line + 1).set("revisoes", item.reviews);
        j.set("acao", item.problem.empty() ? "escrever" : "decidir").set("motivo", item.problem);
        j.set("pergunta", item.question);
        items.push(std::move(j));
    }
    r.json = Json::object();
    r.json.set("formato", "studium-memoria-ids").set("versao_formato", 1).set("itens", std::move(items));
    r.json.set("estados_sem_cartao", plan.orphans);
    if (plan.orphans)
        r.text = "Aviso: " +
                 text::count(plan.orphans, "estado de revisão sem cartão fica", "estados de revisão sem cartão ficam") +
                 " em " + std::string(kStateFile) + ", sem dono: nada é associado a outro cartão.\n";
    const std::string decide =
        pending ? text::count(pending, "pede", "pedem") + " decisão: escreva o identificador à mão." : "";
    if (plan.items.empty()) {
        r.message = "Todos os cartões têm identificador escrito.";
    } else if (!writing) {
        r.message = text::count(static_cast<long>(plan.items.size()), "cartão sem identificador escrito",
                                "cartões sem identificador escrito") +
                    (writable ? "; " + std::to_string(writable) + " com --confirmar." : ".") +
                    (pending ? " " + decide : "");
    } else {
        const std::vector<std::string> written = write_ids(root, plan);
        record_change(c, "Memoria: identificadores escritos em " + text::count(writable, "cartão", "cartões"), written);
        r.changed = true;
        r.json.set("escritos", writable);
        r.message = "Identificadores escritos em " + text::count(writable, "cartão", "cartões") +
                    "; as revisões seguem com cada um." + (pending ? " " + decide : "");
    }
    return r;
}

// The reviews of every project of the workspace: the memory of one person, whatever the subject.
std::vector<fsrs::History> histories(const Workspace& w) {
    std::vector<fsrs::History> out;
    for (const Project& p : w.projects()) {
        const std::string path = files::join(w.project_path(p.id), std::string(kStateFile));
        if (!files::is_file(path)) continue;
        Json j;
        try {
            j = Json::parse(files::read(path));
        } catch (const std::exception&) {
            continue;  // memoria lista shows the problem; the fitting uses what can be read
        }
        const Json* cards = j.find("cartoes");
        if (!cards || !cards->is_object()) continue;
        for (const auto& [id, value] : cards->members()) {
            fsrs::History h;
            for (const Review& r : read_state(value).history) h.push_back({r.date.days, r.grade});
            std::stable_sort(h.begin(), h.end(),
                             [](const fsrs::Review& a, const fsrs::Review& b) { return a.day < b.day; });
            if (!h.empty()) out.push_back(std::move(h));
        }
    }
    return out;
}

Result fit_command(Context& c, const Arguments& a) {
    const std::string root = c.workspace.root();
    const std::string path = files::join(root, std::string(kParametersFile));
    if (a.has("padrao")) {
        if (!files::is_file(path)) return changed("Já em uso: os parâmetros padrão do FSRS-6.");
        files::remove_file(path);
        return changed("De volta aos parâmetros padrão do FSRS-6. O próximo memoria ajusta os recalcula.");
    }
    const std::vector<fsrs::History> all = histories(c.workspace);
    // The baseline is what schedules now: the published parameters, or the fit in use.
    const Parameters current = parameters(root);
    const fsrs::Report fit = fsrs::fit(
        all, current.w, Moment::now().date.days, [&] { return c.stopped(); },
        [&](int done, int total) { c.step("ajuste dos parâmetros", done, total); });
    const std::string kept = current.fitted ? "Seguem os parâmetros do ajuste de " + current.date + "."
                                            : "Seguem os parâmetros publicados do FSRS-6.";
    const std::string future =
        fit.future
            ? " " + text::count(fit.future, "revisão com data futura ficou", "revisões com data futura ficaram") +
                  " de fora."
            : "";
    if (fit.mode == "insuficiente")
        return changed("Ainda não: " + text::count(fit.reviews, "revisão conta", "revisões contam") +
                       " para o ajuste, que precisa de " + std::to_string(fsrs::kValidate) +
                       " para treinar e validar (" + fit.decision + "). " + kept + future);
    const std::string split = text::count(fit.train, "revisão", "revisões") + " de treino, " +
                              text::count(fit.validation, "revisão", "revisões") + " de validação a partir de " +
                              Date{fit.cutoff}.br();
    const std::string scores = "perda na validação " + decimal(fit.before.loss, 3) + " com os atuais, " +
                               decimal(fit.after.loss, 3) + " com os ajustados; Brier " + decimal(fit.before.brier, 3) +
                               " e " + decimal(fit.after.brier, 3);
    if (!fit.improved)
        return changed("Nada mudou: " + fit.decision + " (" + split + "; " + scores + "). " + kept + future);
    Parameters p;
    p.w = fit.weights;
    p.fitted = true;
    p.mode = fit.mode;
    p.date = Moment::now().date.iso();
    p.reviews = fit.reviews;
    p.cards = fit.cards;
    p.loss_before = fit.before.loss;
    p.loss_after = fit.after.loss;
    p.rmse_before = fit.before.rmse;
    p.rmse_after = fit.after.rmse;
    p.brier_before = fit.before.brier;
    p.brier_after = fit.after.brier;
    p.train = fit.train;
    p.validation = fit.validation;
    p.cutoff = Date{fit.cutoff}.iso();
    p.baseline = current.id();
    save_parameters(root, p);
    return changed("Parâmetros ajustados a " + text::count(fit.cards, "cartão", "cartões") +
                   (fit.mode == "completo" ? ", os 21" : ", as estabilidades iniciais") + ": " + split + "; " + scores +
                   ". memoria ajusta --padrao volta aos publicados." + future);
}

Result parameters_command(Context& c, const Arguments&) {
    const Parameters p = parameters(c.workspace.root());
    static constexpr std::array<std::string_view, fsrs::kCount> meaning = {
        "estabilidade inicial, não lembrado",
        "estabilidade inicial, difícil",
        "estabilidade inicial, bom",
        "estabilidade inicial, fácil",
        "dificuldade inicial",
        "dificuldade inicial, efeito da nota",
        "dificuldade, passo por nota",
        "dificuldade, reversão à média",
        "estabilidade, escala da lembrança",
        "estabilidade, efeito da própria estabilidade",
        "estabilidade, efeito da recordação",
        "esquecimento, escala",
        "esquecimento, efeito da dificuldade",
        "esquecimento, efeito da estabilidade",
        "esquecimento, efeito da recordação",
        "penalidade de difícil",
        "bônus de fácil",
        "mesmo dia, escala",
        "mesmo dia, deslocamento da nota",
        "mesmo dia, efeito da estabilidade",
        "decaimento da curva de esquecimento"};
    Result r;
    r.heads = {"Parâmetro", "Valor", "Padrão", "Significado"};
    r.json = Json::object();
    Json list = Json::array();
    for (size_t i = 0; i < p.w.size(); ++i) {
        r.rows.push_back(
            {"w" + std::to_string(i), decimal(p.w[i], 4), decimal(fsrs::defaults()[i], 4), std::string(meaning[i])});
        list.push(Json::number_literal(std::to_string(p.w[i])));
    }
    r.json.set("ajustados", p.fitted).set("ajuste", p.mode).set("ajustado_em", p.date).set("revisoes", p.reviews);
    r.json.set("parametros", std::move(list));
    r.message = p.fitted ? "Ajustados em " + Date::parse(p.date, Moment::now().date).value_or(Moment::now().date).br() +
                               " a " + text::count(p.reviews, "revisão", "revisões") + "."
                         : "Parâmetros padrão do FSRS-6. memoria ajusta os aproxima das suas revisões.";
    return r;
}

}  // namespace

namespace {
std::vector<Command> base_commands();
}  // namespace

std::vector<Command> commands() {
    std::vector<Command> all = base_commands();
    for (std::vector<Command> more : {statistics_commands(), anki_commands()})
        all.insert(all.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    return all;
}

namespace {

std::vector<Command> base_commands() {
    return {
        {"memoria ajusta",
         "memoria ajustar",
         "",
         "Ajusta os parâmetros do FSRS às revisões de todos os projetos",
         {{"padrao", "", "", "volta aos parâmetros padrão do FSRS-6"}},
         Scope::Everywhere,
         fit_command,
         {.background = [](const Arguments& a) { return !a.has("padrao"); }, .cancellable = true}},
        {"memoria parametros",
         "",
         "",
         "Mostra os parâmetros do FSRS em uso e de onde vêm",
         {},
         Scope::Everywhere,
         parameters_command},
        {"memoria novo",
         "memoria nova",
         "<pergunta>",
         "Cria um cartão de revisão em Memoria/cartoes.org",
         {{"resposta", "", "<texto>", "resposta ou gabarito"},
          {"tipo", "", "<tipo>", "cartao, questao ou exercicio; flashcard vale como cartao"},
          {"origem", "", "<caminho>", "nota, experimento ou texto de onde vem o conceito"},
          {"ref", "", "<chave>", "referência bibliográfica"}},
         Scope::Everywhere,
         add_command},
        {"memoria gera",
         "memoria gerar",
         "[fichamento]",
         "Cria cartões a partir de um fichamento: uma questão por seção, um cartão por definição",
         {{"ref", "", "<chave>", "todos os fichamentos e notas de uma referência"}},
         Scope::Everywhere,
         generate_command},
        {"memoria revisa",
         "memoria revisar;memoria sessao",
         "",
         "Abre a sessão de revisão de hoje (STU154)",
         {},
         Scope::Everywhere,
         review_command},
        {"memoria lista",
         "memoria listar",
         "",
         "Lista os cartões, os de hoje primeiro",
         {{"dificeis", "", "", "só os de dois lapsos ou mais, ou dificuldade 7 ou mais"},
          {"esquecidos", "", "", "só os esquecidos tantas vezes quanto a configuração Lapsos"},
          {"hoje", "", "", "só os de hoje"},
          {"situacao", "", "<situação>",
           "novo, hoje, atrasado, devido, agendado, suspenso, consolidado, difícil, esquecido"},
          {"assunto", "", "<etiqueta>", "uma etiqueta do título ou do #+FILETAGS do arquivo"},
          {"origem", "", "<texto>", "parte do arquivo ou da origem"},
          {"ref", "", "<chave>", "a referência"},
          {"json", "", "", "saída em JSON"}},
         Scope::Everywhere,
         list_command},
        {"memoria suspende",
         "",
         "<cartão>",
         "Tira o cartão das sessões, com o histórico, até memoria retoma",
         {{"motivo", "", "<texto>", "por que, em uma linha"}},
         Scope::Everywhere,
         suspend_command},
        {"memoria retoma",
         "",
         "<cartão>",
         "Devolve o cartão às sessões e diz o que o tempo fez",
         {},
         Scope::Everywhere,
         resume_command},
        {"memoria recomeca",
         "",
         "<cartão>",
         "Dá ao cartão um identificador novo, quando ele virou outro; as revisões ficam com o antigo",
         {{"confirmar", "", "", "recomeça de fato"}},
         Scope::Everywhere,
         restart_command},
        {"memoria avalia",
         "",
         "<cartão> <1|2|3|4>",
         "Registra a lembrança: 1 não lembrado, 2 difícil, 3 bom, 4 fácil",
         {{"sessao", "", "", "parte de uma sessão: a versão é registrada ao fim dela"}},
         Scope::Everywhere,
         grade_command},
        {"memoria mostra",
         "",
         "<cartão>",
         "Mostra o cartão e o histórico de revisões (STU155)",
         {},
         Scope::Everywhere,
         show_command},
        {"memoria remove",
         "",
         "<cartão>",
         "Remove um cartão de Memoria/",
         {{"confirmar", "", "", "confirma no shell"}},
         Scope::Everywhere,
         remove_command},
        {"memoria ids",
         "memoria identificadores",
         "",
         "Escreve nos cartões os identificadores feitos da pergunta; sem --confirmar, só mostra",
         {{"confirmar", "", "", "escreve os que não pedem decisão"}, {"json", "", "", "saída em JSON"}},
         Scope::Everywhere,
         ids_command,
         {.summary = true}},
    };
}

}  // namespace

}  // namespace studium::memoria
