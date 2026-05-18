#pragma once
#include <cstdint>
#include <string_view>
#include <variant>

namespace golite {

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

} // namespace golite
