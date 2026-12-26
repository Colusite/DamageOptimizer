#include "needs.hpp"

std::vector<Needing> needs_of(const Game& game, const Setup& setup, const Owned& owned, const Upgrade& upgrade) {
    std::vector<Needing> parts;
    auto itself = [&](const std::vector<Need>& needs) { parts.push_back({ "", needs }); };
    // Only what isn't on it yet
    auto piece = [&](Slot slot, const Piece& p) {
        const Piece* own = owned.piece_with_uid(slot, p.uid);
        if (!own) {
            itself(game.item(p.item).needs);
            own = owned.too_high_with_uid(slot, p.uid);
            // Drops that aren't owned yet also need the level for their floor
            if (!own && p.tier > 0) itself({ { Need::Of::Catacombs, "", game.rules.floor_drops.catacombs_level_by_tier[p.tier - 1] } });
        }
        if (p.reforge != NO_REFORGE && (!own || own->reforge != p.reforge)) parts.push_back({ game.reforges[p.reforge].name, game.reforges[p.reforge].needs });
        for (int n = 0; n < count_of(game.enchants); n++) {
            if (p.enchants[n] > (own ? own->enchants[n] : 0)) parts.push_back({ game.enchants[n].name, game.enchants[n].needs });
        }
    };
    match(
        upgrade, [&](const buy::Enchant& u) { if (u.level > 0) itself(game.enchants[u.enchant].needs); },
        [&](const buy::Reforge& u) { itself(game.reforges[u.reforge].needs); },
        [&](const buy::Craft& u) { itself(game.item(game.crafts[u.craft].into).needs); },
        [&](const buy::NewPiece& u) { piece(u.slot, u.piece); },
        [&](const buy::SecondWeapon& u) { piece(Slot::Weapon2, u.piece); },
        [&](const buy::NewArmour& u) {
            for (int n = 0; n < count_of(u.pieces); n++) { if (u.pieces[n]) piece(ARMOUR_SLOTS[n], *u.pieces[n]); }
        },
        [&](const buy::NewAccessory& u) { itself(game.item(u.item).needs); },
        [&](const buy::RecombobulateAccessory& u) { itself(game.item(u.item).needs); },
        [&](const buy::EnrichAccessory& u) { itself(game.item(u.item).needs); }, [&](const buy::Shard& u) { itself(game.shards[u.shard].needs); },
        [&](const buy::Power& u) { if (!is_known(*setup.account, u.power)) itself(game.powers[u.power].needs); },
        [&](const buy::Perk& u) { itself(game.perks[u.perk].needs); },
        [&](const buy::AbilityItem& u) { itself(game.ability_items[u.index].needs); },
        [&](const buy::JalapenoBook& u) { itself(game.ability_items[u.on].needs); }, [](const auto&) {}
    );
    return parts;
}

bool meets_all(const Levels& levels, const std::vector<Needing>& parts) {
    return std::ranges::all_of(parts, [&](const Needing& part) {
        return std::ranges::all_of(part.needs, [&](const Need& need) { return meets(levels, need); });
    });
}

std::vector<MissingLevel> missing_levels(const Levels& levels, const std::vector<Needing>& parts) {
    std::vector<MissingLevel> missing;
    for (const auto& [what, needs] : parts) {
        for (const Need& need : needs) {
            if (meets(levels, need)) continue;
            auto known = std::ranges::find_if(missing, [&](const MissingLevel& one) { return one.need.of == need.of && one.need.id == need.id; });
            if (known == missing.end())              missing.push_back({ need, what });
            else if (known->need.level < need.level) *known = { need, what };
        }
    }
    return missing;
}

Json levels_json(const std::vector<MissingLevel>& missing) {
    Json out = Json::List();
    for (const auto& [need, what] : missing)
        out.push(json_of({ { "kind", need.of }, { "id", need.id }, { "level", need.level }, { "what", what.empty() ? Json() : Json(what) } }));
    return out;
}
