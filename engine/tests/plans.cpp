// Whole questions, with an invented player and round prices.

#include "fixtures.hpp"

#include "../src/helpers.hpp"
#include "../src/job.hpp"

#include <cmath>
#include <set>

// ─── The question ────────────────────────────────────────────────────────────

static const std::vector<std::string> INVENTORY = { "profile", "members", "someone", "inventory", "inv_contents" };
static const std::vector<std::string> PETS      = { "profile", "members", "someone", "pets_data", "pets" };

static const Json& basic_request() {
    static const Json request = Json::parse(R"({
        "uuid": "someone", "now_ms": 0, "class": "ARCHER", "budget_coins": null, "is_max_only": false,
        "options": {
            "set": "BOSS", "is_master": true, "is_solo": true, "buffs": ["RAGNAROCK", "DEPLOYABLE", "TUBA", "BAD_HEALTH", "ROGUE_SWORD", "RADIO", "ARMORSHRED"],
            "has_separate_withers": false, "power": 19, "wisdom": 12, "time": 0, "stone": 0,
            "has_last_breath": true, "lethality_stacks": 4, "has_ice_spray": false, "has_poison": false
        },
        "profile": { "members": { "someone": {
            "inventory": {
                "inv_contents": [
                    { "id": "TERMINATOR", "uuid": "bow", "upgrade_level": 5, "enchantments": { "power": 6 } },
                    { "id": "HYPERION", "uuid": "sword", "upgrade_level": 5, "ability_scroll": ["a", "b", "c"], "enchantments": { "smite": 6, "prosecute": 5 } },
                    { "id": "HYPERION", "uuid": "sword-2", "upgrade_level": 5, "enchantments": { "smite": 6, "execute": 5 } }
                ],
                "inv_armor": [
                    { "id": "POWER_WITHER_CHESTPLATE", "uuid": "chest", "modifier": "ancient", "upgrade_level": 5 },
                    { "id": "WISE_WITHER_CHESTPLATE", "uuid": "storm", "upgrade_level": 5 },
                    { "id": "POWER_WITHER_LEGGINGS", "uuid": "legs", "upgrade_level": 5 },
                    { "id": "SPEED_WITHER_BOOTS", "uuid": "boots", "upgrade_level": 5 }
                ]
            },
            "dungeons": {
                "dungeon_types": { "catacombs": { "experience": 1e9, "tier_completions": { "0": 1, "6": 3, "7": 1 } } },
                "player_classes": { "mage": { "experience": 1e9 }, "archer": { "experience": 1e9 } }
            },
            "accessory_bag_storage": { "selected_power": "bloody", "unlocked_powers": ["bloody"] },
            "pets_data": { "pets": [{ "type": "GOLDEN_DRAGON", "tier": "LEGENDARY", "exp": 3e8, "heldItem": null }] }
        } } }
    })");
    return request;
}

static const Shop& shop() {
    static const Shop SHOP = [] {
        Sources sources;
        sources.bazaar = {
            { "FIRST_MASTER_STAR", 10e6 },
            { "SECOND_MASTER_STAR", 20e6 },
            { "THIRD_MASTER_STAR", 30e6 },
            { "FOURTH_MASTER_STAR", 50e6 },
            { "FIFTH_MASTER_STAR", 90e6 },
            { "RECOMBOBULATOR_3000", 10e6 },
            { "HOT_POTATO_BOOK", 0.1e6 },
            { "FUMING_POTATO_BOOK", 1.5e6 },
            { "PRECURSOR_GEAR", 0.4e6 },
            { "ENCHANTMENT_SMITE_7", 5e6 },
            { "ENCHANTMENT_POWER_7", 40e6 },
            { "ENCHANTMENT_STRONG_MANA_5", 0.1e6 },
            { "ENCHANTMENT_HARDENED_MANA_5", 0.2e6 },
            { "ENCHANTMENT_ULTIMATE_LEGION_1", 2e6 },
            { "ENCHANTMENT_ULTIMATE_LEGION_2", 4e6 },
            { "PERFECT_JASPER_GEM", 15e6 },
            { "FLAWLESS_JASPER_GEM", 3e6 },
            { "ESSENCE_DRAGON", 1e3 },
            { "ESSENCE_WITHER", 3e3 },
            { "TRANSMISSION_TUNER", 20e3 },
            { "SHARD_FOLF", 0.1e6 },
            { "SHARD_SHINYFISH", 0.1e6 },
            { "JALAPENO_BOOK", 0.3e6 }, { "HELIXIS", 0.1e6 }, { "GOLDEN_TOOTH", 0.1e6 }, { "PLASMA_NUCLEUS", 40e6 }, { "OVERFLUX_CAPACITOR", 3e6 },
        };
        sources.skyhelper = {
            { "POWER_WITHER_HELMET", 40e6 }, { "SHADOW_ASSASSIN_CLOAK", 30e6 }, { "SOUL_CAMPFIRE_TALISMAN_1", 0.1e6 }, { "DARK_CLAYMORE", 1.2e9 },
            { "LVL_100_LEGENDARY_JELLYFISH", 50e6 }, { "SOS_FLARE", 20e6 }, { "PLASMAFLUX_POWER_ORB", 200e6 },
            { "ASPECT_OF_THE_VOID", 7e6 }, { "ETHERWARP_CONDUIT", 20e6 }, { "ETHERWARP_MERGER", 1e6 }, { "GYROKINETIC_WAND", 40e6 }, { "GRANDMAS_KNITTING_NEEDLE", 2e6 },
        };
        return Shop(game(), Prices(game(), sources));
    }();
    return SHOP;
}

// One field that is different from the basic question
struct Change { std::vector<std::string> path; Json value; };
using Changes = std::vector<Change>;

static Request request_for(const char* of, const Changes& changes) {
    Json json = with(basic_request(), { "class" }, of);
    for (const Change& change : changes) put(json, change.path, change.value);
    Request request;
    read_json(json, request);
    return request;
}

static Json ask(const char* of, const Changes& changes = {}, const ShowPart& show = [](const Json&) {}) {
    return run(game(), shop(), request_for(of, changes), show);
}

static std::string problem_of(const char* of, const Changes& changes) {
    try { ask(of, changes); } catch (const JobError& e) { return e.what(); }
    return "";
}

// A list of the basic question with more in it
static Json added_to(const std::vector<std::string>& path, const Json& more) {
    const Json* list = &basic_request();
    for (const std::string& name : path) list = &(*list)[name];
    Json out = *list;
    for (const Json& one : more.list()) out.push(one);
    return out;
}

static Change owning(const std::vector<std::string>& ids) {
    Json items = Json::List();
    for (const std::string& id : ids) items.push(json_of({ { "id", id }, { "uuid", id } }));
    return { INVENTORY, added_to(INVENTORY, items) };
}

static const Json& archer() { static const Json PLAN = ask("ARCHER"); return PLAN; }

// ─── Reading the answer ──────────────────────────────────────────────────────

static const Json::List& steps(const Json& answer) { return answer["steps"].list(); }
static double number(const Json& json) { return json.number().value(); }
static double score(const Json& answer) { return number(answer["score"]); }
static const Json& worn(const Json& state, int loadout, const char* slot) { return state["loadouts"].at(loadout)["pieces"][slot]; }

static const Json& find_step(const Json& answer, const char* family) {
    static const Json NOTHING;
    for (const Json& step : steps(answer)) { if (step["family"] == Json(family)) return step; }
    return NOTHING;
}

static std::vector<std::string> texts_of(const Json& list, const char* name) {
    std::vector<std::string> out;
    for (const Json& one : list.list()) { if (one[name].text()) out.push_back(*one[name].text()); }
    return out;
}

using Texts = std::vector<std::string>;

// ─── The list ────────────────────────────────────────────────────────────────

TEST(every_step_adds_damage_and_costs_something) {
    CHECK(count_of(steps(archer())) > 15);
    for (const Json& step : steps(archer())) CHECK(number(step["gain_pct"]) > 0.0 && number(step["cost_coins"]) >= 0.0);
}

TEST(applying_the_whole_list_lands_on_the_promised_damage) {
    Json after = ask("ARCHER", { { { "applied" }, texts_of(archer()["steps"], "key") } });
    CHECK(after["applied"]["lost"].is_list() && after["applied"]["lost"].list().empty());
    CHECK(std::abs(number(after["applied"]["cost_coins"]) / number(archer()["summary"]["cost_coins"]) - 1.0) < 1e-9);
    double promised = number(archer()["summary"]["gain_pct"]) / 100.0 + 1.0;
    CHECK(std::abs(std::exp(score(after) - score(archer())) / promised - 1.0) < 1e-9);
}

TEST(the_list_shown_on_the_way_ends_as_the_whole_list) {
    std::vector<Json> shown;
    int starts = 0, again = 0;
    Json whole = ask("ARCHER", {}, [&](const Json& part) {
        if (!part["at"].number()) { starts++; CHECK(shown.empty() && part["answer"]["now"].is_object()); return; }
        const int at = static_cast<int>(number(part["at"]));
        CHECK(at <= count_of(shown));
        if (at < count_of(shown)) again++;
        else shown.emplace_back();
        shown[at] = part["step"];
        CHECK(count_of(part["orders"]["VALUE"].list()) == count_of(shown));
    });
    CHECK(starts == 1 && again > 0 && count_of(shown) >= count_of(steps(whole)));
    for (int n = 0; n < count_of(steps(whole)); n++) CHECK(shown[n] == steps(whole)[n]);
    CHECK(whole == archer());
}

TEST(loading_more_goes_on_after_the_steps_that_are_there) {
    const int loaded = count_of(steps(archer()));
    CHECK(archer()["summary"]["is_list_full"] == Json(true));
    int first_new = -1;
    Json more = ask("ARCHER", { { { "loaded" }, texts_of(archer()["steps"], "key") } }, [&](const Json& part) {
        if (part["steps"].is_list()) CHECK(count_of(part["steps"].list()) == loaded);
        if (first_new < 0 && part["at"].number()) first_new = static_cast<int>(number(part["at"]));
    });
    CHECK(first_new == loaded && count_of(steps(more)) > loaded);
    for (int n = 0; n < loaded; n++) CHECK(steps(more)[n] == steps(archer())[n]);
    CHECK(number(more["summary"]["gain_pct"]) > number(archer()["summary"]["gain_pct"]));
}

TEST(filling_the_bank_is_one_step_until_something_else_is_better) {
    // The bank only becomes worth it after the first list
    Texts first = texts_of(archer()["steps"], "key");
    for (Json budget : { Json(), Json(200e6) }) {
        int banks = 0;
        const Json* last = nullptr;
        Json answer = ask("ARCHER", { { { "applied" }, first }, { { "budget_coins" }, budget } });
        for (const Json& step : steps(answer)) {
            bool is_bank = step["family"] == Json("bank");
            // What goes over the budget has its own step
            CHECK(!is_bank || !last || (*last)["family"] != Json("bank") || (*last)["is_over_budget"] != step["is_over_budget"]);
            banks += is_bank;
            last = &step;
        }
        CHECK(banks > 0);
    }
}

TEST(a_bank_the_player_says_they_have_counts) {
    Json answer = ask("ARCHER", { { { "have" }, Texts{ "bank:300" } } });
    CHECK(answer["now"]["bank_coins"] == Json(300e6));
    CHECK(score(answer) > score(archer()));
}

TEST(a_budget_is_kept_and_only_the_marked_steps_go_over) {
    double fitting = 0.0, all = 0.0;
    for (const Json& step : steps(ask("ARCHER", { { { "budget_coins" }, 60e6 } }))) {
        all += number(step["cost_coins"]);
        if (step["is_over_budget"] == Json(false)) fitting += number(step["cost_coins"]);
    }
    CHECK(fitting > 40e6 && fitting <= 60e6);
    CHECK(all <= 66e6);
}

