// Every one is a single step up from the profile as it is, scored by itself and sorted by gain. A beacon and the potion an
// InfiniPot drinks are not on the profile, so those are here until the player marks them with "Have it".

#include "profile_upgrades.hpp"

#include "contacts.hpp"
#include "gear.hpp"
#include "helpers.hpp"
#include "needs.hpp"
#include "upgrades.hpp"

#include <ranges>

constexpr int         CLASS_LEVELS      = 50;
constexpr int         LEVELS_PER_STEP   = 5; // the SkyBlock level gives strength every 5 levels
constexpr int         SHOWN_COLLECTIONS = 3;
constexpr double      LEAST_GAIN        = 1e-6;
constexpr const char* BEACON_KEY        = "profile:BEACON";

static std::string switch_key(const Game& game, int item) { return join("profile:", game.item(item).id); }

void switch_on(const Game& game, Profile& profile, const std::vector<std::string>& have) {
    profile.player.has_beacon |= contains(have, BEACON_KEY);
    for (Accessory& own : profile.account.bag) own.is_on |= contains(have, switch_key(game, own.item));
}

namespace {

class ProfileSteps {
public:
    ProfileSteps(const Context& ctx, const Profile& profile, const Setup& setup, const Outcome& now)
        : ctx(ctx), game(ctx.game), profile(profile), setup(setup), now(now) {}

    Json run() {
        levels();
        cake();
        switches();
        quest_accessories();
        contacts();
        sort_highest_first(found, [](const Found& one) { return one.gain; });
        Json out = Json::List();
        for (Found& one : found) out.push(std::move(one.step));
        return out;
    }

private:
    struct Found { double gain; Json step; };

    const Context& ctx;
    const Game& game;
    const Profile& profile;
    const Setup& setup;
    const Outcome& now;
    std::vector<Found> found;

    void keep(Json step, double gain) {
        if (gain <= LEAST_GAIN) return;
        step.set("gain_pct", gain * 100.0);
        found.push_back({ gain, std::move(step) });
    }

    // The same gear on a player with one thing changed
    template <typename Change> void try_player(Json step, Change change) {
        Player player = ctx.player;
        change(player);
        Context next(game, player, ctx.options);
        next.picks = ctx.picks;
        Setup worn = setup;
        worn.set_player(next);
        keep(std::move(step), worn.retune(next).gain_over(now));
    }

    void levels() {
        const Player& player = ctx.player;
        for (int n = 0; n < count_of(game.skills); n++) {
            int to = player.skills[n] + 1;
            if (to <= game.skills[n].max_level)
                try_player(json_of({ { "kind", "SKILL" }, { "id", game.skills[n].id }, { "to", to } }), [&](Player& p) {
                    p.skills[n] = to;
                });
        }
        for (int n = 0; n < count_of(game.slayers); n++) {
            int to = player.slayers[n] + 1, most = 0;
            for (const auto& [_, values] : game.slayers[n].by_level) most = std::max(most, count_of(values));
            if (to <= most)
                try_player(json_of({ { "kind", "SLAYER" }, { "id", game.slayers[n].id }, { "to", to } }), [&](Player& p) {
                    p.slayers[n] = to;
                });
        }
        int catacombs = player.catacombs + 1;
        if (catacombs < count_of(game.catacombs_pct))
            try_player(json_of({ { "kind", "CATACOMBS" }, { "to", catacombs } }), [&](Player& p) { p.catacombs = catacombs; });
        int class_level = player.class_level + 1;
        if (class_level <= CLASS_LEVELS)
            try_player(json_of({ { "kind", "CLASS" }, { "to", class_level } }), [&](Player& p) { p.class_level = class_level; });
        int level = (player.skyblock_level / LEVELS_PER_STEP + 1) * LEVELS_PER_STEP;
        try_player(json_of({ { "kind", "SKYBLOCK_LEVEL" }, { "to", level } }), [&](Player& p) { p.skyblock_level = level; });
        for (const auto& [song, intelligence] : profile.missing_songs) {
            double added = intelligence;
            try_player(json_of({ { "kind", "SONG" }, { "id", song } }), [&](Player& p) { p.harp_intelligence += added; });
        }
        double gold = 1.0; // the next number with one more digit
        while (gold <= player.gold_collection) gold *= 10.0;
        try_player(json_of({ { "kind", "GOLD_COLLECTION" }, { "to", gold } }), [&](Player& p) { p.gold_collection = gold; });
        int maxed = player.maxed_collections + 1;
        if (maxed <= count_of(game.collections)) {
            Json step = json_of({ { "kind", "MAXED_COLLECTIONS" }, { "to", maxed } }), closest = Json::List();
            // An upgrade that is already applied was for the one before
            const int applied = std::max(player.maxed_collections - profile.player.maxed_collections, 0);
            for (const OpenCollection& one : profile.open_collections | std::views::drop(applied) | std::views::take(SHOWN_COLLECTIONS))
                closest.push(json_of({ { "name", one.name }, { "missing", one.missing } }));
            step.set("closest", std::move(closest));
            try_player(std::move(step), [&](Player& p) { p.maxed_collections = maxed; });
        }
    }

