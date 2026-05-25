#pragma once
#include "instr.hpp"
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace golite::arm {

struct Region {
    std::string id;
    std::vector<Instr> instrs;

    explicit Region(std::string_view id) : id{id} {}

    auto add(Instr i) -> void { instrs.push_back(std::move(i)); }

    // last non-comment instr
    auto prev_instr() const
        -> std::optional<std::reference_wrapper<const Instr>> {
        for (auto it = instrs.rbegin(); it != instrs.rend(); ++it)
            if (!std::holds_alternative<instr::Comment>(*it))
                return std::cref(*it);
        return std::nullopt;
    }

    auto fmt() const -> std::string {
        auto s = std::format("\t{}:\n", id);
        for (const auto &i : instrs)
            s += std::format("\t\t{}\n", fmt_instr(i));
        return s;
    }
};

} // namespace golite::arm