// Coins that something later in the budget would replace are better spent on something else, however long the list gets
TEST(with_a_budget_nothing_is_bought_that_gets_replaced_within_it) {
    for (const char* of : { "ARCHER", "MAGE" }) {
        const Json answer = ask(of, { { { "budget_coins" }, 400e6 } });
        std::vector<Json> reforged;
        double coins = 0.0;
        for (const Json& step : steps(answer)) {
            if (number(step["cost_coins"]) <= 0.0 || step["is_over_budget"] == Json(true)) continue;
            coins += number(step["cost_coins"]);
            if (step["kind"] != Json("REFORGE")) continue;
            CHECK(!contains(reforged, step["family"]));
            reforged.push_back(step["family"]);
        }
        CHECK(coins > 200e6 && coins <= 400e6);
    }
}

TEST(never_leaves_out_every_form_of_an_upgrade) {
    std::string family;
    for (const std::string& own : texts_of(archer()["steps"], "family")) { if (own.starts_with("enchant:")) { family = own; break; } }
    CHECK(!family.empty());
    CHECK(find_step(ask("ARCHER", { { { "never" }, Texts{ family } } }), family.c_str()).is_null());
}

TEST(something_you_have_is_free_and_not_offered_again) {
    std::string key = *steps(archer())[0]["key"].text();
    Json answer = ask("ARCHER", { { { "have" }, Texts{ key } } });
    CHECK(score(answer) > score(archer()));
    CHECK(!contains(texts_of(answer["steps"], "key"), key));
}

// Its stronger dungeon potion stays after swapping pets, so it is worth buying without ever being out in the fight
TEST(jellyfish_is_offered_for_the_dungeon_potion) {
    auto gain = [](const Texts& have) {
        return find_step(ask("ARCHER", { owning({ "INFINIPOT" }), { { "have" }, have } }), "pet:JELLYFISH")["gain_pct"].number_or_0();
    };
    CHECK(gain({ "profile:INFINIPOT" }) > 1.0);
    CHECK(gain({}) == 0.0);
}

// Stars cost essence, and a bought Toxophilite grows by itself
TEST(stars_and_free_levels) {
    auto answer = [](const Texts& applied) {
        Json bow = basic_request()["profile"]["members"]["someone"]["inventory"]["inv_contents"].at(0);
        put(bow, { "upgrade_level" }, 2);
        put(bow, { "enchantments", "toxophilite" }, 3);
        std::vector<std::string> path = INVENTORY;
        path.push_back("0");
        return ask("ARCHER", { { path, bow }, { { "applied" }, applied } });
    };
    Json plan = answer({});
    double stars = 0.0;
    for (const Json& step : steps(plan)) { if (step["family"] == Json("star:TERMINATOR")) stars += number(step["cost_coins"]); }
    const Json& tox = find_step(plan, "enchant:TERMINATOR:toxophilite");
    CHECK(find_step(plan, "star:TERMINATOR")["from"] == Json(2));
    CHECK(stars == 1'550.0 * 1'000.0 + 35'000.0);
    CHECK(tox["from"] == Json(3) && tox["to"] == Json(10) && tox["cost_coins"] == Json(0.0));
    CHECK(tox.find("pct_per_million") && tox["pct_per_million"].is_null());
    CHECK(answer({ "star:TERMINATOR:5" })["applied"]["cost_coins"] == Json(stars));
    CHECK(worn(plan["now"], 0, "WEAPON")["stars"] == Json(2));
}

TEST(own_limit_for_pieces_that_get_replaced) {
    auto spent = [](double limit) {
        double sum = 0.0;
        for (const Json& step : steps(ask("ARCHER", { { { "limits" }, json_of({ { "replaced_coins", limit } }) } }))) {
            if (step["on"]["name"] == Json("Necron's Chestplate")) sum += number(step["cost_coins"]);
        }
        return sum;
    };
    double none = spent(0.0), some = spent(25e6), all = spent(1e9);
    CHECK(none <= some && some <= all);
}

// An item can only have one ultimate enchant, so buying Swarm just before Duplex is a waste
TEST(an_enchant_that_another_one_replaces_soon_is_skipped) {
    Sources sources;
    sources.bazaar = { { "ENCHANTMENT_ULTIMATE_SWARM_5", 4e3 }, { "ENCHANTMENT_ULTIMATE_REITERATE_5", 40e3 } };
    const Shop books(game(), Prices(game(), sources));
    auto swarm_and_duplex = [&](double at_once_coins, double gain_pct, Json budget = {}) {
        Json limits = json_of({ { "at_once_coins", at_once_coins }, { "soon_coins", 10e6 }, { "soon_gain_pct", gain_pct } });
        double done = 0.0; // the first list up to 1, and one more for each round after it
        Json answer = run(game(), books, request_for("ARCHER", { { { "limits" }, limits }, { { "budget_coins" }, budget } }), [&](const Json& part) {
            if (!part["at"].number()) return;
            const double share = number(part["done"]["share"]), before = done;
            done = share + number(part["done"]["round"]);
            CHECK(share >= 0.0 && share <= 1.0 && done >= before);
        });
        CHECK((done > 1.0) == (budget.is_null() && (at_once_coins > 0.0 || gain_pct > 0.0)));
        return std::pair(!find_step(answer, "enchant:TERMINATOR:ultimate_swarm").is_null(), !find_step(answer, "enchant:TERMINATOR:ultimate_reiterate").is_null());
    };
    CHECK(swarm_and_duplex(0.0, 0.0) == std::pair(true, true));
    CHECK(swarm_and_duplex(0.0, 100.0) == std::pair(false, true));
    CHECK(swarm_and_duplex(1e6, 0.0) == std::pair(false, true)); // however much it gives
    CHECK(swarm_and_duplex(1e6, 0.0, 35e3) == std::pair(true, false)); // the better one is too expensive
}

// All levels at once and before everything that costs coins, also when a book replaces them soon
TEST(levels_from_the_enchanting_table_are_free) {
    Sources sources;
    sources.bazaar = { { "ENCHANTMENT_THUNDERLORD_6", 40e3 } };
    const Shop books(game(), Prices(game(), sources));
    for (bool is_max_only : { false, true }) {
        Json answer = run(game(), books, request_for("MAGE", { { { "is_max_only" }, is_max_only }, { { "budget_coins" }, 0.0 } }), [](const Json&) {});
        int from_table = 0;
        bool is_paid = false;
        for (const Json& step : steps(answer)) {
            is_paid |= number(step["cost_coins"]) > 0.0;
            if (step["way"] != Json("TABLE")) continue;
            from_table++;
            CHECK(!is_paid && step["to"] == Json(step["name"] == Json("Fire Aspect") ? 2 : step["name"] == Json("Triple-Strike") ? 4 : 5) && step["is_over_budget"] == Json(false));
        }
        CHECK(from_table >= 5 && find_step(answer, "enchant:HYPERION@2:thunderlord")["to"] == Json(5));
    }
    Texts keys = texts_of(run(game(), books, request_for("MAGE", {}), [](const Json&) {})["steps"], "key");
    CHECK(contains(keys, "enchant:HYPERION@2:thunderlord:5") && contains(keys, "enchant:HYPERION@2:thunderlord:6"));
}

// It sometimes doesn't work in game
TEST(triple_strike_is_suggested_and_first_strike_never) {
    Texts keys = texts_of(run(game(), shop(), request_for("MAGE", {}), [](const Json&) {})["steps"], "key");
    CHECK(contains(keys, "enchant:HYPERION@2:triple_strike:4"));
    CHECK(std::ranges::none_of(keys, [](const std::string& key) { return key.contains("first_strike"); }));
}

// With Piercing the arrow of Duplex hits once instead of twice. On the Last Breath only its hits before the volleys count.
TEST(piercing_is_taken_off_and_flame_put_on_for_free) {
    auto keys_with = [](const char* of, const char* bow) {
        Json items = Json::List();
        items.push(Json::parse(R"({ "id": "TERMINATOR", "uuid": "bow", "upgrade_level": 5, "enchantments": { "power": 5, "piercing": 1, "ultimate_reiterate": 5 } })"));
        items.push(Json::parse(bow));
        Json answer = ask(of, { { INVENTORY, items }, { { "budget_coins" }, 0.0 }, { { "options", "has_last_breath" }, true } });
        for (const Json& step : steps(answer)) CHECK(number(step["cost_coins"]) == 0.0 || step["is_over_budget"] == Json(true));
        return texts_of(answer["steps"], "key");
    };
    const char* const PIERCING = R"({ "id": "LAST_BREATH", "uuid": "breath", "upgrade_level": 5, "enchantments": { "piercing": 1, "ultimate_reiterate": 1 } })";
    const Texts berserker = keys_with("BERSERKER", PIERCING), archer = keys_with("ARCHER", PIERCING);
    CHECK(contains(berserker, "enchant:TERMINATOR:piercing:0") && contains(archer, "enchant:TERMINATOR:piercing:0"));
    CHECK(contains(berserker, "enchant:LAST_BREATH:flame:2"));
    CHECK(std::ranges::none_of(archer, [](const std::string& key) { return key.contains("LAST_BREATH") || key.contains("flame"); }));
    CHECK(std::ranges::none_of(berserker, [](const std::string& key) { return key.contains("LAST_BREATH") && !key.contains("flame") && !key.contains("piercing"); }));
}

// Better boots make another chestplate better, which costs nothing because the player has it
TEST(free_swaps_go_on_until_nothing_improves) {
    Json own = Json::parse(R"([
        { "id": "WARDEN_HELMET", "uuid": "1", "modifier": "ancient" },
        { "id": "WISE_WITHER_BOOTS", "uuid": "2", "modifier": "ancient" },
        { "id": "SPEED_WITHER_BOOTS", "uuid": "3" },
        { "id": "WISE_WITHER_CHESTPLATE", "uuid": "4", "modifier": "ancient", "rarity_upgrades": 1, "upgrade_level": 5 },
        { "id": "POWER_WITHER_CHESTPLATE", "uuid": "5", "modifier": "ancient", "rarity_upgrades": 1, "upgrade_level": 5 }
    ])");
    // With the free enchants the plan takes another way
    Texts never;
    for (const Enchant& enchant : game().enchants) {
        if (enchant.table_levels == 0) continue;
        for (const char* sword : { "HYPERION", "HYPERION@2" }) never.push_back(join("enchant:", sword, ":", enchant.id));
    }
    int swaps = 0;
    for (const Json& step : steps(ask("MAGE", { { INVENTORY, added_to(INVENTORY, own) }, { { "never" }, never } }))) {
        if (step["kind"] != Json("OWN_PIECE")) continue;
        swaps++;
        CHECK(number(step["cost_coins"]) > 0.0);
    }
    CHECK(swaps > 0);
}

// The head is put away between the two steps, but its coins are not wasted
TEST(a_piece_can_be_worn_again_with_only_the_part_it_needs) {
    Texts keys;
    for (const Json& step : steps(ask("BERSERKER", { owning({ "SPEED_WITHER_HELMET", "POWER_WITHER_BOOTS" }) }))) {
        if (step["key"].text()->starts_with("item:GOLD_NECRON_HEAD:")) keys.push_back(join(*step["key"].text(), " ", number(step["cost_coins"])));
    }
    CHECK(count_of(keys) == 2 && keys[0].ends_with(" 0") && keys[1].ends_with(" 400000"));
}

