#include "base/json.hpp"

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <unordered_map>

#include "base/error.hpp"

#include "base/text.hpp"

namespace studium {

namespace {

class Parser {
public:
    Parser(std::string_view s, bool strict, size_t values) : s_(s), strict_(strict), values_(values) {}

    Json document() {
        Json value = parse_value(0);
        skip();
        if (i_ != s_.size()) fail("conteúdo após o fim");
        return value;
    }

private:
    [[noreturn]] void fail(const char* why) const {
        throw Error(std::string("JSON inválido na posição ") + std::to_string(i_) + ": " + why);
    }
    void skip() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\n' || s_[i_] == '\t' || s_[i_] == '\r')) ++i_;
    }
    char peek() const { return i_ < s_.size() ? s_[i_] : '\0'; }
    bool literal(std::string_view word) {
        if (s_.substr(i_, word.size()) != word) return false;
        i_ += word.size();
        return true;
    }

    Json parse_value(int depth) {
        if (depth > 64) fail("aninhamento excessivo");
        if (++count_ > values_) fail("valores demais");
        skip();
        switch (peek()) {
            case '{': return parse_object(depth);
            case '[': return parse_array(depth);
            case '"': return Json(parse_string());
            case 't':
                if (literal("true")) return Json(true);
                break;
            case 'f':
                if (literal("false")) return Json(false);
                break;
            case 'n':
                if (literal("null")) return Json();
                break;
            default: return parse_number();
        }
        fail("valor desconhecido");
    }

    // Linear in the number of keys: a repeated key keeps its first place and its last value, as set() would,
    // without searching the members once per key (a crafted file with many keys would take minutes).
    Json parse_object(int depth) {
        std::vector<std::pair<std::string, Json>> members;
        std::unordered_map<std::string, size_t> index;
        ++i_;
        skip();
        if (peek() == '}') {
            ++i_;
            return Json::object();
        }
        while (true) {
            skip();
            if (peek() != '"') fail("chave esperada");
            std::string key = parse_string();
            skip();
            if (peek() != ':') fail("':' esperado");
            ++i_;
            Json value = parse_value(depth + 1);
            if (const auto [it, fresh] = index.try_emplace(key, members.size()); fresh)
                members.emplace_back(std::move(key), std::move(value));
            else if (strict_)
                fail("chave repetida");
            else
                members[it->second].second = std::move(value);
            skip();
            if (peek() == ',') {
                ++i_;
                continue;
            }
            if (peek() == '}') {
                ++i_;
                return Json::object(std::move(members));
            }
            fail("',' ou '}' esperado");
        }
    }

    Json parse_array(int depth) {
        Json out = Json::array();
        ++i_;
        skip();
        if (peek() == ']') {
            ++i_;
            return out;
        }
        while (true) {
            out.push(parse_value(depth + 1));
            skip();
            if (peek() == ',') {
                ++i_;
                continue;
            }
            if (peek() == ']') {
                ++i_;
                return out;
            }
            fail("',' ou ']' esperado");
        }
    }

    unsigned hex4() {
        if (i_ + 4 > s_.size()) fail("escape incompleto");
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s_[i_++];
            v <<= 4;
            if (c >= '0' && c <= '9')
                v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f')
                v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                v |= static_cast<unsigned>(c - 'A' + 10);
            else
                fail("escape inválido");
        }
        return v;
    }

    std::string parse_string() {
        std::string out;
        ++i_;
        while (true) {
            if (i_ >= s_.size()) fail("texto sem fim");
            const char c = s_[i_++];
            if (c == '"') {
                if (strict_ && !text::valid_utf8(out)) fail("texto fora do UTF-8");
                return out;
            }
            if (static_cast<unsigned char>(c) < 0x20) fail("controle em texto");
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i_ >= s_.size()) fail("escape incompleto");
            switch (s_[i_++]) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    char32_t code = hex4();
                    if (code >= 0xD800 && code < 0xDC00 && s_.substr(i_, 2) == "\\u") {
                        i_ += 2;
                        const unsigned low = hex4();
                        if (low < 0xDC00 || low > 0xDFFF) fail("par substituto inválido");
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                    } else if (code >= 0xD800 && code <= 0xDFFF) {
                        fail("substituto isolado");
                    }
                    text::encode(code, out);
                    break;
                }
                default: fail("escape desconhecido");
            }
        }
    }

    Json parse_number() {
        const size_t start = i_;
        if (peek() == '-') ++i_;
        auto digit = [&] { return i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9'; };
        if (!digit()) fail("valor desconhecido");
        if (s_[i_] == '0')
            ++i_;
        else
            while (digit()) ++i_;
        if (peek() == '.') {
            ++i_;
            if (!digit()) fail("fração inválida");
            while (digit()) ++i_;
        }
        if (peek() == 'e' || peek() == 'E') {
            ++i_;
            if (peek() == '+' || peek() == '-') ++i_;
            if (!digit()) fail("expoente inválido");
            while (digit()) ++i_;
        }
        return Json::number_literal(std::string(s_.substr(start, i_ - start)));
    }

    std::string_view s_;
    size_t i_ = 0;
    bool strict_ = false;
    size_t values_ = 0;
    size_t count_ = 0;
};

