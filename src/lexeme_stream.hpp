#pragma once
#include "lexeme.hpp"
#include "source_loc.hpp"
#include "util.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <memory>
#include <print>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace golite {

[[nodiscard]] inline auto lexeme_to_string(const Lexeme &lex) -> std::string {
    return std::visit(overloaded{
                          [](tok::LBrace) -> std::string { return "{"; },
                          [](tok::RBrace) -> std::string { return "}"; },
                          [](tok::LParen) -> std::string { return "("; },
                          [](tok::RParen) -> std::string { return ")"; },
                          [](tok::LBrack) -> std::string { return "["; },
                          [](tok::RBrack) -> std::string { return "]"; },
                          [](tok::Semi) -> std::string { return ";"; },
                          [](tok::Comma) -> std::string { return ","; },
                          [](tok::Dot) -> std::string { return "."; },
                          [](tok::Eq) -> std::string { return "="; },
                          [](tok::Bang) -> std::string { return "!"; },
                          [](tok::AndAnd) -> std::string { return "&&"; },
                          [](tok::OrOr) -> std::string { return "||"; },
                          [](tok::EqEq) -> std::string { return "=="; },
                          [](tok::BangEq) -> std::string { return "!="; },
                          [](tok::Lt) -> std::string { return "<"; },
                          [](tok::LtEq) -> std::string { return "<="; },
                          [](tok::Gt) -> std::string { return ">"; },
                          [](tok::GtEq) -> std::string { return ">="; },
                          [](tok::Plus) -> std::string { return "+"; },
                          [](tok::Minus) -> std::string { return "-"; },
                          [](tok::Slash) -> std::string { return "/"; },
                          [](tok::Star) -> std::string { return "*"; },
                          [](tok::KwType) -> std::string { return "type"; },
                          [](tok::KwInt) -> std::string { return "int"; },
                          [](tok::KwBool) -> std::string { return "bool"; },
                          [](tok::KwStruct) -> std::string { return "struct"; },
                          [](tok::KwVar) -> std::string { return "var"; },
                          [](tok::KwFunc) -> std::string { return "func"; },
                          [](tok::KwTrue) -> std::string { return "true"; },
                          [](tok::KwFalse) -> std::string { return "false"; },
                          [](tok::KwNil) -> std::string { return "nil"; },
                          [](tok::KwReturn) -> std::string { return "return"; },
                          [](tok::KwNew) -> std::string { return "new"; },
                          [](tok::KwDelete) -> std::string { return "delete"; },
                          [](tok::KwScan) -> std::string { return "scan"; },
                          [](tok::KwPrintf) -> std::string { return "printf"; },
                          [](tok::KwIf) -> std::string { return "if"; },
                          [](tok::KwElse) -> std::string { return "else"; },
                          [](tok::KwFor) -> std::string { return "for"; },
                          [](tok::Ident t) -> std::string {
                              return std::format("ID({})", t.name);
                          },
                          [](tok::IntLit t) -> std::string {
                              return std::format("INT({})", t.value);
                          },
                          [](tok::StrLit t) -> std::string {
                              return std::format("STR(\"{}\")", t.text);
                          },
                          [](tok::Eof) -> std::string { return "EOF"; },
                      },
                      lex);
}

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

    auto print() const -> void {
        if (locs.empty())
            return;

        auto line_w = static_cast<int>(
            std::format("{}", std::ranges::max(locs, {}, &SourceLoc::line).line)
                .size());
        auto col_w = static_cast<int>(
            std::format("{}", std::ranges::max(locs, {}, &SourceLoc::col).col)
                .size());

        for (auto i = std::size_t{0}; i < lexemes.size(); ++i) {
            std::println("<{:>{}}, {:>{}}> {}", locs[i].line, line_w,
                         locs[i].col, col_w, lexeme_to_string(lexemes[i]));
        }
    }
};

} // namespace golite
