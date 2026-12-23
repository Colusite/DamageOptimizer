#include "setup.hpp"

#include "helpers.hpp"

#include <cmath>

constexpr double NO_DAMAGE_LOG = -100.0; // for a boss that takes nothing, so going from nothing to something still counts

// ═══ Context ═════════════════════════════════════════════════════════════════

Context::Context(const Game& game, Player player, Options options) : Context(game, player, options, make_targets(game, player.of, options)) {}

Context::Context(const Game& game, Player player, Options options, std::vector<Target> targets)
    : game(game), player(std::move(player)), options(std::move(options)), targets(std::move(targets)) {
    bool is_mage = this->player.of == Class::Mage;
    bool is_split = this->options.has_separate_withers && is_mage && this->options.set == GearSet::Boss;
    for (int n = 0; n < target_count(); n++) {
        const Target& target = this->targets[n];
        bool is_new = loadouts.empty() || loadouts.back().group != target.group || (is_split && target.group == BossGroup::Withers);
        if (!is_new) { loadouts.back().target_count++; continue; }
        // Only the Mage can change armour between withers and dragons, the others wear one set for the whole fight
        bool has_own_tuning = target.group == BossGroup::Dragons && is_mage && this->targets[0].group != BossGroup::Dragons;
        loadouts.push_back({ n, 1, has_own_tuning ? 1 : 0, target.group, target.mobs });
        tuning_groups = std::max(tuning_groups, loadouts.back().tuning_group + 1);
    }
}

double Context::speed_cap() const {
    const SpeedCaps& caps = game.speed.cap;
    if (options.speed_cap) return *options.speed_cap;
    if (options.set == GearSet::Clear) return caps.clear;
    return player.of == Class::Mage ? caps.boss_mage : caps.boss;
}

int Context::loadout_of(int target) const {
    for (int n = 0; n < loadout_count(); n++) { if (target < loadouts[n].first_target + loadouts[n].target_count) return n; }
    return 0;
}

// ═══ Setup ═══════════════════════════════════════════════════════════════════

Setup::Setup(const Context& ctx, std::shared_ptr<const Account> account)
    : loadouts(ctx.loadouts.size()), account(std::move(account)), tuning(ctx.tuning_groups),
      wearer(make_wearer(ctx.game, ctx.player, ctx.options, *this->account)) {
    refresh_account(ctx);
}

void Setup::set_piece(const Context& ctx, LoadoutMask where, Slot slot, const std::optional<Piece>& piece) {
    for (int n = 0; n < count_of(loadouts); n++) {
        if (!has_bit(where, n)) continue;
        loadouts[n].pieces[index_of(slot)] = piece;
        loadouts[n].stats[index_of(slot)]  = piece ? piece_stats(ctx.game, wearer, ctx.loadouts[n].mobs, *piece) : Stats();
    }
}

void Setup::set_pet(const Context& ctx, LoadoutMask where, const std::optional<PetChoice>& pet) {
    for (int n = 0; n < count_of(loadouts); n++) {
        if (!has_bit(where, n)) continue;
        Loadout& loadout = loadouts[n];
        loadout.pet = pet;
        loadout.pet_stats = pet ? pet_stats(ctx.game, ctx.player, *account, *pet, ctx.loadouts[n].mobs, ctx.is_bow_class()) : PetStats();
        loadout.picked_pet_strength.reset();
        if (pet && ctx.picks.has_pet(n)) loadout.picked_pet_strength = pet_strength(ctx, *pet);
    }
}

double Setup::pet_strength(const Context& ctx, const PetChoice& pet) const {
    return pet_stats(ctx.game, ctx.player, *account, pet, 0, false).flats[Stat::StrengthFlat];
}

void Setup::set_account(const Context& ctx, std::shared_ptr<const Account> next) {
    account = std::move(next);
    refresh_account(ctx);
}

void Setup::refresh_account(const Context& ctx) {
    bases.clear();
    for (const LoadoutPlan& plan : ctx.loadouts) bases.push_back(base_stats(ctx.game, ctx.player, ctx.options, *account, plan.group, plan.mobs));
    best_pet_strength = 0.0;
    for (const PetChoice& pet : account->pets) best_pet_strength = std::max(best_pet_strength, pet_strength(ctx, pet));
    Wearer before = wearer;
    wearer = make_wearer(ctx.game, ctx.player, ctx.options, *account);
    for (int n = 0; n < count_of(loadouts); n++) {
        std::optional<PetChoice> pet = loadouts[n].pet;
        set_pet(ctx, only(n), pet);
        if (wearer == before) continue;
        for (Slot slot : ALL_SLOTS) {
            std::optional<Piece> piece = loadouts[n].piece(slot);
            set_piece(ctx, only(n), slot, piece);
        }
    }
}

