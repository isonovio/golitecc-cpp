#pragma once
#include <cstdint>
#include <format>
#include <string>

namespace golite {

struct SourceLoc {
    uint32_t line = 0;
    uint32_t col = 0;

    [[nodiscard]] auto to_string() const -> std::string {
        return std::format("{}:{}", line, col);
    }

    auto operator==(const SourceLoc &) const -> bool = default;
};

} // namespace golite
