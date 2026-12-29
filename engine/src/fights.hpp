// How long the Master Mode 7 bosses take, for the time saves. Never used for the damage or the list of upgrades.
#pragma once

#include "timeline.hpp"

#include <functional>

// The first cast is always there, before the dragon where it saves the most
struct RagnarockUse {
    bool recasts = false;
    bool swaps_first = true, swaps_recast = false;  // to the pet with the most strength, for the cast only

    void read(const Fields& in);
};

// How arrows for a dragon that spawns are shot
enum class StackChoice : uint8_t { Tas, ProgramRealistic, AlgiRealistic, Own };
template <> struct NamesOf<StackChoice> { static constexpr std::string_view LIST[] = { "TAS", "PROGRAM_REALISTIC", "ALGI_REALISTIC", "OWN" }; };

// The player's own stacks: the tick after the spawn when each volley and each Rapid Fire arrow lands
struct OwnStacks {
    std::vector<double> volleys, ultimate_volleys, ultimate_arrows;
    void read(const Fields& in);
    ArrowStacks stacks(const Fights& fights) const;
};

// Where the Berserker uses the ultimate. There is only time for one from Goldor to the last dragon.
struct UltimatePlace { Boss boss = Boss::Goldor; int part = 0; }; // the time Necron can be hurt or the dragon, from 0

// What is set in the form. What is missing comes from game/fights.json.
struct FightSettings {
    std::optional<double> clicks_per_second = {}, click_spread_pct = {}, high_crit = {};
    std::optional<double> first_crystals_seconds = {}, second_crystals_seconds = {}, maxor_moves_seconds = {}, relic_seconds = {};
    std::optional<int> hits_before_maxor = {};
    bool has_all_short_buffs = true;                // Tuba, Bad Health and Rogue Sword wherever there is time, not only where the form has them
    std::map<Class, RagnarockUse> ragnarock = {};   // on the dragons
    bool has_impact_on_maxor = true;    // Wither Impact ends the immunity of the boss sooner
    bool has_tas_crystals = false;      // the second ones are placed the moment they are picked up
    bool is_timed = false;              // Venomous ticks right when Maxor or Storm can be hit
    bool has_pitchfork_lethality = false, has_aots_lethality = false; // on Goldor and on the dragons, otherwise the Mage has to hit first
    StackChoice arrow_stacks = StackChoice::ProgramRealistic;
    std::optional<OwnStacks> own_stacks = {};
    bool has_necron_prestack = true;    // all of Lust for Blood when he can be hurt the first time
    std::optional<StormStack> first_storm_stack = {}, second_storm_stack = {};
    std::optional<double> quick_storm_seconds = {};
    std::optional<double> last_breath_ticks = {}, ice_spray_ticks = {}; // after the spawn of a dragon
    std::optional<std::vector<TickStep>> tick_order = {};
    UltimatePlace berserker_ultimate = {};  // worked out, not set in the form

    const std::vector<TickStep>& order(const Game& game) const { return tick_order ? *tick_order : game.fights.tick_order.steps; }

    void read(const Fields& in);
};

// Hits that land on average. A click counts at the next tick of the server, and only if the boss is not immune any more.
double landed_hits_per_second(double clicks_per_second, double spread_pct, double immune_ticks);
double venomous_stack_pct(const Game& game, int level);

// ─── The party ───────────────────────────────────────────────────────────────

// What a hit depends on besides the gear
struct Moment {
    Boss boss{};
    std::optional<double> nearby = {};  // players for Legion, the usual ones when it is missing
    bool has_ragnarock = false;
    bool keeps_pet = false;             // Ragnarock copies the pet for the damage instead of the one with the most strength
    bool has_short_buffs = false;       // time for Tuba, Bad Health and Rogue Sword. There always is for a deployable and the radio.
    bool has_ultimate = false;          // the Berserker's
    bool is_prestacked = true;          // Necron, for Lust for Blood
    bool is_rapid_fire = false;         // the Archer's arrows from the ultimate instead of the weapon's
    bool has_last_breath = true;        // when it is a debuff at all
};

struct Party {
    // Empty when nobody plays the class
    std::function<Attacks(Class, const Moment&)> attacks;
    std::map<Class, double> ragnarock_cooldown;         // seconds, of everybody who has the axe
    std::optional<Approach> goldor = {};                // without it he stays away from them
    // Debuffs that somebody puts on, for the bosses where they come late
    bool has_last_breath = false;
    double twilight_mult = 1.0, ice_spray_mult = 1.0;
};

constexpr std::initializer_list<Class> EVERYBODY = { Class::Mage, Class::Archer, Class::Berserker };

// ─── The bosses ──────────────────────────────────────────────────────────────

// What a time is made of, one after another without a gap. `Open` is the wait between a stun and the first damage, `Pad` the
// one until the pad moves again, which a crush needs, and `DragonTimer` the one until the dragons start to spawn.
enum class TimeStepKind : uint8_t {
    Crystals, LaserCharge, Stun, Open, FirstCrush, NextCrush, Pad, Damage, Immune, DragonSpawn, Dragon, DeathTimer, Relics, DragonTimer,
};
template <> struct NamesOf<TimeStepKind> {
    static constexpr std::string_view LIST[] = {
        "CRYSTALS", "LASER_CHARGE", "STUN", "OPEN", "FIRST_CRUSH", "NEXT_CRUSH", "PAD", "DAMAGE", "IMMUNE", "DRAGON_SPAWN", "DRAGON", "DEATH_TIMER", "RELICS", "DRAGON_TIMER",
    };
};
struct TimeStep {
    TimeStepKind kind{};
    double until_seconds = 0.0;
    double start = 0.0, gate = 0.0;     // health while it is hit, from 0 to 1
    int dragon = 0;                     // from 1
};

struct FightTime {
    double gate_seconds = 0.0;          // when the first part is over
    double opens_seconds = 0.0;         // when the last one starts
    double dead_seconds = 0.0;
    double stacks = 0.0;                // of Venomous when the last part starts
    DamageTaken taken = {};
    std::vector<Window> windows = {};
    std::vector<TimeStep> steps = {};   // up to the kill
    bool is_failed = false;             // the boss was open for too long, so the party is not strong enough
    double health_left = 0.0;           // then, from 0 to 1

    bool is_dead_at_once() const { return !is_failed && dead_seconds <= opens_seconds + SAME_MOMENT; }
};

// What is tried out to see how much it saves
struct Without { bool venomous = false, buffs = false; };

// Nothing when nobody does enough damage
std::optional<FightTime> maxor_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});
std::optional<FightTime> storm_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});
std::optional<FightTime> goldor_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});
std::optional<FightTime> necron_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});

double health_of(const Game& game, Boss boss);
constexpr DamageFrom usual_attack(Class of) { return of == Class::Mage ? DamageFrom::Beams : DamageFrom::Arrows; }
double next_crush(const StormFight& storm, double gate_seconds, double quick_seconds = 0.0);
// The boss before the first hit
OnBoss new_boss(const Game& game, const FightSettings& settings, Without without, int lethality);