// ─── Adding everything up ────────────────────────────────────────────────────

Setup::Common Setup::common_stats(const Context& ctx, int n) const {
    const Game& game = ctx.game;
    const Loadout& loadout = loadouts[n];
    Common out = { bases[n].stats, bases[n].strength_mult, 1.0, 1.0, 1.0, 0.0, {} };
    for (Slot slot : WORN_SLOTS) { if (loadout.piece(slot)) out.stats.add_all(loadout.stats[index_of(slot)]); }

    std::array<std::optional<int>, 4> sets;
    for (int s = 0; s < 4; s++) { if (const std::optional<Piece>& worn = loadout.piece(ARMOUR_SLOTS[s])) sets[s] = game.item(worn->item).armour_set; }
    add_set_bonuses(game, ctx.player.of, sets, out.stats);
    auto with_stacks = std::ranges::count_if(sets, [&](const std::optional<int>& set) { return set && game.armour_sets[*set].two_pieces.at(Stat::DominusPct) > 0.0; });
    if (with_stacks >= 2) out.seconds_per_stack = game.dominus.seconds_per_stack[with_stacks - 2];
    out.stats.add_all(loadout.pet_stats.stats);

    if (const std::optional<Piece>& axe = loadout.piece(Slot::Ragnarock)) {
        const Stats& own = loadout.stats[index_of(Slot::Ragnarock)];
        double pet    = loadout.picked_pet_strength.value_or(best_pet_strength);
        double copied = pet * own.at(Stat::PetCopyPct) / 100.0 * scale_of(game, wearer, *axe).full;
        out.stats.add(Stat::StrengthFlat, (own.at(Stat::StrengthFlat) + copied) * game.ragnarock.own_strength_mult);
    }
    if (const std::optional<Piece>& helmet = loadout.piece(Slot::Helmet)) {
        out.helmet = game.item(helmet->item).helmet;
        out.damage_mult += out.helmet.damage_mult_per_coin_digit * helmet->coin_digits;
    }
    const std::optional<Piece>& chest = loadout.piece(Slot::Chestplate);
    if (chest && chest->reforge < count_of(game.reforges)) {
        out.ability_mult  = game.reforges[chest->reforge].ability_mult;
        out.ferocity_mult = game.reforges[chest->reforge].ferocity_mult;
    }
    return out;
}

Stats Setup::weapon_stats(const Context& ctx, const Common& common, int n, Slot slot) const {
    const Loadout& loadout = loadouts[n];
    const Piece& weapon = *loadout.piece(slot);
    const Stats& own = loadout.stats[index_of(slot)];
    Stats out = common.stats;
    out.add_all(own);
    // Chimera
    if (double copy = own.at(Stat::PetCopyPct) / 100.0; copy > 0.0) {
        Flats copied = loadout.pet_stats.flats;
        for (double& value : copied.values) value *= copy;
        copied[Stat::FerocityFlat] = 0.0;
        scale_flats(copied, scale_of(ctx.game, wearer, weapon));
        out.add_all(copied);
    }
    if (loadout.pet_stats.doubles_potato_books) {
        double books = potato_book_stats(ctx.game, wearer, weapon);
        out.add(Stat::DamageFlat, books);
        out.add(Stat::StrengthFlat, books);
    }
    return out;
}

