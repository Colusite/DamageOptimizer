// The files in `game/` about everything but gear: classes, bosses, the player's own stats, levels and the program's rules.
#pragma once

#include "json.hpp"
#include "kinds.hpp"
#include "stats.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// ─── Classes ─────────────────────────────────────────────────────────────────

struct ClassBonus {
    double solo = 0.0, party = 0.0, per_level = 0.0, per_2_levels = 0.0, per_5_levels = 0.0;

    void read(const Fields& in) {
        in.need("solo", solo);
        in.need("party", party);
        in.take("per_level", per_level);
        in.take("per_2_levels", per_2_levels);
        in.take("per_5_levels", per_5_levels);
    }
    double at(int level, bool is_solo) const {
        return (is_solo ? solo : party) + per_level * level + per_2_levels * (level / 2) + per_5_levels * (level / 5);
    }
};
struct ArcherBonus {
    ClassBonus arrow_damage_pct, extra_arrow_pct, melee_damage_pct;
    void read(const Fields& in) { in.need("arrow_damage_pct", arrow_damage_pct); in.need("extra_arrow_pct", extra_arrow_pct); in.need("melee_damage_pct", melee_damage_pct); }
};
// What Lust for Blood starts with on a boss
enum class LustStart : uint8_t { Full, LastBreath, Nothing };
template <> struct NamesOf<LustStart> { static constexpr std::string_view LIST[] = { "FULL", "LAST_BREATH", "NOTHING" }; };
struct LustStarts { std::map<Boss, LustStart> on; void read(const Fields& in) { in.need("on", on); } };
struct BerserkerBonus {
    ClassBonus melee_damage_pct, lust_for_blood_cap_pct, lust_for_blood_per_hit_pct;
    LustStarts lust_for_blood_starts;
    void read(const Fields& in) {
        in.need("melee_damage_pct", melee_damage_pct);
        in.need("lust_for_blood_cap_pct", lust_for_blood_cap_pct);
        in.need("lust_for_blood_per_hit_pct", lust_for_blood_per_hit_pct);
        in.need("lust_for_blood_starts", lust_for_blood_starts);
    }
};
struct MageBonus {
    ClassBonus intelligence_flat, ability_damage_flat, cooldown_reduction_pct;
    void read(const Fields& in) {
        in.need("intelligence_flat", intelligence_flat);
        in.need("ability_damage_flat", ability_damage_flat);
        in.need("cooldown_reduction_pct", cooldown_reduction_pct);
    }
};
struct ClassBonuses {
    ArcherBonus archer;
    BerserkerBonus berserker;
    MageBonus mage;
    void read(const Fields& in) { in.need("ARCHER", archer); in.need("BERSERKER", berserker); in.need("MAGE", mage); }
};
struct RawClasses { ClassBonuses classes; void read(const Fields& in) { in.need("classes", classes); } };

// ─── Bosses ──────────────────────────────────────────────────────────────────

// All ferocity of a shot lands this long after it, and what would land after the boss is dead is lost. Without this a boss
// lives long enough for all of it.
// It lands in steps that start with the ferocity of the first volley, whenever the others land. Each volley waits for the first
// step that is late enough for it.
struct FerocityDelay {
    double lands_after_seconds = 0.0, every_seconds = 0.0;
    void read(const Fields& in) { in.need("lands_after_seconds", lands_after_seconds); in.need("every_seconds", every_seconds); }

