// The design guide, enforced. Each test quotes the section of docs/DESIGN.md it protects.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <cctype>
#include <functional>

#include <map>
#include <set>

#include "check.hpp"
#include "fixture.hpp"
#include "ui/pager.hpp"
#include "ui/theme.hpp"
#include "core/bibliotheca.hpp"
#include "ui/widgets.hpp"
#include "ui/table.hpp"

using namespace studium;
using fixture::Screen;
using fixture::Space;

namespace {

const std::string kSource = STUDIUM_SOURCE;

void each_source(const std::string& folder, const std::function<void(const std::string&, const std::string&)>& visit) {
    for (const files::Entry& e : files::list(kSource + "/" + folder)) {
        const std::string path = folder + "/" + e.name;
        if (e.directory)
            each_source(path, visit);
        else if (files::extension(e.name) == ".cpp" || files::extension(e.name) == ".hpp")
            visit(path, files::read(kSource + "/" + path));
    }
}

double luminance(Rgb c) {
    const auto channel = [](uint8_t v) {
        const double x = v / 255.0;
        return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b);
}
double contrast(Ink a, Ink b) {
    const double x = luminance(swatch(a).rgb), y = luminance(swatch(b).rgb);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

const std::vector<std::string> kAddresses = {"=000",
                                             "=001",
                                             "=008",
                                             "=009",
                                             "=010",
                                             "=020",
                                             "=025",
                                             "=026",
                                             "=027",
                                             "=030",
                                             "=031",
                                             "=032",
                                             "=033",
                                             "=035",
                                             "=036",
                                             "=090",
                                             "=091",
                                             "tcc",
                                             "tcc/ficha",
                                             "tcc/contribuicoes",
                                             "tcc/copia",
                                             "tcc/papeis",
                                             "tcc/bibliotheca",
                                             "tcc/referencia-nova",
                                             "tcc/referencia/exemplo",
                                             "tcc/referencia-alterar/exemplo",
                                             "tcc/referencia-historico/exemplo",
                                             "tcc/referencia-estilos",
                                             "tcc/referencia-auditoria",
                                             "tcc/referencia-importar",
                                             "tcc/notae",
                                             "tcc/nota-nova",
                                             "tcc/nota-ficha/exemplo-nota",
                                             "tcc/nota-alterar/exemplo-nota",
                                             "tcc/nota-historico",
                                             "tcc/nota-tarefas",
                                             "tcc/nota-vinculos/exemplo-nota",
                                             "tcc/nota-promocao/exemplo-nota",
                                             "tcc/investigatio",
                                             "tcc/experimento-novo",
                                             "tcc/experimento",
                                             "tcc/diario-cientifico",
                                             "tcc/scriptorium",
                                             "tcc/bibliotecas-redacao",
                                             "tcc/composicao",
                                             "tcc/obras",
                                             "tcc/autoria-editorial",
                                             "tcc/ficha-editorial",
                                             "tcc/exportacao-manuscrito",
                                             "tcc/secao-nova",
                                             "tcc/manuscrito",
                                             "tcc/transcricao",
                                             "tcc/memoria",
                                             "tcc/cartao-novo",
                                             "tcc/revisao",
                                             "tcc/cartao",
                                             "tcc/agenda",
                                             "tcc/praesentatio",
                                             "tcc/pacote-novo",
                                             "tcc/pacote",
                                             "tcc/previa",
                                             "tcc/novo-agendamento",
                                             "tcc/dia/2027-03-19",
                                             "tcc/cronograma",
                                             "tcc/semana",
                                             "tcc/versoes",
                                             "tcc/edicoes-editoriais",
                                             "tcc/exemplaria",
                                             "tcc/recentes",
                                             "tcc/busca/prioridade",
                                             "tcc/Notae/arbitragem.org"};
void seed_bibliotheca(Space& space) {
    files::write_new(space.path + "/fonte.txt", "Fonte sintética de teste.");
    Context c{space.ws, "tcc", false};
    Arguments a;
    a.words = {"Referência de teste"};
    a.options = {
        {"chave", "exemplo"}, {"arquivo", space.path + "/fonte.txt"}, {"author", "Duarte, Marina"}, {"date", "2027"}};
    for (const auto& cmd : commands())
        if (cmd.name == "referencia nova") {
            cmd.run(c, a);
            break;
        }
    a.words = {"Nota sintética"};
    a.options = {{"id", "exemplo-nota"}, {"tipo", "tecnica"}};
    for (const auto& cmd : commands())
        if (cmd.name == "notae nova") {
            cmd.run(c, a);
            break;
        }
    // Memoria and Praesentatio: one card and one package, so that every panel has something to show.
    const auto run = [&](std::string_view name, Arguments arguments) {
        for (const auto& cmd : commands())
            if (cmd.name == name) {
                cmd.run(c, arguments);
                return;
            }
    };
    run("memoria novo", {{"Qual a taxa nominal do CAN clássico?"},
                         {{"resposta", "Até 1 Mbit/s, em redes de até 40 m."}, {"origem", "Notae/arbitragem.org"}}});
    run("praesentatio novo", {{"Relatório parcial de progresso"}, {{"destino", "orientador"}}});
    run("praesentatio inclui", {{"relatorio-parcial-de-progresso", "@exemplo"}, {}});
    // Diarium: the page of the day, with a reference of the project, and a note for a date.
    run("diario hoje", {});
    run("diario insere", {{"22/03/2027", "tcc/@exemplo"}, {}});
    run("diario nota nova", {{"Devolver o livro à biblioteca", "25/03"}, {}});
}
constexpr std::pair<int, int> kSizes[] = {{72, 20}, {80, 24}, {100, 30}, {120, 36}, {200, 50}, {200, 60}};

}  // namespace

// Section 3: colour exists only in the theme.
// A verse that does not fit goes on four columns deeper, and no space is lost: not even after a first word
// exactly as wide as the indent.
TEST(quebra_com_recuo) {
    std::vector<std::string> shown;
    for (const ui::Line& l : ui::wrap_spans({{"Quem fala primeiro no fio", {Ink::Text}}}, 12, 4)) {
        std::string t;
        for (const ui::Span& span : l) t += span.text;
        shown.push_back(t);
    }
    EQUAL(shown.size(), size_t{3});
    EQUAL(shown[0], std::string("Quem fala"));
    EQUAL(shown[1], std::string("    primeiro"));
    EQUAL(shown[2], std::string("    no fio"));
}

TEST(cor_somente_no_tema) {
    each_source("src", [](const std::string& path, const std::string& content) {
        if (text::starts_with(path, "src/ui/theme.") || text::starts_with(path, "src/term/")) return;
        if (path != "src/app/cli.cpp" && content.find("\\x1b[") != std::string::npos)
            check::fail(path.c_str(), 0, "sequência de terminal fora de src/term");
        for (size_t at = content.find("\"#"); at != std::string::npos; at = content.find("\"#", at + 1)) {
            bool hex_digits = at + 8 < content.size();
            for (size_t k = 2; k < 8 && hex_digits; ++k)
                hex_digits = std::isxdigit(static_cast<unsigned char>(content[at + k])) != 0;
            if (hex_digits && content[at + 8] == '"') check::fail(path.c_str(), 0, "cor literal: use um Ink");
        }
    });
}

// Section 3: text must be readable.
TEST(contraste) {
    for (const Ink ink : {Ink::Muted, Ink::Label, Ink::Text, Ink::Strong, Ink::Focus, Ink::Link, Ink::Record, Ink::Good,
                          Ink::Warn, Ink::Alert, Ink::Cite}) {
        if (contrast(ink, Ink::Canvas) < 4.45)
            check::fail("theme", 0, "contraste insuficiente: " + std::string(swatch(ink).token));
    }
    CHECK(contrast(Ink::Text, Ink::Selected) >= 7);
    CHECK(contrast(Ink::Canvas, Ink::Focus) >= 7);
    // UX-008: the high contrast keeps every token and stands out more than the normal palette, over the canvas and
    // over the selected row, ink by ink.
    std::vector<std::pair<double, double>> normal;
    for (int i = 0; i < static_cast<int>(Ink::Count_); ++i)
        normal.emplace_back(contrast(static_cast<Ink>(i), Ink::Canvas), contrast(static_cast<Ink>(i), Ink::Selected));
    use_high_contrast(true);
    for (int i = 0; i < static_cast<int>(Ink::Count_); ++i) {
        const Ink ink = static_cast<Ink>(i);
        if (ink == Ink::Canvas || ink == Ink::Selected) continue;
        CHECK(swatch(ink).token == standard_swatch(ink).token);
        if (contrast(ink, Ink::Canvas) + 1e-9 < normal[size_t(i)].first ||
            contrast(ink, Ink::Selected) + 1e-9 < normal[size_t(i)].second)
            check::fail("theme", 0, "alto contraste menor que o normal: " + std::string(swatch(ink).token));
    }
    CHECK(contrast(Ink::Muted, Ink::Canvas) >= 7);
    use_high_contrast(false);
}

// Section 4: every symbol has a substitute of the same width.
TEST(simbolos_com_substituto) {
    use_ascii_glyphs(false);
    const Glyphs a = glyphs();
    use_ascii_glyphs(true);
    const Glyphs b = glyphs();
    use_ascii_glyphs(false);
    const auto same = [](std::string_view x, std::string_view y) {
        EQUAL(text::width(x), 1);
        EQUAL(text::width(y), 1);
        for (const char c : y) CHECK(static_cast<unsigned char>(c) < 0x80);
    };
    same(a.rule, b.rule);
    same(a.heavy, b.heavy);
    same(a.tick, b.tick);
    same(a.major, b.major);
    same(a.start, b.start);
    same(a.delivery, b.delivery);
    same(a.milestone, b.milestone);
    same(a.entry, b.entry);
    same(a.note, b.note);
    same(a.today, b.today);
    same(a.dot, b.dot);
    same(a.dash, b.dash);
    same(a.minus, b.minus);
    same(a.bar, b.bar);
    for (int i = 0; i < 8; ++i) same(a.volume[i], b.volume[i]);
    same(a.item, b.item);
}

// Section 5: the frame is the same in every panel, at every size.
TEST(moldura_constante) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    for (const auto& [w, h] : kSizes) {
        for (const std::string& address : kAddresses) {
            Screen s(space.ws, w, h);
            if (address[0] != '=') s.app.go("tcc");
            s.app.go(address);
            const auto lines = text::lines(s.text());
            char code[8];
            std::snprintf(code, sizeof code, "STU%03d", s.code());
            const std::string where = address + " em " + std::to_string(w) + "x" + std::to_string(h);
            const auto expect = [&](bool ok, const char* what) {
                if (!ok) check::fail(where.c_str(), 0, what);
            };
            expect(static_cast<int>(lines.size()) == h, "altura diferente da janela");
            expect(text::starts_with(lines[0], std::string("  ") + code), "código do painel ausente");
            expect(lines[0].find(text::upper(s.app.panel().title())) != std::string::npos, "título ausente");
            expect(text::starts_with(lines[1], "  ─"), "fio do cabeçalho ausente");
            expect(text::starts_with(lines[static_cast<size_t>(h - 3)], "  Comando ===>"), "linha de comando ausente");
            expect(lines[static_cast<size_t>(h - 2)].find('=') != std::string::npos, "teclas ausentes");
            expect(!s.app.panel().status().empty(), "posição ausente na linha de estado");
            for (const std::string& line : lines) expect(text::width(line) <= w, "linha maior que a janela");
        }
    }
}

