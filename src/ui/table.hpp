// Table with an operation column, the central element of the institutional terminal.
// The operation is a letter typed beside the row. Harmless operations run at once;
// the ones that destroy something stay written on the row until Enter confirms them.
#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "term/canvas.hpp"
#include "term/key.hpp"

namespace studium::ui {

struct Column {
    std::string title;
    int width = 0;        // 0: shares the remaining space
    bool right = false;   // numbers and durations
    int priority = 0;     // the highest ones disappear first when the panel is narrow
    int minimum = 24;     // flexible columns: optional ones leave before this is squeezed
    bool hidden = false;  // the same table in a panel whose title already says it
    bool middle = false;  // file names: the middle leaves, so that the beginning and the extension stay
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
    void clamp();  // after the rows change
    void clear_pending() {
        pending_.clear();
        marks_.clear();
    }
    std::string pending_text() const;  // "1 operação pendente. Enter executa, Esc desfaz."
    std::string position() const;      // "3/48"

private:
    std::map<int, char> pending_;
    std::set<int> marks_;
    int offset_ = 0;
    int page_ = 10;
};

}  // namespace studium::ui
