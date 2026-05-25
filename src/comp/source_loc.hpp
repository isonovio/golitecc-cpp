#pragma once
#include <cstddef>
#include <format>
#include <string>

namespace golite {

struct SourceLoc {
    size_t line = 0;
    size_t col = 0;

    [[nodiscard]] auto to_string() const -> std::string {
        return std::format("{}:{}", line, col);
    }

    auto operator==(const SourceLoc &) const -> bool = default;
};

} // namespace golite