// Section 5.3: a count or a state is written once per screen, and what is fixed always fits.
TEST(cada_fato_uma_vez) {
    Space space;
    space.complete();
    const auto times = [](const std::string& shown, std::string_view what) {
        int n = 0;
        for (size_t at = shown.find(what); at != std::string::npos; at = shown.find(what, at + what.size())) ++n;
        return n;
    };
    for (const auto& [w, h] : kSizes) {
        Screen s(space.ws, w, h, "tcc");
        const std::string shown = s.text();
        const std::string where = "STU100 em " + std::to_string(w) + "x" + std::to_string(h);
        for (const char* fact : {"não registrado", "2 atrasadas", " documentos", " versões ", "Entrega final"}) {
            const int n = times(shown + " ", fact);
            if (n > 1) check::fail(where.c_str(), 0, "aparece " + std::to_string(n) + " vezes: " + fact);
        }
        CHECK(times(shown, "não registrado") == 1);
        CHECK(times(shown, "2 atrasadas") == 1);
        if (w >= 120)
            for (const Module& m : kModules)
                if (shown.find(m.label) == std::string::npos)
                    check::fail(where.c_str(), 0, "descrição cortada: " + std::string(m.label));
    }
}

// Section 3.3: what comes by itself, as the Lixeira erasing a project, never runs late, and warns a week ahead.
TEST(situacao_do_que_vem_sozinho) {
    const Date today = Date::from(2027, 3, 22);
    const auto is = [&](int days, std::string_view text, Ink ink) {
        const ui::Situation s = ui::due(today + days, today);
        if (s.text != text || s.ink != ink)
            check::fail("ui::due", days, "esperava " + std::string(text) + ", veio " + s.text);
    };
    is(-2, "hoje", Ink::Focus);
    is(0, "hoje", Ink::Focus);
    is(1, "amanhã", Ink::Warn);
    is(7, "em 7 dias", Ink::Warn);
    is(8, "em 8 dias", Ink::Label);
    is(30, "em 30 dias", Ink::Label);
}

