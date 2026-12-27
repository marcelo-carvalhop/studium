// 0.19.0 Editio: Scriptorium and Praesentatio (docs/requisitos/EDITIO.md). One test, or a few, per requirement; the
// name says which. The publication of packages is tested in test_praesentatio.cpp.
#include <algorithm>
#include <string>

#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <sys/stat.h>

#include "core/perfis.hpp"
#include "core/praesentatio.hpp"
#include "core/praesentatio_interno.hpp"
#include "app/diagnostico.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/process.hpp"
#include "base/text.hpp"
#include "check.hpp"
#include "core/anonimato.hpp"
#include "core/history.hpp"
#include "core/isolamento.hpp"
#include "core/limpeza.hpp"
#include "core/markup.hpp"
#include "core/notae.hpp"
#include "core/scriptorium.hpp"
#include "fixture.hpp"

using namespace studium;
using fixture::Space;

namespace {

using Options = std::map<std::string, std::string, std::less<>>;
using Words = std::vector<std::string>;

Result cmd(Space& s, std::string_view name, std::vector<std::string> words = {}, Options opts = {}) {
    Context c{s.ws, "tcc", false};
    for (auto& x : commands())
        if (x.name == name) return x.run(c, Arguments{words, opts});
    throw Error("Comando ausente: " + std::string(name));
}
std::string refused(const std::function<void()>& f) {
    try {
        f();
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}
// A row of an audit: its level, where, and the start of its detail.
const Words* row_at(const Result& r, std::string_view where, std::string_view category) {
    for (const Words& row : r.rows)
        if (row[1] == where && text::starts_with(row[2], category)) return &row;
    return nullptr;
}

std::string replaced_once(std::string text, std::string_view from, std::string_view to) {
    const size_t at = text.find(from);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
}

bool has(const std::vector<std::string>& list, std::string_view start) {
    for (const std::string& x : list)
        if (text::starts_with(x, start)) return true;
    return false;
}

std::string be32(uint32_t n) { return {char(n >> 24), char(n >> 16 & 0xFF), char(n >> 8 & 0xFF), char(n & 0xFF)}; }
std::string chunk(const std::string& type, const std::string& data) {
    return be32(static_cast<uint32_t>(data.size())) + type + data + std::string(4, '\0');
}
// A TIFF block with one entry in the first directory: the GPS directory, or the orientation.
std::string tiff(uint16_t tag, uint16_t value) {
    std::string t = std::string("II*\0", 4) + std::string("\x08\0\0\0", 4) + std::string("\x01\0", 2);
    t += std::string{char(tag & 0xFF), char(tag >> 8)} + std::string("\x03\0\x01\0\0\0", 6) +
         std::string{char(value & 0xFF), char(value >> 8), 0, 0};
    return t + std::string(4, '\0');
}
std::string segment(uint8_t marker, const std::string& data) {
    const size_t n = data.size() + 2;
    return std::string{char(0xFF), char(marker), char(n >> 8), char(n & 0xFF)} + data;
}

}  // namespace

// PRE-003: a photo with EXIF and GPS, a comment and a second picture after the end; the image itself stays.
TEST(pre_003_jpeg_sem_exif_gps) {
    const std::string jfif = segment(0xE0, std::string("JFIF\0\x01\x01\0\0\x01\0\x01\0\0", 14));
    const std::string dqt = segment(0xDB, std::string(65, '\x01')),
                      sof = segment(0xC0, std::string("\x08\0\x01\0\x01\x01\x01\x11\0", 9));
    const std::string sos = segment(0xDA, std::string("\x01\x01\0\0\x3F\0", 6)), data("\x12\x34\xFF\x00\x56", 5);
    const std::string photo =
        std::string("\xFF\xD8", 2) + jfif + segment(0xE1, std::string("Exif\0\0", 6) + tiff(0x8825, 26)) +
        segment(0xFE, "camera de Marina") + dqt + sof + sos + data + "\xFF\xD9" + "\xFF\xD8\xFF\xE1segunda foto";
    const limpeza::Cleaned c = limpeza::clean("foto.jpg", photo);
    CHECK(c.verifiable && c.active.empty());
    EQUAL(c.bytes, std::string("\xFF\xD8", 2) + jfif + dqt + sof + sos + data + "\xFF\xD9");
    CHECK(has(c.removed, "EXIF com GPS") && has(c.removed, "comentário") && has(c.removed, "dados depois"));
    // The orientation goes with the EXIF: said, since the photo may then show turned.
    const std::string turned = std::string("\xFF\xD8", 2) +
                               segment(0xE1, std::string("Exif\0\0", 6) + tiff(0x0112, 6)) + sos + data + "\xFF\xD9";
    CHECK(has(limpeza::clean("foto.jpeg", turned).notes, "a orientação"));
    // Bytes this reader does not follow: never called clean.
    const limpeza::Cleaned broken = limpeza::clean("foto.jpg", std::string("\xFF\xD8\xFF\xE1\x7F\xFF", 6));
    CHECK(!broken.verifiable && broken.removed.empty());
}

TEST(pre_003_png_e_gif) {
    const std::string sig("\x89PNG\r\n\x1a\n", 8), ihdr = chunk("IHDR", std::string(13, '\x01'));
    const std::string idat = chunk("IDAT", "pixels"), iend = chunk("IEND", "");
    const std::string png = sig + ihdr + chunk("tEXt", std::string("Author\0Marina Duarte", 20)) +
                            chunk("eXIf", tiff(0x8825, 26)) + idat + chunk("tIME", std::string(7, '\x01')) +
                            chunk("caBX", "credenciais") + iend + "resto";
    const limpeza::Cleaned c = limpeza::clean("grafico.png", png);
    CHECK(c.verifiable);
    EQUAL(c.bytes, sig + ihdr + idat + iend);
    CHECK(has(c.removed, "texto PNG: Author") && has(c.removed, "EXIF com GPS") && has(c.removed, "data de"));
    CHECK(has(c.removed, "bloco PNG caBX") && has(c.removed, "dados depois"));
    // A chunk longer than the file: not followed, not cleaned.
    CHECK(!limpeza::clean("grafico.png", sig + be32(1u << 30) + "IDAT").verifiable);

    const std::string head = std::string("GIF89a\x01\0\x01\0\x80\0\0", 13) + std::string(6, '\0');
    const std::string loop = std::string("\x21\xFF\x0BNETSCAPE2.0\x03\x01\0\0\0", 19);
    const std::string image = std::string("\x2C\0\0\0\0\x01\0\x01\0\0\x02\x02\x4C\x01\0", 15);
    const std::string gif = head + std::string("\x21\xFE\x05Marin\0", 9) +
                            std::string("\x21\xFF\x0BXMP DataXMP\x03"
                                        "abc\0",
                                        19) +
                            loop + image + ";";
    const limpeza::Cleaned g = limpeza::clean("animacao.gif", gif);
    CHECK(g.verifiable);
    EQUAL(g.bytes, head + loop + image + ";");
    CHECK(has(g.removed, "comentário") && has(g.removed, "XMP"));
}

// PRE-003: what an SVG keeps of the editor goes; what it would run or fetch is said; a link is to look at.
TEST(pre_003_svg_metadados_e_conteudo_ativo) {
    const std::string svg =
        "<svg xmlns='http://www.w3.org/2000/svg' sodipodi:docname='/home/marina/fig.svg'>"
        "<!-- feito por Marina --><metadata><rdf:RDF>Marina Duarte</rdf:RDF></metadata>"
        "<a href='https://example.org/sobre'><text>sobre</text></a><rect width='2' height='2'/></svg>";
    const limpeza::Cleaned c = limpeza::clean("fig.svg", svg);
    CHECK(c.verifiable && c.active.empty());
    EQUAL(
        c.bytes,
        std::string("<svg xmlns='http://www.w3.org/2000/svg'><a href='https://example.org/sobre'><text>sobre</text></a>"
                    "<rect width='2' height='2'/></svg>"));
    CHECK(has(c.removed, "comentário") && has(c.removed, "metadados SVG") &&
          has(c.removed, "atributo sodipodi:docname"));
    CHECK(has(c.notes, "link para https://example.org/sobre"));
    const limpeza::Cleaned active = limpeza::clean(
        "fig.svg", "<svg><image href='http://example.org/x.png'/><rect onclick='f()'/><script>void 0</script>"
                   "<style>@import url(https://example.org/a.css);</style><use href='#ok'/>"
                   "<image href='data:image/png;base64,AAAA'/></svg>");
    CHECK(has(active.active, "busca http://example.org/x.png") && has(active.active, "atributo onclick"));
    CHECK(has(active.active, "script") && has(active.active, "busca https://example.org/a.css"));
    CHECK(!has(active.active, "busca #ok") && !has(active.active, "busca data:"));
    // PDF has no reader here: the bytes go as they are, and nothing says they are clean.
    const limpeza::Cleaned pdf = limpeza::clean("curva.pdf", "%PDF-1.4\n<< /Author (Marina Duarte) >>\n%%EOF\n");
    CHECK(!pdf.verifiable && pdf.removed.empty());
    EQUAL(pdf.format, std::string("pdf"));
}

// PRE-002: the names, the institution, e-mails, ORCID and acknowledgements, each with its line.
TEST(pre_002_possiveis_identificadores) {
    Space s;
    s.simple();
    Project p = s.ws.project("tcc");
    p.authors = {"Marina Duarte"};
    p.advisor = "Prof. Dr. Heitor Valadares";
    p.institution = "Universidade Federal de Exemplo (UFEX)";
    p.programme = "Física";  // one word: everywhere in a text of physics, never a term
    s.ws.save(p);
    const auto terms = anonimato::terms_of(s.ws, "tcc");
    std::vector<std::string> texts;
    for (const auto& t : terms) texts.push_back(t.text);
    for (const char* wanted :
         {"Marina Duarte", "Duarte", "Heitor Valadares", "Valadares", "UFEX", "Universidade Federal de Exemplo"})
        CHECK(std::find(texts.begin(), texts.end(), wanted) != texts.end());
    CHECK(std::find(texts.begin(), texts.end(), "Física") == texts.end());
    const std::string text = "# Medição\n"
                             "A física do barramento [cite:@silva2024] foi medida na UFEX.\n"
                             "Contato: marina@ufex.br.\n"
                             "ORCID 0000-0002-1825-0097\n"
                             "## Agradecimentos\n"
                             "A Heitor Valadares, pela orientação.\n";
    const auto hits = anonimato::scan_text(terms, "envio/x.md", text);
    const auto at = [&](int line, std::string_view kind, std::string_view found) {
        for (const auto& h : hits)
            if (h.line == line && h.kind == kind && h.found == found) return true;
        return false;
    };
    CHECK(at(2, "instituição", "UFEX") && at(3, "e-mail", "marina@ufex.br") && at(4, "ORCID", "0000-0002-1825-0097"));
    CHECK(at(5, "agradecimentos", "## Agradecimentos") && at(6, "orientação", "Heitor Valadares"));
    CHECK(!at(6, "orientação", "Valadares"));  // the whole name was said on that line
    for (const auto& h : hits) CHECK(h.kind != "e-mail" || h.found.find("silva2024") == std::string::npos);
    // Inside the bytes of a PDF, also in the UTF-16 of its strings.
    const std::string wide = std::string("\xFE\xFF", 2) + std::string("\0M\0a\0r\0i\0n\0a\0 \0D\0u\0a\0r\0t\0e", 26);
    CHECK(!anonimato::scan_bytes(terms, "f.pdf", "<< /Author (" + wide + ") >>").empty());
    CHECK(anonimato::scan_bytes(terms, "f.pdf", "<< /Producer (pdfTeX) >>").empty());
    CHECK(anonimato::cites_authorship(terms, "Duarte, Marina and Silva, Ana"));
    CHECK(!anonimato::cites_authorship(terms, "Silva, Ana Maria"));
}

// The @ of an e-mail is not a citation: an address in a text blocked a package as "citação sem referência".
TEST(reg_pre_002_email_nao_e_citacao) {
    bool citation = false;
    for (const markup::Token& t : markup::citation_groups("contato marina@ufex.br, ou segundo @silva2024."))
        if (t.kind == markup::Token::Citation) {
            citation = true;
            EQUAL(std::string(t.key), std::string("silva2024"));
        }
    CHECK(citation);
}

// SCR-004: a missing key, a valid citation, a note in hypothesis, a missing figure and a pending mark, each at its
// line; rigor stops what was set as critical; a warning is accepted with its reason, a pending mark never.
TEST(scr_004_auditoria_de_citacoes_e_afirmacoes) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::write_new(s.path + "/fonte.txt", "Fonte sintética.");
    cmd(s, "referencia nova", {"Relógios lógicos"},
        {{"chave", "silva2024"}, {"arquivo", s.path + "/fonte.txt"}, {"author", "Silva, Ana"}, {"date", "2024"}});
    cmd(s, "notae nova", {"Hipótese do desvio"}, {{"id", "hipotese"}, {"tipo", "atomica"}, {"texto", "O desvio cai."}});
    cmd(s, "notae estado", {"hipotese", "hipotese"}, {{"motivo", "a testar"}});
    cmd(s, "notae nova", {"Medida"}, {{"id", "medida"}, {"tipo", "atomica"}, {"texto", "A medida é de 1 us."}});
    const std::string text = root + "/Scriptorium/metodo.org";
    const std::string body = "#+TITLE: Método\n\n* Medição\n"
                             "O carimbo [cite:@silva2024] mede o instante.\n"    // 4
                             "Segundo [cite:@ausente2020], o desvio é menor.\n"  // 5
                             "\n#+PENDENTE: fonte da taxa de erro\n"             // 7
                             "A taxa de erro é baixa.\n\n"
                             "{{notae:hipotese}}\n\n"            // 10
                             "[[file:figuras/ausente.png]]\n\n"  // 12
                             "{{notae:medida}}\n";               // 14
    files::write_atomic(text, body);
    cmd(s, "scriptorium compoe", {"Scriptorium/metodo.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao grava");
    const Result r = cmd(s, "scriptorium composicao audita");
    EQUAL(r.status, 1);
    const Words* missing = row_at(r, "Scriptorium/metodo.org:5", "chave ausente");
    const Words* pending = row_at(r, "Scriptorium/metodo.org:7", "pendência de fundamentação");
    const Words* hypothesis = row_at(r, "Scriptorium/metodo.org:10", "compilação");
    const Words* figure = row_at(r, "Scriptorium/metodo.org:12", "figura ausente");
    const Words* unclassified = row_at(r, "Scriptorium/metodo.org:14", "estado epistêmico");
    CHECK(missing && (*missing)[0] == "crítico" && (*missing)[2].find("@ausente2020") != std::string::npos);
    CHECK(pending && (*pending)[0] == "aviso" && (*pending)[2].find("fonte da taxa de erro") != std::string::npos);
    CHECK(hypothesis && (*hypothesis)[0] == "crítico" && figure && (*figure)[0] == "crítico");
    CHECK(unclassified && (*unclassified)[0] == "aviso");
    for (const Words& row : r.rows) CHECK(row[2].find("silva2024") == std::string::npos);  // the valid citation
    CHECK(refused([&] { cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}}); }).find("bloqueada") !=
          std::string::npos);
    // Without the criticals the work goes, and the pending mark never goes with it.
    std::string fixed = body;
    for (const char* line : {"Segundo [cite:@ausente2020], o desvio é menor.\n", "{{notae:hipotese}}\n\n",
                             "[[file:figuras/ausente.png]]\n\n"})
        fixed.erase(fixed.find(line), std::string(line).size());
    files::write_atomic(text, fixed);
    cmd(s, "scriptorium composicao grava");
    EQUAL(cmd(s, "scriptorium composicao audita").status, 0);
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const std::string exported = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(exported.find("PENDENTE") == std::string::npos && exported.find("taxa de erro") != std::string::npos);
    // Rigor: the pending mark and the note without a state stop.
    const Result strict = cmd(s, "scriptorium composicao audita", {}, {{"rigor", ""}});
    EQUAL(strict.status, 1);
    CHECK(refused([&] {
              cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"rigor", ""}, {"confirmar", ""}});
          }).find("--rigor") != std::string::npos);
    // The note without a state is accepted, with the reason; the pending mark is not.
    const Words* note = row_at(strict, "Scriptorium/metodo.org:9", "estado epistêmico");
    const Words* mark = row_at(strict, "Scriptorium/metodo.org:6", "pendência de fundamentação");
    CHECK(note && mark);
    cmd(s, "scriptorium composicao aceita", {(*note)[3]}, {{"motivo", "Medida conferida pela orientação"}});
    CHECK(refused([&] {
              cmd(s, "scriptorium composicao aceita", {(*mark)[3]}, {{"motivo", "depois"}});
          }).find("pendência") != std::string::npos);
    const Result again = cmd(s, "scriptorium composicao audita", {}, {{"rigor", ""}});
    const Words* accepted = row_at(again, "Scriptorium/metodo.org:9", "estado epistêmico");
    CHECK(accepted && (*accepted)[0] == "aceito" &&
          (*accepted)[2].find("Medida conferida pela orientação") != std::string::npos);
    const Json kept = Json::parse(files::read(root + "/Scriptorium/Estrutura/manuscrito.aceites.json"));
    EQUAL(kept.str("formato"), std::string("studium-aceites"));
    CHECK(kept.find("aceites")->items().size() == 1 && kept.find("aceites")->items()[0].str("por") == "Marina Duarte");
    files::write_atomic(text, replaced_once(files::read(text), "#+PENDENTE: fonte da taxa de erro\n", ""));
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"rigor", ""}, {"confirmar", ""}});
}

