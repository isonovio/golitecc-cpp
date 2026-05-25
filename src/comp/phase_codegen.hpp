#pragma once
#include "../arm/instr.hpp"
#include "../arm/op.hpp"
#include "../arm/program.hpp"
#include "../arm/reg.hpp"
#include "../arm/region.hpp"
#include "../arm/value.hpp"
#include "../llvm/func.hpp"
#include "../llvm/instr.hpp"
#include "../llvm/module.hpp"
#include "../llvm/op.hpp"
#include "../llvm/type.hpp"
#include "../llvm/value.hpp"
#include "../util/overloaded.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace golite {

namespace detail {

// -- out-of-SSA models -----------------------------------------------------

struct OOSInstr {
    int id;
    llvm::instr::Instr instr;
};

struct OOSBlock {
    std::size_t block_id;
    std::vector<OOSInstr> instrs;
    int start;
    int end; // id of last instr (-1 if empty)

    OOSBlock(std::size_t bid, int first_id)
        : block_id{bid}, start{first_id}, end{first_id - 1} {}

    auto add(llvm::instr::Instr i) -> void {
        ++end;
        instrs.push_back(OOSInstr{end, std::move(i)});
    }
};

struct OOSRegister {
    std::string name;
    int start; // -1 for function params
    int end;
    arm::Reg physical = arm::Reg::X10; // placeholder until alloc
    int spill_offset = -1;             // -1 = not spilled
};

struct OOSFunc {
    const llvm::InternFunc &fn;
    std::vector<OOSBlock> blocks;
    std::unordered_map<std::string, OOSRegister> registers;
    int spill = 0;
    std::unordered_set<arm::Reg> used_regs;

    explicit OOSFunc(const llvm::InternFunc &fn) : fn{fn} {}

