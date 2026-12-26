// STU1m5: a document, set for reading. Inert by design: no code runs, no link is followed.
#include <algorithm>
#include <cctype>
#include <set>
#include <map>

#include "base/files.hpp"
#include "base/text.hpp"
#include "panels/common.hpp"
#include "panels/panels.hpp"
#include "core/genres.hpp"
#include "core/indice.hpp"
#include "core/scriptorium.hpp"
#include "ui/pager.hpp"

namespace studium::panels {

namespace {

// While a Diarium entry is set for reading, its citations are written out by the bibliographies it names.
const CitationText* resolving = nullptr;

// *bold* /italic/ =code= ~code~ [[link][text]] [cite:@key] <2027-01-15 sex>
ui::Line inline_spans(std::string_view s, Style base) {
    ui::Line out;
    std::string plain;
    const auto flush = [&] {
        if (!plain.empty()) {
            out.push_back({plain, base});
            plain.clear();
        }
    };
    const auto boundary = [&](size_t i) {
        return i == 0 || std::string_view(" ([{'\"-—").find(s[i - 1]) != std::string_view::npos ||
               static_cast<unsigned char>(s[i - 1]) >= 0x80;
    };
    for (size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (text::starts_with(s.substr(i), "[[")) {
            const size_t end = s.find("]]", i);
            if (end != std::string_view::npos) {
                const std::string_view inside = s.substr(i + 2, end - i - 2);
                const size_t middle = inside.find("][");
                flush();
                out.push_back({std::string(middle == std::string_view::npos ? inside : inside.substr(middle + 2)),
                               {Ink::Link, base.bg, kUnderline}});
                i = end + 2;
                continue;
            }
        }
        if (text::starts_with(s.substr(i), "[cite")) {
            const size_t end = s.find(']', i);
            const size_t colon = s.find(':', i);
            if (end != std::string_view::npos && colon != std::string_view::npos && colon < end) {
                flush();
                std::string keys;
                for (const char k : s.substr(colon + 1, end - colon - 1))
                    if (k != '@') keys += k;
                const std::string written =
                    resolving && *resolving ? (*resolving)(s.substr(colon + 1, end - colon - 1)) : "";
                out.push_back({written.empty() ? "[" + keys + "]" : written, {Ink::Cite, base.bg}});
                i = end + 1;
                continue;
            }
        }
        if ((c == '<' || c == '[') && i + 11 < s.size() && s[i + 5] == '-' && s[i + 8] == '-') {
            const size_t end = s.find(c == '<' ? '>' : ']', i);
            const auto date = Date::parse(s.substr(i + 1, 10), Date{0});
            if (end != std::string_view::npos && date) {
                flush();
                std::string shown = date->br();
                for (const std::string& w : text::split(s.substr(i + 11, end - i - 11), ' '))
                    if (parse_time(w)) shown += " " + w;
                out.push_back({shown, {c == '<' ? Ink::Warn : Ink::Muted, base.bg}});
                i = end + 1;
                continue;
            }
        }
        if ((c == '*' || c == '/' || c == '=' || c == '~' || c == '_' || c == '+') && boundary(i) && i + 2 < s.size() &&
            s[i + 1] != ' ' && s[i + 1] != c) {
            size_t end = s.find(c, i + 2);
            while (end != std::string_view::npos &&
                   (s[end - 1] == ' ' || (end + 1 < s.size() && std::isalnum(static_cast<unsigned char>(s[end + 1])))))
                end = s.find(c, end + 1);
            if (end != std::string_view::npos) {
                flush();
                Style style = base;
                if (c == '*') {
                    style.fg = Ink::Strong;
                    style.attr = kBold;
                } else if (c == '/')
                    style.attr |= kItalic;
                else if (c == '_')
                    style.attr |= kUnderline;
                else if (c == '+')
                    style.fg = Ink::Muted;
                else
                    style.fg = Ink::Record;
                out.push_back({std::string(s.substr(i + 1, end - i - 1)), style});
                i = end + 1;
                continue;
            }
        }
        plain += c;
        ++i;
    }
    flush();
    return out;
}

struct Parsed {
    std::string title, author, date;
    std::vector<ui::Line> lines;
    std::vector<int> source;    // display line -> line of the file
    std::vector<int> headings;  // display lines
};

class Builder {
public:
    Builder(int width) : width_(width) {}

