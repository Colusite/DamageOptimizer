// `game/high-crit.json`: the arrow, the crowd it goes into and the debuffs before it.
#pragma once

#include "json.hpp"
#include "kinds.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

struct RawBow { std::string id; void read(const Fields& in) { in.need("id", id); } };

struct CrowdMob {
    std::vector<MobType> mob_types;
    double health = 0.0, defence = 0.0;
    double damage = 0.0;                        // its own, for Soul Eater
    double players_nearby = 0.0, mobs_in_range = 0.0;

    void read(const Fields& in) {
        in.need("mob_types", mob_types);
        in.need("health", health);
        in.need("defence", defence);
        in.need("damage", damage);
        in.need("players_nearby", players_nearby);
        in.need("mobs_in_range", mobs_in_range);
    }
};

// It goes through some mobs, and each of them takes more than the one before
struct PiercingArrow {
    double mult_per_mob = 1.0;
    int mobs = 1;

    void read(const Fields& in) { in.need("mult_per_mob", mult_per_mob); in.need("mobs", mobs); }
};

struct SnipeRule {
    std::string enchant;
    double every_blocks = 1.0, usual_blocks = 0.0;

    void read(const Fields& in) { in.need("enchant", enchant); in.need("every_blocks", every_blocks); in.need("usual_blocks", usual_blocks); }
};

// What puts a debuff on the mobs
struct DebuffRule {
    DebuffStep step{};
    std::vector<std::string> items;             // the plain one first
    std::map<std::string, double> ability_damage;
    double per_intelligence = 0.0;

    void read(const Fields& in) {
        in.need("step", step);
        in.need("items", items);
        in.take("ability_damage", ability_damage);
        in.take("per_intelligence", per_intelligence);
    }
};

struct RawNoEffect { std::vector<std::string> sword, bow; void read(const Fields& in) { in.need("sword", sword); in.need("bow", bow); } };
struct RawIdList  { std::vector<std::string> ids; void read(const Fields& in) { in.need("ids", ids); } };
struct RawSpeed   { double value = 0.0;           void read(const Fields& in) { in.need("value", value); } };
struct RawMult    { double damage_mult = 1.0;     void read(const Fields& in) { in.need("damage_mult", damage_mult); } };
struct RawSteps   { std::vector<DebuffStep> steps; void read(const Fields& in) { in.need("steps", steps); } };

struct HighCritRules {
    RawBow bow;
    CrowdMob mob;
    PiercingArrow arrow;
    SnipeRule snipe;
    RawSpeed speed_cap;
    RawNoEffect enchants_without_effect;
    RawIdList deployables_without_use;
    std::vector<DebuffRule> debuffs;
    RawMult adaptive_blade;
    RawSteps debuff_order;

    void read(const Fields& in) {
        in.need("bow", bow);
        in.need("mob", mob);
        in.need("arrow", arrow);
        in.need("snipe", snipe);
        in.need("speed_cap", speed_cap);
        in.need("enchants_without_effect", enchants_without_effect);
        in.need("deployables_without_use", deployables_without_use);
        in.need("debuffs", debuffs);
        in.need("adaptive_blade", adaptive_blade);
        in.need("debuff_order", debuff_order);
    }
};
