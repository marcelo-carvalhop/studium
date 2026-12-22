// The design guide, enforced. Each test quotes the section of docs/DESIGN.md it protects.
#include <chrono>
#include <cmath>
#include <functional>

#include "check.hpp"
#include "fixture.hpp"
#include "ui/theme.hpp"
#include "core/bibliotheca.hpp"
#include "ui/widgets.hpp"

using namespace studium;
using fixture::Screen;
using fixture::Space;

namespace {

const std::string kSource = STUDIUM_SOURCE;

void each_source(const std::string& folder, const std::function<void(const std::string&, const std::string&)>& visit) {
    for (const files::Entry& e : files::list(kSource + "/" + folder)) {
        const std::string path = folder + "/" + e.name;
        if (e.directory) each_source(path, visit);
        else if (files::extension(e.name) == ".cpp" || files::extension(e.name) == ".hpp") visit(path, files::read(kSource + "/" + path));
    }
}

double luminance(Rgb c) {
    const auto channel = [](uint8_t v) { const double x = v / 255.0; return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b);
}
double contrast(Ink a, Ink b) {
    const double x = luminance(swatch(a).rgb), y = luminance(swatch(b).rgb);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

const std::vector<std::string> kAddresses = {
    "=000", "=001", "=020", "=090", "tcc", "tcc/ficha", "tcc/bibliotheca", "tcc/referencia-nova", "tcc/referencia/exemplo", "tcc/referencia-alterar/exemplo", "tcc/referencia-historico/exemplo", "tcc/referencia-estilos", "tcc/referencia-auditoria", "tcc/notae", "tcc/nota-nova", "tcc/nota-ficha/exemplo-nota", "tcc/nota-alterar/exemplo-nota", "tcc/nota-historico", "tcc/nota-tarefas", "tcc/investigatio", "tcc/experimento-novo", "tcc/experimento", "tcc/diario-cientifico", "tcc/scriptorium", "tcc/bibliotecas-redacao", "tcc/composicao", "tcc/exportacao-manuscrito", "tcc/secao-nova", "tcc/manuscrito", "tcc/transcricao", "tcc/memoria",
    "tcc/agenda", "tcc/praesentatio", "tcc/novo-agendamento", "tcc/dia/2027-03-19", "tcc/versoes", "tcc/busca/prioridade", "tcc/Notae/arbitragem.org"};
void seed_bibliotheca(Space& space) {
    files::write_new(space.path+"/fonte.txt","Fonte sintética de teste.");
    Context c{space.ws,"tcc",false};Arguments a;
    a.words={"Referência de teste"};a.options={{"chave","exemplo"},{"arquivo",space.path+"/fonte.txt"},{"author","Duarte, Marina"},{"date","2027"}};
    for(const auto& cmd:commands())if(cmd.name=="referencia nova"){cmd.run(c,a);break;}
    a.words={"Nota sintética"};a.options={{"id","exemplo-nota"},{"tipo","tecnica"}};
    for(const auto& cmd:commands())if(cmd.name=="notae nova"){cmd.run(c,a);break;}
}
constexpr std::pair<int, int> kSizes[] = {{72, 20}, {80, 24}, {100, 30}, {120, 36}, {200, 60}};

}  // namespace

// Section 3: colour exists only in the theme.
TEST(cor_somente_no_tema) {
    each_source("src", [](const std::string& path, const std::string& content) {
        if (text::starts_with(path, "src/ui/theme.") || text::starts_with(path, "src/term/")) return;
        if (path != "src/app/cli.cpp" && content.find("\\x1b[") != std::string::npos) check::fail(path.c_str(), 0, "sequência de terminal fora de src/term");
        for (size_t at = content.find("\"#"); at != std::string::npos; at = content.find("\"#", at + 1)) {
            bool hex_digits = at + 8 < content.size();
            for (size_t k = 2; k < 8 && hex_digits; ++k) hex_digits = std::isxdigit(static_cast<unsigned char>(content[at + k])) != 0;
            if (hex_digits && content[at + 8] == '"') check::fail(path.c_str(), 0, "cor literal: use um Ink");
        }
    });
}

// Section 3: text must be readable.
TEST(contraste) {
    for (const Ink ink : {Ink::Muted, Ink::Label, Ink::Text, Ink::Strong, Ink::Focus, Ink::Link, Ink::Record, Ink::Good, Ink::Warn, Ink::Alert, Ink::Cite}) {
        if (contrast(ink, Ink::Canvas) < 4.45) check::fail("theme", 0, "contraste insuficiente: " + std::string(swatch(ink).token));
    }
    CHECK(contrast(Ink::Text, Ink::Selected) >= 7);
    CHECK(contrast(Ink::Canvas, Ink::Focus) >= 7);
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
    same(a.rule, b.rule); same(a.heavy, b.heavy); same(a.tick, b.tick); same(a.major, b.major); same(a.start, b.start);
    same(a.delivery, b.delivery); same(a.milestone, b.milestone); same(a.entry, b.entry); same(a.note, b.note); same(a.today, b.today);
    same(a.dot, b.dot); same(a.dash, b.dash); same(a.minus, b.minus); same(a.bar, b.bar);
    for (int i = 0; i < 8; ++i) same(a.volume[i], b.volume[i]);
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
            const auto expect = [&](bool ok, const char* what) { if (!ok) check::fail(where.c_str(), 0, what); };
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
        if (w >= 120) for (const Module& m : kModules) if (shown.find(m.label) == std::string::npos) check::fail(where.c_str(), 0, "descrição cortada: " + std::string(m.label));
    }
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
            const bool data = text::starts_with(help, "22/03/2027") || text::starts_with(help, "19/03/2027") || help.find(".org") != std::string::npos;
            if (!data && text::width(help) > 76) check::fail(address.c_str(), 0, "texto cortado em 80 colunas: " + help);
            if (form) s.press({"tab"});
        }
    }
}