    void blank(int source) {
        if (!out.lines.empty() && !out.lines.back().empty()) add({}, source);
    }
    void add(ui::Line line, int source) {
        out.lines.push_back(std::move(line));
        out.source.push_back(source);
    }
    void paragraph(const ui::Line& spans, int source, int indent = 0) {
        for (ui::Line& l : ui::wrap_spans(spans, width_, indent)) add(std::move(l), source);
    }

    Parsed out;

private:
    int width_;
};

// Lightweight lexical colouring of literal blocks; never interpret or execute source.
ui::Line code_spans(std::string_view line, std::string_view lang) {
    static const std::set<std::string> keywords = {
        "def",    "class", "return", "import", "from",    "as",     "if",   "else",  "elif",     "for",
        "while",  "in",    "try",    "except", "finally", "raise",  "pass", "break", "continue", "with",
        "lambda", "yield", "True",   "False",  "None",    "and",    "or",   "not",   "function", "library",
        "TRUE",   "FALSE", "NULL",   "NA",     "repeat",  "next",   "let",  "const", "auto",     "int",
        "bool",   "void",  "struct", "public", "private", "include"};
    ui::Line spans;
    size_t i = 0;
    auto push = [&](size_t a, size_t b, Ink ink) { spans.push_back({std::string(line.substr(a, b - a)), {ink}}); };
    while (i < line.size()) {
        size_t start = i;
        unsigned char c = line[i];
        if ((c == '#' && (lang == "python" || lang == "python3" || lang == "r")) ||
            (c == '/' && i + 1 < line.size() && line[i + 1] == '/')) {
            push(i, line.size(), Ink::Muted);
            break;
        }
        if (c == '"' || c == '\'') {
            ++i;
            while (i < line.size()) {
                if (line[i] == '\\' && i + 1 < line.size()) {
                    i += 2;
                    continue;
                }
                if (line[i++] == c) break;
            }
            push(start, i, Ink::Record);
            continue;
        }
        if (std::isalpha(c) || c == '_') {
            ++i;
            while (i < line.size() && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '_')) ++i;
            push(start, i, keywords.count(std::string(line.substr(start, i - start))) ? Ink::Cite : Ink::Text);
            continue;
        }
        if (std::isdigit(c)) {
            ++i;
            while (i < line.size() && (std::isdigit(static_cast<unsigned char>(line[i])) || line[i] == '.')) ++i;
            push(start, i, Ink::Link);
            continue;
        }
        ++i;
        while (i < line.size() && static_cast<unsigned char>(line[i]) >= 128) ++i;
        push(start, i, Ink::Text);
    }
    return spans;
}
Parsed parse_org(const std::string& content, int width) {
    Builder b(width);
    std::vector<int> numbers;
    const std::vector<std::string> lines = text::lines(text::printable(content));
    bool drawer = false;
    bool verse_form = false;  // a poem written without VERSE blocks keeps its lines too
    std::string block, language;
    std::string pending;  // paragraph being joined
    int pending_line = 0;
    std::string quote;  // paragraph of a QUOTE block, set four columns in
    int quote_line = 0;
    const auto flush = [&] {
        if (pending.empty()) return;
        b.paragraph(inline_spans(pending, {Ink::Text}), pending_line);
        pending.clear();
    };
    const auto flush_quote = [&] {
        if (quote.empty()) return;
        for (ui::Line& l : ui::wrap_spans(inline_spans(quote, {Ink::Text}), std::max(8, width - 4))) {
            l.insert(l.begin(), {"    ", {}});
            b.add(std::move(l), quote_line);
        }
        quote.clear();
    };
    // A verse keeps its line; one that does not fit goes on four columns deeper, as printed poetry does.
    const auto verse = [&](std::string_view line, int source) {
        std::string kept(line);
        while (!kept.empty() && (kept.back() == ' ' || kept.back() == '\t')) kept.pop_back();
        const size_t lead = kept.find_first_not_of(' ');
        if (lead == std::string::npos) {
            b.blank(source);
            return;
        }
        // wrap_spans drops leading blanks: the indentation of the verse is glued by hand.
        auto wrapped = ui::wrap_spans(inline_spans(kept.substr(lead), {Ink::Text}), std::max(8, width - int(lead)), 4);
        for (ui::Line& l : wrapped) {
            if (lead) l.insert(l.begin(), {std::string(lead, ' '), {}});
            b.add(std::move(l), source);
        }
    };
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const int source = static_cast<int>(i);
        const std::string t = text::trim(line);
        const std::string lower = text::fold(t.substr(0, 24));
        if (!block.empty()) {
            if (text::starts_with(lower, "#+end_")) {
                flush_quote();
                block.clear();
                b.blank(source);
                continue;
            }
            if (block == "verse") {
                verse(line, source);
                continue;
            }
            if (block == "quote") {
                if (t.empty()) {
                    flush_quote();
                    b.blank(source);
                } else {
                    if (quote.empty()) quote_line = source;
                    quote += (quote.empty() ? "" : " ") + t;
                }
                continue;
            }
            if (block == "src" && !language.empty()) {
                auto spans = code_spans(line, language);
                spans.insert(spans.begin(), {std::string(glyphs().bar) + " ", {Ink::Trace}});
                b.add(std::move(spans), source);
            } else
                b.add({{std::string(glyphs().bar) + " ", {Ink::Trace}},
                       {line,
                        {block == "quote" ? Ink::Text : Ink::Label, Ink::Canvas, block == "quote" ? kItalic : kPlain}}},
                      source);
            continue;
        }
        if (text::starts_with(lower, "#+begin_")) {
            flush();
            block = lower.substr(8, lower.find(' ') == std::string::npos ? std::string::npos : lower.find(' ') - 8);
            language = block == "src" && lower.size() > 12 ? text::split(text::trim(lower.substr(12)), ' ').at(0) : "";
            b.blank(source);
            continue;
        }
        if (drawer) {
            if (lower == ":end:") drawer = false;
            continue;
        }
        if (t.size() > 2 && t.front() == ':' && t.back() == ':' && t.find(' ') == std::string::npos) {
            flush();
            drawer = true;
            continue;
        }
        if (text::starts_with(t, "#+")) {
            flush();
            const size_t colon = t.find(':');
            const std::string key = text::fold(t.substr(2, colon == std::string::npos ? std::string::npos : colon - 2));
            const std::string value = colon == std::string::npos ? "" : text::trim(t.substr(colon + 1));
            if (key == "title") b.out.title = value;
            if (key == "author") b.out.author = value;
            if (key == "date") b.out.date = value;
            if (key == "studium_formato") {
                const genres::Genre* g = genres::find(value);
                verse_form = g && g->verse;
            }
            continue;
        }
        if (text::starts_with(t, "# ") || t == "#") {
            flush();
            continue;
        }
        if (t.empty()) {
            flush();
            b.blank(source);
            continue;
        }
        if (t.size() >= 5 && t.find_first_not_of('-') == std::string::npos) {  // a break between scenes
            flush();
            const std::string dot(glyphs().dot);
            const std::string mark = dot + "   " + dot + "   " + dot;
            b.blank(source);
            b.add({{std::string(size_t(std::max(0, (width - text::width(mark)) / 2)), ' ') + mark, {Ink::Muted}}},
                  source);
            b.add({}, source);
            continue;
        }

        size_t stars = 0;
        while (stars < line.size() && line[stars] == '*') ++stars;
        if (stars > 0 && stars < line.size() && line[stars] == ' ') {
            flush();
            numbers.resize(stars, 0);
            ++numbers[stars - 1];
            std::string number;
            for (const int n : numbers) number += (number.empty() ? "" : ".") + std::to_string(n);
            std::string title = text::trim(line.substr(stars));
            ui::Line spans = {{number + "  ", {Ink::Muted}}};
            for (const auto& [keyword, ink] : {std::pair{"TODO", Ink::Warn}, {"DONE", Ink::Good}}) {
                if (!text::starts_with(title, std::string(keyword) + " ")) continue;
                spans.push_back({std::string(keyword) == "TODO" ? "aberta" : "concluída", {ink}});
                spans.push_back({"  ", {}});
                title = text::trim(title.substr(4));
            }
            std::string tags;
            if (const size_t space = title.find_last_of(' '); space != std::string::npos && title.size() > space + 2 &&
                                                              title[space + 1] == ':' && title.back() == ':') {
                for (const std::string& tag : text::split(title.substr(space + 1), ':'))
                    if (!tag.empty()) tags += (tags.empty() ? "" : ", ") + tag;
                title = text::trim(title.substr(0, space));
            }
            for (ui::Span& s : inline_spans(title, {Ink::Strong, Ink::Canvas, kBold})) spans.push_back(std::move(s));
            if (!tags.empty()) spans.push_back({"  " + tags, {Ink::Muted}});
            if (stars == 1 ||
                !(b.out.headings.size() && b.out.headings.back() == static_cast<int>(b.out.lines.size()) - 1))
                b.blank(source);
            b.out.headings.push_back(static_cast<int>(b.out.lines.size()));
            b.add(std::move(spans), source);
            continue;
        }
        if (text::starts_with(t, "DEADLINE:") || text::starts_with(t, "SCHEDULED:") ||
            text::starts_with(t, "CLOSED:")) {
            flush();
            std::string shown = t;
            for (const auto& [from, to] :
                 {std::pair{"DEADLINE:", "Prazo"}, {"SCHEDULED:", "Previsto"}, {"CLOSED:", "Concluída em"}}) {
                if (const size_t at = shown.find(from); at != std::string::npos)
                    shown.replace(at, std::string(from).size(), to);
            }
            b.paragraph(inline_spans(shown, {Ink::Muted}), source);
            continue;
        }
        const size_t indent = line.find_first_not_of(' ');
        const bool bullet = t.size() > 1 && (t[0] == '-' || t[0] == '+') && t[1] == ' ';
        const size_t digits = t.find_first_not_of("0123456789");
        const bool ordered = digits != std::string::npos && digits > 0 && digits < 4 &&
                             (t[digits] == '.' || t[digits] == ')') && digits + 1 < t.size() && t[digits + 1] == ' ';
        if (bullet || ordered) {
            flush();
            const std::string mark = bullet ? std::string(glyphs().item) : t.substr(0, digits + 1);
            std::string rest = text::trim(t.substr(bullet ? 2 : digits + 2));
            ui::Line spans = {{std::string(indent, ' ') + mark, {Ink::Muted}}, {" ", {}}};
            if (text::starts_with(rest, "[ ] ") || text::starts_with(rest, "[X] ") || text::starts_with(rest, "[x] ") ||
                text::starts_with(rest, "[-] ")) {
                const bool done = rest[1] == 'X' || rest[1] == 'x';
                spans.push_back({"[", {Ink::Muted}});
                spans.push_back({done ? "x" : "_", {done ? Ink::Good : Ink::Faint}});
                spans.push_back({"]", {Ink::Muted}});
                spans.push_back({" ", {}});
                rest = rest.substr(4);
            }
            for (ui::Span& s : inline_spans(rest, {Ink::Text})) spans.push_back(std::move(s));
            // The marker is glued by hand: wrap_spans would drop leading blanks.
            const int hang = static_cast<int>(indent) + text::width(mark) + 1;
            auto wrapped = ui::wrap_spans(ui::Line(spans.begin() + 2, spans.end()), width - hang, 0);
            for (size_t k = 0; k < wrapped.size(); ++k) {
                ui::Line full = {k == 0 ? ui::Span{std::string(indent, ' ') + mark + " ", {Ink::Muted}}
                                        : ui::Span{std::string(static_cast<size_t>(hang), ' '), {}}};
                for (ui::Span& s : wrapped[k]) full.push_back(std::move(s));
                b.add(std::move(full), source);
            }
            continue;
        }
        if (t[0] == '|') {
            flush();
            b.add({{line, {Ink::Text}}}, source);
            continue;
        }
        if (verse_form) {
            flush();
            verse(line, source);
            continue;
        }
        if (pending.empty()) pending_line = source;
        pending += (pending.empty() ? "" : " ") + t;
    }
    flush();
    flush_quote();
    return std::move(b.out);
}

