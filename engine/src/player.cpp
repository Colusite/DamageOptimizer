#include "player.hpp"

#include "damage.hpp"
#include "helpers.hpp"

#include <cmath>

void Options::read(const Fields& in) {
    in.need("set", set);
    in.need("is_master", is_master);
    in.need("is_solo", is_solo);
    in.need("wants_withers", wants_withers);
    in.need("wants_dragons", wants_dragons);
    in.need("has_separate_withers", has_separate_withers);
    in.need("power", power);
    in.need("wisdom", wisdom);
    in.need("time", time);
    in.need("stone", stone);
    in.need("has_last_breath", has_last_breath);
    in.need("lethality_stacks", lethality_stacks);
    in.need("has_ice_spray", has_ice_spray);
    in.need("has_poison", has_poison);
    in.take("nearby", nearby);
    in.take("speed_cap", speed_cap);
    in.need("uses_cloak", uses_cloak);
    in.take("counts_first_hits", counts_first_hits);
    in.need("has_clear_boots", has_clear_boots);
}
