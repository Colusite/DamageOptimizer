#include "setup.hpp"

#include "helpers.hpp"

#include <cmath>

constexpr double NO_DAMAGE_LOG = -100.0; // for a boss that takes nothing, so going from nothing to something still counts

// ═══ Context ═════════════════════════════════════════════════════════════════

Context::Context(const Game& game, Player player, Options options) : Context(game, player, options, make_targets(game, player.of, options)) {}

Context::Context(const Game& game, Player player, Options options, std::vector<Target> targets)
    : game(game), player(std::move(player)), options(std::move(options)), targets(std::move(targets)) {
    bool is_split = this->options.has_separate_withers && this->options.set == GearSet::Boss;
    for (int n = 0; n < target_count(); n++) {
        const Target& target = this->targets[n];
        bool is_new = loadouts.empty() || loadouts.back().group != target.group || (is_split && target.group == BossGroup::Withers) || target.group == BossGroup::HighCrit;
        if (!is_new) { loadouts.back().target_count++; continue; }
        // Tuning can be changed before any boss
        loadouts.push_back({ n, 1, loadout_count(), target.group, target.mobs, target.boss });
    }
}

bool Context::has_same_bonuses(int loadout, int other) const {
    const LoadoutPlan &a = loadouts[loadout], &b = loadouts[other];
    return a.group == b.group && a.group != BossGroup::HighCrit && a.mobs == b.mobs && std::ranges::all_of(options.buffs, [&](Buff buff) { return has_buff(buff, loadout) == has_buff(buff, other); });
}

double Context::vitality_used(const Enchant& enchant) const {
    auto found = options.vitality_used.find(enchant.id);
    return found == options.vitality_used.end() ? 0.0 : found->second;
}
double Context::speed_cap(Boss boss) const {
    auto found = options.speed_caps.find(boss);
    return found != options.speed_caps.end() ? found->second : is_high_crit() ? game.high_crit.speed_cap : game.speed.cap;
}

int Context::loadout_of(int target) const {
    for (int n = 0; n < loadout_count(); n++) { if (target < loadouts[n].first_target + loadouts[n].target_count) return n; }
    return 0;
}

// ═══ Setup ═══════════════════════════════════════════════════════════════════

Setup::Setup(const Context& ctx, std::shared_ptr<const Account> account)
    : loadouts(ctx.loadouts.size()), account(std::move(account)), tuning(ctx.loadouts.size()),
      wearer(make_wearer(ctx.game, ctx.player, ctx.options, *this->account)) {
    for (int n = 0; n < count_of(loadouts); n++) {
        loadouts[n].power = this->account->power;
        outfits[n] = ++last_outfit;
        for (int other = 0; other < n; other++) {
            if (ctx.has_same_bonuses(n, other) && ctx.picks.has_pet(other) == ctx.picks.has_pet(n)) outfits[n] = outfits[other];
        }
    }
    refresh_account(ctx, nullptr);
}

void Setup::forget_changes() {
    touched = 0;
    touched_slots = 0;
    has_other_pet = has_other_account = false;
}

void Setup::take_back(const Setup& origin) {
    for (int n = 0; n < count_of(loadouts); n++) {
        if (!has_bit(touched, n)) continue;
        const Loadout& from = origin.loadouts[n];
        loadouts[n].power = from.power;
        for (int slot = 0; slot < SLOT_COUNT; slot++) {
            if (!has_bit(touched_slots, slot)) continue;
            loadouts[n].pieces[slot] = from.pieces[slot];
            loadouts[n].stats[slot]  = from.stats[slot];
        }
        if (!has_other_pet) continue;
        loadouts[n].pet       = from.pet;
        loadouts[n].pet_stats = from.pet_stats;
        loadouts[n].picked_pet_strength = from.picked_pet_strength;
    }
    if (account != origin.account) account = origin.account;
    if (has_other_account) {
        wearer  = origin.wearer;
        bases   = origin.bases;
        high_crit_base = origin.high_crit_base;
        best_pet_strength = origin.best_pet_strength;
    }
    tuning  = origin.tuning;
    outfits = origin.outfits;
    forget_changes();
}