    double lands_at(double volley, double first_volley) const {
        return first_volley + std::ceil((volley - first_volley) / every_seconds - ALMOST) * every_seconds + lands_after_seconds;
    }
    // The last moment for a volley, if its ferocity has to land before `seconds`. Counts from the first volley, below 0 is never.
    double last_volley(double seconds) const { return std::floor((seconds - lands_after_seconds) / every_seconds + ALMOST) * every_seconds; }

private:
    static constexpr double ALMOST = 1e-6;
};
// For everything that builds up or runs out on a boss
struct KillTime { double usual_seconds = 0.0; void read(const Fields& in) { in.need("usual_seconds", usual_seconds); } };
// A boss that walks up to the player and stays there, so arrows land closer together than they were shot
struct ComesCloser {
    double blocks_away = 0.0, blocks_per_tick = 0.0; // at the first shot
    void read(const Fields& in) { in.need("blocks_away", blocks_away); in.need("blocks_per_tick", blocks_per_tick); }
};
struct BossFacts {
    Boss id{};
    BossGroup group{};
    std::vector<MobType> mob_types;
    double health = 0.0, defence = 0.0, players_nearby = 0.0;
    double mobs_in_range = 1.0;
    std::optional<KillTime> kill_time;
    std::optional<FerocityDelay> ferocity;
    std::optional<ComesCloser> comes_closer;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("group", group);
        in.need("mob_types", mob_types);
        in.take("health", health);
        in.need("defence", defence);
        in.need("players_nearby", players_nearby);
        in.take("mobs_in_range", mobs_in_range);
        in.take("kill_time", kill_time);
        in.take("ferocity", ferocity);
        in.take("comes_closer", comes_closer);
    }
};
struct RawReduction { double boss_mult = 0.0; void read(const Fields& in) { in.need("boss_mult", boss_mult); } };
struct RawStandIn   { Boss id{};              void read(const Fields& in) { in.need("id", id); } };
struct RawNormalMode {
    double defence = 0.0;
    std::map<Boss, double> health;
    void read(const Fields& in) { in.need("defence", defence); in.need("health", health); }
};
struct BossWeights {
    std::map<Boss, double> archer, berserker, mage;
    void read(const Fields& in) { in.need("ARCHER", archer); in.need("BERSERKER", berserker); in.need("MAGE", mage); }
};
struct Lethality {
    double defence_mult_per_stack = 0.0;
    int max_stacks = 0;
    void read(const Fields& in) { in.need("defence_mult_per_stack", defence_mult_per_stack); in.need("max_stacks", max_stacks); }
};
struct DefenceMult { double defence_mult = 0.0; void read(const Fields& in) { in.need("defence_mult", defence_mult); } };
struct DamageMult  { double damage_mult = 0.0;  void read(const Fields& in) { in.need("damage_mult", damage_mult); } };
struct LastBreath {
    double defence_mult = 0.0, usual_hits = 0.0;
    std::string bow;
    void read(const Fields& in) { in.need("defence_mult", defence_mult); in.need("usual_hits", usual_hits); in.need("bow", bow); }
};
struct Debuffs {
    Lethality lethality;
    LastBreath last_breath;
    DefenceMult armorshred_arrow;
    DamageMult ice_spray, twilight_poison;

    void read(const Fields& in) {
        in.need("lethality", lethality);
        in.need("last_breath", last_breath);
        in.need("ice_spray", ice_spray);
        in.need("twilight_poison", twilight_poison);
        in.need("armorshred_arrow", armorshred_arrow);
    }
};
struct RawBosses {
    RawStandIn stands_for_withers;
    std::vector<BossFacts> bosses;
    BossFacts clear_mob;
    RawReduction damage_reduction;
    RawNormalMode normal_mode;
    BossWeights usual_weights;
    Debuffs debuffs;

    void read(const Fields& in) {
        in.need("stands_for_withers", stands_for_withers);
        in.need("bosses", bosses);
        in.need("clear_mob", clear_mob);
        in.need("damage_reduction", damage_reduction);
        in.need("normal_mode", normal_mode);
        in.need("usual_weights", usual_weights);
        in.need("debuffs", debuffs);
    }
};

struct FloorHealth { double normal = 0.0, master = 0.0; void read(const Fields& in) { in.need("normal", normal); in.need("master", master); } };
struct ClearMob {
    std::string id, name;
    std::vector<MobType> mob_types;
    FloorHealth health;
    double defence = 0.0, magic_resistance_pct = 0.0;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.need("mob_types", mob_types);
        in.need("health", health);
        in.need("defence", defence);
        in.need("magic_resistance_pct", magic_resistance_pct);
    }
};
struct RawClearMobs { std::vector<ClearMob> mobs; void read(const Fields& in) { in.need("mobs", mobs); } };

