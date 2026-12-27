#include "core/submissoes.hpp"
#include "core/alteracao.hpp"

#include <algorithm>
#include <sys/stat.h>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/scriptorium.hpp"
#include "core/workspace.hpp"

namespace studium::submissoes {

namespace {

Date day_of(std::string_view typed) {
    const auto d = Date::parse(typed, Moment::now().date);
    if (!d) throw Error("Data inválida: " + std::string(typed) + ".");
    return *d;
}

const std::vector<std::string> kStates = {"preparada", "enviada",   "em-avaliacao", "revisao-pedida",
                                          "aceita",    "rejeitada", "retirada"};

std::string root_of(Context& c) { return c.workspace.project_path(c.need_project()); }
std::string folder_of(const std::string& id) { return std::string(kFolder) + "/" + id; }
std::string record_of(const std::string& id) { return folder_of(id) + "/registro.json"; }

constexpr std::string_view kFormat = "studium-submissao";

// The record of a submission: {"formato": "studium-submissao", "versao_formato": 1, ...}. One of a newer Studium
// is shown and never changed (`before` given: the caller is about to write); unknown fields stay in every change.
Json read(const std::string& root, const std::string& id, files::Loaded* before = nullptr) {
    const files::Loaded l = files::load_for_change(files::safe(root, record_of(check_id(id))));
    if (before) *before = l;
    if (!l.ok()) throw Error("Submissão não encontrada: " + id + ". Consulte scriptorium submissoes.");
    Json j = Json::parse(l.bytes);
    if (!j.is_object() || j.str("formato") != kFormat || j.str("id") != id || !j.find("rodadas") ||
        j.find("rodadas")->kind() != Json::Kind::Array)
        throw Error("Registro da submissão ilegível: " + record_of(id) + ".");
    if (before && j.num("versao_formato", 0) > 1)
        throw Error("A submissão " + id + " foi registrada por um Studium mais novo: este a mostra, mas não a altera.");
    return j;
}

void event(Json& j, const std::string& what, const std::string& by, const std::string& detail = {}) {
    Json list = j.find("historico") ? *j.find("historico") : Json::array();
    list.push(Json::object().set("data", iso_now()).set("evento", what).set("por", by).set("detalhe", detail));
    j.set("historico", std::move(list));
}

void write(Context& c, const std::string& id, const Json& j, const files::Loaded& before, const std::string& why,
           std::vector<std::string> paths = {}) {
    const std::string file = files::safe(root_of(c), record_of(id));
    files::make_directories(files::parent(file));
    files::replace(file, j.dump(2) + "\n", before);
    paths.insert(paths.begin(), record_of(id));
    record_change(c, "Submissão " + id + ": " + why, paths);
}

// A frozen copy: written once, read-only, checked byte by byte against what was read.
Json freeze(const std::string& root, const std::string& from, const std::string& to) {
    const files::Loaded l = files::load(files::safe(root, from), 512u << 20);
    if (!l.ok()) throw Error("Arquivo não encontrado: " + from + ".");
    const std::string full = files::safe(root, to);
    files::make_directories(files::parent(full));
    files::write_new(full, l.bytes);
    ::chmod(full.c_str(), 0400);
    if (sha256(files::read(full, 512u << 20)) != sha256(l.bytes)) throw Error("A cópia de " + from + " não conferiu.");
    return Json::object()
        .set("nome", files::name(to))
        .set("origem", from)
        .set("bytes", static_cast<long long>(l.bytes.size()))
        .set("sha256", sha256(l.bytes));
}

// The exports of the work that go in a round: the formats asked, or every one there is.
std::vector<std::string> exports_of(const std::string& root, const std::string& slug, const std::string& formats) {
    std::vector<std::string> out;
    const std::vector<std::string> wanted =
        formats.empty() ? std::vector<std::string>{"pdf", "docx", "odt", "tex", "html", "txt", "org"}
                        : text::split(formats, ',');
    for (const std::string& f : wanted) {
        const std::string rel = "Scriptorium/Exportacoes/" + slug + "." + text::trim(f);
        if (files::is_file(files::safe(root, rel)))
            out.push_back(rel);
        else if (!formats.empty())
            throw Error("Não há exportação em " + text::trim(f) + ": " + rel + ". Exporte a obra antes.");
    }
    if (out.empty()) throw Error("A obra ainda não foi exportada: scriptorium exportar-manuscrito --formato pdf.");
    return out;
}

Json round_of(Context& c, const std::string& id, int n, const std::string& slug, const std::string& formats) {
    const std::string root = root_of(c);
    Json files_json = Json::array();
    for (const std::string& rel : exports_of(root, slug, formats))
        files_json.push(freeze(root, rel, folder_of(id) + "/rodada-" + std::to_string(n) + "/" + files::name(rel)));
    return Json::object()
        .set("n", n)
        .set("preparada_em", iso_now())
        .set("preparada_por", c.workspace.setting("author"))
        .set("arquivos", std::move(files_json))
        .set("enviada_em", "")
        .set("declarada_por", "");
}

Result said(std::string message, bool changed = true) {
    Result r;
    r.changed = changed;
    r.message = std::move(message);
    return r;
}

Result letter(Context& c, const Arguments& a, const std::string& kind) {
    const std::string root = root_of(c), id = a.word(0);
    files::Loaded before;
    Json j = read(root, id, &before);
    const files::Loaded l = files::load(a.word(1), 64u << 20);
    if (!l.ok()) throw Error("Arquivo não encontrado: " + a.word(1) + ".");
    Json list = j.find("correspondencia") ? *j.find("correspondencia") : Json::array();
    const int round = int(j.find("rodadas")->items().size());
    const std::string to = folder_of(id) + "/correspondencia/" + std::to_string(list.items().size() + 1) + "-" + kind +
                           "-rodada-" + std::to_string(round) + files::extension(a.word(1));
    const std::string full = files::safe(root, to);
    files::make_directories(files::parent(full));
    files::write_new(full, l.bytes);
    ::chmod(full.c_str(), 0400);
    list.push(Json::object()
                  .set("data", iso_now())
                  .set("tipo", kind)
                  .set("rodada", round)
                  .set("arquivo", to)
                  .set("sha256", sha256(l.bytes)));
    j.set("correspondencia", std::move(list));
    event(j, kind == "parecer" ? "parecer recebido" : "resposta preparada", c.workspace.setting("author"), to);
    write(c, id, j, before, kind, {to});
    return said(
        (kind == "parecer" ? "Parecer guardado em " : "Resposta guardada em ") + to +
        (kind == "resposta" ? ". Nada foi enviado: quando enviar, registre com scriptorium submissao enviada." : "."));
}

}  // namespace

std::vector<Command> commands() {
    return {
        {"scriptorium submissao nova",
         "",
         "<destino>",
         "Prepara a submissão da obra a um periódico, evento ou instituição: congela a rodada 1 com as exportações",
         {{"obra", "", "<obra>", "outra obra do projeto; a principal por padrão"},
          {"id", "", "<id>", "como chamar a submissão; do destino por padrão"},
          {"tipo", "", "<tipo>", "periodico, evento ou instituicao"},
          {"arquivos", "", "<pdf,docx>", "formatos da exportação que entram; todos os que houver por padrão"},
          {"requisitos", "", "<texto>", "o que o destino pede, nas palavras dele"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c);
             const std::string destination = single_line(a.rest(), "Destino", 200);
             std::string id = a.has("id") ? check_id(a.get("id")) : text::slug(destination);
             if (id.size() > 48) id.resize(48);
             while (!id.empty() && id.back() == '-') id.pop_back();
             if (id.empty()) throw Error("Destino: use ao menos uma letra ou número.");
             const std::string base = id;
             for (int n = 2; files::exists(files::safe(root, folder_of(id))); ++n) id = base + "-" + std::to_string(n);
             const std::string slug = a.get("obra", std::string(scriptorium::kMainWork));
             scriptorium::work(c.workspace, c.need_project(), slug);  // the work exists
             Json j = Json::object();
             j.set("formato", std::string(kFormat)).set("versao_formato", 1).set("id", id).set("destino", destination);
             j.set("tipo", a.get("tipo", "periodico")).set("obra", slug).set("identificador", "");
             j.set("requisitos", a.get("requisitos")).set("estado", "preparada");
             Json rounds = Json::array();
             rounds.push(round_of(c, id, 1, slug, a.get("arquivos")));
             j.set("rodadas", std::move(rounds));
             j.set("correspondencia", Json::array());
             event(j, "rodada 1 preparada", c.workspace.setting("author"));
             write(c, id, j, files::Loaded{}, "preparada", {folder_of(id) + "/rodada-1"});
             return said("Submissão " + id + " preparada: a rodada 1 está congelada em " + folder_of(id) +
                         "/rodada-1. Nada foi enviado; o Studium não envia nem escreve a ninguém. Quando enviar, "
                         "registre: scriptorium submissao enviada " +
                         id + ".");
         }},
        {"scriptorium submissao enviada",
         "",
         "<id>",
         "Registra que a pessoa enviou a rodada atual; o Studium só anota o que lhe é dito",
         {{"identificador", "", "<código>", "o número que o destino deu à submissão"},
          {"data", "", "<data>", "quando foi enviada; hoje por padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c), id = a.word(0);
             files::Loaded before;
             Json j = read(root, id, &before);
             Json rounds = *j.find("rodadas");
             Json last = rounds.items().back();
             const std::string when = a.has("data") ? day_of(a.get("data")).iso() : Moment::now().date.iso();
             last.set("enviada_em", when).set("declarada_por", c.workspace.setting("author"));
             Json kept = Json::array();
             for (size_t i = 0; i + 1 < rounds.items().size(); ++i) kept.push(rounds.items()[i]);
             kept.push(std::move(last));
             j.set("rodadas", std::move(kept)).set("estado", "enviada");
             if (a.has("identificador"))
                 j.set("identificador", single_line(a.get("identificador"), "Identificador", 120));
             event(j, "envio declarado", c.workspace.setting("author"),
                   "rodada " + std::to_string(rounds.items().size()));
             write(c, id, j, before, "envio declarado");
             return said(id + ": a rodada " + std::to_string(rounds.items().size()) + " consta como enviada em " +
                         day_of(when).br() + ", como declarado.");
         }},
        {"scriptorium submissao estado",
         "",
         "<id> <estado>",
         "Muda o estado: em-avaliacao, revisao-pedida, aceita, rejeitada ou retirada",
         {{"motivo", "", "<texto>", "o que levou à mudança"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c), id = a.word(0), state = text::slug(a.word(1));
             if (std::find(kStates.begin(), kStates.end(), state) == kStates.end() || state == "preparada" ||
                 state == "enviada")
                 throw Error("Estado: em-avaliacao, revisao-pedida, aceita, rejeitada ou retirada.");
             files::Loaded before;
             Json j = read(root, id, &before);
             j.set("estado", state);
             event(j, "estado " + state, c.workspace.setting("author"), a.get("motivo"));
             write(c, id, j, before, state);
             return said(id + ": " + state + ".");
         }},
        {"scriptorium submissao parecer",
         "",
         "<id> <arquivo>",
         "Guarda o parecer recebido, congelado, ligado à rodada atual",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return letter(c, a, "parecer"); }},
        {"scriptorium submissao resposta",
         "",
         "<id> <arquivo>",
         "Guarda a carta de resposta ao parecer, congelada, ligada à rodada atual",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return letter(c, a, "resposta"); }},
        {"scriptorium submissao rodada",
         "",
         "<id>",
         "Prepara uma nova rodada com as exportações de agora; as anteriores ficam como estavam",
         {{"arquivos", "", "<pdf,docx>", "formatos da exportação que entram"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c), id = a.word(0);
             files::Loaded before;
             Json j = read(root, id, &before);
             Json rounds = *j.find("rodadas");
             const int n = int(rounds.items().size()) + 1;
             rounds.push(round_of(c, id, n, j.str("obra"), a.get("arquivos")));
             j.set("rodadas", std::move(rounds)).set("estado", "preparada");
             event(j, "rodada " + std::to_string(n) + " preparada", c.workspace.setting("author"));
             write(c, id, j, before, "rodada " + std::to_string(n), {folder_of(id) + "/rodada-" + std::to_string(n)});
             return said("Rodada " + std::to_string(n) + " de " + id +
                         " congelada; as anteriores continuam idênticas. Nada foi enviado.");
         }},
        {"scriptorium submissoes",
         "",
         "",
         "Lista as submissões do projeto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             const std::string root = root_of(c);
             Result r;
             r.heads = {"Id", "Destino", "Obra", "Estado", "Rodadas", "Identificador"};
             const std::string folder = files::safe(root, std::string(kFolder));
             std::vector<files::Entry> all =
                 files::is_directory(folder) ? files::list(folder) : std::vector<files::Entry>{};
             std::sort(all.begin(), all.end(),
                       [](const files::Entry& x, const files::Entry& y) { return x.name < y.name; });
             for (const files::Entry& e : all) {
                 if (!e.directory || e.link) continue;
                 try {
                     const Json j = read(root, e.name);
                     r.rows.push_back({e.name, j.str("destino"), j.str("obra"), j.str("estado"),
                                       std::to_string(j.find("rodadas")->items().size()), j.str("identificador")});
                 } catch (const std::exception& x) {
                     r.rows.push_back({e.name, "", "", "ilegível", "", ""});
                 }
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhuma submissão.";
             }
             return r;
         }},
        {"scriptorium submissao mostra",
         "",
         "<id>",
         "O histórico da submissão: rodadas, envios declarados, pareceres e respostas",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const Json j = read(root_of(c), a.word(0));
             Result r;
             r.heads = {"Data", "Evento", "Por", "Detalhe"};
             for (const Json& e : j.find("historico")->items()) {
                 const std::string when = e.str("data");
                 r.rows.push_back({when.size() >= 10 ? day_of(when.substr(0, 10)).br() : when, e.str("evento"),
                                   e.str("por"), e.str("detalhe")});
             }
             r.json = j;
             r.message = j.str("destino") + ", " + j.str("estado") + ".";
             return r;
         }},
        {"scriptorium submissao verifica",
         "",
         "<id>",
         "Confere cada arquivo congelado e cada carta com a sua impressão digital",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c), id = a.word(0);
             const Json j = read(root, id);
             Result r;
             r.heads = {"Arquivo", "Situação"};
             int bad = 0;
             const auto check = [&](const std::string& rel, const std::string& sha) {
                 const files::Loaded l = files::load(files::safe(root, rel), 512u << 20);
                 const std::string state = !l.ok() ? "falta" : sha256(l.bytes) == sha ? "íntegro" : "alterado";
                 bad += state != "íntegro";
                 r.rows.push_back({rel, state});
             };
             for (const Json& round : j.find("rodadas")->items())
                 for (const Json& f : round.find("arquivos")->items())
                     check(folder_of(id) + "/rodada-" + std::to_string(round.num("n")) + "/" + f.str("nome"),
                           f.str("sha256"));
             for (const Json& x : j.find("correspondencia")->items()) check(x.str("arquivo"), x.str("sha256"));
             r.status = bad ? 1 : 0;
             r.findings = bad != 0;
             r.message = bad ? text::count(bad, "arquivo não confere", "arquivos não conferem") + "."
                             : "Tudo confere com o registro.";
             return r;
         }},
    };
}

}  // namespace studium::submissoes