TEST(accessories_count_as_rare_as_they_are_now_and_a_new_abicase_counts_the_contacts) {
    Sources sources;
    sources.skyhelper = { { "ABICASE", 1e6 } };
    const Shop cases(game(), Prices(game(), sources));
    const std::vector<std::string> CONTACTS = { "profile", "members", "someone", "nether_island_player_data", "abiphone", "active_contacts" };
    auto power = [&](const char* own, const Texts& applied) {
        Request request = request_for("ARCHER", {
            { INVENTORY, added_to(INVENTORY, Json::parse(own)) }, { CONTACTS, Json::parse(R"(["a", "b", "c", "d", "e", "f", "g", "h", "i"])") },
            { { "applied" }, applied },
        });
        return number(run(game(), cases, request, [](const Json&) {})["now"]["magical_power"]["outside"]);
    };
    CHECK(power(R"([{ "id": "PULSE_RING" }])", {}) == 5.0);
    CHECK(power(R"([{ "id": "PULSE_RING", "shown_rarity": "LEGENDARY" }])", {}) == 16.0);
    CHECK(power(R"([{ "id": "PULSE_RING", "shown_rarity": "MYTHIC", "rarity_upgrades": 1 }])", {}) == 22.0);
    CHECK(power("[]", {}) == 0.0 && power("[]", { "accessory:ABICASE:00" }) == 8.0 + 4.0);
}

// Nobody can get the better skulls, so a price for one doesn't make the best real one outdated
TEST(max_levels_only_still_offers_the_best_accessory_there_is) {
    Sources sources;
    sources.skyhelper = { { "MASTER_SKULL_TIER_6", 1e6 }, { "MASTER_SKULL_TIER_7", 1e6 }, { "MASTER_SKULL_TIER_10", 1e6 } };
    const Shop skulls(game(), Prices(game(), sources));
    const Json answer = run(game(), skulls, request_for("ARCHER", { { { "is_max_only" }, true } }), [](const Json&) {});
    Texts keys;
    for (const Json& step : steps(answer)) { if (step["key"].text()->starts_with("accessory:MASTER_SKULL")) keys.push_back(*step["key"].text()); }
    CHECK(keys == Texts{ "accessory:MASTER_SKULL_TIER_7:00" });
}

// Two contacts give 1 Magical Power
TEST(contacts_are_offered_with_an_abicase_and_with_more_slots_once_the_phone_is_full) {
    Sources sources;
    sources.skyhelper = { { "HELIXIS", 1e6 }, { "FIGSTONE", 2e6 }, { "DRAGON_SCALE", 3e6 }, { "TRIO_CONTACTS_ADDON", 6e6 } };
    const Shop npcs(game(), Prices(game(), sources));
    struct Rows { Texts coins; std::string free, quest; };
    auto rows = [&](const char* own, int trios, const Texts& active) {
        std::vector<std::string> phone = { "profile", "members", "someone", "nether_island_player_data", "abiphone" };
        Json done = json_of({ { "dusk", json_of({ { "completed_quest", true } }) } });
        Json of_phone = json_of({ { "active_contacts", active }, { "trio_contact_addons", trios }, { "contact_data", done } });
        Json answer = run(
            game(), npcs, request_for("ARCHER", { { INVENTORY, added_to(INVENTORY, Json::parse(own)) }, { phone, of_phone } }), [](const Json&) {}
        );
        Rows out;
        for (const Json& step : steps(answer)) {
            if (step["kind"] == Json("CONTACTS")) out.coins.push_back(join(*step["key"].text(), " ", whole(number(step["cost_coins"]) / 1e3)));
        }
        for (const Json& step : answer["profile_upgrades"].list()) {
            std::string shown = step["contacts"].is_list() ? join(whole(number(step["amount"])), " of ", count_of(step["contacts"].list())) : "";
            if (step["kind"] == Json("FREE_CONTACTS"))  out.free = shown;
            if (step["kind"] == Json("QUEST_CONTACTS")) out.quest = shown;
        }
        return out;
    };
    const char* const PHONE_AND_CASE = R"([{ "id": "ABICASE" }, { "id": "ABIPHONE_BASIC" }])";
    Texts free_ones;
    int quests = 0;
    for (const Contact& contact : game().contacts) {
        if (contact.is_free()) free_ones.push_back(contact.id);
        quests += contact.needs_quest;
    }

    // 6 slots, 2 of them left. For the next pair of free ones, a phone is cheaper than a Trio.
    Rows two_left = rows(PHONE_AND_CASE, 0, { "a", "b", "c", "d" });
    CHECK(two_left.free == "2 of 2" && two_left.quest.empty());
    CHECK(!two_left.coins.empty() && two_left.coins[0] == "contacts:ABIPHONE_XI_ULTRA+aranya+clerk_seraphine 500");

    // The best phone and 22 slots, 2 of them left. Everything free is there but Dusk, whose quest is done, and so is what NPCs sell for coins.
    for (const char* id : { "a", "b", "drill_fuel_mechanic", "oringo", "tomioka" }) free_ones.push_back(id);
    CHECK(count_of(free_ones) == 20);
    Rows two_slots = rows(R"([{ "id": "ABICASE" }, { "id": "ABIPHONE_FLIP_PLUS_LUNAR" }])", 3, free_ones);
    CHECK(two_slots.free.empty() && two_slots.quest == join("2 of ", quests));
    CHECK(count_of(two_slots.coins) >= 2 && two_slots.coins[0] == "contacts:archie+dusk 1000" && two_slots.coins[1] == "contacts:rosemary+tyzzo 11000");

    Rows without_case = rows(R"([{ "id": "ABIPHONE_BASIC" }])", 0, { "a" });
    CHECK(without_case.free.empty() && without_case.quest.empty() && without_case.coins.empty());
}

// ─── Bosses ──────────────────────────────────────────────────────────────────

TEST(goldor_stands_for_the_withers_unless_they_are_separate) {
    auto bosses = [](const char* of, bool is_separate) {
        return texts_of(ask(of, { { { "options", "has_separate_withers" }, is_separate } })["now"]["bosses"], "boss");
    };
    CHECK(bosses("ARCHER", false) == Texts({ "GOLDOR", "DRAGONS" }));
    CHECK(bosses("MAGE", false) == Texts({ "GOLDOR", "DRAGONS" }));
    CHECK(bosses("MAGE", true) == Texts({ "MAXOR", "STORM", "GOLDOR", "NECRON", "DRAGONS" }));
}

TEST(damage_before_defence_leaves_out_ice_spray_and_twap) {
    auto goldor = [](bool has_debuffs) {
        return ask("ARCHER", { { { "options", "has_ice_spray" }, has_debuffs }, { { "options", "has_poison" }, has_debuffs } })["now"]["bosses"].at(0);
    };
    Json with = goldor(true), without = goldor(false);
    CHECK_NEAR(number(with["hit"]) / number(without["hit"]), 1.21 * 1.1);
    for (const char* value : { "hit_before_defence", "dps_before_defence" }) CHECK_NEAR(number(with[value]) / number(without[value]), 1.0);
    CHECK(number(without["hit_before_defence"]) > number(without["hit"]) * 10.0);
    // The steps of a hit show it above Ice Spray, and above the defense with both in it
    std::vector<double> before;
    for (const Json& step : with["damage"]["hits"].at(0)["steps"].list()) { if (step["damage_before"].number()) before.push_back(number(step["damage_before"])); }
    CHECK(before.size() == 2);
    CHECK_NEAR(before[0], number(with["hit_before_defence"]));
    CHECK_NEAR(before[1] / before[0], 1.21 * 1.1);
}

TEST(usual_weights_of_the_bosses) {
    struct Case { const char* of; double withers; };
    for (bool is_split : { false, true }) {
        for (Case one : { Case{ "ARCHER", 50.0 }, Case{ "BERSERKER", 35.0 }, Case{ "MAGE", 80.0 } }) {
            CHECK_NEAR(number(ask(one.of, { { { "options", "has_separate_withers" }, is_split } })["weights_pct"]["WITHERS"]), one.withers);
        }
    }
    CHECK(usual_weights(game())["BERSERKER"] == json_of({ { "MAXOR", 0 }, { "STORM", 0 }, { "GOLDOR", 30 }, { "NECRON", 5 }, { "DRAGONS", 65 }, { "WITHERS", 35 } }));
    CHECK_NEAR(
        number(ask("MAGE", { { { "options", "weights" }, json_of({ { "GOLDOR", 10 }, { "DRAGONS", 30 } }) } })["weights_pct"]["WITHERS"]),
        25.0
    );
}

TEST(a_boss_without_weight_is_left_out) {
    Change split = { { "options", "has_separate_withers" }, true };
    Json two = json_of({ { "MAXOR", 0 }, { "STORM", 5 }, { "GOLDOR", 5 }, { "NECRON", 0 }, { "DRAGONS", 0 } });
    CHECK(texts_of(ask("MAGE", { split, { { "options", "weights" }, two } })["now"]["bosses"], "boss") == Texts({ "STORM", "GOLDOR" }));
    // Usually only Mages fight Maxor, but everyone can count him
    CHECK(texts_of(ask("ARCHER", { split })["now"]["bosses"], "boss") == Texts({ "STORM", "GOLDOR", "NECRON", "DRAGONS" }));
    CHECK(texts_of(ask("ARCHER", { split, { { "options", "weights" }, json_of({ { "MAXOR", 5 }, { "DRAGONS", 5 } }) } })["now"]["bosses"], "boss") == Texts({ "MAXOR", "DRAGONS" }));
    CHECK(problem_of("MAGE", { split, { { "options", "weights" }, json_of({ { "MAXOR", 0 }, { "DRAGONS", 0 } }) } }) == BAD_REQUEST);
}

// Only dragons count here, so Smite is worth nothing overall and belongs in the red section
TEST(an_upgrade_that_only_helps_bosses_that_barely_count_is_a_trade_off) {
    Json weights = json_of({ { "MAXOR", 1e-6 }, { "STORM", 1e-6 }, { "GOLDOR", 1e-6 }, { "NECRON", 1e-6 }, { "DRAGONS", 1 } });
    Json answer = ask("MAGE", { { { "options", "has_separate_withers" }, true }, { { "options", "weights" }, weights } });
    auto find_smite = [](const Json& list) -> const Json* {
        for (const Json& step : list.list()) { if (step["kind"] == Json("ENCHANT") && step["name"] == Json("Smite")) return &step; }
        return nullptr;
    };
    CHECK(!find_smite(answer["steps"]));
    const Json* smite = find_smite(answer["trade_offs"]);
    CHECK(smite);
    if (!smite) return;
    const Json& bosses = (*smite)["details"]["bosses"];
    CHECK(number(bosses.at(0)["dps"]["change_pct"]) > 0.5);
    CHECK(std::abs(number(bosses.at(4)["dps"]["change_pct"])) < 1e-6);
    bool skips_dragons = false;
    for (const Json& bad : (*smite)["details"]["bad"].list())
        skips_dragons |= bad["id"] == Json("SKIPS") && bad["bosses"] == Json(Texts{ "DRAGONS" });
    CHECK(skips_dragons);
}

TEST(trade_offs_never_raise_the_damage_overall) {
    for (const char* of : { "ARCHER", "BERSERKER", "MAGE" }) {
        for (const Json& one : ask(of)["trade_offs"].list()) CHECK(number(one["gain_pct"]) < 1e-3);
    }
}

// A better Ragnarock helps against every boss with its ability, but that is no reason to hit one of them with it
TEST(a_weapon_is_only_suggested_for_bosses_it_does_more_damage_to) {
    Json items = Json::parse(R"([
        { "id": "HYPERION", "uuid": "sword", "upgrade_level": 5, "modifier": "heroic", "hot_potato_count": 15, "rarity_upgrades": 1, "enchantments": { "smite": 6 } },
        { "id": "RAGNAROCK_AXE", "uuid": "axe", "art_of_war_count": 1, "gems": { "COMBAT_0": "PERFECT", "COMBAT_0_gem": "SAPPHIRE" } }
    ])");
    Json answer = ask("MAGE", { { INVENTORY, items }, { { "options", "has_separate_withers" }, true } });
    CHECK(!find_step(answer, "reforge:RAGNAROCK_AXE:epic").is_null());
    for (const char* list : { "steps", "trade_offs" }) {
        for (const Json& row : answer[list].list()) CHECK(row["family"] != Json("item:RAGNAROCK_AXE"));
    }
}