// ─── How the fights go ───────────────────────────────────────────────────────

struct FightValue { double value = 0.0; void read(const Fields& in) { in.need("value", value); } };
struct Clicks {
    double per_second = 0.0, spread_pct = 0.0, ticks_without_impact = 0.0;
    void read(const Fields& in) { in.need("per_second", per_second); in.need("spread_pct", spread_pct); in.need("ticks_without_impact", ticks_without_impact); }
};
struct VenomousLevel { int level = 0; double stack_pct = 0.0; void read(const Fields& in) { in.need("level", level); in.need("stack_pct", stack_pct); } };
struct Venomous {
    std::vector<VenomousLevel> levels;
    int max_stacks = 0;
    double lasts_seconds = 0.0, tick_seconds = 0.0, usual_wait_seconds = 0.0; // the wait is for a boss who was hit before he opens
    std::vector<std::string> not_at_the_tick; // enchants
    void read(const Fields& in) {
        in.need("levels", levels);
        in.need("max_stacks", max_stacks);
        in.need("lasts_seconds", lasts_seconds);
        in.need("tick_seconds", tick_seconds);
        in.need("usual_wait_seconds", usual_wait_seconds);
        in.need("not_at_the_tick", not_at_the_tick);
    }
};
struct RapidFire {
    double arrows_per_second = 0.0, lasts_seconds = 0.0, high_crit_pct = 0.0, high_crit = 0.0;
    void read(const Fields& in) {
        in.need("arrows_per_second", arrows_per_second);
        in.need("lasts_seconds", lasts_seconds);
        in.need("high_crit_pct", high_crit_pct);
        in.need("high_crit", high_crit);
    }
};
struct MaxorFight {
    int hits_before = 0;
    double starts_seconds = 0.0, moves_seconds = 0.0, first_crystals_seconds = 0.0, second_crystals_seconds = 0.0;
    double register_seconds = 0.0, usual_place_seconds = 0.0, laser_charge_seconds = 0.0, first_stun_seconds = 0.0, stuns_every_seconds = 1.0;
    double opens_after_seconds = 0.0, open_seconds = 0.0, laser_pct = 0.0, first_gate_pct = 0.0, second_nearby = 0.0;
    void read(const Fields& in) {
        in.need("hits_before", hits_before);
        in.need("starts_seconds", starts_seconds);
        in.need("moves_seconds", moves_seconds);
        in.need("first_crystals_seconds", first_crystals_seconds);
        in.need("second_crystals_seconds", second_crystals_seconds);
        in.need("register_seconds", register_seconds);
        in.need("usual_place_seconds", usual_place_seconds);
        in.need("laser_charge_seconds", laser_charge_seconds);
        in.need("first_stun_seconds", first_stun_seconds);
        in.need("stuns_every_seconds", stuns_every_seconds);
        in.need("opens_after_seconds", opens_after_seconds);
        in.need("open_seconds", open_seconds);
        in.need("laser_pct", laser_pct);
        in.need("first_gate_pct", first_gate_pct);
        in.need("second_nearby", second_nearby);
    }
};
// The tick after a crush opened him when each arrow and each volley lands
struct StormStack {
    std::vector<double> rapid_fire_ticks, volley_ticks;
    void read(const Fields& in) { in.need("rapid_fire_ticks", rapid_fire_ticks); in.need("volley_ticks", volley_ticks); }
};
// When the first part takes less than this, the pillar is ready for an earlier moment of the pad
struct QuickFirstPart {
    double seconds = 0.0, next_crush_seconds = 0.0;
    void read(const Fields& in) { in.need("seconds", seconds); in.need("next_crush_seconds", next_crush_seconds); }
};
struct StormFight {
    int hits_before = 0;
    double first_crush_seconds = 0.0, opens_after_seconds = 0.0, open_seconds = 0.0, crush_pct = 0.0, first_gate_pct = 0.0, next_crush_after_seconds = 0.0, pad_seconds = 1.0;
    double rapid_fire_at_seconds = 0.0, nearby = 0.0;
    StormStack stack;
    QuickFirstPart quick_first_part;
    void read(const Fields& in) {
        in.need("hits_before", hits_before);
        in.need("first_crush_seconds", first_crush_seconds);
        in.need("opens_after_seconds", opens_after_seconds);
        in.need("open_seconds", open_seconds);
        in.need("crush_pct", crush_pct);
        in.need("first_gate_pct", first_gate_pct);
        in.need("next_crush_after_seconds", next_crush_after_seconds);
        in.need("pad_seconds", pad_seconds);
        in.need("rapid_fire_at_seconds", rapid_fire_at_seconds);
        in.need("stack", stack);
        in.need("quick_first_part", quick_first_part);
        in.need("nearby", nearby);
    }
};
struct RagnarockCast {
    double channel_seconds = 0.0, lasts_seconds = 0.0, cooldown_seconds = 0.0;
    void read(const Fields& in) { in.need("channel_seconds", channel_seconds); in.need("lasts_seconds", lasts_seconds); in.need("cooldown_seconds", cooldown_seconds); }
};
struct BerserkerUltimate {
    Boss used_on{};
    double lasts_seconds = 0.0, left_on_necron_seconds = 0.0, attack_speed = 0.0, ferocity_mult = 1.0;
    double average_mult(double share_of_fight) const { return 1.0 + (ferocity_mult - 1.0) * share_of_fight; }
    void read(const Fields& in) { in.need("used_on", used_on); in.need("lasts_seconds", lasts_seconds); in.need("left_on_necron_seconds", left_on_necron_seconds); in.need("attack_speed", attack_speed); in.need("ferocity_mult", ferocity_mult); }
};
// The boss can't be hurt for some time once it is down to `health_pct`. The rest is about the part after that.
struct Immunity {
    double health_pct = 0.0, lasts_seconds = 0.0, nearby = 0.0;
    bool is_mage_only = false;
    void read(const Fields& in) {
        in.need("health_pct", health_pct);
        in.need("lasts_seconds", lasts_seconds);
        in.need("nearby", nearby);
        in.take("is_mage_only", is_mage_only);
    }
};
struct NecronFight {
    int hits_before = 0;
    std::vector<Immunity> immune;
    double relic_seconds = 0.0, dragons_after_seconds = 0.0;
    void read(const Fields& in) {
        in.need("hits_before", hits_before);
        in.need("immune", immune);
        in.need("relic_seconds", relic_seconds);
        in.need("dragons_after_seconds", dragons_after_seconds);
    }
};
// Ticks after the spawn. Last Breath brings Twilight Arrow Poison.
struct DragonDebuffs {
    double last_breath_ticks = 0.0, ice_spray_ticks = 0.0;
    void read(const Fields& in) { in.need("last_breath_ticks", last_breath_ticks); in.need("ice_spray_ticks", ice_spray_ticks); }
};
struct DragonFight {
    int count = 0;
    double first_spawn_seconds = 0.0, second_spawn_seconds = 0.0, next_spawn_after_seconds = 0.0, timer_starts_after_seconds = 0.0;
    DragonDebuffs debuffs;
    void read(const Fields& in) {
        in.need("count", count);
        in.need("first_spawn_seconds", first_spawn_seconds);
        in.need("second_spawn_seconds", second_spawn_seconds);
        in.need("next_spawn_after_seconds", next_spawn_after_seconds);
        in.need("timer_starts_after_seconds", timer_starts_after_seconds);
        in.need("debuffs", debuffs);
    }
};
// Lethality stacks that somebody puts on before the first hit
struct LethalityBefore {
    int pitchfork_on_goldor = 0, aots_on_dragons = 0;
    void read(const Fields& in) { in.need("pitchfork_on_goldor", pitchfork_on_goldor); in.need("aots_on_dragons", aots_on_dragons); }
};
// When each shot is made and lands, measured from the moment a dragon spawns
struct ShotPlan {
    double first_shot_ms_before = 0.0, every_ticks = 1.0;
    std::vector<double> lands_ticks;
    void read(const Fields& in) { in.need("first_shot_ms_before", first_shot_ms_before); in.need("every_ticks", every_ticks); in.need("lands_ticks", lands_ticks); }
};
struct ArrowStack {
    ShotPlan volleys, rapid_fire;           // no Rapid Fire without the ultimate
    void read(const Fields& in) { in.need("volleys", volleys); in.take("rapid_fire", rapid_fire); }
};
struct ArrowStacks {
    ArrowStack without_ultimate, with_ultimate;
    void read(const Fields& in) { in.need("without_ultimate", without_ultimate); in.need("with_ultimate", with_ultimate); }
};
struct ArrowStackPresets {
    double flight_seconds = 0.0, rapid_fire_flight_seconds = 0.0; // from close to the dragon
    ArrowStacks tas, program_realistic, algi_realistic;
    void read(const Fields& in) {
        in.need("flight_seconds", flight_seconds);
        in.need("rapid_fire_flight_seconds", rapid_fire_flight_seconds);
        in.need("tas", tas);
        in.need("program_realistic", program_realistic);
        in.need("algi_realistic", algi_realistic);
    }
};
struct TickOrder { std::vector<TickStep> steps; void read(const Fields& in) { in.need("steps", steps); } };
// How long the next boss waits once this one has no health left. The others go on at once.
struct DeathTimers {
    std::map<Boss, double> seconds, spread_seconds;
    double of(Boss boss) const { return value_of(seconds, boss); }
    double spread_of(Boss boss) const { return value_of(spread_seconds, boss); }
    void read(const Fields& in) { in.need("seconds", seconds); in.take("spread_seconds", spread_seconds); }

private:
    static double value_of(const std::map<Boss, double>& in, Boss boss) { auto found = in.find(boss); return found == in.end() ? 0.0 : found->second; }
};
struct Fights {
    FightValue advised_best_run_seconds, magic_resistance_pct;
    DeathTimers death_timers;
    Clicks clicks;
    Venomous venomous;
    RapidFire rapid_fire;
    MaxorFight maxor;
    StormFight storm;
    NecronFight necron;
    DragonFight dragons;
    LethalityBefore lethality_before;
    ArrowStackPresets arrow_stacks;
    TickOrder tick_order;
    RagnarockCast ragnarock;
    BerserkerUltimate berserker_ultimate;
    void read(const Fields& in) {
        in.need("advised_best_run_seconds", advised_best_run_seconds);
        in.need("death_timers", death_timers);
        in.need("magic_resistance_pct", magic_resistance_pct);
        in.need("clicks", clicks);
        in.need("venomous", venomous);
        in.need("rapid_fire", rapid_fire);
        in.need("maxor", maxor);
        in.need("storm", storm);
        in.need("necron", necron);
        in.need("dragons", dragons);
        in.need("lethality_before", lethality_before);
        in.need("arrow_stacks", arrow_stacks);
        in.need("tick_order", tick_order);
        in.need("ragnarock", ragnarock);
        in.need("berserker_ultimate", berserker_ultimate);
    }
};

