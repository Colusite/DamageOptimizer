#include "player.hpp"

#include "damage.hpp"
#include "helpers.hpp"

#include <cmath>

void Options::read(const Fields& in) {
    in.need("set", set);
    in.need("is_master", is_master);
    in.need("is_solo", is_solo);
    in.need("wants_withers", wants_withers);
    in.need("wants_dragons", wants_dragons);
    in.need("has_separate_withers", has_separate_withers);
    in.need("power", power);
    in.need("wisdom", wisdom);
    in.need("time", time);
    in.need("stone", stone);
    in.need("has_last_breath", has_last_breath);
    in.need("lethality_stacks", lethality_stacks);
    in.need("has_ice_spray", has_ice_spray);
    in.need("has_poison", has_poison);
    in.take("nearby", nearby);
    in.take("speed_cap", speed_cap);
    in.need("uses_cloak", uses_cloak);
    in.take("counts_first_hits", counts_first_hits);
    in.need("has_clear_boots", has_clear_boots);
}

// ─── Accessories ─────────────────────────────────────────────────────────────

Accessory new_accessory(const Game& game, int item) {
    Accessory out;
    out.item        = item;
    out.base_rarity = game.item(item).rarity;
    out.digits      = game.item(item).accessory.digits_when_new;
    return out;
}

bool Accessory::is_enrichable(const Game& game) const { return rarity() >= game.tuning.enriched_from_rarity && !is_special(rarity()); }

// Outside dungeons only a few accessories count twice
double Accessory::power(const Game& game, bool is_in_dungeon) const {
    const Item& facts = game.item(item);
    bool is_doubled = (is_in_dungeon && facts.is_dungeon_item) || facts.accessory.has_double_power;
    auto found = game.accessory_power.by_rarity.find(rarity());
    double own = found == game.accessory_power.by_rarity.end() ? 0.0 : found->second;
    return own * (is_doubled ? game.accessory_power.dungeon_mult : 1.0) + extra_power;
}

bool Account::has_accessory(int item) const {
    for (const Accessory& own : bag) { if (own.item == item) return true; }
    return false;
}

MagicalPower Account::magical_power(const Game& game) const {
    MagicalPower out;
    for (const Accessory& own : bag) { out.in_dungeon += own.power(game, true); out.outside += own.power(game, false); }
    return out;
}