// The ones that were the same stay the same, because all of them get the same change
void Setup::change_outfits(LoadoutMask where) {
    const std::array<int, MAX_TARGETS> before = outfits;
    for (int n = 0; n < count_of(loadouts); n++) {
        if (!has_bit(where, n)) continue;
        outfits[n] = ++last_outfit;
        for (int other = 0; other < n; other++) { if (has_bit(where, other) && before[other] == before[n]) outfits[n] = outfits[other]; }
    }
}

void Setup::set_piece(const Context& ctx, LoadoutMask where, Slot slot, const std::optional<Piece>& piece) {
    int last = -1;
    for (int n = 0; n < count_of(loadouts); n++) {
        if (!has_bit(where, n)) continue;
        loadouts[n].pieces[index_of(slot)] = piece;
        Stats& stats = loadouts[n].stats[index_of(slot)];
        if (!piece) stats = Stats();
        else if (last >= 0 && ctx.loadouts[last].mobs == ctx.loadouts[n].mobs) stats = loadouts[last].stats[index_of(slot)];
        else stats = piece_stats(ctx.game, wearer, ctx.loadouts[n].mobs, *piece);
        last = n;
    }
    touched |= where;
    touched_slots |= static_cast<SlotMask>(1 << index_of(slot));
    if (slot != Slot::Weapon && slot != Slot::Weapon2 && slot != Slot::LastBreath) change_outfits(where);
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
    touched |= where;
    has_other_pet = true;
    change_outfits(where);
}

double Setup::pet_strength(const Context& ctx, const PetChoice& pet) const {
    return pet_stats(ctx.game, ctx.player, *account, pet, 0, false).flats[Stat::StrengthFlat];
}

void Setup::set_power(LoadoutMask where, std::optional<int> power) {
    for (int n = 0; n < count_of(loadouts); n++) { if (has_bit(where, n)) loadouts[n].power = power; }
    touched |= where;
    change_outfits(where);
}

void Setup::set_account(const Context& ctx, std::shared_ptr<const Account> next) {
    const std::shared_ptr<const Account> before = std::exchange(account, std::move(next));
    refresh_account(ctx, before.get());
}

bool Setup::has_stronger_pet(const Context& ctx, int loadout) const {
    const std::optional<PetChoice>& pet = loadouts[loadout].pet;
    return pet && pet_strength(ctx, *pet) < best_pet_strength;
}

FreeThings Setup::free_things() const {
    FreeThings out;
    for (int n = 0; n < count_of(loadouts); n++) out.own[n] = { loadouts[n].pet, loadouts[n].pet_stats, loadouts[n].picked_pet_strength, loadouts[n].power };
    out.outfits = outfits;
    out.tuning  = tuning;
    return out;
}

void Setup::put_back(const FreeThings& before) {
    for (int n = 0; n < count_of(loadouts); n++) {
        loadouts[n].pet       = before.own[n].pet;
        loadouts[n].pet_stats = before.own[n].stats;
        loadouts[n].picked_pet_strength = before.own[n].picked_strength;
        loadouts[n].power     = before.own[n].power;
    }
    outfits = before.outfits;
    tuning  = before.tuning;
}

bool Setup::is_same_as(const Setup& other) const {
    for (int n = 0; n < count_of(loadouts); n++) {
        const Loadout &own = loadouts[n], &theirs = other.loadouts[n];
        if (own.pieces != theirs.pieces || own.pet != theirs.pet || own.power != theirs.power) return false;
    }
    return tuning == other.tuning && (account == other.account || *account == *other.account);
}