// ─── Gear and picks ──────────────────────────────────────────────────────────

TEST(bows_are_never_swapped_and_the_mage_swaps_to_execute) {
    CHECK(worn(archer()["now"], 0, "WEAPON2").is_null());
    Json mage = ask("MAGE");
    CHECK(worn(mage["now"], 0, "WEAPON")["key"] == Json("sword"));
    CHECK(worn(mage["now"], 0, "WEAPON2")["key"] == Json("sword-2"));
    CHECK(number(mage["now"]["bosses"].at(0)["swap"]["gain_pct"]) > 1.0);
}

static const Change EACH_WITHER = { { "options", "has_separate_withers" }, true };

// What is worn against each boss, by its key
static Texts worn_keys(const Json& state, const char* slot) {
    Texts out;
    for (const Json& loadout : state["loadouts"].list()) out.push_back(loadout["pieces"][slot].is_null() ? "" : *loadout["pieces"][slot]["key"].text());
    return out;
}

TEST(every_piece_and_pet_can_change_between_bosses) {
    Change two_bows = { INVENTORY, Json::parse(R"([
        { "id": "TERMINATOR", "uuid": "strong", "upgrade_level": 10, "rarity_upgrades": 1, "enchantments": { "power": 6 } },
        { "id": "TERMINATOR", "uuid": "hunter", "upgrade_level": 10, "enchantments": { "power": 6, "dragon_hunter": 5 } }
    ])") };
    Change with_wolf = { PETS, added_to(PETS, Json::parse(R"([{ "type": "WOLF", "tier": "LEGENDARY", "exp": 3e8, "heldItem": null }])")) };
    for (const char* of : { "ARCHER", "BERSERKER" }) {
        Json now = ask(of, { two_bows })["now"];
        CHECK(worn_keys(now, "WEAPON") == Texts({ "strong", "hunter" }));
        Json other = Json::parse(R"([{ "slot": "CHESTPLATE", "bosses": ["DRAGONS"], "key": "storm" }])");
        CHECK(worn_keys(ask(of, { { { "forced" }, other } })["now"], "CHESTPLATE") == Texts({ "chest", "storm" }));
    }

    Json picked = Json::parse(R"([{ "slot": "WEAPON", "bosses": ["STORM"], "key": "hunter" }, { "slot": "PET", "bosses": ["STORM"], "id": "WOLF" }])");
    Json each = ask("ARCHER", { two_bows, with_wolf, EACH_WITHER, { { "forced" }, picked } })["now"];
    CHECK(worn_keys(each, "WEAPON") == Texts({ "hunter", "strong", "strong", "hunter" }));
    for (int n = 0; n < 4; n++) CHECK((each["loadouts"].at(n)["pet"]["id"] == Json("WOLF")) == (n == 0));

    // Trying a pet for some of the bosses leaves the others alone
    Json tries = Json::parse(R"([{ "id": "all", "what": { "kind": "PET", "pet": "WOLF", "rarity": "LEGENDARY", "item": null } },
        { "id": "dragons", "bosses": ["DRAGONS"], "what": { "kind": "PET", "pet": "WOLF", "rarity": "LEGENDARY", "item": null } }])");
    Json tried = try_out(game(), shop(), request_for("ARCHER", { two_bows, with_wolf, { { "tries" }, tries } }))["tries"];
    CHECK(tried.at(1)["bosses"] == Json(Texts{ "DRAGONS" }) && tried.at(0)["bosses"] == Json(Texts()));
    CHECK(number(tried.at(0)["gain_pct"]) < number(tried.at(1)["gain_pct"]) && number(tried.at(1)["gain_pct"]) < 0.0);

    // One of them alone has nothing of its own while Goldor stands for all withers
    Json together = ask("ARCHER", { two_bows, with_wolf, { { "forced" }, picked } })["now"];
    CHECK(worn_keys(together, "WEAPON")[0] == "strong" && together["loadouts"].at(0)["pet"]["id"] != Json("WOLF"));
}

TEST(nothing_is_swapped_for_a_boss_without_weight) {
    const Change bows = { INVENTORY, Json::parse(R"([
        { "id": "TERMINATOR", "uuid": "strong", "upgrade_level": 10, "rarity_upgrades": 1, "enchantments": { "power": 6 } },
        { "id": "TERMINATOR", "uuid": "hunter", "upgrade_level": 10, "enchantments": { "power": 6, "dragon_hunter": 5 } }
    ])") };
    const Change with_dragons = { { "options", "weights" }, json_of({ { "GOLDOR", 1 }, { "DRAGONS", 1 } }) }, only_goldor = { { "options", "weights" }, json_of({ { "GOLDOR", 1 }, { "DRAGONS", 0 } }) };
    for (const char* of : { "ARCHER", "BERSERKER" }) {
        CHECK(worn_keys(ask(of, { bows, EACH_WITHER, with_dragons })["now"], "WEAPON") == Texts({ "strong", "hunter" }));
        const Json one = ask(of, { bows, EACH_WITHER, only_goldor });
        CHECK(worn_keys(one["now"], "WEAPON") == Texts({ "strong" }));
        for (const Json& step : steps(one)) CHECK(step["bosses"].is_null() || step["bosses"].list().empty());
    }
}

// Nobody sells Critical 7 or what it is made with, so the copy has 6
TEST(a_second_weapon_is_one_offer_for_all_bosses_with_the_same_first_one) {
    Sources sources;
    sources.bazaar = { { "ENCHANTMENT_CRITICAL_6", 1e6 }, { "ENCHANTMENT_EXECUTE_6", 20e6 }, { "ENCHANTMENT_PROSECUTE_6", 50e6 }, { "ESSENCE_WITHER", 1e3 }, { "IMPLOSION_SCROLL", 1e9 } };
    sources.skyhelper = { { "HYPERION", 500e6 } };
    const Change one_sword = { INVENTORY, Json::parse(R"([
        { "id": "HYPERION", "uuid": "sword", "upgrade_level": 5, "ability_scroll": ["a", "b", "c"], "enchantments": { "critical": 7, "prosecute": 6 } }
    ])") };
    const Change every_boss = { { "options", "weights" }, json_of({ { "MAXOR", 1 }, { "STORM", 1 }, { "GOLDOR", 1 }, { "NECRON", 1 }, { "DRAGONS", 1 } }) };
    const Json answer = run(game(), Shop(game(), Prices(game(), sources)), request_for("MAGE", { one_sword, EACH_WITHER, every_boss }), [](const Json&) {});
    int found = 0;
    for (const Json& step : steps(answer)) {
        if (step["kind"] != Json("SECOND_WEAPON")) continue;
        found++;
        const Json& enchants = step["piece"]["made_of"]["enchants"];
        CHECK(enchants["execute"] == Json(6) && enchants["critical"] == Json(6) && enchants["prosecute"].is_null());
        CHECK(number(step["cost_coins"]) > 520e6 && number(step["cost_coins"]) < 600e6 && number(step["gain_pct"]) > 1.0);
    }
    CHECK(found == 1);
    for (int n = 0; n < 5; n++) CHECK(worn(answer["end"], n, "WEAPON2")["id"] == Json("HYPERION"));
}

TEST(a_second_bow_with_another_ultimate_is_for_the_bosses_it_is_better_against) {
    Sources sources;
    sources.bazaar = { { "ENCHANTMENT_ULTIMATE_REITERATE_5", 6e6 }, { "ENCHANTMENT_POWER_6", 1e6 }, { "ESSENCE_DRAGON", 1e3 } };
    sources.skyhelper = { { "TERMINATOR", 100e6 } };
    const Shop bows(game(), Prices(game(), sources));
    const char* const TEMPO = R"({ "id": "TERMINATOR", "uuid": "tempo", "upgrade_level": 5, "modifier": "hasty", "enchantments": { "power": 6, "ultimate_fatal_tempo": 5 } })";
    const char* const SPARE = R"({ "id": "TERMINATOR", "uuid": "spare", "upgrade_level": 5, "modifier": "hasty", "enchantments": { "power": 5 } })";
    Change with_tiger = { PETS, added_to(PETS, Json::parse(R"([{ "type": "TIGER", "tier": "LEGENDARY", "exp": 3e8, "heldItem": null }])")) };
    Change slow_goldor = { { "options", "kill_seconds" }, json_of({ { "GOLDOR", 60 } }) };
    Change mostly_goldor = { { "options", "weights" }, json_of({ { "GOLDOR", 70 }, { "DRAGONS", 30 } }) };
    auto second_bow = [&](bool has_spare) {
        Json items = Json::List();
        items.push(Json::parse(TEMPO));
        if (has_spare) items.push(Json::parse(SPARE));
        return find_step(run(game(), bows, request_for("BERSERKER", { { INVENTORY, items }, with_tiger, slow_goldor, mostly_goldor }), [](const Json&) {}), "item:TERMINATOR");
    };
    Json bought = second_bow(false), own = second_bow(true);
    CHECK(bought["kind"] == Json("NEW_PIECE") && number(bought["cost_coins"]) >= 106e6);
    CHECK(own["kind"] == Json("OWN_PIECE") && number(own["cost_coins"]) < 10e6);
    for (const Json* one : { &bought, &own }) {
        CHECK((*one)["bosses"] == Json(Texts{ "DRAGONS" }) && (*one)["is_another"] == Json(true) && (*one)["replaces"].is_null());
        CHECK(number((*one)["gain_pct"]) > 0.0);
    }
}

TEST(forced_gear_stays_and_missing_pieces_are_named) {
    Json answer =
        ask("MAGE",
            { { { "forced" },
                Json::parse(R"([{ "slot": "CHESTPLATE", "key": "chest" }, { "slot": "BELT", "key": "sold", "id": "ADAPTIVE_BELT" }])") } });
    for (const char* when : { "now", "end" }) CHECK(worn(answer[when], 0, "CHESTPLATE")["key"] == Json("chest"));
    CHECK(answer["missing"].at(0)["key"] == Json("sold"));
}

TEST(gear_and_pets_the_player_changed_count_as_if_they_were_like_that) {
    Json forced = Json::parse(R"([
        { "slot": "WEAPON", "bosses": ["DRAGONS"], "key": "bow", "id": "TERMINATOR", "changes": { "reforge": "hasty", "is_recombobulated": true, "stars": 5, "master_stars": 1,
          "potato_books": 15, "has_art_of_war": false, "has_scrolls": false, "gems": [], "enchants": { "power": 7 } } },
        { "slot": "PET", "key": "GOLDEN_DRAGON:LEGENDARY:MINOS_RELIC", "id": "GOLDEN_DRAGON", "changes": { "from": "GOLDEN_DRAGON:LEGENDARY:", "item": "MINOS_RELIC" } }
    ])");
    Json changed = ask("ARCHER", { { { "forced" }, forced } });
    for (int n = 0; n < 2; n++) { // it is the same bow against withers
        const Json& bow = worn(changed["now"], n, "WEAPON");
        CHECK(bow["key"] == Json("bow") && bow["reforge"] == Json("Hasty") && bow["master_stars"] == Json(1) && bow["is_recombobulated"] == Json(true));
        CHECK(bow["made_of"]["enchants"]["power"] == Json(7) && !bow["made_of"]["enchants"]["overload"].number());
        CHECK(changed["now"]["loadouts"].at(n)["pet"]["item"] == Json("Minos Relic"));
    }
    CHECK(score(changed) > score(archer()));
    for (const char* bought : { "recombobulate:TERMINATOR", "potato_books:TERMINATOR", "enchant:TERMINATOR:power" }) CHECK(find_step(changed, bought).is_null());
    CHECK(changed["missing"].list().empty());

    // Into another item and another pet, both for just one group of bosses
    forced = Json::parse(R"([
        { "slot": "CHESTPLATE", "key": "chest", "id": "POWER_WITHER_CHESTPLATE", "changes": { "item": "SKELETON_MASTER_CHESTPLATE", "tier": 10, "boost_pct": 50, "reforge": "ancient",
          "is_recombobulated": true, "stars": 5, "master_stars": 5, "potato_books": 0, "has_art_of_war": false, "has_scrolls": false, "gems": [], "enchants": {} } },
        { "slot": "PET", "bosses": ["DRAGONS"], "key": "SHEEP:EPIC:", "id": "SHEEP", "changes": { "from": "GOLDEN_DRAGON:LEGENDARY:", "pet": "SHEEP", "rarity": "EPIC", "item": null } }
    ])");
    changed = ask("ARCHER", { { { "forced" }, forced } });
    CHECK(changed["missing"].list().empty() && changed["now"]["loadouts"].at(1)["pet"]["id"] == Json("SHEEP"));
    const Json& chest = worn(changed["now"], 0, "CHESTPLATE");
    CHECK(chest["key"] == Json("chest") && chest["id"] == Json("SKELETON_MASTER_CHESTPLATE") && chest["tier"] == Json(10) && chest["boost_pct"] == Json(50));

    // Only while the piece is picked for a boss that counts
    forced = Json::parse(R"([{ "slot": "WEAPON", "bosses": ["STORM"], "key": "bow", "changes": { "is_recombobulated": true, "master_stars": 0, "potato_books": 0,
        "has_art_of_war": false, "has_scrolls": false, "gems": [], "enchants": {} } }])");
    CHECK(score(ask("ARCHER", { { { "forced" }, forced } })) == score(archer()));
}

