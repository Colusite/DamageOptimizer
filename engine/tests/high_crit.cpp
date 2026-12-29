// The High Crit of an Archer: whole questions with an invented player, and the parts of the hit that were confirmed.

#include "fixtures.hpp"

#include "../src/helpers.hpp"
#include "../src/high_crit.hpp"
#include "../src/job.hpp"

// ─── The question ────────────────────────────────────────────────────────────

static Json basic_request() {
    return Json::parse(R"({
        "uuid": "someone", "now_ms": 0, "class": "ARCHER", "budget_coins": null, "is_max_only": false,
        "options": {
            "set": "HIGH_CRIT", "is_master": true, "is_solo": true, "buffs": ["RAGNAROCK"], "has_separate_withers": false, "power": 29, "wisdom": 14, "time": 5, "stone": 0,
            "has_last_breath": false, "lethality_stacks": 0,
            "has_ice_spray": true, "has_poison": false, "has_adaptive_blade": true, "snipe_blocks": 10
        },
        "profile": { "members": { "someone": {
            "inventory": {
                "inv_contents": [
                    { "id": "DEATH_BOW", "uuid": "bow", "upgrade_level": 5, "enchantments": { "power": 6, "snipe": 4, "overload": 5 } },
                    { "id": "STONE_BLADE", "uuid": "blade", "modifier": "fabled", "upgrade_level": 5, "enchantments": { "prosecute": 5, "giant_killer": 6, "smite": 7, "critical": 6 } },
                    { "id": "TERMINATOR", "uuid": "other-bow", "upgrade_level": 5 }
                ],
                "inv_armor": [
                    { "id": "SKELETON_HELMET", "uuid": "set-1" }, { "id": "GUARDIAN_CHESTPLATE", "uuid": "set-2" }, { "id": "CREEPER_LEGGINGS", "uuid": "set-3" },
                    { "id": "TARANTULA_BOOTS", "uuid": "set-4" }, { "id": "POWER_WITHER_CHESTPLATE", "uuid": "chest", "modifier": "ancient", "upgrade_level": 5 }
                ]
            },
            "player_data": { "temp_stat_buffs": [{ "stat_id": "ferocity", "amount": 2, "expire_at": 9e15 }] },
            "slayer": { "slayer_bosses": { "zombie": { "xp": 1e6 }, "spider": { "xp": 1e6 }, "wolf": { "xp": 1e6 }, "enderman": { "xp": 1e6 }, "blaze": { "xp": 1e6 } } },
            "dungeons": { "dungeon_types": { "catacombs": { "experience": 1e9, "tier_completions": { "7": 1 } } }, "player_classes": { "archer": { "experience": 1e9 } } },
            "pets_data": { "pets": [{ "type": "GOLDEN_DRAGON", "tier": "LEGENDARY", "exp": 3e8, "heldItem": null }] }
        } } }
    })");
}

struct Change { std::vector<std::string> path; Json value; };

static const Shop& shop() {
    static const Shop SHOP = [] {
        Sources sources;
        sources.bazaar    = { { "RECOMBOBULATOR_3000", 10e6 }, { "HOT_POTATO_BOOK", 0.1e6 }, { "FUMING_POTATO_BOOK", 1.5e6 }, { "ENCHANTMENT_POWER_7", 40e6 }, { "FIRST_MASTER_STAR", 10e6 } };
        sources.skyhelper = { { "DEATH_BOW", 5e6 }, { "STONE_BLADE", 1e6 }, { "EXPLOSIVE_BOW", 1e6 }, { "ICE_SPRAY_WAND", 30e6 } };
        return Shop(game(), Prices(game(), sources));
    }();
    return SHOP;
}

static Json ask(const std::vector<Change>& changes = {}) {
    Json json = basic_request();
    for (const Change& change : changes) put(json, change.path, change.value);
    Request request;
    read_json(json, request);
    return run(game(), shop(), request, [](const Json&) {});
}

static double number(const Json& json) { return json.number().value(); }
static const Json& crit(const Json& answer) { return answer["now"]["high_crit"]; }
static double highest(const Json& answer) { return number(crit(answer)["highest"]); }
static Json worn(const Json& answer, int set, const char* slot) { return answer["now"]["loadouts"].at(set)["pieces"][slot]["key"]; }

static double step_mult(const Json& answer, const char* term) {
    for (const Json& step : crit(answer)["hit"]["steps"].list()) { if (step["term"] == Json(term)) return number(step["mult"]); }
    return 1.0;
}

// ─── Piercing ────────────────────────────────────────────────────────────────