Fighter Setup::make_fighter(
    const Context& ctx, const Target& target, const Common& common, const Piece& weapon, const Stats& stats, double extra_speed_cap
) const {
    const Game& game = ctx.game;
    const Options& options = ctx.options;
    const WeaponEffect& effect = game.item(weapon.item).weapon;
    auto at = [&](Stat stat) { return stats.at(stat); };
    bool is_bow = !is_melee(game.item(weapon.item).kind);
    bool is_impact = ctx.is_impact();
    int level = ctx.player.class_level;
    Fighter out;

    // Blessings
    const Blessings& b = game.blessings;
    double strength_of_blessings = blessing_effect(b.effect.floor_mult, at(Stat::BlessingPerkPct), at(Stat::BlessingShardPct));
    double power_mult  = blessing_mult(options.power, b.power.pct_per_level, strength_of_blessings);
    double wisdom_mult = blessing_mult(options.wisdom, b.wisdom.pct_per_level, strength_of_blessings);
    double time_mult   = blessing_mult(options.time, b.time.pct_per_level, strength_of_blessings);
    double power_flat  = b.power.flat_per_level * options.power * strength_of_blessings;
    double wisdom_flat = b.wisdom.flat_per_level * options.wisdom * strength_of_blessings;
    double time_flat   = b.time.flat_per_level * options.time * strength_of_blessings;
    double stone_flat  = b.stone.damage_flat_per_level * options.stone * strength_of_blessings;

    // Stats
    double all_pct = at(Stat::CombatStatsPct) + at(Stat::LegionPct) * target.nearby;
    auto percent = [&](Stat stat) { return 1.0 + (at(stat) + all_pct) / 100.0; };
    out.strength = { at(Stat::StrengthFlat) + power_flat + time_flat,
                     percent(Stat::StrengthPct) * common.strength_mult * power_mult * time_mult };
    out.crit_damage  = { at(Stat::CritDamageFlat) + power_flat, percent(Stat::CritDamagePct) * power_mult };
    out.crit_chance  = { at(Stat::CritChanceFlat), percent(Stat::CritChancePct) * effect.crit_chance_mult };
    out.intelligence = { at(Stat::IntelligenceFlat) + wisdom_flat + time_flat, percent(Stat::IntelligencePct) * wisdom_mult * time_mult };
    out.attack_speed = { at(Stat::AttackSpeedFlat), percent(Stat::AttackSpeedPct) };
    out.ability_damage  = at(Stat::AbilityDamageFlat);
    out.sheet_speed     = at(Stat::SpeedFlat);
    out.speed_cap       = ctx.speed_cap() + extra_speed_cap;
    out.speed_mult      = common.helmet.speed_mult;
    out.dungeon_speed_share = game.speed.dungeon_share;

    // What every hit gets
    double titan_pct  = std::min(at(Stat::TitanPer100Pct) * target.titan_defence / 100.0, at(Stat::TitanCapPct));
    double shared_pct = at(Stat::DamagePct) + at(Stat::PerMobPct) * target.mobs_in_range;
    double hits_pct   = shared_pct + at(Stat::HitPct) + titan_pct + at(Stat::FirstHitsPct);
    if ((effect.hit_mult_mobs & target.mobs) != 0) out.hit_mult *= effect.hit_mult;

    // Arrows and ferocity
    if (is_bow) {
        hits_pct += at(Stat::ArrowPct);
        out.arrows = effect.arrows + at(Stat::ExtraArrowPct) / 100.0;
        switch (ctx.player.of) {
            case Class::Archer:
                out.hit_mult *= game.classes.archer.arrow_damage_pct.at(level, options.is_solo) / 100.0;
                out.arrows   += game.classes.archer.extra_arrow_pct.at(level, options.is_solo) / 100.0;
                break;
            case Class::Berserker: {
                double melee_pct = game.classes.berserker.melee_damage_pct.at(level, options.is_solo);
                hits_pct += melee_pct + game.classes.berserker.lust_for_blood_cap_pct.at(level, options.is_solo);
                if (target.group == BossGroup::Withers) {
                    out.ferocity      = at(Stat::FerocityFlat) * (1.0 + at(Stat::FerocityPct) / 100.0);
                    out.ferocity_mult = (1.0 + melee_pct / 100.0) * common.ferocity_mult;
                }
                break;
            }
            case Class::Mage: break;
        }
        out.ferocity_additive_pct = hits_pct + at(Stat::FerocityHitPct);
        hits_pct += at(Stat::ArrowOnlyPct);
    }

    // How it hits
    out.shot_ticks            = effect.shot_ticks;
    out.full_shots_per_second = effect.full_shots_per_second;
    out.weak_shots_per_second = effect.weak_shots_per_second;
    if (is_impact) {
        out.style         = Style::Impact;
        out.weapon_damage = IMPACT_BASE_DAMAGE * scale_of(game, wearer, weapon).full;
        out.hit_mult      = weapon.has_scrolls ? common.ability_mult * (1.0 + at(Stat::ExplosionPct) / 100.0) : 0.0;
        out.additive_pct  = shared_pct + at(Stat::MagicPct);
    } else {
        out.style           = !is_bow ? Style::Beam : effect.shot_ticks > 0.0 ? Style::Shortbow : Style::DrawnBow;
        out.weapon_damage   = at(Stat::DamageFlat) + stone_flat;
        out.additive_pct    = hits_pct;
        out.health_left_pct = at(Stat::HealthLeftPct);
        out.health_lost_pct = at(Stat::HealthLostPct);
        out.hit_pct_per_speed = common.helmet.hit_pct_per_speed;
    }
    if (out.style == Style::Beam) out.dominus_pct = at(Stat::DominusPct);
    out.seconds_per_stack = common.seconds_per_stack;
    out.max_stacks        = game.dominus.max_stacks;
    out.target_health     = target.health;
    out.hit_mult *= common.damage_mult;
    if (weapon.reforge < count_of(game.reforges)) out.crit_hit_mult = game.reforges[weapon.reforge].crit_hit_mult;
    out.mega_crit_pct     = at(Stat::MegaCritPct);
    out.thunder_pct       = at(Stat::ThirdHitPct);
    out.tenth_hit_pct     = at(Stat::TenthHitPct);
    out.fire_pct          = target.group == BossGroup::Withers ? at(Stat::FirePct) : 0.0;
    out.wither_effect_pct = at(Stat::WitherEffectPerSecondPct);
    out.target_mult       = is_bow ? target.arrow_mult : target.melee_mult;
    return out;
}