Parsed parse_plain(const std::string& content, int width, std::string_view extension) {
    Builder b(width);
    std::string fence, language;
    const std::vector<std::string> lines = text::lines(text::printable(content));
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const int source = static_cast<int>(i);
        if (extension == ".md" || extension == ".markdown") {
            auto t = text::trim(line);
            if (fence.empty() && (text::starts_with(t, "```") || text::starts_with(t, "~~~"))) {
                size_t n = 0;
                while (n < t.size() && t[n] == t[0]) ++n;
                fence = t.substr(0, n);
                language = text::fold(text::trim(t.substr(n)));
                b.add({{line, {Ink::Muted}}}, source);
                continue;
            }
            if (!fence.empty()) {
                if (text::starts_with(t, fence) && t.find_first_not_of(fence[0]) == std::string::npos) {
                    fence.clear();
                    b.add({{line, {Ink::Muted}}}, source);
                } else
                    b.add(code_spans(line, language), source);
                continue;
            }
        }
        if (extension == ".md" && !line.empty() && line[0] == '#') {
            const size_t level = line.find_first_not_of('#');
            const std::string title = level == std::string::npos ? "" : text::trim(line.substr(level));
            if (level == 1 && b.out.title.empty()) {
                b.out.title = title;
                continue;
            }
            b.blank(source);
            b.out.headings.push_back(static_cast<int>(b.out.lines.size()));
            b.add({{title, {Ink::Strong, Ink::Canvas, kBold}}}, source);
            continue;
        }
        if (extension == ".bib") {
            Style style{Ink::Text};
            const std::string t = text::trim(line);
            if (!t.empty() && t[0] == '@') {
                const size_t brace = line.find('{');
                b.out.headings.push_back(static_cast<int>(b.out.lines.size()));
                b.add({{line.substr(0, brace == std::string::npos ? std::string::npos : brace + 1), {Ink::Muted}},
                       {brace == std::string::npos ? "" : line.substr(brace + 1), {Ink::Cite, Ink::Canvas, kBold}}},
                      source);
                continue;
            }
            if (!t.empty() && t[0] == '%') style.fg = Ink::Muted;
            const size_t equals = line.find('=');
            if (equals != std::string::npos && style.fg == Ink::Text)
                b.add({{line.substr(0, equals + 1), {Ink::Label}}, {line.substr(equals + 1), style}}, source);
            else
                b.add({{line, style}}, source);
            continue;
        }
        if (line.empty()) {
            b.add({}, source);
            continue;
        }
        // Keep an owning line alive until wrapping has copied its spans.
        ui::Line spans;
        if (extension == ".md")
            spans = inline_spans(line, {Ink::Text});
        else
            spans.push_back({line, {Ink::Text}});
        b.paragraph(spans, source);
    }
    return std::move(b.out);
}