// Section 8.3: the code at the top of any screen, typed after "=", opens that kind of screen.
TEST(todo_codigo_se_digita) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    for (const int code : {0, 1, 20, 90, 100, 103, 105, 110, 111, 112, 113, 114, 115, 116, 117, 120, 121, 122, 123, 124, 125, 126, 130, 131, 132, 135, 140, 141, 142, 143, 144, 145, 146, 150, 151, 160, 161, 162, 170, 171, 180, 182, 190}) {
        Screen s(space.ws, 100, 30, "tcc");
        char typed[8];
        std::snprintf(typed, sizeof typed, "=%03d", code);
        s.press({":"}).type(typed).press({"enter"});
        if (s.code() != code) check::fail(typed, 0, "abriu STU" + std::to_string(s.code()));
    }
}

// Section 5: a window too small says so, instead of breaking the layout.
TEST(guias_em_todos_os_paineis) {
    Space space;space.complete();seed_bibliotheca(space);
    for(const auto& address:kAddresses){
        Screen s(space.ws,100,30);
        if(address[0]!='=')s.app.go("tcc");
        s.app.go(address);
        if(s.app.panel().guide().empty())check::fail(address.c_str(),0,"guia específico ausente");
        s.press({"F1"});
        EQUAL(s.code(),90);
    }
}
TEST(janela_pequena) {
    Space space;
    space.complete();
    for (const auto& [w, h] : {std::pair{40, 10}, {71, 24}, {80, 19}, {20, 5}}) {
        Screen s(space.ws, w, h, "tcc");
        CHECK(s.text().find("Studium precisa") != std::string::npos || w < 45);
    }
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
            if (text::upper(initial) != initial) check::fail(address.c_str(), 0, "rótulo sem maiúscula inicial: " + hint.label);
            if (text::width(hint.label) > 18) check::fail(address.c_str(), 0, "rótulo longo: " + hint.label);
        }
        if (!way_back) check::fail(address.c_str(), 0, "falta F3 ou Esc");
    }
}