// Only works out what the new account changes. Without one before that is everything.
void Setup::refresh_account(const Context& ctx, const Account* before) {
    const std::array<int, MAX_TARGETS> alike = outfits;
    if (!before || before->pets != account->pets) {
        double strength = 0.0;
        for (const PetChoice& pet : account->pets) strength = std::max(strength, pet_strength(ctx, pet));
        if (std::exchange(best_pet_strength, strength) != strength) {
            has_other_account = true;
            touched = ctx.all_loadouts();
        }
    }
    if (!before || before->bank_coins != account->bank_coins || before->perks != account->perks) {
        for (int n = 0; n < count_of(loadouts); n++) {
            std::optional<PetChoice> pet = loadouts[n].pet;
            set_pet(ctx, only(n), pet);
        }
        // Everyone gets the same change
        outfits = alike;
        change_outfits(ctx.all_loadouts());
    }
    if (before && has_same_base(ctx.game, *before, *account)) return;

    bases.clear();
    for (int n = 0; n < ctx.loadout_count(); n++) {
        const LoadoutPlan& plan = ctx.loadouts[n];
        if (n > 0 && ctx.has_same_bonuses(n, n - 1)) bases.push_back(BaseStats(bases.back()));
        else bases.push_back(base_stats(ctx.game, ctx.player, ctx.options, *account, plan.boss, plan.mobs));
    }
    if (ctx.is_high_crit()) high_crit_base = make_high_crit_base(ctx);
    const Wearer old_wearer = std::exchange(wearer, make_wearer(ctx.game, ctx.player, ctx.options, *account));
    for (int n = 0; n < count_of(loadouts) && wearer != old_wearer; n++) {
        for (Slot slot : ALL_SLOTS) {
            std::optional<Piece> piece = loadouts[n].piece(slot);
            set_piece(ctx, only(n), slot, piece);
        }
    }
    outfits = alike;
    change_outfits(ctx.all_loadouts());
    touched = ctx.all_loadouts();
    has_other_account = true;
}

// ─── Adding everything up ────────────────────────────────────────────────────

void Setup::add_worn(int n, int worn_slot, Stats& to) const {
    Slot slot = WORN_SLOTS[worn_slot];
    if (loadouts[n].piece(slot)) to.add_all(loadouts[n].stats[index_of(slot)]);
}

Stats Setup::bare_stats(const Context& ctx, int n) const {
    Stats out = bases[n].stats;
    add_power_stone(ctx.game, loadouts[n].power, bases[n].stone_mult, out);
    return out;
}

Stats Setup::worn_stats(const Context& ctx, int n) const {
    Stats out = bare_stats(ctx, n);
    for (int s = 0; s < count_of(WORN_SLOTS); s++) add_worn(n, s, out);
    return out;
}

Setup::Common Setup::common_stats(const Context& ctx, int n, const Stats& with_worn, StatLog* log, bool has_buffs) const {
    const Game& game = ctx.game;
    const Loadout& loadout = loadouts[n];
    Common out = { with_worn, bases[n].strength_mult, 1.0, 1.0, 1.0, 0.0, {} };

    std::array<std::optional<int>, 4> sets;
    for (int s = 0; s < 4; s++) { if (const std::optional<Piece>& worn = loadout.piece(ARMOUR_SLOTS[s])) sets[s] = game.item(worn->item).armour_set; }
    add_set_bonuses(game, ctx.player.of, sets, out.stats);
    auto with_stacks = std::ranges::count_if(sets, [&](const std::optional<int>& set) { return set && game.armour_sets[*set].two_pieces.at(Stat::DominusPct) > 0.0; });
    if (with_stacks >= 2) out.seconds_per_stack = game.dominus.seconds_per_stack[with_stacks - 2];
    if (log) log->note(out.stats, From::ArmourSet);
    out.stats.add_all(loadout.pet_stats.stats);
    if (log && loadout.pet) log->note(out.stats, From::Pet, game.pets[loadout.pet->pet].name);
    if (const double more = loadout.pet_stats.own_armour_pct / 100.0; more > 0.0) {
        for (int s = 0; s < 4; s++) { if (sets[s] && game.armour_sets[*sets[s]].pet == loadout.pet->pet) out.stats.add_flats_times(loadout.stats[index_of(ARMOUR_SLOTS[s])], more); }
        if (log) log->note(out.stats, From::PetArmour, game.pets[loadout.pet->pet].name);
    }
    // Manticore Claw. Speed is not a combat stat.
    if (double copy = with_worn.at(Stat::PetCopyPct) / 100.0; copy > 0.0) {
        Flats copied;
        copied.add_times(loadout.pet_stats.flats, copy);
        copied[Stat::SpeedFlat] = 0.0;
        out.stats.add_all(copied);
        if (log) log->note(out.stats, From::ManticoreClaw);
    }

    if (const std::optional<Piece>& axe = loadout.piece(Slot::Ragnarock); axe && has_buffs && ctx.has_buff(Buff::Ragnarock, n)) {
        const Stats& own = loadout.stats[index_of(Slot::Ragnarock)];
        double pet    = loadout.picked_pet_strength.value_or(best_pet_strength);
        double copied = pet * own.at(Stat::PetCopyPct) / 100.0 * scale_of(game, wearer, *axe).full;
        out.stats.add(Stat::StrengthFlat, (own.at(Stat::StrengthFlat) + copied) * game.ragnarock.own_strength_mult);
        if (log) log->note(out.stats, From::Ragnarock, game.item(axe->item).name);
    }
    if (const std::optional<Piece>& helmet = loadout.piece(Slot::Helmet)) {
        out.helmet = game.item(helmet->item).helmet;
        out.damage_mult += out.helmet.damage_mult_per_coin_digit * helmet->coin_digits;
    }
    if (ctx.is_high_crit() && sets[0] && std::ranges::all_of(sets, [&](const std::optional<int>& set) { return set == sets[0]; })) {
        out.set_bonus = game.armour_sets[*sets[0]].high_crit_bonus(loadout.piece(Slot::Boots)->item);
        if (out.set_bonus) out.damage_mult *= out.set_bonus->damage_mult;
    }
    const std::optional<Piece>& chest = loadout.piece(Slot::Chestplate);
    if (chest && chest->reforge < count_of(game.reforges)) {
        out.ability_mult  = game.reforges[chest->reforge].ability_mult;
        out.ferocity_mult = game.reforges[chest->reforge].ferocity_mult;
    }
    return out;
}