TEST(ferocity_takes_away_the_mobs_behind_the_one_it_procs_on) {
    const PiercingArrow& arrow = game().high_crit.arrow;
    CHECK_NEAR(last_pierce_mult(arrow, 0.0), 1.3355);
    CHECK_NEAR(average_pierce_mult(arrow, 0.0), 1.3355);
    CHECK_NEAR(average_pierce_mult(arrow, 100.0), 1.0);
    // The Century Cake with 2 ferocity
    CHECK_NEAR(average_pierce_mult(arrow, 2.0) / average_pierce_mult(arrow, 0.0), 0.9871);
}

// ─── The hit ─────────────────────────────────────────────────────────────────

TEST(high_crit_uses_the_bow_for_the_shot_and_the_sword_for_the_landing) {
    const Json answer = ask();
    CHECK(worn(answer, BASE_SET, "WEAPON") == Json("bow") && worn(answer, SWAP_SET, "WEAPON") == Json("blade"));
    CHECK(worn(answer, SWAP_SET, "BOOTS") == Json("set-4") && worn(answer, BASE_SET, "CHESTPLATE") == Json("chest"));
    CHECK(crit(answer)["missing_bow"].is_null());

    double product = 1.0;
    for (const Json& step : crit(answer)["hit"]["steps"].list()) product *= number(step["mult"]);
    CHECK(std::abs(product / highest(answer) - 1.0) < 1e-9);
    CHECK_NEAR(step_mult(answer, "WEAPON"), 4.0);
    CHECK_NEAR(step_mult(answer, "CLASS"), 2.8);
    CHECK_NEAR(step_mult(answer, "ARMOUR_SET"), 1.35);
    CHECK_NEAR(step_mult(answer, "REFORGE"), 1.15);
    CHECK_NEAR(step_mult(answer, "ICE_SPRAY"), 1.21);
    CHECK_NEAR(step_mult(answer, "ADAPTIVE_BLADE"), 1.21);
    // Everything lucky and nothing lucky: Fabled, and Overload unless it is certain
    CHECK(number(crit(answer)["lowest"]) < highest(answer) && number(crit(answer)["average"]) < highest(answer));
}

TEST(smite_and_swarm_on_the_bow_do_nothing_for_a_high_crit) {
    const std::vector<std::string> items = { "profile", "members", "someone", "inventory", "inv_contents" };
    auto with_enchant = [&](const char* n, const char* enchant, int level) {
        std::vector<std::string> path = items;
        path.insert(path.end(), { n, "enchantments", enchant });
        return highest(ask({ { path, level } }));
    };
    const double usual = highest(ask());
    CHECK_NEAR(with_enchant("1", "smite", 0), usual);
    CHECK_NEAR(with_enchant("0", "ultimate_swarm", 5), usual);
    CHECK(with_enchant("1", "ultimate_swarm", 5) > usual * 1.05);
}

