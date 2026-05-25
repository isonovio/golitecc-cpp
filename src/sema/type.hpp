#pragma once
#include "../ast/op.hpp"
#include "../util/overloaded.hpp"
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace golite::sema {

struct Bool {
    auto operator==(const Bool &) const -> bool = default;
};
struct Int {
    auto operator==(const Int &) const -> bool = default;
};
struct Void {
    auto operator==(const Void &) const -> bool = default;
};
struct StructPtr {
    std::string_view name;
    auto operator==(const StructPtr &) const -> bool = default;
};
using Type = std::variant<Bool, Int, Void, StructPtr>;

// -- format -----------------------------------------------------------------

inline auto fmt_type(const Type &ty) -> std::string {
    return std::visit(overloaded{
                          [](Bool) -> std::string { return "bool"; },
                          [](Int) -> std::string { return "int"; },
                          [](Void) -> std::string { return "void"; },
                          [](StructPtr s) -> std::string {
                              return std::format("*{}", s.name);
                          },
                      },
                      ty);
}

// if op works for operand, return type of result
// otherwise return nullopt
inline auto binop_result_type(BinOp op, Type operand) -> std::optional<Type> {
    switch (op) {
    case BinOp::Or:
    case BinOp::And:
        if (std::holds_alternative<Bool>(operand))
            return Bool{};
        return std::nullopt;

    case BinOp::Eq:
    case BinOp::Neq:
        if (std::holds_alternative<Int>(operand) ||
            std::holds_alternative<StructPtr>(operand))
            return Bool{};
        return std::nullopt;

    case BinOp::Lt:
    case BinOp::LtEq:
    case BinOp::Gt:
    case BinOp::GtEq:
        if (std::holds_alternative<Int>(operand))
            return Bool{};
        return std::nullopt;

    case BinOp::Add:
    case BinOp::Sub:
    case BinOp::Mul:
    case BinOp::Div:
        if (std::holds_alternative<Int>(operand))
            return Int{};
        return std::nullopt;
    }
    std::unreachable();
}

// if op works for operand, return type of result
// otherwise return nullopt
inline auto unop_result_type(UnOp op, Type operand) -> std::optional<Type> {
    switch (op) {
    case UnOp::Not:
        if (std::holds_alternative<Bool>(operand))
            return Bool{};
        return std::nullopt;
    case UnOp::Neg:
        if (std::holds_alternative<Int>(operand))
            return Int{};
        return std::nullopt;
    }
    std::unreachable();
}

} // namespace golite::sema