Stats Setup::weapon_stats(const Context& ctx, const Common& common, const Loadout& loadout, Slot slot, StatLog* log) const {
    const Piece& weapon = *loadout.piece(slot);
    const Stats& own = loadout.stats[index_of(slot)];
    Stats out = common.stats;
    out.add_all(own);
    if (log) log->noted = out;
    // Chimera
    if (double copy = own.at(Stat::PetCopyPct) / 100.0; copy > 0.0) {
        Flats copied = loadout.pet_stats.flats;
        for (double& value : copied.values) value *= copy;
        scale_flats(copied, scale_of(ctx.game, wearer, weapon));
        out.add_all(copied);
        if (log) log->note(out, From::Chimera);
    }
    if (loadout.pet_stats.doubles_potato_books) {
        double books = potato_book_stats(ctx.game, wearer, weapon);
        out.add(Stat::DamageFlat, books);
        out.add(Stat::StrengthFlat, books);
        if (log) log->note(out, From::DoubledBooks);
    }
    return out;
}

BlessingBonus blessing_bonus(const Game& game, const Options& options, const Stats& stats) {
    const Blessings& b = game.blessings;
    double effect = blessing_effect(b.effect.floor_mult, stats.at(Stat::BlessingPerkPct), stats.at(Stat::BlessingShardPct));
    return {
        .power_mult  = blessing_mult(options.power, b.power.pct_per_level, effect),
        .wisdom_mult = blessing_mult(options.wisdom, b.wisdom.pct_per_level, effect),
        .time_mult   = blessing_mult(options.time, b.time.pct_per_level, effect),
        .power_flat  = b.power.flat_per_level * options.power * effect,
        .wisdom_flat = b.wisdom.flat_per_level * options.wisdom * effect,
        .time_flat   = b.time.flat_per_level * options.time * effect,
        .stone_flat  = b.stone.damage_flat_per_level * options.stone * effect,
    };
}

// How often the arrow of Duplex hits. Bows that are not shortbows never do it twice, except the Last Breath.
static double duplex_hits(const Stats& stats, bool can_hit_twice) {
    if (stats.at(Stat::ExtraArrowPct) <= 0.0) return 0.0;
    return can_hit_twice ? std::max(stats.at(Stat::DuplexHits), 1.0) : 1.0;
}

