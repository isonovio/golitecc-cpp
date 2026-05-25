#pragma once
#include "region.hpp"
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace golite::arm {

struct Function {
    std::string id;
    std::vector<Region> regions;

    explicit Function(std::string_view id) : id{id} {}

    auto add_region(std::string_view region_id) -> Region & {
        regions.emplace_back(region_id);
        return regions.back();
    }

    auto fmt() const -> std::string {
        auto s = std::format("\t\t.type {}, %function\n", id);
        s += std::format("\t\t.global {}\n", id);
        s += "\t\t.p2align 2\n";
        s += std::format("{}:\n", id);
        for (const auto &r : regions)
            s += r.fmt();
        s += std::format("\t.size {}, (. - {})\n", id, id);
        return s;
    }
};

} // namespace golite::arm
