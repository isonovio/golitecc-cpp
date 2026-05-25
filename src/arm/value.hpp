#pragma once
#include "../util/overloaded.hpp"
#include "reg.hpp"
#include <format>
#include <string>
#include <utility>
#include <variant>

namespace golite::arm {

constexpr int IMM_MAX = 4095;

namespace value {
struct Imm {
    int val;
};
// memory address [base, #(offset*8)]
struct MemLocale {
    Reg base;
    int offset;
};
// :lo12:sym
struct Lo12 {
    std::string sym;
};
// global symbol reference
struct Label {
    std::string name;
};

} // namespace value
using Value =
    std::variant<Reg, value::Imm, value::MemLocale, value::Lo12, value::Label>;

// -- format ------------------------------------------------------------------

inline auto fmt_val(const Value &v) -> std::string {
    return std::visit(
        overloaded{
            [](Reg r) -> std::string { return std::string{fmt_reg(r)}; },
            [](const value::Imm &i) -> std::string {
                return std::format("#{}", i.val);
            },
            [](const value::MemLocale &m) -> std::string {
                if (m.offset == 0)
                    return std::format("[{}]", fmt_reg(m.base));
                return std::format("[{}, #{}]", fmt_reg(m.base), m.offset * 8);
            },
            [](const value::Lo12 &l) -> std::string {
                return std::format(":lo12:{}", l.sym);
            },
            [](const value::Label &l) -> std::string { return l.name; },
        },
        v);
}

// -- helpers ------------------------------------------------------------------
inline auto imm(int v) -> Value { return value::Imm{v}; }
inline auto imm_offset(int slots) -> Value { return value::Imm{slots * 8}; }
inline auto mem(Reg base, int offset = 0) -> Value {
    return value::MemLocale{base, offset};
}
inline auto lo12(std::string sym) -> Value {
    return value::Lo12{std::move(sym)};
}
inline auto label(std::string name) -> Value {
    return value::Label{std::move(name)};
}

} // namespace golite::arm