// The Berserker shoots Goldor with a Last Breath once before the volleys. Its fire still burns then.
LustForBlood Setup::lust_for_blood(const Context& ctx, const Target& target, const Loadout& loadout, const Stats& with_weapon) const {
    const BerserkerBonus& facts = ctx.game.classes.berserker;
    const WeaponEffect& bow = ctx.game.item(loadout.piece(Slot::Weapon)->item).weapon;
    LustForBlood out;
    out.per_hit_pct  = facts.lust_for_blood_per_hit_pct.at(ctx.player.class_level, ctx.options.is_solo);
    out.most_pct     = facts.lust_for_blood_cap_pct.at(ctx.player.class_level, ctx.options.is_solo);
    out.arrows       = bow.arrows;
    out.extra_hits   = duplex_hits(with_weapon, bow.shot_ticks > 0.0);
    out.extra_share  = with_weapon.at(Stat::ExtraArrowPct) / 100.0;
    out.burn_seconds = with_weapon.at(Stat::BurnSeconds);
    switch (target.lust) {
        case LustStart::Full:    out.hits_before = LustForBlood::ALWAYS_FULL; break;
        case LustStart::Nothing: break;
        case LustStart::LastBreath: {
            if (!loadout.piece(Slot::LastBreath)) { out.hits_before = ctx.game.debuffs.last_breath.usual_hits; break; }
            const Stats& own = loadout.stats[index_of(Slot::LastBreath)];
            const double burns = own.at(Stat::BurnSeconds);
            out.hits_before = 1.0 + duplex_hits(own, true);
            if (burns > 0.0) { out.hits_before += burns + 1.0; out.burn_seconds = 0.0; }
            break;
        }
    }
    return out;
}

double shared_damage_pct(const Stats& stats, const Target& target) {
    return stats.at(Stat::DamagePct) + stats.at(Stat::FullHealthPct) + stats.at(Stat::PerMobPct) * target.mobs_in_range;
}

Fighter Setup::stats_with(const Context& ctx, const Target& target, const Common& common, const Loadout& loadout, const Stats& stats) const {
    const Game& game = ctx.game;
    auto at = [&](Stat stat) { return stats.at(stat); };
    auto percent = [&](Stat stat) { return 1.0 + combat_pct(stats, stat, target.nearby) / 100.0; };
    Fighter out;
    const BlessingBonus blessed = blessing_bonus(game, ctx.options, stats);
    out.weapon_damage = at(Stat::DamageFlat) + blessed.stone_flat;
    out.strength = { at(Stat::StrengthFlat) + blessed.power_flat + blessed.time_flat,
                     percent(Stat::StrengthPct) * common.strength_mult * blessed.power_mult * blessed.time_mult };
    out.crit_damage  = { at(Stat::CritDamageFlat) + blessed.power_flat, percent(Stat::CritDamagePct) * blessed.power_mult };
    out.crit_chance  = { at(Stat::CritChanceFlat), percent(Stat::CritChancePct) };
    out.intelligence = { at(Stat::IntelligenceFlat) + blessed.wisdom_flat + blessed.time_flat,
                         percent(Stat::IntelligencePct) * blessed.wisdom_mult * blessed.time_mult };
    out.attack_speed = { at(Stat::AttackSpeedFlat), percent(Stat::AttackSpeedPct) };
    out.ability_damage  = at(Stat::AbilityDamageFlat) * (1.0 + every_combat_pct(stats, target.nearby) / 100.0);
    out.sheet_speed     = at(Stat::SpeedFlat);
    out.speed_cap       = ctx.speed_cap(target.boss) + loadout.pet_stats.speed_cap;
    out.speed_mult      = common.helmet.speed_mult;
    out.dungeon_speed_share = game.speed.dungeon_share;
    out.melee_ferocity  = at(Stat::FerocityFlat) * percent(Stat::FerocityPct);
    return out;
}

