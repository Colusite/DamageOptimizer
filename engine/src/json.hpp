// JSON texts in and out.
//
// `Json` is one value of any kind. Asking it for something it is not gives nothing, an empty list or null, never an
// error, because profiles leave out a lot. The game files and questions from the page must be complete, so those are read
// with `Fields`, which throws a JsonError that names the field.
#pragma once

#include "helpers.hpp"
#include "kinds.hpp"

#include <concepts>
#include <initializer_list>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

struct JsonError : std::runtime_error { using std::runtime_error::runtime_error; };

class Json {
public:
    using List   = std::vector<Json>;
    using Object = std::map<std::string, Json, std::less<>>; // sorted by name

    Json() = default;                                         // null
    Json(std::nullptr_t) {}
    Json(bool value) : value(value) {}
    Json(const char* text) : value(std::string(text)) {}
    Json(std::string_view text) : value(std::string(text)) {}
    Json(std::string text) : value(std::move(text)) {}
    Json(List list) : value(std::move(list)) {}
    Json(Object object) : value(std::move(object)) {}
    template <typename Number> requires std::is_arithmetic_v<Number> Json(Number number) : value(static_cast<double>(number)) {}
    template <typename Kind> requires std::is_enum_v<Kind> Json(Kind kind) : Json(name_of(kind)) {}
    template <typename T> Json(const std::optional<T>& maybe) { if (maybe) *this = Json(*maybe); }
    template <typename T> Json(const std::vector<T>& list) : value(List(list.begin(), list.end())) {}
    template <typename T> Json(const T*) = delete;            // would become a bool

    static Json parse(std::string_view text);                 // throws a JsonError
    std::string to_text() const;

    bool is_null()   const { return std::holds_alternative<std::nullptr_t>(value); }
    bool is_text()   const { return std::holds_alternative<std::string>(value); }
    bool is_list()   const { return std::holds_alternative<List>(value); }
    bool is_object() const { return std::holds_alternative<Object>(value); }

    // Null, or empty, when it is something else
    const bool*           flag()   const { return std::get_if<bool>(&value); }
    const std::string*    text()   const { return std::get_if<std::string>(&value); }
    std::optional<double> number() const { const double* own = std::get_if<double>(&value); return own ? std::optional(*own) : std::nullopt; }
    double                number_or_0() const { return number().value_or(0.0); }
    const List&           list()   const;
    const Object&         object() const;

    const Json* find(std::string_view name) const;            // null when there is no such field
    const Json& operator[](std::string_view name) const;      // a null value when there is no such field
    const Json& at(int n) const;

    void set(std::string_view name, Json field);              // turns anything that is no object into one
    void push(Json one);

    bool operator==(const Json&) const = default;

private:
    std::variant<std::nullptr_t, bool, double, std::string, List, Object> value = nullptr;
};

// ─── Writing ─────────────────────────────────────────────────────────────────

struct JsonField { std::string_view name; mutable Json value; };

// json_of({ { "kind", "STAR" }, { "to", 5 } })
inline Json json_of(std::initializer_list<JsonField> fields) {
    Json::Object out;
    for (const JsonField& field : fields) out.insert_or_assign(std::string(field.name), std::move(field.value));
    return Json(std::move(out));
}

// ─── Reading what has to be complete ─────────────────────────────────────────

// The fields of one object
class Fields {
public:
    explicit Fields(const Json& json) : json(json) { if (!json.is_object()) throw JsonError("is not an object"); }

    template <typename T> void need(std::string_view name, T& out) const {
        const Json* found = json.find(name);
        if (!found) throw JsonError(join(name, " is missing"));
        read_named(name, *found, out);
    }
    // Leaves `out` alone when the field is missing
    template <typename T> void take(std::string_view name, T& out) const { if (const Json* found = json.find(name)) read_named(name, *found, out); }

private:
    const Json& json;

    template <typename T> static void read_named(std::string_view name, const Json& from, T& out) {
        try { read_json(from, out); } catch (const JsonError& e) { throw JsonError(join(name, ": ", e.what())); }
    }
};

inline void read_json(const Json& json, Json& out) { out = json; }
inline void read_json(const Json& json, bool& out) {
    if (!json.flag()) throw JsonError("is not true or false");
    out = *json.flag();
}
inline void read_json(const Json& json, double& out) {
    if (!json.number()) throw JsonError("is not a number");
    out = *json.number();
}
inline void read_json(const Json& json, std::string& out) {
    if (!json.text()) throw JsonError("is not a text");
    out = *json.text();
}
// None of the whole numbers may be negative
inline void read_json(const Json& json, int& out) {
    double number = json.number().value_or(-1.0);
    if (number < 0.0 || whole(number) != number) throw JsonError("is not a whole number");
    out = whole(number);
}
template <typename Kind> requires std::is_enum_v<Kind> void read_json(const Json& json, Kind& out) {
    std::optional<Kind> kind = json.text() ? kind_named<Kind>(*json.text()) : std::nullopt;
    if (!kind) throw JsonError(join("does not know ", json.to_text()));
    out = *kind;
}
// Every struct with a `void read(const Fields& in)`
template <typename T>
    requires requires(T& one, const Fields& in) { one.read(in); }
void read_json(const Json& json, T& out) {
    out.read(Fields(json));
}

template <typename T> void read_json(const Json& json, std::optional<T>& out) {
    if (json.is_null()) { out.reset(); return; }
    read_json(json, out.emplace());
}
template <typename T> void read_json(const Json& json, std::vector<T>& out) {
    if (!json.is_list()) throw JsonError("is not a list");
    out.clear();
    for (const Json& one : json.list()) read_json(one, out.emplace_back());
}
template <typename A, typename B> void read_json(const Json& json, std::pair<A, B>& out) {
    if (json.list().size() != 2) throw JsonError("is not a pair");
    read_json(json.at(0), out.first);
    read_json(json.at(1), out.second);
}
template <typename Key, typename T> void read_json(const Json& json, std::map<Key, T>& out) {
    if (!json.is_object()) throw JsonError("is not an object");
    out.clear();
    for (const auto& [name, value] : json.object()) {
        Key key;
        read_json(Json(name), key);
        try { read_json(value, out[key]); } catch (const JsonError& e) { throw JsonError(join(name, ": ", e.what())); }
    }
}
