#include "panels/common.hpp"

#include "base/files.hpp"
#include "base/text.hpp"

namespace studium::panels {

std::vector<KeyHint> form_hints(std::string_view verb) {
    return {{"F1", "?", "Ajuda"},
            {"Enter", "", "Avançar"},
            {"Tab", "", "Próximo campo"},
            {"Ctrl+S", "", std::string(verb)},
            {"Esc", "", "Cancelar"}};
}

std::vector<std::pair<std::string, std::string>> form_guide(std::string_view save,
                                                            std::vector<std::pair<std::string, std::string>> extra) {
    std::vector<std::pair<std::string, std::string>> out = {
        {"Enter", "avança; no último campo, grava"},
        {"Tab  Shift+Tab", "próximo campo, campo anterior"},
        {"← →", "muda a opção"},
        {"Ctrl+S", std::string(save)},
        {"Esc", "sai sem gravar"},
        {"Ctrl+A Ctrl+E", "início e fim do campo"},
        {"Ctrl+W Ctrl+K", "apaga a palavra anterior; apaga até o fim"}};
    out.insert(out.end(), extra.begin(), extra.end());
    return out;
}

std::string when(Moment m, Date today) {
    if (m.date == today) return "hoje " + m.clock();
    if (m.date == today - 1) return "ontem " + m.clock();
    if (m.date.year() == today.year()) return m.date.br_short() + " " + m.clock();
    return m.date.br();
}

std::string when(long long unix_seconds, Date today) { return when(Moment::from_unix(unix_seconds), today); }

std::string number(long n) { return text::number(n); }

std::string size_text(uintmax_t bytes) { return text::size(bytes); }

std::string change_text(int added, int removed) {
    return "+" + std::to_string(added) + " " + std::string(glyphs().minus) + std::to_string(removed);
}

ui::Table entry_table() {
    ui::Table t;
    t.columns = {
        {"", 1},         {"Data", 10}, {"Hora", 5, false, 4}, {"Assunto", 0, false, 0, 26}, {"Tipo", 7, false, 5},
        {"Situação", 16}};
    t.operations = {{'c', "concluir"}, {'e', "editar"}, {'a', "adiar"}, {'d', "remover", true}};
    t.empty = "Nada agendado. Tecle n para agendar.";
    return t;
}

void fill_entries(ui::Table& table, const std::vector<Entry>& entries, Date today, int width) {
    const bool full = width >= 60, minimal = width < 44;
    table.columns[1].width = full ? 10 : 5;
    table.columns[3].minimum = full ? 26 : 18;
    table.columns[5].width = full ? 16 : 11;
    table.columns[5].priority = minimal ? 6 : 0;
    table.rows.clear();
    for (const Entry& e : entries) {
        ui::Situation s = ui::situation(e, today);
        if (!full && e.late(today)) s.text = "atraso " + std::to_string(today - e.date) + " d";
        const Ink body = e.done ? Ink::Muted : Ink::Text;
        table.rows.push_back({{{std::string(ui::kind_glyph(e.kind)), ui::entry_ink(e, today)},
                               {full ? e.date.br() : e.date.br_short(), minimal && s.ink != Ink::Label ? s.ink : body},
                               {e.time ? format_time(*e.time) : "", Ink::Label},
                               {e.title, body},
                               {std::string(kind_label(e.kind)), Ink::Muted},
                               {s.text, s.ink}},
                              e.id});
    }
    table.clamp();
}

std::string agenda_count(const Agenda& agenda, Date today) {
    const int open = agenda.open_count(), late = agenda.late_count(today);
    if (!open) return "";
    return text::count(open, "aberta", "abertas") + (late ? ", " + text::count(late, "atrasada", "atrasadas") : "");
}

void run_entry_operations(App& app, const std::vector<Entry>& entries, const std::vector<std::pair<int, char>>& run) {
    std::vector<std::pair<std::string, char>> targets;  // rows move as the agenda changes; ids do not
    for (const auto& [row, op] : run) {
        if (row < static_cast<int>(entries.size())) targets.emplace_back(entries[static_cast<size_t>(row)].id, op);
    }
    std::string failure;
    int done = 0;
    for (const auto& [id, op] : targets) {
        if (op == 'a') {
            app.ask("agenda adia " + id + " +7d");
            return;
        }
        if (op == 'e') {
            app.go("editar/" + id);
            return;
        }
        if (app.execute((op == 'c' ? "agenda conclui " : "agenda remove ") + id))
            ++done;
        else if (failure.empty())
            failure = app.last_error();
    }
    if (!failure.empty())
        app.say(Tone::Error, failure);
    else if (done > 1)
        app.say(Tone::Done, text::count(done, "operação executada", "operações executadas") + ".");
}

ui::Table version_table() {
    ui::Table t;
    t.columns = {{"Versão", 8, false, 2}, {"Quando", 12}, {"Descrição", 0, false, 0, 26}, {"Linhas", 9, true, 3}};
    t.empty = "Nenhuma versão registrada.";
    return t;
}

void fill_versions(ui::Table& table, const std::vector<Version>& versions, Date today) {
    table.rows.clear();
    for (const Version& v : versions) {
        table.rows.push_back({{{v.id, Ink::Link},
                               {when(v.when, today), Ink::Label},
                               {v.summary, Ink::Text},
                               {change_text(v.added, v.removed), Ink::Record}}});
    }
    table.clamp();
}

bool monday_first(App& app) { return app.workspace().setting("semana", "segunda") != "domingo"; }

ui::CalendarModel calendar_model(App& app, Date cursor, bool active) {
    ui::CalendarModel m;
    const Session& s = app.session();
    m.year = cursor.year();
    m.month = cursor.month();
    m.today = app.today();
    m.cursor = cursor;
    m.start = s.start();
    m.end = s.delivery();
    m.active = active;
    m.monday_first = monday_first(app);
    m.mark = [&s](Date d) { return s.mark(d); };
    return m;
}

std::string title_from_file(std::string_view name) {
    std::string stem = files::stem(name);
    // "(1)", "(2)": the copy number a browser adds when the same file is saved again.
    if (stem.size() > 4 && stem.back() == ')') {
        const size_t open = stem.rfind(" (");
        if (open != std::string::npos && stem.find_first_not_of("0123456789", open + 2) == stem.size() - 1)
            stem.erase(open);
    }
    std::string out;
    for (const char c : stem) {
        const char shown = c == '_' || c == '+' ? ' ' : c;
        if (shown == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += shown;
    }
    return text::clip(text::trim(text::printable(out)), 200);
}

bool run_command(App& app, std::string_view name, std::vector<std::string> words,
                 std::map<std::string, std::string, std::less<>> options) {
    for (const Command& c : commands())
        if (c.name == name) return app.execute(c, Arguments{std::move(words), std::move(options)});
    app.say(Tone::Error, "Comando desconhecido: " + std::string(name) + ".");
    return false;
}

std::string day_summary(const Session& s, Date day, Date today) {
    std::string out = day.br() + ", " + std::string(weekday_name(day.weekday())) + ", " + relative(day, today) + ".";
    // Reviews of the day, as a fact: no call to action (docs/DESIGN.md, 1).
    if (day == today && s.review.today())
        out += " Memoria: " + text::count(s.review.today(), "cartão", "cartões") + " para hoje.";
    std::vector<std::string> parts;
    for (const Entry& e : s.agenda.on(day)) parts.push_back((e.time ? format_time(*e.time) + " " : "") + e.title);
    const ui::DayMark mark = s.mark(day);
    if (mark.versions)
        parts.push_back(text::count(mark.versions, "versão", "versões") + ", " +
                        text::count(mark.lines, "linha alterada", "linhas alteradas"));
    if (!parts.empty()) out += "  " + text::join(parts, "; ") + ".";
    return out;
}

std::string quoted_path(std::string_view path) {
    std::string out = "\"";
    for (char ch : path) {
        if (ch == '\"' || ch == '\\') out += '\\';
        out += ch;
    }
    return out + "\"";
}

}  // namespace studium::panels
