// Higher levels that make new upgrades possible, each with everything it unlocks. `end` is after everything in the list.
#pragma once

#include "report.hpp"

std::vector<Json> level_goals(const Planner& planner, const Profile& profile, const Report& report, const State& now, const State& end);
