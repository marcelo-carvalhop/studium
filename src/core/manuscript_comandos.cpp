// The commands of the works of a project: scriptorium composicao, obra, secao, exportar-manuscrito and their kin.
#include "core/manuscript_interno.hpp"
#include "core/alteracao.hpp"
#include "core/markup.hpp"
#include "core/edicoes.hpp"
#include "core/exemplaria.hpp"
#include "core/scriptorium.hpp"
#include "core/bibliotheca.hpp"
#include "core/catalog.hpp"
#include "core/notae.hpp"
#include "core/promocao.hpp"
#include "core/genres.hpp"
#include "core/origem.hpp"
#include "core/perfis.hpp"
#include "core/agenda.hpp"
#include "base/files.hpp"
#include "base/sha256.hpp"
#include "base/transaction.hpp"
#include "core/espaco.hpp"
#include "base/text.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <unistd.h>

namespace studium::scriptorium {

using namespace works;

namespace {

// scriptorium compoe, and the words that say its actions (scriptorium composicao inclui, sobe, ...): a change
// of the order, the level or the presence of a call, never of a text.
Result compose(Context& c, const Arguments& a) {
    auto current = work(c.workspace, c.need_project(), chosen(c, a));
    if (!current.problems.empty()) throw Error("Corrija as chamadas inválidas no arquivo da composição.");
    auto& v = current.sections;
    auto it = std::find_if(v.begin(), v.end(), [&](auto& s) { return matches(s, a.word(0)); });
    if (it == v.end()) throw Error("Arquivo não encontrado.");
    auto action = a.get("acao");
    identify(current);
    if (a.has("pai") && action != "incluir" && action != "mover") throw Error("--pai exige incluir ou mover.");
    if (a.has("pai") && a.has("raiz")) throw Error("Escolha --pai ou --raiz.");
    if (action == "mover" && !a.has("pai") && !a.has("raiz"))
        throw Error("Indique --pai ou --raiz para mover a chamada.");
    if (a.has("subarvore") && action != "incluir" && action != "excluir")
        throw Error("--subarvore exige incluir ou excluir.");
    if (action == "incluir") {
        if (it->missing) throw Error("Arquivo ausente.");
        if (it->included && a.has("pai")) throw Error("Chamada já incluída. Use --acao mover.");
        if (!it->included) {
            auto s = *it;
            s.included = true;
            std::vector<Section> branch;
            if (a.has("subarvore")) {
                std::map<std::string, std::vector<const Section*>> children;
                for (const auto& row : v)
                    if (!row.included && !row.parent_id.empty()) children[row.parent_id].push_back(&row);
                const auto collect = [&](auto&& self, const Section& parent, int depth) -> void {
                    if (depth > 6) throw Error("Subárvore retirada ultrapassa seis níveis.");
                    const auto found = children.find(parent.id);
                    if (found == children.end()) return;
                    for (const Section* child : found->second) {
                        if (child->missing) throw Error("Arquivo ausente: " + child->path);
                        auto restored = *child;
                        restored.included = true;
                        restored.level = depth;
                        restored.parent_id.clear();
                        branch.push_back(std::move(restored));
                        self(self, *child, depth + 1);
                    }
                };
                collect(collect, s, 1);
            }
            std::set<std::string> restoring{s.id};
            for (const auto& child : branch) restoring.insert(child.id);
            // An unregistered candidate may have no ID; only remove its own row.
            if (s.id.empty())
                v.erase(it);
            else
                std::erase_if(v, [&](const Section& row) { return restoring.count(row.id) != 0; });
            const auto end = std::find_if(v.begin(), v.end(), [](auto& x) { return !x.included; });
            auto at = end;
            if (a.has("pai") || (!s.parent_id.empty() && !a.has("raiz"))) {
                const auto parent_key = a.get("pai", s.parent_id);
                const auto parent = std::find_if(v.begin(), end, [&](const auto& x) { return matches(x, parent_key); });
                if (parent == end)
                    throw Error("Chamada pai não incluída: " + parent_key + ". Reinclua-a ou use --raiz.");
                s.level = parent->level + 1;
                at = std::find_if(parent + 1, end, [&](const auto& x) { return x.level <= parent->level; });
            } else {
                s.level = 1;
                at = std::find_if(v.begin(), end, [&](auto& x) { return x.level == 1 && rank_of(x) > rank_of(s); });
            }
            s.parent_id.clear();
            for (auto& child : branch) child.level += s.level;
            branch.insert(branch.begin(), std::move(s));
            v.insert(at, std::make_move_iterator(branch.begin()), std::make_move_iterator(branch.end()));
        }
    } else if (action == "excluir" || action == "subir" || action == "descer" || action == "promover" ||
               action == "rebaixar" || action == "mover") {
        if (!it->included && action == "excluir" && a.has("subarvore"))
            return [] {
                Result r;
                r.message = "Chamada já retirada.";
                return r;
            }();
        if (!it->included) throw Error("Inclua o arquivo primeiro.");
        const auto n = std::find_if(v.begin(), v.end(), [](const auto& x) { return !x.included; });
        const auto last = std::find_if(it + 1, n, [&](const auto& x) { return x.level <= it->level; });
        if (action == "excluir") {
            if (last != it + 1 && !a.has("subarvore"))
                throw Error("A chamada possui subseções. Use --subarvore para retirar o conjunto.");
            std::vector<Section> removed;
            for (auto node = it; node != last; ++node) {
                Section row = *node;
                row.included = false;
                if (row.level > 1) {
                    auto parent = node;
                    do {
                        --parent;
                    } while (parent != v.begin() && parent->level >= row.level);
                    row.parent_id = parent->id;
                }
                removed.push_back(std::move(row));
            }
            v.erase(it, last);
            v.insert(v.end(), std::make_move_iterator(removed.begin()), std::make_move_iterator(removed.end()));
        } else if (action == "mover") {
            std::vector<Section> branch(it, last);
            if (a.has("pai") &&
                std::any_of(branch.begin(), branch.end(), [&](const auto& row) { return matches(row, a.get("pai")); }))
                throw Error("A chamada não pode ser movida para dentro da própria subárvore.");
            v.erase(it, last);
            const auto end = std::find_if(v.begin(), v.end(), [](const auto& x) { return !x.included; });
            int level = 1;
            auto at = end;
            if (a.has("pai")) {
                const auto parent =
                    std::find_if(v.begin(), end, [&](const auto& x) { return matches(x, a.get("pai")); });
                if (parent == end) throw Error("Chamada pai não incluída.");
                level = parent->level + 1;
                at = std::find_if(parent + 1, end, [&](const auto& x) { return x.level <= parent->level; });
            } else {
                at = std::find_if(v.begin(), end,
                                  [&](const auto& x) { return x.level == 1 && rank_of(x) > rank_of(branch.front()); });
            }
            const int delta = level - branch.front().level;
            for (auto& node : branch) node.level += delta;
            v.insert(at, std::make_move_iterator(branch.begin()), std::make_move_iterator(branch.end()));
        } else if (action == "subir") {
            auto previous = it;
            if (previous != v.begin()) {
                --previous;
                while (previous != v.begin() && previous->level > it->level) --previous;
            }
            if (previous != it && previous->level == it->level) std::rotate(previous, it, last);
        } else if (action == "descer") {
            if (last != n && last->level == it->level) {
                const auto next = std::find_if(last + 1, n, [&](const auto& x) { return x.level <= it->level; });
                std::rotate(it, last, next);
            }
        } else if (action == "rebaixar") {
            auto previous = it;
            if (previous != v.begin()) {
                --previous;
                while (previous != v.begin() && previous->level > it->level) --previous;
            }
            if (previous == it || previous->level != it->level)
                throw Error("Rebaixar exige uma chamada irmã anterior.");
            for (auto child = it; child != last; ++child) ++child->level;
        } else {
            if (it->level == 1) throw Error("A chamada já está na raiz.");
            // Move after all remaining siblings of the old parent, so their own parent does not change.
            const int original = it->level;
            const auto after_parent = std::find_if(last, n, [&](const auto& x) { return x.level < original; });
            for (auto child = it; child != last; ++child) --child->level;
            std::rotate(it, last, after_parent);
        }
    } else
        throw Error("Ação inválida.");
    save_work(c, current, "Scriptorium: composição final", action == "excluir");
    // Where the call is now, in the numbers of the tree: what the person looks for after a change.
    const auto now = std::find_if(v.begin(), v.end(), [&](const Section& s) { return matches(s, a.word(0)); });
    if (now == v.end()) return changed("Composição atualizada.");
    if (!now->included)
        return changed("Fora da obra: " + now->display_title() +
                       ". O texto continua no Scriptorium; i o põe de volta.");
    const auto numbers = call_numbers(current);
    const auto number = numbers.find(now->path);
    return changed((action == "incluir" ? "Na obra, em " : now->display_title() + " em ") +
                   (number == numbers.end() ? std::string("?") : number->second) +
                   (action == "incluir" ? ": " + now->display_title() : std::string()) + ".");
}

// An action of scriptorium compoe said as a word of its own: scriptorium composicao inclui <texto>.
Command compose_word(std::string_view name, std::string_view action, std::string_view arguments, std::string_view help,
                     std::vector<Option> options) {
    return {name, "", arguments, help, std::move(options), Scope::Everywhere, [action](Context& c, const Arguments& a) {
                Arguments with = a;
                with.options["acao"] = std::string(action);
                return compose(c, with);
            }};
}

// A text as the composition reads it from its file: its title, form, state and where its body starts.
Section text_section(const Workspace& w, const std::string& p, const std::string& path) {
    const auto h = genres::read_header(files::read(safe(w, p, path)));
    Section s{path, h.title.empty() ? files::stem(path) : h.title, false, false};
    s.genre = std::string(genres::genre_of(h).key);
    s.state = std::string(genres::state_key(genres::state_of(h)));
    s.title_line = h.title_line;
    s.body_line = h.body_line;
    return s;
}

// Writes the composition of a work changed in memory, after the files that `created` names; when it cannot be
// written, those files go away, and nothing is left half done.
void write_with(Context& c, Work& wk, const std::vector<std::string>& created, std::string why) {
    std::vector<std::string> paths = created;
    try {
        const PreparedWork prepared = prepare_work(c, wk);
        files::make_directories(files::parent(prepared.path));
        files::replace(prepared.path, prepared.bytes, prepared.before);
    } catch (...) {
        for (const std::string& path : created) files::remove_file(safe(c.workspace, c.project, path));
        throw;
    }
    paths.push_back(wk.file);
    record_change(c, why, paths);
}

// scriptorium composicao introducao: a group (a part or a chapter with no file of its own) receives a text, in
// Scriptorium/<id>.org, which takes its place with the same call, level and calls under it. What is written there
// comes before them: the short text that opens a chapter whose sections are texts of their own.
Result introduce(Context& c, const Arguments& a) {
    c.project = c.need_project();
    auto wk = work(c.workspace, c.project, chosen(c, a));
    if (!wk.problems.empty()) throw Error("Corrija as chamadas inválidas no arquivo da composição.");
    identify(wk);
    auto& v = wk.sections;
    const auto group = std::find_if(v.begin(), v.end(), [&](const Section& s) { return matches(s, a.word(0)); });
    if (group == v.end()) throw Error("Chamada não encontrada: " + a.word(0) + ".");
    if (!group_path(group->path))
        throw Error(group->display_title() + " já é um texto: o que se escreve nele vem antes do que está abaixo.");
    if (!group->included)
        throw Error("Reinclua o grupo antes: scriptorium composicao inclui " + group->path + " --subarvore");
    const std::string title = group->display_title();
    const std::string path = section_path(title, a.get("id", group->path.substr(kGroup.size())));
    if (!manuscript_path(path)) throw Error("Identificador inválido: " + path + ".");
    if (files::exists(safe(c.workspace, c.project, path)))
        throw Error("Já existe " + path + ". Escolha outro nome com --id.");
    files::write_new(safe(c.workspace, c.project, path), "#+TITLE: " + title + "\n\n");
    Section text;
    try {
        text = text_section(c.workspace, c.project, path);
    } catch (...) {
        files::remove_file(safe(c.workspace, c.project, path));
        throw;
    }
    text.included = true;
    text.id = group->id;
    text.level = group->level;
    text.composition_line = group->composition_line;
    // A text has the roles of a chapter or a section; a part or a subsection is said by its level.
    text.role = group->role == "capitulo" || group->role == "secao" ? group->role : std::string();
    *group = std::move(text);
    write_with(c, wk, {path}, "Scriptorium: texto do grupo " + title);
    Result r = changed("Introdução de " + title + ": " + path + ", antes das seções.");
    if (a.has("abrir")) r.edit = safe(c.workspace, c.project, path);
    return r;
}

// What a work of a kind starts with: the elements the Studium makes and the texts that open, begin and close the
// body, in the order of NBR 14724 (NBR 6022 for an article). What the work already has stays as it is.
struct Part {
    std::string_view key, title;
    bool text;
};
std::vector<Part> skeleton_of(std::string_view kind) {
    const Part capa{"capa", "Capa", false}, rosto{"folha-de-rosto", "Folha de rosto", false},
        resumo{"resumo", "Resumo", true}, sumario{"sumario", "Sumário", false},
        introducao{"introducao", "Introdução", true}, conclusao{"conclusao", "Conclusão", true},
        referencias{"referencias", "Referências", false};
    if (kind == "tcc" || kind == "monografia" || kind == "dissertacao" || kind == "tese" || kind == "relatorio")
        return {capa, rosto, resumo, sumario, introducao, conclusao, referencias};
    if (kind == "artigo") return {resumo, introducao, conclusao, referencias};
    if (kind == "livro") return {sumario, introducao, conclusao, referencias};
    if (kind == "capitulo") return {introducao, conclusao, referencias};
    return {};
}

Result skeleton(Context& c, const Arguments& a) {
    c.project = c.need_project();
    auto wk = work(c.workspace, c.project, chosen(c, a));
    if (!wk.problems.empty()) throw Error("Corrija as chamadas inválidas no arquivo da composição.");
    const std::vector<Part> parts = skeleton_of(wk.kind);
    if (parts.empty())
        throw Error("O esqueleto vem do tipo da obra: K, ou scriptorium composicao tipo <tipo> (tcc, monografia, "
                    "dissertacao, tese, artigo, livro, relatorio, capitulo).");
    identify(wk);
    auto& v = wk.sections;
    const auto end = [&] { return std::find_if(v.begin(), v.end(), [](const Section& s) { return !s.included; }); };
    const auto names = [](const Section& s, const Part& part) {
        return s.editorial_role() == part.key || text::plain(s.display_title()) == text::plain(part.title) ||
               s.path == "Scriptorium/" + std::string(part.key) + ".org";
    };
    std::vector<std::string> created, placed, kept;
    for (const Part& part : parts) {
        const std::string element = std::string(kElement) + std::string(part.key);
        const auto is = [&](const Section& s) {
            if (!part.text) return s.path == element;
            return !element_path(s.path) && !group_path(s.path) && !s.missing && names(s, part);
        };
        if (std::any_of(v.begin(), end(), is)) continue;
        Section s;
        if (const auto out = std::find_if(end(), v.end(), is); out != v.end()) {  // retired, or a text outside
            s = *out;
            v.erase(out);
        } else if (!part.text) {
            s = element_section(*genres::element(part.key), true);
        } else {
            const std::string path = "Scriptorium/" + std::string(part.key) + ".org";
            if (files::exists(safe(c.workspace, c.project, path))) {
                kept.push_back(path);  // a file of that name, in the work as something else: the person's call
                continue;
            }
            files::write_new(safe(c.workspace, c.project, path), "#+TITLE: " + std::string(part.title) + "\n\n");
            created.push_back(path);
            s = text_section(c.workspace, c.project, path);
        }
        if (part.text) s.role = std::string(part.key);
        s.included = true;
        s.level = 1;
        s.parent_id.clear();
        // Where its kind belongs; the introduction opens the body, before the texts already in it.
        const int rank = rank_of(s);
        const auto at = std::find_if(v.begin(), end(), [&](const Section& x) {
            return x.level == 1 && (part.key == "introducao" ? rank_of(x) >= rank : rank_of(x) > rank);
        });
        v.insert(at, std::move(s));
        placed.emplace_back(part.title);
    }
    const WorkKind* kind = find_work_kind(wk.kind);
    const std::string of = kind ? text::fold(kind->label) : wk.kind;
    if (placed.empty()) {
        Result r;
        r.message =
            "A obra já tem o esqueleto de " + of + (kept.empty() ? "" : "; " + kept.front() + " fica como está") + ".";
        return r;
    }
    write_with(c, wk, created, "Scriptorium: esqueleto da obra");
    Result r = changed("Esqueleto de " + of + ": " + text::join(placed, ", ") +
                       (created.empty() ? "" : "; " + text::count(created.size(), "texto novo", "textos novos")) +
                       (kept.empty() ? "" : "; " + kept.front() + " já existe e fica como está") + ".");
    r.json = Json::object();
    Json made = Json::array(), in = Json::array();
    for (const std::string& path : created) made.push(path);
    for (const std::string& title : placed) in.push(title);
    r.json.set("criados", made).set("incluidos", in);
    return r;
}

}  // namespace

std::string compose_new(Context& c, std::string_view slug, const std::string& path, std::string_view after) {
    Arguments which;
    which.options["obra"] = std::string(slug);
    auto wk = work(c.workspace, c.need_project(), chosen(c, which));
    if (!wk.problems.empty()) throw Error("Corrija as chamadas inválidas no arquivo da composição.");
    identify(wk);
    auto& v = wk.sections;
    const auto found = std::find_if(v.begin(), v.end(), [&](const Section& s) { return s.path == path; });
    if (found == v.end()) throw Error("Texto não encontrado: " + path + ".");
    Section s = *found;
    v.erase(found);
    s.included = true;
    s.parent_id.clear();
    const auto end = std::find_if(v.begin(), v.end(), [](const Section& x) { return !x.included; });
    auto at = end;
    if (!after.empty()) {
        const auto call = std::find_if(v.begin(), end, [&](const Section& x) { return matches(x, after); });
        if (call == end) throw Error("Chamada não encontrada na obra: " + std::string(after) + ".");
        s.level = call->level;
        at = std::find_if(call + 1, end, [&](const Section& x) { return x.level <= call->level; });
    } else {
        s.level = 1;
        at = std::find_if(v.begin(), end, [&](const Section& x) { return x.level == 1 && rank_of(x) > rank_of(s); });
    }
    v.insert(at, std::move(s));
    const PreparedWork prepared = prepare_work(c, wk);
    files::make_directories(files::parent(prepared.path));
    files::replace(prepared.path, prepared.bytes, prepared.before);
    return wk.file;
}

std::vector<Command> manuscript_commands() {
    return {
        {"scriptorium composicao ficha",
         "",
         "",
         "Consulta ou altera a ficha editorial da obra",
         {{"idioma", "", "<código>", "idioma da obra; vazio usa o perfil/conversor"},
          {"resumo", "", "<texto>", "resumo publicável em texto simples; vazio retira"},
          {"palavras-chave", "", "<texto>", "palavras-chave separadas por ponto e vírgula"},
          {"objetivo", "", "<texto>", "objetivo editorial privado"},
          {"perfil", "", "<id>", "perfil local de formatação; vazio retira"},
          {"exemplar", "", "<id/versao/adaptador>", "modelo LaTeX local; vazio retira"},
          {"prazo", "", "<id>", "ID persistente de tarefa/marco da Agenda; vazio desvincula"},
          {"meta", "", "<n>", "meta de palavras do manuscrito; 0 ou vazio retira"},
          {"revisao", "", "<sha256>", "conferência da composição antes de gravar"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             auto& e = wk.editorial;
             const auto before = e;
             if (a.has("revisao") && a.get("revisao") != sha256(wk.composition_bytes))
                 throw Error("A composição mudou desde a abertura da ficha. Reabra e confira.");
             if (a.has("idioma")) e.language = text::trim(a.get("idioma"));
             if (a.has("resumo")) e.abstract = editorial_text(a.get("resumo"), "Resumo", 4000);
             if (a.has("palavras-chave")) e.keywords = editorial_text(a.get("palavras-chave"), "Palavras-chave", 600);
             if (a.has("objetivo")) e.objective = editorial_text(a.get("objetivo"), "Objetivo", 1000);
             if (a.has("perfil")) {
                 const auto profile = text::trim(a.get("perfil"));
                 e.profile = profile.empty() ? "" : perfis::profile(c.workspace, profile).id;
             }
             if (a.has("exemplar")) {
                 e.exemplar = text::trim(a.get("exemplar"));
                 if (!e.exemplar.empty()) exemplaria::choice(c.workspace, e.exemplar);
             }
             if (a.has("prazo")) {
                 e.deadline_id = text::trim(a.get("prazo"));
                 if (!e.deadline_id.empty() && e.deadline_id != before.deadline_id &&
                     !editorial_deadline(c.workspace, p, e.deadline_id))
                     throw Error("Prazo: informe o ID completo de uma tarefa ou marco não recorrente da Agenda.");
             }
             if (a.has("meta")) {
                 const auto goal = text::trim(a.get("meta"));
                 e.word_goal = goal.empty() ? 0 : integer(goal, -1);
             }
             validate_editorial(e);
             if (e != before) {
                 if (abstract_collision(wk))
                     throw Error("Já há um resumo incluído com o mesmo papel; use somente uma das fontes.");
                 save_work(c, wk, "Scriptorium: ficha editorial");
                 return changed("Ficha editorial gravada.");
             }
             const auto deadline = editorial_deadline(c.workspace, p, e.deadline_id);
             const auto m = compile(c.workspace, p, work_address(wk.slug));
             Result r;
             r.heads = {"Campo", "Valor"};
             r.rows = {{"Obra", wk.title},
                       {"Idioma", e.language},
                       {"Resumo", e.abstract},
                       {"Palavras-chave", e.keywords},
                       {"Objetivo editorial", e.objective},
                       {"Perfil", e.profile},
                       {"Exemplar", e.exemplar},
                       {"Prazo", deadline                ? deadline->date.br() + " · " + deadline->title
                                 : e.deadline_id.empty() ? ""
                                                         : "vínculo inválido"},
                       {"ID do prazo", e.deadline_id},
                       {"Palavras", std::to_string(m.words)},
                       {"Meta de palavras", e.word_goal ? std::to_string(e.word_goal) : ""}};
             for (const auto& [author, affiliation] : e.affiliations)
                 r.rows.push_back({"Afiliação: " + author, affiliation});
             r.json = Json::object()
                          .set("obra", wk.slug)
                          .set("titulo", wk.title)
                          .set("ficha", editorial_json(e))
                          .set("palavras", m.words)
                          .set("prazo", deadline ? deadline->date.iso() : "")
                          .set("prazo_valido", e.deadline_id.empty() || deadline.has_value());
             return r;
         }},
        {"scriptorium composicao afiliacao",
         "",
         "<autor>",
         "Define ou retira uma afiliação pública de um autor da obra",
         {{"valor", "", "<texto>", "afiliação pública; pode conter várias instituições"},
          {"retirar", "", "", "retira a afiliação, não o autor"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             const auto name = single_line(a.rest(), "Autor");
             if (a.has("valor") == a.has("retirar")) throw UsageError("Informe --valor ou --retirar.");
             if (a.has("retirar")) {
                 if (!wk.editorial.affiliations.erase(name)) {
                     Result r;
                     r.message = "Nenhuma afiliação registrada para este autor.";
                     return r;
                 }
             } else {
                 if (std::find(wk.authors.begin(), wk.authors.end(), name) == wk.authors.end())
                     throw Error("Inclua o autor na obra antes de definir sua afiliação.");
                 const auto value = editorial_text(a.get("valor"), "Afiliação", 400);
                 if (value.empty()) throw Error("Informe a afiliação ou use --retirar.");
                 wk.editorial.affiliations[name] = value;
             }
             save_work(c, wk, "Scriptorium: afiliação editorial");
             return changed("Afiliação editorial atualizada.");
         }},
        {"scriptorium autoria lista",
         "",
         "",
         "Lista os autores da obra em ordem de publicação",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             Result r;
             r.heads = {"Ordem", "Autor"};
             r.json = Json::array();
             int n = 0;
             for (const auto& name : wk.authors) {
                 r.rows.push_back({std::to_string(++n), name});
                 r.json.push(Json::object().set("ordem", n).set("autor", name));
             }
             r.message = wk.authors_explicit ? "Autoria própria da obra." : "Autoria herdada do projeto.";
             return r;
         }},
        {"scriptorium autoria define",
         "",
         "<nome> ...",
         "Define a lista ordenada dos autores desta obra; não altera a origem",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             wk.authors.clear();
             for (const auto& name : a.words) wk.authors.push_back(single_line(name, "Autor"));
             wk.authors_explicit = true;
             if (const auto issue = author_problem(c.workspace, p, wk); !issue.empty()) throw Error(issue);
             save_work(c, wk, "Scriptorium: autoria editorial da obra");
             return changed(text::count(wk.authors.size(), "autor definido", "autores definidos") + ".");
         }},
        {"scriptorium autoria herda",
         "",
         "",
         "Volta a usar a autoria do projeto nesta obra",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             wk.authors_explicit = false;
             wk.authors = origem::names(origem::read(c.workspace, p));
             save_work(c, wk, "Scriptorium: restaurar herança de autoria");
             return changed("Autoria herdada do projeto.");
         }},
        {"scriptorium novas",
         "",
         "<título> ...",
         "Cria vários arquivos independentes de redação",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             std::set<std::string> used;
             std::vector<std::pair<std::string, std::string>> create;
             for (auto& t : a.words) {
                 auto title = single_line(t, "Título"), path = section_path(title, "");
                 if (!manuscript_path(path) || files::stem(path).empty() || !used.insert(path).second ||
                     files::exists(safe(c.workspace, p, path)))
                     throw Error("Identificador repetido ou inválido: " + path);
                 create.emplace_back(path, title);
             }
             if (create.empty()) throw Error("Informe títulos.");
             // The composition is written before the files exist, so they stay out of it.
             auto current = work(c.workspace, p);
             if (!current.written) save_work(c, current);
             std::vector<std::string> paths;
             for (auto& [path, title] : create) {
                 files::write_new(safe(c.workspace, p, path), "#+TITLE: " + title + "\n\n");
                 paths.push_back(path);
             }
             record_change(c, "Scriptorium: criar arquivos de redação", paths);
             return changed(text::count(paths.size(), "arquivo criado", "arquivos criados"));
         }},
        {"scriptorium compoe",
         "",
         "<arquivo>",
         "Altera a composição sem modificar os textos",
         {{"acao", "", "<ação>", "incluir, excluir, subir, descer, promover, rebaixar ou mover"},
          {"pai", "", "<id>", "chamada pai para incluir ou mover"},
          {"raiz", "", "", "reincluir na raiz, sem restaurar o pai anterior"},
          {"subarvore", "", "", "retirar ou reincluir também as chamadas descendentes"},
          kWorkOption},
         Scope::Everywhere,
         compose},
        compose_word("scriptorium composicao inclui", "incluir", "<texto>",
                     "Põe na obra um texto, ou uma chamada retirada; --pai a põe dentro de outra",
                     {{"pai", "", "<id>", "dentro desta chamada, no fim das que já estão nela"},
                      {"raiz", "", "", "na raiz, sem voltar ao pai de antes"},
                      {"subarvore", "", "", "com as chamadas que estavam abaixo dela"},
                      kWorkOption}),
        compose_word("scriptorium composicao exclui", "excluir", "<chamada>",
                     "Tira a chamada da obra; o texto fica no Scriptorium, e i a põe de volta",
                     {{"subarvore", "", "", "com as chamadas que estão abaixo dela"}, kWorkOption}),
        compose_word("scriptorium composicao sobe", "subir", "<chamada>",
                     "Sobe a chamada, com o que está abaixo dela, antes da irmã de cima", {kWorkOption}),
        compose_word("scriptorium composicao desce", "descer", "<chamada>",
                     "Desce a chamada, com o que está abaixo dela, depois da irmã de baixo", {kWorkOption}),
        compose_word("scriptorium composicao rebaixa", "rebaixar", "<chamada>",
                     "Põe a chamada dentro da irmã de cima: o capítulo vira seção dela, a seção vira subseção",
                     {kWorkOption}),
        compose_word(
            "scriptorium composicao promove", "promover", "<chamada>",
            "Tira a chamada de dentro da de cima, um nível acima: a subseção vira seção, a seção vira capítulo",
            {kWorkOption}),
        compose_word("scriptorium composicao move", "mover", "<chamada>",
                     "Leva a chamada, com o que está abaixo dela, para dentro de outra (--pai) ou para a raiz",
                     {{"pai", "", "<id>", "dentro desta chamada"}, {"raiz", "", "", "para a raiz"}, kWorkOption}),
        {"scriptorium composicao fragmentos",
         "",
         "<arquivo>",
         "Lista as âncoras CUSTOM_ID de um texto de redação",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto path = a.word(0);
             if (!manuscript_path(path) || path.find("::") != path.npos)
                 throw Error("Informe um texto Org do Scriptorium.");
             const auto loaded = files::load(safe(c.workspace, c.need_project(), path));
             if (!loaded.ok()) throw Error("Texto de origem indisponível: " + path);
             const auto& raw = loaded.bytes;
             Result r;
             r.heads = {"CUSTOM_ID", "Linha", "Título", "Situação"};
             r.json = Json::array();
             for (const auto& f : fragments(raw)) {
                 // Do not include the contents or title of a private/invalid anchor in the catalogue.
                 r.rows.push_back({f.id, std::to_string(f.line), f.problem.empty() ? f.title : "",
                                   f.problem.empty() ? "disponível" : f.problem});
                 r.json.push(Json::object()
                                 .set("id", f.id)
                                 .set("linha", f.line)
                                 .set("titulo", f.problem.empty() ? f.title : "")
                                 .set("problema", f.problem));
             }
             if (r.rows.empty())
                 r.message = "Nenhuma âncora. Defina CUSTOM_ID em uma gaveta de propriedades de um cabeçalho Org.";
             return r;
         }},
        {"scriptorium composicao fragmento",
         "",
         "<arquivo> <CUSTOM_ID>",
         "Inclui uma subárvore Org por âncora persistente",
         {kWorkOption,
          {"pai", "", "<id>", "chamada pai; raiz por padrão"},
          {"papel", "", "<papel>", "papel editorial do fragmento"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const auto path = a.word(0) + "::#" + a.word(1);
             if (a.words.size() != 2 || !fragment_address(path))
                 throw Error("Informe um texto Org e um CUSTOM_ID válido.");
             auto wk = work(c.workspace, p, chosen(c, a));
             auto s = anchored(c.workspace, p, path);
             if (s.missing) throw Error(s.source_problem);
             s.role = a.get("papel");
             if (!s.role.empty() && !editorial_role_allowed(genres::find(s.role)))
                 throw Error("Papel editorial inválido.");
             auto& v = wk.sections;
             if (std::any_of(v.begin(), v.end(), [&](const Section& row) { return row.path == path; }))
                 throw Error("Fragmento já registrado. Use scriptorium compoe para reincluir ou mover.");
             s.included = true;
             const auto end = std::find_if(v.begin(), v.end(), [](const Section& row) { return !row.included; });
             auto at = end;
             if (a.has("pai")) {
                 const auto parent =
                     std::find_if(v.begin(), end, [&](const Section& row) { return matches(row, a.get("pai")); });
                 if (parent == end) throw Error("Chamada pai não incluída.");
                 s.level = parent->level + 1;
                 at = std::find_if(parent + 1, end, [&](const Section& row) { return row.level <= parent->level; });
             } else
                 at = std::find_if(v.begin(), end,
                                   [&](const Section& row) { return row.level == 1 && rank_of(row) > rank_of(s); });
             v.insert(at, std::move(s));
             save_work(c, wk, "Scriptorium: incluir fragmento editorial");
             return changed("Fragmento incluído: " + path + ".");
         }},
        {"scriptorium composicao grupo",
         "",
         "<título>",
         "Cria um grupo editorial sem arquivo próprio, para organizar outras chamadas",
         {kWorkOption,
          {"id", "", "<identificador>", "identificador local do grupo; derivado do título por padrão"},
          {"papel", "", "<papel>", "parte, capitulo, secao (padrão) ou subsecao"},
          {"pai", "", "<id>", "chamada pai; raiz por padrão"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             const auto title = single_line(a.rest(), "Título do grupo");
             const auto slug = a.get("id", text::slug(title));
             const auto path = std::string(kGroup) + slug;
             if (!valid_group_path(path)) throw Error("Identificador do grupo inválido (até 64 caracteres).");
             const auto role = a.get("papel", "secao");
             if (!group_role(role)) throw Error("Papel de grupo: parte, capitulo, secao ou subsecao.");
             auto& v = wk.sections;
             if (std::any_of(v.begin(), v.end(), [&](const Section& s) { return s.path == path; }))
                 throw Error("Grupo já registrado: " + path + ". Reinclua a chamada se estiver retirada.");
             auto group = group_section(path, title, role, true);
             const auto end = std::find_if(v.begin(), v.end(), [](const Section& s) { return !s.included; });
             auto at = end;
             if (a.has("pai")) {
                 const auto parent =
                     std::find_if(v.begin(), end, [&](const Section& s) { return matches(s, a.get("pai")); });
                 if (parent == end) throw Error("Chamada pai não incluída.");
                 group.level = parent->level + 1;
                 at = std::find_if(parent + 1, end, [&](const Section& s) { return s.level <= parent->level; });
             } else
                 at = std::find_if(v.begin(), end,
                                   [&](const Section& s) { return s.level == 1 && rank_of(s) > rank_of(group); });
             v.insert(at, std::move(group));
             save_work(c, wk, "Scriptorium: criar grupo editorial");
             return changed("Grupo editorial criado: " + path + ".");
         }},
        {"scriptorium composicao introducao",
         "scriptorium composição introdução",
         "<grupo>",
         "Dá a um grupo um texto de introdução, que vem antes das seções; o grupo vira esse texto",
         {kWorkOption,
          {"id", "", "<identificador>", "o nome do arquivo; o do grupo por padrão"},
          {"abrir", "", "", "abre o texto no editor"}},
         Scope::Everywhere,
         introduce},
        {"scriptorium composicao sumario",
         "",
         "<níveis>",
         "Define a profundidade do sumário desta obra (1 a 6); G inclui o elemento",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             const int n = integer(a.word(0));
             if (n < 1 || n > 6 || std::to_string(n) != a.word(0))
                 throw Error("Profundidade do sumário: inteiro de 1 a 6.");
             wk.toc_depth = n;
             save_work(c, wk, "Scriptorium: profundidade do sumário");
             return changed("Sumário: " + text::count(n, "nível", "níveis") + ".");
         }},
        {"scriptorium composicao elemento",
         "",
         "<elemento>",
         "Põe na obra um elemento que o Studium gera na exportação: capa, folha-de-rosto, sumario, lista-figuras, "
         "lista-tabelas, lista-siglas, referencias, glossario ou indice",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const genres::Genre* g = genres::element(text::slug(a.word(0)));
             if (!g) {
                 std::vector<std::string> keys;
                 for (const genres::Genre& e : genres::elements()) keys.emplace_back(e.key);
                 throw Error("Elemento: " + text::join(keys, ", ") + ".");
             }
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             auto& v = current.sections;
             const std::string path = std::string(kElement) + std::string(g->key);
             if (std::any_of(v.begin(), v.end(), [&](const Section& s) { return s.path == path && s.included; }))
                 return changed(std::string(g->label) + " já está na obra; u e b a movem.");
             // Where its kind belongs, as a text is included: before the first that comes after it.
             Section element = element_section(*g, true);
             if (const auto old = std::find_if(v.begin(), v.end(), [&](const Section& s) { return s.path == path; });
                 old != v.end()) {
                 element.id = old->id;
                 v.erase(old);
             }
             const auto end = std::find_if(v.begin(), v.end(), [](const Section& x) { return !x.included; });
             const auto at = std::find_if(
                 v.begin(), end, [&](const Section& x) { return x.level == 1 && rank_of(x) > rank_of(element); });
             v.insert(at, element);
             save_work(c, current, "Scriptorium: " + text::fold(g->label) + " na obra");
             return changed(std::string(g->label) +
                            " na obra; o Studium o faz na exportação. u e b o movem, r o retira.");
         }},
        {"scriptorium composicao esqueleto",
         "",
         "",
         "Põe na obra o que o seu tipo pede para começar: capa, resumo, sumário, introdução, conclusão, referências",
         {kWorkOption},
         Scope::Everywhere,
         skeleton},
        {"scriptorium composicao grava",
         "",
         "",
         "Regrava o arquivo único com as chamadas dos textos incluídos",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             if (current.written && current.current) return changed("Chamadas já atualizadas: " + current.file);
             save_work(c, current);
             return changed("Arquivo único gravado: " + current.file);
         }},
        {"scriptorium composicao intitula",
         "",
         "<título>",
         "Dá título à obra da composição final",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             current.title = single_line(a.rest(), "Título da obra");
             save_work(c, current, "Scriptorium: título da obra");
             return changed("Título da obra: " + current.title);
         }},
        {"scriptorium composicao migra",
         "",
         "",
         "Adota metadados legados e identifica chamadas; --todas planeja a migração do projeto",
         {kWorkOption,
          {"todas", "", "", "planeja todas as obras do projeto"},
          {"confirmar", "", "", "aplica o plano de migração em uma transação"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const auto project = c.workspace.project(p);
             if (!a.has("todas")) {
                 auto wk = work(c.workspace, p, chosen(c, a));
                 adopt_legacy(wk, project);
                 save_work(c, wk, "Scriptorium: adoção explícita de metadados legados");
                 return changed("Tipo, norma e identificadores da obra registrados; o projeto permanece intacto.");
             }
             if (a.has("obra")) throw Error("Escolha --obra ou --todas, não ambos.");
             std::vector<PreparedWork> prepared;
             std::vector<std::string> paths;
             Result result;
             result.heads = {"Obra", "Tipo", "Norma", "Ação"};
             result.json = Json::array();
             for (const auto& slug : work_slugs(c.workspace, p)) {
                 auto wk = work(c.workspace, p, slug);
                 adopt_legacy(wk, project);
                 auto next = prepare_work(c, wk);
                 const bool change = !next.before.ok() || next.before.bytes != next.bytes;
                 // Results are returned only after commit; a thrown transaction never reports "migrada".
                 const bool apply = change && a.has("confirmar");
                 result.rows.push_back({slug, wk.kind, wk.citation.empty() ? "nenhuma" : wk.citation,
                                        change ? (apply ? "migrada" : "migrar") : "inalterada"});
                 result.json.push(Json::object()
                                      .set("obra", slug)
                                      .set("tipo", wk.kind)
                                      .set("norma", wk.citation)
                                      .set("alterar", change)
                                      .set("aplicada", apply));
                 if (change) {
                     paths.push_back(wk.file);
                     prepared.push_back(std::move(next));
                 }
             }
             if (!a.has("confirmar")) {
                 result.message =
                     "Plano; nada gravado. Para aplicar: scriptorium composicao migra --todas --confirmar.";
                 return result;
             }
             if (!prepared.empty()) {
                 Transaction tx("Scriptorium: migrar todas as obras", p);
                 for (auto& next : prepared) {
                     files::make_directories(files::parent(next.path));
                     tx.write(next.path, std::move(next.bytes), next.before);
                 }
                 tx.commit();
                 record_change(c, "Scriptorium: migrar todas as obras", paths);
                 result.changed = true;
             }
             result.message = text::count(paths.size(), "obra migrada", "obras migradas") +
                              ". Os textos e o projeto permanecem intactos.";
             return result;
         }},
        {"scriptorium composicao papeis",
         "",
         "",
         "Lista os papéis editoriais permitidos nas chamadas de uma obra",
         {},
         Scope::Everywhere,
         [](Context&, const Arguments&) {
             Result r;
             r.heads = {"Papel", "Nome"};
             r.json = Json::array();
             for (const auto& g : genres::all())
                 if (editorial_role_allowed(&g)) {
                     r.rows.push_back({std::string(g.key), std::string(g.label)});
                     r.json.push(Json::object().set("id", std::string(g.key)).set("nome", std::string(g.label)));
                 }
             return r;
         }},
        {"scriptorium composicao papel",
         "",
         "<arquivo> <papel>",
         "Define o papel do texto nesta obra; herdar restaura o formato legado",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             auto it = std::find_if(wk.sections.begin(), wk.sections.end(), [&](const Section& s) {
                 return matches(s, a.word(0)) && s.included && !s.missing && !element_path(s.path);
             });
             if (it == wk.sections.end()) throw Error("Inclua um texto existente para definir seu papel.");
             const auto key = a.word(1);
             const auto* g = genres::find(key);
             if (group_path(it->path)) {
                 if (!group_role(key)) throw Error("Papel de grupo: parte, capitulo, secao ou subsecao.");
                 it->role = key;
                 save_work(c, wk, "Scriptorium: papel do grupo editorial");
                 return changed("Papel editorial gravado.");
             }
             if (key != "herdar" && !editorial_role_allowed(g))
                 throw Error("Papel editorial inválido; consulte scriptorium composicao papeis.");
             it->role = key == "herdar" ? "" : std::string(g->key);
             save_work(c, wk, "Scriptorium: papel editorial na obra");
             return changed("Papel editorial gravado.");
         }},
        {"scriptorium composicao titulo-texto",
         "",
         "<arquivo> <título>",
         "Define o título da chamada nesta obra, preservando o arquivo original",
         {kWorkOption, {"herdar", "", "", "usar novamente o título original"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto wk = work(c.workspace, c.need_project(), chosen(c, a));
             auto it = std::find_if(wk.sections.begin(), wk.sections.end(), [&](const Section& s) {
                 return matches(s, a.word(0)) && s.included && !s.missing && !element_path(s.path);
             });
             if (it == wk.sections.end()) throw Error("Inclua um texto existente para definir seu título.");
             if (group_path(it->path) && a.has("herdar")) throw Error("Grupo editorial não possui título de origem.");
             it->editorial_title = a.has("herdar") ? "" : single_line(a.rest(1), "Título editorial");
             save_work(c, wk, "Scriptorium: título editorial na obra");
             return changed("Título editorial gravado.");
         }},
        {"scriptorium composicao norma",
         "",
         "<estilo>",
         "Define o estilo CSL da obra; nenhuma remove o padrão; herdar recupera o legado",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             auto wk = work(c.workspace, p, chosen(c, a));
             const auto style = single_line(a.rest(), "Norma");
             wk.citation_explicit = style != "herdar";
             wk.citation = style == "herdar" ? c.workspace.project(p).citation : style == "nenhuma" ? "" : style;
             if (wk.citation_explicit && !wk.citation.empty()) {
                 bool valid = false;
                 for (const auto& [label, id] : bib::installed_styles(c.workspace.project_path(p)))
                     if (text::plain(label) == text::plain(style) || id == style) {
                         wk.citation = label;
                         valid = true;
                         break;
                     }
                 if (!valid) throw Error("Estilo CSL desconhecido; consulte os estilos da Bibliotheca.");
             }
             save_work(c, wk, "Scriptorium: norma editorial da obra");
             return changed("Norma editorial gravada.");
         }},
        {"scriptorium composicao audita",
         "",
         "",
         "Confere citações, transclusões, pendências, formatos, estados e chamadas da obra, linha a linha",
         {kWorkOption, {"rigor", "", "", "para submeter: pendências, notas não classificadas e chaves antigas param"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             Result r;
             r.heads = {"Nível", "Arquivo", "Detalhe", "Id"};
             r.json = Json::array();
             int critical = 0, warnings = 0, accepted = 0;
             for (auto& f : audit(c.workspace, p, work(c.workspace, p, chosen(c, a)), a.has("rigor"))) {
                 const std::string level = f.critical ? "crítico" : f.accepted ? "aceito" : "aviso";
                 (f.critical ? critical : f.accepted ? accepted : warnings)++;
                 r.rows.push_back({level, f.path + (f.line ? ":" + std::to_string(f.line) : ""),
                                   f.category + ": " + f.detail + (f.accepted ? " (" + f.reason + ")" : ""), f.id});
                 r.json.push(Json::object()
                                 .set("nivel", f.critical   ? "critico"
                                               : f.accepted ? "aceito"
                                                            : "aviso")
                                 .set("arquivo", f.path)
                                 .set("linha", f.line)
                                 .set("categoria", f.category)
                                 .set("detalhe", f.detail)
                                 .set("id", f.id)
                                 .set("motivo", f.reason));
             }
             r.status = critical ? 1 : 0;
             r.findings = critical || warnings;
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Composição sem pendências.";
             } else
                 r.message = text::tally({{critical, "crítico", "críticos"},
                                          {warnings, "aviso", "avisos"},
                                          {accepted, "aceito", "aceitos"}}) +
                             (critical ? ". Os críticos impedem a exportação." : ". Nada impede a exportação.") +
                             (a.has("rigor") ? "" : " Para submeter, confira também com --rigor.");
             return r;
         },
         {.summary = true}},
        {"scriptorium composicao aceita",
         "",
         "<id>",
         "Aceita um aviso da auditoria da obra, com o motivo; um crítico ou uma pendência não se aceita",
         {kWorkOption, {"motivo", "", "<texto>", "por que o aviso se justifica; obrigatório"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             const Work wk = work(c.workspace, p, chosen(c, a));
             const std::string reason = single_line(a.get("motivo"), "Motivo", 500);
             for (const Finding& f : audit(c.workspace, p, wk, false))
                 if (f.id == text::trim(a.word(0))) {
                     accept(c.workspace, p, wk, f, reason, c.workspace.setting("author"));
                     record_change(c, "Scriptorium: aviso aceito, " + f.category, {acceptances_file(wk)});
                     return changed("Aceito: " + f.category + ", " + f.detail + " O motivo fica em " +
                                    acceptances_file(wk) + ".");
                 }
             throw Error("Nenhum achado com esse id na auditoria: scriptorium composicao audita.");
         }},
        {"scriptorium composicao lista",
         "",
         "",
         "Lista arquivos e ordem do manuscrito",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.heads = {"Arquivo", "Papel", "Título", "Estado", "Inclusão"};
             r.json = Json::array();
             for (auto& s : work(c.workspace, c.need_project(), chosen(c, a)).sections) {
                 const genres::Genre* g = genres::find(s.editorial_role());
                 const auto state = genres::parse_state(s.state).value_or(genres::State::Draft);
                 r.rows.push_back({s.path, group_path(s.path) ? s.role : std::string(g ? g->brief : "texto"),
                                   s.display_title(),
                                   group_path(s.path) ? "estrutura" : std::string(genres::state_label(state)),
                                   s.included ? "sim" : "não"});
                 r.json.push(Json::object()
                                 .set("arquivo", group_path(s.path) ? "" : source_path(s.path))
                                 .set("fragmento", anchor_id(s.path))
                                 .set("linha", s.title_line)
                                 .set("problema", s.source_problem)
                                 .set("chave", s.path)
                                 .set("tipo_chamada", group_path(s.path)         ? "grupo"
                                                      : element_path(s.path)     ? "elemento"
                                                      : fragment_address(s.path) ? "fragmento"
                                                                                 : "texto")
                                 .set("id", s.id)
                                 .set("pai_anterior", s.parent_id)
                                 .set("registrada", !s.id.empty())
                                 .set("formato", s.genre)
                                 .set("titulo", s.title)
                                 .set("papel", s.editorial_role())
                                 .set("nivel", s.level)
                                 .set("titulo_editorial", s.display_title())
                                 .set("estado", s.state)
                                 .set("incluido", s.included)
                                 .set("ausente", s.missing));
             }
             return r;
         }},
        {"scriptorium composicao nova",
         "scriptorium obra nova",
         "<título>",
         "Cria outra obra com os mesmos textos: um artigo ao lado do livro",
         {{"tipo", "", "<tipo>", "texto, livro, artigo, capitulo, tcc, monografia, dissertacao, tese, relatorio"},
          {"de", "", "<obra>", "começa com as chamadas de outra obra"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string title = single_line(a.rest(), "Título da obra");
             std::string base = text::slug(title);
             if (base.size() > 48) base.resize(48);
             while (!base.empty() && base.back() == '-') base.pop_back();
             if (base.empty()) throw Error("Título: use ao menos uma letra ou número.");
             const auto all = work_slugs(c.workspace, p);
             std::string slug = base;
             for (int n = 2; std::find(all.begin(), all.end(), slug) != all.end() ||
                             files::exists(safe(c.workspace, p, work_file(slug))) ||
                             files::exists(safe(c.workspace, p, "Scriptorium/Estrutura/Retiradas/" + slug + ".org"));
                  ++n)
                 slug = base + "-" + std::to_string(n);
             const WorkKind* kind = find_work_kind(a.get("tipo", "texto"));
             if (!kind) throw Error("Tipo de obra desconhecido; consulte scriptorium composicoes.");
             Work fresh;
             if (a.has("de")) {
                 Arguments from = a;
                 from.options["obra"] = a.get("de");
                 fresh = work(c.workspace, p, chosen(c, from));
             } else {
                 fresh = work(c.workspace, p);
                 fresh.problems.clear();  // a new work is independent, not a rewrite of the main work
                 std::erase_if(fresh.sections, [](const Section& s) {
                     return s.missing || element_path(s.path) || group_path(s.path) || fragment_address(s.path);
                 });
                 fresh.schema = 2;
                 fresh.editorial = {};
                 fresh.toc_depth = 2;
                 for (Section& s : fresh.sections) {
                     s.id.clear();
                     s.parent_id.clear();
                     s.included = false;
                     s.level = 1;
                     s.role.clear();
                     s.editorial_title.clear();
                 }
             }
             fresh.slug = slug;
             fresh.editorial.deadline_id.clear();
             // A clone owns distinct IDs, including those of excluded calls and their saved parents.
             if (a.has("de")) {
                 std::map<std::string, std::string> remap;
                 for (auto& s : fresh.sections)
                     if (!s.id.empty()) {
                         const auto next = "ch-" + sha256(slug + "\n" + s.id).substr(0, 24);
                         remap.emplace(s.id, next);
                         s.id = next;
                     }
                 for (auto& s : fresh.sections)
                     if (!s.parent_id.empty()) {
                         const auto it = remap.find(s.parent_id);
                         if (it == remap.end()) throw Error("Pai de chamada retirada não identificado.");
                         s.parent_id = it->second;
                     }
             }
             fresh.written = false;
             fresh.composition_bytes.clear();
             if (!a.has("de")) {
                 fresh.authors = origem::names(origem::read(c.workspace, p));
                 fresh.authors_explicit = true;
             }
             fresh.title = title;
             fresh.kind = std::string(kind->key);
             if (!a.has("de")) {
                 fresh.citation.clear();
                 fresh.citation_explicit = true;
             }
             save_work(c, fresh, "Scriptorium: nova obra, " + title);
             Result r = changed("Obra criada: " + title + " (" + work_file(slug) + ").");
             r.open = p + "/composicao/" + slug;
             return r;
         }},
        {"scriptorium composicao tipo",
         "scriptorium obra tipo",
         "<tipo>",
         "Diz o que a obra é: livro (capítulos), artigo (seções) ou texto",
         {kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const WorkKind* kind = find_work_kind(a.rest());
             if (!kind) throw Error("Tipo de obra desconhecido; consulte scriptorium composicoes.");
             auto current = work(c.workspace, c.need_project(), chosen(c, a));
             current.kind = std::string(kind->key);
             save_work(c, current, "Scriptorium: tipo da obra");
             return changed(current.title + ": " + text::fold(kind->label) + ".");
         }},
        {"scriptorium composicoes",
         "scriptorium obras",
         "",
         "Lista as obras do projeto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             const auto p = c.need_project();
             Result r;
             r.heads = {"Obra", "Título", "Tipo", "Textos", "Arquivo"};
             r.json = Json::array();
             for (const std::string& slug : work_slugs(c.workspace, p)) {
                 const Work wk = work(c.workspace, p, slug);
                 long in = 0;
                 for (const Section& s : wk.sections) in += s.included;
                 const WorkKind* k = find_work_kind(wk.kind.empty() ? "texto" : wk.kind);
                 r.rows.push_back({slug, wk.title, text::fold(k->label), std::to_string(in), wk.file});
                 r.json.push(Json::object()
                                 .set("obra", slug)
                                 .set("titulo", wk.title)
                                 .set("tipo", wk.kind.empty() ? "texto" : wk.kind)
                                 .set("textos", in)
                                 .set("arquivo", wk.file));
             }
             return r;
         }},
        {"scriptorium composicao retira",
         "scriptorium obra retira",
         "",
         "Retira uma obra que não é a principal; os textos ficam",
         {kWorkOption, {"confirmar", "", "", "confirma a retirada"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project();
             const std::string slug = chosen(c, a);
             if (slug == kMainWork) throw Error("A obra principal não se retira.");
             if (!a.has("confirmar")) throw Error("Retirar a obra " + slug + "? Repita com --confirmar.");
             const std::string from = work_file(slug), to = "Scriptorium/Estrutura/Retiradas/" + slug + ".org";
             if (files::exists(safe(c.workspace, p, to))) throw Error("Já há uma obra retirada com esse nome.");
             files::make_directories(files::parent(safe(c.workspace, p, to)));
             const std::string full = safe(c.workspace, p, from);
             files::rename(full, safe(c.workspace, p, to));
             espaco::drop_companions(full);
             record_change(c, "Scriptorium: obra retirada, " + slug, {from, to});
             return changed("Obra retirada para " + to + ". Os textos não mudaram.");
         }},
        {"scriptorium biblioteca",
         "",
         "",
         "Lista materiais reutilizáveis por tipo",
         {{"tipo", "", "<tipo>", "categoria de material"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             Result r;
             r.heads = {"Tipo", "Identificador", "Título", "Arquivo"};
             r.json = Json::array();
             for (auto& m : library(c.workspace, c.need_project()))
                 if (!a.has("tipo") || text::plain(m.type) == text::plain(a.get("tipo"))) {
                     r.rows.push_back({m.type, m.id, m.title, m.path});
                     r.json.push(Json::object()
                                     .set("tipo", m.type)
                                     .set("id", m.id)
                                     .set("titulo", m.title)
                                     .set("arquivo", m.path)
                                     .set("insercao", m.insertion));
                 }
             return r;
         }},
        {"scriptorium rodape insere",
         "",
         "<arquivo> <rótulo> <texto>",
         "Insere chamada e definição de rodapé; trecho de nota opcional, fixado na redação",
         {{"linha", "", "<n>", "linha da chamada, obrigatória"},
          {"coluna", "", "<n>", "coluna em bytes, obrigatória"},
          {"nota", "", "<id>", "confere o trecho informado contra conteúdo publicável do Notae"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const auto p = c.need_project(), path = a.word(0), label = a.word(1);
             if (!manuscript_path(path)) throw Error("Informe um arquivo Org de redação.");
             if (label.empty() || label.size() > 80 ||
                 label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
                     label.npos)
                 throw Error("Rótulo: letras ASCII, números, hífen ou sublinhado.");
             if (a.words.size() != 3 || !a.has("linha") || !a.has("coluna") || a.get("linha") == "fim")
                 throw Error("Informe o trecho entre aspas, a linha e a coluna da chamada.");
             const auto note_text = single_line(a.word(2), "Texto do rodapé", 4000);
             if (note_text.find("[fn:") != note_text.npos || markup::strip_note_links(note_text, "org") != note_text)
                 throw Error("O trecho não pode conter outro rodapé nem link interno de pesquisa.");
             std::string provenance;
             if (a.has("nota")) {
                 const auto n = notae::get(c.workspace, p, a.get("nota"));
                 if (n.legacy || n.archived || n.missing || n.format != "org" ||
                     (n.epistemic != "confirmado" && n.epistemic != "nao-classificada") || n.type == "indice" ||
                     n.type == "decisao" || n.type == "post-it" || n.type == "tarefa" || n.type == "diario" ||
                     n.type == "citacao")
                     throw Error("Nota indisponível para reutilização editorial.");
                 const auto source = files::load_beneath(c.workspace.project_path(p), n.path);
                 if (!source.ok()) throw Error("Não foi possível ler a nota: " + source.reason());
                 const auto cleaned = notae::publishable(source.bytes, n.format);
                 if (cleaned.find(note_text) == cleaned.npos || !public_note_excerpt(c.workspace, p, n.path, note_text))
                     throw Error("Trecho não encontrado no conteúdo publicável da nota.");
                 const auto checked = files::load_beneath(c.workspace.project_path(p), n.path);
                 if (!checked.ok() || checked.bytes != source.bytes) throw Error("A nota mudou durante a seleção.");
                 provenance = "# STUDIUM_RODAPE " + label + " " + n.id + " SHA-256 " + sha256(source.bytes) + "\n";
             }
             const auto f = safe(c.workspace, p, path);
             const auto before = files::load_for_change(f);
             if (!before.ok()) throw Error("Arquivo de redação ausente.");
             auto raw = before.bytes;
             const std::string mark = "[fn:" + label + "]";
             if (raw.find(mark) != raw.npos) throw Error("Rótulo já utilizado no arquivo.");
             const auto pos = insertion_point(raw, a);
             const int line = integer(a.get("linha"), -1), col = integer(a.get("coluna"), -1);
             const auto compiled = compile(c.workspace, p, path);
             bool prose = false;
             for (const auto& block : compiled.blocks)
                 if (block.kind == Kind::Text && block.origin.path == path && line >= block.origin.line &&
                     line < block.origin.line + block.rows && !block.content.starts_with("[fn:"))
                     prose = true;
             if (!prose || col <= 1) throw Error("Posicione a chamada após texto de um parágrafo publicável.");
             raw.insert(pos, mark);
             raw += "\n\n" + mark + " " + note_text + "\n";
             if (!provenance.empty()) raw += "\n" + provenance;
             files::replace(f, raw, before);
             record_change(c, "Scriptorium: inserir rodapé " + label, {path});
             return changed("Rodapé inserido: " + label + ".");
         }},
        {"scriptorium inserir",
         "",
         "<arquivo> <id>",
         "Insere material em linha e coluna de um arquivo salvo",
         {{"linha", "", "<n|fim>", "linha de origem; fim por padrão"},
          {"coluna", "", "<n>", "coluna em bytes, a partir de 1"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), path = a.word(0);
             if (!manuscript_path(path)) throw Error("Informe um arquivo Org de redação.");
             auto f = safe(c.workspace, p, path);
             const files::Loaded before = files::load_for_change(f);
             if (before.missing()) throw Error("Arquivo ausente.");
             auto raw = before.bytes;
             auto ls = library(c.workspace, p);
             auto it = std::find_if(ls.begin(), ls.end(), [&](auto& m) { return m.id == a.word(1); });
             if (it == ls.end()) {
                 // IDs exposed by the pre-1.3 library remain accepted when unambiguous.
                 const auto old = [&](const auto& m) {
                     return (m.id.starts_with("objeto:") && m.id.substr(7) == a.word(1)) ||
                            (m.id.starts_with("figura:") && "fig:" + text::slug(m.path) == a.word(1));
                 };
                 it = std::find_if(ls.begin(), ls.end(), old);
                 if (it != ls.end() && std::find_if(std::next(it), ls.end(), old) != ls.end())
                     throw Error("Identificador antigo ambíguo. Consulte o dicionário.");
             }
             if (it == ls.end()) throw Error("Material indisponível.");
             if ((it->id.starts_with("rodape-local:") && it->path != path) ||
                 (it->id.starts_with("transclusao:") && it->path == path))
                 throw Error("Material incompatível com o arquivo de destino.");
             const size_t pos = insertion_point(raw, a);
             auto insert = it->insertion;
             if (pos == raw.size() && !raw.empty() && raw.back() != '\n') insert = "\n" + insert;
             raw.insert(pos, insert);
             files::replace(f, raw, before);
             record_change(c, "Scriptorium: inserir " + it->id, {path});
             return changed("Material inserido: " + it->id);
         }},
        {"scriptorium exportar-manuscrito",
         "",
         "",
         "Exporta composição principal e aplica estilo CSL",
         {{"formato", "", "<formato>", "org, tex, pdf, txt, odt, docx, html"},
          {"norma", "", "<estilo>", "estilo CSL instalado"},
          {"modelo", "", "<arquivo>", "modelo ODT/DOCX local"},
          {"confirmar", "", "", "confirma sobrescrita"},
          {"sem-isolamento", "", "", "permite conversor local sem isolamento sob rigor"},
          {"rigor", "", "", "para submeter: pendências, notas não classificadas e chaves antigas param"},
          {"perfil", "", "<perfil>", "forma de um perfil de formatação: scriptorium perfis"},
          {"exemplar", "", "<id/versao/adaptador>", "modelo LaTeX; vazio usa conversor padrão"},
          {"pacote", "", "<id>", "nome novo do pacote LaTeX"},
          {"autorizar-modelo", "", "", "autoriza uso do modelo com isolamento"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return export_main(c, a); },
         {.background = always, .cancellable = true}},
        {"scriptorium composicao previa",
         "",
         "",
         "Gera uma prévia PDF local sem substituir a exportação da obra",
         {{"norma", "", "<estilo>", "estilo CSL instalado"},
          {"perfil", "", "<perfil>", "perfil de formatação"},
          {"exemplar", "", "<id/versao/adaptador>", "modelo LaTeX; vazio usa conversor padrão"},
          {"autorizar-modelo", "", "", "autoriza compilação isolada"},
          {"rigor", "", "", "aplica a auditoria de submissão"},
          {"sem-isolamento", "", "", "permite conversor local sem isolamento sob rigor"},
          {"abrir", "", "", "abre a prévia no visualizador externo"},
          kWorkOption},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return export_main(c, a, true); },
         {.background = always, .cancellable = true}}};
}

}  // namespace studium::scriptorium
