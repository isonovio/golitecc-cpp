#pragma once
#include "../util/overloaded.hpp"
#include "op.hpp"
#include "type.hpp"
#include "value.hpp"
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace golite::llvm::instr {

// ── value-producing instructions ────────────────────────────────────────────
//  rhs of Assign

struct Alloca {
    Type ty;
};
struct Load {
    Value src; // must be pointer type
};
struct BinOp {
    llvm::BinOp op;
    Value lhs;
    Value rhs; // must have same type as lhs
};
struct Icmp {
    llvm::IcmpOp op;
    Value lhs;
    Value rhs; // must have same type as lhs
};
struct Call {
    std::string fn_name;
    Type ret_ty;
    std::vector<Type> param_types;
    bool variadic;
    std::vector<Value> args;
};
struct Bitcast {
    Value src;
    Type dst_ty;
};
struct Gep {
    Value ptr; // must be pointer to struct
    std::size_t offset;
    Type result_ty;
};
struct Phi {
    std::vector<std::pair<std::size_t, Value>> entries;
};

using Producing =
    std::variant<Alloca, Load, BinOp, Icmp, Call, Bitcast, Gep, Phi>;

// ── all instructions ─────────────────────────────────────────────────────────

struct Assign {
    Value dst;
    Producing src; // must match dst
};
struct Store {
    Value src;
    Value dst;
}; // store src → *dst
struct Ret {
    Value val;
}; // ret void | ret typed
struct Br1 {
    std::size_t target;
};
struct Br2 {
    Value cond;
    std::size_t then_;
    std::size_t else_;
};
struct Mov {
    Value dst;
    Value src;
}; // pseudo: out-of-SSA only

using Instr = std::variant<Assign, Store, Ret, Br1, Br2, Mov>;

// ── format ------------------------------------------------------------------

inline auto ret_type(const Producing &p) -> Type {
    return std::visit(
        overloaded{
            [](const Alloca &i) -> Type { return ptr_type(i.ty); },
            [](const Load &i) -> Type {
                auto src_ty = ty_of(i.src);
                return *type_get_if<type::Ptr>(&src_ty)->pointee;
            },
            [](const BinOp &i) -> Type { return ty_of(i.lhs); },
            [](const Icmp &) -> Type { return t_i1; },
            [](const Call &i) -> Type { return i.ret_ty; },
            [](const Bitcast &i) -> Type { return i.dst_ty; },
            [](const Gep &i) -> Type { return i.result_ty; },
            [](const Phi &i) -> Type {
                return ty_of(i.entries.front().second);
            },
        },
        p);
}

inline auto fmt_producing(const Producing &p) -> std::string {
    return std::visit(
        overloaded{
            [](const Alloca &i) -> std::string {
                return std::format("alloca {}", fmt_type(i.ty));
            },
            [](const Load &i) -> std::string {
                auto src_ty = ty_of(i.src);
                auto elem = *type_get_if<type::Ptr>(&src_ty)->pointee;
                return std::format("load {}, {}", fmt_type(elem),
                                   typed_val(i.src));
            },
            [](const BinOp &i) -> std::string {
                return std::format("{} {} {}, {}", fmt_binop(i.op),
                                   fmt_type(ty_of(i.lhs)), fmt_val(i.lhs),
                                   fmt_val(i.rhs));
            },
            [](const Icmp &i) -> std::string {
                return std::format("icmp {} {} {}, {}", fmt_icmpop(i.op),
                                   fmt_type(ty_of(i.lhs)), fmt_val(i.lhs),
                                   fmt_val(i.rhs));
            },
            [](const Call &i) -> std::string {
                auto params = std::string{};
                for (std::size_t j = 0; j < i.param_types.size(); ++j) {
                    if (j > 0)
                        params += ", ";
                    params += fmt_type(i.param_types[j]);
                }
                if (i.variadic)
                    params += (params.empty() ? "..." : ", ...");
                auto args = std::string{};
                for (std::size_t j = 0; j < i.args.size(); ++j) {
                    if (j > 0)
                        args += ", ";
                    args += typed_val(i.args[j]);
                }
                return std::format("call {} ({}) @{}({})", fmt_type(i.ret_ty),
                                   params, i.fn_name, args);
            },
            [](const Bitcast &i) -> std::string {
                return std::format("bitcast {} to {}", typed_val(i.src),
                                   fmt_type(i.dst_ty));
            },
            [](const Gep &i) -> std::string {
                // getelementptr struct_ty, ptr, i32 0, i32 offset
                auto ptr_ty = ty_of(i.ptr);
                auto elem_ty = *type_get_if<type::Ptr>(&ptr_ty)->pointee;
                return std::format(
                    "getelementptr {}, {}, {}, {}", fmt_type(elem_ty),
                    typed_val(i.ptr), typed_val(i32_zero),
                    typed_val(i32(static_cast<std::int32_t>(i.offset))));
            },
            [](const Phi &i) -> std::string {
                auto ty_str = fmt_type(ty_of(i.entries.front().second));
                auto entries = std::string{};
                for (auto &[blk, val] : i.entries) {
                    if (!entries.empty())
                        entries += ", ";
                    entries += std::format("[{}, %L{}]", fmt_val(val), blk);
                }
                return std::format("phi {} {}", ty_str, entries);
            },
        },
        p);
}

inline auto fmt_instr(const Instr &ins) -> std::string {
    return std::visit(
        overloaded{
            [](const Assign &i) -> std::string {
                // no lhs when
                //  return type is void
                //  caller discards result
                if (std::holds_alternative<value::VoidVal>(i.dst) ||
                    type_is<type::Void>(ret_type(i.src)))
                    return fmt_producing(i.src);
                return std::format("{} = {}", fmt_val(i.dst),
                                   fmt_producing(i.src));
            },
            [](const Store &i) -> std::string {
                return std::format("store {}, {}", typed_val(i.src),
                                   typed_val(i.dst));
            },
            [](const Ret &i) -> std::string {
                if (type_is<type::Void>(ty_of(i.val)))
                    return "ret void";
                return "ret " + typed_val(i.val);
            },
            [](const Br1 &i) -> std::string {
                return std::format("br label %L{}", i.target);
            },
            [](const Br2 &i) -> std::string {
                return std::format("br {}, label %L{}, label %L{}",
                                   typed_val(i.cond), i.then_, i.else_);
            },
            [](const Mov &i) -> std::string {
                return std::format("[PSEUDO] {} = {}", fmt_val(i.dst),
                                   typed_val(i.src));
            },
        },
        ins);
}

} // namespace golite::llvm::instr
