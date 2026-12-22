// Data entry panel: labels with leaders, answers on ruled lines, one help line for the current field.
#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "term/canvas.hpp"
#include "term/key.hpp"
#include "ui/widgets.hpp"

namespace studium::ui {

class Form;

struct FormField {
    enum Kind { Text, Choice, Toggle };
    std::string key;
    std::string label;
    std::string help;      // shown on the message line while the field is current
    Kind kind = Text;
    int width = 40;
    std::string section;   // heading above this field, when it starts a new group
    std::vector<std::pair<std::string, std::string>> options;  // Choice: value, label
    std::function<std::pair<std::string, Ink>(const Form&)> echo;  // live interpretation beside the answer
    LineEdit edit;
    int option = 0;
};

class Form {
public:
    std::vector<FormField> fields;
    int current = 0;

    enum class Event { Ignored, Handled, Submit, Cancel };
    Event handle(const Key& key);
    void draw(Area a, const std::function<void(int)>& on_click = {});

    std::string value(std::string_view key) const;
    void set(std::string_view key, std::string_view value);
    void focus(std::string_view key);              // used to point at an invalid answer
    void fail(std::string_view key, std::string message);
    const std::string& error() const { return error_; }
    std::string current_label() const { return fields.empty() ? "" : fields[static_cast<size_t>(current)].label; }
    std::string help() const { return fields.empty() ? "" : fields[static_cast<size_t>(current)].help; }
    int height() const;                            // lines needed to show everything
    int label_width = 20;

private:
    int offset_ = 0;
    std::string error_;
};

}  // namespace studium::ui
