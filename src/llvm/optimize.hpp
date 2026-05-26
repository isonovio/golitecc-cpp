#pragma once
#include "../util/overloaded.hpp"
#include "block.hpp"
#include "func.hpp"
#include "instr.hpp"
#include "module.hpp"
#include "op.hpp"
#include "value.hpp"
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace golite::llvm {

namespace detail {

// reg id -> constant value
using ConstLookup = std::unordered_map<std::string, Value>;

// lookup and substitute when found
// return {resolved_value, is_constant}.
inline auto resolve_val(const Value &v, const ConstLookup &lookup)
    -> std::pair<Value, bool> {
    if (auto *r = std::get_if<value::Register>(&v)) {
        if (auto it = lookup.find(r->id); it != lookup.end())
            return {it->second, true};
        return {v, false};
    }
    auto is_const = !std::holds_alternative<value::GlobalVar>(v) &&
                    !std::holds_alternative<value::LocalVar>(v);
    return {v, is_const};
}

// if can be constantly evaluated, return the folded value
inline auto fold_producing(instr::Producing &p, const ConstLookup &lookup)
    -> std::optional<Value> {
    return std::visit(
        overloaded{
            [](instr::Alloca &) -> std::optional<Value> {
                std::unreachable(); // eliminated by to_ssa
            },
            [&](instr::Load &i) -> std::optional<Value> {
                i.src = resolve_val(i.src, lookup).first;
                return std::nullopt;
            },
            [&](instr::BinOp &i) -> std::optional<Value> {
                auto [lhs, lhs_const] = resolve_val(i.lhs, lookup);
                auto [rhs, rhs_const] = resolve_val(i.rhs, lookup);
                i.lhs = lhs;
                i.rhs = rhs;
                if (!lhs_const || !rhs_const)
                    return std::nullopt;
                switch (i.op) {
                case BinOp::Or:
                    return Value{
                        value::I1Lit{std::get<value::I1Lit>(i.lhs).val ||
                                     std::get<value::I1Lit>(i.rhs).val}};
                case BinOp::And:
                    return Value{
                        value::I1Lit{std::get<value::I1Lit>(i.lhs).val &&
                                     std::get<value::I1Lit>(i.rhs).val}};
                case BinOp::Xor:
                    return Value{
                        value::I1Lit{bool(std::get<value::I1Lit>(i.lhs).val ^
                                          std::get<value::I1Lit>(i.rhs).val)}};
                case BinOp::Add:
                    return Value{
                        value::I64Lit{std::get<value::I64Lit>(i.lhs).val +
                                      std::get<value::I64Lit>(i.rhs).val}};
                case BinOp::Sub:
                    return Value{
                        value::I64Lit{std::get<value::I64Lit>(i.lhs).val -
                                      std::get<value::I64Lit>(i.rhs).val}};
                case BinOp::Mul:
                    return Value{
                        value::I64Lit{std::get<value::I64Lit>(i.lhs).val *
                                      std::get<value::I64Lit>(i.rhs).val}};
                case BinOp::SDiv:
                    return Value{
                        value::I64Lit{std::get<value::I64Lit>(i.lhs).val /
                                      std::get<value::I64Lit>(i.rhs).val}};
                }
                std::unreachable();
            },
            [&](instr::Icmp &i) -> std::optional<Value> {
                auto [lhs, lhs_const] = resolve_val(i.lhs, lookup);
                auto [rhs, rhs_const] = resolve_val(i.rhs, lookup);
                i.lhs = lhs;
                i.rhs = rhs;
                if (!lhs_const || !rhs_const)
                    return std::nullopt;
                switch (i.op) {
                case IcmpOp::Eq:
                    return Value{value::I1Lit{i.lhs == i.rhs}};
                case IcmpOp::Ne:
                    return Value{value::I1Lit{!(i.lhs == i.rhs)}};
                case IcmpOp::Sgt:
                    return Value{
                        value::I1Lit{std::get<value::I64Lit>(i.lhs).val >
                                     std::get<value::I64Lit>(i.rhs).val}};
                case IcmpOp::Slt:
                    return Value{
                        value::I1Lit{std::get<value::I64Lit>(i.lhs).val <
                                     std::get<value::I64Lit>(i.rhs).val}};
                case IcmpOp::Sge:
                    return Value{
                        value::I1Lit{std::get<value::I64Lit>(i.lhs).val >=
                                     std::get<value::I64Lit>(i.rhs).val}};
                case IcmpOp::Sle:
                    return Value{
                        value::I1Lit{std::get<value::I64Lit>(i.lhs).val <=
                                     std::get<value::I64Lit>(i.rhs).val}};
                }
                std::unreachable();
            },
            [&](instr::Call &i) -> std::optional<Value> {
                for (auto &arg : i.args)
                    arg = resolve_val(arg, lookup).first;
                return std::nullopt;
            },
            [&](instr::Bitcast &i) -> std::optional<Value> {
                i.src = resolve_val(i.src, lookup).first;
                return std::nullopt;
            },
            [&](instr::Gep &i) -> std::optional<Value> {
                i.ptr = resolve_val(i.ptr, lookup).first;
                return std::nullopt;
            },
            [&](instr::Phi &i) -> std::optional<Value> {
                for (auto &[blk, val] : i.entries)
                    val = resolve_val(val, lookup).first;
                return std::nullopt;
            },
        },
        p);
}

// return the possibly-updated instruction
// return nullopt when the instruction is folded away
inline auto fold_instr(instr::Instr ins, ConstLookup &lookup)
    -> std::optional<instr::Instr> {
    return std::visit(
        overloaded{
            [&](instr::Assign &i) -> std::optional<instr::Instr> {
                auto *dst_reg = std::get_if<value::Register>(&i.dst);
                auto const_val = fold_producing(i.src, lookup);
                if (const_val && dst_reg) {
                    lookup.emplace(dst_reg->id, *const_val);
                    return std::nullopt;
                }
                return ins;
            },
            [&](instr::Store &i) -> std::optional<instr::Instr> {
                i.src = resolve_val(i.src, lookup).first;
                i.dst = resolve_val(i.dst, lookup).first;
                return ins;
            },
            [&](instr::Ret &i) -> std::optional<instr::Instr> {
                i.val = resolve_val(i.val, lookup).first;
                return ins;
            },
            [](const instr::Br1 &) -> std::optional<instr::Instr> {
                return std::nullopt; // unreachable: terminators handled
                                     // separately
            },
            [&](instr::Br2 &i) -> std::optional<instr::Instr> {
                i.cond = resolve_val(i.cond, lookup).first;
                return ins;
            },
            [](const instr::Mov &) -> std::optional<instr::Instr> {
                std::unreachable(); // pseudo instruction should not exist here
            },
        },
        ins);
}

// terminator is never folded away
inline auto fold_terminator(instr::Instr ins, ConstLookup &lookup)
    -> instr::Instr {
    return std::visit(
        overloaded{
            [&](instr::Ret &i) -> instr::Instr {
                i.val = resolve_val(i.val, lookup).first;
                return ins;
            },
            [&](const instr::Br1 &) -> instr::Instr { return ins; },
            [&](instr::Br2 &i) -> instr::Instr {
                i.cond = resolve_val(i.cond, lookup).first;
                return ins;
            },
            [](const auto &) -> instr::Instr { std::unreachable(); },
        },
        ins);
}

inline auto fold_constants(InternFunc &fn) -> void {
    for (auto &blk : fn.blocks) {
        auto lookup = ConstLookup{};
        auto new_instrs = std::vector<instr::Instr>{};
        for (auto &i : blk.instrs) {
            if (auto result = fold_instr(std::move(i), lookup))
                new_instrs.push_back(std::move(*result));
        }
        blk.instrs = std::move(new_instrs);
        if (blk.terminator)
            blk.terminator =
                fold_terminator(std::move(*blk.terminator), lookup);
    }
}

} // namespace detail

inline auto optimize(Module &mod) -> void {
    for (auto &fn : mod.intern_funcs)
        detail::fold_constants(fn);
}

} // namespace golite::llvm