// SCR-005: a live table follows its file; a pinned one keeps its copy and says that there is a newer one; the note
// pinned to a version keeps it; a cycle and a path out of the project are errors at their line; nothing in the
// originals changes, and only the line of the call is rewritten.
TEST(scr_005_transclusoes_vivas_e_fixadas) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::make_directories(root + "/Investigatio/tabelas");
    const std::string table = root + "/Investigatio/tabelas/medidas.csv";
    files::write_atomic(table, "metrica,valor\ndesvio,1.32\n");
    cmd(s, "notae nova", {"Medida"}, {{"id", "medida"}, {"tipo", "atomica"}, {"texto", "Primeira redação."}});
    cmd(s, "notae estado", {"medida", "confirmado"});
    const std::string text = root + "/Scriptorium/resultados.org";
    files::write_atomic(text, "#+TITLE: Resultados\n\n#+TRANSCLUIR: ../Investigatio/tabelas/medidas.csv\n\n"
                              "{{notae:medida}}\n\n#+TRANSCLUIR: resultados.org\n\n#+TRANSCLUIR: ../../fora.org\n");
    const auto listed = [&] { return cmd(s, "scriptorium transclusoes", {"Scriptorium/resultados.org"}); };
    Result r = listed();
    EQUAL(r.rows.size(), size_t{4});
    EQUAL(r.rows[0][0], std::string("Scriptorium/resultados.org:3"));
    EQUAL(r.rows[0][2], std::string("viva"));
    CHECK(r.rows[2][3].find("circular") != std::string::npos);
    CHECK(r.rows[3][3].find("inválido") != std::string::npos || r.rows[3][3].find("fora") != std::string::npos);
    // Pin the table and the note: only their lines change.
    cmd(s, "scriptorium transclusao fixa", {"Scriptorium/resultados.org", "3"});
    cmd(s, "scriptorium transclusao fixa", {"Scriptorium/resultados.org", "5"});
    const std::vector<std::string> lines = text::split(files::read(text), '\n');
    CHECK(text::starts_with(lines[2], "#+TRANSCLUIR: ../Investigatio/tabelas/medidas.csv :fixada "));
    EQUAL(lines[4], std::string("{{notae:medida@v0001}}"));
    EQUAL(lines[6], std::string("#+TRANSCLUIR: resultados.org"));
    // The originals move on; the pinned ones stay and say so.
    files::write_atomic(table, "metrica,valor\ndesvio,9.99\n");
    const std::string note = root + "/" + notae::get(s.ws, "tcc", "medida").path;
    files::write_atomic(note, replaced_once(files::read(note), "Primeira redação.", "Segunda redação."));
    const scriptorium::Manuscript m = scriptorium::compile(s.ws, "tcc", "Scriptorium/resultados.org");
    std::string shown;
    for (const auto& b : m.blocks) shown += b.content + "\n";
    CHECK(shown.find("1.32") != std::string::npos && shown.find("9.99") == std::string::npos);
    CHECK(shown.find("Primeira redação.") != std::string::npos && shown.find("Segunda") == std::string::npos);
    r = listed();
    CHECK(text::starts_with(r.rows[0][2], "fixada ") && text::starts_with(r.rows[0][3], "há "));
    EQUAL(r.rows[1][2], std::string("fixada v0001"));
    EQUAL(r.rows[1][3], std::string("o texto mudou depois"));
    CHECK(files::read(table).find("9.99") != std::string::npos);  // the original is the person's
    // Updating brings the current one, once it is confirmed again; releasing makes it live again.
    cmd(s, "notae estado", {"medida", "confirmado"});
    cmd(s, "scriptorium transclusao atualiza", {"Scriptorium/resultados.org", "5"});
    EQUAL(text::split(files::read(text), '\n')[4], std::string("{{notae:medida@v0002}}"));
    cmd(s, "scriptorium transclusao viva", {"Scriptorium/resultados.org", "3"});
    EQUAL(text::split(files::read(text), '\n')[2], std::string("#+TRANSCLUIR: ../Investigatio/tabelas/medidas.csv"));
    std::string now;
    for (const auto& b : scriptorium::compile(s.ws, "tcc", "Scriptorium/resultados.org").blocks)
        now += b.content + "\n";
    CHECK(now.find("9.99") != std::string::npos && now.find("Segunda redação.") != std::string::npos);
    // A pinned copy changed outside is an error, never shown as if it were the pinned one.
    cmd(s, "scriptorium transclusao fixa", {"Scriptorium/resultados.org", "3"});
    for (const files::Entry& e : files::list(root + "/Scriptorium/Fixadas")) {
        const std::string copy = root + "/Scriptorium/Fixadas/" + e.name;
        ::chmod(copy.c_str(), 0600);
        files::write_atomic(copy, "metrica,valor\ndesvio,0\n");
    }
    CHECK(listed().rows[0][3].find("alterada") != std::string::npos);
    CHECK(!refused([&] { cmd(s, "scriptorium transclusao fixa", {"Scriptorium/resultados.org", "2"}); }).empty());
}

