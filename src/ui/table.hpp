// Table with an operation column, the central element of the institutional terminal.
// The operation is a letter typed beside the row. Harmless operations run at once;
// the ones that destroy something stay written on the row until Enter confirms them.
#pragma once
#include <functional>
#include <map>
#include <string_view>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "term/canvas.hpp"
#include "term/key.hpp"

namespace studium::ui {

struct Column {
    std::string title;
    int width = 0;          // 0: shares the remaining space
    bool right = false;     // numbers and durations
    int priority = 0;       // the highest ones disappear first when the panel is narrow
    int minimum = 24;       // flexible columns: optional ones leave before this is squeezed
    bool hidden = false;    // the same table in a panel whose title already says it
    bool middle = false;    // file names: the middle leaves, so that the beginning and the extension stay
    std::string help = {};  // what the column means, at most 76 characters; set with Table::explain
};

struct Value {
    std::string text;
    Ink ink = Ink::Text;
    uint8_t attr = kPlain;
    std::string mark = {};  // part of the text to emphasise: the expression found by a search
    double gauge = -1;      // 0 to 1: draws a gauge instead of the text
};

struct Row {
    std::vector<Value> values;
    // The identity of what the row shows (an identifier, a key, a path): when the rows are made again, the cursor
    // and the pending operations follow it, not the position (UX-004). Keys must be unique.
    // Empty: the position is all there is (only use this for immutable lists).
    std::string key = {};
};

struct Operation {
    char key;
    std::string label;     // infinitive, lower case: "concluir"
    bool confirm = false;  // waits for Enter
};

class Table {
public:
    std::vector<Column> columns;
    std::vector<Row> rows;
    std::vector<Operation> operations;
    std::string empty = "Nenhum registro.";
    int cursor = 0;

    struct Outcome {
        bool handled = false;
        bool activated = false;                 // Enter on the current row
        std::vector<std::pair<int, char>> run;  // operations to execute: row, letter
    };
    Outcome handle(const Key& key);

    void draw(Area a, bool active, const std::function<void(int)>& on_click = {});
    // After the rows change. With keys, the row chosen before is chosen again wherever it went, and the pending
    // operations stay on their rows; a row that left the list is said once (pending_text), never replaced in
    // silence by its neighbour. A cursor the panel moved itself is kept.
    void clamp();
    void clear_pending() {
        pending_.clear();
        marks_.clear();
        pending_keys_.clear();
        mark_keys_.clear();
    }
    // "1 operação pendente. Enter executa, Esc desfaz.", or what the last change of the rows undid.
    std::string pending_text() const;
    std::string position() const;  // "3/48"
    // The column explained on the message line: ← and → walk the shown columns that have a help; past either end,
    // none. A table without helps leaves ← and → to its panel.
    int column = -1;
    void explain(std::string_view title, std::string help);
    std::string column_help() const;                                     // "Situação: o resultado da última prova"
    std::vector<std::pair<std::string, std::string>> explained() const;  // title, help, for STU091
    std::string selected_key() const;
    bool select(std::string_view key);  // false when no row has it

private:
    Outcome handle_key(const Key& key);
    std::string key_at(int row) const;
    int index_of(const std::string& key) const;
    void capture();  // the keys of the cursor and of the pending rows, as they are now
    std::map<int, char> pending_;
    std::set<int> marks_;
    std::string held_;  // the key under the cursor when it was last seen
    int held_cursor_ = -1;
    std::map<std::string, char> pending_keys_;
    std::set<std::string> mark_keys_;
    std::string notice_;
    int offset_ = 0;
    int page_ = 10;
    std::vector<bool> shown_;  // the columns that fitted in the last drawing
};

}  // namespace studium::ui
