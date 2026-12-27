// A panel fills the body of the screen. The frame around it (code, title, date, command line, keys,
// status) belongs to the application and is identical everywhere: a panel cannot draw it, change it or forget it.
// How to create one: docs/DESIGN.md, section 9, and src/panels/_modelo.cpp.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "term/canvas.hpp"
#include "term/key.hpp"

namespace studium {

class App;

struct KeyHint {
    std::string key;     // "F5"
    std::string letter;  // "6": shown instead when the footer is configured for letters
    std::string label;   // "Calendário"
};

class Panel {
public:
    explicit Panel(App& application) : app(application) {}
    virtual ~Panel() = default;
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;

    virtual int code() const = 0;           // 120 is shown as STU120
    virtual std::string title() const = 0;  // sentence case; the frame sets the capitals
    virtual void draw(Area body) = 0;
    virtual bool key(const Key&) { return false; }     // false lets the application handle it
    virtual std::vector<KeyHint> hints() const = 0;    // function keys of this panel
    virtual std::string status() const { return {}; }  // zone and position: "AGENDA 2/7"
    virtual std::string help() const { return {}; }    // message line when there is no message
    virtual std::vector<std::pair<std::string, std::string>> guide() const { return {}; }  // keys for the help panel
    // What the fields and columns of the screen mean, as label and explanation: listed by STU091, and shown on the
    // message line while the cursor is on one of them.
    virtual std::vector<std::pair<std::string, std::string>> fields() const { return {}; }
    virtual bool typing() const { return false; }  // the panel is receiving text
    virtual void refresh() {}                      // data changed on disk
    // The session (ORD-007): the identity of the row chosen (an identifier, a key, a path; never a text of the
    // research), and choosing it again on the next start. False when it is no longer there.
    virtual std::string place() const { return {}; }
    virtual bool restore(std::string_view) { return false; }

protected:
    App& app;
};

}  // namespace studium
