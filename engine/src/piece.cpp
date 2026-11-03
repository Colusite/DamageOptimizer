// 1. The stats of the item itself, for floor drops those of their tier.
// 2. Diamond and Golden Necron Heads double that sum.
// 3. Dungeon items multiply it: Catacombs, stars, master stars and the secrets medallion add up to one multiplier.
//    Crit chance, attack speed, ability damage and ferocity leave out the Catacombs part.
// 4. Percentages from set bonuses are never multiplied.

#include "piece.hpp"

#include "helpers.hpp"

constexpr int    BLADE_LEVEL_LIMIT     = 50;

Piece new_piece(const Game& game, int item, int uid) {
    const Item& facts = game.item(item);
    Piece out;
    out.uid  = uid;
    out.item = item;
    out.gems.fill(NO_GEM);
    out.is_dungeon_item = facts.is_dungeon_item || !facts.dungeonise_cost.empty();
    for (int n = 0; n < count_of(facts.gem_slots); n++) { if (facts.gem_slots[n].cost.empty()) out.open_slots |= 1 << n; }
    return out;
}

Rarity Piece::rarity(const Game& game) const {
    Rarity base = game.item(item).rarity;
    return is_recombobulated ? raised(base) : base;
}

// ─── Dungeon scaling ─────────────────────────────────────────────────────────

double catacombs_pct(const Game& game, int level) {
    if (game.catacombs_pct.empty()) return 0.0;
    return game.catacombs_pct[std::min(level, count_of(game.catacombs_pct) - 1)];
}

Scale scale_of(const Game& game, const Wearer& who, const Piece& piece) {
    if (!piece.is_dungeon_item) return { 1.0, 1.0 };
    const ItemScaling& by = game.scaling;
    int master_stars = who.has_master_stars ? piece.master_stars : 0;
    double stars_pct = by.star_pct * by.stars_assumed + by.master_star_pct * master_stars + by.secret_digit_pct * who.secret_digits;
    return { 1.0 + (catacombs_pct(game, who.catacombs) + stars_pct) / 100.0, 1.0 + stars_pct / 100.0 };
}

void scale_flats(Flats& raw, Scale by) {
    for (int n = 0; n < FLAT_COUNT; n++) {
        Stat stat = static_cast<Stat>(n);
        bool is_star_scaled =
            stat == Stat::CritChanceFlat || stat == Stat::AttackSpeedFlat || stat == Stat::AbilityDamageFlat || stat == Stat::FerocityFlat;
        raw[stat] *= is_star_scaled ? by.stars_only : by.full;
    }
}

// ─── Stats ───────────────────────────────────────────────────────────────────

Stats piece_stats(const Game& game, const Wearer& who, const Piece& piece) {
    const Item& item = game.item(piece.item);
    int blade_levels = std::min(who.catacombs, BLADE_LEVEL_LIMIT);
    Stats out;
    Flats raw;

    bool is_tiered = piece.tier >= 1 && piece.tier <= count_of(item.tiered_stats);
    raw.add_times(is_tiered ? item.tiered_stats[piece.tier - 1] : item.stats, 1.0 + piece.boost_pct / 100.0);
    if (item.per_catacombs_level) raw.add_times(*item.per_catacombs_level, blade_levels);

    if (item.is_doubled) { for (double& value : raw.values) value *= game.double_stat_mult; }
    scale_flats(raw, scale_of(game, who, piece));
    out.add_all(raw);

    const ArmourSet* set = item.armour_set ? set_for_class(game, *item.armour_set, who.of) : nullptr;
    if (set) out.add_all(set->per_piece);
    for (const auto& [wearer, stats] : item.equipment_effects) { if (wearer == who.of) out.add_all(stats); }
    return out;
}
