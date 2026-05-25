#pragma once
#include "../util/overloaded.hpp"
#include "type.hpp"
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <variant>

namespace golite::llvm {

namespace value {

// ssa register: %_id
//  params use the param name
//  unnamed regs use "r{n}"
struct Register {
    std::string id;
    Type ty;
    auto operator==(const Register &) const -> bool = default;
};

// global variable reference: @name
struct GlobalVar {
    std::string name;
    Type ty; // always a pointer type
    auto operator==(const GlobalVar &) const -> bool = default;
};

// Alloca'd local: %name
struct LocalVar {
    std::string name;
    Type ty; // always a pointer type
    auto operator==(const LocalVar &) const -> bool = default;
};

struct I64Lit {
    std::int64_t val;
    auto operator==(const I64Lit &) const -> bool = default;
};
struct I32Lit {
    std::int32_t val;
    auto operator==(const I32Lit &) const -> bool = default;
};
struct I8Lit {
    std::int8_t val;
    auto operator==(const I8Lit &) const -> bool = default;
};
struct I1Lit {
    bool val;
    auto operator==(const I1Lit &) const -> bool = default;
};

struct VoidVal {
    auto operator==(const VoidVal &) const -> bool = default;
};

// typed null pointer
struct PtrNull {
    Type ty;
    auto operator==(const PtrNull &) const -> bool = default;
};

// raw llvm c"..." string literal embedded inline
struct StrLit {
    std::string cstr; // c"...\00" encoded
    std::size_t len;  // byte count including \00
    Type ty;          // [len x i8]
    auto operator==(const StrLit &) const -> bool = default;
};

} // namespace value

using Value =
    std::variant<value::Register, value::GlobalVar, value::LocalVar,
                 value::I64Lit, value::I32Lit, value::I8Lit, value::I1Lit,
                 value::VoidVal, value::PtrNull, value::StrLit>;

// -- get type ---------------------------------------------------------

inline auto ty_of(const Value &v) -> Type {
    return std::visit(
        overloaded{
            [](const value::Register &r) -> Type { return r.ty; },
            [](const value::GlobalVar &g) -> Type { return g.ty; },
            [](const value::LocalVar &l) -> Type { return l.ty; },
            [](const value::I64Lit &) -> Type { return t_i64; },
            [](const value::I32Lit &) -> Type { return t_i32; },
            [](const value::I8Lit &) -> Type { return t_i8; },
            [](const value::I1Lit &) -> Type { return t_i1; },
            [](const value::VoidVal &) -> Type { return t_void; },
            [](const value::PtrNull &p) -> Type { return p.ty; },
            [](const value::StrLit &s) -> Type { return s.ty; },
        },
        v);
}

// -- format ------------------------------------------------------------------

inline auto fmt_val(const Value &v) -> std::string {
    return std::visit(
        overloaded{
            [](const value::Register &r) -> std::string {
                return std::format("%_{}", r.id);
            },
            [](const value::GlobalVar &g) -> std::string {
                return "@" + g.name;
            },
            [](const value::LocalVar &l) -> std::string {
                return "%" + l.name;
            },
            [](const value::I64Lit &l) -> std::string {
                return std::format("{}", l.val);
            },
            [](const value::I32Lit &l) -> std::string {
                return std::format("{}", l.val);
            },
            [](const value::I8Lit &l) -> std::string {
                return std::format("{}", l.val);
            },
            [](const value::I1Lit &l) -> std::string {
                return l.val ? "1" : "0";
            },
            [](const value::VoidVal &) -> std::string { return ""; },
            [](const value::PtrNull &) -> std::string { return "null"; },
            [](const value::StrLit &s) -> std::string { return s.cstr; },
        },
        v);
}

// format in "type value" form used in most instruction operands
inline auto typed_val(const Value &v) -> std::string {
    return std::format("{} {}", fmt_type(ty_of(v)), fmt_val(v));
}

// -- helpers -----------------------------------------------------------------

inline auto i64(std::int64_t n) -> Value { return value::I64Lit{n}; }
inline auto i32(std::int32_t n) -> Value { return value::I32Lit{n}; }
inline auto i1(bool b) -> Value { return value::I1Lit{b}; }
inline auto null_ptr(Type ty) -> Value { return value::PtrNull{std::move(ty)}; }

inline const Value i64_zero = value::I64Lit{0};
inline const Value i32_zero = value::I32Lit{0};
inline const Value i1_false = value::I1Lit{false};
inline const Value i1_true = value::I1Lit{true};
inline const Value void_val = value::VoidVal{};

// zero/null default for a type (used for entry-block initialisation in SSA)
inline auto default_val(const Type &ty) -> Value {
    return std::visit(overloaded{
                          [](const type::I1 &) -> Value { return i1_false; },
                          [](const type::I8 &) -> Value { return i32(0); },
                          [](const type::I32 &) -> Value { return i32(0); },
                          [](const type::I64 &) -> Value { return i64_zero; },
                          [](const type::Void &) -> Value { return void_val; },
                          [](const type::Ptr &p) -> Value {
                              return value::PtrNull{type::Ptr{p.pointee}};
                          },
                          [](const auto &) -> Value { std::unreachable(); },
                      },
                      ty);
}

} // namespace golite::llvm
