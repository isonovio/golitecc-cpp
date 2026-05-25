#pragma once

#include <string_view>
#include <utility>

namespace golite {

enum class BinOp { Or, And, Eq, Neq, Lt, LtEq, Gt, GtEq, Add, Sub, Mul, Div };
enum class UnOp { Not, Neg };

inline auto fmt_binop(BinOp op) -> std::string_view {
    switch (op) {
    case BinOp::Or:
        return "||";
    case BinOp::And:
        return "&&";
    case BinOp::Eq:
        return "==";
    case BinOp::Neq:
        return "!=";
    case BinOp::Lt:
        return "<";
    case BinOp::LtEq:
        return "<=";
    case BinOp::Gt:
        return ">";
    case BinOp::GtEq:
        return ">=";
    case BinOp::Add:
        return "+";
    case BinOp::Sub:
        return "-";
    case BinOp::Mul:
        return "*";
    case BinOp::Div:
        return "/";
    }
    std::unreachable();
}

inline auto fmt_unop(UnOp op) -> std::string_view {
    switch (op) {
    case UnOp::Not:
        return "!";
    case UnOp::Neg:
        return "-";
    }
    std::unreachable();
}

} // namespace golite
