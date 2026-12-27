// The panels that are forms (DESIGN 6.7): what they all do with the keys, the footer and the guide, and the fields they
// are made of. Each form lives beside the panels of its module: STU001 in home, STU103 in overview, STU108 in
// contribuicoes, STU020 and STU021 in configuracao, STU1m1 in module, STU161 and STU163 in agenda.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/app.hpp"
#include "base/date.hpp"
#include "panels/common.hpp"
#include "ui/form.hpp"

namespace studium::panels {

using ui::Form;
using ui::FormField;

inline FormField text_field(std::string key, std::string label, int width, std::string help, std::string section = {}) {
    FormField f;
    f.key = std::move(key);
    f.label = std::move(label);
    f.width = width;
    f.help = std::move(help);
    f.section = std::move(section);
    return f;
}

inline FormField choice_field(std::string key, std::string label, int width,
                              std::vector<std::pair<std::string, std::string>> options, std::string help,
                              std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), width, std::move(help), std::move(section));
    f.kind = FormField::Choice;
    f.options = std::move(options);
    return f;
}

inline FormField fixed_field(std::string key, std::string label, std::string value, std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), 0, {}, std::move(section));
    f.kind = FormField::Fixed;
    f.edit.set(std::move(value));
    return f;
}

inline FormField toggle_field(std::string key, std::string label, bool on, std::string help, std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), 5, std::move(help), std::move(section));
    f.kind = FormField::Toggle;
    f.option = on;
    return f;
}

inline FormField action_of(std::string key, std::string label, std::string verb, std::string help,
                           std::string section = {}) {
    FormField f = text_field(std::move(key), std::move(label), 0, std::move(help), std::move(section));
    f.kind = FormField::Action;
    f.verb = std::move(verb);
    return f;
}

// Shows how a typed date was understood, while it is typed.
inline std::function<std::pair<std::string, Ink>(const Form&)> date_echo(App& app, std::string key, bool countdown,
                                                                         std::string when_empty) {
    return [&app, key = std::move(key), countdown,
            when_empty = std::move(when_empty)](const Form& form) -> std::pair<std::string, Ink> {
        const std::string typed = form.value(key);
        if (typed.empty()) return {when_empty, Ink::Muted};
        const auto d = Date::parse(typed, app.today());
        if (!d) return {"data não reconhecida", Ink::Alert};
        std::string out = d->br() + ", " + std::string(weekday_name(d->weekday()));
        if (countdown) out += ", " + remaining(*d, app.today());
        return {out, Ink::Label};
    };
}

// Behaviour common to all forms.
class FormPanel : public Panel {
public:
    explicit FormPanel(App& a) : Panel(a) {}

    std::vector<KeyHint> hints() const override { return form_hints(action()); }
    std::vector<std::pair<std::string, std::string>> guide() const override {
        return form_guide("grava de qualquer campo");
    }
    std::vector<std::pair<std::string, std::string>> fields() const override { return form_.explained(); }
    std::string status() const override {
        // Fixed fields are read, not filled: the count is of what can be answered.
        int here = 0, total = 0;
        for (size_t i = 0; i < form_.fields.size(); ++i) {
            if (form_.fields[i].kind == ui::FormField::Fixed) continue;
            ++total;
            if (static_cast<int>(i) <= form_.current) ++here;
        }
        return "CAMPO " + std::to_string(std::max(here, 1)) + "/" + std::to_string(total);
    }
    std::string help() const override { return form_.help(); }
    bool typing() const override { return true; }

    void draw(Area a) override {
        form_.draw(a, [this](int i) { form_.current = i; });
    }

    bool key(const Key& k) override {
        switch (form_.handle(k)) {
            case Form::Event::Handled: return true;
            case Form::Event::Cancel: app.back(); return true;
            case Form::Event::Submit:
                submit();
                // Narrow windows have no room beside the field; the message line always has.
                if (!form_.error().empty()) app.say(Tone::Error, form_.current_label() + ": " + form_.error() + ".");
                return true;
            case Form::Event::Action: act(form_.current_key()); return true;
            case Form::Event::Ignored: return false;
        }
        return false;
    }

protected:
    virtual std::string action() const { return "Gravar"; }
    virtual void submit() = 0;
    virtual void act(const std::string&) {}  // Enter on an action field

    // Reads a date field; false (with the reason beside it) when it cannot be understood.
    bool date(std::string_view key, std::optional<Date>& out) {
        const std::string typed = form_.value(key);
        if (typed.empty()) {
            out.reset();
            return true;
        }
        out = Date::parse(typed, app.today());
        if (!out) form_.fail(key, "use 30/06/2027, 30 jun, +180d ou +26s");
        return out.has_value();
    }

    Form form_;
};

}  // namespace studium::panels
