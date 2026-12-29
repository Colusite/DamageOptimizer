#include "party.hpp"

#include "helpers.hpp"

constexpr double TICKS_PER_SECOND = 20.0;
constexpr const char* VENOMOUS = "venomous";

constexpr std::array SHORT_BUFFS = { Buff::Tuba, Buff::BadHealth, Buff::RogueSword };

static Options options_at(const Options& form, const Moment& moment, int lethality, bool has_all_short_buffs) {
    Options out = form;
    out.set       = GearSet::Boss;
    out.is_master = out.has_separate_withers = true;
    out.lethality_stacks = lethality;
    out.has_last_breath  = form.has_last_breath && moment.has_last_breath;
    out.weights   = { { moment.boss, 1.0 } };
    if (moment.nearby) out.nearby[moment.boss] = *moment.nearby;
    const bool casts_all = moment.has_short_buffs && has_all_short_buffs;
    std::erase_if(out.buffs, [&](Buff buff) { return !form.has(buff, moment.boss) || (contains(SHORT_BUFFS, buff) ? !moment.has_short_buffs || casts_all : buff == Buff::Ragnarock && !moment.has_ragnarock); });
    out.buffs_left_out.clear();
    // They are off in the form by default, because nobody can keep them on all the time
    if (casts_all) out.buffs.insert(out.buffs.end(), SHORT_BUFFS.begin(), SHORT_BUFFS.end());
    return out;
}

// ─── From the gear ───────────────────────────────────────────────────────────

// What is worn against this boss. Nobody swaps for one without weight: what was worn last stays on, or the first set is on already.
static int loadout_for(const Context& ctx, Boss boss) {
    int last = 0;
    for (int t = 0; t < ctx.target_count(); t++) { if (ctx.targets[t].boss <= boss) last = t; }
    return ctx.loadout_of(last);
}

// The same gear against this one boss at this moment
struct Dressed { Context ctx; Setup setup; };

static Dressed dress(const Fighting& who, Options form, const Moment& moment, int lethality, bool has_all_short_buffs) {
    const int from = loadout_for(*who.ctx, moment.boss);
    const Loadout& worn = who.setup->loadouts[from];
    // These are set for each class
    const Options& own = who.ctx->options;
    form.is_solo        = own.is_solo;
    form.speed_caps     = own.speed_caps;
    form.buffs          = own.buffs;
    form.buffs_left_out = own.buffs_left_out;
    Context ctx(who.ctx->game, who.ctx->player, options_at(form, moment, lethality, has_all_short_buffs));
    for (Target& target : ctx.targets) {
        target.ultimate_share = moment.has_ultimate && ctx.player.of == Class::Berserker ? 1.0 : 0.0;
        if (moment.boss == Boss::Necron && !moment.is_prestacked) target.lust = LustStart::Nothing;
    }
    if (moment.keeps_pet || (moment.boss != Boss::Dragons && who.ctx->picks.has_pet(from))) ctx.picks.pets = { worn.pet };
    Setup setup(ctx, who.setup->account);
    for (Slot slot : ALL_SLOTS) { if (slot != Slot::Ragnarock || moment.has_ragnarock) setup.set_piece(ctx, only(0), slot, worn.piece(slot)); }
    setup.set_pet(ctx, only(0), worn.pet);
    setup.set_power(only(0), worn.power);
    setup.tuning = { who.setup->tuning[who.ctx->loadouts[from].tuning_group] };
    return { std::move(ctx), std::move(setup) };
}

// The same swords without the enchants that do nothing when Venomous ticks
static Setup at_tick(const Dressed& from) {
    Setup out = from.setup;
    for (Slot slot : { Slot::Weapon, Slot::Weapon2 }) {
        std::optional<Piece> weapon = out.loadouts[0].piece(slot);
        if (!weapon) continue;
        for (const std::string& id : from.ctx.game.fights.venomous.not_at_the_tick) { if (std::optional<int> n = from.ctx.game.find_enchant(id)) weapon->enchants[*n] = 0; }
        out.set_piece(from.ctx, only(0), slot, weapon);
    }
    return out;
}

template <typename Value> static Line line_of(Value value) { return { value(0.0), value(1.0) }; }

// ─── One hit ─────────────────────────────────────────────────────────────────

static double landed_per_second(const Game& game, const FightSettings& settings, double immune_ticks) {
    const Clicks& usual = game.fights.clicks;
    return landed_hits_per_second(settings.clicks_per_second.value_or(usual.per_second), settings.click_spread_pct.value_or(usual.spread_pct), immune_ticks);
}

