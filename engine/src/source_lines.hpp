// What a number comes from as lines for the page, each with the lines it is made of.
#pragma once

#include "json.hpp"
#include "stat_sources.hpp"

#include <functional>

constexpr double NOTHING = 1e-6;

struct SourceLine { From from{}; std::string name; int level = 0; double amount = 0.0; std::vector<SourceLine> parts = {}; };

using ValueOf = std::function<double(const Stats&)>;

// Accessories, skills and the like are one source with parts
bool is_group(From from);
std::vector<StatSource> grouped(const std::vector<StatSource>& all);

std::vector<SourceLine> lines_of(const std::vector<StatSource>& sources, const ValueOf& value_of);
std::vector<SourceLine> without_owners(const std::vector<SourceLine>& lines); // the same enchant on several pieces is one line
Json json_of_lines(const std::vector<SourceLine>& lines);
