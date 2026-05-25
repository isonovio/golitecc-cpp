#pragma once
#include <string_view>
#include <utility>

namespace golite::llvm {

// LLVM arithmetic/logical binary instruction opcodes
enum class BinOp { Add, Sub, Mul, SDiv, Or, And, Xor };

// LLVM integer comparison predicates
enum class IcmpOp { Eq, Ne, Sgt, Slt, Sge, Sle };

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
    case BinOp::Or:
        return "or";
    case BinOp::And:
        return "and";
    case BinOp::Xor:
        return "xor";
    }
    std::unreachable();
}

constexpr auto fmt_icmpop(IcmpOp op) -> std::string_view {
    switch (op) {
    case IcmpOp::Eq:
        return "eq";
    case IcmpOp::Ne:
        return "ne";
    case IcmpOp::Sgt:
        return "sgt";
    case IcmpOp::Slt:
        return "slt";
    case IcmpOp::Sge:
        return "sge";
    case IcmpOp::Sle:
        return "sle";
    }
    std::unreachable();
}

} // namespace golite::llvm