TEST(a_picked_pet_and_power_stone_stay) {
    Change with_wolf = { PETS, added_to(PETS, Json::parse(R"([{ "type": "WOLF", "tier": "LEGENDARY", "exp": 3e8, "heldItem": null }])")) };
    Json picked = Json::parse(R"([{ "slot": "PET", "key": "WOLF:EPIC:SOLD_ITEM", "id": "WOLF" }, { "slot": "PET", "key": "gone", "id": "BEE" }])");
    Json answer = ask("ARCHER", { with_wolf, { { "forced" }, picked }, { { "power_stones" }, Json::parse(R"([{ "power": "SILKY" }])") } });
    for (const char* when : { "now", "end" }) {
        for (const Json& loadout : answer[when]["loadouts"].list()) CHECK(loadout["pet"]["id"] == Json("WOLF") && loadout["power_stone"] == Json("Silky"));
    }
    CHECK(answer["missing"].at(0)["id"] == Json("BEE"));
    for (const Json& step : steps(answer))
        CHECK(step["kind"] != Json("POWER") && (step["kind"] != Json("PET") || step["boosts_potion"] == Json(true)));

    Json only_dragons = ask("ARCHER", { with_wolf, { { "forced" }, Json::parse(R"([{ "slot": "PET", "bosses": ["DRAGONS"], "id": "WOLF" }])") } });
    CHECK(only_dragons["now"]["loadouts"].at(0)["pet"]["id"] == Json("GOLDEN_DRAGON"));
    CHECK(only_dragons["now"]["loadouts"].at(1)["pet"]["id"] == Json("WOLF"));
}

// Everything that is worn, the power stone and all tuning can be changed before a boss
TEST(a_pet_for_one_wither_changes_nothing_about_the_others) {
    Change with_wolf = { PETS, added_to(PETS, Json::parse(R"([{ "type": "WOLF", "tier": "LEGENDARY", "exp": 3e8, "heldItem": null }])")) };
    auto bosses = [&](const char* forced) {
        return ask("BERSERKER", { with_wolf, { { "options", "has_separate_withers" }, true }, { { "magical_power" }, json_of({ { "outside", 2000 } }) }, { { "forced" }, Json::parse(forced) } })["now"]["bosses"];
    };
    // Goldor, Necron and the dragons
    const Json usual = bosses("[]"), picked = bosses(R"([{ "slot": "PET", "bosses": ["GOLDOR"], "id": "WOLF" }])");
    CHECK(number(picked.at(0)["dps"]) < number(usual.at(0)["dps"]));
    for (int other : { 1, 2 }) CHECK(picked.at(other)["dps"] == usual.at(other)["dps"]);
}

TEST(a_power_stone_can_be_another_one_for_each_boss) {
    Change is_split = { { "options", "has_separate_withers" }, true }, unlocked = { { "profile", "members", "someone", "accessory_bag_storage", "unlocked_powers" }, Json::parse(R"(["bloody", "silky", "shaded", "strong"])") };
    Change much_power = { { "magical_power" }, json_of({ { "in_dungeon", 2000 } }) };
    auto with = [&](Change change) { return ask("BERSERKER", { is_split, unlocked, much_power, change }); };
    auto stone = [](const Json& answer, int loadout) { return answer["now"]["loadouts"].at(loadout)["power_stone"]; };
    // Goldor, Necron and the dragons
    const Json usual = with({ { "power_stones" }, Json::List() }), picked = with({ { "power_stones" }, Json::parse(R"([{ "power": "SILKY", "bosses": ["NECRON"] }])") });
    CHECK(stone(picked, 1) == Json("Silky") && stone(usual, 1) != Json("Silky") && number(picked["now"]["bosses"].at(1)["dps"]) < number(usual["now"]["bosses"].at(1)["dps"]));
    for (int other : { 0, 2 }) CHECK(stone(picked, other) == stone(usual, other) && picked["now"]["bosses"].at(other)["dps"] == usual["now"]["bosses"].at(other)["dps"]);

    // No other unlocked one is better against any boss
    for (const Json& one : usual["power_stones"].list()) {
        for (const auto& [boss, change] : one["changes"].object()) CHECK(one["is_unlocked"] != Json(true) || number(change) < 1e-6);
    }

    Request request = request_for("BERSERKER", { is_split, much_power, { { "tries" }, Json::parse(R"([{ "id": "silky", "bosses": ["NECRON"], "what": { "kind": "POWER", "power": "SILKY" } }])") } });
    const Json tried = try_out(game(), shop(), request)["tries"].at(0);
    CHECK(tried["bosses"] == Json::parse(R"(["NECRON"])") && number(tried["gain_pct"]) != 0.0);
}

TEST(a_speed_cap_only_counts_for_its_boss) {
    Change much_power = { { "magical_power" }, json_of({ { "outside", 2000 } }) };
    auto with = [&](bool is_split, const char* caps) { return ask("BERSERKER", { much_power, { { "options", "has_separate_withers" }, is_split }, { { "options", "speed_caps" }, Json::parse(caps) } }); };
    auto points = [](const Json& answer, int loadout) {
        for (const Json& own : answer["now"]["loadouts"].at(loadout)["tuning"].list()) { if (own["stat"] == Json("SPEED")) return number(own["points"]); }
        return 0.0;
    };
    auto dps = [](const Json& answer, int target) { return number(answer["now"]["bosses"].at(target)["dps"]); };

    // Goldor, Necron and the dragons
    const Json same = with(true, "{}"), own = with(true, R"({ "NECRON": 100 })");
    CHECK(points(same, 0) > 0.0 && points(same, 1) > 0.0);
    CHECK(points(own, 1) == 0.0 && dps(own, 1) > dps(same, 1));
    for (int other : { 0, 2 }) CHECK(own["now"]["loadouts"].at(other)["tuning"] == same["now"]["loadouts"].at(other)["tuning"] && dps(own, other) == dps(same, other));

    // Goldor stands for all withers here, and the details still have the others
    const Json together = with(false, R"({ "GOLDOR": 100 })");
    CHECK(points(together, 0) == 0.0 && points(together, 1) > 0.0);
    CHECK(steps(together).at(0)["details"]["bosses"].list().size() == 3);
}

TEST(typed_tuning_points_stay_and_the_rest_is_spent) {
    auto tuned = [](const char* points) {
        Json typed = Json::List();
        typed.push(json_of({ { "bosses", Texts{ "DRAGONS" } }, { "points", Json::parse(points) } }));
        return ask("MAGE", { { { "magical_power" }, json_of({ { "outside", 1000 } }) }, { { "tuning" }, typed } });
    };
    // Without a stat it is the sum of all of them
    auto points = [](const Json& answer, int loadout, std::string_view stat = "") {
        double sum = 0.0;
        for (const Json& own : answer["now"]["loadouts"].at(loadout)["tuning"].list()) {
            if (stat.empty() || own["stat"] == Json(stat)) sum += number(own["points"]);
        }
        return sum;
    };
    Json some = tuned(R"({ "SPEED": 7, "CRIT_DAMAGE": 0 })");
    CHECK(points(some, 1, "SPEED") == 7.0 && points(some, 1, "CRIT_DAMAGE") == 0.0 && points(some, 1) == 100.0);
    CHECK(points(some, 0, "SPEED") != 7.0);
    Json all = tuned(R"({ "ATTACK_SPEED": 1, "SPEED": 2, "STRENGTH": 3, "CRIT_DAMAGE": 4, "CRIT_CHANCE": 5, "INTELLIGENCE": 6 })");
    CHECK(points(all, 1, "ATTACK_SPEED") == 1.0 && points(all, 1, "SPEED") == 2.0 && points(all, 1) == 100.0);
    CHECK(points(tuned(R"({ "STRENGTH": 5000 })"), 1, "STRENGTH") == 100.0);
}

TEST(typed_magical_power_replaces_the_one_of_the_bag) {
    Json typed = json_of({ { "in_dungeon", 1500 }, { "outside", 900 } });
    Json answer = ask("ARCHER", { { { "magical_power" }, typed } });
    CHECK(answer["now"]["magical_power"] == typed);
    CHECK(score(answer) > score(archer()));
}

// Necron's armour for a Mage, any chestplate with a Skeleton Master one owned
TEST(armour_is_picked_by_damage_alone) {
    for (const char* of : { "ARCHER", "BERSERKER", "MAGE" }) {
        Json answer = ask(of, { owning({ "SKELETON_MASTER_CHESTPLATE", "DIAMOND_NECRON_HEAD", "SPEED_WITHER_CHESTPLATE", "POWER_WITHER_BOOTS" }) });
        for (const Json& slot : answer["slots"].list()) {
            if (!contains(Texts{ "HELMET", "CHESTPLATE", "LEGGINGS", "BOOTS" }, *slot["slot"].text())) continue;
            for (const Json& option : slot["options"].list()) {
                CHECK(option["is_skipped"] == Json(false));
                for (const auto& [_, change] : option["changes"].object()) CHECK(number(change) < 1e-3);
            }
        }
    }
}

// ─── What the profile doesn't show ───────────────────────────────────────────

// Only what the profile shows or the player says counts. The rest is a profile upgrade.
TEST(potion_beacon_and_switched_off_accessories) {
    Json items = Json::parse(
        R"([{ "id": "INFINIPOT", "uuid": "1" }, { "id": "HANDY_BLOOD_CHALICE", "uuid": "2", "accessory_disabled": 1 }, { "id": "POCKET_ESPRESSO_MACHINE", "uuid": "3" }])"
    );
    auto answer = [&](const Texts& have) { return ask("BERSERKER", { { INVENTORY, added_to(INVENTORY, items) }, { { "have" }, have } }); };
    auto switches = [](const Json& from) {
        std::map<std::string, Json> out;
        for (const Json& step : from["profile_upgrades"].list()) { if (step["key"].text()) out[*step["key"].text()] = step["level"]; }
        return out;
    };
    Json none = answer({}), all = answer({ "profile:BEACON", "profile:HANDY_BLOOD_CHALICE", "profile:INFINIPOT" });
    std::map<std::string, Json> expected = { { "profile:BEACON", Json() }, { "profile:HANDY_BLOOD_CHALICE", 7 }, { "profile:INFINIPOT", 7 } };
    CHECK(switches(none) == expected);
    CHECK(switches(all).empty());
    CHECK(score(all) > score(none));
}

