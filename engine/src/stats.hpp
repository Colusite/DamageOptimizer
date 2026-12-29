// Everything that adds up. Multipliers are not in here, they are handled where they apply.
#pragma once

#include "kinds.hpp"

#include <array>
#include <map>
#include <string>
#include <utility>

enum class Stat : uint8_t {
    DamageFlat, StrengthFlat, CritDamageFlat, CritChanceFlat, IntelligenceFlat, AttackSpeedFlat, SpeedFlat, FerocityFlat, AbilityDamageFlat,
    StrengthPct, CritDamagePct, CritChancePct, IntelligencePct, AttackSpeedPct, FerocityPct,
    CombatStatsPct,             // strength, crit damage, crit chance, intelligence, attack speed, ferocity and ability damage
    LegionPct,                  // the same, for each player nearby
    DamagePct,                  // hits and Wither Impact
    FullHealthPct,              // hits and Wither Impact, not ferocity hits
    HitPct,                     // melee hits, beams, arrows and ferocity hits
    HitOnlyPct,                 // the same without ferocity hits
    ArrowOnlyPct,               // arrows, not their ferocity hits
    MeleePct,                   // melee hits, beams and ferocity hits, not arrows
    FerocityEachHitPct,         // more ferocity after every hit
    FerocityEachHitCapPct,
    MagicPct,                   // Wither Impact only
    PerMobPct,                  // for each mob nearby
    DominusPct,                 // melee hits and beams, for each stack of Dominus
    TitanPer100Pct,             // for each 100 defence of the target
    TitanCapPct,
    HealthLeftPct,              // at full health of the target, nothing at 0
    HealthLostPct,              // the opposite
    FirstHitsPct,               // only the first hits on a boss
    ThirdHitPct,                // part of a hit, on every third one
    TenthHitPct,                // multiplies every tenth melee hit, beam or ferocity hit
    FirePct,                    // part of a hit, each second
    WitherEffectPerSecondPct,
    MegaCritPct,
    SoulEaterMult,              // of the damage of the last monster that was killed
    ExtraArrowPct,              // the arrow of Duplex
    DuplexHits,                 // how often it hits on a shortbow
    BurnSeconds,                // fire, which is one more hit each second for Lust for Blood
    ExplosionPct,
    PetCopyPct,
    BlessingPerkPct, BlessingShardPct,
    TuningPoints,
    VitalityUsedPct,            // becomes another stat, up to a limit
    StrengthPerMaxedCollection,
};

template <> struct NamesOf<Stat> {
    static constexpr std::string_view LIST[] = {
        "damage_flat",
        "strength_flat",
        "crit_damage_flat",
        "crit_chance_flat",
        "intelligence_flat",
        "attack_speed_flat",
        "speed_flat",
        "ferocity_flat",
        "ability_damage_flat",
        "strength_pct",
        "crit_damage_pct",
        "crit_chance_pct",
        "intelligence_pct",
        "attack_speed_pct",
        "ferocity_pct",
        "combat_stats_pct",
        "legion_pct",
        "damage_pct",
        "full_health_pct",
        "hit_pct",
        "hit_only_pct",
        "arrow_only_pct",
        "melee_pct",
        "ferocity_each_hit_pct",
        "ferocity_each_hit_cap_pct",
        "magic_pct",
        "per_mob_pct",
        "dominus_pct",
        "titan_per_100_pct",
        "titan_cap_pct",
        "health_left_pct",
        "health_lost_pct",
        "first_hits_pct",
        "third_hit_pct",
        "tenth_hit_pct",
        "fire_pct",
        "wither_effect_per_second_pct",
        "mega_crit_pct",
        "soul_eater_mult",
        "extra_arrow_pct",
        "duplex_hits",
        "burn_seconds",
        "explosion_pct",
        "pet_copy_pct",
        "blessing_perk_pct",
        "blessing_shard_pct",
        "tuning_points",
        "vitality_used_pct",
        "strength_per_maxed_collection",
    };
};

constexpr int STAT_COUNT = index_of(Stat::StrengthPerMaxedCollection) + 1;
constexpr int FLAT_COUNT = index_of(Stat::AbilityDamageFlat) + 1;
static_assert(std::size(NamesOf<Stat>::LIST) == STAT_COUNT);

// ─── The nine stats an item can have ─────────────────────────────────────────

// In the order of the first entries of Stat
struct Flats {
    std::array<double, FLAT_COUNT> values{};

    double& operator[](Stat stat)       { return values[index_of(stat)]; }
    double  operator[](Stat stat) const { return values[index_of(stat)]; }
    void add_times(const Flats& other, double times) { for (int n = 0; n < FLAT_COUNT; n++) values[n] += other.values[n] * times; }
    bool operator==(const Flats&) const = default;
};

using FlatMap = std::map<std::string, double>; // as it is written in the files, such as "crit_damage": 100
using StatMap = std::map<Stat, double>;

inline Flats flats_of(const FlatMap& map) {
    constexpr std::string_view NAMES[] = { "damage",       "strength", "crit_damage", "crit_chance",   "intelligence",
                                           "attack_speed", "speed",    "ferocity",    "ability_damage" };
    static_assert(std::size(NAMES) == FLAT_COUNT);
    Flats out;
    for (int n = 0; n < FLAT_COUNT; n++) { if (auto found = map.find(std::string(NAMES[n])); found != map.end()) out.values[n] = found->second; }
    return out;
}

// ─── All stats ───────────────────────────────────────────────────────────────

struct Stats {
    std::array<double, STAT_COUNT> values{};

    double at(Stat stat) const                       { return values[index_of(stat)]; }
    void add(Stat stat, double value)                { values[index_of(stat)] += value; }
    void add_all(const Stats& other)                 { for (int n = 0; n < STAT_COUNT; n++) values[n] += other.values[n]; }
    void add_all(const Flats& other)                 { for (int n = 0; n < FLAT_COUNT; n++) values[n] += other.values[n]; }
    void add_flats_times(const Stats& other, double times) { for (int n = 0; n < FLAT_COUNT; n++) values[n] += other.values[n] * times; }
    void add_times(const Stats& other, double times) { for (int n = 0; n < STAT_COUNT; n++) values[n] += other.values[n] * times; }
    bool operator==(const Stats&) const = default;
};

inline Stats stats_of(const StatMap& map) {
    Stats out;
    for (const auto& [stat, value] : map) out.add(stat, value);
    return out;
}