// Sections 5.5 and 6.7: the explanation of a field, and every other fixed text, is read whole in 80 columns.
TEST(ajuda_inteira_em_80_colunas) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    for (const std::string& address : kAddresses) {
        Screen s(space.ws, 80, 24);
        if (address[0] != '=') s.app.go("tcc");
        s.app.go(address);
        const bool form = s.app.panel().typing();
        for (int i = 0; i < (form ? 20 : 1); ++i) {
            const std::string help = s.app.panel().help();
            const bool data = text::starts_with(help, "22/03/2027") || text::starts_with(help, "19/03/2027") ||
                              help.find(".org") != std::string::npos;
            if (!data && text::width(help) > 76)
                check::fail(address.c_str(), 0, "texto cortado em 80 colunas: " + help);
            if (form) s.press({"tab"});
        }
    }
}

// Section 6.3 (UI-TXT-004): an empty table says the fact and the next step. Every table of a panel sets its own
// text, and no screen of a project without data shows the default of the component.
TEST(estados_vazios_dizem_o_proximo_passo) {
    each_source("src/panels", [&](const std::string& path, const std::string& whole) {
        // Each class on its own: two panels of a file may name their tables alike.
        std::vector<std::string> classes;
        for (size_t from = 0, next = 0; from < whole.size(); from = next) {
            next = whole.find("\nclass ", from + 1);
            if (next == std::string::npos) next = whole.size();
            classes.push_back(whole.substr(from, next - from));
        }
        for (const std::string& content : classes) {
            size_t at = 0;
            while ((at = content.find("ui::Table ", at)) != std::string::npos) {
                at += 10;
                const size_t end = content.find_first_of(";=({", at);
                if (end == std::string::npos || content[end] != ';') continue;  // a parameter or a returned value
                for (std::string name : text::split(content.substr(at, end - at), ',')) {
                    name = std::string(text::trim(name));
                    if (name.empty() || name.find_first_of(" &*()") != std::string::npos) continue;
                    const bool own = content.find(name + ".empty =") != std::string::npos ||
                                     content.find(name + "(entry_table())") != std::string::npos ||
                                     content.find(name + "(version_table())") != std::string::npos;
                    // Drawn only with rows (STU180, what is not registered yet).
                    if (!own && !(path == "src/panels/versions.cpp" && name == "pending_"))
                        check::fail(path.c_str(), 0, "tabela sem estado vazio próprio: " + name);
                }
            }
        }
    });
    // A project with almost nothing, and the complete one: some screens refuse to open without data, and say why.
    for (const bool complete : {false, true}) {
        Space space;
        if (complete)
            space.complete();
        else
            space.simple();
        for (const auto& address : kAddresses) {
            Screen s(space.ws, 100, 30);
            try {
                if (address[0] != '=') s.app.go("tcc");
                s.app.go(address);
            } catch (const Error&) {
                continue;
            }
            if (s.shows("Nenhum registro.")) check::fail(address.c_str(), 0, "estado vazio sem o próximo passo");
        }
    }
}