// SCR-010: a rich work goes to every format this machine converts, each one checked as what it is; a converter that
// fails, or that leaves an empty file, and a style that is missing keep the previous export, and what the converter
// received stays to be looked at.
TEST(scr_010_exportacao_robusta) {
    Space s;
    s.simple_legacy();
    const std::string root = s.ws.project_path("tcc");
    files::write_new(s.path + "/fonte.txt", "Fonte sintética.");
    cmd(s, "referencia nova", {"Relógios lógicos"},
        {{"chave", "silva2024"}, {"arquivo", s.path + "/fonte.txt"}, {"author", "Silva, Ana"}, {"date", "2024"}});
    files::make_directories(root + "/Scriptorium/figuras");
    files::write_atomic(
        root + "/Scriptorium/figuras/curva.svg",
        "<svg xmlns='http://www.w3.org/2000/svg' width='20' height='10'><rect width='20' height='10'/></svg>");
    files::write_atomic(root + "/Scriptorium/rico.org",
                        "#+TITLE: Rico\n\n* Medição\nO carimbo [cite:@silva2024] mede o instante.[fn:1]\n\n"
                        "| métrica | valor |\n|---------+-------|\n| desvio  |  1,32 |\n\n"
                        "\\[ d = t_1 - t_0 \\]\n\n#+BEGIN_SRC c\nint x = 0;\n#+END_SRC\n\n"
                        "#+CAPTION: Curva medida\n#+LABEL: fig:curva\n[[file:figuras/curva.svg]]\n\n"
                        "[fn:1] Medido no banco.\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/rico.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao grava");
    const std::string out = root + "/Scriptorium/Exportacoes/manuscrito.";
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    CHECK(files::read(out + "org").find("Curva medida") != std::string::npos);
    const bool pandoc = !process::which("pandoc").empty();
    if (pandoc) {
        const Result txt = cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "txt"}});
        CHECK(txt.message.find("as figuras saem só com a legenda") != std::string::npos);
        CHECK(files::read(out + "txt").find("Medido no banco") != std::string::npos);
        const Result html = cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "html"}});
        CHECK(files::read(out + "html").find("<img") != std::string::npos);
        // A converter of the system, where Bubblewrap can isolate: isolated, and nothing to say about it.
        if (isolamento::missing().empty() && text::starts_with(files::resolved(process::which("pandoc")), "/usr/"))
            CHECK(html.message.find("Sem isolamento") == std::string::npos);
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "tex"}});
        CHECK(files::read(out + "tex").find("\\begin{document}") != std::string::npos);
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "odt"}});
        CHECK(files::read(out + "odt").find("mimetypeapplication/vnd.oasis.opendocument.text") != std::string::npos);
        CHECK(files::read(out + "odt").find("Pictures/") != std::string::npos);
        const bool has_rsvg = !process::which("rsvg-convert").empty();
        try {
            const Result word = cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "docx"}});
            const std::string docx = files::read(out + "docx");
            if (!has_rsvg) CHECK(word.message.find("rsvg-convert") != std::string::npos);
            CHECK(docx.find("word/document.xml") != std::string::npos && docx.find("word/media/") != std::string::npos);
        } catch (const Error& e) {
            // Pandoc versions differ without the SVG converter: either retain the media or refuse explicitly.
            // With the dependency installed, a failure is a regression, not an optional test.
            if (has_rsvg) throw;
            CHECK(std::string(e.what()).find("librsvg2-bin") != std::string::npos);
            CHECK(!files::exists(out + "docx"));
        }
        if (!process::which("pdflatex").empty() && !process::which("rsvg-convert").empty()) {
            cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "pdf"}});
            CHECK(text::starts_with(files::read(out + "pdf"), "%PDF-"));
        }
    }
    // A converter that fails, and one that leaves nothing: the previous export stays, the intermediates too.
    const std::string before = pandoc ? files::read(out + "html") : std::string();
    // The stand-in lives in a folder of the project, which an isolated run also sees (read-only).
    const std::string bin = root + "/Investigatio/bin";
    files::make_directories(bin);
    const auto stand_in = [&](const std::string& body) {
        files::write_atomic(bin + "/pandoc",
                            "#!/bin/sh\nif [ \"$1\" = --version ]; then echo 'pandoc 3.1.3'; exit 0; fi\n" + body);
        ::chmod((bin + "/pandoc").c_str(), 0755);
    };
    const char* path = std::getenv("PATH");
    const std::string saved = path ? path : "/usr/bin:/bin";
    ::setenv("PATH", (bin + ":" + saved).c_str(), 1);
    stand_in("echo 'erro simulado do conversor' >&2\nexit 1\n");
    const std::string failed =
        refused([&] { cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "html"}, {"confirmar", ""}}); });
    stand_in("for a in \"$@\"; do case \"$a\" in --output=*) : > \"${a#--output=}\";; esac; done\nexit 0\n");
    const std::string empty =
        refused([&] { cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "html"}, {"confirmar", ""}}); });
    ::setenv("PATH", saved.c_str(), 1);
    CHECK(failed.find("erro simulado") != std::string::npos && failed.find("anterior continua") != std::string::npos);
    CHECK(empty.find("vazio") != std::string::npos);
    if (pandoc) EQUAL(files::read(out + "html"), before);
    const std::string kept = root + "/Scriptorium/Exportacoes/falhas/manuscrito.html/";
    CHECK(files::read(kept + "fonte.org").find("Curva medida") != std::string::npos);
    // A converter outside the folders of the system that an isolated run sees: it runs as the person, said; a
    // good export takes the place of the failure kept before. Its warnings are said, without losing the export
    // (until 0.19.0 any warning failed it), and a figure left without rsvg-convert says how to have it.
    ::setenv("PATH", (bin + ":" + saved).c_str(), 1);
    stand_in("echo '[WARNING] Could not convert image a.svg: check that rsvg-convert is in path.' >&2\n"
             "echo '[WARNING] Duplicate identifier curva' >&2\n"
             "for a in \"$@\"; do case \"$a\" in --output=*) echo '<html></html>' > \"${a#--output=}\";; esac; "
             "done\nexit 0\n");
    const Result outside = cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "html"}, {"confirmar", ""}});
    ::setenv("PATH", saved.c_str(), 1);
    CHECK(outside.message.find("Sem isolamento") != std::string::npos);
    if (isolamento::missing().empty()) CHECK(outside.message.find("Investigatio/bin") != std::string::npos);
    CHECK(files::read(out + "html").find("<html></html>") != std::string::npos && !files::exists(kept));
    CHECK(outside.message.find("sudo apt install librsvg2-bin") != std::string::npos &&
          outside.message.find("o Pandoc avisou: Duplicate identifier curva") != std::string::npos);
    // A style that is not installed: nothing runs, nothing changes.
    Project pr = s.ws.project("tcc");
    pr.citation = "abnt";
    s.ws.save(pr);
    if (pandoc)
        CHECK(refused([&] {
                  cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "html"}, {"confirmar", ""}});
              }).find("Instale o estilo CSL") != std::string::npos);
    // A directive that would read another file never reaches the converter.
    files::write_atomic(root + "/Scriptorium/rico.org",
                        files::read(root + "/Scriptorium/rico.org") +
                            "\n#+BEGIN_QUOTE\n#+INCLUDE: ../../segredo.org\n#+END_QUOTE\n");
    pr.citation = "";
    s.ws.save(pr);
    if (pandoc)
        CHECK(refused([&] {
                  cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "html"}, {"confirmar", ""}});
              }).find("inclusão de outro arquivo") != std::string::npos);
}