// The radio only helps through the ring. Goldor lives long enough for the ferocity of a flare.
TEST(buffs_count_and_are_suggested_only_while_they_are_on) {
    auto plan = [](const Texts& owned, const Texts& buffs) {
        Json power = json_of({ { "in_dungeon", 1000 }, { "outside", 5000 } }); // speed only helps through tuning points
        return ask("BERSERKER", { owning(owned), { { "magical_power" }, power }, { { "options", "buffs" }, buffs }, { { "options", "kill_seconds" }, json_of({ { "GOLDOR", 60 } }) } });
    };
    struct Case { Texts owned; std::string buff; };
    const std::vector<Case> CASES = {
        { { "RAGNAROCK_AXE" }, "RAGNAROCK" }, { { "SOS_FLARE" }, "DEPLOYABLE" },
        { { "WEIRD_TUBA" }, "TUBA" },         { { "SWORD_OF_BAD_HEALTH" }, "BAD_HEALTH" },
        { { "ROGUE_SWORD" }, "ROGUE_SWORD" }, { { "BLUETOOTH_RING", "BLAZETEKK_HAM_RADIO" }, "RADIO" },
    };
    for (const Case& one : CASES) CHECK(score(plan(one.owned, { one.buff })) > score(plan(one.owned, {})));
    auto offered = [&](const Texts& buffs) {
        Texts out;
        for (const Json& step : steps(plan({}, buffs))) { if (step["kind"] == Json("ABILITY_ITEM")) out.push_back(*step["id"].text()); }
        return out;
    };
    CHECK(contains(offered({ "DEPLOYABLE" }), "SOS_FLARE"));
    CHECK(offered({}).empty());
}

// The Berserker keeps the same gear and tuning here, so nothing else moves
TEST(buff_left_out_on_one_boss) {
    auto damage = [](const Texts& buffs, const Json& left_out) {
        const Json answer = ask("BERSERKER", {
            owning({ "RAGNAROCK_AXE", "WEIRD_TUBA" }), { { "budget_coins" }, 1 }, { { "tuning" }, Json::parse(R"([{ "bosses": [], "points": { "STRENGTH": 10 } }])") },
            { { "options", "has_separate_withers" }, true }, { { "options", "weights" }, Json::parse(R"({ "MAXOR": 1, "STORM": 1, "GOLDOR": 1, "NECRON": 1, "DRAGONS": 1 })") },
            { { "options", "buffs" }, buffs }, { { "options", "buffs_left_out" }, left_out },
        });
        std::map<std::string, double> out;
        for (const Json& boss : answer["now"]["bosses"].list()) out[*boss["boss"].text()] = number(boss["hit"]);
        return out;
    };
    const Json NOWHERE = Json::parse("{}");
    for (const std::string buff : { "RAGNAROCK", "TUBA" }) {
        auto with = damage({ buff }, NOWHERE), without = damage({}, NOWHERE);
        auto mixed = damage({ buff }, json_of({ { "STORM", Texts{ buff } }, { "DRAGONS", Texts{ buff } } }));
        CHECK(count_of(mixed) == 5);
        for (const auto& [boss, hit] : mixed) {
            CHECK(with[boss] > without[boss] * 1.001);
            CHECK_NEAR(hit, (boss == "STORM" || boss == "DRAGONS" ? without : with)[boss]);
        }
    }
}

// An orb gives strength, a flare ferocity and attack speed
TEST(only_the_best_deployable_counts) {
    auto score_with = [](const char* of, const Texts& owned, int books = 0) {
        Json items = Json::List();
        for (const std::string& id : owned) items.push(json_of({ { "id", id }, { "uuid", id }, { "jalapeno_count", books } }));
        return score(ask(of, { { INVENTORY, added_to(INVENTORY, items) }, { { "budget_coins" }, 1 } }));
    };
    for (const char* of : { "ARCHER", "BERSERKER", "MAGE" }) {
        const double orb = score_with(of, { "PLASMAFLUX_POWER_ORB" }), flare = score_with(of, { "SOS_FLARE" });
        CHECK(orb > score_with(of, { "OVERFLUX_POWER_ORB" }));
        CHECK(std::abs(score_with(of, { "PLASMAFLUX_POWER_ORB", "SOS_FLARE" }) - std::max(orb, flare)) < 1e-9);
        CHECK(score_with(of, { "PLASMAFLUX_POWER_ORB" }, 1) > orb);
        CHECK(score_with(of, { "RADIANT_POWER_ORB" }, 1) > score_with(of, { "RADIANT_POWER_ORB" }));
    }

    CHECK(find_step(ask("MAGE", { owning({ "MANA_FLUX_POWER_ORB" }) }), "jalapeno_book:MANA_FLUX_POWER_ORB")["on"] == Json("MANA_FLUX_POWER_ORB"));
}

// A flare is never made into an orb
TEST(an_orb_is_made_from_the_one_below_when_that_is_cheaper) {
    auto bought_with = [](const char* owned) {
        Account account;
        account.ability_items = 1u << find_id(game().ability_items, owned).value();
        return shop().ability_item(account, find_id(game().ability_items, "PLASMAFLUX_POWER_ORB").value());
    };
    const BoughtAbilityItem from_flare = bought_with("SOS_FLARE"), from_orb = bought_with("OVERFLUX_POWER_ORB");
    CHECK(!from_flare.is_crafted && from_orb.is_crafted);
    CHECK_NEAR(from_flare.price.value(), 200e6);
    CHECK_NEAR(from_orb.price.value(), 40e6 + 3e6 + 12.8e6 + 12.8e6);
}

// The rest of the list does not know about any of it
TEST(utility_upgrades_are_what_the_player_lacks) {
    using Costs = std::map<std::string, double>;
    auto offered = [](const char* of, Changes changes) {
        changes.push_back({ { "budget_coins" }, 1 });
        Costs out;
        for (const Json& step : ask(of, changes)["utility"].list()) out[*step["id"].text()] = number(step["cost_coins"]);
        return out;
    };
    const Costs EVERYTHING = {
        { "ASPECT_OF_THE_VOID", 7e6 }, { "ETHERWARP_CONDUIT", 21e6 }, { "TRANSMISSION_TUNER", 80e3 }, { "GYROKINETIC_WAND", 40e6 }, { "SHARD_FOLF", 4.8e6 },
    };
    CHECK(offered("ARCHER", {}) == EVERYTHING);

    auto of_player = [&](const char* name, const char* json) { return Change{ { "profile", "members", "someone", name }, Json::parse(json) }; };
    Changes some = {
        { INVENTORY, added_to(INVENTORY, Json::parse(R"([{ "id": "ASPECT_OF_THE_END", "ethermerge": 1, "tuned_transmission": 3 }])")) },
        { PETS, added_to(PETS, Json::parse(R"([{ "type": "GRANDMA_WOLF", "tier": "LEGENDARY", "heldItem": null }])")) },
        of_player("attributes", R"({ "stacks": { "catacombs_cap": 40 } })"),
        of_player("slayer", R"({ "slayer_bosses": { "enderman": { "xp": 10 } } })"),
    };
    // Health Regen is only rated for the Mage
    const Costs REST = {
        { "TRANSMISSION_TUNER", 20e3 }, { "GYROKINETIC_WAND", 40e6 }, { "GRANDMAS_KNITTING_NEEDLE", 2e6 }, { "SHARD_FOLF", 0.8e6 }, { "SHARD_SHINYFISH", 2.4e6 },
    };
    CHECK(offered("MAGE", some) == REST);
}

// Nobody uses Vitality until they say so
TEST(vitality_enchants_wait_until_vitality_is_used) {
    const std::vector<std::string> ARMOUR = { "profile", "members", "someone", "inventory", "inv_armor" };
    auto offered = [&](const char* used) {
        Json answer = ask("ARCHER", {
            { { "options", "vitality_used" }, Json::parse(used) },
            { ARMOUR, Json::parse(R"([
                { "id": "POWER_WITHER_CHESTPLATE", "uuid": "chest", "modifier": "ancient", "upgrade_level": 5, "enchantments": { "hardened_mana": 3 } },
                { "id": "POWER_WITHER_LEGGINGS", "uuid": "legs", "upgrade_level": 5 }, { "id": "SPEED_WITHER_BOOTS", "uuid": "boots", "upgrade_level": 5 }
            ])") },
        });
        Texts out;
        for (const Json& step : steps(answer)) {
            if (step["name"] != Json("Strong Vitality")) continue;
            const Json::List& replaces = step["replaces"].list();
            out.push_back(join("strong ", whole(number(step["to"])), replaces.empty() ? "" : " for " + *replaces.front().text()));
        }
        for (const Json& step : answer["utility"].list()) {
            if (step["kind"] == Json("UTILITY_ENCHANT")) out.push_back(join(*step["id"].text(), " ", whole(number(step["amount"])), " x ", whole(number(step["bonus"]))));
        }
        std::ranges::sort(out);
        return out;
    };
    CHECK(offered("{}").empty());
    CHECK(offered(R"({ "strong_mana": 0, "hardened_mana": 0 })").empty());
    CHECK(offered(R"({ "hardened_mana": 100 })") == Texts{ "hardened_mana 2 x 20" });
    // The first one is the helmet they buy
    const Texts FOR_ALL = { "strong 5", "strong 5", "strong 5", "strong 5 for Hardened Vitality" };
    CHECK(offered(R"({ "strong_mana": 100 })") == FOR_ALL);
}

static Texts needs_of(const Json& step) {
    Texts out;
    for (const Json& need : step["needs"].list()) {
        const Json& name = need["kind"] == Json("CATACOMBS") ? need["kind"] : need["id"];
        out.push_back(join(*name.text(), " ", whole(number(need["level"])), need["what"].text() ? " " + *need["what"].text() : ""));
    }
    return out;
}

// They count as if the levels were there
TEST(upgrades_above_the_players_levels_say_what_they_need) {
    auto with_skills = [](const char* json) { return Change{ { "profile", "members", "someone", "player_data", "experience" }, Json::parse(json) }; };
    Json low = ask("MAGE", { with_skills(R"({ "SKILL_COMBAT": 1e9, "SKILL_ENCHANTING": 300 })") });
    CHECK(needs_of(find_step(low, "enchant:HYPERION@2:thunderlord")) == Texts{ "SKILL_ENCHANTING 14" });
    CHECK(!find_step(low, "enchant:HYPERION@2:sharpness").is_null() && needs_of(find_step(low, "enchant:HYPERION@2:sharpness")).empty());
    CHECK(std::ranges::any_of(steps(low), [&](const Json& step) { return step["kind"] == Json("REFORGE") && needs_of(step) == Texts{ "SKILL_MINING 30" }; }));
    CHECK(needs_of(low["utility"].at(count_of(low["utility"].list()) - 1)) == Texts{ "SKILL_HUNTING 20" });

    // Hidden levels count as high enough
    for (const Json& step : steps(ask("MAGE"))) CHECK(needs_of(step).empty());

    // Only the highest level of each kind, and nothing for what is on the bow already
    Json tries = Json::parse(R"([{ "id": "bow", "what": { "kind": "PIECE", "slot": "WEAPON", "key": "bow", "item": "TERMINATOR", "reforge": null, "is_recombobulated": false,
        "master_stars": 0, "potato_books": 0, "has_art_of_war": false, "has_scrolls": false, "gems": [], "enchants": { "power": 6, "snipe": 3, "overload": 5 } } }])");
    Json tried = try_out(game(), shop(), request_for("ARCHER", { { { "tries" }, tries }, with_skills(R"({ "SKILL_COMBAT": 1e9 })") }));
    CHECK(needs_of(tried["tries"].at(0)) == Texts{ "SKILL_ENCHANTING 33 Overload" });
}

