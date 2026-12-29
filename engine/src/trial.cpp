#include "trial.hpp"

#include "helpers.hpp"

static int weapon_count(const Loadout& loadout) { return loadout.piece(Slot::Weapon).has_value() + loadout.piece(Slot::Weapon2).has_value(); }

void Trial::begin(const Setup& from) {
    origin = from;
    origin.forget_changes();
    setup = origin;
    sums.clear();
    replaced = 0;
    if (ctx.is_high_crit()) return; // both sets and the debuffs make one number
    for (int n = 0; n < count_of(origin.loadouts); n++) {
        Sums own;
        own.up_to[0] = origin.bare_stats(ctx, n);
        for (int s = 0; s < WORN_COUNT; s++) {
            own.up_to[s + 1] = own.up_to[s];
            origin.add_worn(n, s, own.up_to[s + 1]);
        }
        own.common = origin.common_stats(ctx, n, own.up_to[WORN_COUNT]);
        sums.push_back(own);
        starts[n + 1] = starts[n] + weapon_count(origin.loadouts[n]) * ctx.loadouts[n].target_count;
        fill(n, own.common);
    }
    fighters.count = starts[count_of(origin.loadouts)];
    for (int group = 0; group < count_of(origin.tuning); group++) work_out(group, first_logs);
    first_tuning   = setup.tuning;
    first_fighters = fighters;
    setup.tuning   = origin.tuning;
}

void Trial::restart() {
    setup.take_back(origin);
    for (int n = 0; n < count_of(origin.loadouts) && replaced != 0; n++) {
        if (has_bit(replaced, n)) std::copy(first_fighters.list.begin() + starts[n], first_fighters.list.begin() + starts[n + 1], fighters.list.begin() + starts[n]);
    }
    replaced = 0;
}

double Trial::score() {
    if (ctx.is_high_crit()) return setup.score_quickly(ctx).log_score;
    const LoadoutMask touched = setup.touched;
    // The places in the list only fit when every loadout still has as many weapons
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        if (has_bit(touched, n) && weapon_count(setup.loadouts[n]) != weapon_count(origin.loadouts[n])) return setup.score_quickly(ctx).log_score;
    }

    int last = -1;
    Setup::Common common;
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        if (!has_bit(touched, n)) continue;
        // Withers often wear the same, only with other weapons
        if (last < 0 || setup.outfits[last] != setup.outfits[n]) common = common_of(n);
        fill(n, common);
        last = n;
    }
    replaced |= touched;

    std::array<double, MAX_TARGETS> logs = first_logs;
    for (int group = 0; group < count_of(setup.tuning); group++) {
        bool is_same = setup.tuning[group] == origin.tuning[group];
        for (int n = 0; n < count_of(setup.loadouts); n++) is_same &= ctx.loadouts[n].tuning_group != group || !has_bit(touched, n);
        if (is_same) setup.tuning[group] = first_tuning[group];
        else work_out(group, logs);
    }
    double sum = 0.0;
    for (int t = 0; t < ctx.target_count(); t++) sum += logs[t];
    return sum;
}

// Everything but the weapons, from the first worn slot that is different
Setup::Common Trial::common_of(int loadout) const {
    const bool has_other_power = setup.loadouts[loadout].power != origin.loadouts[loadout].power;
    if (setup.has_other_account || has_other_power) return setup.common_stats(ctx, loadout, setup.worn_stats(ctx, loadout));
    const SlotMask touched = setup.touched_slots;
    int first = 0;
    while (first < WORN_COUNT && !has_bit(touched, index_of(WORN_SLOTS[first]))) first++;
    if (first == WORN_COUNT && !setup.has_other_pet && !has_bit(touched, index_of(Slot::Ragnarock))) return sums[loadout].common;
    Stats stats = sums[loadout].up_to[first];
    for (int s = first; s < WORN_COUNT; s++) setup.add_worn(loadout, s, stats);
    return setup.common_stats(ctx, loadout, stats);
}

void Trial::fill(int loadout, const Setup::Common& common) {
    Placed* next = fighters.list.data() + starts[loadout];
    setup.place_fighters(ctx, loadout, common, next);
}

// The tuning of a group and the damage to the bosses behind it
void Trial::work_out(int group, std::array<double, MAX_TARGETS>& logs) {
    setup.tuning[group] = tune_like(ctx, fighters, group, setup.tuning_points(), setup.tuning[group]);
    const Tuned tuned = setup.tuning[group].stats(ctx.game);
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        if (ctx.loadouts[n].tuning_group != group) continue;
        if (starts[n] == starts[n + 1]) { for (int t : ctx.targets_of(n)) logs[t] = weighted_log(ctx, t, 0.0); }
        const int targets = ctx.loadouts[n].target_count;
        for (int at = starts[n]; at < starts[n + 1]; at++) {
            const Placed& one = fighters.list[at];
            if (one.is_second && starts[n + 1] - starts[n] > targets) continue; // counted together with the first weapon
            TargetResult result;
            add_weapon(result, one, one.fighter.damage(tuned));
            if (!one.is_second && at + targets < starts[n + 1]) {
                const Placed& other = fighters.list[at + targets];
                add_weapon(result, other, other.fighter.damage(tuned));
            }
            logs[one.target] = weighted_log(ctx, one.target, result.dps);
        }
    }
}