// Section 8.1: F1 lists the commands of what each screen shows; every entry names commands that exist, and
// every screen with an entry exists.
TEST(comandos_de_cada_tela_existem) {
    std::set<int> codes;
    for (const PanelName& p : panel_names()) codes.insert(p.code);
    for (const int code : codes)
        for (const std::string_view entry : screen_commands(code)) {
            bool found = false;
            for (const Command& c : commands()) found = found || command_starts(c.name, entry);
            if (!found) check::fail(std::string(entry).c_str(), code, "comando inexistente na tabela de telas");
        }
    for (int code = 0; code < 1000; ++code)
        if (!screen_commands(code).empty() && !codes.count(code))
            check::fail("screen_commands", code, "tela inexistente na tabela de telas");
    CHECK(!commands_of_screen(185).empty() && commands_of_screen(185).front()->name == "scriptorium exemplaria lista");
    CHECK(commands_of_screen(91).empty());
}
// Section 8.3: the code at the top of any screen, typed after "=", opens that kind of screen.
TEST(todo_codigo_se_digita) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    for (const int code :
         {0,   1,   8,   9,   10,  20,  25,  26,  27,  30,  31,  32,  33,  35,  36,  90,  91,  100, 102,
          103, 105, 107, 108, 110, 111, 112, 113, 114, 115, 116, 117, 118, 120, 121, 122, 123, 124, 125,
          126, 127, 128, 130, 131, 132, 135, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151,
          154, 155, 160, 161, 162, 164, 165, 170, 171, 172, 175, 180, 182, 184, 185, 186, 190}) {
        Screen s(space.ws, 100, 30, "tcc");
        char typed[8];
        std::snprintf(typed, sizeof typed, "=%03d", code);
        s.press({":"}).type(typed).press({"enter"});
        if (s.code() != code) check::fail(typed, 0, "abriu STU" + std::to_string(s.code()));
    }
}

// Section 5: a window too small says so, instead of breaking the layout.
TEST(guias_em_todos_os_paineis) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    for (const auto& address : kAddresses) {
        Screen s(space.ws, 100, 30);
        if (address[0] != '=') s.app.go("tcc");
        s.app.go(address);
        if (s.app.panel().guide().empty()) check::fail(address.c_str(), 0, "guia específico ausente");
        const int from = s.code();
        s.press({"F1"});  // the help of the screen, then the whole reference (DESIGN 8.1)
        EQUAL(s.code(), from == 91 || from == 90 ? 90 : 91);
        if (from != 91 && from != 90) {
            s.press({"F1"});
            EQUAL(s.code(), 90);
        }
    }
}
TEST(janela_pequena) {
    Space space;
    space.complete();
    for (const auto& [w, h] : {std::pair{40, 12}, {71, 24}, {80, 19}, {20, 5}}) {
        Screen s(space.ws, w, h, "tcc");
        CHECK(s.text().find("Studium precisa") != std::string::npos || w < 30);
        const int previous = s.code();
        s.press({"d", "Enter", "F2", "=", "Enter"});
        EQUAL(s.code(), previous);
        s.app.resize(200, 50);
        CHECK(s.text().find("Studium precisa") == std::string::npos);
        EQUAL(s.code(), previous);
        s.app.resize(80, 24);
        EQUAL(s.code(), previous);
    }
}

TEST(grade_unicode_e_colunas_essenciais) {
    Canvas c;
    c.resize(40, 12);
    use_ascii_glyphs(true);
    c.put(0, 0, "漢́ → ∑ H₂O", {}, {0, 0, 40, 12});
    CHECK(c.text().find("漢́ > ∑ H₂O") != std::string::npos);
    c.put(0, 2, "← ↑ ↓ ‘c’ “a”", {}, {0, 0, 40, 12});
    CHECK(c.text().find("< ^ v 'c' \"a\"") != std::string::npos);
    use_ascii_glyphs(false);
    c.put(0, 1, "a\u202eb", {}, {0, 0, 40, 12});
    CHECK(c.text().find("ab") != std::string::npos);
    const std::string clipped = text::clip_middle("longa漢́漢́.sufixo", 9);
    CHECK(text::width(clipped) <= 9);
    c.resize(850, 240);
    EQUAL(c.width(), 850);
    EQUAL(c.height(), 240);
    c.put(849, 239, "X", {}, {0, 0, 850, 240});
    CHECK(c.at(849, 239).text() == "X");
    c.resize(65535, 65535);
    CHECK(c.width() == Canvas::max_width && c.height() == Canvas::max_height);
    c.resize(40, 12);
    ui::Table t;
    t.columns = {{"Identificador", 30}, {"Título", 30}, {"Situação", 30}};
    t.operations = {{'d', "remover", true}};
    t.rows = {{{{"documento muito longo"}, {"texto"}, {"ativo"}}, "id"}};
    t.draw(Area(c, {0, 0, 20, 5}), true);
    CHECK(c.text().find("Op") != std::string::npos);
    CHECK(c.text().find("document") != std::string::npos);
    for (int y = 0; y < 5; ++y)
        for (int x = 20; x < 40; ++x) CHECK(c.at(x, y).text() == " ");
}

// Section 8.1: hints are short, capitalised, and always offer the way back.
TEST(teclas_de_funcao) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    for (const std::string& address : kAddresses) {
        Screen s(space.ws, 120, 36);
        if (address[0] != '=') s.app.go("tcc");
        s.app.go(address);
        bool way_back = false;
        for (const KeyHint& hint : s.app.panel().hints()) {
            way_back = way_back || hint.key == "F3" || hint.key == "Esc";
            size_t i = 0;
            const char32_t first = text::decode(hint.label, i);
            std::string initial;
            text::encode(first, initial);
            if (text::upper(initial) != initial)
                check::fail(address.c_str(), 0, "rótulo sem maiúscula inicial: " + hint.label);
            if (text::width(hint.label) > 18) check::fail(address.c_str(), 0, "rótulo longo: " + hint.label);
        }
        if (!way_back) check::fail(address.c_str(), 0, "falta F3 ou Esc");
    }
}

