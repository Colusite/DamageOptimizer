// Damage Optimiser's calculations, called from JavaScript as WebAssembly.
//
// `Engine` is made once from the files in `game/`. Prices are put in when they change, and every question is one JSON
// text in and one JSON text out. Errors are codes, never sentences.

#include "catalog.hpp"
#include "job.hpp"

#include <emscripten/bind.h>
#include <emscripten/val.h>

using emscripten::val;

static std::string error(const char* code) { return json_of({ { "error", code } }).to_text(); }

// `text` has every file of `game/` and `game/built/` under its own name, with _ instead of -
static Game load_game(const std::string& text) {
    try { return Game::load(Json::parse(text)); }
    catch (const JsonError& e) { val::global("Error").new_(join("BAD_GAME_DATA ", e.what())).throw_(); }
}

class Engine {
public:
    explicit Engine(const std::string& game_json) : game(load_game(game_json)) {}

    // Everything points at `game`, so it has to stay where it is
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    std::string usual_weights() const { return ::usual_weights(game).to_text(); }

    // What can be picked in "Try an upgrade", for { class, set }
    std::string catalog(const std::string& wanted_json) const {
        return answer([&] {
            const Json asked = Json::parse(wanted_json);
            Class of{};
            GearSet set{};
            Fields(asked).need("class", of);
            Fields(asked).need("set", set);
            return ::catalog(game, of, set);
        });
    }

    // Lowest price of each floor drop with each tier and boost, out of buy-it-now auctions
    std::string lowest_bins(const std::string& listings_json) const {
        return answer([&] {
            std::vector<Listing> listings;
            read_json(Json::parse(listings_json), listings);
            return json_of_drops(::lowest_bins(listings));
        });
    }

    // One price for each of them out of several such lists
    std::string median_prices(const std::string& downloads_json) const {
        return answer([&] {
            std::vector<DropPrices> downloads;
            read_json(Json::parse(downloads_json), downloads);
            return json_of_drops(::median_prices(downloads));
        });
    }

    // The uuids of the auctions that cost less than making the item, with the prices of now
    std::string good_auctions(const std::string& auctions_json) const {
        return answer([&] {
            std::vector<ForSale> all;
            read_json(Json::parse(auctions_json), all);
            return Json(Shop(game, open_shop().prices, all).auction_uuids());
        });
    }

    bool set_prices(const std::string& sources_json) {
        Sources sources;
        try { read_json(Json::parse(sources_json), sources); } catch (const JsonError&) { return false; }
        shop.emplace(game, Prices(game, sources), sources.auctions);
        last_members.reset();
        return true;
    }

    // `page` is any object with a `show(part)` function that takes JSON text
    std::string run(const std::string& request_json, val page) const {
        return answer([&] {
            return ::run(game, open_shop(), read_request(request_json), [&](const Json& part) {
                page.call<void>("show", part.to_text());
            });
        });
    }

    // Only the upgrades the player thought of
    std::string try_out(const std::string& request_json) const {
        return answer([&] { return ::try_out(game, open_shop(), read_request(request_json)); });
    }

    // Like `run`, with two `sets` of forced gear and without a plan
    std::string compare(const std::string& request_json) const {
        return answer([&] { return ::compare(game, open_shop(), read_request(request_json)); });
    }

    // How long the bosses take with the gear of now and with the upgrades of the lists, for one question per player
    std::string time_saves(const std::string& party_json, const std::string& fights_json) {
        return answer([&] {
            if (!last_members || last_members->first != party_json) {
                std::vector<Request> party;
                read_json(Json::parse(party_json), party);
                last_members.emplace(party_json, members_of(game, open_shop(), party));
            }
            FightSettings settings;
            read_json(Json::parse(fights_json), settings);
            return ::time_saves(game, last_members->second, settings);
        });
    }

private:
    const Game game;
    std::optional<Shop> shop; // none until there are prices
    // The last question about time saves. The settings of the fights are often changed one after another, and the gear stays.
    std::optional<std::pair<std::string, Members>> last_members;

    const Shop& open_shop() const {
        if (!shop) throw JobError(NO_PRICES);
        return *shop;
    }

    static Json json_of_drops(const DropPrices& prices) {
        Json out = Json::Object();
        for (const auto& [id, drops] : prices) {
            Json list = Json::List();
            for (const Drop& drop : drops) list.push(json_of({ { "tier", drop.tier }, { "boost_pct", drop.boost_pct }, { "coins", drop.coins } }));
            out.set(id, std::move(list));
        }
        return out;
    }

    static Request read_request(const std::string& text) {
        Request request;
        read_json(Json::parse(text), request);
        return request;
    }

    template <typename Work> static std::string answer(Work work) {
        try { return work().to_text(); }
        catch (const JsonError&)  { return error(BAD_REQUEST); }
        catch (const JobError& e) { return error(e.what()); }
    }
};

EMSCRIPTEN_BINDINGS(damage_optimiser) {
    emscripten::class_<Engine>("Engine")
        .constructor<const std::string&>()
        .function("usual_weights", &Engine::usual_weights)
        .function("catalog",       &Engine::catalog)
        .function("lowest_bins",   &Engine::lowest_bins)
        .function("median_prices", &Engine::median_prices)
        .function("good_auctions", &Engine::good_auctions)
        .function("set_prices",    &Engine::set_prices)
        .function("run",           &Engine::run)
        .function("try_out",       &Engine::try_out)
        .function("compare",       &Engine::compare)
        .function("time_saves",    &Engine::time_saves);
}