    // Ferocity takes away the hits on the mobs behind
    void cake() {
        if (!ctx.is_high_crit() || ctx.player.cakes[Stat::FerocityFlat] <= 0.0) return;
        try_player(json_of({ { "kind", "NO_FEROCITY_CAKE" }, { "amount", ctx.player.cakes[Stat::FerocityFlat] } }), [](Player& p) { p.cakes[Stat::FerocityFlat] = 0.0; });
    }

    // A beacon, the potion and accessories that are switched off
    void switches() {
        if (!ctx.player.has_beacon) {
            try_player(
                json_of({ { "kind", "BEACON" }, { "class", ctx.player.of }, { "key", BEACON_KEY }, { "family", BEACON_KEY } }),
                [](Player& p) { p.has_beacon = true; }
            );
        }
        for (const Accessory& off : setup.account->bag) {
            if (off.is_on) continue;
            auto next = std::make_shared<Account>(*setup.account);
            for (Accessory& own : next->bag) { if (own.item == off.item) own.is_on = true; }
            Setup worn = setup;
            worn.set_account(ctx, std::move(next));
            const Item& facts = game.item(off.item);
            std::string key = switch_key(game, off.item);
            Json step = json_of(
                {
                    { "kind", facts.accessory.drinks_potion ? "POTION" : "SWITCH_ON" },
                    { "name", facts.name },
                    { "level", ctx.player.potion_level },
                    { "key", key },
                    { "family", key },
                }
            );
            keep(std::move(step), worn.retune(ctx).gain_over(now));
        }
    }

    // Only the best one of each line that the player's levels are high enough for
    void quest_accessories() {
        auto is_from_quest = [&](int item) {
            const Item& facts = game.item(item);
            return facts.kind == ItemKind::Accessory && facts.is_soulbound && !game.ignored_accessories[item];
        };
        for (int item = 0; item < count_of(game.items); item++) {
            const Item& facts = game.item(item);
            if (!is_from_quest(item)) continue;
            if (std::ranges::any_of(game.better_accessories[item], [&](int better) { return is_from_quest(better) && is_usable(game, profile.levels, better); })) continue;
            bool has_as_good = std::ranges::any_of(setup.account->bag, [&](const Accessory& own) {
                return own.item == item || contains(game.better_accessories[item], own.item) || (game.hats[item] && game.hats[own.item]);
            });
            if (has_as_good) continue;
            Setup worn = setup;
            apply(ctx, worn, buy::NewAccessory{ item, false, false });
            Json needs = levels_json(missing_levels(profile.levels, { { "", facts.needs } }));
            keep(json_of({ { "kind", "QUEST_ACCESSORY" }, { "id", facts.id }, { "name", facts.name }, { "needs", needs } }), worn.retune(ctx).gain_over(now));
        }
    }

    // All that can be added right away, and the next few that need a quest. The ones that cost coins are in the other list.
    void contacts() {
        const Account& account = *setup.account;
        std::optional<ContactsNow> own = contacts_now(game, account);
        if (!own) return;
        auto try_contacts = [&](const char* kind, const std::vector<int>& added, const std::vector<int>& shown) {
            Setup worn = setup;
            apply(ctx, worn, buy::Contacts{ added });
            Json step = json_of({ { "kind", kind }, { "amount", count_of(added) }, { "contacts", contacts_json(game, account, shown) } });
            keep(std::move(step), worn.retune(ctx).gain_over(now));
        };
        if (!own->ready.empty()) try_contacts("FREE_CONTACTS", own->ready, own->ready);

        std::vector<int> others = own->waiting;
        for (int n = 0; n < count_of(game.contacts); n++) {
            if (game.contacts[n].needs_quest && !account.phone.added[n] && !account.phone.unlocked[n]) others.push_back(n);
        }
        if (own->room < own->needed || count_of(others) < own->needed) return;
        try_contacts("QUEST_CONTACTS", { others.begin(), others.begin() + own->needed }, others);
    }
};

} // namespace

Json profile_upgrades(const Context& ctx, const Profile& profile, const Setup& setup, const Outcome& now) {
    return ProfileSteps(ctx, profile, setup, now).run();
}