// Native PNG must work even on a machine that lacks the SVG rasterizer.
TEST(scr_010_exportacao_png_real) {
    if (process::which("pandoc").empty()) return;
    Space s;
    s.simple();
    const auto root = s.ws.project_path("tcc");
    files::make_directories(root + "/Scriptorium/figuras");
    const std::string png("\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52"
                          "\x00\x00\x00\x01\x00\x00\x00\x01\x08\x02\x00\x00\x00\x90\x77\x53"
                          "\xde\x00\x00\x00\x0c\x49\x44\x41\x54\x78\x9c\x63\x98\xe5\x62\x0c"
                          "\x00\x02\x8d\x01\x12\xf9\xf7\x9b\x20\x00\x00\x00\x00\x49\x45\x4e"
                          "\x44\xae\x42\x60\x82",
                          69);
    files::write_new(root + "/Scriptorium/figuras/pixel.png", png);
    files::write_new(root + "/Scriptorium/texto.org",
                     "#+TITLE: Estudo\n\nTexto.\n\n#+CAPTION: Pixel\n[[file:figuras/pixel.png]]\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"acao", "incluir"}});
    for (const auto& [fmt, media] : {std::pair{"docx", "word/media/"}, std::pair{"odt", "Pictures/"}}) {
        const auto result = cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", fmt}});
        const auto output = files::read(root + "/Scriptorium/Exportacoes/manuscrito." + fmt);
        CHECK(output.find(media) != std::string::npos);
        if (isolamento::missing().empty() && text::starts_with(files::resolved(process::which("pandoc")), "/usr/"))
            CHECK(result.message.find("Sem isolamento") == std::string::npos);
    }
}

// A converter can return zero and discard an image. A previous publication must never be replaced by that output.
TEST(scr_010_exportacao_sem_figuras_recusada) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::make_directories(root + "/Scriptorium/figuras");
    files::write_new(root + "/Scriptorium/figuras/curva.svg",
                     "<svg xmlns='http://www.w3.org/2000/svg' width='20' height='10'/>");
    files::write_new(root + "/Scriptorium/texto.org",
                     "#+TITLE: Estudo\n\nTexto.\n\n#+CAPTION: Curva\n[[file:figuras/curva.svg]]\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"acao", "incluir"}});
    const auto target = root + "/Scriptorium/Exportacoes/manuscrito.docx";
    files::make_directories(files::parent(target));
    files::write_new(target, "Publicação anterior");
    fixture::Programs programs(s.path);
    const auto tool = s.path + "/programas/pandoc";
    const auto stand_in = [&](bool partial) {
        files::write_atomic(
            tool,
            "#!/bin/sh\nif [ \"$1\" = --version ]; then echo 'pandoc 3.7'; exit 0; fi\n"
            "for a in \"$@\"; do case \"$a\" in --output=*) o=${a#--output=};; esac; done\n"
            "printf 'PK\\003\\004word/document.xml[Content_Types].xml" +
                std::string(partial ? "word/media/figura.png" : "") + "' > \"$o\"\n" +
                (partial ? "echo '[WARNING] Could not fetch resource curva.svg: replacing image with description' >&2\n"
                         : "") +
                "exit 0\n");
        ::chmod(tool.c_str(), 0755);
    };
    for (const bool partial : {false, true}) {
        stand_in(partial);
        const auto reason =
            refused([&] { cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "docx"}, {"confirmar", ""}}); });
        CHECK(reason.find(partial ? "não conseguiu incorporar uma figura" : "não contém as figuras esperadas") !=
              std::string::npos);
        CHECK(reason.find("librsvg2-bin") != std::string::npos);
        EQUAL(files::read(target), std::string("Publicação anterior"));
    }
}

// SCR-001: objects in two texts, numbered in the order of the work; a call to a figure of a later text, the order
// changed, a book chapter by chapter, a label used twice and a call to nothing, each at its line.
TEST(scr_001_objetos_e_numeracao) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::make_directories(root + "/Scriptorium/figuras");
    files::write_atomic(root + "/Scriptorium/figuras/a.svg",
                        "<svg xmlns='http://www.w3.org/2000/svg' width='4' height='4'/>");
    files::write_atomic(root + "/Scriptorium/figuras/b.svg",
                        "<svg xmlns='http://www.w3.org/2000/svg' width='4' height='4'/>");
    files::write_atomic(root + "/Scriptorium/a.org",
                        "#+TITLE: Método\n\n"
                        "A [[tab:medidas]] e a [[eq:desvio]] vêm da [[fig:b1]].\n\n"  // 3
                        "#+CAPTION: Medidas do banco\n#+LABEL: tab:medidas\n| métrica | valor |\n| desvio | 1,32 |\n\n"
                        "#+LABEL: eq:desvio\n\\[\nd = t_1 - t_0\n\\]\n\n"
                        "#+CAPTION: Arranjo\n#+LABEL: fig:a1\n[[file:figuras/a.svg]]\n");
    files::write_atomic(root + "/Scriptorium/b.org",
                        "#+TITLE: Resultados\n\n#+CAPTION: Curva\n#+LABEL: fig:b1\n[[file:figuras/b.svg]]\n\n"
                        "#+CAPTION: Laço de medida\n#+LABEL: cod:laco\n#+BEGIN_SRC c\nfor (;;) {}\n#+END_SRC\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/a.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium compoe", {"Scriptorium/b.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao grava");
    const auto call = [&](std::string_view label) {
        return scriptorium::object_call(scriptorium::compile(s.ws, "tcc", "@principal"), label);
    };
    EQUAL(call("fig:a1"), std::string("Figura 01"));
    EQUAL(call("fig:b1"), std::string("Figura 02"));
    EQUAL(call("tab:medidas"), std::string("Tabela 1"));
    EQUAL(call("eq:desvio"), std::string("Equação (1)"));
    EQUAL(call("cod:laco"), std::string("Código 1"));
    const Result listed = cmd(s, "scriptorium objetos");
    EQUAL(listed.rows.size(), size_t{5});
    // The call to a figure of a later text is its number, where it was written.
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const std::string exported = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(exported.find("A Tabela 1 e a Equação (1) vêm da Figura 02.") != std::string::npos);
    CHECK(exported.find("#+CAPTION: Medidas do banco\n#+LABEL: tab:medidas\n| métrica") != std::string::npos);
    // The order of the work changes the numbers, and the calls follow.
    cmd(s, "scriptorium compoe", {"Scriptorium/b.org"}, {{"acao", "subir"}});
    cmd(s, "scriptorium composicao grava");
    EQUAL(call("fig:b1"), std::string("Figura 01"));
    EQUAL(call("fig:a1"), std::string("Figura 02"));
    // An object edited keeps its number.
    files::write_atomic(root + "/Scriptorium/a.org", replaced_once(files::read(root + "/Scriptorium/a.org"),
                                                                   "Medidas do banco", "Medidas no banco"));
    EQUAL(call("tab:medidas"), std::string("Tabela 1"));
    // A book numbers chapter by chapter.
    cmd(s, "scriptorium composicao tipo", {"livro"});
    EQUAL(call("fig:b1"), std::string("Figura 1.1"));
    EQUAL(call("fig:a1"), std::string("Figura 2.1"));
    EQUAL(call("tab:medidas"), std::string("Tabela 2.1"));
    // A label used twice, and a call to nothing: errors at their lines; b comes first in the work now.
    files::write_atomic(root + "/Scriptorium/b.org", files::read(root + "/Scriptorium/b.org") +
                                                         "\n#+CAPTION: Outra\n#+LABEL: tab:medidas\n| a |\n\n"
                                                         "Ver a [[tab:inexistente]].\n");
    const Result audit = cmd(s, "scriptorium composicao audita");
    bool repeated = false, nothing = false;
    for (const Words& row : audit.rows) {
        repeated = repeated ||
                   (row[1] == "Scriptorium/a.org:7" &&
                    row[2].find("Rótulo repetido: tab:medidas, já usado em Scriptorium/b.org:15") != std::string::npos);
        nothing =
            nothing || (row[1] == "Scriptorium/b.org:17" && row[2].find("[[tab:inexistente]]") != std::string::npos);
    }
    CHECK(repeated && nothing);
    // The editors insert a call where the cursor is: the library offers each object.
    bool offered = false;
    for (const auto& item : scriptorium::library(s.ws, "tcc"))
        offered = offered || (item.type == "Objetos" && item.insertion == "[[fig:b1]]");
    CHECK(offered);
}

