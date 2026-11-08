// Small helpers for lists, texts and variants that the standard library has no short form for.
#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// ─── Lists ───────────────────────────────────────────────────────────────────

template <typename List> constexpr int count_of(const List& list) { return static_cast<int>(list.size()); }

template <typename List, typename T> constexpr bool contains(const List& list, const T& wanted) {
    for (const auto& one : list) { if (one == wanted) return true; }
    return false;
}

// The place of something with this id in one of the lists of `Game`
template <typename T> std::optional<int> find_id(const std::vector<T>& list, std::string_view id) {
    for (int n = 0; n < count_of(list); n++) { if (list[n].id == id) return n; }
    return std::nullopt;
}

// Highest value first. Equal ones keep their order.
template <typename List, typename ValueOf> void sort_highest_first(List& list, ValueOf value_of) {
    std::stable_sort(list.begin(), list.end(), [&](const auto& a, const auto& b) { return value_of(a) > value_of(b); });
}

// One bit per loadout, power, gem slot and so on
template <typename Bits> constexpr bool has_bit(Bits bits, int n) { return (bits >> n & 1) != 0; }

// ─── Numbers ─────────────────────────────────────────────────────────────────

// Cuts off the decimals. Negative numbers and nonsense from outside become 0, too large ones the largest.
inline int whole(double value) {
    constexpr double MOST = 2'147'483'647.0;
    if (!(value > 0.0)) return 0;
    return value >= MOST ? static_cast<int>(MOST) : static_cast<int>(value);
}

// Something has a price only when every part of it has one
inline std::optional<double> plus(std::optional<double> a, std::optional<double> b) {
    if (!a || !b) return std::nullopt;
    return *a + *b;
}
inline std::optional<double> times(std::optional<double> price, double amount) {
    if (!price) return std::nullopt;
    return *price * amount;
}

// ─── Texts ───────────────────────────────────────────────────────────────────

inline void add_part(std::string& to, std::string_view part) { to += part; }
inline void add_part(std::string& to, int part) { to += std::to_string(part); }

// join("star:", id, ":", 5) is "star:HYPERION:5"
template <typename... Parts> std::string join(const Parts&... parts) {
    std::string out;
    (add_part(out, parts), ...);
    return out;
}

inline std::string lower_case(std::string text) {
    for (char& c : text) { if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); }
    return text;
}
inline std::string upper_case(std::string text) {
    for (char& c : text) { if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A'); }
    return text;
}

// ─── Variants ────────────────────────────────────────────────────────────────

template <typename... Cases> struct AllCases : Cases... { using Cases::operator()...; };

// A switch over the types of a variant, with one lambda per type. It does not compile when a type is forgotten.
template <typename Variant, typename... Cases> decltype(auto) match(Variant&& value, Cases... cases) {
    return std::visit(AllCases<Cases...>{ cases... }, std::forward<Variant>(value));
}