static double immune_ticks(const Game& game, const FightSettings& settings, Boss boss, double attack_speed) {
    // A click on the tick it ends is too early when it only ends after the clicks
    const double later = is_before(settings.order(game), TickStep::ImmunityEnds, TickStep::Beams) ? 0.0 : 1.0;
    if (boss == Boss::Maxor && !settings.has_impact_on_maxor) return game.fights.clicks.ticks_without_impact + later;
    return TICKS_PER_SECOND / beams_per_second(attack_speed) + later;
}

static Fighter with_first_hits(Fighter from, FirstHitsOn on) {
    from.first_hits_on = on;
    return from;
}

static auto shared(std::vector<HitPart> parts) { return std::make_shared<const std::vector<HitPart>>(std::move(parts)); }

static Attack beams(const Fighting& who, const Dressed& gear, const Moment& moment, const FightSettings& settings) {
    const Game& game = gear.ctx.game;
    const Tuned tuned = gear.setup.tuning[0].stats(game);
    const Setup ticking = at_tick(gear);
    const Fighters hits = gear.setup.fighters(gear.ctx), ticks = ticking.fighters(gear.ctx);
    const Fighter* first = hits.of_target(0, false);
    if (!first) return {};
    const double rate = landed_per_second(game, settings, immune_ticks(game, settings, moment.boss, first->attack_speed.at(tuned.attack_speed)));
    const double stack_mult = venomous_stack_pct(game, who.venomous_level) / 100.0;
    Attack out = { .gap = rate > 0.0 ? 1.0 / rate : NEVER, .first_hits = first->first_hits, .is_melee = true, .empty_stacks = first->melee_ferocity / 100.0, .shares = shared(first->beam_shares(rate)) };
    for (bool is_second : { false, true }) {
        const Fighter *hit = hits.of_target(0, is_second), *tick = ticks.of_target(0, is_second);
        if (!hit) continue;
        auto line = [&](Best& to) -> Line& { return is_second ? to.second : to.first; };
        const Fighter usual = with_first_hits(*hit, FirstHitsOn::Never), tripled = with_first_hits(*hit, FirstHitsOn::EveryHit), ticks_with = with_first_hits(*tick, FirstHitsOn::Never);
        line(out.hit)         = line_of([&](double share) { return usual.landed_beam(tuned, share, rate); });
        line(out.stack)       = line_of([&](double share) { return usual.average_beam(tuned, share) * stack_mult; });
        line(out.first_hit)   = line_of([&](double share) { return tripled.landed_beam(tuned, share, rate); });
        line(out.first_stack) = line_of([&](double share) { return tripled.average_beam(tuned, share) * stack_mult; });
        line(out.tick)        = line_of([&](double share) { return ticks_with.additive_mult(tuned, share) * tick->hit_mult * hit->target_mult; });
    }
    return out;
}

// The same on every boss it counts on
static FerocityDelay ferocity_delay(const Game& game) {
    for (const BossFacts& facts : game.bosses) { if (facts.ferocity) return *facts.ferocity; }
    return {};
}

static Attack volleys(const Dressed& gear) {
    const Game& game = gear.ctx.game;
    const Tuned tuned = gear.setup.tuning[0].stats(game);
    const Fighters bows = gear.setup.fighters(gear.ctx);
    const Fighter* bow = bows.of_target(0, false);
    if (!bow) return {};
    const double rate = bow->volleys_per_second(tuned);
    Attack out = { .gap = rate > 0.0 ? 1.0 / rate : NEVER, .ferocity_delay = ferocity_delay(game), .ferocity = bow->ferocity_ramp(), .arrows = bow->arrows, .shares = shared(bow->volley_shares(tuned)) };
    out.ultimate_mult = game.fights.berserker_ultimate.average_mult(gear.ctx.targets[0].ultimate_share);
    // Lust for Blood is different for every volley, so it is only 0% or 100% here
    Fighter without = *bow, with = *bow;
    without.lust = {};
    with.lust    = { .per_hit_pct = 100.0, .most_pct = 100.0, .hits_before = LustForBlood::ALWAYS_FULL };
    out.hit.first        = line_of([&](double share) { return without.volley(tuned, share); });
    out.lust             = bow->lust;
    out.hit_per_lust_pct = (with.volley(tuned, 1.0) - without.volley(tuned, 1.0)) / 100.0;
    out.salvation              = line_of([&](double share) { return without.salvation(tuned, share); });
    out.salvation_per_lust_pct = (with.salvation(tuned, 1.0) - without.salvation(tuned, 1.0)) / 100.0;
    out.salvations_per_volley  = bow->salvations_per_shot;
    if (bow->ferocity > 0.0) {
        out.ferocity_damage       = without.volley_ferocity(tuned);
        out.ferocity_per_lust_pct = (with.volley_ferocity(tuned) - out.ferocity_damage) / 100.0;
    }
    return out;
}