// SCR-002: a repeated term, an ambiguous abbreviation, a definition never called, the index paged by LaTeX and the
// same index in TXT, where it can only say the sections.
TEST(scr_002_glossario_siglas_e_indice) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    files::make_directories(root + "/Scriptorium/Glossario");
    const std::string glossary = root + "/Scriptorium/Glossario/glossario.org";
    const std::string terms =
        "#+TITLE: Glossário\n\n"
        "* Controller Area Network\n:PROPERTIES:\n:ID: can\n:SIGLA: CAN\n:IDIOMA: en\n:END:\n"
        "Barramento serial dos veículos.\n\n"                                                                      // 3
        "* Carimbo de tempo\n:PROPERTIES:\n:ID: carimbo\n:END:\nInstante registrado pelo controlador.\n\n"         // 10
        "* Rede de área do controlador\n:PROPERTIES:\n:ID: rede\n:SIGLA: CAN\n:END:\nOutra leitura da sigla.\n\n"  // 17
        "* Deriva\n:PROPERTIES:\n:ID: deriva\n:END:\nDiferença acumulada entre relógios.\n";                       // 21
    files::write_atomic(glossary, terms);
    files::write_atomic(root + "/Scriptorium/texto.org",
                        "#+TITLE: Método\n\n* Medição\n#+INDEX: barramento\n"
                        "A [[gls:can]] liga os nós; o [[gls:carimbo]] marca cada quadro.\n\n"
                        "* Resultados\n#+INDEX: barramento\n#+INDEX: deriva!relógio\nNa [[gls:can]] a deriva cai.\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/texto.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao grava");
    const Result audit = cmd(s, "scriptorium composicao audita");
    const std::string g = "Scriptorium/Glossario/glossario.org";
    const Words* ambiguous = row_at(audit, g + ":17", "sigla ambígua");
    const Words* unused = row_at(audit, g + ":24", "glossário");
    CHECK(ambiguous && unused && (*unused)[2].find("Definição não utilizada: Deriva") != std::string::npos);
    EQUAL(audit.status, 0);
    // The first call says the whole term, the others the abbreviation; the lists come with the work.
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const std::string org = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(org.find("A Controller Area Network (CAN) liga os nós; o Carimbo de tempo marca") != std::string::npos);
    CHECK(org.find("Na CAN a deriva cai.") != std::string::npos);
    CHECK(org.find("* Lista de abreviaturas e siglas") < org.find("* Medição"));
    CHECK(org.find("- CAN :: Controller Area Network") != std::string::npos);
    CHECK(org.find("* Glossário") != std::string::npos && org.find("Deriva") == std::string::npos);
    CHECK(org.find("#+INDEX: barramento") != std::string::npos);
    const Result index = cmd(s, "scriptorium indice");
    EQUAL(index.rows.size(), size_t{2});
    if (!process::which("pandoc").empty()) {
        const Result txt = cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "txt"}});
        CHECK(txt.message.find("sem páginas: este formato não tem paginação final") != std::string::npos);
        const std::string plain = files::read(root + "/Scriptorium/Exportacoes/manuscrito.txt");
        CHECK(plain.find("barramento") != std::string::npos && plain.find("Medição; Resultados") != std::string::npos);
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "tex"}});
        const std::string tex = files::read(root + "/Scriptorium/Exportacoes/manuscrito.tex");
        CHECK(tex.find("\\makeindex") != std::string::npos && tex.find("\\index{barramento}") != std::string::npos);
        CHECK(tex.find("\\printindex") != std::string::npos &&
              tex.find("\\index{deriva!relógio}") != std::string::npos);
        bool pdf_ready = !process::which("latexmk").empty() && !process::which("pdftotext").empty();
        if (pdf_ready) {
            files::Temporary probe;
            files::write_new(probe.file("probe.tex"),
                             "\\documentclass{article}\n\\begin{document}Teste\\end{document}\n");
            const auto result =
                process::capture({"latexmk", "-pdf", "-interaction=nonstopmode", "-halt-on-error", "probe.tex"}, {}, {},
                                 0, probe.path());
            pdf_ready = result.ok() && files::is_file(probe.file("probe.pdf"));
        }
        if (std::getenv("STUDIUM_REQUIRE_PDF")) CHECK(pdf_ready);
        if (pdf_ready) {
            cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "pdf"}});
            const auto text =
                process::capture({process::which("pdftotext"), root + "/Scriptorium/Exportacoes/manuscrito.pdf", "-"});
            CHECK(text.out.find("barramento") != std::string::npos);  // the index, with the pages LaTeX gave it
        } else {
            std::printf("        PDF não verificado: compilador LaTeX indisponível ou incompleto.\n");
        }
    }
    // A term written twice is an error: the export stops.
    files::write_atomic(glossary, terms + "\n* Deriva\n:PROPERTIES:\n:ID: deriva2\n:END:\nDe novo.\n");
    CHECK(refused([&] {
              cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"confirmar", ""}});
          }).find("Termo repetido no glossário: Deriva, já na linha 24") != std::string::npos);
}

// SCR-003: a monograph and an article of the same texts, in different orders, with the elements the Studium makes;
// a text taken out and brought back; the references where the work put them; no original text changes.
TEST(scr_003_estrutura_academica) {
    Space s;
    s.simple_legacy();
    const std::string root = s.ws.project_path("tcc");
    Project pr = s.ws.project("tcc");
    pr.institution = "Universidade Federal de Exemplo";
    pr.programme = "Curso de Engenharia Eletrônica";
    pr.advisor = "Heitor Valadares";
    pr.nature = "tcc";
    s.ws.save(pr);
    files::write_new(s.path + "/fonte.txt", "Fonte sintética.");
    cmd(s, "referencia nova", {"Relógios lógicos"},
        {{"chave", "silva2024"}, {"arquivo", s.path + "/fonte.txt"}, {"author", "Silva, Ana"}, {"date", "2024"}});
    const std::map<std::string, std::string> texts = {
        {"resumo",
         "#+TITLE: Resumo\n#+STUDIUM_FORMATO: resumo\n#+ORDEM: 1\n\nMede-se o desvio. Palavras-chave: CAN.\n"},
        {"introducao",
         "#+TITLE: Introdução\n#+STUDIUM_FORMATO: introducao\n#+ORDEM: 2\n\nO problema da sincronização.\n"},
        {"metodo",
         "#+TITLE: Método\n#+STUDIUM_FORMATO: capitulo\n#+ORDEM: 3\n\nO carimbo [cite:@silva2024] mede o instante.\n"},
        {"conclusao", "#+TITLE: Conclusão\n#+STUDIUM_FORMATO: conclusao\n#+ORDEM: 4\n\nO desvio fica limitado.\n"},
        {"apendice", "#+TITLE: Apêndice A\n#+STUDIUM_FORMATO: apendice\n#+ORDEM: 5\n\nTabela bruta.\n"}};
    std::map<std::string, std::string> before;
    for (const auto& [name, body] : texts) {
        files::write_atomic(root + "/Scriptorium/" + name + ".org", body);
        before[name] = files::read(root + "/Scriptorium/" + name + ".org");
    }
    // The monograph: every text, the cover, the title page, the contents and the references before the appendix.
    cmd(s, "scriptorium composicao grava");
    cmd(s, "scriptorium composicao tipo", {"monografia"});
    for (const char* e : {"sumario", "referencias", "folha-de-rosto", "capa"})
        cmd(s, "scriptorium composicao elemento", {e});
    const auto included = [&] {
        std::vector<std::string> order;
        for (const scriptorium::Section& sec : scriptorium::work(s.ws, "tcc").sections)
            if (sec.included) order.push_back(sec.path);
        return order;
    };
    const std::vector<std::string> order = included();
    const std::vector<std::string> expected = {"elemento:capa",
                                               "elemento:folha-de-rosto",
                                               "Scriptorium/resumo.org",
                                               "elemento:sumario",
                                               "Scriptorium/introducao.org",
                                               "Scriptorium/metodo.org",
                                               "Scriptorium/conclusao.org",
                                               "elemento:referencias",
                                               "Scriptorium/apendice.org"};
    CHECK(order == expected);  // each element where NBR 14724 puts it, whatever the order it came in
    EQUAL(cmd(s, "scriptorium composicao audita").status, 0);
    // The person reorders: the contents before the abstract, and back.
    cmd(s, "scriptorium compoe", {"elemento:sumario"}, {{"acao", "subir"}});
    EQUAL(included()[2], std::string("elemento:sumario"));
    cmd(s, "scriptorium compoe", {"elemento:sumario"}, {{"acao", "descer"}});
    CHECK(included() == expected);
    // The article: the same texts, fewer, in another order.
    cmd(s, "scriptorium composicao nova", {"Artigo"}, {{"tipo", "artigo"}});
    for (const char* t : {"Scriptorium/metodo.org", "Scriptorium/resumo.org", "Scriptorium/conclusao.org"})
        cmd(s, "scriptorium compoe", {t}, {{"acao", "incluir"}, {"obra", "artigo"}});
    cmd(s, "scriptorium compoe", {"Scriptorium/metodo.org"}, {{"acao", "descer"}, {"obra", "artigo"}});
    std::vector<std::string> article;
    for (const scriptorium::Section& sec : scriptorium::work(s.ws, "tcc", "artigo").sections)
        if (sec.included) article.push_back(files::stem(sec.path));
    CHECK((article == std::vector<std::string>{"resumo", "conclusao", "metodo"}));
    // Both go out; the elements are made from the record of the project.
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"obra", "artigo"}});
    const std::string book = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(book.find("Monografia de especialização") != std::string::npos);
    CHECK(book.find("UNIVERSIDADE FEDERAL DE EXEMPLO") < book.find("Monografia de especialização"));
    CHECK(book.find("Trabalho de conclusão de curso") == std::string::npos);
    CHECK(book.find("apresentado ao Curso de Engenharia Eletrônica da Universidade Federal de Exemplo") !=
          std::string::npos);
    CHECK(book.find("Orientação: Heitor Valadares") != std::string::npos);
    CHECK(book.find("#+TOC: headlines 2") > book.find("Mede-se o desvio") &&
          book.find("#+TOC: headlines 2") < book.find("O problema da sincronização"));
    CHECK(book.find("#+PRINT_BIBLIOGRAPHY:") < book.find("Tabela bruta"));
    const std::string paper = files::read(root + "/Scriptorium/Exportacoes/artigo.org");
    CHECK(paper.find("Mede-se") < paper.find("O desvio fica") && paper.find("O desvio fica") < paper.find("O carimbo"));
    CHECK(paper.find("UNIVERSIDADE") == std::string::npos);
    if (!process::which("pandoc").empty()) {
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "txt"}});
        const std::string txt = files::read(root + "/Scriptorium/Exportacoes/manuscrito.txt");
        const size_t refs = txt.find("Referências"), entry = txt.find("Silva, Ana", refs);
        const size_t appendix = txt.find("Apêndice A", refs);
        CHECK(refs != std::string::npos && refs < entry && entry < appendix);
    }
    // A text taken out of the project and brought back: the works keep their calls, no text changed.
    cmd(s, "scriptorium remover", {"Scriptorium/conclusao.org"}, {{"confirmar", ""}});
    CHECK(!files::exists(root + "/Scriptorium/conclusao.org"));
    cmd(s, "scriptorium restaurar", {"Scriptorium/conclusao.org"});
    for (const auto& [name, body] : before) EQUAL(files::read(root + "/Scriptorium/" + name + ".org"), body);
    CHECK(std::find(order.begin(), order.end(), "Scriptorium/conclusao.org") != order.end());
    bool still = false;
    for (const scriptorium::Section& sec : scriptorium::work(s.ws, "tcc").sections)
        still = still || (sec.path == "Scriptorium/conclusao.org" && sec.included && !sec.missing);
    CHECK(still);
}