// Section 7: the voice of the interface.
TEST(texto_da_interface) {
    Space space;
    space.complete();
    seed_bibliotheca(space);
    const std::vector<std::string> forbidden = {"!", "(s)", "(ns)", "(es)", "[?]", "[q]", "[n]", "Oops", "Ops", "Por favor", "inválido(a)"};
    const auto inspect = [&](const std::string& where, const std::string& shown) {
        for (const std::string& f : forbidden) if (shown.find(f) != std::string::npos) check::fail(where.c_str(), 0, "texto proibido: " + f);
        for (size_t i = 0; i < shown.size();) {
            const char32_t c = text::decode(shown, i);
            if ((c >= 0x1F000 && c < 0x20000) || (c >= 0x2600 && c < 0x27C0) || (c >= 0xE000 && c < 0xF900)) check::fail(where.c_str(), 0, "emoji ou ícone de fonte especial");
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
        if (!c.help.empty() && c.help.back() == '.') check::fail(std::string(c.name).c_str(), 0, "a ajuda de um comando não termina em ponto");
    }
}

// Sections 8.3 and 8.4: names of commands are unique, and every panel has an address.
TEST(gramatica_dos_comandos) {
    std::vector<std::string> names;
    for (const Command& c : commands()) {
        names.emplace_back(c.name);
        if (!c.aliases.empty()) for (const std::string& a : text::split(c.aliases, ';')) names.push_back(a);
    }
    std::sort(names.begin(), names.end());
    for (size_t i = 1; i < names.size(); ++i) if (names[i] == names[i - 1]) check::fail("commands", 0, "nome repetido: " + names[i]);
    for (const PanelName& p : panel_names()) CHECK(p.word == text::slug(p.word) && !p.title.empty());
}

// Section 3: the editors use the same palette. A colour changed in one place must be changed in all.
TEST(tokens_iguais_nos_editores) {
    const std::string vim = files::read(kSource + "/editors/vim/colors/studium.vim");
    const std::string emacs = files::read(kSource + "/editors/emacs/studium-theme.el");
    const std::string guide = files::read(kSource + "/docs/DESIGN.md");
    for (int i = 0; i < static_cast<int>(Ink::Count_); ++i) {
        const Swatch& s = swatch(static_cast<Ink>(i));
        const std::string color(hex(static_cast<Ink>(i))), token(s.token);
        const size_t in_vim = vim.find("'" + token + "':");
        if (in_vim == std::string::npos || vim.substr(in_vim, 40).find(color) == std::string::npos) check::fail("studium.vim", 0, token + " deveria ser " + color);
        if (emacs.find("(" + token + " \"" + color + "\")") == std::string::npos) check::fail("studium-theme.el", 0, token + " deveria ser " + color);
        if (guide.find("`" + token + "`") == std::string::npos || guide.find(color) == std::string::npos) check::fail("DESIGN.md", 0, token + " " + color + " não documentado");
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
            for (const char* slow : {"files::read", "files::list", "files::stat", "files::is_directory", "process::", "editor_command", ".documents(", ".projects("}) {
                if (body.find(slow) != std::string::npos) check::fail(path.c_str(), 0, std::string("draw() não pode usar ") + slow);
            }
        }
    };
    for (const char* folder : {"src/panels", "src/ui", "src/app"}) each_source(folder, inspect);
}

// Section 10: efficiency is a requirement, so it is tested. The limits are ten times what a modest machine needs.
TEST(orcamento_de_desempenho) {
    Space space;
    space.complete();
    const auto milliseconds = [](const std::function<void()>& f, int times) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < times; ++i) f();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / times;
    };
    const auto budget = [](const char* what, double spent, double limit) {
        std::printf("        %-34s %7.2f ms  (limite %.0f ms)\n", what, spent, limit);
        if (spent > limit) check::fail(what, 0, "orçamento excedido");
    };
    budget("abrir um projeto", milliseconds([&] { Session s(space.ws, "tcc"); }, 20), 10);
    Screen s(space.ws, 120, 36, "tcc");
    budget("desenhar a visão geral", milliseconds([&] { s.app.frame(); }, 100), 4);
    budget("responder a uma tecla", milliseconds([&] { s.app.press(Key::of(U'l')); s.app.frame(); }, 100), 6);
    for(const char* address:{"tcc/scriptorium","tcc/manuscrito","tcc/transcricao","tcc/investigatio","tcc/experimento-novo","tcc/experimento","tcc/diario-cientifico","tcc/bibliotecas-redacao","tcc/composicao","tcc/exportacao-manuscrito"}) {
        Screen manuscript(space.ws,120,36,address);
        budget(address,milliseconds([&]{manuscript.app.frame();},100),4);
    }
    const auto stat = files::stat(STUDIUM_BINARY);
    CHECK(stat && stat->size < 4'000'000);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
