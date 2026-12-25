#include "profile.hpp"

#include "helpers.hpp"
#include "upgrades.hpp"

#include <charconv>
#include <cmath>
#include <tuple>

constexpr int    HIDDEN_COLLECTIONS     = 90;
constexpr double HIDDEN_GOLD_COLLECTION = 100'000'000.0;
constexpr int    CLASS_LEVEL_LIMIT      = 50;
constexpr int    USUAL_SKILL_LIMIT      = 60;

const OwnedPiece* Profile::piece_with_uid(int uid) const {
    for (const OwnedPiece& own : pieces) { if (own.piece.uid == uid) return &own; }
    return nullptr;
}
const OwnedPiece* Profile::piece_with_key(std::string_view key) const {
    for (const OwnedPiece& own : pieces) { if (own.key == key) return &own; }
    return nullptr;
}

namespace {

// ─── Levels ──────────────────────────────────────────────────────────────────

// For tables that say how much each single level needs
int level_of(const std::vector<double>& table, double xp, int limit) {
    int level = 0;
    while (level < std::min(limit, count_of(table)) && xp >= table[level]) xp -= table[level++];
    return level;
}

// For tables that say how much is needed in total. Works for shards and slayers.
template <typename Table> int steps_reached(const Table& table, double amount) {
    int steps = 0;
    while (steps < count_of(table) && amount >= table[steps]) steps++;
    return steps;
}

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