// ─── The player ──────────────────────────────────────────────────────────────

struct NakedStats {
    double crit_damage_flat = 0.0, crit_chance_flat = 0.0, speed_flat = 0.0, damage_flat = 0.0;
    void read(const Fields& in) {
        in.need("crit_damage_flat", crit_damage_flat);
        in.need("crit_chance_flat", crit_chance_flat);
        in.need("speed_flat", speed_flat);
        in.need("damage_flat", damage_flat);
    }
};
struct RawCatacombs { std::vector<double> by_level; void read(const Fields& in) { in.need("by_level", by_level); } };
struct ItemScaling {
    double star_pct = 0.0, master_star_pct = 0.0, secret_digit_pct = 0.0;
    int max_secret_digits = 0;
    void read(const Fields& in) {
        in.need("star_pct", star_pct);
        in.need("master_star_pct", master_star_pct);
        in.need("secret_digit_pct", secret_digit_pct);
        in.need("max_secret_digits", max_secret_digits);
    }
};
struct Skill {
    std::string id;
    int max_level = 0;
    std::map<Stat, std::vector<std::pair<int, double>>> per_level_from; // from which level, and how much each of them gives
    void read(const Fields& in) { in.need("id", id); in.need("max_level", max_level); in.need("per_level_from", per_level_from); }
};
struct SkyblockLevel {
    double xp_per_level = 0.0, strength_flat_per_5_levels = 0.0;
    void read(const Fields& in) { in.need("xp_per_level", xp_per_level); in.need("strength_flat_per_5_levels", strength_flat_per_5_levels); }
};
struct Slayer {
    std::string id;
    std::map<Stat, std::vector<double>> by_level;
    void read(const Fields& in) { in.need("id", id); in.need("by_level", by_level); }
};
struct Harp { std::map<std::string, double> intelligence_flat; void read(const Fields& in) { in.need("intelligence_flat", intelligence_flat); } };
struct Potion {
    std::vector<StatMap> by_level;
    double boosted_mult = 0.0;
    void read(const Fields& in) { in.need("by_level", by_level); in.need("boosted_mult", boosted_mult); }
};
struct Beacon {
    StatMap archer, berserker, mage;
    void read(const Fields& in) { in.need("ARCHER", archer); in.need("BERSERKER", berserker); in.need("MAGE", mage); }
};
struct ArrowFlight {
    double blocks_per_tick = 0.0, keeps_mult = 0.0; // the speed at the start, and what is left of it after a tick
    void read(const Fields& in) { in.need("blocks_per_tick", blocks_per_tick); in.need("keeps_mult", keeps_mult); }
};
struct Arrow { double damage_flat = 0.0; ArrowFlight flight; void read(const Fields& in) { in.need("damage_flat", damage_flat); in.need("flight", flight); } };
struct RawAbilityCraft {
    std::string from;
    std::vector<RawCost> parts;
    void read(const Fields& in) { in.need("from", from); in.need("parts", parts); }
};
struct RawAbilityItem {
    std::string id;
    Buff buff{};
    std::optional<RawAbilityCraft> craft;
    StatMap bonus;
    std::map<std::string, StatMap> with_accessory;
    std::vector<RawNeed> requirements;
    void read(const Fields& in) {
        in.need("id", id);
        in.need("buff", buff);
        in.need("bonus", bonus);
        in.take("craft", craft);
        in.take("with_accessory", with_accessory);
        in.take("requirements", requirements);
    }
};
struct RawJalapenoBook {
    std::string id;
    StatMap bonus;
    void read(const Fields& in) { in.need("id", id); in.need("bonus", bonus); }
};
struct Ragnarock {
    std::string id;
    double own_strength_mult = 0.0;
    void read(const Fields& in) { in.need("id", id); in.need("own_strength_mult", own_strength_mult); }
};
struct RawPerk {
    std::string id, name, essence;
    std::vector<double> costs;
    std::map<std::string, double> per_level;
    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.need("essence", essence);
        in.need("costs", costs);
        in.need("per_level", per_level);
    }
};
struct BlessingEffect { double floor_mult = 0.0; void read(const Fields& in) { in.need("floor_mult", floor_mult); } };
struct Blessing {
    double flat_per_level = 0.0, pct_per_level = 0.0;
    void read(const Fields& in) { in.need("flat_per_level", flat_per_level); in.need("pct_per_level", pct_per_level); }
};
struct StoneBlessing { double damage_flat_per_level = 0.0; void read(const Fields& in) { in.need("damage_flat_per_level", damage_flat_per_level); } };
struct Blessings {
    BlessingEffect effect;
    Blessing power, wisdom, time;
    StoneBlessing stone;
    void read(const Fields& in) {
        in.need("effect", effect);
        in.need("power", power);
        in.need("wisdom", wisdom);
        in.need("time", time);
        in.need("stone", stone);
    }
};
struct PowerMult {
    double scale = 0.0, inner = 0.0, exponent = 0.0;
    void read(const Fields& in) { in.need("scale", scale); in.need("inner", inner); in.need("exponent", exponent); }
};
struct AccessoryPower {
    std::map<Rarity, double> by_rarity;
    double dungeon_mult = 0.0;
    std::vector<std::string> double_always;
    PowerMult power_mult;
    void read(const Fields& in) {
        in.need("by_rarity", by_rarity);
        in.need("dungeon_mult", dungeon_mult);
        in.need("double_always", double_always);
        in.need("power_mult", power_mult);
    }
};
struct TuningRules {
    double power_per_point = 0.0, points_per_enrichment = 0.0;
    bool counts_dungeon_power = false;
    Rarity enriched_from_rarity{};
    StatMap per_point;
    void read(const Fields& in) {
        in.need("power_per_point", power_per_point);
        in.need("counts_dungeon_power", counts_dungeon_power);
        in.need("enriched_from_rarity", enriched_from_rarity);
        in.need("points_per_enrichment", points_per_enrichment);
        in.need("per_point", per_point);
    }
};
struct Speed {
    double cap = 0.0, dungeon_share = 0.0;
    void read(const Fields& in) { in.need("cap", cap); in.need("dungeon_share", dungeon_share); }
};
struct RawFerocity { double cap = 0.0; void read(const Fields& in) { in.need("cap", cap); } };
struct RawPlayer {
    NakedStats base;
    RawCatacombs catacombs_bonus_pct;
    ItemScaling item_scaling;
    std::vector<Skill> skills;
    SkyblockLevel skyblock_level;
    std::vector<Slayer> slayers;
    Harp harp_songs;
    std::map<std::string, std::string> cake_buffs;
    Potion dungeon_potion;
    Beacon beacon;
    Arrow arrow;
    std::vector<RawAbilityItem> ability_items;
    RawJalapenoBook jalapeno_book;
    Ragnarock ragnarock;
    std::vector<RawPerk> essence_perks;
    Blessings blessings;
    AccessoryPower accessory_power;
    TuningRules tuning;
    Speed speed;
    RawFerocity ferocity;