// SCR-006: a paragraph, a table, a code and a figure larger than a sheet, a formula; A4 and B5; the text edited
// during the session. Each piece once, in order; the session comes back to the same block.
TEST(scr_006_sessao_de_transcricao) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    std::string words;
    for (int i = 0; i < 500; ++i) words += "palavra" + std::to_string(i) + " ";
    std::string table = "| métrica | valor |\n";
    for (int i = 0; i < 50; ++i) table += "| m" + std::to_string(i) + " | " + std::to_string(i) + " |\n";
    std::string code = "#+BEGIN_SRC c\n";
    for (int i = 0; i < 40; ++i) code += "x[" + std::to_string(i) + "] = 0;\n";
    code += "#+END_SRC\n";
    files::make_directories(root + "/Scriptorium/figuras");
    files::write_atomic(root + "/Scriptorium/figuras/grande.svg",
                        "<svg xmlns='http://www.w3.org/2000/svg' width='4' height='4'/>");
    const std::string file = "Scriptorium/caderno.org";
    const std::string body = "#+TITLE: Caderno\n\n" + words + "\n\n" + table + "\n" + code +
                             "\n\\[\nd = t_1 - t_0\n\\]\n\nDepois da fórmula vem este parágrafo.\n\n"
                             "#+CAPTION: Grande\n#+ATTR_STUDIUM: :caderno-linhas 80\n[[file:figuras/grande.svg]]\n";
    files::write_atomic(root + "/" + file, body);
    for (const char* format : {"A4", "B5"}) {
        const auto m = scriptorium::compile(s.ws, "tcc", file);
        const auto pages = scriptorium::paginate(m, scriptorium::format(s.ws, "tcc", format));
        std::set<std::string> keys;
        size_t last_block = 0;
        int last_part = -1;
        for (const auto& page : pages)
            for (const auto& piece : page) {
                CHECK(keys.insert(piece.key).second);  // never twice
                CHECK(piece.block > last_block || (piece.block == last_block && piece.part > last_part));
                last_block = piece.block;
                last_part = piece.part;
            }
        // What is larger than a sheet is divided; what fits is not.
        std::map<size_t, int> parts;
        for (const auto& page : pages)
            for (const auto& piece : page) ++parts[piece.block];
        for (size_t b = 0; b < m.blocks.size(); ++b) {
            const auto& block = m.blocks[b];
            if (block.kind == scriptorium::Kind::Formula) EQUAL(parts[b], 1);
            if (block.kind == scriptorium::Kind::Figure || block.kind == scriptorium::Kind::Table ||
                block.kind == scriptorium::Kind::Code || block.words > 420)
                CHECK(parts[b] > 1);
        }
    }
    // The session on the formula; then its text changes, and a paragraph comes before it.
    const auto at_block = [&] {
        const auto m = scriptorium::compile(s.ws, "tcc", file);
        const auto pr = scriptorium::progress(s.ws, "tcc", file);
        const auto pages = scriptorium::paginate(m, scriptorium::format(s.ws, "tcc", pr.format));
        std::vector<const scriptorium::Piece*> all;
        for (const auto& page : pages)
            for (const auto& piece : page) all.push_back(&piece);
        return m.blocks[all[size_t(scriptorium::locate(pages, pr))]->block];
    };
    size_t formula = 0;
    const auto m0 = scriptorium::compile(s.ws, "tcc", file);
    for (size_t b = 0; b < m0.blocks.size(); ++b)
        if (m0.blocks[b].kind == scriptorium::Kind::Formula) formula = b;
    cmd(s, "scriptorium transcricao", {file}, {{"bloco", std::to_string(formula)}});
    CHECK(at_block().kind == scriptorium::Kind::Formula);
    files::write_atomic(root + "/" + file, replaced_once(body, "d = t_1 - t_0", "d = t_1 - t_0 + e"));
    CHECK(at_block().kind == scriptorium::Kind::Formula && at_block().content.find("+ e") != std::string::npos);
    files::write_atomic(root + "/" + file, replaced_once(files::read(root + "/" + file), "#+TITLE: Caderno\n\n",
                                                         "#+TITLE: Caderno\n\nUm novo começo.\n\n"));
    CHECK(at_block().kind == scriptorium::Kind::Formula);
    // The sheet of another format keeps the block.
    cmd(s, "scriptorium transcricao", {file}, {{"acao", "alternar"}});
    EQUAL(scriptorium::progress(s.ws, "tcc", file).format, std::string("B5"));
    CHECK(at_block().kind == scriptorium::Kind::Formula);
    // The state is written whole: a JSON that reads.
    CHECK(Json::parse(files::read(root + "/.studium/transcricao.json")).find(file) != nullptr);
}