    auto sorted_regs_by_start() -> std::vector<OOSRegister *> {
        std::vector<OOSRegister *> v;
        v.reserve(registers.size());
        for (auto &[name, r] : registers)
            v.push_back(&r);
        std::sort(v.begin(), v.end(),
                  [](const OOSRegister *a, const OOSRegister *b) {
                      return a->start < b->start;
                  });
        return v;
    }
};

// -- out-of-SSA transformation ---------------------------------------------

inline auto build_oos(const llvm::InternFunc &fn) -> OOSFunc {
    OOSFunc oos{fn};

    // collect pseudo instructions for phi nodes
    std::unordered_map<std::size_t, std::vector<llvm::instr::Mov>> movs;

    for (auto bid : fn.rpo) {
        const auto &b = fn.blocks[bid];
        for (const auto &ins : b.instrs) {
            const auto *assign = std::get_if<llvm::instr::Assign>(&ins);
            if (!assign)
                break;
            const auto *phi = std::get_if<llvm::instr::Phi>(&assign->src);
            if (!phi) // because phis appear at the beginning of a block
                break;
            for (const auto &[pred_id, src] : phi->entries)
                movs[pred_id].push_back(llvm::instr::Mov{assign->dst, src});
        }
    }

    // block = non-phi instrs + movs + terminator
    for (auto bid : fn.rpo) {
        const auto &b = fn.blocks[bid];
        int start = oos.blocks.empty() ? 0 : oos.blocks.back().end + 1;
        auto &ob = oos.blocks.emplace_back(bid, start);

        for (const auto &ins : b.instrs) {
            if (auto *a = std::get_if<llvm::instr::Assign>(&ins))
                if (std::holds_alternative<llvm::instr::Phi>(a->src))
                    continue;
            ob.add(ins);
        }
        if (auto it = movs.find(bid); it != movs.end())
            for (auto &m : it->second)
                ob.add(m);
        if (b.terminator)
            ob.add(*b.terminator);
    }
    return oos;
}

// -- liveness analysis -----------------------------------------------------

inline auto reg_name_of(const llvm::Value &v) -> std::optional<std::string> {
    if (const auto *r = std::get_if<llvm::value::Register>(&v))
        return r->id;
    return std::nullopt;
}

// returns (def, uses) for a producing instruction
inline auto liveness_producing(const llvm::instr::Producing &p)
    -> std::vector<std::string> {
    auto add = [](std::vector<std::string> &v, const llvm::Value &val) {
        if (auto n = reg_name_of(val))
            v.push_back(*n);
    };
    std::vector<std::string> uses;
    std::visit(overloaded{
                   [](const llvm::instr::Alloca &) {},
                   [&](const llvm::instr::Load &l) { add(uses, l.src); },
                   [&](const llvm::instr::BinOp &b) {
                       add(uses, b.lhs);
                       add(uses, b.rhs);
                   },
                   [&](const llvm::instr::Icmp &i) {
                       add(uses, i.lhs);
                       add(uses, i.rhs);
                   },
                   [&](const llvm::instr::Call &c) {
                       for (auto &a : c.args)
                           add(uses, a);
                   },
                   [&](const llvm::instr::Bitcast &b) { add(uses, b.src); },
                   [&](const llvm::instr::Gep &g) { add(uses, g.ptr); },
                   [](const llvm::instr::Phi &) { std::unreachable(); },
               },
               p);
    return uses;
}

struct LivenessResult {
    std::optional<std::string> def;
    std::vector<std::string> uses;
};

inline auto liveness_of(const llvm::instr::Instr &ins) -> LivenessResult {
    auto add = [](std::vector<std::string> &v, const llvm::Value &val) {
        if (auto n = reg_name_of(val))
            v.push_back(*n);
    };
    return std::visit(overloaded{
                          [&](const llvm::instr::Assign &a) -> LivenessResult {
                              auto uses = liveness_producing(a.src);
                              return {reg_name_of(a.dst), std::move(uses)};
                          },
                          [&](const llvm::instr::Store &s) -> LivenessResult {
                              std::vector<std::string> uses;
                              add(uses, s.src);
                              add(uses, s.dst);
                              return {std::nullopt, std::move(uses)};
                          },
                          [&](const llvm::instr::Ret &r) -> LivenessResult {
                              std::vector<std::string> uses;
                              add(uses, r.val);
                              return {std::nullopt, std::move(uses)};
                          },
                          [](const llvm::instr::Br1 &) -> LivenessResult {
                              return {std::nullopt, {}};
                          },
                          [&](const llvm::instr::Br2 &b) -> LivenessResult {
                              std::vector<std::string> uses;
                              add(uses, b.cond);
                              return {std::nullopt, std::move(uses)};
                          },
                          [&](const llvm::instr::Mov &m) -> LivenessResult {
                              std::vector<std::string> uses;
                              add(uses, m.src);
                              return {reg_name_of(m.dst), std::move(uses)};
                          },
                      },
                      ins);
}

inline auto compute_liveness(OOSFunc &oos) -> void {
    const auto &fn = oos.fn;

    // idx: block id
    auto n = fn.blocks.size();
    auto ins = std::vector<std::unordered_map<std::string, bool>>{n};
    auto outs = std::vector<std::unordered_map<std::string, bool>>{n};
    auto defs = std::vector<std::unordered_map<std::string, int>>{n};
    auto uses = std::vector<std::unordered_map<std::string, int>>{n};

    for (const auto &ob : oos.blocks) {
        auto bid = ob.block_id;
        for (const auto &oi : ob.instrs) {
            auto [def, used] = liveness_of(oi.instr);
            if (def)
                defs[bid][*def] = oi.id;
            for (const auto &u : used)
                uses[bid][u] = oi.id; // last use wins
        }
    }

    // fixpoint: ins = use + (out - def); out = union(succ.ins)
    for (;;) {
        auto changed = false;
        for (const auto &ob : oos.blocks) {
            auto bid = ob.block_id;
            std::unordered_map<std::string, bool> in;
            for (auto &[r, _] : uses[bid])
                if (!defs[bid].count(r))
                    in[r] = true;
            for (auto &[r, _] : outs[bid])
                if (!defs[bid].count(r))
                    in[r] = true;
            if (in != ins[bid]) {
                changed = true;
                ins[bid] = in;
            }
        }
        for (const auto &ob : oos.blocks) {
            auto bid = ob.block_id;
            std::unordered_map<std::string, bool> out;
            for (auto succ_id : fn.blocks[bid].succs)
                for (auto &[r, _] : ins[succ_id])
                    out[r] = true;
            if (out != outs[bid]) {
                changed = true;
                outs[bid] = out;
            }
        }
        if (!changed)
            break;
    }

    // live interval = birth -> death
    auto births = std::unordered_map<std::string, int>{};
    auto deaths = std::unordered_map<std::string, int>{};
    for (const auto &param : fn.params)
        births[param.id] = -1;

    for (const auto &ob : oos.blocks) {
        auto bid = ob.block_id;
        for (auto &[r, loc] : defs[bid]) {
            auto it = births.find(r);
            if (it == births.end() || it->second > loc)
                births[r] = loc;
        }
    }
    for (const auto &r : births)
        deaths[r.first] = -1;
    for (const auto &ob : oos.blocks) {
        auto bid = ob.block_id;
        for (auto &[r, loc] : uses[bid]) {
            auto it = deaths.find(r);
            if (it == deaths.end() || it->second < loc)
                deaths[r] = loc;
        }
        for (auto &[r, _] : outs[bid]) {
            int loc = ob.end;
            auto it = deaths.find(r);
            if (it == deaths.end() || it->second < loc)
                deaths[r] = loc;
        }
    }

    for (auto &[r, birth] : births)
        oos.registers[r] = OOSRegister{r, birth, deaths[r]};
}

// -- register allocation (linear scan) ------------------------------------

inline const std::vector<arm::Reg> ALLOC_REGS = {
    arm::Reg::X0,  arm::Reg::X1,  arm::Reg::X2,  arm::Reg::X3,  arm::Reg::X4,
    arm::Reg::X5,  arm::Reg::X6,  arm::Reg::X7,  arm::Reg::X9,  arm::Reg::X10,
    arm::Reg::X11, arm::Reg::X12, arm::Reg::X13, arm::Reg::X14, arm::Reg::X15,
    arm::Reg::X19, arm::Reg::X20, arm::Reg::X21, arm::Reg::X22, arm::Reg::X23,
    arm::Reg::X24, arm::Reg::X25, arm::Reg::X26, arm::Reg::X27, arm::Reg::X28,
};

inline auto alloc_registers(OOSFunc &oos) -> void {
    auto sorted = oos.sorted_regs_by_start();

    auto avail = ALLOC_REGS;
    auto in_use = std::vector<OOSRegister *>{}; // sorted by end ascending
    auto spill = 0;

    for (auto *reg : sorted) {
        // expire dead intervals
        while (!in_use.empty() && in_use.front()->end < reg->start) {
            avail.push_back(in_use.front()->physical);
            in_use.erase(in_use.begin());
        }

        if (!avail.empty()) {
            reg->physical = avail.front();
            avail.erase(avail.begin());
            auto it = std::lower_bound(
                in_use.begin(), in_use.end(), reg,
                [](const OOSRegister *a, const OOSRegister *b) {
                    return a->end < b->end;
                });
            in_use.insert(it, reg);
            oos.used_regs.insert(reg->physical);
        } else {
            auto *last = in_use.back();
            if (reg->end < last->end) {
                in_use.pop_back();
                last->spill_offset = spill++;
                reg->physical = last->physical;
                auto it = std::lower_bound(
                    in_use.begin(), in_use.end(), reg,
                    [](const OOSRegister *a, const OOSRegister *b) {
                        return a->end < b->end;
                    });
                in_use.insert(it, reg);
            } else {
                reg->spill_offset = spill++;
            }
        }
    }
    oos.spill = spill;
}

// -- resolve val ------------------------------------------------------

inline auto resolve_val(const llvm::Value &v, arm::Reg scratch,
                        const OOSFunc &oos, arm::Program &prog, arm::Region &rg)
    -> arm::Value {
    return std::visit(
        overloaded{
            [&](const llvm::value::Register &r) -> arm::Value {
                auto &reg = oos.registers.at(r.id);
                if (reg.spill_offset == -1)
                    return reg.physical;
                rg.add(arm::instr::Ldr{
                    scratch, arm::mem(arm::Reg::SP, 2 + reg.spill_offset)});
                return scratch;
            },
            [&](const llvm::value::GlobalVar &g) -> arm::Value {
                auto lbl = std::string{prog.get_global_label(g.name)};
                rg.add(arm::instr::Adrp{scratch, arm::label(lbl)});
                rg.add(arm::instr::BinOp{arm::BinOp::Add, scratch, scratch,
                                         arm::lo12(lbl)});
                return scratch;
            },
            [](const llvm::value::LocalVar &) -> arm::Value {
                std::unreachable();
            },
            [&](const llvm::value::I64Lit &l) -> arm::Value {
                if (l.val >= 0 && l.val <= arm::IMM_MAX)
                    return arm::imm(static_cast<int>(l.val));
                auto lo = static_cast<int>(l.val & 0xFFFF);
                auto hi = static_cast<int>((l.val >> 16) & 0xFFFF);
                rg.add(arm::instr::Movz{scratch, arm::imm(hi)});
                rg.add(arm::instr::Lsl{scratch, scratch, 16});
                rg.add(arm::instr::Movk{scratch, arm::imm(lo)});
                return scratch;
            },
            [&](const llvm::value::I32Lit &l) -> arm::Value {
                if (l.val >= 0 && l.val <= arm::IMM_MAX)
                    return arm::imm(static_cast<int>(l.val));
                auto lo = l.val & 0xFFFF;
                auto hi = (l.val >> 16) & 0xFFFF;
                rg.add(arm::instr::Movz{scratch, arm::imm(hi)});
                rg.add(arm::instr::Lsl{scratch, scratch, 16});
                rg.add(arm::instr::Movk{scratch, arm::imm(lo)});
                return scratch;
            },
            [](const llvm::value::I8Lit &l) -> arm::Value {
                return arm::imm(l.val);
            },
            [](const llvm::value::I1Lit &l) -> arm::Value {
                return arm::imm(l.val ? 1 : 0);
            },
            [](const llvm::value::VoidVal &) -> arm::Value {
                std::unreachable();
            },
            [](const llvm::value::PtrNull &) -> arm::Value {
                return arm::imm(0);
            },
            [](const llvm::value::StrLit &) -> arm::Value {
                std::unreachable();
            },
        },
        v);
}

// The physical register that will RECEIVE the result of an assign
// (or scratch if the oos register is spilled)
inline auto write_dst(const llvm::value::Register &r, arm::Reg scratch,
                      const OOSFunc &oos) -> arm::Reg {
    auto &reg = oos.registers.at(r.id);
    return reg.spill_offset == -1 ? reg.physical : scratch;
}

// Write an arm value into the destination (handles spill stores)
inline auto write_val(const llvm::value::Register &r, arm::Value val,
                      arm::Reg scratch2, const OOSFunc &oos, arm::Region &rg)
    -> void {
    auto &reg = oos.registers.at(r.id);
    if (reg.spill_offset == -1) {
        if (const auto *preg = std::get_if<arm::Reg>(&val))
            if (*preg != reg.physical)
                rg.add(arm::instr::Mov{reg.physical, val});
        // if val already == physical, nop
    } else {
        arm::Reg src = scratch2;
        if (const auto *preg = std::get_if<arm::Reg>(&val))
            src = *preg;
        else
            rg.add(arm::instr::Mov{scratch2, val});
        rg.add(
            arm::instr::Str{src, arm::mem(arm::Reg::SP, 2 + reg.spill_offset)});
    }
}

// -- ARM instruction emission ----------------------------------------------

inline auto llvm_binop_to_arm(llvm::BinOp op)
    -> std::pair<arm::BinOp, bool /*allow_imm*/> {
    switch (op) {
    case llvm::BinOp::Add:
        return {arm::BinOp::Add, true};
    case llvm::BinOp::Sub:
        return {arm::BinOp::Sub, true};
    case llvm::BinOp::Mul:
        return {arm::BinOp::Mul, false};
    case llvm::BinOp::SDiv:
        return {arm::BinOp::SDiv, false};
    case llvm::BinOp::Or:
        return {arm::BinOp::Orr, true};
    case llvm::BinOp::And:
        return {arm::BinOp::And, true};
    case llvm::BinOp::Xor:
        return {arm::BinOp::Eor, true};
    }
    std::unreachable();
}

inline auto llvm_icmpop_to_cond(llvm::IcmpOp op) -> arm::Cond {
    switch (op) {
    case llvm::IcmpOp::Eq:
        return arm::Cond::Eq;
    case llvm::IcmpOp::Ne:
        return arm::Cond::Ne;
    case llvm::IcmpOp::Sgt:
        return arm::Cond::Gt;
    case llvm::IcmpOp::Slt:
        return arm::Cond::Lt;
    case llvm::IcmpOp::Sge:
        return arm::Cond::Ge;
    case llvm::IcmpOp::Sle:
        return arm::Cond::Le;
    }
    std::unreachable();
}

constexpr arm::Reg SCRATCH0 = arm::scratch_regs[0]; // X16
constexpr arm::Reg SCRATCH1 = arm::scratch_regs[1]; // X17

inline auto emit_instr(const llvm::instr::Instr &ins, const OOSFunc &oos,
                       arm::Program &prog, arm::Region &rg) -> void {
    std::visit(
        overloaded{
            // -- assign: dispatch to producing instruction
            [&](const llvm::instr::Assign &a) {
                // VoidVal dst: discarded result (printf, scanf, etc.)
                const auto void_dst =
                    std::holds_alternative<llvm::value::VoidVal>(a.dst);
                const auto *const dst_reg_ptr =
                    void_dst ? nullptr
                             : &std::get<llvm::value::Register>(a.dst);
                const auto dst_phys =
                    void_dst ? SCRATCH0
                             : write_dst(*dst_reg_ptr, SCRATCH0, oos);

                auto result = std::visit(
                    overloaded{
                        [](const llvm::instr::Alloca &) -> arm::Value {
                            std::unreachable();
                        },
                        [&](const llvm::instr::Load &l) -> arm::Value {
                            auto src =
                                resolve_val(l.src, dst_phys, oos, prog, rg);
                            rg.add(arm::instr::Ldr{
                                dst_phys, arm::mem(std::get<arm::Reg>(src))});
                            return dst_phys;
                        },
                        [&](const llvm::instr::BinOp &b) -> arm::Value {
                            auto op1v =
                                resolve_val(b.lhs, dst_phys, oos, prog, rg);
                            auto op1 =
                                std::holds_alternative<arm::Reg>(op1v)
                                    ? std::get<arm::Reg>(op1v)
                                    : (rg.add(arm::instr::Mov{dst_phys, op1v}),
                                       dst_phys);
                            auto [aop, allow_imm] = llvm_binop_to_arm(b.op);
                            auto op2 =
                                resolve_val(b.rhs, SCRATCH1, oos, prog, rg);
                            if (!std::holds_alternative<arm::Reg>(op2) &&
                                !allow_imm) {
                                rg.add(arm::instr::Mov{SCRATCH1, op2});
                                op2 = SCRATCH1;
                            }
                            rg.add(arm::instr::BinOp{aop, dst_phys, op1, op2});
                            return dst_phys;
                        },
                        [&](const llvm::instr::Icmp &ic) -> arm::Value {
                            auto op1v =
                                resolve_val(ic.lhs, dst_phys, oos, prog, rg);
                            auto op1 =
                                std::holds_alternative<arm::Reg>(op1v)
                                    ? std::get<arm::Reg>(op1v)
                                    : (rg.add(arm::instr::Mov{dst_phys, op1v}),
                                       dst_phys);
                            auto op2 =
                                resolve_val(ic.rhs, SCRATCH1, oos, prog, rg);
                            rg.add(arm::instr::Cmp{op1, op2});
                            rg.add(arm::instr::Cset{
                                dst_phys, llvm_icmpop_to_cond(ic.op)});
                            return dst_phys;
                        },
                        [&](const llvm::instr::Call &c) -> arm::Value {
                            // save caller-saved regs
                            std::vector<arm::Reg> cs;
                            for (auto r : arm::caller_saved)
                                if (oos.used_regs.count(r))
                                    cs.push_back(r);
                            int stk_cs = static_cast<int>(cs.size());
                            if (stk_cs % 2)
                                ++stk_cs;

                            int stk_args = 0;
                            if (static_cast<int>(c.args.size()) > 8)
                                stk_args = static_cast<int>(c.args.size()) - 8;
                            if (stk_args % 2)
                                ++stk_args;

                            int stk_size = stk_cs + stk_args;
                            if (stk_size > 0)
                                rg.add(arm::instr::BinOp{
                                    arm::BinOp::Sub, arm::Reg::SP, arm::Reg::SP,
                                    arm::imm_offset(stk_size)});

                            for (int i = 0; i < static_cast<int>(cs.size());
                                 ++i)
                                rg.add(arm::instr::Str{
                                    cs[i],
                                    arm::mem(arm::Reg::SP, stk_args + i)});

                            for (int i = 0; i < static_cast<int>(c.args.size());
                                 ++i) {
                                arm::Reg arg_dst =
                                    i < 8 ? arm::arg_regs[i] : SCRATCH1;
                                auto src = resolve_val(c.args[i], arg_dst, oos,
                                                       prog, rg);
                                if (const auto *sr =
                                        std::get_if<arm::Reg>(&src))
                                    if (*sr != arg_dst)
                                        rg.add(arm::instr::Mov{arg_dst, src});
                                if (i >= 8)
                                    rg.add(arm::instr::Str{
                                        arg_dst,
                                        arm::mem(arm::Reg::SP, i - 8)});
                            }

                            rg.add(arm::instr::Bl{c.fn_name});

                            arm::Value result_val =
                                arm::imm(0); // placeholder for void
                            if (!llvm::type_is<llvm::type::Void>(c.ret_ty))
                                rg.add(arm::instr::Mov{SCRATCH1, arm::Reg::X0});

                            for (int i = 0; i < static_cast<int>(cs.size());
                                 ++i)
                                rg.add(arm::instr::Ldr{
                                    cs[i],
                                    arm::mem(arm::Reg::SP, stk_args + i)});

                            if (stk_size > 0)
                                rg.add(arm::instr::BinOp{
                                    arm::BinOp::Add, arm::Reg::SP, arm::Reg::SP,
                                    arm::imm_offset(stk_size)});

                            if (!llvm::type_is<llvm::type::Void>(c.ret_ty)) {
                                rg.add(arm::instr::Mov{dst_phys, SCRATCH1});
                                result_val = dst_phys;
                            }
                            return result_val;
                        },
                        [&](const llvm::instr::Bitcast &b) -> arm::Value {
                            auto src =
                                resolve_val(b.src, dst_phys, oos, prog, rg);
                            if (const auto *sr = std::get_if<arm::Reg>(&src))
                                return *sr;
                            rg.add(arm::instr::Mov{dst_phys, src});
                            return dst_phys;
                        },
                        [&](const llvm::instr::Gep &g) -> arm::Value {
                            auto src =
                                resolve_val(g.ptr, dst_phys, oos, prog, rg);
                            arm::Reg base =
                                std::holds_alternative<arm::Reg>(src)
                                    ? std::get<arm::Reg>(src)
                                    : (rg.add(arm::instr::Mov{dst_phys, src}),
                                       dst_phys);
                            if (g.offset != 0)
                                rg.add(arm::instr::BinOp{
                                    arm::BinOp::Add, dst_phys, base,
                                    arm::imm_offset(
                                        static_cast<int>(g.offset))});
                            else if (base != dst_phys)
                                rg.add(arm::instr::Mov{dst_phys, base});
                            return dst_phys;
                        },
                        [](const llvm::instr::Phi &) -> arm::Value {
                            std::unreachable();
                        },
                    },
                    a.src);

                if (dst_reg_ptr)
                    write_val(*dst_reg_ptr, result, SCRATCH1, oos, rg);
            },

            // -- store
            [&](const llvm::instr::Store &s) {
                auto src = resolve_val(s.src, SCRATCH0, oos, prog, rg);
                auto src_reg =
                    std::holds_alternative<arm::Reg>(src)
                        ? std::get<arm::Reg>(src)
                        : (rg.add(arm::instr::Mov{SCRATCH0, src}), SCRATCH0);
                auto dst = resolve_val(s.dst, SCRATCH1, oos, prog, rg);
                rg.add(arm::instr::Str{src_reg,
                                       arm::mem(std::get<arm::Reg>(dst))});
            },

            // -- ret: move value to x0, jump to exit
            [&](const llvm::instr::Ret &r) {
                if (!llvm::type_is<llvm::type::Void>(llvm::ty_of(r.val))) {
                    auto val = resolve_val(r.val, SCRATCH0, oos, prog, rg);
                    rg.add(arm::instr::Mov{arm::Reg::X0, val});
                }
                rg.add(arm::instr::B{std::format(".Lexit_{}", oos.fn.name)});
            },

            // -- br1: unconditional branch
            [&](const llvm::instr::Br1 &b) {
                rg.add(arm::instr::B{
                    std::format(".L{}_{}", b.target, oos.fn.name)});
            },

            // -- br2: conditional branch using previous cset result
            [&](const llvm::instr::Br2 &b) {
                auto prev = rg.prev_instr();
                auto cond_reg =
                    prev ? arm::instr_result(*prev).value_or(SCRATCH0)
                         : SCRATCH0;
                rg.add(arm::instr::Cbnz{
                    cond_reg, std::format(".L{}_{}", b.then_, oos.fn.name)});
                rg.add(arm::instr::B{
                    std::format(".L{}_{}", b.else_, oos.fn.name)});
            },

            // -- mov pseudo (out-of-SSA phi copy)
            [&](const llvm::instr::Mov &m) {
                const auto &dst_reg = std::get<llvm::value::Register>(m.dst);
                auto dst_phys = write_dst(dst_reg, SCRATCH0, oos);
                auto src = resolve_val(m.src, dst_phys, oos, prog, rg);
                write_val(dst_reg, src, SCRATCH1, oos, rg);
            },
        },
        ins);
}

// -- function code generation ----------------------------------------------

inline auto codegen_func(const llvm::InternFunc &fn, arm::Program &prog)
    -> void {
    auto oos = build_oos(fn);
    compute_liveness(oos);
    alloc_registers(oos);

    auto &arm_fn = prog.add_func(fn.name);

    // -- entry region --
    auto &entry = arm_fn.add_region(std::format(".Lentry_{}", fn.name));

    // stack layout:
    //   [0]     X29 (FP)
    //   [1]     X30 (LR)
    //   [2..2+spill-1]   spilled registers
    //   [2+spill..+cs-1] callee-saved registers
    //   [2+spill+cs..]   extra args (if >8)

    int stk_args = static_cast<int>(fn.params.size()) > 8
                       ? static_cast<int>(fn.params.size()) - 8
                       : 0;
    if (stk_args % 2)
        ++stk_args;

    std::vector<arm::Reg> cs;
    for (auto r : arm::callee_saved)
        if (oos.used_regs.count(r))
            cs.push_back(r);
    int stk_cs = static_cast<int>(cs.size());
    if (stk_cs % 2)
        ++stk_cs;

    int stk_spill = oos.spill;
    if (stk_spill % 2)
        ++stk_spill;

    int stk_size = stk_cs + stk_spill + 2;
    entry.add(arm::instr::BinOp{arm::BinOp::Sub, arm::Reg::SP, arm::Reg::SP,
                                arm::imm_offset(stk_size)});
    entry.add(arm::instr::Str{arm::Reg::X29, arm::mem(arm::Reg::SP, 0)});
    entry.add(arm::instr::Str{arm::Reg::X30, arm::mem(arm::Reg::SP, 1)});
    entry.add(arm::instr::Mov{arm::Reg::X29, arm::Reg::SP});

    // move function arguments to their allocated registers
    for (int i = 0; i < static_cast<int>(fn.params.size()); ++i) {
        arm::Reg src;
        if (i < 8) {
            src = arm::arg_regs[i];
        } else {
            src = SCRATCH0;
            entry.add(arm::instr::Ldr{
                src, arm::mem(arm::Reg::SP, 2 + stk_spill + stk_cs + i - 8)});
        }
        auto &oos_reg = oos.registers.at(fn.params[i].id);
        if (oos_reg.spill_offset != -1) {
            entry.add(arm::instr::Str{
                src, arm::mem(arm::Reg::SP, 2 + oos_reg.spill_offset)});
        } else {
            entry.add(arm::instr::Mov{oos_reg.physical, src});
        }
    }

    // save callee-saved registers
    for (int i = 0; i < static_cast<int>(cs.size()); ++i)
        entry.add(
            arm::instr::Str{cs[i], arm::mem(arm::Reg::SP, 2 + stk_spill + i)});

    // -- body blocks --
    for (const auto &ob : oos.blocks) {
        auto &blk_rg =
            arm_fn.add_region(std::format(".L{}_{}", ob.block_id, fn.name));
        for (const auto &oi : ob.instrs) {
            blk_rg.add(arm::instr::Comment{llvm::instr::fmt_instr(oi.instr)});
            emit_instr(oi.instr, oos, prog, blk_rg);
        }
    }

    // -- exit region --
    auto &exit_rg = arm_fn.add_region(std::format(".Lexit_{}", fn.name));
    exit_rg.add(arm::instr::Ldr{arm::Reg::X29, arm::mem(arm::Reg::SP, 0)});
    exit_rg.add(arm::instr::Ldr{arm::Reg::X30, arm::mem(arm::Reg::SP, 1)});
    for (int i = 0; i < static_cast<int>(cs.size()); ++i)
        exit_rg.add(
            arm::instr::Ldr{cs[i], arm::mem(arm::Reg::SP, 2 + stk_spill + i)});
    exit_rg.add(arm::instr::BinOp{arm::BinOp::Add, arm::Reg::SP, arm::Reg::SP,
                                  arm::imm_offset(stk_size)});
    exit_rg.add(arm::instr::Ret{});
}

} // namespace detail

// -- driver interface ----------------------------------------------------

// SSA LLVM IR -> ARM64 assembly.
inline auto codegen(const llvm::Module &mod, std::string_view source_filename)
    -> arm::Program {
    arm::Program prog{source_filename};

    for (const auto &gv : mod.global_vars)
        prog.add_global_var(gv.name);

    for (const auto &ss : mod.static_strs)
        prog.add_static_str(ss.name, ss.orig);

    for (const auto &fn : mod.intern_funcs)
        detail::codegen_func(fn, prog);

    return prog;
}

} // namespace golite