    void read(const Fields& in) {
        in.need("base", base);
        in.need("catacombs_bonus_pct", catacombs_bonus_pct);
        in.need("item_scaling", item_scaling);
        in.need("skills", skills);
        in.need("skyblock_level", skyblock_level);
        in.need("slayers", slayers);
        in.need("harp_songs", harp_songs);
        in.need("cake_buffs", cake_buffs);
        in.need("dungeon_potion", dungeon_potion);
        in.need("beacon", beacon);
        in.need("arrow", arrow);
        in.need("ability_items", ability_items);
        in.need("jalapeno_book", jalapeno_book);
        in.need("ragnarock", ragnarock);
        in.need("essence_perks", essence_perks);
        in.need("blessings", blessings);
        in.need("accessory_power", accessory_power);
        in.need("tuning", tuning);
        in.need("speed", speed);
        in.need("ferocity", ferocity);
    }
};

// ─── Levels ──────────────────────────────────────────────────────────────────

struct RawXpList { std::vector<double> all; void read(const Fields& in) { in.need("all", all); } };
struct RawLevels {
    RawXpList skill_xp, catacombs_xp;
    std::map<std::string, std::vector<double>> slayer_xp;

    void read(const Fields& in) {
        in.need("skill_xp", skill_xp);
        in.need("catacombs_xp", catacombs_xp);
        in.need("slayer_xp", slayer_xp);
    }
};
struct Collection {
    std::string id, name;
    double last_tier = 0.0;                 // items
    void read(const Fields& in) { in.need("id", id); in.need("name", name); in.need("last_tier", last_tier); }
};
struct RawCollections { std::vector<Collection> collections; void read(const Fields& in) { in.need("collections", collections); } };

