#include "profile.hpp"

#include "helpers.hpp"
#include "upgrades.hpp"

#include <charconv>
#include <cmath>
#include <tuple>

const OwnedPiece* Profile::piece_with_uid(int uid) const {
    for (const OwnedPiece& own : pieces) { if (own.piece.uid == uid) return &own; }
    return nullptr;
}
const OwnedPiece* Profile::piece_with_key(std::string_view key) const {
    for (const OwnedPiece& own : pieces) { if (own.key == key) return &own; }
    return nullptr;
}

namespace {

// ─── Items ───────────────────────────────────────────────────────────────────

// Every item below an object, wherever it is
void collect_items(const Json& from, std::vector<const Json*>& out) {
    for (const Json& item : from.list()) { if (item.find("id")) out.push_back(&item); }
    for (const auto& [_, child] : from.object()) collect_items(child, out);
}

// "Withered" and "withered_" are the same reforge
bool has_same_letters(std::string_view a, std::string_view b) {
    auto letters = [](std::string_view text) {
        std::string out;
        for (char c : lower_case(std::string(text))) { if (c >= 'a' && c <= 'z') out += c; }
        return out;
    };
    return letters(a) == letters(b);
}

template <typename T> std::optional<int> find_by_letters(const std::vector<T>& list, std::string_view id) {
    for (int n = 0; n < count_of(list); n++) { if (has_same_letters(list[n].id, id)) return n; }
    return std::nullopt;
}

void read_gems(const Game& game, const Json& attributes, Piece& piece) {
    const Json& gems = attributes["gems"];
    std::map<std::string, int> seen;
    const std::vector<GemSlot>& slots = game.item(piece.item).gem_slots;
    for (int n = 0; n < count_of(slots); n++) {
        const std::string& slot = slots[n].kind;
        std::string key = join(slot, "_", seen[slot]++);
        if (contains(gems["unlocked_slots"].list(), Json(key))) piece.open_slots |= 1 << n;
        const Json& gem = gems[key];
        const std::string* quality = gem.text() ? gem.text() : gem["quality"].text();
        if (!quality) continue;
        const std::string* kind = gems[join(key, "_gem")].text();
        std::string id = join(*quality, "_", kind ? *kind : slot, "_GEM");
        piece.open_slots |= 1 << n;
        piece.gems[n] = static_cast<uint8_t>(find_id(game.gems, id).value_or(OTHER_GEM));
    }
}

OwnedPiece read_piece(const Game& game, int item, int uid, const Json& attributes) {
    auto count = [&](std::string_view name) { return attributes[name].number_or_0(); };
    const Item& facts = game.item(item);
    OwnedPiece out;
    Piece& piece = out.piece;
    piece = new_piece(game, item, uid);

    out.stars = whole(std::max(count("upgrade_level"), count("dungeon_item_level")));
    piece.is_dungeon_item  |= count("dungeon_item") > 0.0;
    piece.master_stars      = std::clamp(out.stars - FULL_STARS, 0, FULL_MASTER_STARS);
    piece.is_recombobulated = count("rarity_upgrades") > 0.0;
    piece.potato_books      = std::min(whole(count("hot_potato_count")), FULL_POTATO_BOOKS);
    piece.has_art_of_war    = count("art_of_war_count") > 0.0;
    const Json& scrolls = attributes["ability_scroll"];
    piece.has_scrolls = scrolls.list().size() >= 3 || contains(scrolls.list(), Json("ULTIMATE_WITHER_SCROLL"));
    if (!facts.tiered_stats.empty()) {
        piece.tier      = std::clamp(whole(count("item_tier")), 1, count_of(facts.tiered_stats));
        piece.boost_pct = std::min(whole(count("baseStatBoostPercentage")), 100);
    }
    if (const std::string* reforge = attributes["modifier"].text()) piece.reforge = find_by_letters(game.reforges, *reforge).value_or(NO_REFORGE);
    read_gems(game, attributes, piece);
    for (const auto& [name, level] : attributes["enchantments"].object()) {
        out.enchants.emplace_back(lower_case(name), whole(level.number_or_0()));
        const auto& [id, own_level] = out.enchants.back();
        if (std::optional<int> n = game.find_enchant(id))
            piece.enchants[*n] = static_cast<uint8_t>(std::min(own_level, count_of(game.enchants[*n].levels)));
    }
    const std::string* uuid = attributes["uuid"].text();
    out.key = uuid ? *uuid : join(facts.id, "#", uid);
    return out;
}

// ─── The rest of the profile ─────────────────────────────────────────────────

// Everything in inventories, bags and wardrobes
void read_items(const Game& game, const std::vector<const Json*>& items, Profile& out) {

    for (const Json* attributes : items) {
        const std::string* id = (*attributes)["id"].text();
        if (!id) continue;
        std::optional<int> item = game.find_item(*id);
        if (!item || game.item(*item).kind == ItemKind::Accessory) continue;
        OwnedPiece owned = read_piece(game, *item, count_of(out.pieces), *attributes);
        // Worn wardrobe sets are listed twice
        if (!out.piece_with_key(owned.key)) out.pieces.push_back(std::move(owned));
    }
}

} // namespace

// ─── All of it ───────────────────────────────────────────────────────────────

Profile read_profile(const Game& game, Class of, const Json& profile, const std::string& uuid) {
    const Json& member = profile["members"][uuid];
    if (!member.is_object()) throw JobError(NO_PROFILE);
    std::vector<const Json*> items;
    collect_items(member["inventory"], items);
    collect_items(member["loadout"], items);
    if (items.empty()) throw JobError(INVENTORY_HIDDEN);

    Profile out;
    out.player.of = of;
    read_items(game, items, out);

    return out;
}