// Not worn at first, and nothing that is owned already has to be bought again
TEST(gear_above_the_players_level_is_offered_too) {
    const std::vector<std::string> CATACOMBS = { "profile", "members", "someone", "dungeons", "dungeon_types", "catacombs", "experience" };
    Json low = ask("ARCHER", { owning({ "JUJU_SHORTBOW" }), { CATACOMBS, 60e3 } });
    CHECK(worn(low["now"], 0, "WEAPON")["name"] == Json("Juju Shortbow") && worn(low["now"], 0, "CHESTPLATE").is_null());
    int own_ones = 0;
    for (const Json& step : steps(low)) {
        if (step["kind"] == Json("OWN_PIECE")) own_ones++;
        if (step["kind"] == Json("NEW_PIECE")) CHECK(step["piece"]["name"] != Json("Terminator") && step["piece"]["name"] != Json("Necron's Chestplate"));
    }
    const Json& bow = find_step(low, "item:TERMINATOR");
    CHECK(own_ones >= 4 && bow["cost_coins"] == Json(0.0) && needs_of(bow) == Texts{ "CATACOMBS 27" });
    CHECK(needs_of(find_step(low, "enchant:TERMINATOR:dragon_hunter")) == Texts{ "CATACOMBS 27" });
    CHECK(!find_step(low, "item:ANGLER_NECKLACE").is_null() && needs_of(find_step(low, "item:ANGLER_NECKLACE")).empty());
}

// Coal is full, and of the others the one with the largest part done is the closest
TEST(the_collection_that_is_closest_to_done_is_named) {
    const std::vector<std::string> COLLECTION = { "profile", "members", "someone", "collection" };
    const Json necklace = Json::parse(R"([{ "id": "MOLTEN_NECKLACE", "enchantments": { "ultimate_the_one": 5 } }])");
    auto maxed = [&](const Json& collected) {
        const Json answer = ask("BERSERKER", { { INVENTORY, added_to(INVENTORY, necklace) }, { COLLECTION, collected } });
        for (const Json& step : answer["profile_upgrades"].list()) { if (step["kind"] == Json("MAXED_COLLECTIONS")) return step; }
        return Json();
    };
    const Json step = maxed(Json::parse(R"({ "COAL": 60000, "CACTUS": 47000, "CLAY_BALL": 24000, "BONE": 90000, "WHEAT": 10 })"));
    CHECK(number(step["to"]) == 2.0 && count_of(step["closest"].list()) == 3);
    CHECK(step["closest"].at(0)["name"] == Json("Clay Ball") && number(step["closest"].at(0)["missing"]) == 1'000.0);
    CHECK(step["closest"].at(1)["name"] == Json("Cactus") && step["closest"].at(2)["name"] == Json("Bone"));
    const Json hidden = maxed(Json());
    CHECK(!hidden.is_null() && hidden["closest"].list().empty());
}

// Left out before the best is chosen, so the best one the player can use takes its place
TEST(locked_upgrades_can_be_left_out) {
    const std::vector<std::string> CATACOMBS = { "profile", "members", "someone", "dungeons", "dungeon_types", "catacombs", "experience" };
    Json low = ask("ARCHER", { owning({ "JUJU_SHORTBOW" }), { CATACOMBS, 60e3 }, { { "shows_locked" }, false } });
    CHECK(count_of(steps(low)) > 20);
    for (const Json& step : steps(low)) CHECK(needs_of(step).empty());
    Json with_bow = ask("ARCHER", { owning({ "JUJU_SHORTBOW" }), { CATACOMBS, 60e3 }, { { "shows_locked" }, false }, { { "have" }, Texts{ "item:TERMINATOR:3:r0f255g0b1261615546s5t0p0a0w0" } } });
    CHECK(needs_of(find_step(with_bow, "enchant:TERMINATOR:dragon_hunter")).empty() && !find_step(with_bow, "enchant:TERMINATOR:dragon_hunter").is_null());
    CHECK(find_step(low, "item:TERMINATOR").is_null() && !find_step(low, "reforge:JUJU_SHORTBOW:rapid").is_null());
}

TEST(level_goals_count_everything_they_unlock) {
    const std::vector<std::string> CATACOMBS = { "profile", "members", "someone", "dungeons", "dungeon_types", "catacombs", "experience" };
    const Request request = request_for("ARCHER", { owning({ "JUJU_SHORTBOW" }), { CATACOMBS, 60e3 }, { { "shows_locked" }, false } });
    auto goal = [](const Json& answer, double level) {
        for (const Json& step : answer["profile_upgrades"].list()) {
            if (step["kind"] == Json("GOAL") && count_of(step["levels"].list()) == 1 && step["levels"].at(0)["level"] == Json(level)) return step;
        }
        return Json();
    };
    auto has = [](const Json& list, const char* name) {
        return std::ranges::any_of(list.list(), [&](const Json& one) { return one["name"] == Json(name); });
    };
    bool is_early = false;
    Json answer = run(game(), shop(), request, [&](const Json& part) { is_early |= !goal(part["answer"], 27.0).is_null(); });
    Json armour = goal(answer, 24.0), bow = goal(answer, 27.0);
    CHECK(!is_early && has(armour["unlocks"], "Necron's Chestplate") && !has(armour["unlocks"], "Terminator"));
    CHECK(has(bow["unlocks"], "Terminator") && !has(bow["unlocks"], "Necron's Chestplate") && has(bow["on_the_way"], "Necron's Chestplate"));
    CHECK(number(bow["gain_pct"]) > number(armour["gain_pct"]) && number(armour["gain_pct"]) > number(armour["gain_of_levels_pct"]));
    CHECK(goal(answer, 25.0).is_null()); // unlocks nothing itself
    double before = 0.0;
    for (double level = 1.0; level <= 50.0; level++) {
        Json one = goal(answer, level);
        if (one.is_null() || one["levels"].at(0)["kind"] != Json("CATACOMBS")) continue;
        CHECK(number(one["gain_pct"]) >= before);
        before = number(one["gain_pct"]);
    }
}

// The worn one used to hide the better ones with the same name
TEST(better_floor_drops_replace_worn_ones) {
    Sources sources;
    sources.floor_drops = { { "SKELETON_MASTER_CHESTPLATE", { { 10, 50, 1000.0 }, { 10, 40, 10.0 }, { 9, 50, 100.0 } } } };
    sources.skyhelper   = { { "SKELETON_MASTER_BOOTS", 7.0 } };
    const Shop drops(game(), Prices(game(), sources));
    int least_tier = 10, least_boost = 50;
    auto offered = [&](const char* kind, int tier, int boost) {
        Json own = Json::parse(join(R"([{ "id": "SKELETON_MASTER_)", kind, R"(", "uuid": "b", "item_tier": )", tier, R"(, "baseStatBoostPercentage": )", boost, "}]"));
        Json answer = run(game(), drops, request_for("ARCHER", { { { "profile", "members", "someone", "inventory", "inv_armor" }, own }, { { "least_tier" }, least_tier }, { { "least_boost_pct" }, least_boost } }), [](const Json&) {});
        CHECK(worn(answer["now"], 0, kind)["tier"] == Json(tier));
        return find_step(answer, join("item:SKELETON_MASTER_", kind).c_str());
    };
    Json better = offered("CHESTPLATE", 3, 50);
    CHECK(better["kind"] == Json("NEW_PIECE") && better["cost_coins"] == Json(1000.0) && number(better["gain_pct"]) > 0.0);
    CHECK(better["piece"]["drop"] == json_of({ { "is_master", true }, { "floor", 7 } }));
    CHECK(!offered("CHESTPLATE", 10, 10).is_null());
    CHECK(offered("CHESTPLATE", 10, 50).is_null());

    // Both limits count on their own, and nothing is offered that is no better than the worn one
    least_boost = 40;
    Json cheaper = offered("CHESTPLATE", 3, 50);
    CHECK(cheaper["cost_coins"] == Json(10.0) && cheaper["piece"]["boost_pct"] == Json(40.0) && cheaper["piece"]["is_least_boost"] == Json(true));
    CHECK(offered("CHESTPLATE", 10, 50).is_null());
    least_boost = 50;
    least_tier  = 9;
    CHECK(offered("CHESTPLATE", 3, 50)["cost_coins"] == Json(100.0));

    // Everything else costs its lowest BIN and counts as tier 7 with a 30% boost
    Json boots = offered("BOOTS", 3, 50);
    CHECK(boots["cost_coins"] == Json(7.0) && boots["piece"]["tier"] == Json(7.0) && boots["piece"]["boost_pct"] == Json(30.0) && boots["piece"]["is_least_boost"] == Json(false));
    CHECK(offered("BOOTS", 7, 30).is_null());
}

TEST(maxed_players_have_everything_the_list_would_suggest) {
    for (const char* of : { "ARCHER", "MAGE" }) {
        Json bought = ask(of, {}), maxed = ask(of, { { { "has_everything" }, true } });
        CHECK(!steps(bought).empty() && steps(maxed).empty());
        CHECK(score(maxed) >= score(bought) + std::log1p(number(bought["summary"]["gain_pct"]) / 100.0) - 0.001);
    }
}

// The same as if the player had picked it by hand, and never over what they did pick
TEST(an_owned_usual_chestplate_is_forced_for_archer_and_berserker) {
    Sources sources;
    sources.floor_drops = { { "SKELETON_MASTER_CHESTPLATE", { { 10, 50, 1000.0 } } } };
    sources.skyhelper   = { { "SPEED_WITHER_CHESTPLATE", 5.0 } };
    const Shop shop(game(), Prices(game(), sources));
    const Json finished = Json::parse(R"({ "id": "POWER_WITHER_CHESTPLATE", "uuid": "best", "rarity_upgrades": 1, "modifier": "ancient", "hot_potato_count": 15, "upgrade_level": 10, "enchantments": { "ultimate_legion": 5, "growth": 7, "protection": 7 } })");
    const Json usual    = Json::parse(R"({ "id": "SKELETON_MASTER_CHESTPLATE", "uuid": "usual", "item_tier": 10, "baseStatBoostPercentage": 50 })");
    const Json weak     = with(usual, { "baseStatBoostPercentage" }, 49), low = with(usual, { "item_tier" }, 9);
    const std::vector<Boss> both = { Boss::Goldor, Boss::Dragons };
    auto plan = [&](const char* of, const std::vector<Json>& own, bool has_usual, const char* forced = nullptr, const std::vector<Boss>& bosses = {}) {
        std::vector<Change> changes = { { INVENTORY, added_to(INVENTORY, Json(own)) }, { { "has_usual_chestplate" }, has_usual }, { { "least_tier" }, 1 }, { { "least_boost_pct" }, 0 } };
        if (forced) changes.push_back({ { "forced" }, Json(std::vector<Json>{ json_of({ { "slot", "CHESTPLATE" }, { "bosses", bosses }, { "key", forced }, { "id", "POWER_WITHER_CHESTPLATE" } }) }) });
        return run(game(), shop, request_for(of, changes), [](const Json&) {});
    };
    auto chestplate = [](const Json& answer, int loadout = 0) { return worn(answer["now"], loadout, "CHESTPLATE")["id"]; };
    for (const char* of : { "ARCHER", "BERSERKER" }) {
        CHECK(chestplate(plan(of, { finished, usual }, false)) == Json("POWER_WITHER_CHESTPLATE"));
        const Json by_default = plan(of, { finished, usual }, true), by_hand = plan(of, { finished, usual }, false, "usual");
        CHECK(chestplate(by_default) == Json("SKELETON_MASTER_CHESTPLATE") && chestplate(by_default, 1) == Json("SKELETON_MASTER_CHESTPLATE"));
        CHECK(by_default["steps"] == by_hand["steps"] && by_default["end"] == by_hand["end"]);
        CHECK(by_default["forced_by_default"].at(0)["key"] == Json("usual") && by_hand["forced_by_default"].list().empty());

        CHECK(chestplate(plan(of, { finished, usual }, true, "best", both)) == Json("POWER_WITHER_CHESTPLATE"));
        CHECK(chestplate(plan(of, { finished, usual }, true, "ANY", both)) == Json("POWER_WITHER_CHESTPLATE"));
        const Json only_dragons = plan(of, { finished, usual }, true, "best", { Boss::Dragons });
        CHECK(chestplate(only_dragons, 0) == Json("SKELETON_MASTER_CHESTPLATE") && chestplate(only_dragons, 1) == Json("POWER_WITHER_CHESTPLATE"));

        // Nobody is told to buy one that does less damage
        CHECK(chestplate(plan(of, { finished, weak, low }, true)) == Json("POWER_WITHER_CHESTPLATE"));
        CHECK(find_step(plan(of, { finished }, true), "item:SKELETON_MASTER_CHESTPLATE").is_null());
    }
    CHECK(chestplate(plan("MAGE", { finished, usual }, true)) == Json("POWER_WITHER_CHESTPLATE"));
}

TEST(upgraded_items_are_bought_when_making_them_costs_more) {
    Sources sources;
    sources.skyhelper = { { "POWER_WITHER_BOOTS", 1000.0 }, { "RECOMBOBULATOR_3000", 500.0 }, { "PRECURSOR_GEAR", 300.0 } };
    auto sold = [&](const char* uuid, double coins, const char* more) {
        sources.auctions.push_back({ uuid, coins, Json::parse(join(R"({ "id": "POWER_WITHER_BOOTS", "rarity_upgrades": 1)", more, "}")) });
    };
    sold("dear", 1900.0, R"(, "modifier": "ancient")");
    sold("good", 1010.0, R"(, "modifier": "ancient")");
    sold("clean", 1490.0, "");
    const Shop auctions(game(), Prices(game(), sources), sources.auctions);
    CHECK(auctions.auction_uuids() == Texts{ "good" }); // 5% has to be saved

    auto offered = [&](bool buys_upgraded) {
        Json answer = run(game(), auctions, request_for("ARCHER", { { { "buys_upgraded" }, buys_upgraded } }), [](const Json&) {});
        return find_step(answer, "item:POWER_WITHER_BOOTS");
    };
    Json bought = offered(true), made = offered(false);
    CHECK(bought["auction"]["uuid"] == Json("good") && bought["auction"]["cost_coins"] == Json(1010.0) && bought["auction"]["normal_coins"] == Json(1800.0));
    CHECK(bought["auction"]["included"]["reforge"] == Json("Ancient") && bought["auction"]["included"]["is_recombobulated"] == Json(true));
    CHECK(bought["extras"]["is_recombobulated"] == Json(false) && number(bought["cost_coins"]) >= 1010.0);
    CHECK(made["auction"].is_null());
}

TEST(trying_floor_drops_with_another_tier_and_boost) {
    Sources sources;
    sources.floor_drops = { { "SKELETON_MASTER_BOOTS", { { 10, 50, 1000.0 }, { 10, 40, 10.0 }, { 7, 30, 5.0 } } } };
    sources.skyhelper   = { { "SKELETON_MASTER_BOOTS", 4.0 } };
    const Shop drops(game(), Prices(game(), sources));
    auto boots = [](const char* key, const char* drop) {
        return Json::parse(join(R"({ "id": "boots", "what": { "kind": "PIECE", "slot": "BOOTS", "key": ")", key, R"(", "item": "SKELETON_MASTER_BOOTS", "reforge": null,
            "is_recombobulated": false, "stars": 0, "master_stars": 0, "potato_books": 0, "has_art_of_war": false, "has_scrolls": false, "gems": [], "enchants": {})", drop, "}}"));
    };
    Json tries = Json::List();
    for (const char* drop : { R"(, "tier": 10, "boost_pct": 50)", R"(, "tier": 10, "boost_pct": 35)", R"(, "tier": 7, "boost_pct": 30)", R"(, "tier": 5, "boost_pct": 0)", "" }) tries.push(boots("", drop));
    tries.push(boots("b", R"(, "tier": 10, "boost_pct": 20)")); // the own one, unchanged
    tries.push(boots("b", R"(, "tier": 10, "boost_pct": 40)"));
    Json own = Json::parse(R"([{ "id": "SKELETON_MASTER_BOOTS", "uuid": "b", "item_tier": 10, "baseStatBoostPercentage": 20 }])");
    Json answer = try_out(game(), drops, request_for("ARCHER", { { { "tries" }, tries }, { { "profile", "members", "someone", "inventory", "inv_armor" }, own } }));
    auto one = [&](int n) { return answer["tries"].at(n); };
    CHECK(one(0)["cost_coins"] == Json(1000.0) && one(1)["cost_coins"] == Json(10.0) && one(2)["cost_coins"] == Json(4.0) && one(3)["cost_coins"].to_text() == "null");
    CHECK(one(4)["piece"]["tier"] == Json(7.0) && one(4)["piece"]["boost_pct"] == Json(30.0));
    CHECK(number(one(0)["gain_pct"]) > number(one(1)["gain_pct"]) && number(one(1)["gain_pct"]) > number(one(2)["gain_pct"]));
    CHECK(one(5)["kind"] == Json("OWN_PIECE") && one(5)["cost_coins"] == Json(0.0));
    CHECK(one(6)["kind"] == Json("NEW_PIECE") && one(6)["cost_coins"] == Json(10.0) && number(one(6)["gain_pct"]) > 0.0);
}

