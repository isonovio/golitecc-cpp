#pragma once
#include "../util/overloaded.hpp"
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <variant>

namespace golite::ls {

namespace tok {

// symbols
struct LBrace {};
struct RBrace {};
struct LParen {};
struct RParen {};
struct LBrack {};
struct RBrack {};
struct Semi {};
struct Comma {};
struct Dot {};

// operators
struct Eq {};     // =
struct Bang {};   // !
struct AndAnd {}; // &&
struct OrOr {};   // ||
struct EqEq {};   // ==   BangEq: !=
struct BangEq {};
struct Lt {};
struct LtEq {}; // <  <=
struct Gt {};
struct GtEq {}; // >  >=
struct Plus {};
struct Minus {};
struct Slash {};
struct Star {};

// keywords
struct KwType {};
struct KwInt {};
struct KwBool {};
struct KwStruct {};
struct KwVar {};
struct KwFunc {};
struct KwTrue {};
struct KwFalse {};
struct KwNil {};
struct KwReturn {};
struct KwNew {};
struct KwDelete {};
struct KwScan {};
struct KwPrintf {};
struct KwIf {};
struct KwElse {};
struct KwFor {};

// value-carrying
struct Ident {
    std::string_view name;
};
struct IntLit {
    std::int64_t value;
};
struct StrLit {
    std::string_view text; // no surrounding quotes
};

struct Eof {};

} // namespace tok

using Lexeme = std::variant<
    tok::LBrace, tok::RBrace, tok::LParen, tok::RParen, tok::LBrack,
    tok::RBrack, tok::Semi, tok::Comma, tok::Dot, tok::Eq, tok::Bang,
    tok::AndAnd, tok::OrOr, tok::EqEq, tok::BangEq, tok::Lt, tok::LtEq, tok::Gt,
    tok::GtEq, tok::Plus, tok::Minus, tok::Slash, tok::Star, tok::KwType,
    tok::KwInt, tok::KwBool, tok::KwStruct, tok::KwVar, tok::KwFunc,
    tok::KwTrue, tok::KwFalse, tok::KwNil, tok::KwReturn, tok::KwNew,
    tok::KwDelete, tok::KwScan, tok::KwPrintf, tok::KwIf, tok::KwElse,
    tok::KwFor, tok::Ident, tok::IntLit, tok::StrLit, tok::Eof>;

[[nodiscard]] inline auto fmt_lexeme(const Lexeme &lex) -> std::string {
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

} // namespace golite::ls
