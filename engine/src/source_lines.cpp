#include "source_lines.hpp"

#include "helpers.hpp"

#include <cmath>

bool is_group(From from) {
    return from == From::Skills || from == From::Slayers || from == From::Buffs || from == From::Essence || from == From::Shards || from == From::Accessories;
}

std::vector<StatSource> grouped(const std::vector<StatSource>& all) {
    std::vector<StatSource> out;
    for (const StatSource& one : all) {
        if (!is_group(one.from)) { out.push_back(one); continue; }
        auto group = std::ranges::find_if(out, [&](const StatSource& other) { return other.from == one.from; });
        if (group == out.end()) group = out.insert(out.end(), { one.from, "", 0, {} });
        group->stats.add_all(one.stats);
        group->parts.push_back(one);
    }
    return out;
}

static SourceLine line_of(const StatSource& source, const ValueOf& value_of) {
    SourceLine out{ source.from, source.name, source.level, value_of(source.stats) };
    for (const StatSource& part : source.parts) {
        SourceLine line = line_of(part, value_of);
        if (std::abs(line.amount) > NOTHING) out.parts.push_back(line);
    }
    if (is_group(source.from)) sort_highest_first(out.parts, [](const SourceLine& line) { return line.amount; });
    return out;
}

std::vector<SourceLine> lines_of(const std::vector<StatSource>& sources, const ValueOf& value_of) {
    std::vector<SourceLine> out;
    for (const StatSource& source : sources) {
        SourceLine line = line_of(source, value_of);
        if (std::abs(line.amount) > NOTHING) out.push_back(line);
    }
    return out;
}

std::vector<SourceLine> without_owners(const std::vector<SourceLine>& lines) {
    std::vector<SourceLine> out;
    auto add = [&](const SourceLine& line, const std::string& owner) {
        const std::string& name = line.name.empty() ? owner : line.name;
        auto same = std::ranges::find_if(out, [&](const SourceLine& other) { return other.from == line.from && other.name == name && other.level == line.level; });
        if (same == out.end()) out.push_back({ line.from, name, line.level, line.amount });
        else same->amount += line.amount;
    };
    for (const SourceLine& line : lines) {
        if (line.parts.empty()) add(line, "");
        for (const SourceLine& part : line.parts) add(part, line.name);
    }
    sort_highest_first(out, [](const SourceLine& line) { return line.amount; });
    return out;
}

Json json_of_lines(const std::vector<SourceLine>& lines) {
    Json out = Json::List();
    for (const SourceLine& line : lines)
        out.push(json_of({ { "from", line.from }, { "name", line.name }, { "level", line.level }, { "amount", line.amount }, { "parts", json_of_lines(line.parts) } }));
    return out;
}
