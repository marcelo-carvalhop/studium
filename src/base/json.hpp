// Minimal JSON value with ordered keys. Unknown keys survive a read/write cycle.
#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace studium {

class Json {
public:
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(bool v) : kind_(Kind::Bool), bool_(v) {}
    Json(int v) : Json(static_cast<long long>(v)) {}
    Json(long v) : Json(static_cast<long long>(v)) {}
    Json(long long v) : kind_(Kind::Number), text_(std::to_string(v)) {}
    Json(const char* v) : kind_(Kind::String), text_(v) {}
    Json(std::string v) : kind_(Kind::String), text_(std::move(v)) {}
    Json(std::string_view v) : kind_(Kind::String), text_(v) {}

    static Json number_literal(std::string v) {
        Json j;
        j.kind_ = Kind::Number;
        j.text_ = std::move(v);
        return j;
    }  // parser validates JSON grammar
    static Json array() {
        Json j;
        j.kind_ = Kind::Array;
        return j;
    }
    static Json object() {
        Json j;
        j.kind_ = Kind::Object;
        return j;
    }
    // An object from members whose keys are already unique, in linear time: what the parser builds.
    static Json object(std::vector<std::pair<std::string, Json>> members) {
        Json j = object();
        j.members_ = std::move(members);
        return j;
    }

    // Throws Error with a short reason. Never more than 64 levels deep nor more than 4 million values; a lone
    // UTF-16 surrogate in an escape is refused (it would become bytes that are not UTF-8). A repeated key keeps
    // its last value.
    static Json parse(std::string_view input);
    // For what Studium checks before trusting it (a copy's manifest, the origin, the keys, a journal, the
    // configuration): the same, and a repeated key, text that is not UTF-8 or more than `values` values are
    // refused, never resolved one way or another.
    static Json parse_strict(std::string_view input, size_t values = 500'000);
    std::string dump(int indent = 2) const;

    Kind kind() const { return kind_; }
    bool is_object() const { return kind_ == Kind::Object; }
    bool has(std::string_view key) const { return find(key) != nullptr; }
    const Json* find(std::string_view key) const;

    std::string str(std::string_view key, std::string_view fallback = {}) const;
    long long num(std::string_view key, long long fallback = 0) const;
    bool flag(std::string_view key, bool fallback = false) const;

    Json& set(std::string_view key, Json value);
    void erase(std::string_view key);
    void push(Json value) { items_.push_back(std::move(value)); }

    const std::vector<Json>& items() const { return items_; }
    const std::vector<std::pair<std::string, Json>>& members() const { return members_; }
    const std::string& text() const { return text_; }
    bool boolean() const { return bool_; }

private:
    void write(std::string& out, int indent, int depth) const;

    Kind kind_ = Kind::Null;
    bool bool_ = false;
    std::string text_;  // string value, or the literal of a number
    std::vector<Json> items_;
    std::vector<std::pair<std::string, Json>> members_;
};

}  // namespace studium
