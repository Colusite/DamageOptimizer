// One question from the page and its answer.
#pragma once

#include "time_saves.hpp"
#include "tries.hpp"

// A piece or pet picked by hand. Old settings only know the item, not which one of it.
struct AskedPiece {
    // What the player changed on it, and into which item. It counts as if the profile had it like that.
    struct Changes : AskedExtras {
        std::optional<std::string> item;
        std::optional<int> tier, boost_pct; // of a floor drop
        void read(const Fields& in);
    };
    // The same for the pet that has the key `from` on the profile
    struct PetChanges {
        std::string from;
        std::optional<std::string> pet, item;
        std::optional<Rarity> rarity;
        void read(const Fields& in);
    };

    std::optional<Slot> slot;               // none for the pet
    std::vector<Boss> bosses;
    std::string key, id;
    std::optional<Changes> changes;
    std::optional<PetChanges> pet_changes;

    void read(const Fields& in);
};

struct AskedStone {
    std::vector<Boss> bosses;
    std::string power;
    void read(const Fields& in) {
        in.take("bosses", bosses);
        in.need("power", power);
    }
};

struct AskedTuning {
    std::vector<Boss> bosses;
    TypedTuning points;
    void read(const Fields& in) {
        in.take("bosses", bosses);
        in.need("points", points);
    }
};

// Typed in by the player. What is missing comes from the profile or the rules.
struct AskedMagicalPower {
    std::optional<double> in_dungeon, outside;
    void read(const Fields& in) {
        in.take("in_dungeon", in_dungeon);
        in.take("outside", outside);
    }
};
struct AskedLimits {
    std::optional<double> replaced_coins, at_once_coins, soon_coins, soon_gain_pct;
    void read(const Fields& in) {
        in.take("replaced_coins", replaced_coins);
        in.take("at_once_coins", at_once_coins);
        in.take("soon_coins", soon_coins);
        in.take("soon_gain_pct", soon_gain_pct);
    }
};

struct Request {
    Json profile;
    std::string uuid;
    double now_ms = 0.0;
    Class of{};
    Options options;
    std::optional<double> budget_coins;
    bool is_max_only = false, shows_locked = true, buys_upgraded = false;
    bool has_usual_chestplate = false;              // Archer and Berserker wear it whatever the damage
    bool has_everything = false;                    // the maxed players: whatever the list would have is on them already
    std::optional<int> least_tier, least_boost_pct; // of floor drops that are priced by quality, the best ones without them
    std::vector<std::string> have, never, applied;  // keys of upgrades
    std::vector<std::string> loaded;                // the ones on the page already, when it asks for more
    AskedLimits limits;
    std::vector<AskedPiece> forced;
    AskedMagicalPower magical_power;
    std::vector<AskedStone> power_stones;
    std::vector<AskedTuning> tuning;
    std::vector<std::vector<AskedPiece>> sets;      // two sets to compare
    std::vector<AskedTry> tries;                    // upgrades the player thought of

    void read(const Fields& in);
};

// Gets what is known already while the list is worked out: first { answer } with everything but the list, then
// { steps, orders } with what was on the page already, then { at, step, orders, done } for each new step.
using ShowPart = std::function<void(const Json& part)>;

// All of them throw a JobError when there is no answer
Json run(const Game& game, const Shop& shop, const Request& request, const ShowPart& show);
Json try_out(const Game& game, const Shop& shop, const Request& request);
Json compare(const Game& game, const Shop& shop, const Request& request);
Members members_of(const Game& game, const Shop& shop, const std::vector<Request>& party); // for the time saves, after the upgrades in `loaded`

Json usual_weights(const Game& game);
