// Upgrades that help against at least one boss but do not raise the damage overall.
#pragma once

#include "planner.hpp"

struct TradeOff { Step step; State after; };

std::vector<TradeOff> trade_offs(const Market& market, const State& start, const EveryBoss& every, std::optional<double> budget);
