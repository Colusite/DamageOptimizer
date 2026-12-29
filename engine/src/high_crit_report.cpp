// The part of the report that only High Crit has: the crit itself, the debuffs before it and what would make it bigger
// without any upgrade.

#include "gear.hpp"
#include "report.hpp"

constexpr double LEAST_SHOWN_PCT = 0.05;

// A plain new one, or the player's own without the stats of its reforge
struct WeakerPiece { const char* kind; Piece piece; bool is_owned; };

static std::vector<WeakerPiece> weaker_pieces(const Game& game, const DebuffFacts& facts, const DebuffPiece& now) {
    std::vector<WeakerPiece> out;
    if (now.is_owned && now.piece.reforge != NO_REFORGE) {
        Piece plain = now.piece;
        plain.reforge = NO_REFORGE;
        out.push_back({ "OTHER_REFORGE", plain, true });
    }
    for (const DebuffWeapon& one : facts.weapons) {
        const Piece plain = new_piece(game, one.item, 0);
        if (now.is_owned || one.item != now.piece.item) out.push_back({ "NEW", plain, false });
    }
    return out;
}

Json Report::high_crit(const State& state, const std::vector<TakenOut>& without) const {
    const Game& game = ctx.game;
    const HighCrit& now = state.outcome.high_crit;
    const DebuffPieces pieces = ctx.player.debuff_pieces.value_or(plain_debuff_pieces(game));
    auto gain_pct = [&](const HighCrit& other) { return now.average > 0.0 ? (other.average / now.average - 1.0) * 100.0 : 0.0; };
    auto with = [&](const Context& other) {
        Setup setup = state.setup;
        setup.set_player(other);
        return setup.outcome(other).high_crit;
    };

    Json debuffs = Json::List(), weaker = Json::List();
    for (int n = 0; n < now.debuff_count; n++) {
        const DebuffResult& one = now.debuffs[n];
        for (int d = 0; d < DEBUFF_COUNT; d++) {
            const DebuffFacts& facts = game.high_crit.debuffs[d];
            if (facts.step != one.step) continue;
            const std::optional<double> cost = pieces[d].is_owned ? std::nullopt : shop.whole_piece(pieces[d].piece, std::nullopt);
            debuffs.push(json_of({
                { "step", one.step }, { "piece", piece(pieces[d].piece) }, { "is_owned", pieces[d].is_owned }, { "cost_coins", cost },
                { "damage", one.damage }, { "health_pct", one.damage / game.high_crit.mob.health * 100.0 },
            }));
            const WeakerPiece* best = nullptr;
            double best_gain = LEAST_SHOWN_PCT;
            const std::vector<WeakerPiece> others = weaker_pieces(game, facts, pieces[d]);
            for (const WeakerPiece& other : others) {
                Context changed = ctx;
                changed.player.debuff_pieces = pieces;
                (*changed.player.debuff_pieces)[d].piece = other.piece;
                if (const double gain = gain_pct(with(changed)); gain > best_gain) { best = &other; best_gain = gain; }
            }
            if (best) {
                weaker.push(json_of({
                    { "step", one.step }, { "kind", best->kind }, { "name", game.item(best->piece.item).name }, { "gain_pct", best_gain },
                    { "cost_coins", best->is_owned ? std::nullopt : shop.whole_piece(best->piece, std::nullopt) },
                }));
            }
        }
    }

    Context sorted = ctx;
    sorted.options.debuff_order = state.setup.best_debuff_order(ctx);
    const OwnedPiece* new_bow = profile.piece_with_key(NEW_BOW_KEY);
    return json_of({
        { "highest", now.highest }, { "lowest", now.lowest }, { "average", now.average },
        { "crit_chance", now.crit_chance }, { "sure_crit_chance", SURE_MEGA_CRIT_PCT }, { "ferocity", now.ferocity }, { "health_left_pct", now.health_share * 100.0 },
        { "is_dead_before", now.debuff_count > 0 && now.health_share <= 0.0 },
        { "debuffs", debuffs }, { "weaker", weaker },
        { "order", whole_debuff_order(game, ctx.options.debuff_order) }, { "best_order", sorted.options.debuff_order }, { "best_order_gain_pct", gain_pct(with(sorted)) },
        { "missing_bow", new_bow ? json_of({ { "name", game.item(new_bow->piece.item).name }, { "cost_coins", shop.whole_piece(new_piece(game, new_bow->piece.item, 0), std::nullopt) } }) : Json() },
        { "hit", state.setup.high_crit_sources(ctx, now, without) },
    });
}
