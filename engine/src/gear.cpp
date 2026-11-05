#include "gear.hpp"

#include "helpers.hpp"

// ═══ Places ══════════════════════════════════════════════════════════════════

struct GroupMasks { LoadoutMask withers = 0, dragons = 0; };

// The clear set counts as withers here
static GroupMasks group_masks(const Context& ctx) {
    GroupMasks out;
    for (int n = 0; n < ctx.loadout_count(); n++) (ctx.loadouts[n].group == BossGroup::Dragons ? out.dragons : out.withers) |= only(n);
    return out;
}

LoadoutMask mask_of_bosses(const Context& ctx, const std::vector<Boss>& bosses) {
    if (bosses.empty()) return ctx.all_loadouts();
    LoadoutMask mask = 0;
    for (int n = 0; n < ctx.loadout_count(); n++) {
        for (int t : ctx.targets_of(n)) { if (contains(bosses, ctx.targets[t].boss)) mask |= only(n); }
    }
    return mask;
}

// Only the Mage changes gear between bosses
std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced) {
    auto [withers, dragons] = group_masks(ctx);
    bool is_mage = ctx.player.of == Class::Mage;
    std::vector<Place> out;
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2 && !can_swap(ctx)) continue;
        std::vector<LoadoutMask> masks;
        if (!is_mage || slot == Slot::Ragnarock) masks = { ctx.all_loadouts() };
        else if (ctx.options.has_separate_withers && is_weapon(slot)) { for (int n = 0; n < ctx.loadout_count(); n++) masks.push_back(only(n)); }
        else masks = { withers, dragons };

        for (const Forced& own : forced) {
            if (own.slot != slot) continue;
            LoadoutMask taken = mask_of_bosses(ctx, own.bosses);
            for (LoadoutMask& mask : masks) mask &= static_cast<LoadoutMask>(~taken);
            if (taken != 0) out.push_back({ slot, taken, true });
        }
        for (LoadoutMask mask : masks) { if (mask != 0) out.push_back({ slot, mask, false }); }
    }
    return out;
}

// ═══ What may go where ═══════════════════════════════════════════════════════

bool can_swap(const Context& ctx) { return ctx.player.of == Class::Mage && ctx.options.set == GearSet::Boss; }

bool is_allowed(const Context& ctx, Slot slot, int item, bool has_boss_boots, bool has_free_chest) {
    const Item& facts = ctx.game.item(item);
    const GearRules& rules = ctx.game.rules.gear;
    bool is_boss = ctx.options.set == GearSet::Boss;
    if (ctx.player.of == Class::Mage) {
        if (std::ranges::any_of(rules.never_for_mage, [&](const std::string& start) { return facts.id.starts_with(start); })) return false;
        if (contains(is_boss ? rules.never_for_mage_boss : rules.never_in_mage_clear, facts.id)) return false;
    }
    switch (slot) {
        case Slot::Weapon:
        case Slot::Weapon2:
            if (ctx.player.of != Class::Mage) return facts.kind == ItemKind::Bow;
            return is_melee(facts.kind) && (ctx.options.set == GearSet::Boss || facts.weapon.takes_scrolls);
        case Slot::Ragnarock: return facts.id == ctx.game.ragnarock.id && !ctx.is_impact();
        case Slot::Chestplate: {
            const ClassItem& rule = rules.skeleton_master_chestplate;
            bool is_needed = !has_free_chest && is_boss && contains(rule.classes, ctx.player.of) && ctx.player.catacombs >= rule.from_catacombs;
            return facts.kind == ItemKind::Chestplate && (!is_needed || facts.id == rule.id);
        }
        case Slot::Boots: {
            const BossBoots& rule = rules.boss_boots;
            bool is_limited = has_boss_boots && is_boss && contains(rule.classes, ctx.player.of);
            return facts.kind == ItemKind::Boots && (!is_limited || contains(rule.allowed, facts.id));
        }
        case Slot::Helmet:
        case Slot::Leggings:
        case Slot::Necklace:
        case Slot::Cloak:
        case Slot::Belt:
        case Slot::Gloves:    return worn_slot(facts.kind) == slot;
    }
    return false;
}

// Hidden levels count as high enough
static bool has_level(const std::optional<std::map<std::string, int>>& levels, const Need& need) {
    if (!levels) return true;
    auto own = levels->find(need.id);
    return (own == levels->end() ? 0 : own->second) >= need.level;
}

bool is_usable(const Game& game, const Levels& levels, int item) {
    return std::ranges::all_of(game.item(item).needs, [&](const Need& need) {
        switch (need.of) {
            case Need::Of::Catacombs: return levels.catacombs >= need.level;
            case Need::Of::Skill:     return has_level(levels.skills, need);
            case Need::Of::Slayer:    return has_level(levels.slayers, need);
        }
        return false;
    });
}

static bool has_piece(const Game& game, const std::vector<OwnedPiece>& pieces, const std::string& id) {
    return std::ranges::any_of(pieces, [&](const OwnedPiece& own) { return game.item(own.piece.item).id == id; });
}

Owned::Owned(const Context& ctx, const std::vector<OwnedPiece>& pieces, const Levels& levels, bool has_free_chest) {
    const GearRules& rules = ctx.game.rules.gear;
    bool has_boss_boots = has_piece(ctx.game, pieces, rules.boss_boots.needs);
    // Without that chestplate any other one is better than none
    bool is_any_chest = has_free_chest || !has_piece(ctx.game, pieces, rules.skeleton_master_chestplate.id);
    for (Slot slot : ALL_SLOTS) {
        for (const OwnedPiece& own : pieces) {
            if (!is_allowed(ctx, slot, own.piece.item, has_boss_boots, is_any_chest) || !is_usable(ctx.game, levels, own.piece.item)) continue;
            by_slot[index_of(slot)].push_back(own.piece);
        }
    }
}

const Piece* Owned::piece_with_uid(Slot slot, int uid) const {
    for (const Piece& own : of(slot)) { if (own.uid == uid) return &own; }
    return nullptr;
}

bool Owned::has_item(const Game& game, const std::string& id) const {
    return std::ranges::any_of(by_slot, [&](const std::vector<Piece>& list) {
        return std::ranges::any_of(list, [&](const Piece& own) { return game.item(own.item).id == id; });
    });
}