// ─── The party ───────────────────────────────────────────────────────────────

static Attack rapid_arrow(const Game& game, const Options& options, const FightSettings& settings) {
    const RapidFire& fire = game.fights.rapid_fire;
    const double damage = settings.high_crit.value_or(fire.high_crit) * fire.high_crit_pct / 100.0 * make_targets(game, Class::Archer, options).at(0).arrow_mult;
    return { .gap = 1.0 / fire.arrows_per_second, .hit = { .first = { damage, damage } } };
}

Party make_party(const Game& game, std::map<Class, Fighting> players, const Options& options, const FightSettings& settings) {
    Party out;
    for (const BossFacts& boss : game.bosses) { if (boss.id == Boss::Goldor) out.goldor = approach_of(game, options, boss); }
    if (out.goldor) out.goldor->moves_last = !is_before(settings.order(game), TickStep::GoldorMoves, TickStep::Arrows);
    out.has_last_breath = options.has_last_breath;
    if (options.has_poison)    out.twilight_mult  = game.debuffs.twilight_poison.damage_mult;
    if (options.has_ice_spray) out.ice_spray_mult = game.debuffs.ice_spray.damage_mult;
    for (const auto& [of, who] : players) {
        if (!who.ctx->options.has(Buff::Ragnarock, Boss::Dragons) || !who.setup->loadouts[loadout_for(*who.ctx, Boss::Dragons)].piece(Slot::Ragnarock)) continue;
        const double shorter_pct = of == Class::Mage ? game.classes.mage.cooldown_reduction_pct.at(who.ctx->player.class_level, who.ctx->options.is_solo) : 0.0;
        out.ragnarock_cooldown[of] = game.fights.ragnarock.cooldown_seconds * (1.0 - shorter_pct / 100.0);
    }
    // The arrows of the ultimate are Armorshred Arrows when the Archer's others are. It also counts without an Archer in the party.
    Options of_archer = options;
    if (const auto archer = players.find(Class::Archer); archer != players.end()) {
        of_archer.buffs          = archer->second.ctx->options.buffs;
        of_archer.buffs_left_out = archer->second.ctx->options.buffs_left_out;
    } else if (!options.has(Buff::Armorshred)) {
        of_archer.buffs.push_back(Buff::Armorshred);
    }
    out.attacks = [&game, players = std::move(players), options, of_archer = std::move(of_archer), settings](Class of, const Moment& moment) {
        Attacks all;
        const auto found = players.find(of);
        if (!moment.is_rapid_fire && found == players.end()) return all;
        for (int lethality = 0; lethality <= options.lethality_stacks; lethality++) {
            if (moment.is_rapid_fire) { all.push_back(rapid_arrow(game, options_at(of_archer, moment, lethality, false), settings)); continue; }
            const Dressed gear = dress(found->second, options, moment, lethality, settings.has_all_short_buffs);
            all.push_back(of == Class::Mage ? beams(found->second, gear, moment, settings) : volleys(gear));
        }
        return all;
    };
    return out;
}

bool can_swap_pets(const Fighting& who) { return who.setup->has_stronger_pet(*who.ctx, loadout_for(*who.ctx, Boss::Dragons)); }

int venomous_level(const Game& game, const Profile& profile, const Setup& setup) {
    int out = 0;
    for (const Loadout& loadout : setup.loadouts) {
        for (Slot slot : { Slot::Weapon, Slot::Weapon2 }) {
            const std::optional<Piece>& weapon = loadout.piece(slot);
            const OwnedPiece* own = weapon && is_melee(game.item(weapon->item).kind) ? profile.piece_with_uid(weapon->uid) : nullptr;
            if (!own) continue;
            for (const auto& [id, level] : own->enchants) { if (id == VENOMOUS) out = std::max(out, level); }
        }
    }
    return out;
}
