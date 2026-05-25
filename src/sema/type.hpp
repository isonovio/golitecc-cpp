#pragma once
#include "../sema/op.hpp"
#include "../util/overloaded.hpp"
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace golite::sema {

namespace type {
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
} // namespace type

using Type = std::variant<type::Bool, type::Int, type::Void, type::StructPtr>;

// -- format -----------------------------------------------------------------

inline auto fmt_type(const Type &ty) -> std::string {
    return std::visit(overloaded{
                          [](type::Bool) -> std::string { return "bool"; },
                          [](type::Int) -> std::string { return "int"; },
                          [](type::Void) -> std::string { return "void"; },
                          [](type::StructPtr s) -> std::string {
                              return std::format("*{}", s.name);
                          },
                      },
                      ty);
}

// if op works for operand, return type of result
// otherwise return nullopt
inline auto binop_result_type(op::Bin op, Type operand) -> std::optional<Type> {
    switch (op) {
    case op::Bin::Or:
    case op::Bin::And:
        if (std::holds_alternative<type::Bool>(operand))
            return type::Bool{};
        return std::nullopt;

    case op::Bin::Eq:
    case op::Bin::Neq:
        if (std::holds_alternative<type::Int>(operand) ||
            std::holds_alternative<type::StructPtr>(operand))
            return type::Bool{};
        return std::nullopt;

    case op::Bin::Lt:
    case op::Bin::LtEq:
    case op::Bin::Gt:
    case op::Bin::GtEq:
        if (std::holds_alternative<type::Int>(operand))
            return type::Bool{};
        return std::nullopt;

    case op::Bin::Add:
    case op::Bin::Sub:
    case op::Bin::Mul:
    case op::Bin::Div:
        if (std::holds_alternative<type::Int>(operand))
            return type::Int{};
        return std::nullopt;
    }
    std::unreachable();
}

// if op works for operand, return type of result
// otherwise return nullopt
inline auto unop_result_type(op::Un op, Type operand) -> std::optional<Type> {
    switch (op) {
    case op::Un::Not:
        if (std::holds_alternative<type::Bool>(operand))
            return type::Bool{};
        return std::nullopt;
    case op::Un::Neg:
        if (std::holds_alternative<type::Int>(operand))
            return type::Int{};
        return std::nullopt;
    }
    std::unreachable();
}

} // namespace golite::sema