// ─── Rules of the program ────────────────────────────────────────────────────

struct Downside {
    std::string of, id;
    std::vector<GearSet> sets;
    void read(const Fields& in) { in.need("of", of); in.need("id", id); in.need("sets", sets); }
};
struct Kat {
    std::string pet;
    Rarity from{};
    double coins = 0.0, discount_per_level_pct = 0.0;
    std::vector<RawCost> parts;
    void read(const Fields& in) {
        in.need("pet", pet);
        in.need("from", from);
        in.need("coins", coins);
        in.need("discount_per_level_pct", discount_per_level_pct);
        in.need("parts", parts);
    }
};
struct CostRules {
    std::map<std::string, double> free_items;
    double blacksmith_roll_coins = 0.0, basic_reforges_per_slot = 0.0, power_stones = 0.0;
    Kat kat;
    int essence_needs_catacombs = 0;

    void read(const Fields& in) {
        in.need("free_items", free_items);
        in.need("blacksmith_roll_coins", blacksmith_roll_coins);
        in.need("basic_reforges_per_slot", basic_reforges_per_slot);
        in.need("power_stones", power_stones);
        in.need("kat", kat);
        in.need("essence_needs_catacombs", essence_needs_catacombs);
    }
};
struct PlannerRules {
    int max_steps = 0, bundle_picks_per_slot = 0, replans = 0;
    double replaced_limit_coins = 0.0, replaced_at_once_coins = 0.0, replaced_soon_coins = 0.0, replaced_soon_gain_pct = 0.0;
    double copied_book_limit_coins = 0.0, over_budget_pct = 0.0, bank_step_coins = 0.0;
    double goal_pct_per_million = 0.0; // the least that something a level unlocks has to add for its price