// ─── The other questions ─────────────────────────────────────────────────────

TEST(two_sets_against_each_other) {
    Json sets = Json::parse(R"([[{ "slot": "WEAPON2", "key": "NONE" }], [{ "slot": "WEAPON2", "key": "sword-2" }]])");
    Json answer = compare(game(), shop(), request_for("MAGE", { { { "sets" }, sets } }));
    CHECK(number(answer["total_pct"]) > 1.0);
    CHECK(worn(answer["sets"].at(0), 0, "WEAPON2").is_null());
}

TEST(trying_upgrades) {
    auto bow = [](const char* id, const char* key, const char* enchants) {
        Json what = Json::parse(
            R"({ "kind": "PIECE", "slot": "WEAPON", "item": "TERMINATOR", "reforge": null, "is_recombobulated": false, "master_stars": 0,
            "potato_books": 0, "has_art_of_war": false, "has_scrolls": false, "gems": [] })"
        );
        what.set("key", key);
        what.set("enchants", Json::parse(enchants));
        return json_of({ { "id", id }, { "what", what } });
    };
    Json tries = Json::List();
    tries.push(bow("better", "bow", R"({ "power": 7 })"));
    tries.push(bow("worse", "bow", "{}"));
    tries.push(bow("same", "bow", R"({ "power": 6 })"));
    tries.push(bow("sold", "gone", "{}"));
    tries.push(
        Json::parse(
            R"({ "id": "accessory", "what": { "kind": "ACCESSORY", "item": "SOUL_CAMPFIRE_TALISMAN_1", "is_recombobulated": true, "is_enriched": false } })"
        )
    );
    tries.push(Json::parse(R"({ "id": "unknown", "what": { "kind": "POWER", "power": "made_up" } })"));
    Json answer = try_out(game(), shop(), request_for("ARCHER", { { { "tries" }, tries } }));
    auto gain = [&](int n) { return number(answer["tries"].at(n)["gain_pct"]); };
    CHECK(gain(0) > 1.0 && gain(1) < -1.0 && std::abs(gain(2)) < 1e-6 && gain(4) > 0.0);
    CHECK(answer["tries"].at(0)["cost_coins"] == Json(40e6) && answer["tries"].at(4)["cost_coins"] == Json(10.1e6));
    CHECK(answer["tries"].at(3)["problem"] == Json("GONE") && answer["tries"].at(5)["problem"] == Json("UNKNOWN"));
    bool loses_power = false;
    for (const Json& bad : answer["tries"].at(1)["details"]["bad"].list()) loses_power |= bad["id"] == Json("LOSES") && bad["name"] == Json("Power");
    CHECK(loses_power);
}

// "-257 strength" says little without knowing how much of it there is
TEST(a_changed_stat_also_says_by_how_many_percent) {
    int found = 0;
    for (const char* of : { "ARCHER", "MAGE" }) {
        const Json answer = ask(of);
        auto check = [&](const Json& line, const char* id, const char* stat) {
            if (line["id"] != Json(id)) return;
            double least = 1e9, most = 0.0;
            for (const char* when : { "now", "end" }) {
                for (const Json& group : answer[when]["groups"].list()) {
                    least = std::min(least, number(group["stats"][stat]));
                    most  = std::max(most, number(group["stats"][stat]));
                }
            }
            const double before = number(line["change"]) / number(line["change_pct"]) * 100.0;
            CHECK(before > least * 0.99 && before < most * 1.01);
            found++;
        };
        for (const Json& step : steps(answer)) {
            for (const char* list : { "good", "bad" }) {
                for (const Json& line : step["details"][list].list()) {
                    check(line, "STRENGTH", "strength");
                    check(line, "CRIT_DAMAGE", "crit_damage");
                    // Already a percentage of the damage
                    if (line["id"] == Json("HEALTH_LEFT") || line["id"] == Json("FIRE")) CHECK(line["change_pct"].is_null());
                }
            }
        }
    }
    CHECK(found > 5);
}

TEST(tried_changes_are_also_counted_together) {
    auto bow = [](const char* id, const char* reforge, const char* enchants) {
        return Json::parse(join(R"({ "id": ")", id, R"(", "what": { "kind": "PIECE", "slot": "WEAPON", "key": "bow", "item": "TERMINATOR", "reforge": )", reforge, R"(, "is_recombobulated": false,
            "master_stars": 0, "potato_books": 0, "has_art_of_war": false, "has_scrolls": false, "gems": [], "enchants": )", enchants, " } }"));
    };
    const Json talisman = Json::parse(R"({ "id": "talisman", "what": { "kind": "ACCESSORY", "item": "SOUL_CAMPFIRE_TALISMAN_1", "is_recombobulated": true, "is_enriched": false } })");
    auto together = [&](const std::vector<Json>& tries) { return try_out(game(), shop(), request_for("ARCHER", { { { "tries" }, Json(tries) } })); };

    // The second change of the bow comes on top of the first one
    const Json all = together({ bow("power", "null", R"({ "power": 7 })"), talisman, bow("reforge", R"("rapid")", R"({ "power": 6 })") });
    const Json sum = all["tries_together"];
    double most = 0.0, coins = 0.0;
    for (const Json& one : all["tries"].list()) { most = std::max(most, number(one["gain_pct"])); coins += number(one["cost_coins"]); }
    CHECK(sum["count"] == Json(3) && number(sum["gain_pct"]) > most && std::abs(number(sum["cost_coins"]) - coins) < 1.0);

    // A second pet takes the place of the first one
    auto pet = [](const char* id) { return Json::parse(join(R"({ "id": ")", id, R"(", "what": { "kind": "PET", "pet": ")", id, R"(", "rarity": "LEGENDARY", "item": null } })")); };
    const Json pets = together({ pet("WOLF"), talisman, pet("LION") });
    CHECK(pets["tries_together"]["count"] == Json(2) && pets["tries_together"]["left_out"] == Json(Texts{ "WOLF" }));
    CHECK(together({ talisman })["tries_together"].is_null());
}

TEST(problems_come_back_as_codes) {
    CHECK(problem_of("MAGE", { { { "uuid" }, "nobody" } }) == NO_PROFILE);
    CHECK(problem_of("MAGE", { { { "profile", "members", "someone", "inventory" }, Json::Object() } }) == INVENTORY_HIDDEN);
    CHECK(problem_of("MAGE", { { INVENTORY, Json::List() } }) == NO_WEAPON);
}
