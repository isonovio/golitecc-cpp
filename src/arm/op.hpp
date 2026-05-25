#pragma once
#include <string_view>
#include <utility>

namespace golite::arm {
enum class BinOp { Add, Sub, Mul, SDiv, And, Orr, Eor };
enum class Cond { Eq, Ne, Ge, Le, Gt, Lt };

constexpr auto fmt_binop(BinOp op) -> std::string_view {
    switch (op) {
    case BinOp::Add:
        return "add";
    case BinOp::Sub:
        return "sub";
    case BinOp::Mul:
        return "mul";
    case BinOp::SDiv:
        return "sdiv";
    case BinOp::And:
        return "and";
    case BinOp::Orr:
        return "orr";
    case BinOp::Eor:
        return "eor";
    }
    std::unreachable();
}

constexpr auto fmt_cond(Cond c) -> std::string_view {
    switch (c) {
    case Cond::Eq:
        return "eq";
    case Cond::Ne:
        return "ne";
    case Cond::Ge:
        return "ge";
    case Cond::Le:
        return "le";
    case Cond::Gt:
        return "gt";
    case Cond::Lt:
        return "lt";
    }
    std::unreachable();
}
} // namespace golite::arm