    void read(const Fields& in) {
        in.need("max_steps", max_steps);
        in.need("replaced_limit_coins", replaced_limit_coins);
        in.need("replaced_at_once_coins", replaced_at_once_coins);
        in.need("replaced_soon_coins", replaced_soon_coins);
        in.need("replaced_soon_gain_pct", replaced_soon_gain_pct);
        in.need("copied_book_limit_coins", copied_book_limit_coins);
        in.need("over_budget_pct", over_budget_pct);
        in.need("bank_step_coins", bank_step_coins);
        in.need("bundle_picks_per_slot", bundle_picks_per_slot);
        in.need("replans", replans);
        in.need("goal_pct_per_million", goal_pct_per_million);
    }
};
struct FloorDrops {
    std::vector<int> catacombs_level_by_tier, master_floor_needs;
    std::vector<std::string> priced_by_quality;
    double best_boost_pct = 0.0, usual_boost_pct = 0.0;
    int usual_tier = 0;
    void read(const Fields& in) {
        in.need("catacombs_level_by_tier", catacombs_level_by_tier);
        in.need("best_boost_pct", best_boost_pct);
        in.need("master_floor_needs", master_floor_needs);
        in.need("priced_by_quality", priced_by_quality);
        in.need("usual_boost_pct", usual_boost_pct);
        in.need("usual_tier", usual_tier);
    }
};
struct RawUsualChestplate {
    std::string item;
    int tier = 0, boost_pct = 0;
    std::vector<Class> classes;
    void read(const Fields& in) { in.need("item", item); in.need("tier", tier); in.need("boost_pct", boost_pct); in.need("classes", classes); }
};
struct AuctionRules {
    double least_saving_pct = 0.0;
    int kept_per_item = 0;
    void read(const Fields& in) { in.need("least_saving_pct", least_saving_pct); in.need("kept_per_item", kept_per_item); }
};
// Which hits have a bonus that is only for the first ones on a boss
enum class FirstHitsOn : uint8_t { Never, FirstHits, EveryHit };
template <> struct NamesOf<FirstHitsOn> { static constexpr std::string_view LIST[] = { "NEVER", "FIRST_HITS", "EVERY_HIT" }; };
struct FirstHits {
    int hits = 0;
    std::map<Boss, FirstHitsOn> counted_on;
    void read(const Fields& in) { in.need("hits", hits); in.need("counted_on", counted_on); }
};
struct Rules {
    std::vector<Downside> downsides;
    CostRules costs;
    PlannerRules planner;
    FloorDrops floor_drops;
    RawUsualChestplate usual_chestplate;
    AuctionRules auctions;
    FirstHits first_hits;
    RawIds legacy_accessories;

    void read(const Fields& in) {
        in.need("downsides", downsides);
        in.need("costs", costs);
        in.need("planner", planner);
        in.need("floor_drops", floor_drops);
        in.need("usual_chestplate", usual_chestplate);
        in.need("auctions", auctions);
        in.need("first_hits", first_hits);
        in.need("legacy_accessories", legacy_accessories);
    }
};
