// Building blocks shared by every panel. Compose these instead of drawing by hand:
// it is what keeps the sub-applications identical. Reference: docs/DESIGN.md, section 6.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/date.hpp"
#include "core/agenda.hpp"
#include "term/canvas.hpp"
#include "term/key.hpp"

namespace studium::ui {

inline constexpr int kReadingWidth = 92;  // running text never gets longer lines than this, however wide the window

// AGENDA ─────────────────── 9 abertas, 1 atrasada
// The count on the right is always neutral: colour marks the item, not how many there are.
void section(Area& a, int x, int y, int width, std::string_view title, std::string_view count = {},
             bool active = false);

// Entrega  . . . . : 30/06/2027
void field(Area& a, int x, int y, int label_width, int width, std::string_view label, std::string_view value,
           Ink ink = Ink::Text, uint8_t attr = kPlain);
void leader(Area& a, int x, int y, int label_width, std::string_view label, Ink label_ink = Ink::Label);

// ━━━━━━━━────────────
void gauge(Area& a, int x, int y, int width, double fraction, Ink ink = Ink::Label);

// Symbol and colour of an entry: the same everywhere (calendar, ruler, tables).
std::string_view kind_glyph(EntryKind kind);
Ink kind_ink(EntryKind kind);
Ink entry_ink(const Entry& entry, Date today);  // the ink of the kind, unless it is late or finished
Ink deadline_ink(int days);                     // of a whole project: calm, then a warning at 45 days, then red at 14
struct Situation {
    std::string text;
    Ink ink;
};
Situation situation(const Entry& entry, Date today);  // "em 2 dias", "atrasada 3 dias", "concluída"
Situation due(Date date, Date today);  // of what comes by itself, as the Lixeira's: "em 30 dias", "amanhã", "hoje"

// ---- Ruler: the life of the project, from start to delivery, on one graduated line.
struct RulerMark {
    Date date;
    EntryKind kind;
    std::string label;
    bool done = false;
};
struct RulerModel {
    Date start, end, today;
    std::vector<RulerMark> marks;
    std::optional<Date> cursor;
};
inline constexpr int kRulerHeight = 3;
void ruler(Area a, const RulerModel& model, const std::function<void(Date)>& on_click = {});

// ---- Schedule (AGE-003): one line per activity over columns of days (zoom semana) or of weeks (zoom mês). The
// planned span is a hairline, what was done a heavy line, a milestone its glyph; the state is the ink, and the
// screen says it in words too, for a terminal without colour. Today is marked on the ruler.
struct GanttBar {
    std::optional<Date> plan_start, plan_end, done_start, done_end;
    bool milestone = false;
    Ink ink = Ink::Text;
};
struct GanttModel {
    Date from, today;
    int days = 1;  // days per column
};
inline constexpr int kGanttRulerHeight = 2;
void gantt_ruler(Area a, const GanttModel& m);
void gantt_bar(Area a, int y, const GanttModel& m, const GanttBar& bar);

// ---- Calendar: on the left of each day, what is planned; on the right, what was done.
struct DayMark {
    std::optional<EntryKind> kind;
    bool done = false;
    bool late = false;
    int lines = 0;  // recorded changes
    int versions = 0;
};
struct CalendarModel {
    int year = 1970, month = 1;
    Date today, cursor;
    std::optional<Date> start, end;  // days outside the project fade
    bool active = false;
    bool monday_first = true;
    std::function<DayMark(Date)> mark;
    std::function<void(Date)> on_click;
};
inline constexpr int kCalendarWidth = 39;
inline constexpr int kCalendarHeight = 7;  // weekday names + 6 weeks
void calendar(Area a, const CalendarModel& model);
std::string calendar_title(int year, int month);                           // DEZEMBRO 2026
int volume_level(int lines);                                               // 0 (none) to 8
std::optional<Date> calendar_move(const Key& key, Date from, Date today);  // h j k l, arrows, [ ], t

// ---- One line of text, with the Emacs/readline keys.
class LineEdit {
public:
    std::string text;
    size_t cursor = 0;
    size_t limit = 500;

    void set(std::string value) {
        text = std::move(value);
        cursor = text.size();
    }
    bool handle(const Key& key);
    // Empty positions are shown as "_", like a form field: the length of the answer is visible.
    void draw(Area& a, int x, int y, int width, bool active, Ink ink = Ink::Strong,
              std::string_view placeholder = {}) const;

private:
    size_t before(size_t i) const;
    size_t after(size_t i) const;
};

// Splits a height among sections. Sections that do not fit are dropped, the least important first.
// `priority` 0 is never dropped. `grow` orders who receives the spare lines; by default, the same order.
struct Slot {
    int minimum;
    int ideal;
    int priority;
    int grow = -1;
};
std::vector<int> distribute(int total, const std::vector<Slot>& slots);

}  // namespace studium::ui