// Section 8.1: four keys in the footer, F1 and the way back among them, everywhere but on the two screens where
// work starts; and never Tab or Enter, which work on every screen.
TEST(rodape_enxuto) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    for (const std::string& address : kAddresses) {
        Screen s(space.ws, 200, 50);
        if (address[0] != '=') s.app.go("tcc");
        s.app.go(address);
        const int code = s.app.panel().code();
        const auto shown = arranged_hints(s.app.panel().hints(), 196, false, true, footer_limit(code));
        bool help = false, back = false;
        for (const KeyHint& h : shown) {
            help = help || h.key == "F1";
            back = back || h.key == "F3" || h.key == "Esc";
            if (h.key == "Tab" || h.key == "Enter")
                check::fail(address.c_str(), 0, "Tab e Enter não vão ao rodapé: " + h.key + "=" + h.label);
        }
        if (!help || !back) check::fail(address.c_str(), 0, "rodapé sem F1 ou sem volta");
        if (code != 0 && code != 100 && shown.size() > 4)
            check::fail(address.c_str(), 0, "rodapé com " + std::to_string(shown.size()) + " teclas");
    }
}

// Section 7: the voice of the interface.
TEST(texto_da_interface) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    const std::vector<std::string> forbidden = {"!",   "(s)",  "(ns)", "(es)",      "[?]",        "[q]",
                                                "[n]", "Oops", "Ops",  "Por favor", "inválido(a)"};
    const auto inspect = [&](const std::string& where, const std::string& shown) {
        for (const std::string& f : forbidden)
            if (shown.find(f) != std::string::npos) check::fail(where.c_str(), 0, "texto proibido: " + f);
        for (size_t i = 0; i < shown.size();) {
            const char32_t c = text::decode(shown, i);
            if ((c >= 0x1F000 && c < 0x20000) || (c >= 0x2600 && c < 0x27C0) || (c >= 0xE000 && c < 0xF900))
                check::fail(where.c_str(), 0, "emoji ou ícone de fonte especial");
        }
    };
    for (const std::string& address : kAddresses) {
        Screen s(space.ws, 160, 50);
        if (address[0] != '=') s.app.go("tcc");
        s.app.go(address);
        inspect(address, s.text());
        for (const auto& [key, meaning] : s.app.panel().guide()) inspect(address + " (ajuda)", meaning);
    }
    for (const Command& c : commands()) {
        inspect(std::string(c.name), std::string(c.help));
        if (!c.help.empty() && c.help.back() == '.')
            check::fail(std::string(c.name).c_str(), 0, "a ajuda de um comando não termina em ponto");
    }
}

// Sections 8.3 and 8.4: names of commands are unique, and every panel has an address.
TEST(gramatica_dos_comandos) {
    std::vector<std::string> names;
    for (const Command& c : commands()) {
        names.emplace_back(c.name);
        if (!c.aliases.empty())
            for (const std::string& a : text::split(c.aliases, ';')) names.push_back(a);
    }
    std::sort(names.begin(), names.end());
    for (size_t i = 1; i < names.size(); ++i)
        if (names[i] == names[i - 1]) check::fail("commands", 0, "nome repetido: " + names[i]);
    for (const PanelName& p : panel_names()) CHECK(p.word == text::slug(p.word) && !p.title.empty());
}

// Section 3: the editors use the same palette. A colour changed in one place must be changed in all.
TEST(tokens_iguais_nos_editores) {
    const std::string vim = files::read(kSource + "/editors/vim/colors/studium.vim");
    const std::string emacs = files::read(kSource + "/editors/emacs/studium-theme.el");
    const std::string guide = files::read(kSource + "/docs/DESIGN.md");
    for (int i = 0; i < static_cast<int>(Ink::Count_); ++i) {
        use_high_contrast(false);  // the editors share the normal palette
        const Swatch& s = swatch(static_cast<Ink>(i));
        const std::string color(hex(static_cast<Ink>(i))), token(s.token);
        const size_t in_vim = vim.find("'" + token + "':");
        if (in_vim == std::string::npos || vim.substr(in_vim, 40).find(color) == std::string::npos)
            check::fail("studium.vim", 0, token + " deveria ser " + color);
        if (emacs.find("(" + token + " \"" + color + "\")") == std::string::npos)
            check::fail("studium-theme.el", 0, token + " deveria ser " + color);
        if (guide.find("`" + token + "`") == std::string::npos || guide.find(color) == std::string::npos)
            check::fail("DESIGN.md", 0, token + " " + color + " não documentado");
    }
}

// The registry as a script meets it, against tests/registro.txt: the name, the aliases, the arguments, where the
// command runs, how it runs (Course) and its options, in the order of the help. The help does not show the course,
// and a command that moves from one module to another must keep it, or a script reads something else. After an
// intended change: ATUALIZAR=1 build/tests/test_design registro, and reread the file.
TEST(registro_dos_comandos) {
    std::string shown;
    for (const Command& c : commands()) {
        std::vector<std::string> course, options;
        if (c.course.background) course.push_back(c.course.background(Arguments{}) ? "fundo" : "fundo-condicional");
        if (c.course.cancellable) course.push_back("cancelavel");
        if (c.course.summary) course.push_back("resumo");
        for (const Option& o : c.options)
            options.push_back(std::string(o.name) + (o.alias.empty() ? "" : "/" + std::string(o.alias)) +
                              (o.value.empty() ? "" : "="));
        const char* scope = c.scope == Scope::Everywhere ? "todos" : c.scope == Scope::Shell ? "shell" : "interface";
        shown += std::string(c.name) + "\t" + std::string(c.aliases) + "\t" + std::string(c.arguments) + "\t" + scope +
                 "\t" + text::join(course, " ") + "\t" + text::join(options, " ") + "\n";
    }
    const std::string file = kSource + "/tests/registro.txt";
    if (std::getenv("ATUALIZAR")) {
        files::write_atomic(file, shown);
        return;
    }
    const auto got = text::lines(shown), want = text::lines(files::read(file));
    for (size_t i = 0; i < std::max(got.size(), want.size()); ++i) {
        const std::string g = i < got.size() ? got[i] : "", w = i < want.size() ? want[i] : "";
        if (g != w) {
            check::fail(file.c_str(), static_cast<int>(i + 1),
                        "o registro mudou\n        esperado: " + w + "\n        obtido:   " + g);
            return;
        }
    }
}

