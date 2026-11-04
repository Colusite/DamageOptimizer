#include "fixtures.hpp"

#include "../src/helpers.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

Json game_json() {
    Json out = Json::Object();
    for (const char* folder : { "game/built", "game" }) {
        for (const auto& entry : std::filesystem::directory_iterator(folder)) {
            if (entry.path().extension() != ".json") continue;
            std::string name = entry.path().stem().string();
            std::ranges::replace(name, '-', '_');
            out.set(name, Json::parse(read_file(entry.path().string())));
        }
    }
    return out;
}

const Game& game() {
    static const Game loaded = Game::load(game_json());
    return loaded;
}

Options options_for(GearSet set) {
    Options out;
    out.set       = set;
    out.is_master = true;
    out.is_solo   = true;
    out.wants_withers = out.wants_dragons = true;
    out.power     = 29.0;
    out.wisdom    = 14.0;
    out.time      = 5.0;
    out.counts_first_hits = false;
    out.has_clear_boots   = true;
    return out;
}

void add_all_debuffs(Options& options) {
    options.has_last_breath  = true;
    options.lethality_stacks = 4;
    options.has_ice_spray    = true;
    options.has_poison       = true;
}
