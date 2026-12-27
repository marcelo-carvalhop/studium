// Meetings of orientation (PRE-006): an Org file each, in Praesentatio/Reunioes, with the agenda of the meeting, who
// took part, the materials, the decisions, the open questions, the feedback and the commitments. The meeting and its
// commitments are entries of the Agenda where they are written: the Agenda reads every Org file of the project, so a
// commitment is never copied, and a new deadline is one line changed in one place. Private notes of the meeting are
// a heading tagged :privado:, and never leave the file.
#include <algorithm>
#include "core/alteracao.hpp"
#include <sys/stat.h>

#include "base/date.hpp"
#include "base/error.hpp"
#include "base/files.hpp"
#include "base/json.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "core/agenda.hpp"
#include "core/catalog.hpp"
#include "core/praesentatio_interno.hpp"
#include "core/workspace.hpp"

namespace studium::praesentatio {

namespace {

constexpr std::string_view kMeetings = "Praesentatio/Reunioes";
const std::vector<std::string> kParts = {"Pauta",    "Materiais",   "Decisões", "Questões abertas",
                                         "Feedback", "Compromissos"};

std::string root_of(Context& c) { return c.workspace.project_path(c.need_project()); }

Date day_of(std::string_view typed) {
    const auto d = Date::parse(typed, Moment::now().date);
    if (!d) throw Error("Data inválida: " + std::string(typed) + ".");
    return *d;
}

bool private_heading(std::string_view line) {
    return has_tag(line, "privado") || has_tag(line, "private") || has_tag(line, "noexport");
}

// A meeting by its id (the name of the file without .org), or a unique start of it.
std::string meeting_path(const std::string& root, std::string_view typed) {
    const std::string folder = files::safe(root, std::string(kMeetings));
    const std::string want = text::slug(typed);
    std::vector<std::string> found;
    for (const files::Entry& e : files::list(folder))
        if (e.regular && !e.link && files::extension(e.name) == ".org" && text::starts_with(files::stem(e.name), want))
            found.push_back(files::stem(e.name));
    if (std::find(found.begin(), found.end(), want) != found.end()) return std::string(kMeetings) + "/" + want + ".org";
    if (found.size() == 1) return std::string(kMeetings) + "/" + found.front() + ".org";
    throw Error(found.empty() ? "Reunião não encontrada: " + std::string(typed) + ". Consulte praesentatio reunioes."
                              : "Mais de uma reunião começa assim: " + std::string(typed) + ".");
}

std::string keyword(const std::vector<std::string>& lines, std::string_view name) {
    const std::string want = "#+" + text::fold(name) + ":";
    for (const std::string& l : lines)
        if (text::starts_with(text::fold(text::trim(l)), want)) return text::trim(text::trim(l).substr(want.size()));
    return {};
}

std::vector<std::string> list_of(std::string_view typed) {
    std::vector<std::string> out;
    for (const std::string& x : text::split(typed, ';'))
        if (!text::trim(x).empty()) out.push_back(text::trim(x));
    return out;
}

}  // namespace

std::vector<Command> meeting_commands() {
    return {
        {"praesentatio reuniao nova",
         "",
         "<título>",
         "Cria a ata de uma reunião de orientação, com pauta, participantes e materiais; entra na Agenda",
         {{"data", "", "<data>", "quando; hoje por padrão"},
          {"hora", "", "<hh:mm>", "a que horas"},
          {"participantes", "", "<A; B>", "quem participa, separados por ponto e vírgula"},
          {"pauta", "", "<a; b>", "os pontos da pauta"},
          {"materiais", "", "<a; b>", "publicações e textos levados"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c);
             const std::string title = single_line(a.rest(), "Título da reunião", 160);
             const Date day = a.has("data") ? day_of(a.get("data")) : Moment::now().date;
             std::optional<int> time;
             if (a.has("hora")) {
                 const std::string h = text::trim(a.get("hora"));
                 const size_t colon = h.find(':');
                 if (colon == std::string::npos) throw Error("Hora: hh:mm.");
                 const int hh = std::atoi(h.substr(0, colon).c_str()), mm = std::atoi(h.substr(colon + 1).c_str());
                 if (hh < 0 || hh > 23 || mm < 0 || mm > 59) throw Error("Hora: hh:mm.");
                 time = hh * 60 + mm;
             }
             std::string slug = text::slug(title);
             if (slug.size() > 48) slug.resize(48);
             while (!slug.empty() && slug.back() == '-') slug.pop_back();
             std::string id = day.iso() + "-" + (slug.empty() ? "reuniao" : slug);
             for (int n = 2; files::exists(files::safe(root, std::string(kMeetings) + "/" + id + ".org")); ++n)
                 id = day.iso() + "-" + slug + "-" + std::to_string(n);
             std::string out = "#+TITLE: " + title + "\n#+STUDIUM_REUNIAO: " + id +
                               "\n#+STUDIUM_VISIBILITY: private\n#+PARTICIPANTES: " +
                               text::join(list_of(a.get("participantes")), "; ") + "\n\n* " + title + " :reuniao:\n" +
                               org_stamp(day, time) + "\n";
             for (const std::string& part : kParts) {
                 out += "** " + part + "\n";
                 const std::string from = part == "Pauta"       ? a.get("pauta")
                                          : part == "Materiais" ? a.get("materiais")
                                                                : "";
                 for (const std::string& x : list_of(from)) out += "- " + x + "\n";
             }
             out += "** Notas privadas :privado:\n";
             const std::string rel = std::string(kMeetings) + "/" + id + ".org";
             const std::string full = files::safe(root, rel);
             files::make_directories(files::parent(full));
             files::write_new(full, out);
             record_change(c, "Praesentatio: reunião " + id, {rel});
             Result r;
             r.changed = true;
             r.message = "Reunião em " + rel + ": a Agenda já a mostra em " + day.br() +
                         ". Compromissos: praesentatio reuniao compromisso " + id + " <título> --prazo <data>.";
             return r;
         }},
        {"praesentatio reuniao compromisso",
         "",
         "<reunião> <título>",
         "Acrescenta um compromisso à reunião: uma tarefa da Agenda, escrita na própria ata",
         {{"prazo", "", "<data>", "até quando"}, {"responsavel", "", "<nome>", "quem se comprometeu"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c), rel = meeting_path(root, a.word(0));
             const std::string title = single_line(a.rest(1), "Compromisso", 160);
             if (!a.has("prazo")) throw Error("Diga o prazo: --prazo <data>.");
             const Date due = day_of(a.get("prazo"));
             const std::string full = files::safe(root, rel);
             const files::Loaded before = files::load_for_change(full);
             std::vector<std::string> lines = text::split(before.bytes, '\n');
             // At the end of "** Compromissos": only these lines are written.
             size_t at = lines.size(), section = lines.size();
             for (size_t i = 0; i < lines.size(); ++i) {
                 const int level = level_of(lines[i]);
                 if (section == lines.size()) {
                     if (level == 2 && text::plain(text::trim(lines[i].substr(2))) == "compromissos") section = i;
                 } else if (level > 0 && level <= 2) {
                     at = i;
                     break;
                 }
             }
             if (section == lines.size()) throw Error("A ata não tem a seção ** Compromissos.");
             while (at > section + 1 && text::trim(lines[at - 1]).empty()) --at;
             std::vector<std::string> block = {"*** TODO " + title, "DEADLINE: " + org_stamp(due, std::nullopt)};
             if (a.has("responsavel")) {
                 block.push_back(":PROPERTIES:");
                 block.push_back(":RESPONSAVEL: " + single_line(a.get("responsavel"), "Responsável", 120));
                 block.push_back(":END:");
             }
             lines.insert(lines.begin() + long(at), block.begin(), block.end());
             files::replace(full, text::join(lines, "\n"), before);
             record_change(c, "Praesentatio: compromisso na reunião " + files::stem(rel), {rel});
             Result r;
             r.changed = true;
             r.message = "Compromisso até " + due.br() +
                         ", na Agenda e na ata, num lugar só: mudar o prazo é mudar "
                         "essa linha (agenda adia).";
             return r;
         }},
        {"praesentatio reunioes",
         "",
         "",
         "Lista as reuniões do projeto, com os compromissos em aberto",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             const std::string root = root_of(c);
             Agenda agenda(root);
             agenda.load();
             Result r;
             r.heads = {"Reunião", "Data", "Título", "Participantes", "Compromissos"};
             std::vector<files::Entry> all = files::list(files::safe(root, std::string(kMeetings)));
             std::sort(all.begin(), all.end(),
                       [](const files::Entry& x, const files::Entry& y) { return x.name > y.name; });
             for (const files::Entry& e : all) {
                 if (!e.regular || e.link || files::extension(e.name) != ".org") continue;
                 const std::string rel = std::string(kMeetings) + "/" + e.name;
                 const std::vector<std::string> lines = text::lines(files::read(files::safe(root, rel)));
                 int open = 0, total = 0;
                 std::string when;
                 for (const Entry& x : agenda.entries())
                     if (x.path == rel) {
                         if (x.kind == EntryKind::Meeting) when = x.date.br();
                         if (x.kind == EntryKind::Task) total += 1, open += !x.done;
                     }
                 r.rows.push_back({files::stem(e.name), when, keyword(lines, "TITLE"), keyword(lines, "PARTICIPANTES"),
                                   std::to_string(open) + " de " + std::to_string(total) + " em aberto"});
             }
             if (r.rows.empty()) {
                 r.heads.clear();
                 r.message = "Nenhuma reunião.";
             }
             return r;
         }},
        {"praesentatio reuniao ata",
         "",
         "<reunião>",
         "Publica a ata, ou só as partes escolhidas; o que está sob :privado: nunca sai",
         {{"so", "", "<pauta;decisões>", "só estas partes"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             const std::string root = root_of(c), rel = meeting_path(root, a.word(0));
             const std::vector<std::string> lines = text::lines(files::read(files::safe(root, rel)));
             std::vector<std::string> only;
             for (const std::string& x : list_of(a.get("so"))) only.push_back(text::plain(x));
             Agenda agenda(root);
             agenda.load();
             std::string when;
             for (const Entry& x : agenda.entries())
                 if (x.path == rel && x.kind == EntryKind::Meeting) when = x.date.br();
             std::string out = "# " + keyword(lines, "TITLE") + "\n\n" +
                               (when.empty() ? "" : "Data: " + when + "  \n") +
                               (keyword(lines, "PARTICIPANTES").empty()
                                    ? ""
                                    : "Participantes: " + keyword(lines, "PARTICIPANTES") + "\n") +
                               "\n";
             std::vector<std::string> parts;
             int hidden = 0;  // the level of a private heading being skipped
             bool taken = false;
             for (const std::string& line : lines) {
                 const int level = level_of(line);
                 if (hidden && level > 0 && level <= hidden) hidden = 0;
                 if (hidden) continue;
                 if (level > 0 && private_heading(line)) {
                     hidden = level;
                     continue;
                 }
                 if (level == 1 || text::starts_with(text::trim(line), "#+") ||
                     text::starts_with(text::trim(line), "<"))
                     continue;
                 if (level == 2) {
                     const std::string name = text::trim(line.substr(2));
                     taken = only.empty() || std::find(only.begin(), only.end(), text::plain(name)) != only.end();
                     if (taken) {
                         out += "## " + name + "\n\n";
                         parts.push_back(name);
                     }
                     continue;
                 }
                 if (!taken) continue;
                 if (level >= 3) {  // a commitment: its state and its deadline
                     const std::string t = text::trim(line.substr(size_t(level) + 1));
                     const bool done = text::starts_with(t, "DONE ");
                     out += std::string(done ? "- [x] " : "- [ ] ") +
                            (text::starts_with(t, "TODO ") || done ? t.substr(5) : t);
                     continue;
                 }
                 const std::string t = text::trim(line);
                 if (text::starts_with(t, "DEADLINE:")) {
                     if (const auto m = parse_org_moment(t.substr(9))) out += " (até " + m->date.br() + ")";
                     out += "\n";
                     continue;
                 }
                 if (t == ":PROPERTIES:" || t == ":END:" ||
                     (t.size() > 1 && t[0] == ':' && t.find(": ") != std::string::npos))
                     continue;
                 out += line + "\n";
             }
             if (parts.empty()) throw Error("Nenhuma parte da ata com esses nomes: " + a.get("so") + ".");
             // A publication like the others: a folder of its own, read-only, with the fingerprint of each file.
             const std::string folder =
                 std::string(kPublished) + "/" + Moment::now().date.iso() + "-ata-" + files::stem(rel);
             std::string target = folder;
             for (int n = 2; files::exists(files::safe(root, target)); ++n) target = folder + "-" + std::to_string(n);
             files::make_directories(files::parent(files::safe(root, target)));
             const files::Temporary staging(files::parent(files::safe(root, target)));
             files::write_new(staging.path() + "/ata.md", out);
             ::chmod((staging.path() + "/ata.md").c_str(), 0400);
             Json sections = Json::array();
             for (const std::string& p : parts) sections.push(Json(p));
             Json listed = Json::array();
             listed.push(Json::object()
                             .set("arquivo", "ata.md")
                             .set("bytes", static_cast<long long>(out.size()))
                             .set("sha256", sha256(out)));
             const Json m = Json::object()
                                .set("titulo", keyword(lines, "TITLE"))
                                .set("pacote", "ata-" + files::stem(rel))
                                .set("reuniao", rel)
                                .set("formato", "md")
                                .set("data", iso_now())
                                .set("partes", std::move(sections))
                                .set("arquivos", std::move(listed));
             files::write_new(staging.path() + "/manifesto.json", m.dump(2) + "\n");
             ::chmod((staging.path() + "/manifesto.json").c_str(), 0400);
             files::rename_new(staging.path(), files::safe(root, target));
             record_change(c, "Praesentatio: ata de " + files::stem(rel),
                           {target + "/ata.md", target + "/manifesto.json"});
             Result r;
             r.changed = true;
             r.message =
                 "Ata em " + target + "/ata.md: " + text::join(parts, ", ") + ". As notas privadas ficaram na reunião.";
             return r;
         }},
    };
}

}  // namespace studium::praesentatio
