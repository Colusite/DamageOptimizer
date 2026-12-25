// What single upgrades and whole items cost, out of the prices of their parts.
#pragma once

#include "piece.hpp"
#include "player.hpp"
#include "prices.hpp"

#include <span>

// How the next level of an enchant is cheapest: the book itself, books of the level below, the item that raises the last
// level, or the enchanting table
enum class BookWay : uint8_t { Buy, Combine, WithItem, Table };
template <> struct NamesOf<BookWay> { static constexpr std::array LIST = { "BUY", "COMBINE", "WITH_ITEM", "TABLE" }; };

struct Book { double price; BookWay way; };

struct BoughtAbilityItem { std::optional<double> price; bool is_crafted = false; };
struct BoughtAccessory { std::optional<double> price; bool has_recombobulator = false, has_enrichment = false; };

// An item with something on it that is for sale for less than it costs to make
struct Auction { std::string uuid; double coins = 0.0, normal_coins = 0.0; Piece piece; };

// Everything here is none when a part has no price. The game data must outlive it.
class Shop {
public:
    const Game& game;
    Prices prices;
    std::optional<double> recombobulator, art_of_war, scrolls, enrichment;

    Shop(const Game& game, Prices prices, const std::vector<ForSale>& for_sale = {});

    std::optional<double> price(PriceId id) const { return prices.of(id); }
    std::optional<double> price_of(const std::string& id) const;

    std::optional<double> dungeonising(int item) const { return prices.sum(game.item(item).dungeonise_cost); }
    std::optional<double> stars(int item, int from, int to) const;
    std::optional<double> master_stars(int from, int to) const;
    std::optional<double> potato_books(int from, int to) const;
    std::optional<double> book(int enchant, int from, int to) const;
    std::optional<Book> book_way(int enchant, int from, int to) const;
    std::optional<double> reforge(int reforge) const;
    std::optional<double> item(int item, int tier, int boost_pct) const; // no tier for everything but floor drops
    std::optional<double> whole_piece(const Piece& piece, const std::optional<Piece>& own) const;
    std::optional<double> pet(int pet, Rarity rarity) const;
    std::optional<double> shard(const Account& account, int shard) const;
    BoughtAbilityItem ability_item(const Account& account, int index) const;
    BoughtAccessory accessory(const std::vector<Accessory>& bag, int item) const;

    std::span<const Auction> auctions(int item) const { return cheap_auctions[item]; } // the biggest savings first
    const Auction* auction_with_uid(int uid) const;
    std::vector<std::string> auction_uuids() const;

private:
    std::optional<double> hot_book, fuming_book;
    std::array<std::optional<double>, 5> master_star_prices;
    std::vector<std::vector<Auction>> cheap_auctions; // of each of game.items

    void find_cheap_auctions(const std::vector<ForSale>& all);
};