TEST(only_the_crit_damage_of_the_swap_set_multiplies_soul_eater) {
    const Change enchant = { { "profile", "members", "someone", "inventory", "inv_contents", "0", "enchantments", "ultimate_soul_eater" }, 5 };
    const Json usual = ask(), off = ask({ enchant }), more = ask({ enchant, { { "options", "has_soul_eater" }, true } });
    CHECK_NEAR(highest(off), highest(usual));
    const double crit_damage = number(more["now"]["bosses"].list()[SWAP_SET]["stats"]["crit_damage"]);
    CHECK_NEAR(highest(more) - highest(usual), 10.0 * 80'000.0 * (1.0 + crit_damage / 100.0));
}

// ─── The debuffs ─────────────────────────────────────────────────────────────

TEST(debuffs_take_health_in_the_order_of_the_player) {
    const Json usual = ask(), twilight = ask({ { { "options", "has_poison" }, true } });
    CHECK(crit(usual)["debuffs"].list().size() == 2 && crit(twilight)["debuffs"].list().size() == 3);
    CHECK(crit(usual)["debuffs"].at(1)["is_owned"] == Json(true) && crit(usual)["debuffs"].at(0)["is_owned"] == Json(false));
    CHECK_NEAR(step_mult(twilight, "TWILIGHT"), 1.1);
    CHECK(number(crit(twilight)["health_left_pct"]) < number(crit(usual)["health_left_pct"]));

    // Without the buffs the blade hits softer, which leaves more for Prosecute
    const Json sorted = ask({ { { "options", "debuff_order" }, Json::parse(R"(["ADAPTIVE_BLADE", "ICE_SPRAY", "TWILIGHT", "BUFFS"])") } });
    CHECK(number(crit(sorted)["health_left_pct"]) > number(crit(usual)["health_left_pct"]) && highest(sorted) > highest(usual));
    CHECK(number(crit(usual)["best_order_gain_pct"]) > 0.0);
}

// Barbarian Duke X, 25% melee damage. A hit with the Adaptive Blade is a melee hit too.
TEST(melee_damage_counts_for_adaptive_blade) {
    auto damage = [](const Json& answer) { return number(crit(answer)["debuffs"].at(1)["damage"]); };
    CHECK(damage(ask({ { { "profile", "members", "someone", "attributes", "stacks", "warrior" }, 1'000 } })) > damage(ask()));
}

TEST(debuff_set_only_changes_what_was_picked_for_it) {
    const Change is_on = { { "options", "has_debuff_set" }, true };
    const Json usual = ask(), same = ask({ is_on });
    CHECK(same["now"]["loadouts"].list().size() == 3 && worn(same, DEBUFF_SET, "CHESTPLATE") == Json("chest"));
    CHECK_NEAR(highest(same), highest(usual));

    const Json picked = ask({ is_on, { { "forced" }, Json::parse(R"([{ "slot": "CHESTPLATE", "bosses": ["DEBUFF"], "key": "set-2" }])") } });
    CHECK(worn(picked, BASE_SET, "CHESTPLATE") == Json("chest") && worn(picked, DEBUFF_SET, "CHESTPLATE") == Json("set-2"));
    CHECK(number(crit(picked)["health_left_pct"]) > number(crit(usual)["health_left_pct"]));
}

// ─── Gear and upgrades ───────────────────────────────────────────────────────

TEST(high_crit_buys_a_death_bow_and_leaves_the_ferocity_cake) {
    const Json without = ask({ { { "profile", "members", "someone", "inventory", "inv_contents" }, Json::parse(R"([{ "id": "TERMINATOR", "uuid": "other-bow" }])") } });
    CHECK(worn(without, BASE_SET, "WEAPON") == Json("new:DEATH_BOW") && crit(without)["missing_bow"]["cost_coins"] == Json(5e6));

    bool has_cake = false;
    const Json answer = ask();
    for (const Json& step : answer["profile_upgrades"].list()) has_cake |= step["kind"] == Json("NO_FEROCITY_CAKE") && number(step["gain_pct"]) > 0.0;
    CHECK(has_cake);
    // The list lands on the damage it promises, although the sets are searched again
    std::vector<std::string> keys;
    for (const Json& step : answer["steps"].list()) keys.push_back(*step["key"].text());
    const Json after = ask({ { { "applied" }, keys } });
    CHECK(!keys.empty() && after["applied"]["lost"].list().empty());
    CHECK(number(crit(after)["average"]) >= number(answer["end"]["high_crit"]["average"]) * 0.9999);
}

// Changing only the pet or only the armour looks worse in both directions
TEST(frozen_blaze_and_the_blaze_pet_are_worn_together_or_not_at_all) {
    const std::vector<std::string> someone = { "profile", "members", "someone" };
    auto at = [&](const char* first, const char* second) { std::vector<std::string> path = someone; path.insert(path.end(), { first, second }); return path; };
    const Json pets = Json::parse(R"([{ "type": "GOLDEN_DRAGON", "tier": "LEGENDARY", "exp": 3e8 }, { "type": "BLAZE", "tier": "LEGENDARY", "exp": 3e8 }])");
    auto ask_with = [&](int stars, bool has_helmet) {
        Json armour = basic_request()["profile"]["members"]["someone"]["inventory"]["inv_armor"];
        auto add = [&](const char* id, int own_stars) {
            armour.push(json_of({ { "id", id }, { "uuid", id }, { "modifier", "ancient" }, { "dungeon_item", 1 }, { "upgrade_level", own_stars }, { "rarity_upgrades", 1 } }));
        };
        for (const char* id : { "DIAMOND_NECRON_HEAD", "POWER_WITHER_LEGGINGS", "POWER_WITHER_BOOTS" }) add(id, 5);
        if (stars >= 0) { for (const char* id : { "FROZEN_BLAZE_CHESTPLATE", "FROZEN_BLAZE_LEGGINGS", "FROZEN_BLAZE_BOOTS" }) add(id, stars); }
        if (has_helmet) armour.push(json_of({ { "id", "FROZEN_BLAZE_HELMET" }, { "uuid", "FROZEN_BLAZE_HELMET" } }));
        return ask({ { at("inventory", "inv_armor"), armour }, { at("pets_data", "pets"), pets }, { { "budget_coins" }, 1 } });
    };
    const Json without = ask_with(-1, false), good = ask_with(10, true), bad = ask_with(0, false);
    CHECK(worn(good, BASE_SET, "CHESTPLATE") == Json("FROZEN_BLAZE_CHESTPLATE") && worn(good, BASE_SET, "HELMET") == Json("DIAMOND_NECRON_HEAD"));
    CHECK(good["now"]["loadouts"].at(BASE_SET)["pet"]["name"] == Json("Blaze") && highest(good) > highest(without) * 1.1);
    CHECK(worn(bad, BASE_SET, "CHESTPLATE") == Json("chest"));
    CHECK_NEAR(highest(bad), highest(without));
}

// Frozen Blaze is worse than Necron without the pet, so only one step with both of them can find it
TEST(a_high_crit_buys_frozen_blaze_together_with_the_blaze_pet) {
    Json armour = Json::List();
    for (const char* id : { "DIAMOND_NECRON_HEAD", "POWER_WITHER_CHESTPLATE", "POWER_WITHER_LEGGINGS", "POWER_WITHER_BOOTS" })
        armour.push(json_of({ { "id", id }, { "uuid", id }, { "modifier", "ancient" }, { "upgrade_level", 5 }, { "rarity_upgrades", 1 } }));
    const Json json = with(basic_request(), { "profile", "members", "someone", "inventory", "inv_armor" }, armour);
    auto step_with = [&](bool has_pet) {
        Sources sources;
        sources.bazaar    = { { "ESSENCE_ICE", 1.0 }, { "PRECURSOR_GEAR", 1.0 }, { "RECOMBOBULATOR_3000", 1.0 } };
        sources.skyhelper = { { "FROZEN_BLAZE_CHESTPLATE", 1e6 }, { "FROZEN_BLAZE_LEGGINGS", 1e6 }, { "FROZEN_BLAZE_BOOTS", 1e6 } };
        if (has_pet) sources.skyhelper["LVL_100_LEGENDARY_BLAZE"] = 10e6;
        Request request;
        read_json(json, request);
        const Json answer = run(game(), Shop(game(), Prices(game(), sources)), request, [](const Json&) {});
        for (const Json& step : answer["steps"].list()) { if (step["kind"] == Json("NEW_ARMOUR")) return step; }
        return Json();
    };
    const Json both = step_with(true);
    CHECK(both["pet"]["name"] == Json("Blaze") && both["pet"]["is_owned"] == Json(false) && both["pieces"].list().size() == 3);
    CHECK(both["gain_pct"].number_or_0() > 0.0 && both["cost_coins"].number_or_0() > 13e6);
    CHECK(step_with(false).is_null());
}

// Legion only adds ferocity there, which is a little worse than an empty slot
TEST(the_swap_set_keeps_armour_of_the_base_set_on) {
    const Json answer = ask({ { { "profile", "members", "someone", "inventory", "inv_armor" }, Json::parse(R"([
        { "id": "POWER_WITHER_CHESTPLATE", "uuid": "chest", "modifier": "ancient", "upgrade_level": 5, "enchantments": { "ultimate_legion": 5 } }
    ])") } });
    for (int set : { BASE_SET, SWAP_SET }) CHECK(worn(answer, set, "CHESTPLATE") == Json("chest"));
}

TEST(gear_can_be_picked_for_one_set_of_a_high_crit) {
    const Json answer = ask({ { { "forced" }, Json::parse(R"([{ "slot": "CHESTPLATE", "bosses": ["SWAP"], "key": "chest" }, { "slot": "HELMET", "bosses": ["BASE"], "key": "set-1" }])") } });
    CHECK(worn(answer, SWAP_SET, "CHESTPLATE") == Json("chest") && worn(answer, BASE_SET, "HELMET") == Json("set-1"));
    CHECK_NEAR(step_mult(answer, "ARMOUR_SET"), 1.0);
}

TEST(power_stones_are_tried_for_each_set_of_a_high_crit) {
    const Json answer = ask({ { { "magical_power" }, Json::parse(R"({ "in_dungeon": 1000, "outside": 1000 })") } });
    // Crit damage only counts when the arrow is shot
    for (const Json& stone : answer["power_stones"].list()) {
        if (stone["id"] == Json("BLOODY")) CHECK(number(stone["changes"]["BASE"]) != number(stone["changes"]["SWAP"]));
    }
}