// The manual pages name every group of commands of the registry, in Portuguese and in English; the completion of the
// three shells asks the registry itself (studium __completar), so that a command added exists there too.
TEST(manual_e_completacao_pelo_registro) {
    std::set<std::string> groups;
    for (const Command& c : commands())
        if (c.name.front() != '_' && c.scope != Scope::Interface)
            groups.insert(std::string(command_group(c).empty() ? c.name : command_group(c)));
    for (const char* page : {"man/pt_BR/studium.1", "man/studium.1"}) {
        const std::string text = files::read(kSource + "/" + page);
        for (const std::string& g : groups)
            if (text.find("\n.B " + g + "\n") == std::string::npos)
                check::fail(page, 0, "o grupo de comandos " + g + " não está na página de manual");
    }
    for (const char* shell : {"shell/studium.bash", "shell/studium.zsh", "shell/studium.fish"})
        if (files::read(kSource + "/" + shell).find("studium __completar") == std::string::npos)
            check::fail(shell, 0, "a completação não pergunta ao registro");
}

// The documentation moves without losing its way: every relative link of a Markdown file of the repository reaches a
// file, and every document under docs/ that the code, the tests and the tools name exists.
TEST(documentacao_sem_links_quebrados) {
    namespace fs = std::filesystem;
    for (auto it = fs::recursive_directory_iterator(kSource); it != fs::recursive_directory_iterator(); ++it) {
        const std::string name = it->path().filename().string();
        if (it->is_directory() && (name.front() == '.' || text::starts_with(name, "build"))) {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file()) continue;
        const std::string ext = it->path().extension().string();
        const std::string content = files::read(it->path().string(), 8u << 20);
        const std::string shown = it->path().lexically_relative(kSource).string();
        if (ext == ".md") {
            for (size_t at = content.find("]("); at != std::string::npos; at = content.find("](", at + 2)) {
                const size_t end = content.find_first_of(")# \n", at + 2);
                if (end == std::string::npos) break;
                const std::string target = content.substr(at + 2, end - at - 2);
                if (content[end] == ' ' || content[end] == '\n') continue;  // code, not a link: f(int i)
                if (target.empty() || target.find(':') != std::string::npos || target.front() == '/') continue;
                if (!fs::exists(it->path().parent_path() / target))
                    check::fail(shown.c_str(), 0, "link quebrado: " + target);
            }
        }
        if (ext == ".md" || ext == ".cpp" || ext == ".hpp" || ext == ".py" || ext == ".sh" || ext == ".yml") {
            for (size_t at = content.find("docs/"); at != std::string::npos; at = content.find("docs/", at + 5)) {
                if (at > 0 && (std::isalnum(static_cast<unsigned char>(content[at - 1])) || content[at - 1] == '/' ||
                               content[at - 1] == '.'))
                    continue;
                size_t end = at + 5;
                while (end < content.size() && (std::isalnum(static_cast<unsigned char>(content[end])) ||
                                                std::string_view("_/.-").find(content[end]) != std::string_view::npos))
                    ++end;
                std::string path = content.substr(at, end - at);
                while (!path.empty() && path.back() == '.') path.pop_back();  // the end of a sentence
                if (text::ends_with(path, ".md") && !fs::exists(fs::path(kSource) / path))
                    check::fail(shown.c_str(), 0, "documento inexistente: " + path);
            }
        }
    }
}

// The figures of the documentation are drawn by tools/telas.sh from the demonstration project: two of them alike,
// byte for byte, means one address drew another screen (STU182 once drew STU180).
TEST(figuras_distintas) {
    std::map<std::string, std::string> seen;
    for (const files::Entry& e : files::list(kSource + "/docs/telas")) {
        if (files::extension(e.name) != ".svg") continue;
        const std::string sha = files::sha256_of(kSource + "/docs/telas/" + e.name);
        if (const auto it = seen.find(sha); it != seen.end())
            check::fail(("docs/telas/" + e.name).c_str(), 0, "igual a " + it->second);
        seen[sha] = e.name;
    }
}