// SCR-007: a comment tied to a passage of a section; the text changes; the comment follows the passage, or says it
// lost it and is anchored again by hand; resolved and exported, it never goes into the text that is exported.
TEST(scr_007_comparacao_e_comentarios) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    const std::string file = root + "/Scriptorium/metodo.org";
    files::write_atomic(file,
                        "#+TITLE: Método\n\n* Medição\nO carimbo do controlador mede o instante de cada quadro.\n");
    if (!History(root).active()) History(root).start("Marina Duarte");
    History(root).record("Método, primeira redação", "Marina Duarte");
    History h(root);
    h.load(10);
    const std::string v1 = h.versions().front().id;
    cmd(s, "scriptorium comentario novo", {"Scriptorium/metodo.org", "4"},
        {{"texto", "Diga de onde vem a precisão."},
         {"trecho", "mede o instante"},
         {"categoria", "conteúdo"},
         {"autor", "Heitor Valadares"}});
    const auto state = [&](std::string_view id) {
        for (const Words& row : cmd(s, "scriptorium comentarios", {"Scriptorium/metodo.org"}).rows)
            if (row[0] == id) return row[2] + " " + row[3];
        return std::string();
    };
    EQUAL(state("c0001"), std::string("no lugar Scriptorium/metodo.org:4"));
    // A paragraph above: the passage moved, and the comment knows where.
    files::write_atomic(file,
                        "#+TITLE: Método\n\n* Medição\nUm parágrafo novo.\n\nO carimbo do controlador mede o instante "
                        "de cada quadro.\n");
    EQUAL(state("c0001"), std::string("movido Scriptorium/metodo.org:6"));
    History(root).record("Método, um parágrafo novo", "Marina Duarte");
    h.load(10);
    const std::string middle = h.versions().front().id;
    // Only the formatting changed, and then the content: the comparison tells them apart.
    files::write_atomic(file, "#+TITLE: Método\n\n* Medição\nUm parágrafo   novo.\n\nO *carimbo* do controlador mede o "
                              "instante\nde cada quadro.\n");
    History(root).record("Método, formatação", "Marina Duarte");
    h.load(10);
    const Result format =
        cmd(s, "scriptorium compara", {"Scriptorium/metodo.org", middle, h.versions().front().id}, {{"conteudo", ""}});
    EQUAL(format.rows[0][3], std::string("só a formatação"));
    const Result content = cmd(s, "scriptorium compara", {"Scriptorium/metodo.org", v1});
    EQUAL(content.rows[0][3], std::string("o texto"));
    CHECK(content.text.find("+Um parágrafo") != std::string::npos && content.message.find(v1) != std::string::npos);
    // The passage rewritten: the comment says it lost it, and the person anchors it again.
    files::write_atomic(file,
                        "#+TITLE: Método\n\n* Medição\nUm parágrafo novo.\n\nO controlador registra cada quadro.\n");
    CHECK(text::starts_with(state("c0001"), "deslocado"));
    cmd(s, "scriptorium comentario reancora", {"c0001", "6"}, {{"trecho", "registra cada quadro"}});
    EQUAL(state("c0001"), std::string("no lugar Scriptorium/metodo.org:6"));
    cmd(s, "scriptorium comentario responde", {"c0001"},
        {{"texto", "A precisão vem do cristal de 40 MHz."}, {"evidencia", "@silva2024"}});
    cmd(s, "scriptorium comentario nota", {"c0001"}, {{"texto", "Conferir a folha de dados antes de enviar."}});
    cmd(s, "scriptorium comentario resolve", {"c0001"});
    cmd(s, "scriptorium comentario exporta", {}, {{"estado", "resolvido"}});
    std::string answers;
    for (const files::Entry& e : files::list(root + "/Scriptorium/Exportacoes"))
        if (text::starts_with(e.name, "respostas-")) answers = files::read(root + "/Scriptorium/Exportacoes/" + e.name);
    CHECK(answers.find("cristal de 40 MHz") != std::string::npos &&
          answers.find("Heitor Valadares") != std::string::npos);
    CHECK(answers.find("folha de dados") == std::string::npos);  // the internal note stays in the project
    // The file says its format; what a newer Studium wrote in a comment stays; a newer file is not changed.
    {
        const std::string file = root + "/Scriptorium/Revisao/comentarios.json";
        Json kept = Json::parse(files::read(file));
        EQUAL(kept.str("formato"), std::string("studium-comentarios"));
        Json list = *kept.find("comentarios");
        Json first = list.items()[0];
        first.set("campo_novo", "guardado");
        Json changed = Json::array();
        changed.push(first);
        for (size_t i = 1; i < list.items().size(); ++i) changed.push(list.items()[i]);
        kept.set("comentarios", changed);
        files::write_atomic(file, kept.dump(2) + "\n");
        cmd(s, "scriptorium comentario reabre", {"c0001"});
        CHECK(Json::parse(files::read(file)).find("comentarios")->items()[0].str("campo_novo") == "guardado");
        Json newer = Json::parse(files::read(file));
        newer.set("versao_formato", 2);
        files::write_atomic(file, newer.dump(2) + "\n");
        CHECK(!cmd(s, "scriptorium comentarios", {"Scriptorium/metodo.org"}).rows.empty());
        CHECK(refused([&] { cmd(s, "scriptorium comentario resolve", {"c0001"}); }).find("mais novo") !=
              std::string::npos);
        newer.set("versao_formato", 1);
        files::write_atomic(file, newer.dump(2) + "\n");
        cmd(s, "scriptorium comentario resolve", {"c0001"});
    }
    // The comment never goes out with the text.
    cmd(s, "scriptorium compoe", {"Scriptorium/metodo.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao grava");
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const std::string exported = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    CHECK(exported.find("precisão") == std::string::npos && exported.find("registra cada quadro") != std::string::npos);
    // A passage that is not where it is said to be is never taken as an approximation.
    CHECK(refused([&] {
              cmd(s, "scriptorium comentario novo", {"Scriptorium/metodo.org", "4"},
                  {{"texto", "x"}, {"trecho", "não existe"}});
          }).find("não está na linha") != std::string::npos);
}

// SCR-008: v1 submitted (as declared), v2 after the review, the answer; the round of v1 stays the same, and nothing
// says a round went out until the person says it did.
TEST(scr_008_gestao_de_submissoes) {
    Space s;
    s.simple();
    const std::string root = s.ws.project_path("tcc");
    const std::string text = root + "/Scriptorium/artigo.org";
    files::write_atomic(text, "#+TITLE: Artigo\n\n* Medição\nPrimeira versão do resultado.\n");
    cmd(s, "scriptorium compoe", {"Scriptorium/artigo.org"}, {{"acao", "incluir"}});
    cmd(s, "scriptorium composicao grava");
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}});
    const std::string v1 = files::read(root + "/Scriptorium/Exportacoes/manuscrito.org");
    const Result made = cmd(s, "scriptorium submissao nova", {"Revista Abakós"}, {{"arquivos", "org"}});
    CHECK(made.message.find("Nada foi enviado") != std::string::npos);
    const std::string id = "revista-abakos";
    EQUAL(cmd(s, "scriptorium submissoes").rows[0][3], std::string("preparada"));  // nothing claims it went out
    cmd(s, "scriptorium submissao enviada", {id}, {{"identificador", "ABK-2027-123"}, {"data", "22/03/2027"}});
    files::write_new(s.path + "/parecer.txt", "Revisor 1: detalhar o método.\n");
    cmd(s, "scriptorium submissao parecer", {id, s.path + "/parecer.txt"});
    cmd(s, "scriptorium submissao estado", {id, "revisao-pedida"}, {{"motivo", "pequenas correções"}});
    // v2: the text changes, a new export, a new round.
    files::write_atomic(text, "#+TITLE: Artigo\n\n* Medição\nSegunda versão, com o método detalhado.\n");
    cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "org"}, {"confirmar", ""}});
    cmd(s, "scriptorium submissao rodada", {id}, {{"arquivos", "org"}});
    files::write_new(s.path + "/resposta.txt", "Detalhamos o método na seção 1.\n");
    cmd(s, "scriptorium submissao resposta", {id, s.path + "/resposta.txt"});
    const std::string folder = root + "/Scriptorium/Submissoes/" + id;
    EQUAL(files::read(folder + "/rodada-1/manuscrito.org"), v1);  // the first round, as it was submitted
    CHECK(files::read(folder + "/rodada-2/manuscrito.org").find("Segunda versão") != std::string::npos);
    const Result history = cmd(s, "scriptorium submissao mostra", {id});
    std::vector<std::string> events;
    for (const Words& row : history.rows) events.push_back(row[1]);
    CHECK((events == std::vector<std::string>{"rodada 1 preparada", "envio declarado", "parecer recebido",
                                              "estado revisao-pedida", "rodada 2 preparada", "resposta preparada"}));
    const Json record = Json::parse(files::read(folder + "/registro.json"));
    CHECK(record.find("rodadas")->items()[0].str("enviada_em") == "2027-03-22" &&
          record.find("rodadas")->items()[1].str("enviada_em").empty());
    EQUAL(record.str("identificador"), std::string("ABK-2027-123"));
    EQUAL(record.str("formato"), std::string("studium-submissao"));
    // A record of a newer Studium is shown and never changed; what this one does not know stays.
    {
        Json newer = record;
        newer.set("versao_formato", 2).set("campo_novo", "guardado");
        const std::string file = folder + "/registro.json";
        files::write_atomic(file, newer.dump(2) + "\n");
        CHECK(!cmd(s, "scriptorium submissao mostra", {id}).rows.empty());
        CHECK(refused([&] { cmd(s, "scriptorium submissao estado", {id, "aceita"}); }).find("mais novo") !=
              std::string::npos);
        newer.set("versao_formato", 1);
        files::write_atomic(file, newer.dump(2) + "\n");
        cmd(s, "scriptorium submissao estado", {id, "aceita"});
        CHECK(Json::parse(files::read(file)).str("campo_novo") == "guardado");
    }
    EQUAL(cmd(s, "scriptorium submissao verifica", {id}).status, 0);
    ::chmod((folder + "/rodada-1/manuscrito.org").c_str(), 0600);
    files::write_atomic(folder + "/rodada-1/manuscrito.org", "mudado por fora\n");
    EQUAL(cmd(s, "scriptorium submissao verifica", {id}).status, 1);
}