Parsed parse(const std::string& content, std::string_view extension, int width) {
    return extension == ".org" ? parse_org(content, width) : parse_plain(content, width, extension);
}

class Reader : public Panel {
public:
    Reader(App& a, std::string path, int line) : Panel(a), path_(std::move(path)), target_(line) {
        app.workspace().document_path(app.session().id(), path_);
        refresh();
    }

    int code() const override {
        const int m = module_index(path_.substr(0, path_.find('/')));
        return m < 0 ? 105 : 115 + m * 10;
    }
    std::string title() const override {
        const int m = module_index(path_.substr(0, path_.find('/')));
        return m < 0 ? "Documento do projeto" : std::string(kModules[static_cast<size_t>(m)].name);
    }

    std::vector<KeyHint> hints() const override {
        return {{"F1", "?", "Ajuda"},   {"F3", "q", "Voltar"}, {"F4", "e", "Editar"}, {"F9", "/", "Buscar"},
                {"F6", "v", "Versões"}, {"F7", "", "Acima"},   {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return {{"j k  Espaço", "rola o texto"},
                {"g G", "início, fim"},
                {"{ }", "seção anterior, próxima seção"},
                {"e  F4", "abre no editor, na linha que está no alto da tela"}};
    }
    std::string status() const override { return "LEITURA " + pager_.position(); }
    std::string help() const override { return path_; }

    void refresh() override {
        const std::string file = files::join(app.session().root, path_);
        content_ = files::read(file);
        const auto stat = files::stat(file);
        modified_ = stat ? stat->modified : 0;
        words_ = count_words(content_);
        width_ = 0;
    }

    void draw(Area a) override {
        const int measure = std::min(a.w(), ui::kReadingWidth);
        if (width_ != measure) {
            width_ = measure;
            parsed_ = parse(content_, files::extension(path_), measure);
            pager_.lines = parsed_.lines;
            if (content_.empty())
                pager_.lines = {{{"Documento vazio ou maior que 2 MB. Tecle e para abrir no editor.", {Ink::Muted}}}};
            if (target_ > 0) {
                for (size_t i = 0; i < parsed_.source.size(); ++i)
                    if (parsed_.source[i] >= target_) {
                        pager_.show(static_cast<int>(i));
                        break;
                    }
                target_ = 0;
            }
        }
        const std::string title = parsed_.title.empty() ? files::name(path_) : parsed_.title;
        a.put(0, 0, text::clip(title, a.w()), {Ink::Strong, Ink::Canvas, kBold});
        std::string facts;
        const auto fact = [&](const std::string& s) {
            if (!s.empty()) facts += (facts.empty() ? "" : "  " + std::string(glyphs().dot) + "  ") + s;
        };
        fact(parsed_.author);
        fact("alterado " + when(modified_, app.today()));
        fact(words_ ? text::count(words_, "palavra", "palavras") : "");
        const char state = app.session().history.active() ? app.session().history.state(path_) : 0;
        fact(state ? "não registrado" : "");
        a.put(0, 1, text::clip(facts, a.w()), {Ink::Muted});
        a.rule(0, 2, measure);
        pager_.draw(a.sub(0, 4, a.w(), a.h() - 4));
    }

    bool key(const Key& k) override {
        if (k.is(Key::F4) || k.is(U'e')) {
            const size_t top = static_cast<size_t>(pager_.offset);
            app.edit(path_, pager_.offset > 0 && top < parsed_.source.size() ? parsed_.source[top] + 1 : 0);
            return true;
        }
        if (k.is(U'}')) {
            for (const int h : parsed_.headings)
                if (h > pager_.offset) {
                    pager_.offset = h;
                    break;
                }
            return true;
        }
        if (k.is(U'{')) {
            for (auto it = parsed_.headings.rbegin(); it != parsed_.headings.rend(); ++it)
                if (*it < pager_.offset) {
                    pager_.offset = *it;
                    return true;
                }
            pager_.offset = 0;
            return true;
        }
        return pager_.handle(k);
    }

private:
    std::string path_;
    int target_;
    std::string content_;
    long long modified_ = 0;
    long words_ = 0;
    int width_ = 0;
    Parsed parsed_;
    ui::Pager pager_;
};

// ---------------------------------------------------------------- STU190

class Search : public Panel {
public:
    Search(App& a, std::string query) : Panel(a), index_(a.workspace(), a.session().id()) {
        table_.columns = {{"Documento", 40}, {"Linha", 5, true}, {"Trecho"}};
        table_.operations = {{'e', "editar"}};
        edit_.set(std::move(query));
        typing_ = edit_.text.empty();
        index_.refresh();
        run();
    }

    int code() const override { return 190; }
    std::string title() const override { return "Busca"; }
    bool typing() const override { return typing_; }

    std::vector<KeyHint> hints() const override {
        if (typing_) return {{"Enter", "", "Resultados"}, {"Esc", "", "Voltar"}};
        return {{"F1", "?", "Ajuda"},      {"F3", "q", "Voltar"}, {"Enter", "", "Abrir"}, {"F4", "e", "Editar"},
                {"F9", "/", "Nova busca"}, {"F7", "", "Acima"},   {"F8", "", "Abaixo"}};
    }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        std::vector<std::pair<std::string, std::string>> out = {{"/  F9", "altera a expressão"},
                                                                {"Enter", "abre o documento na linha encontrada"},
                                                                {"e  F4", "abre no editor, na linha encontrada"}};
        for (const auto& [name, meaning] : indice::filters()) out.emplace_back(name, meaning);
        return out;
    }
    std::string status() const override { return typing_ ? "EXPRESSÃO" : "RESULTADOS " + table_.position(); }
    std::string help() const override {
        if (!problem_.empty()) return problem_;
        return "Texto como foi escrito; maiúsculas não importam, acentos sim. F1: filtros.";
    }
    void refresh() override {
        index_.refresh();  // only what changed is read again
        run();
    }

    void draw(Area a) override {
        ui::leader(a, 0, 0, 16, "Expressão", typing_ ? Ink::Focus : Ink::Label);
        edit_.draw(a, 18, 0, std::min(60, a.w() - 18), typing_, typing_ ? Ink::Strong : Ink::Text);
        const long n = static_cast<long>(matches_.size());
        ui::section(a, 0, 2, a.w(), "RESULTADOS",
                    n >= 200 ? "primeiros 200"
                    : n      ? text::count(n, "linha", "linhas")
                             : "",
                    !typing_);
        table_.empty = text::width(edit_.text) < 2 ? "Digite ao menos dois caracteres."
                       : problem_.empty()          ? "Nenhuma ocorrência."
                                          : "A expressão ainda não pode ser procurada: o motivo está abaixo.";
        table_.columns[0].width = std::clamp(a.w() * 2 / 5, 24, 48);
        table_.draw(a.sub(0, 3, a.w(), a.h() - 3), !typing_, [this](int row) {
            typing_ = false;
            table_.cursor = row;
        });
    }

    bool key(const Key& k) override {
        if (typing_) {
            if (k.is(Key::Escape) || k.is(Key::F3) || k.with_ctrl('g')) {
                app.back();
                return true;
            }
            if (k.is(Key::Enter) || k.is(Key::Tab) || k.is(Key::Down)) {
                typing_ = matches_.empty();
                return true;
            }
            if (edit_.handle(k)) {
                run();
                return true;
            }
            return false;
        }
        if (k.is(U'/') || k.is(Key::F9) || k.is(Key::Tab)) {
            typing_ = true;
            return true;
        }
        const auto r = table_.handle(k.is(Key::F4) ? Key::of(U'e') : k);
        if (matches_.empty()) return r.handled;
        if (!r.run.empty()) {
            const Match& m = matches_[static_cast<size_t>(r.run[0].first)];
            app.edit(m.path, m.line);
        } else if (r.activated) {
            const Match& m = matches_[static_cast<size_t>(table_.cursor)];
            app.open(reader(app, m.path, m.line - 1));
        }
        return r.handled;
    }

private:
    // The same search as the shell's busca, over the index this panel keeps open between keys.
    void run() {
        matches_.clear();
        problem_.clear();
        const std::string query = text::trim(edit_.text);
        std::string marked;
        if (text::width(query) >= 2) {
            try {
                const indice::Query q = indice::parse(query, app.today());
                marked = q.text;
                for (indice::Hit& h : indice::search({&index_}, q, 200).hits)
                    matches_.push_back({h.scope, h.path, std::max(h.line, 1), std::move(h.excerpt)});
            } catch (const Error& e) {
                problem_ = e.what();
            }
        }
        table_.rows.clear();
        for (const Match& m : matches_) {
            table_.rows.push_back(
                {{{m.path, Ink::Link}, {std::to_string(m.line), Ink::Muted}, {m.excerpt, Ink::Text, kPlain, marked}}});
        }
        table_.clamp();
    }

    indice::Index index_;
    ui::LineEdit edit_;
    bool typing_ = true;
    std::vector<Match> matches_;
    std::string problem_;
    ui::Table table_;
};

}  // namespace

std::vector<ui::Line> document_lines(const std::string& content, std::string_view extension, int width) {
    return parse(content, extension, width).lines;
}

std::vector<ui::Line> document_lines(const std::string& content, std::string_view extension, int width,
                                     const CitationText& cite) {
    struct Scope {
        explicit Scope(const CitationText* c) { resolving = c; }
        ~Scope() { resolving = nullptr; }
    } scope(&cite);
    return parse(content, extension, width).lines;
}

Made reader(App& app, std::string path, int line) {
    if (scriptorium::manuscript_path(path)) return scriptorium_reader(app, path, false, line + 1);
    return std::make_unique<Reader>(app, std::move(path), line);
}
Made search(App& app, std::string query) { return std::make_unique<Search>(app, std::move(query)); }

}  // namespace studium::panels
