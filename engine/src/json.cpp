#include "json.hpp"

#include <charconv>
#include <cmath>

// ─── Asking ──────────────────────────────────────────────────────────────────

const Json::List& Json::list() const {
    static const List EMPTY;
    const List* own = std::get_if<List>(&value);
    return own ? *own : EMPTY;
}

const Json::Object& Json::object() const {
    static const Object EMPTY;
    const Object* own = std::get_if<Object>(&value);
    return own ? *own : EMPTY;
}

const Json* Json::find(std::string_view name) const {
    const Object& fields = object();
    auto found = fields.find(name);
    return found == fields.end() ? nullptr : &found->second;
}

static const Json NOTHING;

const Json& Json::operator[](std::string_view name) const {
    const Json* found = find(name);
    return found ? *found : NOTHING;
}

const Json& Json::at(int n) const { return n >= 0 && n < count_of(list()) ? list()[n] : NOTHING; }

void Json::set(std::string_view name, Json field) {
    if (!is_object()) value = Object();
    std::get<Object>(value).insert_or_assign(std::string(name), std::move(field));
}

void Json::push(Json one) {
    if (!is_list()) value = List();
    std::get<List>(value).push_back(std::move(one));
}

// ─── Text to values ──────────────────────────────────────────────────────────

namespace {

constexpr int MOST_LEVELS = 128; // lists and objects inside each other

class Parser {
public:
    explicit Parser(std::string_view text) : text(text) {}

    Json whole_text() {
        Json out = value(0);
        skip_spaces();
        if (at != text.size()) fail("has something after its end");
        return out;
    }

private:
    std::string_view text;
    size_t at = 0;

    [[noreturn]] void fail(std::string_view what) const { throw JsonError(join("JSON ", what, " at character ", static_cast<int>(at))); }

    void skip_spaces() { while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\r' || text[at] == '\t')) at++; }
    char next() const { return at < text.size() ? text[at] : '\0'; }
    bool take(char wanted) {
        skip_spaces();
        if (next() != wanted) return false;
        at++;
        return true;
    }
    void need(char wanted) { if (!take(wanted)) fail(join("needs a ", std::string_view(&wanted, 1))); }

    Json word(std::string_view word, Json meaning) {
        if (text.substr(at, word.size()) != word) fail("has an unknown word");
        at += word.size();
        return meaning;
    }

    Json value(int level) {
        if (level > MOST_LEVELS) fail("is nested too deeply");
        skip_spaces();
        switch (next()) {
            case '{': return object(level);
            case '[': return list(level);
            case '"': return string();
            case 't': return word("true", true);
            case 'f': return word("false", false);
            case 'n': return word("null", nullptr);
            default:  return number();
        }
    }

    Json object(int level) {
        need('{');
        Json::Object out;
        if (take('}')) return out;
        do {
            skip_spaces();
            std::string name = string();
            need(':');
            out.insert_or_assign(std::move(name), value(level + 1));
        } while (take(','));
        need('}');
        return out;
    }

    Json list(int level) {
        need('[');
        Json::List out;
        if (take(']')) return out;
        do { out.push_back(value(level + 1)); } while (take(','));
        need(']');
        return out;
    }

    Json number() {
        double out = 0.0;
        auto [end, problem] = std::from_chars(text.data() + at, text.data() + text.size(), out);
        // `inf` and `nan` are numbers for from_chars but not in JSON
        bool is_start = next() == '-' || (next() >= '0' && next() <= '9');
        if (!is_start || problem != std::errc() || !std::isfinite(out)) fail("has an unknown value");
        at = static_cast<size_t>(end - text.data());
        return out;
    }

    int hex4() {
        int out = 0;
        if (at + 4 > text.size()) fail("ends inside a text");
        auto [end, problem] = std::from_chars(text.data() + at, text.data() + at + 4, out, 16);
        if (problem != std::errc() || end != text.data() + at + 4) fail("has a wrong \\u");
        at += 4;
        return out;
    }

    // One character written as \uXXXX, or as two of them for everything above 0xFFFF
    void add_unicode(std::string& to) {
        int code = hex4();
        if (code >= 0xD800 && code < 0xDC00 && text.substr(at, 2) == "\\u") {
            at += 2;
            int low = hex4();
            code = low >= 0xDC00 && low < 0xE000 ? 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00) : 0xFFFD;
        }
        if (code >= 0xD800 && code < 0xE000) code = 0xFFFD;
        auto add = [&](int byte) { to += static_cast<char>(byte); };
        if (code < 0x80)         { add(code); }
        else if (code < 0x800)   { add(0xC0 | code >> 6); add(0x80 | (code & 0x3F)); }
        else if (code < 0x10000) { add(0xE0 | code >> 12); add(0x80 | (code >> 6 & 0x3F)); add(0x80 | (code & 0x3F));
        } else {
            add(0xF0 | code >> 18);
            add(0x80 | (code >> 12 & 0x3F));
            add(0x80 | (code >> 6 & 0x3F));
            add(0x80 | (code & 0x3F));
        }
    }

    std::string string() {
        if (next() != '"') fail("needs a text");
        at++;
        std::string out;
        while (true) {
            size_t end = text.find_first_of("\"\\", at);
            if (end == std::string_view::npos) fail("ends inside a text");
            out += text.substr(at, end - at);
            at = end + 1;
            if (text[end] == '"') return out;
            char escaped = next();
            at++;
            switch (escaped) {
                case '"': case '\\': case '/': out += escaped; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': add_unicode(out); break;
                default:  fail("has an unknown \\");
            }
        }
    }
};

// ─── Values to text ──────────────────────────────────────────────────────────

void write_text(const std::string& from, std::string& to) {
    constexpr std::string_view HEX = "0123456789abcdef";
    to += '"';
    for (char c : from) {
        if (c == '"' || c == '\\') { to += '\\'; to += c; }
        else if (static_cast<unsigned char>(c) < 0x20) { to += "\\u00"; to += HEX[c >> 4]; to += HEX[c & 15]; }
        else { to += c; }
    }
    to += '"';
}

void write(const Json& from, std::string& to) {
    if (from.is_null()) {
        to += "null";
    } else if (const bool* flag = from.flag()) {
        to += *flag ? "true" : "false";
    } else if (const std::string* text = from.text()) {
        write_text(*text, to);
    } else if (std::optional<double> number = from.number()) {
        // JSON has no way to write infinity or "not a number"
        if (!std::isfinite(*number)) { to += "null"; return; }
        char digits[32];
        to.append(digits, std::to_chars(digits, digits + sizeof digits, *number).ptr);
    } else if (from.is_object()) {
        to += '{';
        for (const auto& [name, field] : from.object()) {
            if (to.back() != '{') to += ',';
            write_text(name, to);
            to += ':';
            write(field, to);
        }
        to += '}';
    } else {
        to += '[';
        for (const Json& one : from.list()) {
            if (&one != &from.list().front()) to += ',';
            write(one, to);
        }
        to += ']';
    }
}

} // namespace

Json Json::parse(std::string_view text) { return Parser(text).whole_text(); }

std::string Json::to_text() const {
    std::string out;
    write(*this, out);
    return out;
}