// SCR-009, PRE-001: a profile and a recipient profile are data with a strict form. Every built-in one passes; one of
// the person's that does not is never used in silence, nor replaced by the built-in one of its name: the listing, the
// command that asks for it and the diagnosis say which file and why.
TEST(perfis_e_destinatarios_estritos) {
    for (const char* folder : {"templates/perfis", "templates/destinatarios"})
        for (const files::Entry& e : files::list(std::string(STUDIUM_SOURCE) + "/" + folder)) {
            const Json j = Json::parse(files::read(std::string(STUDIUM_SOURCE) + "/" + folder + "/" + e.name));
            const auto wrong =
                std::string(folder) == "templates/perfis" ? perfis::problems(j) : praesentatio::recipient_problems(j);
            if (!wrong.empty()) check::fail(e.name.c_str(), 0, wrong.front());
        }
    const auto first = [](std::string_view json) {
        const auto wrong = perfis::problems(Json::parse(json));
        return wrong.empty() ? std::string() : wrong.front();
    };
    EQUAL(first(R"({"id": "x", "margem": {"superior": "3cm"}})"), std::string("chave desconhecida: margem"));
    EQUAL(first(R"({"id": "x", "papel": "a5"})"), std::string("papel: a4 ou letter, os que a exportação aplica"));
    EQUAL(first(R"({"id": "x", "margens": {"superior": "3"}})"),
          std::string("margens.superior: uma medida, como 3cm, 25mm ou 1in"));
    EQUAL(first(R"({"id": "x", "regras": [{"id": "r", "texto": "T", "tipo": "palavra"}]})"),
          std::string("regra 1 (r): tipo desconhecido: palavra"));
    EQUAL(first(R"({"id": "x", "regras": [{"id": "r", "texto": "T", "tipo": "palavras-obra", "min": 9, "max": 3}]})"),
          std::string("regra 1 (r): min maior que max"));
    EQUAL(first(R"({"id": "x", "margens": {"superior": "2,5cm"}, "tamanho": "12pt", "entrelinha": "1,5"})"),
          std::string());
    // Without a profile, a work with a norm keeps the pages the export gave it before there were profiles.
    const auto legacy = perfis::legacy_variables("ABNT");
    CHECK(std::find(legacy.begin(), legacy.end(), "geometry:top=3cm,bottom=2cm,left=3cm,right=2cm") != legacy.end());
    EQUAL(perfis::legacy_variables("outra").size(), size_t{2});  // A4 alone

    Space s;
    s.simple();
    files::make_directories(s.ws.root() + "/Templates/Perfis");
    files::write_atomic(s.ws.root() + "/Templates/Perfis/abnt.json",
                        R"({"id": "abnt", "nome": "ABNT minha", "margem": "3cm"})");
    for (const perfis::Profile& p : perfis::profiles(s.ws)) CHECK(p.id != "abnt");
    const std::string said = refused([&] { (void)perfis::profile(s.ws, "abnt"); });
    CHECK(said.find("Templates/Perfis/abnt.json") != std::string::npos &&
          said.find("chave desconhecida: margem") != std::string::npos);
    const Result listed = cmd(s, "scriptorium perfis");
    EQUAL(listed.status, 1);
    CHECK(listed.message.find("Templates/Perfis/abnt.json, chave desconhecida: margem") != std::string::npos);
    files::make_directories(s.ws.root() + "/Templates/Destinatarios");
    files::write_atomic(s.ws.root() + "/Templates/Destinatarios/banca.json",
                        R"({"id": "banca", "tipos": ["figura", "grafico"]})");
    CHECK(refused([&] { (void)praesentatio::recipient(s.ws, "banca"); }).find("tipo de item desconhecido: grafico") !=
          std::string::npos);
    EQUAL(cmd(s, "praesentatio destinatarios").status, 1);
    int warned = 0;
    for (const diagnostico::Item& i : diagnostico::run(s.ws))
        warned += (i.name == "Perfis de formatação" || i.name == "Perfis de destinatário") &&
                  i.level == diagnostico::Level::warn;
    EQUAL(warned, 2);
    // Fixed, it is used again, in the place of the built-in one.
    files::write_atomic(s.ws.root() + "/Templates/Perfis/abnt.json",
                        R"({"id": "abnt", "nome": "ABNT minha", "papel": "a4"})");
    EQUAL(perfis::profile(s.ws, "abnt").name, std::string("ABNT minha"));
    // Numbered or by author and date: what an installed style says of itself, before what the Studium knows by name.
    Project p = s.ws.project("tcc");
    p.citation = "ieee";
    s.ws.save(p);
    CHECK(praesentatio::composing::Sources(s.ws, "tcc").numeric());
    const std::string styles = s.ws.project_path("tcc") + "/Bibliotheca/Estilos";
    files::make_directories(styles);
    files::write_atomic(styles + "/ieee.csl",
                        "<style><info><category citation-format=\"author-date\"/></info></style>\n");
    CHECK(!praesentatio::composing::Sources(s.ws, "tcc").numeric());
    p.citation = "minha-numerica";
    s.ws.save(p);
    files::write_atomic(styles + "/minha-numerica.csl",
                        "<style><info><category citation-format=\"numeric\"/></info></style>\n");
    CHECK(praesentatio::composing::Sources(s.ws, "tcc").numeric());
}

// SCR-009 and SCR-011: two profiles with different forms on the same work; a profile of test with a required and an
// optional part and set counts; the sheet says the exact violation and what is left to be looked at by hand.
TEST(scr_009_011_perfis_e_pre_verificacao) {
    Space s;
    s.simple_legacy();
    const std::string root = s.ws.project_path("tcc");
    std::string abstract;
    for (int i = 0; i < 25; ++i) abstract += "palavra" + std::to_string(i) + " ";
    files::write_atomic(root + "/Scriptorium/resumo.org", "#+TITLE: Resumo\n#+STUDIUM_FORMATO: resumo\n#+ORDEM: 1\n\n" +
                                                              abstract + "\n\nPalavras-chave: CAN. Relógios.\n");
    files::write_atomic(
        root + "/Scriptorium/introducao.org",
        "#+TITLE: Introdução\n#+STUDIUM_FORMATO: introducao\n#+ORDEM: 2\n\nO problema da sincronização.\n");
    cmd(s, "scriptorium composicao grava");
    CHECK(cmd(s, "scriptorium perfis").rows.size() >= 8);
    // The same work in two forms.
    if (!process::which("pandoc").empty()) {
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "tex"}, {"perfil", "abnt"}});
        const std::string abnt = files::read(root + "/Scriptorium/Exportacoes/manuscrito.tex");
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "tex"}, {"perfil", "apa"}, {"confirmar", ""}});
        const std::string apa = files::read(root + "/Scriptorium/Exportacoes/manuscrito.tex");
        CHECK(abnt.find("top=3cm") != std::string::npos && abnt.find("left=3cm") != std::string::npos);
        CHECK(apa.find("top=1in") != std::string::npos && apa.find("\\setstretch{2}") != std::string::npos);
        cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "tex"}, {"perfil", "abakos"}, {"confirmar", ""}});
        CHECK(files::read(root + "/Scriptorium/Exportacoes/manuscrito.tex").find("mathptmx") != std::string::npos);
        const Result odt = cmd(s, "scriptorium exportar-manuscrito", {}, {{"formato", "odt"}, {"perfil", "abnt"}});
        CHECK(odt.message.find("Templates/Perfis/abnt.odt") != std::string::npos);
    }
    // A profile of the person's, with a required part, an optional one and counts. The abstract has 25 words, and
    // its line of keywords does not count among them.
    files::make_directories(s.ws.root() + "/Templates/Perfis");
    files::write_atomic(
        s.ws.root() + "/Templates/Perfis/teste.json",
        "{\"id\": \"teste\", \"nome\": \"Perfil de teste\", \"versao\": \"2027.1\", \"norma\": \"Norma X, "
        "versão 3\", \"fonte\": \"edital de teste\", \"consultada_em\": \"2027-03-01\", \"regras\": ["
        "{\"id\": \"intro\", \"texto\": \"Introdução\", \"tipo\": \"secao\", \"formato\": \"introducao\", "
        "\"obrigatoria\": true},"
        "{\"id\": \"apendice\", \"texto\": \"Apêndice\", \"tipo\": \"secao\", \"formato\": \"apendice\"},"
        "{\"id\": \"resumo\", \"texto\": \"Resumo de até 20 palavras\", \"tipo\": \"palavras-secao\", "
        "\"formato\": \"resumo\", \"max\": 20},"
        "{\"id\": \"chaves\", \"texto\": \"Três palavras-chave ou mais\", \"tipo\": \"palavras-chave\", "
        "\"formato\": \"resumo\", \"min\": 3},"
        "{\"id\": \"anexos\", \"texto\": \"Declaração de ética anexa\", \"tipo\": \"manual\", "
        "\"como\": \"anexe a declaração na plataforma\"}]}\n");
    const Result sheet = cmd(s, "scriptorium perfil confere", {"teste"});
    EQUAL(sheet.status, 1);
    const auto result = [&](std::string_view text) -> const Words* {
        for (const Words& row : sheet.rows)
            if (row[0] == text) return &row;
        return nullptr;
    };
    CHECK(result("Introdução") && (*result("Introdução"))[2] == "cumpre");
    CHECK(result("Apêndice") && (*result("Apêndice"))[2] == "não se aplica");
    CHECK(result("Resumo de até 20 palavras") && (*result("Resumo de até 20 palavras"))[2] == "viola" &&
          (*result("Resumo de até 20 palavras"))[3].find("Scriptorium/resumo.org: 25 palavras; o máximo é 20") !=
              std::string::npos);
    CHECK(result("Três palavras-chave ou mais") &&
          (*result("Três palavras-chave ou mais"))[3] == "Scriptorium/resumo.org:7: 2; o mínimo é 3");
    CHECK(result("Declaração de ética anexa") && (*result("Declaração de ética anexa"))[2] == "conferir à mão");
    CHECK(sheet.message.find("versão 2027.1") != std::string::npos &&
          sheet.message.find("edital de teste") != std::string::npos);
    CHECK(sheet.message.find("não certifica") != std::string::npos);
    // An introduction written as a chapter called "Introdução", as most works have it, is the introduction.
    files::write_atomic(
        root + "/Scriptorium/introducao.org",
        "#+TITLE: Introdução\n#+STUDIUM_FORMATO: capitulo\n#+ORDEM: 2\n\nO problema da sincronização.\n");
    const Result titled = cmd(s, "scriptorium perfil confere", {"teste"});
    bool by_title = false;
    for (const Words& row : titled.rows)
        if (row[0] == "Introdução")
            by_title = row[2] == "cumpre" && row[3] == "Scriptorium/introducao.org, pelo título";
    CHECK(by_title);
}

int main(int argc, char** argv) { return check::run(argc, argv); }
