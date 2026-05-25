#pragma once

#include <string_view>
#include <utility>

namespace golite::sema::op {

enum class Bin { Or, And, Eq, Neq, Lt, LtEq, Gt, GtEq, Add, Sub, Mul, Div };
enum class Un { Not, Neg };

inline auto fmt_binop(Bin op) -> std::string_view {
    switch (op) {
    case Bin::Or:
        return "||";
    case Bin::And:
        return "&&";
    case Bin::Eq:
        return "==";
    case Bin::Neq:
        return "!=";
    case Bin::Lt:
        return "<";
    case Bin::LtEq:
        return "<=";
    case Bin::Gt:
        return ">";
    case Bin::GtEq:
        return ">=";
    case Bin::Add:
        return "+";
    case Bin::Sub:
        return "-";
    case Bin::Mul:
        return "*";
    case Bin::Div:
        return "/";
    }
    std::unreachable();
}

inline auto fmt_unop(Un op) -> std::string_view {
    switch (op) {
    case Un::Not:
        return "!";
    case Un::Neg:
        return "-";
    }
    std::unreachable();
}

} // namespace golite::sema::op
