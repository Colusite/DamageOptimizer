// The clear set is ranked against a plain mob without defence or magic resistance. Those two lower every setup by the
// same share, so they would not change the order of the upgrades.
// 1. Work the same setup out again for the types of the mob, because Smite and some shards only count against a few.
// 2. Damage = cast x defence x (1 - magic resistance).

#include "clear_mobs.hpp"

#include "helpers.hpp"

static double damage_to(const Context& ctx, const Setup& setup, const ClearMob& mob) {
    Target target = ctx.targets[0];
    target.mobs          = mask_of_mobs(mob.mob_types);
    target.titan_defence = mob.defence;
    target.melee_mult    = defence_mult(mob.defence) * (1.0 - mob.magic_resistance_pct / 100.0);
    Context against(ctx.game, ctx.player, ctx.options, { target });

    Setup same(against, setup.account);
    for (Slot slot : ALL_SLOTS) same.set_piece(against, only(0), slot, setup.loadouts[0].piece(slot));
    same.set_pet(against, only(0), setup.loadouts[0].pet);
    same.set_power(only(0), setup.loadouts[0].power);
    same.tuning = setup.tuning;
    return same.outcome(against).targets[0].dps;
}

std::vector<MobDamage> slowest_mobs(const Context& ctx, const Setup& setup) {
    std::vector<MobDamage> out;
    if (!ctx.is_impact() || ctx.targets.empty()) return out;
    for (const ClearMob& mob : ctx.game.clear_mobs)
        out.push_back({ &mob, ctx.options.is_master ? mob.health.master : mob.health.normal, damage_to(ctx, setup, mob) });
    // Compared without dividing, so a setup that does no damage is fine too
    std::ranges::stable_sort(out, [](const MobDamage& a, const MobDamage& b) { return a.health * b.damage > b.health * a.damage; });
    return out;
}
