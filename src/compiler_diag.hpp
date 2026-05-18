#pragma once
#include "compiler_phase.hpp"
#include "source_loc.hpp"
#include <cstdio>
#include <format>
#include <print>
#include <string>
#include <vector>

namespace golite {

struct Diag {
    SourceLoc loc;
    Phase phase;
    std::string message;

    [[nodiscard]] auto to_string() const -> std::string {
        return std::format("[{}] {}:{}: {}", phase_name(phase), loc.line,
                           loc.col, message);
    }
};

using Diags = std::vector<Diag>;

inline auto print_diags(const Diags &diags) -> void {
    for (const auto &d : diags) {
        std::println(stderr, "{}", d.to_string());
    }
}

} // namespace golite
