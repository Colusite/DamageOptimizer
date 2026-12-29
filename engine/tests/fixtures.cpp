#include "fixtures.hpp"

#include "../src/helpers.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

Json game_json() {
    Json out = Json::Object();
    for (const char* folder : { "game/built", "game" }) {
        for (const auto& entry : std::filesystem::directory_iterator(folder)) {
            if (entry.path().extension() != ".json") continue;
            std::string name = entry.path().stem().string();
            std::ranges::replace(name, '-', '_');
            out.set(name, Json::parse(read_file(entry.path().string())));
        }
    }
    return out;
}

const Game& game() {
    static const Game loaded = Game::load(game_json());
    return loaded;
}

// ─── Changing JSON ───────────────────────────────────────────────────────────

static Json changed(const Json& json, const std::vector<std::string>& path, int depth, const Json& value) {
    if (depth == count_of(path)) return value;
    if (json.is_list()) {
        Json::List list = json.list();
        int n = std::stoi(path[depth]);
        list[n] = changed(list[n], path, depth + 1, value);
        return Json(std::move(list));
    }
    Json out = json;
    out.set(path[depth], changed(json[path[depth]], path, depth + 1, value));
    return out;
}

Json with(Json json, const std::vector<std::string>& path, Json value) { return changed(json, path, 0, value); }
void put(Json& json, const std::vector<std::string>& path, Json value) { json = changed(json, path, 0, value); }

Json with_old_numbers(bool is_stand_in_defence) {
    Json out = game_json();
    put(out, { "player", "blessings", "wisdom", "flat_per_level" }, 4);
    put(out, { "classes", "classes", "ARCHER", "arrow_damage_pct", "solo" }, 300);
    // The cap was 900, and 117.5 of melee damage were added to arrows
    put(out, { "classes", "classes", "BERSERKER", "lust_for_blood_cap_pct", "solo" }, 317.5);
    // The speed of the class was missing
    put(out, { "classes", "classes", "BERSERKER", "speed_flat", "solo" }, -20);
    put(out, { "player", "tuning", "counts_dungeon_power" }, true);
    put(out, { "bosses", "debuffs", "armorshred_arrow", "defence_mult" }, 1);
    Json items = Json::List();
    for (const Json& item : out["items"]["items"].list())
        items.push(item["id"] == Json("SKELETON_MASTER_CHESTPLATE") ? with(item, { "rarity" }, "EPIC") : item);
    put(out, { "items", "items" }, items);
    // The arrow of Duplex hit once
    Json enchants = Json::List();
    for (const Json& enchant : out["enchants"]["enchants"].list())
        enchants.push(enchant["id"] == Json("ultimate_reiterate") ? with(enchant, { "levels", "duplex_hits" }, Json::List(5, 1)) : enchant);
    put(out, { "enchants", "enchants" }, enchants);
    // The Salvation beam was not counted
    Json weapons = Json::List();
    for (const Json& weapon : out["item_effects"]["weapons"].list())
        weapons.push(weapon["id"] == Json("TERMINATOR") ? with(weapon, { "shots_per_salvation" }, nullptr) : weapon);
    put(out, { "item_effects", "weapons" }, weapons);
    if (!is_stand_in_defence) return out;
    // The 8% of Legion did not count for ferocity, so with a Tiger it was x1.3 together
    Json perks = Json::List();
    for (const Json& perk : out["pet_perks"]["perks"].list())
        perks.push(perk["pet"] == Json("TIGER") && perk["from_rarity"] == Json("EPIC") ? with(perk, { "effects" }, Json::parse(R"([{ "stat": "ferocity_pct", "value": 22 }])")) : perk);
    put(out, { "pet_perks", "perks" }, perks);
    put(out, { "bosses", "damage_reduction", "boss_mult" }, 1);
    Json bosses = Json::List();
    for (const Json& boss : out["bosses"]["bosses"].list()) bosses.push(with(boss, { "defence" }, boss["id"] == Json("DRAGONS") ? 12'500 : 9'000));
    put(out, { "bosses", "bosses" }, bosses);
    return out;
}

// ─── The invented player ─────────────────────────────────────────────────────

