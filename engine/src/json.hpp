// JSON texts in and out.
//
// `Json` is one value of any kind. Asking it for something it is not gives nothing, an empty list or null, never an
// error, because profiles leave out a lot.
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