// ARCHITECTURE, Camadas: a layer includes only the layers above it. Two exceptions are said there: src/term draws
// with the tokens of ui/theme, and App (app/app*.cpp) builds the panels (panels/panels.hpp); src/ui knows the domain
// only by core/agenda. Inside src/core a module is a header and the files that share its first word (bibliotheca_*).
// The foundation includes only itself, and the modules form no cycle: what a module shows of one above it is handed
// down to it by core/conhecimento, never asked from below.
TEST(camadas_e_dependencias) {
    const std::map<std::string, int> rank = {{"base", 0}, {"core", 1}, {"term", 2},
                                             {"ui", 3},   {"app", 4},  {"panels", 5}};
    const std::set<std::string> foundation = {"workspace", "catalog", "markup",     "history", "command",
                                              "alteracao", "origem",  "assinatura", "genres",  "settings"};
    const auto module = [](const std::string& path) {  // "core/bibliotheca_importacao.cpp" -> "bibliotheca"
        const std::string name = files::stem(path.substr(path.find('/') + 1));
        return name.substr(0, name.find('_'));
    };
    std::map<std::string, std::set<std::string>> uses;  // among the modules of src/core
    for (const auto& [layer, at] : rank) {
        each_source("src/" + layer, [&](const std::string& path, const std::string& content) {
            const std::string from = path.substr(4);  // "core/x.cpp"
            for (const std::string& line : text::lines(content)) {
                const std::string t = text::trim(line);
                if (!text::starts_with(t, "#include \"")) continue;
                const std::string to = t.substr(10, t.find('"', 10) - 10);
                const std::string target = to.substr(0, to.find('/'));
                const auto r = rank.find(target);
                if (r == rank.end()) continue;  // embedded.hpp, generated
                const bool allowed = r->second <= at || (layer == "term" && to == "ui/theme.hpp") ||
                                     (text::starts_with(from, "app/app") && to == "panels/panels.hpp");
                if (!allowed) check::fail(path.c_str(), 0, "inclui uma camada abaixo dela: " + to);
                if (layer == "ui" && target == "core" && to != "core/agenda.hpp")
                    check::fail(path.c_str(), 0, "src/ui conhece o domínio só pela agenda: " + to);
                if (layer == "core" && target == "core" && module(from) != module(to))
                    uses[module(from)].insert(module(to));
            }
        });
    }
    for (const auto& [m, targets] : uses)
        if (foundation.count(m))
            for (const std::string& t : targets)
                if (!foundation.count(t)) check::fail(("core/" + m).c_str(), 0, "a fundação não inclui " + t);
    // Cycles by Tarjan's strongly connected components.
    std::map<std::string, int> index, low;
    std::vector<std::string> stack;
    std::set<std::string> on;
    int counter = 0;
    std::function<void(const std::string&)> visit = [&](const std::string& v) {
        index[v] = low[v] = counter++;
        stack.push_back(v);
        on.insert(v);
        for (const std::string& w : uses[v]) {
            if (!index.count(w)) {
                visit(w);
                low[v] = std::min(low[v], low[w]);
            } else if (on.count(w)) {
                low[v] = std::min(low[v], index[w]);
            }
        }
        if (low[v] != index[v]) return;
        std::set<std::string> group;
        for (std::string w; w != v;) {
            w = stack.back();
            stack.pop_back();
            on.erase(w);
            group.insert(w);
        }
        if (group.size() > 1)
            check::fail("src/core", 0, "ciclo entre módulos: " + text::join({group.begin(), group.end()}, ", "));
    };
    for (const auto& [m, ignored] : std::map<std::string, std::set<std::string>>(uses))
        if (!index.count(m)) visit(m);
}

// Section 5.1: a screen that throws, drawing or answering a key, says so in its own place; the frame, the command
// line and F3 go on. Nothing a screen throws ends the interface, and a history that could not be read is said.
TEST(tela_que_falha_nao_derruba_a_interface) {
    Space space;
    space.simple();
    struct Failing : Panel {
        bool drawing;
        Failing(App& a, bool fails_drawing) : Panel(a), drawing(fails_drawing) {}
        int code() const override { return 112; }
        std::string title() const override { return "Falha"; }
        void draw(Area body) override {
            if (drawing) throw Error("leitura simulada que falhou");
            body.put(0, 0, "Tela inteira.");
        }
        bool key(const Key& k) override {
            if (k.is(U'x')) throw Error("tecla simulada que falhou");
            return false;
        }
        std::vector<KeyHint> hints() const override { return {{"F3", "", "Voltar"}}; }
        std::string status() const override {
            if (!drawing) throw Error("estado simulado que falhou");
            return {};
        }
    };
    for (const auto& [w, h] : {std::pair{80, 24}, std::pair{100, 30}, std::pair{120, 36}}) {
        Screen s(space.ws, w, h, "tcc");
        const size_t depth = s.app.depth();
        s.app.open(std::make_unique<Failing>(s.app, true));
        CHECK(s.shows("Esta tela não pôde ser desenhada."));
        CHECK(s.shows("leitura simulada que falhou"));
        CHECK(s.shows("Comando ===>"));
        s.press({"x"});  // the frame answers, not the screen
        CHECK(!s.shows("tecla simulada"));
        s.press({"F3"});
        EQUAL(s.app.depth(), depth);

        s.app.open(std::make_unique<Failing>(s.app, false));
        CHECK(s.shows("Tela inteira."));
        CHECK(s.shows("Erro: estado simulado que falhou"));  // the footer failed: the keys of the frame stay
        CHECK(s.shows("F3=Voltar"));
        s.press({"x"});
        CHECK(s.app.depth() == depth + 1);
        s.press({"F3"});
        EQUAL(s.app.depth(), depth);
    }
    Screen s(space.ws, 100, 30, "tcc");
    s.app.session().adopt(History::unreadable(s.app.session().root, "o Git não pôde ser iniciado"));
    CHECK(s.shows("versões ilegíveis"));
    s.press({"F6"});
    CHECK(s.shows("O histórico não pôde ser lido: o Git não pôde ser iniciado."));
}

