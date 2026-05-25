#pragma once
#include "../util/overloaded.hpp"
#include "op.hpp"
#include "reg.hpp"
#include "value.hpp"
#include <format>
#include <optional>
#include <string>
#include <variant>

namespace golite::arm {

namespace instr {

struct Comment {
    std::string text;
};
struct BinOp {
    arm::BinOp op;
    Reg dst;
    Reg src1;
    Value src2;
};
struct Mov {
    Reg dst;
    Value src;
};
struct Movz {
    Reg dst;
    Value src;
};
struct Movk {
    Reg dst;
    Value src;
};
struct Lsl {
    Reg dst;
    Reg src;
    int shift;
};
struct Str {
    Reg src;
    Value dst;
};
struct Ldr {
    Reg dst;
    Value src;
};
struct Ret {};
struct Adrp {
    Reg dst;
    Value src;
};
struct Bl {
    std::string fn;
};
struct B {
    std::string label;
};
struct Cset {
    Reg dst;
    Cond cond;
};
struct Cmp {
    Reg op1;
    Value op2;
};
struct Cbnz {
    Reg cond;
    std::string label;
};

} // namespace instr

using Instr = std::variant<instr::Comment, instr::BinOp, instr::Mov,
                           instr::Movz, instr::Movk, instr::Lsl, instr::Str,
                           instr::Ldr, instr::Ret, instr::Adrp, instr::Bl,
                           instr::B, instr::Cset, instr::Cmp, instr::Cbnz>;

// -- format -------------------------------------------------------------------

inline auto fmt_instr(const Instr &i) -> std::string {
    return std::visit(
        overloaded{
            [](const instr::Comment &c) -> std::string {
                return "// " + c.text;
            },
            [](const instr::BinOp &b) -> std::string {
                return std::format("{} {}, {}, {}", fmt_binop(b.op),
                                   fmt_reg(b.dst), fmt_reg(b.src1),
                                   fmt_val(b.src2));
            },
            [](const instr::Mov &m) -> std::string {
                return std::format("mov {}, {}", fmt_reg(m.dst),
                                   fmt_val(m.src));
            },
            [](const instr::Movz &m) -> std::string {
                return std::format("movz {}, {}", fmt_reg(m.dst),
                                   fmt_val(m.src));
            },
            [](const instr::Movk &m) -> std::string {
                return std::format("movk {}, {}", fmt_reg(m.dst),
                                   fmt_val(m.src));
            },
            [](const instr::Lsl &l) -> std::string {
                return std::format("lsl {}, {}, #{}", fmt_reg(l.dst),
                                   fmt_reg(l.src), l.shift);
            },
            [](const instr::Str &s) -> std::string {
                return std::format("str {}, {}", fmt_reg(s.src),
                                   fmt_val(s.dst));
            },
            [](const instr::Ldr &l) -> std::string {
                return std::format("ldr {}, {}", fmt_reg(l.dst),
                                   fmt_val(l.src));
            },
            [](const instr::Ret &) -> std::string { return "ret"; },
            [](const instr::Adrp &a) -> std::string {
                return std::format("adrp {}, {}", fmt_reg(a.dst),
                                   fmt_val(a.src));
            },
            [](const instr::Bl &b) -> std::string { return "bl " + b.fn; },
            [](const instr::B &b) -> std::string { return "b " + b.label; },
            [](const instr::Cset &c) -> std::string {
                return std::format("cset {}, {}", fmt_reg(c.dst),
                                   fmt_cond(c.cond));
            },
            [](const instr::Cmp &c) -> std::string {
                return std::format("cmp {}, {}", fmt_reg(c.op1),
                                   fmt_val(c.op2));
            },
            [](const instr::Cbnz &c) -> std::string {
                return std::format("cbnz {}, {}", fmt_reg(c.cond), c.label);
            },
        },
        i);
}

// returns the result register of an instruction
// returns nullopt for void instructions
inline auto instr_result(const Instr &i) -> std::optional<Reg> {
    return std::visit(
        overloaded{
            [](const instr::Comment &) -> std::optional<Reg> {
                return std::nullopt;
            },
            [](const instr::BinOp &b) -> std::optional<Reg> { return b.dst; },
            [](const instr::Mov &m) -> std::optional<Reg> { return m.dst; },
            [](const instr::Movz &m) -> std::optional<Reg> { return m.dst; },
            [](const instr::Movk &m) -> std::optional<Reg> { return m.dst; },
            [](const instr::Lsl &l) -> std::optional<Reg> { return l.dst; },
            [](const instr::Str &) -> std::optional<Reg> {
                return std::nullopt;
            },
            [](const instr::Ldr &l) -> std::optional<Reg> { return l.dst; },
            [](const instr::Ret &) -> std::optional<Reg> {
                return std::nullopt;
            },
            [](const instr::Adrp &a) -> std::optional<Reg> { return a.dst; },
            [](const instr::Bl &) -> std::optional<Reg> {
                return std::nullopt;
            },
            [](const instr::B &) -> std::optional<Reg> { return std::nullopt; },
            [](const instr::Cset &c) -> std::optional<Reg> { return c.dst; },
            [](const instr::Cmp &) -> std::optional<Reg> {
                return std::nullopt;
            },
            [](const instr::Cbnz &) -> std::optional<Reg> {
                return std::nullopt;
            },
        },
        i);
}

} // namespace golite::arm
