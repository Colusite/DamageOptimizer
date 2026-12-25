#include "party.hpp"

#include "helpers.hpp"

constexpr double TICKS_PER_SECOND = 20.0;
constexpr double FULL_ATTACK_SPEED = 100.0; // of a Mage who is only a number
constexpr const char* VENOMOUS = "venomous";

static Options options_at(const Options& form, const Moment& moment, int lethality) {
    Options out = form;
    out.set       = GearSet::Boss;
    out.is_master = out.has_separate_withers = true;
    out.lethality_stacks = lethality;
    out.weights   = { { moment.boss, 1.0 } };
    if (moment.nearby) out.nearby[moment.boss] = *moment.nearby;
    // The short ones are off in the form by default, because nobody can keep them on all the time
    std::erase_if(out.buffs, [&](Buff buff) { return buff != Buff::Deployable && buff != Buff::Radio && !(buff == Buff::Ragnarock && moment.has_ragnarock); });
    if (moment.has_short_buffs) out.buffs.insert(out.buffs.end(), { Buff::Tuba, Buff::BadHealth, Buff::RogueSword });
    return out;
}

// ─── From the gear ───────────────────────────────────────────────────────────

// What is worn against this boss. With weights a boss can be missing, then the gear for one like it counts.
static int loadout_for(const Context& ctx, Boss boss) {
    int best = 0, best_match = -1;
    for (int t = 0; t < ctx.target_count(); t++) {
        const int match = ctx.targets[t].boss == boss ? 2 : (ctx.targets[t].group == BossGroup::Dragons) == (boss == Boss::Dragons) ? 1 : 0;
        if (match > best_match) { best = ctx.loadout_of(t); best_match = match; }
    }
    return best;
}

// The same gear against this one boss at this moment
struct Dressed { Context ctx; Setup setup; };

static Dressed dress(const Fighting& who, const Options& form, const Moment& moment, int lethality) {
    const int from = loadout_for(*who.ctx, moment.boss);
    const Loadout& worn = who.setup->loadouts[from];
    Options options = options_at(form, moment, lethality);
    options.is_solo   = who.ctx->options.is_solo;
    options.speed_cap = who.ctx->options.speed_cap;
    Context ctx(who.ctx->game, who.ctx->player, options);
    if (moment.keeps_pet || (moment.boss != Boss::Dragons && who.ctx->picks.has_pet(from))) ctx.picks.pets = { worn.pet };
    Setup setup(ctx, who.setup->account);
    for (Slot slot : ALL_SLOTS) { if (slot != Slot::Ragnarock || moment.has_ragnarock) setup.set_piece(ctx, only(0), slot, worn.piece(slot)); }
    setup.set_pet(ctx, only(0), worn.pet);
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
    if (boss == Boss::Maxor && !settings.has_impact_on_maxor) return game.fights.clicks.ticks_without_impact;
    return TICKS_PER_SECOND / beams_per_second(attack_speed);
}

static Attack beams(const Fighting& who, const Dressed& gear, const Moment& moment, const FightSettings& settings) {
    const Game& game = gear.ctx.game;
    const Tuned tuned = gear.setup.tuning[0].stats(game);
    const Setup ticking = at_tick(gear);
    const Fighters hits = gear.setup.fighters(gear.ctx), ticks = ticking.fighters(gear.ctx);
    const Fighter* first = hits.of_target(0, false);
    if (!first) return {};
    const double rate = landed_per_second(game, settings, immune_ticks(game, settings, moment.boss, first->attack_speed.at(tuned.attack_speed)));
    const double stack_mult = venomous_stack_pct(game, who.venomous_level) / 100.0;
    Attack out = { .gap = rate > 0.0 ? 1.0 / rate : NEVER, .is_melee = true, .empty_stacks = first->melee_ferocity / 100.0 };
    for (bool is_second : { false, true }) {
        const Fighter *hit = hits.of_target(0, is_second), *tick = ticks.of_target(0, is_second);
        if (!hit) continue;
        auto line = [&](Best& to) -> Line& { return is_second ? to.second : to.first; };
        line(out.hit)   = line_of([&](double share) { return hit->landed_beam(tuned, share, rate); });
        line(out.stack) = line_of([&](double share) { return hit->average_beam(tuned, share) * stack_mult; });
        line(out.tick)  = line_of([&](double share) { return tick->additive_mult(tuned, share) * tick->hit_mult * hit->target_mult; });
    }
    return out;
}

// The same on every boss it counts on
static double ferocity_seconds(const Game& game) {
    for (const BossFacts& facts : game.bosses) { if (facts.ferocity) return facts.ferocity->lands_after_seconds; }
    return 0.0;
}

static Attack volleys(const Dressed& gear, bool has_ultimate) {
    const Game& game = gear.ctx.game;
    const BerserkerUltimate& ultimate = game.fights.berserker_ultimate;
    Tuned tuned = gear.setup.tuning[0].stats(game);
    if (has_ultimate) tuned.attack_speed += ultimate.attack_speed;
    const Fighters bows = gear.setup.fighters(gear.ctx);
    const Fighter* bow = bows.of_target(0, false);
    if (!bow) return {};
    const double rate = bow->volleys_per_second(tuned);
    Attack out = { .gap = rate > 0.0 ? 1.0 / rate : NEVER, .ferocity_seconds = ferocity_seconds(game), .ferocity = bow->ferocity_ramp() };
    out.hit.first = line_of([&](double share) { return bow->volley(tuned, share); });
    out.ferocity_damage = bow->ferocity > 0.0 ? bow->volley_ferocity(tuned) * (has_ultimate ? ultimate.ferocity_mult : 1.0) : 0.0;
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
    for (const auto& [of, dps] : settings.typed_dps) { if (!players.contains(of)) out.typed_dps[of] = dps; }
    for (const auto& [of, who] : players) {
        if (!options.has(Buff::Ragnarock) || !who.setup->loadouts[loadout_for(*who.ctx, Boss::Dragons)].piece(Slot::Ragnarock)) continue;
        const double shorter_pct = of == Class::Mage ? game.classes.mage.cooldown_reduction_pct.at(who.ctx->player.class_level, who.ctx->options.is_solo) : 0.0;
        out.ragnarock_cooldown[of] = game.fights.ragnarock.cooldown_seconds * (1.0 - shorter_pct / 100.0);
    }
    const bool is_mage_typed = out.typed_dps.contains(Class::Mage);
    out.attacks = [&game, players = std::move(players), options, settings, is_mage_typed](Class of, const Moment& moment) {
        Attacks all;
        const auto found = players.find(of);
        if (!moment.is_rapid_fire && found == players.end()) {
            const double rate = landed_per_second(game, settings, immune_ticks(game, settings, moment.boss, FULL_ATTACK_SPEED));
            if (of == Class::Mage && is_mage_typed && rate > 0.0) all.push_back({ .gap = 1.0 / rate, .is_melee = true });
            return all;
        }
        for (int lethality = 0; lethality <= options.lethality_stacks; lethality++) {
            if (moment.is_rapid_fire) { all.push_back(rapid_arrow(game, options_at(options, moment, lethality), settings)); continue; }
            const Dressed gear = dress(found->second, options, moment, lethality);
            all.push_back(of == Class::Mage ? beams(found->second, gear, moment, settings) : volleys(gear, of == Class::Berserker && moment.has_ultimate));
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
