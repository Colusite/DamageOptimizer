// Abiphone contacts as upgrades. They only count with an Abicase, which gives Magical Power for every few of them.
#pragma once

#include "shop.hpp"
#include "upgrades.hpp"

struct ContactsNow {
    std::vector<int> ready;     // need nothing any more, fit in the phone and give Magical Power
    std::vector<int> waiting;   // need nothing either, but don't fit or are too few to give any
    int room = 0;               // slots that are left after the ready ones
    int needed = 0;             // for one more Magical Power
    int per_power = 0;
};

// None when they don't count, or when the phone isn't on the profile
std::optional<ContactsNow> contacts_now(const Game& game, const Account& account);

struct ContactOffer { buy::Contacts what; double cost = 0.0; };

// The cheapest ones for more Magical Power. When they don't fit, once with an Abiphone Contacts Trio and once with each better phone.
std::vector<ContactOffer> contact_offers(const Shop& shop, const Account& account);

// What the page shows of them: [{ id, name, is_ready }]
Json contacts_json(const Game& game, const Account& account, const std::vector<int>& contacts);

void add_contacts(const Game& game, Account& account, const buy::Contacts& bought);
