#pragma once
#include "../util/overloaded.hpp"
#include "block.hpp"
#include "func.hpp"
#include "instr.hpp"
#include "module.hpp"
#include "type.hpp"
#include "value.hpp"
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace golite::llvm {

// -- types --------------------------------------------------------------------

// fmt_val(LocalVar) / fmt_val(Register) -> current SSA value
using VarMap = std::unordered_map<std::string, Value>;
struct PhiPair {
    value::Register reg;
    instr::Phi phi;
};
// fmt_val(LocalVar) -> PhiPair
using PhiMap = std::unordered_map<std::string, PhiPair>;

// -- helpers ------------------------------------------------------------------

// replace v with its current SSA mapping
// if not found, return v
inline auto replace_with(const Value &v, const VarMap &vars) -> Value {
    if (std::holds_alternative<value::LocalVar>(v) ||
        std::holds_alternative<value::Register>(v)) {
        auto it = vars.find(fmt_val(v));
        if (it != vars.end())
            return it->second;
    }
    return v;
}

// if all phi entries carry the same value, return it
// otherwise, return std::nullopt
inline auto phi_all_same(const instr::Phi &phi) -> std::optional<Value> {
    if (phi.entries.empty())
        return std::nullopt;
    const auto &first = phi.entries[0].second;
    for (const auto &[bid, v] : phi.entries)
        if (v != first)
            return std::nullopt;
    return first;
}

// given block b, computer in-vars
inline auto get_in_vars(InternFunc &fn, const Block &b,
                        const std::vector<VarMap> &outs,
                        std::vector<PhiMap> &phi_maps) -> VarMap {
    // entry block: init with default values
    if (b.id == 0) {
        auto in = VarMap{};
        for (const auto &[name, local] : fn.local_vars) {
            auto lv_ty = ty_of(Value{local});
            auto *ptr = type_get_if<type::Ptr>(&lv_ty);
            in[fmt_val(Value{local})] = default_val(*ptr->pointee);
        }
        return in;
    }

    // other blocks: collect from preds
    auto in_vars =
        std::unordered_map<std::string,
                           std::vector<std::pair<std::size_t, Value>>>{};
    for (auto pred_id : b.preds)
        for (const auto &[key, val] : outs[pred_id])
            in_vars[key].push_back({pred_id, val});

    auto in = VarMap{};
    for (auto &[key, entries] : in_vars) {
        instr::Phi phi;
        phi.entries = entries;

        if (auto same = phi_all_same(phi)) {
            in[key] = *same; // all preds agree — no phi needed
        } else {
            auto &phi_map = phi_maps[b.id];
            auto it = phi_map.find(key);
            if (it != phi_map.end()) {
                it->second.phi =
                    phi; // reuse existing register, refresh entries
                in[key] = Value{it->second.reg};
            } else {
                // First time — allocate a fresh register for the phi result.
                auto phi_ty = ty_of(entries[0].second);
                auto reg = fn.new_register(phi_ty);
                phi_map[key] = PhiPair{reg, phi};
                in[key] = Value{reg};
            }
        }
    }
    return in;
}

// -- resolve instrs ---------------------------------------------------

// return nullopt if deleted
inline auto resolve_producing(const instr::Producing &p, const Value &dst,
                              VarMap &vars) -> std::optional<instr::Producing> {
    return std::visit(
        overloaded{
            // -- alloca: always deleted
            [](const instr::Alloca &) -> std::optional<instr::Producing> {
                return std::nullopt;
            },
            // -- load: delete if local
            [&](const instr::Load &l) -> std::optional<instr::Producing> {
                auto key = fmt_val(l.src);
                if (vars.count(key)) {
                    // Track dst register → current SSA value of the local var.
                    vars[fmt_val(dst)] = replace_with(l.src, vars);
                    return std::nullopt; // delete load
                }
                return l; // load from global — keep
            },
            [&](instr::BinOp b) -> std::optional<instr::Producing> {
                b.lhs = replace_with(b.lhs, vars);
                b.rhs = replace_with(b.rhs, vars);
                return b;
            },
            [&](instr::Icmp i) -> std::optional<instr::Producing> {
                i.lhs = replace_with(i.lhs, vars);
                i.rhs = replace_with(i.rhs, vars);
                return i;
            },
            [&](instr::Call c) -> std::optional<instr::Producing> {
                for (auto &arg : c.args)
                    arg = replace_with(arg, vars);
                return c;
            },
            [&](instr::Bitcast b) -> std::optional<instr::Producing> {
                b.src = replace_with(b.src, vars);
                return b;
            },
            [&](instr::Gep g) -> std::optional<instr::Producing> {
                g.ptr = replace_with(g.ptr, vars);
                return g;
            },
            [](const instr::Phi &ph) -> std::optional<instr::Producing> {
                return ph; // phi nodes are managed separately
            },
        },
        p);
}

// return nullopt if deleted
inline auto resolve_instr(const instr::Instr &ins, VarMap &vars)
    -> std::optional<instr::Instr> {
    return std::visit(
        overloaded{
            [&](const instr::Assign &a) -> std::optional<instr::Instr> {
                auto src = resolve_producing(a.src, a.dst, vars);
                if (!src)
                    return std::nullopt;
                return instr::Assign{a.dst, *src};
            },
            // -- store: delete if local
            [&](const instr::Store &s) -> std::optional<instr::Instr> {
                auto src = replace_with(s.src, vars);
                auto key = fmt_val(s.dst);
                // local
                if (vars.count(key)) {
                    vars[key] = src;
                    return std::nullopt;
                }
                // global
                return instr::Store{src, s.dst};
            },
            [&](const instr::Ret &r) -> std::optional<instr::Instr> {
                return instr::Ret{replace_with(r.val, vars)};
            },
            [](const instr::Br1 &b) -> std::optional<instr::Instr> {
                return b;
            },
            [&](const instr::Br2 &b) -> std::optional<instr::Instr> {
                return instr::Br2{replace_with(b.cond, vars), b.then_, b.else_};
            },
            [](const instr::Mov &) -> std::optional<instr::Instr> {
                std::unreachable(); // pseudo: only used post-SSA
            },
        },
        ins);
}

// -- passes ------------------------------------------------------------------

// given InternFunc, linearise it's cfg into reverse post-order
//  store order by populating block ids in fn.rpo
inline auto linearize(InternFunc &fn) -> void {
    auto n = fn.blocks.size();
    if (n == 0)
        return;

    auto visited = std::vector<bool>(n, false);
    auto post = std::vector<std::size_t>{}; // rpo
    post.reserve(n);

    struct Frame {
        std::size_t id;
        int child_idx; // next succ to explore, counting down
    };

    visited[0] = true;
    auto stack = std::vector<Frame>{
        {0, static_cast<int>(fn.blocks[0].succs.size()) - 1}};

    while (!stack.empty()) {
        auto &top = stack.back();
        auto &v = fn.blocks[top.id];

        if (top.child_idx >= 0) {
            auto w_id = v.succs[static_cast<std::size_t>(top.child_idx--)];
            if (!visited[w_id]) {
                visited[w_id] = true;
                stack.push_back(
                    {w_id, static_cast<int>(fn.blocks[w_id].succs.size()) - 1});
            }
            continue;
        }

        post.push_back(top.id);
        stack.pop_back();
    }

    std::reverse(post.begin(), post.end());
    fn.rpo = std::move(post);
}

// given an InternFunc, convert it from stack-based to SSA form in place
inline auto to_ssa(InternFunc &fn) -> void {
    linearize(fn);

    auto n = fn.blocks.size();
    auto outs = std::vector<VarMap>{n};
    auto phi_maps = std::vector<PhiMap>{n};

    // -- fixpoint algorithm
    for (;;) {
        bool changed = false;
        for (auto bid : fn.rpo) {
            auto &b = fn.blocks[bid];

            auto cur = get_in_vars(fn, b, outs, phi_maps);

            // update cur according to store instructions
            for (const auto &ins : b.instrs) {
                if (auto *st = std::get_if<instr::Store>(&ins)) {
                    auto key = fmt_val(st->dst);
                    if (cur.count(key))
                        cur[key] = st->src;
                }
            }

            if (outs[bid] != cur)
                changed = true;
            outs[bid] = cur;
        }
        if (!changed)
            break;
    }

    // -- resolve instrs: remove stack instrs, update registers
    std::vector<VarMap> all_vars(n);
    for (auto bid : fn.rpo) {
        auto &b = fn.blocks[bid];
        auto vars = get_in_vars(fn, b, outs, phi_maps);

        // body
        std::vector<instr::Instr> new_instrs;
        for (const auto &ins : b.instrs) {
            if (auto r = resolve_instr(ins, vars))
                new_instrs.push_back(*r);
        }
        b.instrs = std::move(new_instrs);

        // terminator.
        if (b.terminator) {
            if (auto r = resolve_instr(*b.terminator, vars))
                b.terminator = *r;
        }

        all_vars[bid] = vars;
    }

    // -- update phis to use the correct variables
    for (auto bid : fn.rpo) {
        for (auto &[key, pair] : phi_maps[bid]) {
            for (auto &[pred_id, val] : pair.phi.entries)
                val = replace_with(val, all_vars[pred_id]);
        }
    }

    // -- prepend phi instructions to the beginning of each block
    for (auto bid : fn.rpo) {
        auto &b = fn.blocks[bid];
        auto &phi_map = phi_maps[bid];
        if (phi_map.empty())
            continue;
        std::vector<instr::Instr> phi_instrs;
        for (const auto &[key, pair] : phi_map)
            phi_instrs.push_back(instr::Assign{Value{pair.reg}, pair.phi});
        phi_instrs.insert(phi_instrs.end(),
                          std::make_move_iterator(b.instrs.begin()),
                          std::make_move_iterator(b.instrs.end()));
        b.instrs = std::move(phi_instrs);
    }
}

inline auto to_ssa(Module &mod) -> void {
    for (auto &fn : mod.intern_funcs)
        to_ssa(fn);
}

} // namespace golite::llvm
