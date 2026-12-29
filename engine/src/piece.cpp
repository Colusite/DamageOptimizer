// 1. Base stats, reforge, gems, potato books, The Art of War and flat enchant stats are added up.
// 2. Diamond and Golden Necron Heads double that sum.
// 3. Dungeon items multiply it: Catacombs, stars, master stars and the secrets medallion add up to one multiplier.
//    Crit chance, attack speed, ability damage and ferocity leave out the Catacombs part.
// 4. Percentages from enchants, reforges and set bonuses are never multiplied.

#include "piece.hpp"

#include "helpers.hpp"

#include <cmath>

constexpr int    BLADE_LEVEL_LIMIT     = 50;
constexpr double POTATO_BOOK_STAT_FLAT = 2.0; // damage and strength
constexpr double ART_OF_WAR_STRENGTH   = 5.0;

Piece new_piece(const Game& game, int item, int uid) {
    const Item& facts = game.item(item);
    Piece out;
    out.uid  = uid;
    out.item = item;
    out.gems.fill(NO_GEM);
    out.coin_digits = facts.helmet.digits_when_new;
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
    double stars_pct = by.star_pct * piece.stars + by.master_star_pct * master_stars + by.secret_digit_pct * who.secret_digits;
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

// The flat stats go to `raw`, percentages straight to `out`
static void add_reforge(const Game& game, const Wearer& who, const Piece& piece, int blade_levels, Flats& raw, Stats& out) {
    if (piece.reforge >= count_of(game.reforges)) return;
    const Reforge& reforge = game.reforges[piece.reforge];
    Rarity rarity = game.item(piece.item).is_doubled ? game.double_reforge_rarity : piece.rarity(game);
    if (const std::optional<Flats>& stats = reforge.stats[index_of(rarity)]) raw.add_times(*stats, 1.0);
    if (reforge.per_catacombs_level) raw.add_times(*reforge.per_catacombs_level, blade_levels);
    if (reforge.has_dragon_perk) raw[Stat::AttackSpeedFlat] += who.dragon_reforge_attack_speed;
    if (reforge.bonus) out.add_all(*reforge.bonus);
}

double vitality_bonus(const Enchant& enchant, int level, double used) {
    double pct = 0.0;
    for (const auto& [stat, value] : enchant.levels[level - 1]) { if (stat == Stat::VitalityUsedPct) pct += value; }
    const double all = used * pct / 100.0;
    return enchant.from_vitality && enchant.from_vitality->most ? std::min(all, *enchant.from_vitality->most) : all;
}

static void add_enchants(const Game& game, const Wearer& who, MobMask mobs, const Piece& piece, Flats& raw, Stats& out) {
    for (int n = 0; n < count_of(game.enchants); n++) {
        const Enchant& enchant = game.enchants[n];
        int level = piece.enchants[n];
        if (level == 0 || level > count_of(enchant.levels)) continue;
        if (enchant.mobs != 0 && (enchant.mobs & mobs) == 0) continue;
        if (who.is_high_crit && contains(is_melee(game.item(piece.item).kind) ? game.high_crit.without_effect_on_sword : game.high_crit.without_effect_on_bow, n)) continue;
        // Not a stat of the piece, so the dungeon does not multiply it
        if (enchant.from_vitality) {
            if (enchant.from_vitality->stat) out.add(*enchant.from_vitality->stat, vitality_bonus(enchant, level, who.vitality_used[n]));
            continue;
        }
        for (const auto& [stat, value] : enchant.levels[level - 1]) {
            if (index_of(stat) < FLAT_COUNT) raw[stat] += value;
            else if (stat == Stat::StrengthPerMaxedCollection) raw[Stat::StrengthFlat] += value * who.collections;
            else out.add(stat, who.is_high_crit && n == game.high_crit.snipe_enchant ? value * who.snipe_steps : value);
        }
    }
}

Quality best_quality(const Game& game, int item) {
    int tiers = count_of(game.item(item).tiered_stats);
    return tiers == 0 ? Quality() : Quality{ tiers, whole(game.rules.floor_drops.best_boost_pct) };
}
Quality usual_quality(const Game& game, int item) {
    const FloorDrops& rules = game.rules.floor_drops;
    Quality best = best_quality(game, item);
    return best.tier == 0 || game.item(item).is_priced_by_quality ? best : Quality{ std::min(best.tier, rules.usual_tier), whole(rules.usual_boost_pct) };
}
Quality picked_quality(const Game& game, int item, std::optional<int> tier, std::optional<int> boost_pct) {
    const Quality usual = usual_quality(game, item), best = best_quality(game, item);
    return { std::clamp(tier.value_or(usual.tier), std::min(1, best.tier), best.tier), std::clamp(boost_pct.value_or(usual.boost_pct), 0, best.boost_pct) };
}
bool is_weak_drop(const Game& game, const Piece& piece) { return piece.tier > 0 && piece.boost_pct < whole(game.rules.floor_drops.best_boost_pct); }

// The game rounds each boosted stat before anything else is added
Flats base_stats(const Item& item, int tier, int boost_pct) {
    bool is_tiered = tier >= 1 && tier <= count_of(item.tiered_stats);
    Flats out = is_tiered ? item.tiered_stats[tier - 1] : item.stats;
    if (boost_pct > 0) { for (double& value : out.values) value = std::round(value * (1.0 + boost_pct / 100.0)); }
    return out;
}

Stats piece_stats(const Game& game, const Wearer& who, MobMask mobs, const Piece& piece) {
    const Item& item = game.item(piece.item);
    int blade_levels = std::min(who.catacombs, BLADE_LEVEL_LIMIT);
    Stats out;
    Flats raw = base_stats(item, piece.tier, piece.boost_pct);
    if (item.per_catacombs_level) raw.add_times(*item.per_catacombs_level, blade_levels);
    add_reforge(game, who, piece, blade_levels, raw, out);
    int gem_rarity = index_of(rarity_for_gems(piece.rarity(game)));
    for (int gem : piece.gems) { if (gem < count_of(game.gems)) raw[game.gems[gem].stat] += game.gems[gem].by_rarity[gem_rarity]; }
    if (is_weapon(item.kind)) {
        raw[Stat::DamageFlat]   += POTATO_BOOK_STAT_FLAT * piece.potato_books;
        raw[Stat::StrengthFlat] += POTATO_BOOK_STAT_FLAT * piece.potato_books + (piece.has_art_of_war ? ART_OF_WAR_STRENGTH : 0.0);
    }
    add_enchants(game, who, mobs, piece, raw, out);

    if (item.is_doubled) { for (double& value : raw.values) value *= game.double_stat_mult; }
    scale_flats(raw, scale_of(game, who, piece));
    out.add_all(raw);

    const ArmourSet* set = item.armour_set ? set_for_class(game, *item.armour_set, who.of) : nullptr;
    if (set) out.add_all(set->per_piece);
    for (const auto& [wearer, stats] : item.equipment_effects) { if (wearer == who.of) out.add_all(stats); }
    return out;
}

double potato_book_stats(const Game& game, const Wearer& who, const Piece& piece) {
    return POTATO_BOOK_STAT_FLAT * piece.potato_books * scale_of(game, who, piece).full;
}