Piece piece_from(const Game& game, int uid, const Json& json) {
    auto number  = [&](const char* name) { return whole(json[name].number_or_0()); };
    auto is_true = [&](const char* name) { return json[name].flag() && *json[name].flag(); };
    const std::string& id = *json["id"].text();
    Piece out = new_piece(game, game.find_item(id).value(), uid);
    out.is_dungeon_item &= id != "RAGNAROCK_AXE";
    if (!game.item(out.item).tiered_stats.empty()) { out.tier = 10; out.boost_pct = 50; }
    if (!game.item(out.item).star_costs.empty()) out.stars = 5;
    out.master_stars      = number("master_stars");
    out.is_recombobulated = is_true("recomb");
    out.potato_books      = number("books");
    out.has_art_of_war    = is_true("art_of_war");
    out.has_scrolls       = is_true("scrolls");
    if (const std::string* reforge = json["reforge"].text()) out.reforge = find_id(game.reforges, *reforge).value();
    for (int n = 0; n < count_of(json["gems"].list()); n++)
        out.gems[n] = static_cast<uint8_t>(find_id(game.gems, *json["gems"].at(n).text()).value());
    for (const auto& [name, level] : json["enchants"].object())
        out.enchants[game.find_enchant(name).value()] = static_cast<uint8_t>(whole(level.number_or_0()));
    return out;
}

Options options_for(GearSet set) {
    Options out;
    out.set       = set;
    out.is_master = true;
    out.is_solo   = true;
    out.buffs     = { Buff::Ragnarock, Buff::Deployable, Buff::Tuba, Buff::BadHealth, Buff::RogueSword, Buff::Radio, Buff::Armorshred };
    out.power     = 29.0;
    out.wisdom    = 14.0;
    out.time      = 5.0;
    return out;
}

void add_all_debuffs(Options& options) {
    options.has_last_breath  = true;
    options.lethality_stacks = 4;
    options.has_ice_spray    = true;
    options.has_poison       = true;
}

void set_nearby(Options& options, double withers, double dragons) {
    options.nearby = {
        { Boss::Maxor, withers }, { Boss::Storm, withers }, { Boss::Goldor, withers }, { Boss::Necron, withers }, { Boss::Dragons, dragons }
    };
}

Player player_of(const Game& game, Class of) {
    Player out;
    out.of          = of;
    out.class_level = 50;
    out.catacombs   = 50;
    for (const Skill& skill : game.skills)    out.skills.push_back(skill.id == "SKILL_ENCHANTING" || skill.id == "SKILL_COMBAT" ? 60 : 50);
    for (const Slayer& slayer : game.slayers) out.slayers.push_back(slayer.id == "blaze" ? 7 : 9);
    out.skyblock_level    = 400;
    out.harp_intelligence = 26.0;
    out.secrets           = 50'000.0;
    out.gold_collection   = 100e6;
    out.maxed_collections = 80;
    out.potion_level      = 7;
    out.has_beacon        = true;
    return out;
}

// An accessory that only gives Magical Power
static int plain_accessory(const Game& game) {
    for (int n = 0; n < count_of(game.items); n++) {
        const Item& item = game.item(n);
        const AccessoryEffect& effect = item.accessory;
        bool has_effect = item.stats != Flats() || effect.stats || effect.has_double_power || effect.strength_mult;
        if (item.kind == ItemKind::Accessory && item.rarity == Rarity::Legendary && !item.is_dungeon_item && !has_effect) return n;
    }
    throw std::runtime_error("no plain accessory");
}

Account account_from(const Game& game, const Json& json) {
    Account out;
    auto add_recombobulated = [&](int item) {
        out.bag.push_back(new_accessory(game, item, 0));
        out.bag.back().is_recombobulated = true;
    };
    for (int n = 0; n < 110; n++) add_recombobulated(plain_accessory(game));
    for (const char* id : { "MASTER_SKULL_TIER_7", "GENERAL_MEDALLION" }) add_recombobulated(game.find_item(id).value());
    // Drinks the Dungeon Potion. Its Magical Power is taken away again, the old numbers were made without it.
    Accessory infinipot = new_accessory(game, game.find_item("INFINIPOT").value(), 0);
    out.power_offset = { -infinipot.power(game, true), -infinipot.power(game, false) };
    out.bag.push_back(infinipot);

    for (const auto& [name, level] : json["shards"].object())
        out.shards[find_id(game.shards, "SHARD_" + name).value()] = static_cast<uint8_t>(whole(level.number_or_0()));
    for (const auto& [name, level] : json["perks"].object())
        out.perks[find_id(game.perks, name).value()] = static_cast<uint8_t>(whole(level.number_or_0()));
    for (const Json& pet : json["pets"].list()) {
        const std::string* item = pet.at(2).text();
        out.pets.push_back(
            { find_id(game.pets, *pet.at(0).text()).value(), Rarity::Legendary,
              item ? std::optional(find_id(game.pet_items, *item).value()) : std::nullopt }
        );
    }
    for (int n = 0; n < count_of(game.powers); n++) { if (json["power"] == Json(lower_case(game.powers[n].id))) out.power = n; }
    if (json["tuba"] == Json(true)) out.ability_items = 1u << find_id(game.ability_items, "WEIRDER_TUBA").value();
    out.bank_coins = 1e9;
    return out;
}
