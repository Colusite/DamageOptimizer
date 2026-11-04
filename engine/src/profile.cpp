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

Accessory read_accessory(const Game& game, int item, const Json& attributes, int contacts) {
    auto count = [&](std::string_view name) { return attributes[name].number_or_0(); };
    const Item& facts = game.item(item);
    const AccessoryEffect& effect = facts.accessory;
    Accessory out = new_accessory(game, item);
    out.is_recombobulated = count("rarity_upgrades") > 0.0 && facts.can_recombobulate;
    out.is_enriched       = attributes.find("talisman_enrichment") != nullptr;
    out.digits            = effect.max_digits > 0 ? digits_of(count("blood_god_kills")) : 0;
    for (const char* name : { "upgradedRarity", "pandora-rarity" }) {
        const std::string* rarity = attributes[name].text();
        if (rarity) out.base_rarity = kind_named<Rarity>(*rarity).value_or(out.base_rarity);
    }
    if (effect.rarity_counter) {
        for (int n = 0; n < std::min(digits_of(count(*effect.rarity_counter)), effect.max_rarity_steps); n++)
            out.base_rarity = raised(out.base_rarity);
    }
    // Enrichments only fit on Legendary and better, so one on a lower item means it has grown since
    while (out.is_enriched && out.rarity() < game.tuning.enriched_from_rarity) out.base_rarity = raised(out.base_rarity);
    out.extra_power = std::floor(effect.power_per_contact * contacts);
    return out;
}

// Only the best accessory of each family counts
std::vector<Accessory> best_of_each_family(const Game& game, const std::vector<Accessory>& all) {
    auto value = [](const Accessory& a) { return std::tuple(a.rarity(), a.is_recombobulated, a.is_enriched, a.digits); };
    std::vector<Accessory> out;
    for (const Accessory& one : all) {
        if (game.ignored_accessories[one.item]) continue;
        auto same = std::ranges::find_if(out, [&](const Accessory& a) { return a.item == one.item || (game.hats[a.item] && game.hats[one.item]); });
        if (same == out.end()) out.push_back(one);
        else if (value(one) > value(*same)) *same = one;
    }
    std::vector<int> kept;
    for (const Accessory& own : out) kept.push_back(own.item);
    std::erase_if(out, [&](const Accessory& a) {
        return std::ranges::any_of(game.better_accessories[a.item], [&](int better) { return contains(kept, better); });
    });
    return out;
}

std::optional<PetChoice> read_pet(const Game& game, const Json& from) {
    const std::string* id = from["type"].text();
    const std::string* tier = from["tier"].text();
    const std::string* held = from["heldItem"].text();
    if (!id || !tier) return std::nullopt;
    std::optional<int> pet = find_id(game.pets, *id);
    std::optional<Rarity> rarity = kind_named<Rarity>(*tier);
    if (!pet || !rarity) return std::nullopt;
    return PetChoice{ *pet, *rarity, held ? find_id(game.pet_items, *held) : std::nullopt };
}

// ─── The rest of the profile ─────────────────────────────────────────────────

// Everything in inventories, bags and wardrobes
void read_items(const Game& game, const Json& member, const std::vector<const Json*>& items, Profile& out) {
    int contacts = count_of(member["nether_island_player_data"]["abiphone"]["active_contacts"].list());
    std::vector<Accessory> accessories;
    auto add_pet = [&](const Json& from) { if (std::optional<PetChoice> pet = read_pet(game, from)) out.account.pets.push_back(*pet); };
    for (const Json& pet : member["pets_data"]["pets"].list()) add_pet(pet);

    for (const Json* attributes : items) {
        const std::string* id = (*attributes)["id"].text();
        if (!id) continue;
        if (std::optional<int> n = find_id(game.ability_items, *id)) out.account.ability_items |= 1u << *n;
        if (*id == "PET") {
            const std::string* info = (*attributes)["petInfo"].text();
            try { if (info) add_pet(Json::parse(*info)); } catch (const JsonError&) { /* one unreadable pet does not matter */ }
            continue;
        }
        std::optional<int> item = game.find_item(*id);
        if (!item) continue;
        if (game.item(*item).kind == ItemKind::Accessory) { accessories.push_back(read_accessory(game, *item, *attributes, contacts)); continue; }
        OwnedPiece owned = read_piece(game, *item, count_of(out.pieces), *attributes);
        // Worn wardrobe sets are listed twice
        if (!out.piece_with_key(owned.key)) out.pieces.push_back(std::move(owned));
    }
    out.account.bag = best_of_each_family(game, accessories);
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
    read_items(game, member, items, out);

    return out;
}