void quote(std::string_view s, std::string& out) {
    out += '"';
    for (const char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char escaped[8];
                    std::snprintf(escaped, sizeof escaped, "\\u%04x", static_cast<unsigned>(c));
                    out += escaped;
                } else {
                    out += c;
                }
        }
    }
    out += '"';
}

}  // namespace

Json Json::parse(std::string_view input) { return Parser(input, false, 4'000'000).document(); }

Json Json::parse_strict(std::string_view input, size_t values) { return Parser(input, true, values).document(); }

const Json* Json::find(std::string_view key) const {
    for (const auto& [name, value] : members_)
        if (name == key) return &value;
    return nullptr;
}

std::string Json::str(std::string_view key, std::string_view fallback) const {
    const Json* v = find(key);
    return v && v->kind_ == Kind::String ? v->text_ : std::string(fallback);
}

long long Json::num(std::string_view key, long long fallback) const {
    const Json* v = find(key);
    if (!v || v->kind_ != Kind::Number) return fallback;
    // An integer, whole and in range: "1.5", "1e3" or a number past the range of long long gives the fallback,
    // never a part of it.
    long long n = 0;
    const char* first = v->text_.data();
    const char* last = first + v->text_.size();
    const auto [end, error] = std::from_chars(first, last, n);
    return error == std::errc() && end == last ? n : fallback;
}

bool Json::flag(std::string_view key, bool fallback) const {
    const Json* v = find(key);
    return v && v->kind_ == Kind::Bool ? v->bool_ : fallback;
}

Json& Json::set(std::string_view key, Json value) {
    kind_ = Kind::Object;
    for (auto& [name, existing] : members_) {
        if (name == key) {
            existing = std::move(value);
            return *this;
        }
    }
    members_.emplace_back(std::string(key), std::move(value));
    return *this;
}

void Json::erase(std::string_view key) {
    for (size_t i = 0; i < members_.size(); ++i) {
        if (members_[i].first == key) {
            members_.erase(members_.begin() + static_cast<long>(i));
            return;
        }
    }
}

void Json::write(std::string& out, int indent, int depth) const {
    const auto newline = [&](int level) {
        if (indent <= 0) return;
        out += '\n';
        out.append(static_cast<size_t>(indent * level), ' ');
    };
    switch (kind_) {
        case Kind::Null: out += "null"; return;
        case Kind::Bool: out += bool_ ? "true" : "false"; return;
        case Kind::Number: out += text_; return;
        case Kind::String: quote(text_, out); return;
        case Kind::Array:
            if (items_.empty()) {
                out += "[]";
                return;
            }
            out += '[';
            for (size_t i = 0; i < items_.size(); ++i) {
                if (i) out += indent > 0 ? "," : ", ";
                newline(depth + 1);
                items_[i].write(out, indent, depth + 1);
            }
            newline(depth);
            out += ']';
            return;
        case Kind::Object:
            if (members_.empty()) {
                out += "{}";
                return;
            }
            out += '{';
            for (size_t i = 0; i < members_.size(); ++i) {
                if (i) out += indent > 0 ? "," : ", ";
                newline(depth + 1);
                quote(members_[i].first, out);
                out += ": ";
                members_[i].second.write(out, indent, depth + 1);
            }
            newline(depth);
            out += '}';
            return;
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    write(out, indent, 0);
    return out;
}

}  // namespace studium