Fighters Setup::fighters(const Context& ctx) const {
    Fighters out;
    for (int n = 0; n < count_of(loadouts); n++) {
        Common common = common_stats(ctx, n);
        for (Slot slot : { Slot::Weapon, Slot::Weapon2 }) {
            const std::optional<Piece>& weapon = loadouts[n].piece(slot);
            if (!weapon) continue;
            Stats stats = weapon_stats(ctx, common, n, slot);
            for (int t : ctx.targets_of(n)) {
                Placed& placed = out.list[out.count++];
                placed.fighter      = make_fighter(ctx, ctx.targets[t], common, *weapon, stats, loadouts[n].pet_stats.speed_cap);
                placed.target       = t;
                placed.tuning_group = ctx.loadouts[n].tuning_group;
                placed.is_second    = slot == Slot::Weapon2;
                placed.weight       = ctx.targets[t].weight;
            }
        }
    }
    return out;
}

const Fighter* Fighters::of_target(int target, bool is_second) const {
    for (const Placed& one : *this) { if (one.target == target && one.is_second == is_second) return &one.fighter; }
    return nullptr;
}

// ─── Damage ──────────────────────────────────────────────────────────────────

double Outcome::gain_over(const Outcome& other) const { return std::exp(log_score - other.log_score) - 1.0; }

// The first weapon of a boss always comes before the second
static Outcome work_out(const Context& ctx, const Fighters& fighters, const std::vector<Tuning>& tuning) {
    Outcome out;
    for (const Placed& one : fighters) {
        Damage damage = one.fighter.damage(tuning[one.tuning_group].stats(ctx.game));
        TargetResult& result = out.targets[one.target];
        if (!one.is_second) {
            result.first = damage;
            result.dps   = damage.full;
            continue;
        }
        result.second = damage;
        result.swap   = swap_between(result.first, damage);
        if (std::isfinite(result.swap->gain_mult)) result.dps = result.first.full * std::max(result.swap->gain_mult, 1.0);
    }
    for (int t = 0; t < ctx.target_count(); t++) {
        double dps = out.targets[t].dps;
        out.log_score += ctx.targets[t].weight * (dps > 0.0 ? std::log(dps) : NO_DAMAGE_LOG);
    }
    return out;
}

Outcome Setup::outcome(const Context& ctx) const { return work_out(ctx, fighters(ctx), tuning); }

Outcome Setup::retune(const Context& ctx) {
    Fighters all = fighters(ctx);
    for (int n = 0; n < count_of(tuning); n++) tuning[n] = tune(ctx, all, n, tuning_points());
    return work_out(ctx, all, tuning);
}

Outcome Setup::score_quickly(const Context& ctx) {
    Fighters all = fighters(ctx);
    for (int n = 0; n < count_of(tuning); n++) tuning[n] = tune_like(ctx, all, n, tuning_points(), tuning[n]);
    return work_out(ctx, all, tuning);
}

// ═══ Final stats, for the page ═══════════════════════════════════════════════

Sheet make_sheet(const Fighter& fighter, const Tuned& tuned) {
    Sheet out;
    out.damage          = fighter.weapon_damage;
    out.strength        = fighter.strength.at(tuned.strength);
    out.crit_damage     = fighter.crit_damage.at(tuned.crit_damage);
    out.crit_chance     = fighter.crit_chance.at(tuned.crit_chance);
    out.intelligence    = fighter.intelligence.at(tuned.intelligence);
    out.attack_speed    = fighter.attack_speed.at(tuned.attack_speed);
    out.speed           = fighter.speed(tuned);
    out.ferocity        = fighter.ferocity;
    out.ability_damage  = fighter.ability_damage;
    out.additive_pct    = fighter.whole_additive_pct(tuned) + fighter.health_left_pct;
    out.hits_per_second = fighter.hits_per_second(tuned);
    return out;
}
