// Single formulas against numbers from the game and from Algi's sheet.

#include "fixtures.hpp"

#include "../src/damage.hpp"
#include "../src/swaps.hpp"

TEST(lethality_stacks_raise_beam_damage) {
    struct Seen { int stacks; double beam; };
    double base = 1713.0 / defence_mult(1'600.0);
    for (Seen seen : { Seen{ 0, 1713.0 }, Seen{ 2, 2044.0 }, Seen{ 3, 2231.0 }, Seen{ 4, 2433.0 } }) {
        CHECK_NEAR(base * defence_mult(defence_left(game(), 1'600.0, seen.stacks, false)), seen.beam);
    }
}

TEST(boss_defence_matches_the_experts_effective_health) {
    struct Seen { int target; double health; bool is_arrow; double effective; };
    Options options = options_for(GearSet::Boss);
    options.has_separate_withers = true;
    add_all_debuffs(options);
    std::vector<Target> targets = make_targets(game(), Class::Mage, options);
    const std::vector<Seen> ALL_SEEN = {
        { 0, 560e6, false, 18.63e9 }, { 0, 160e6, false, 5.32e9 }, { 1, 500e6, true, 25.8e9 },
        { 1, 400e6, true, 20.6e9 },   { 2, 1.2e9, true, 61.9e9 },  { 4, 1e9, true, 68.7e9 },
    };
    for (const Seen& seen : ALL_SEEN) {
        double mult = seen.is_arrow ? targets[seen.target].arrow_mult : targets[seen.target].melee_mult;
        CHECK(std::abs(seen.health / mult / seen.effective - 1.0) < 0.002);
    }
}

TEST(damage_before_defence_only_counts_debuffs) {
    Options options = options_for(GearSet::Boss);
    for (const Target& target : make_targets(game(), Class::Mage, options)) CHECK_NEAR(target.before_defence_mult, 1.0);
    add_all_debuffs(options);
    for (const Target& target : make_targets(game(), Class::Mage, options)) {
        CHECK_NEAR(target.before_defence_mult, 1.21 * 1.1);
        CHECK_NEAR(target.melee_mult / target.before_defence_mult, 0.1 * defence_mult(target.titan_defence));
    }
}

TEST(normal_mode_bosses_have_no_defence) {
    Options options = options_for(GearSet::Boss);
    options.is_master = false;
    for (const Target& target : make_targets(game(), Class::Mage, options)) CHECK(target.titan_defence == 0.0);
}

// Algi's sheet: the stats at run start already hold the first percentages, so those are divided out again
TEST(spreadsheet_numbers) {
    double effect = blessing_effect(1.2, 10.0, 10.0);
    double power  = blessing_mult(20.0, 2.0, effect);
    double flat   = 4.0 * 20.0 * effect;
    double strength      = (5'062.75 / 1.0175 / 1.1 + 2'601.0 + flat) * 1.1075 * 1.1 * power;
    double crit_damage   = (4'083.96 / 1.0175 + flat) * 1.0575 * power;
    double intelligence  = 14'854.45 / 1.0375 * 1.0775 * blessing_mult(8.0, 2.0, effect);
    double weapon_damage = 2'263.0 + 6.0 * 7.0 * effect;
    CHECK_NEAR(strength, 13'943.827);
    CHECK_NEAR(crit_damage, 6'903.904);
    CHECK_NEAR(intelligence, 19'011.188);
    CHECK_NEAR(weapon_damage, 2'323.984);
    double crit = hit(weapon_damage + 5.0, strength, 804.0) * (1.0 + crit_damage / 100.0) * 1.5;
    CHECK_NEAR(crit, 310'636'041.0);
    CHECK_NEAR(crit * beam_factor(intelligence) * beams_per_second(100.0), 21.633e9);
}

// The sheet has a Salvation beam with every volley, the owner says every second one is realistic
TEST(terminator_with_salvation_beam) {
    Fighter bow;
    bow.style         = Style::Shortbow;
    bow.shot_ticks    = 10.0;
    bow.attack_speed  = { 100.0, 1.0 };
    bow.weapon_damage = 310'636'041.2 / 70.03903712;
    bow.crit_damage   = { 6'903.903712, 1.0 };
    bow.crit_chance   = { 104.0, 1.0 };
    bow.mega_crit_pct = 50.0;
    bow.arrows        = 3.0;
    bow.salvations_per_shot = 1.0;
    CHECK_NEAR(bow.damage({}).full, 5.04472931e9);
    bow.salvations_per_shot = 0.5;
    CHECK_NEAR(bow.damage({}).full, 5.04472931e9 - 2.0 * 310'636'041.2);
    CHECK_NEAR(1.0 / game().item(game().find_item("TERMINATOR").value()).weapon.salvations_per_shot, 2.0);
}

TEST(class_bonuses_at_level_50) {
    struct Seen { ClassBonus bonus; double party, solo; };
    const ClassBonuses& classes = game().classes;
    const std::vector<Seen> ALL_SEEN = {
        { classes.archer.arrow_damage_pct, 230.0, 280.0 },   { classes.archer.extra_arrow_pct, 101.0, 151.0 },
        { classes.berserker.melee_damage_pct, 77.5, 117.5 }, { classes.berserker.lust_for_blood_cap_pct, 950.0, 1'200.0 },
        { classes.mage.intelligence_flat, 500.0, 750.0 },    { classes.mage.ability_damage_flat, 15.0, 20.0 },
    };
    for (const Seen& seen : ALL_SEEN) {
        CHECK_NEAR(seen.bonus.at(50, false), seen.party);
        CHECK_NEAR(seen.bonus.at(50, true), seen.solo);
    }
}

TEST(equal_weapons_with_prosecute_and_execute) {
    Swap swap = swap_between({ 11.0, 10.0, 0.0 }, { 10.0, 11.25, 0.0 });
    CHECK_NEAR(swap.at_health_pct.value(), 55.5556);
    CHECK_NEAR((swap.gain_mult - 1.0) * 100.0, 3.3558);
}