Fighter Setup::make_fighter(const Context& ctx, const Target& target, const Common& common, const Loadout& loadout, Slot slot, const Stats& stats) const {
    const Game& game = ctx.game;
    const Piece& weapon = *loadout.piece(slot);
    const Options& options = ctx.options;
    const WeaponEffect& effect = game.item(weapon.item).weapon;
    auto at = [&](Stat stat) { return stats.at(stat); };
    auto percent = [&](Stat stat) { return 1.0 + combat_pct(stats, stat, target.nearby) / 100.0; };
    bool is_bow = !is_melee(game.item(weapon.item).kind);
    bool is_impact = ctx.is_impact();
    int level = ctx.player.class_level;
    Fighter out = stats_with(ctx, target, common, loadout, stats);
    out.crit_chance.mult *= effect.crit_chance_mult;
    const double weapon_damage = out.weapon_damage;

    // What every hit gets
    double titan_pct  = std::min(at(Stat::TitanPer100Pct) * target.titan_defence / 100.0, at(Stat::TitanCapPct));
    double shared_pct = shared_damage_pct(stats, target);
    double hits_pct   = shared_pct + at(Stat::HitPct) + at(Stat::HitOnlyPct) + titan_pct;
    if ((effect.hit_mult_mobs & target.mobs) != 0) out.hit_mult *= effect.hit_mult;

    // Arrows and ferocity
    if (is_bow) {
        double melee_mult = 1.0, ferocity_flat = 0.0; // ferocity hits are melee hits
        out.landed           = target.landed;
        out.ferocity_seconds = target.ferocity_seconds;
        out.duplex_arrows = duplex_hits(stats, effect.shot_ticks > 0.0) * at(Stat::ExtraArrowPct) / 100.0;
        out.arrows        = effect.arrows + out.duplex_arrows;
        switch (ctx.player.of) {
            case Class::Archer: {
                const ArcherBonus& bonus = game.classes.archer;
                const double of_arrows = bonus.arrow_damage_pct.at(level, options.is_solo) / 100.0;
                out.hit_mult *= of_arrows;
                out.class_arrows = bonus.extra_arrow_pct.at(level, options.is_solo) / 100.0;
                out.arrows      += out.class_arrows;
                // Only the ferocity of the bow itself
                melee_mult    = (1.0 + bonus.melee_damage_pct.at(level, options.is_solo) / 100.0) / of_arrows;
                ferocity_flat = loadout.stats[index_of(slot)].at(Stat::FerocityFlat);
                break;
            }
            case Class::Berserker:
                melee_mult    = 1.0 + game.classes.berserker.melee_damage_pct.at(level, options.is_solo) / 100.0;
                ferocity_flat = at(Stat::FerocityFlat);
                out.lust      = lust_for_blood(ctx, target, loadout, stats);
                out.ultimate_attack_speed = game.fights.berserker_ultimate.attack_speed * target.ultimate_share;
                break;
            case Class::Mage: break;
        }
        // Dragons take none
        if (target.group == BossGroup::Withers) {
            out.ferocity                  = ferocity_flat * percent(Stat::FerocityPct);
            out.ferocity_each_hit_pct     = at(Stat::FerocityEachHitPct);
            out.ferocity_each_hit_cap_pct = at(Stat::FerocityEachHitCapPct);
            out.ferocity_cap              = game.ferocity_cap;
            // A ferocity hit does not have the arrow's own damage
            const double without_arrow = 1.0 - game.arrow_damage_flat / weapon_damage;
            // Only the arrow itself ignores a part of the defence
            out.ferocity_defence_mult = target.melee_mult / target.arrow_mult;
            out.ferocity_mult         = melee_mult * common.ferocity_mult * without_arrow * out.ferocity_defence_mult;
        }
        hits_pct += at(Stat::ArrowOnlyPct);
        out.ferocity_additive_pct = at(Stat::DamagePct) + at(Stat::HitPct) + at(Stat::MeleePct);
    } else {
        hits_pct += at(Stat::MeleePct);
    }

    // How it hits
    out.kill_seconds          = target.kill_seconds;
    out.shot_ticks            = effect.shot_ticks;
    out.salvations_per_shot   = effect.salvations_per_shot;
    out.full_shots_per_second = effect.full_shots_per_second;
    out.weak_shots_per_second = effect.weak_shots_per_second;
    if (is_impact) {
        out.style         = Style::Impact;
        out.weapon_damage = IMPACT_BASE_DAMAGE * scale_of(game, wearer, weapon).full;
        out.hit_mult      = weapon.has_scrolls ? common.ability_mult * (1.0 + at(Stat::ExplosionPct) / 100.0) : 0.0;
        out.additive_pct  = shared_pct + at(Stat::MagicPct);
    } else {
        out.style           = !is_bow ? Style::Beam : effect.shot_ticks > 0.0 ? Style::Shortbow : Style::DrawnBow;
        out.additive_pct    = hits_pct;
        out.first_hits_pct  = at(Stat::FirstHitsPct);
        out.first_hits      = game.rules.first_hits.hits;
        out.first_hits_on   = target.first_hits;
        out.health_left_pct = at(Stat::HealthLeftPct);
        out.health_lost_pct = at(Stat::HealthLostPct);
        out.hit_pct_per_speed = common.helmet.hit_pct_per_speed;
    }
    if (out.style == Style::Beam) {
        out.dominus_pct = at(Stat::DominusPct);
        if (ctx.is_high_crit()) { out.ferocity = out.melee_ferocity; out.ferocity_cap = game.ferocity_cap; }
    } else {
        out.melee_ferocity = 0.0;
    }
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

// The first weapon against every boss of the loadout, then the second one
int Setup::place_fighters(const Context& ctx, int n, const Common& common, Placed* to) const {
    int count = 0;
    for (Slot slot : { Slot::Weapon, Slot::Weapon2 }) {
        const std::optional<Piece>& weapon = loadouts[n].piece(slot);
        if (!weapon) continue;
        Stats stats = weapon_stats(ctx, common, loadouts[n], slot);
        for (int t : ctx.targets_of(n)) {
            Placed& placed = to[count++];
            placed.fighter      = make_fighter(ctx, ctx.targets[t], common, loadouts[n], slot, stats);
            placed.target       = t;
            placed.tuning_group = ctx.loadouts[n].tuning_group;
            placed.is_second    = slot == Slot::Weapon2;
            placed.weight       = ctx.targets[t].weight;
        }
    }
    return count;
}

Fighters Setup::fighters(const Context& ctx) const {
    Fighters out;
    for (int n = 0; n < count_of(loadouts); n++)
        out.count += place_fighters(ctx, n, common_stats(ctx, n, worn_stats(ctx, n)), out.list.data() + out.count);
    return out;
}

const Fighter* Fighters::of_target(int target, bool is_second) const {
    for (const Placed& one : *this) { if (one.target == target && one.is_second == is_second) return &one.fighter; }
    return nullptr;
}

// ─── Damage ──────────────────────────────────────────────────────────────────

double Outcome::gain_over(const Outcome& other) const { return std::exp(log_score - other.log_score) - 1.0; }

void add_weapon(TargetResult& result, const Placed& one, const Damage& damage) {
    if (!one.is_second) {
        result.first = damage;
        result.dps   = damage.full;
        return;
    }
    result.second = damage;
    result.swap   = swap_between(result.first, damage);
    if (std::isfinite(result.swap->gain_mult)) result.dps = result.first.full * std::max(result.swap->gain_mult, 1.0);
}

double weighted_log(const Context& ctx, int target, double dps) { return ctx.targets[target].weight * (dps > 0.0 ? std::log(dps) : NO_DAMAGE_LOG); }

static Outcome work_out(const Context& ctx, const Fighters& fighters, const std::vector<Tuning>& tuning) {
    Outcome out;
    for (const Placed& one : fighters) add_weapon(out.targets[one.target], one, one.fighter.damage(tuning[one.tuning_group].stats(ctx.game)));
    for (int t = 0; t < ctx.target_count(); t++) out.log_score += weighted_log(ctx, t, out.targets[t].dps);
    return out;
}

Outcome Setup::outcome(const Context& ctx) const {
    if (ctx.is_high_crit()) return high_crit_outcome(ctx, high_crit_arrow(ctx));
    return work_out(ctx, fighters(ctx), tuning);
}

Outcome Setup::retune(const Context& ctx) {
    if (ctx.is_high_crit()) {
        const HighCritArrow arrow = high_crit_arrow(ctx);
        tuning = tune_high_crit(ctx, arrow, tuning_points());
        return high_crit_outcome(ctx, arrow);
    }
    Fighters all = fighters(ctx);
    for (int n = 0; n < count_of(tuning); n++) tuning[n] = tune(ctx, all, n, tuning_points());
    return work_out(ctx, all, tuning);
}

Outcome Setup::score_quickly(const Context& ctx) {
    if (ctx.is_high_crit()) return retune(ctx); // quick enough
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
    out.ferocity        = fighter.average_ferocity(fighter.hits_per_second(tuned));
    out.ability_damage  = fighter.ability_damage;
    out.additive_pct    = fighter.whole_additive_pct(tuned) + fighter.health_left_pct;
    out.hits_per_second = fighter.hits_per_second(tuned);
    return out;
}