// Section 10: no part of the standard library that costs half a megabyte or recurses on the person's text.
// std::regex adds about 560 kB to the executable and overflows the stack on long lines; std::filesystem
// follows links that files::safe() refuses; streams bring the locale machinery. src/core/markup.hpp has
// the scanners, src/base/files.hpp the file operations. Product code stays readable: at most 160 columns, at most
// 2.000 lines a file, and every header opens with what its module is.
TEST(codigo_enxuto_e_legivel) {
    for (const char* folder : {"src", "tests"}) {
        each_source(folder, [&](const std::string& path, const std::string& content) {
            if (std::string(folder) == "src") {
                for (const char* banned : {"<regex>", "<filesystem>", "<sstream>", "<iostream>", "<fstream>",
                                           "std::regex", "std::filesystem"}) {
                    if (path == "src/core/markup.hpp" && std::string(banned) == "std::regex") continue;  // the comment
                    if (content.find(banned) != std::string::npos)
                        check::fail(path.c_str(), 0, std::string("não use ") + banned);
                }
            }
            if (std::string(folder) != "src") return;  // tests may hold long fixtures
            int number = 0;
            for (const std::string& line : text::lines(content)) {
                ++number;
                if (text::width(line) > 160) check::fail(path.c_str(), number, "linha com mais de 160 colunas");
            }
            // A file that grows past 2.000 lines is split first, as the Bibliotheca was (bibliotheca_*.cpp, with what
            // the parts share in bibliotheca_interno.hpp): a module is read file by file, not scrolled.
            if (number > 2000) check::fail(path.c_str(), number, "arquivo com mais de 2.000 linhas: divida-o");
            // A header says first what its module is; ARCHITECTURE lists them all.
            if (files::extension(path) == ".hpp" && !text::starts_with(content, "//"))
                check::fail(path.c_str(), 1, "cabeçalho sem o comentário que diz o que o módulo é");
        });
    }
}

// Section 10: draw() only draws. What touches the disk or runs a program belongs in refresh().
TEST(desenho_sem_disco) {
    const auto inspect = [](const std::string& path, const std::string& source) {
        for (size_t at = source.find("void "); at != std::string::npos; at = source.find("void ", at + 5)) {
            const size_t name = source.find("draw", at);
            const size_t open = source.find('{', at);
            if (name == std::string::npos || open == std::string::npos || name > source.find('(', at)) continue;
            size_t end = open;
            for (int depth = 0; end < source.size(); ++end) {
                if (source[end] == '{') ++depth;
                if (source[end] == '}' && --depth == 0) break;
            }
            const std::string body = source.substr(open, end - open);
            for (const char* slow :
                 {"files::read", "files::list", "files::stat", "files::is_directory", "files::is_file", "files::safe",
                  "lixeira::", "process::", "editor_command", ".documents(", ".projects("}) {
                if (body.find(slow) != std::string::npos)
                    check::fail(path.c_str(), 0, std::string("draw() não pode usar ") + slow);
            }
        }
    };
    for (const char* folder : {"src/panels", "src/ui", "src/app"}) each_source(folder, inspect);
}

// Section 10: what the person feels is tested: drawing a screen and answering a key. Opening a project has only a
// limit of sanity, against a cost that grows by mistake; the size of the executable is reported, not limited.
TEST(orcamento_de_desempenho) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    const auto milliseconds = [](const std::function<void()>& f, int times) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < times; ++i) f();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / times;
    };
    const auto budget = [](const char* what, double spent, double limit) {
        std::printf("        %-34s %7.2f ms  (limite %.0f ms)\n", what, spent, limit);
        if (spent > limit && !std::getenv("STUDIUM_INSTRUMENTED")) check::fail(what, 0, "orçamento excedido");
    };
    budget("abrir um projeto", milliseconds([&] { Session s(space.ws, "tcc"); }, 20), 250);
    Screen s(space.ws, 120, 36, "tcc");
    budget("desenhar a visão geral", milliseconds([&] { s.app.frame(); }, 100), 4);
    budget("responder a uma tecla",
           milliseconds(
               [&] {
                   s.app.press(Key::of(U'l'));
                   s.app.frame();
               },
               100),
           6);
    for (const char* address : {"tcc/scriptorium",
                                "tcc/manuscrito",
                                "tcc/transcricao",
                                "tcc/investigatio",
                                "tcc/experimento-novo",
                                "tcc/experimento",
                                "tcc/diario-cientifico",
                                "tcc/bibliotecas-redacao",
                                "tcc/composicao",
                                "tcc/exemplaria",
                                "tcc/autoria-editorial",
                                "tcc/ficha-editorial",
                                "tcc/exportacao-manuscrito",
                                "tcc/memoria",
                                "tcc/revisao",
                                "tcc/cartao",
                                "tcc/praesentatio",
                                "tcc/pacote",
                                "tcc/previa",
                                "tcc/contribuicoes",
                                "tcc/papeis",
                                "tcc/referencia-importar",
                                "tcc/recentes"}) {
        Screen manuscript(space.ws, 120, 36, address);
        budget(address, milliseconds([&] { manuscript.app.frame(); }, 100), 4);
    }
    {
        Screen trash(space.ws, 120, 36, "lixeira");
        EQUAL(trash.code(), 9);
        budget("lixeira", milliseconds([&] { trash.app.frame(); }, 100), 4);
    }
    // The diagnosis asks each tool its version when it opens (refresh); drawing it costs as much as any screen.
    for (const auto& [address, code] : {std::pair{"operacoes", 10}, std::pair{"diagnostico", 27}}) {
        Screen screen(space.ws, 120, 36, address);
        EQUAL(screen.code(), code);
        budget(address, milliseconds([&] { screen.app.frame(); }, 100), 4);
    }
    // The Diarium reads every project for its materials; that is refresh() work, and drawing stays as cheap.
    for (const char* address : {"diario", "diario-entrada", "diario-materiais", "diario-levar", "agenda-pessoal"}) {
        Screen diary(space.ws, 120, 36, address);
        CHECK(diary.code() >= 30 && diary.code() <= 36);
        budget(address, milliseconds([&] { diary.app.frame(); }, 100), 4);
    }
    const auto stat = files::stat(STUDIUM_BINARY);
    std::printf("        executável: %ju bytes, sem limite\n", stat ? stat->size : 0);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