    int stars = whole(std::max(count("upgrade_level"), count("dungeon_item_level")));
    piece.is_dungeon_item  |= count("dungeon_item") > 0.0;
    piece.stars             = std::min(stars, FULL_STARS);
    piece.master_stars      = std::clamp(stars - FULL_STARS, 0, FULL_MASTER_STARS);
    piece.is_recombobulated = count("rarity_upgrades") > 0.0;
    piece.potato_books      = std::min(whole(count("hot_potato_count")), FULL_POTATO_BOOKS);
    piece.has_art_of_war    = count("art_of_war_count") > 0.0;
    const Json& scrolls = attributes["ability_scroll"];
    piece.has_scrolls = scrolls.list().size() >= 3 || contains(scrolls.list(), Json("ULTIMATE_WITHER_SCROLL"));
    piece.coin_digits = std::min(digits_of(count("collected_coins")), facts.helmet.max_digits);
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
    Accessory out = new_accessory(game, item, contacts);
    out.is_recombobulated = count("rarity_upgrades") > 0.0 && facts.can_recombobulate;
    out.is_enriched       = attributes.find("talisman_enrichment") != nullptr;
    out.digits            = effect.max_digits > 0 ? digits_of(count("blood_god_kills")) : 0;
    // Some accessories grow with what the player does, each in its own way, but the item's text always says how rare it is now
    const std::string* shown = attributes["shown_rarity"].text();
    std::optional<Rarity> rarity = shown ? kind_named<Rarity>(*shown) : std::nullopt;
    if (rarity) out.base_rarity = out.is_recombobulated ? lowered(*rarity) : *rarity;
    // Which potion an InfiniPot drinks is not on the profile, so the player has to say it
    out.is_on = count("accessory_disabled") == 0.0 && !effect.drinks_potion;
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

std::vector<SavedSet> read_sets(const Json& member) {
    std::vector<SavedSet> out;
    for (bool is_armour : { true, false }) {
        for (const auto& [number, set] : member["loadout"][is_armour ? "armor" : "equipment"].object()) {
            std::vector<const Json*> items;
            collect_items(set, items);
            SavedSet saved;
            saved.is_armour = is_armour;
            std::from_chars(number.data(), number.data() + number.size(), saved.number);
            for (const Json* item : items) { if (const std::string* uuid = (*item)["uuid"].text()) saved.keys.push_back(*uuid); }
            if (count_of(saved.keys) > 1) out.push_back(std::move(saved));
        }
    }
    std::ranges::stable_sort(out, {}, [](const SavedSet& set) { return std::pair(!set.is_armour, set.number); });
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

// Each level of the Dungeon Potion can be bought after completing the floor with its number
int potion_level(const Json& dungeons, int most) {
    const Json& types = dungeons["dungeon_types"];
    for (const auto& [_, runs] : types["master_catacombs"]["tier_completions"].object()) { if (runs.number_or_0() > 0.0) return most; }
    int level = most;
    while (level > 0 && types["catacombs"]["tier_completions"][std::to_string(level)].number_or_0() <= 0.0) level--;
    return level;
}

// Counts what everybody on the profile collected. False when it is hidden.
bool read_collections(const Game& game, const Json& members, Profile& out) {
    bool has_any = false;
    for (const auto& [_, member] : members.object()) has_any |= member["collection"].is_object();
    if (!has_any) return false;
    std::vector<std::pair<double, OpenCollection>> open; // with the share that is done
    for (const Collection& one : game.collections) {
        double collected = 0.0;
        for (const auto& [_, member] : members.object()) collected += member["collection"][one.id].number_or_0();
        if (collected < one.last_tier) open.push_back({ collected / one.last_tier, { one.name, one.last_tier - collected } });
    }
    std::ranges::stable_sort(open, std::ranges::greater(), [](const auto& one) { return one.first; });
    for (auto& [_, one] : open) out.open_collections.push_back(std::move(one));
    out.player.maxed_collections = count_of(game.collections) - count_of(out.open_collections);
    return true;
}

// The personal bank only counts for somebody without a co-op
double bank_coins(const Json& profile, const Json& member) {
    auto is_false = [](const Json& json) { return json.flag() && !*json.flag(); };
    int players = 0;
    for (const auto& [_, one] : profile["members"].object()) {
        bool has_left = !one["profile"]["deletion_notice"].is_null() || is_false(one["coop_invitation"]["confirmed"])
            || is_false(one["profile"]["coop_invitation"]["confirmed"]);
        if (!has_left) players++;
    }
    double shared = profile["banking"]["balance"].number_or_0();
    if (players > 1) return shared;
    return std::max({ shared, member["profile"]["bank_account"].number_or_0(), member["bank_account"].number_or_0() });
}

Flats read_cakes(const Game& game, const Json& member, double now_ms) {
    Flats out;
    for (const Json& buff : member["player_data"]["temp_stat_buffs"].list()) {
        const std::string* id = buff["stat_id"].text();
        auto name = id ? game.cake_buffs.find(*id) : game.cake_buffs.end();
        if (name == game.cake_buffs.end()) continue;
        std::optional<Stat> stat = kind_named<Stat>(name->second);
        if (stat && index_of(*stat) < FLAT_COUNT && buff["expire_at"].number_or_0() > now_ms) out[*stat] += buff["amount"].number_or_0();
    }
    return out;
}

const Json& first_object(const Json& a, const Json& b) { return a.is_object() ? a : b; }

const char* class_key(Class of) {
    switch (of) {
        case Class::Archer:    return "archer";
        case Class::Berserker: return "berserk";
        case Class::Mage:      return "mage";
    }
    return "";
}

Phone read_phone(const Game& game, const Json& member, const std::vector<const Json*>& items) {
    const Json& from = member["nether_island_player_data"]["abiphone"];
    Phone out;
    out.contacts = count_of(from["active_contacts"].list());
    out.trios    = whole(from["trio_contact_addons"].number_or_0());
    for (const Json& id : from["active_contacts"].list()) {
        std::optional<int> n = id.text() ? find_id(game.contacts, *id.text()) : std::nullopt;
        if (n) out.added.set(*n);
    }
    for (int n = 0; n < count_of(game.contacts); n++) {
        const bool* is_done = from["contact_data"][game.contacts[n].id]["completed_quest"].flag();
        out.unlocked[n] = is_done && *is_done;
    }

    const PhoneSlots& slots = game.phone_slots;
    int by_case = 0, by_relay = 0;
    for (const Json* item : items) {
        const std::string* id = (*item)["id"].text();
        const std::string* model = (*item)["model"].text();
        std::optional<int> phone = id ? find_id(slots.phones, *id) : std::nullopt;
        if (phone && (!out.model || slots.phones[*phone].slots > slots.phones[*out.model].slots)) out.model = phone;
        auto found = id && model ? slots.by_case.find(join(*id, "_", *model)) : slots.by_case.end();
        if (found != slots.by_case.end()) by_case = std::max(by_case, found->second);
    }
    if (!out.model) return out;
    for (const RelaySlots& relay : slots.by_relay) {
        if (from["operator_chip"]["repaired_index"].number_or_0() >= relay.repaired_index) by_relay = std::max(by_relay, relay.slots);
    }
    // Whoever has more contacts than that has slots this doesn't know about
    out.slots = std::max(slots.phones[*out.model].slots + by_case + by_relay + out.trios * slots.per_trio, out.contacts);
    return out;
}

// Everything in inventories, bags and wardrobes
void read_items(const Game& game, const Json& member, const std::vector<const Json*>& items, Profile& out) {
    out.account.phone = read_phone(game, member, items);
    std::vector<Accessory> accessories;
    auto add_pet = [&](const Json& from) { if (std::optional<PetChoice> pet = read_pet(game, from)) out.account.pets.push_back(*pet); };
    for (const Json& pet : member["pets_data"]["pets"].list()) add_pet(pet);

    for (const Json* attributes : items) {
        const std::string* id = (*attributes)["id"].text();
        if (!id) continue;
        if (std::optional<int> n = find_id(game.ability_items, *id)) {
            out.account.ability_items |= 1u << *n;
            if ((*attributes)["jalapeno_count"].number_or_0() > 0.0) out.account.jalapeno_books |= 1u << *n;
        }
        if (*id == "PET") {
            const std::string* info = (*attributes)["petInfo"].text();
            try { if (info) add_pet(Json::parse(*info)); } catch (const JsonError&) { /* one unreadable pet does not matter */ }
            continue;
        }
        std::optional<int> item = game.find_item(*id);
        if (!item) continue;
        if (game.item(*item).kind == ItemKind::Accessory) { accessories.push_back(read_accessory(game, *item, *attributes, out.account.phone.contacts)); continue; }
        OwnedPiece owned = read_piece(game, *item, count_of(out.pieces), *attributes);
        // Worn wardrobe sets are listed twice
        if (!out.piece_with_key(owned.key)) out.pieces.push_back(std::move(owned));
    }
    out.account.bag = best_of_each_family(game, accessories);
}

void read_levels(const Game& game, const Json& member, Profile& out) {
    Player& player = out.player;
    const Json& experience = member["player_data"]["experience"];
    if (experience.is_object()) {
        auto& skills = out.levels.skills.emplace();
        for (const auto& [id, xp] : experience.object()) {
            std::optional<int> n = find_id(game.skills, id);
            skills[id] = level_of(game.skill_xp, xp.number_or_0(), n ? game.skills[*n].max_level : USUAL_SKILL_LIMIT);
        }
    } else { out.hidden.push_back("SKILLS"); }

    const Json& bosses = member["slayer"]["slayer_bosses"];
    if (bosses.is_object()) {
        auto& slayers = out.levels.slayers.emplace();
        for (const auto& [id, boss] : bosses.object()) {
            auto table = game.slayer_xp.find(id);
            slayers[id] = table == game.slayer_xp.end() ? 0 : steps_reached(table->second, boss["xp"].number_or_0());
        }
    } else { out.hidden.push_back("SLAYERS"); }

    auto level_in = [](const std::optional<std::map<std::string, int>>& levels, const std::string& id, int if_hidden) {
        if (!levels) return if_hidden;
        auto found = levels->find(id);
        return found == levels->end() ? 0 : found->second;
    };
    for (const Skill& skill : game.skills)    player.skills.push_back(level_in(out.levels.skills, skill.id, skill.max_level));
    for (const Slayer& slayer : game.slayers) player.slayers.push_back(level_in(out.levels.slayers, slayer.id, 0));

    const Json& dungeons = member["dungeons"];
    player.catacombs =
        level_of(game.catacombs_xp, dungeons["dungeon_types"]["catacombs"]["experience"].number_or_0(), count_of(game.catacombs_xp));
    player.class_level =
        level_of(game.catacombs_xp, dungeons["player_classes"][class_key(player.of)]["experience"].number_or_0(), CLASS_LEVEL_LIMIT);
    player.secrets        = dungeons["secrets"].number_or_0();
    player.potion_level   = potion_level(dungeons, count_of(game.potion.by_level));
    player.skyblock_level = whole(member["leveling"]["experience"].number_or_0() / game.skyblock_level.xp_per_level);
    out.levels.catacombs  = player.catacombs;
    if (std::optional<double> best = dungeons["dungeon_types"]["master_catacombs"]["fastest_time_s_plus"]["7"].number()) out.best_run_seconds = *best / 1000.0;
}

void read_songs(const Game& game, const Json& member, Profile& out) {
    const Json& songs = first_object(member["foraging"]["songs"]["harp"], member["quests"]["harp_quest"]);
    for (const auto& [song, intelligence] : game.harp.intelligence_flat) {
        bool is_played = songs[join("song_", song, "_perfect_completions")].number_or_0() > 0.0;
        if (is_played) out.player.harp_intelligence += intelligence;
        else out.missing_songs.emplace_back(song, intelligence);
    }
}

// Shards, essence perks and power stones
void read_account(const Game& game, const Json& member, Account& out) {
    for (int n = 0; n < count_of(game.shards); n++) {
        out.shards_used[n] = whole(member["attributes"]["stacks"][game.shards[n].key].number_or_0());
        out.shards[n]      = static_cast<uint8_t>(steps_reached(game.shards[n].needed, out.shards_used[n]));
    }
    const Json& perks = first_object(member["player_data"]["perks"], member["perks"]);
    for (int n = 0; n < count_of(game.perks); n++) {
        out.perks[n] = static_cast<uint8_t>(std::min(whole(perks[game.perks[n].id].number_or_0()), count_of(game.perks[n].costs)));
    }
    const Json& storage = member["accessory_bag_storage"];
    for (int n = 0; n < count_of(game.powers); n++) {
        bool is_known = !game.powers[n].stone;
        for (const Json& name : storage["unlocked_powers"].list()) is_known |= name.text() && has_same_letters(*name.text(), game.powers[n].id);
        if (is_known) out.known_powers |= uint64_t(1) << n;
    }
    if (const std::string* selected = storage["selected_power"].text()) out.power = find_by_letters(game.powers, *selected);
    if (out.power) out.known_powers |= uint64_t(1) << *out.power;
}

// ─── Useful without damage ───────────────────────────────────────────────────

OwnUtility own_utility(const Game& game, const UtilityItem& item, const Json& member, const std::vector<const Json*>& items, const Account& account) {
    OwnUtility out;
    auto take = [&](int amount, const std::string& on) { if (out.on.empty() || amount > out.amount) out = { amount, on }; };
    if (item.pet_rarity) {
        for (const PetChoice& pet : account.pets) { if (game.pets[pet.pet].id == item.id && pet.rarity >= *item.pet_rarity) out.amount = 1; }
        return out;
    }
    if (!item.held_by.empty()) {
        for (const Json& pet : member["pets_data"]["pets"].list()) {
            if (pet["type"] == Json(item.held_by)) take(pet["heldItem"] == Json(item.id) ? 1 : 0, item.held_by);
        }
        return out;
    }
    for (const Json* attributes : items) {
        const std::string* id = (*attributes)["id"].text();
        if (!id) continue;
        if (contains(item.goes_on, *id)) take(whole((*attributes)[item.attribute].number_or_0()), *id);
        else if (item.goes_on.empty() && (*id == item.id || contains(item.same_as, *id))) out.amount = 1;
    }
    return out;
}

} // namespace

Piece piece_of_attributes(const Game& game, int item, int uid, const Json& attributes) { return read_piece(game, item, uid, attributes).piece; }

// ─── All of it ───────────────────────────────────────────────────────────────

Profile read_profile(const Game& game, Class of, const Json& profile, const std::string& uuid, double now_ms) {
    const Json& member = profile["members"][uuid];
    if (!member.is_object()) throw JobError(NO_PROFILE);
    std::vector<const Json*> items;
    collect_items(member["inventory"], items);
    collect_items(member["loadout"], items);
    if (items.empty()) throw JobError(INVENTORY_HIDDEN);

    Profile out;
    out.player.of = of;
    read_items(game, member, items, out);
    out.sets = read_sets(member);
    read_levels(game, member, out);
    read_songs(game, member, out);
    out.player.cakes = read_cakes(game, member, now_ms);
    read_account(game, member, out.account);
    for (const UtilityItem& item : game.utility_items) out.utility_items.push_back(own_utility(game, item, member, items, out.account));
    for (const UtilityShard& one : game.utility_shards) out.utility_shards.push_back(whole(member["attributes"]["stacks"][one.shard.key].number_or_0()));

    if (!read_collections(game, profile["members"], out)) {
        out.hidden.push_back("COLLECTIONS");
        out.player.maxed_collections = HIDDEN_COLLECTIONS;
    }
    out.player.gold_collection = member["collection"]["GOLD_INGOT"].number().value_or(HIDDEN_GOLD_COLLECTION);
    if (!profile["banking"].is_object()) out.hidden.push_back("BANK");
    out.account.bank_coins = bank_coins(profile, member);
    return out;
}
