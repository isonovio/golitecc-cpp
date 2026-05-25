#pragma once
#include "../comp/source_loc.hpp"
#include "lexeme.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace golite::ls {

struct LexemeStream {
    std::unique_ptr<std::string> source;
    std::vector<Lexeme> lexemes;
    std::vector<SourceLoc> locs;

    explicit LexemeStream(std::unique_ptr<std::string> src)
        : source{std::move(src)} {}

    auto push(Lexeme lex, SourceLoc loc) -> void {
        lexemes.push_back(std::move(lex));
        locs.push_back(loc);
    }

    [[nodiscard]] auto size() const -> std::size_t { return lexemes.size(); }

    [[nodiscard]] auto fmt() const -> std::string {
        if (locs.empty())
            return {};

        auto line_w = static_cast<int>(
            std::format("{}", std::ranges::max(locs, {}, &SourceLoc::line).line)
                .size());
        auto col_w = static_cast<int>(
            std::format("{}", std::ranges::max(locs, {}, &SourceLoc::col).col)
                .size());

        auto result = std::string{};
        for (auto i = std::size_t{0}; i < lexemes.size(); ++i) {
            result += std::format("<{:>{}}, {:>{}}> {}\n", locs[i].line, line_w,
                                  locs[i].col, col_w, fmt_lexeme(lexemes[i]));
        }
        return result;
    }
};

} // namespace golite::ls
