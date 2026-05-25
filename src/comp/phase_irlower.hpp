#pragma once
#include "../ast/arena.hpp"
#include "../ast/node.hpp"
#include "../llvm/func.hpp"
#include "../llvm/instr.hpp"
#include "../llvm/module.hpp"
#include "../llvm/op.hpp"
#include "../llvm/type.hpp"
#include "../llvm/value.hpp"
#include "../sema/op.hpp"
#include "../sema/phase.hpp"
#include "../sema/type.hpp"
#include "../sema/type_info.hpp"
#include "../st/table.hpp"
#include "../util/overloaded.hpp"
#include "compiler.hpp"
#include "phase.hpp"
#include "phase_sema.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace golite {

template <> struct Compiler<Phase::IRLower> : Compiler<Phase::Sema> {
    llvm::Module module;

    Compiler(Compiler<Phase::Sema> &&base, llvm::Module mod)
        : Compiler<Phase::Sema>{std::move(base)}, module{std::move(mod)} {}
};

namespace detail {

// sema::Type → llvm::Type
inline auto sema_to_llvm(const sema::Type &ty) -> llvm::Type {
    return std::visit(
        overloaded{
            [](const sema::type::Bool &) -> llvm::Type { return llvm::t_i1; },
            [](const sema::type::Int &) -> llvm::Type { return llvm::t_i64; },
            [](const sema::type::Void &) -> llvm::Type { return llvm::t_void; },
            [](const sema::type::StructPtr &s) -> llvm::Type {
                return llvm::ptr_type(llvm::type::Struct{s.name});
            },
        },
        ty);
}

// default value for llvm::Type
// used for implicit returns
inline auto default_llvm_val(const llvm::Type &ty) -> llvm::Value {
    return std::visit(
        overloaded{
            [](const llvm::type::I1 &) -> llvm::Value {
                return llvm::i1_false;
            },
            [](const llvm::type::I8 &) -> llvm::Value { return llvm::i32(0); },
            [](const llvm::type::I32 &) -> llvm::Value { return llvm::i32(0); },
            [](const llvm::type::I64 &) -> llvm::Value {
                return llvm::i64_zero;
            },
            [](const llvm::type::Void &) -> llvm::Value {
                return llvm::void_val;
            },
            [](const llvm::type::Ptr &p) -> llvm::Value {
                return llvm::value::PtrNull{llvm::type::Ptr{p.pointee}};
            },
            [](const auto &) -> llvm::Value { std::unreachable(); },
        },
        ty);
}

// sema::op::Bin → llvm::BinOp or llvm::IcmpOp
using LLVMBinOp = std::variant<llvm::BinOp, llvm::IcmpOp>;
constexpr auto sema_binop_to_llvm(sema::op::Bin op) -> LLVMBinOp {
    switch (op) {
    case sema::op::Bin::Or:
        return llvm::BinOp::Or;
    case sema::op::Bin::And:
        return llvm::BinOp::And;
    case sema::op::Bin::Eq:
        return llvm::IcmpOp::Eq;
    case sema::op::Bin::Neq:
        return llvm::IcmpOp::Ne;
    case sema::op::Bin::Gt:
        return llvm::IcmpOp::Sgt;
    case sema::op::Bin::Lt:
        return llvm::IcmpOp::Slt;
    case sema::op::Bin::GtEq:
        return llvm::IcmpOp::Sge;
    case sema::op::Bin::LtEq:
        return llvm::IcmpOp::Sle;
    case sema::op::Bin::Add:
        return llvm::BinOp::Add;
    case sema::op::Bin::Sub:
        return llvm::BinOp::Sub;
    case sema::op::Bin::Mul:
        return llvm::BinOp::Mul;
    case sema::op::Bin::Div:
        return llvm::BinOp::SDiv;
    }
    std::unreachable();
}

struct IRLowerer {
    const ast::NodeArena &arena;
    const st::Table<sema::Phase::Type> &table;
    const sema::TypeInfo &type_info;
    llvm::Module &mod;

    auto run(ast::node::Id<ast::node::Program> root) -> void {
        const auto &prog = std::get<ast::node::Program>(arena.get(root));
        for (auto td : prog.type_defs)
            lower_type_def(td);
        for (auto vd : prog.var_decls)
            lower_global_var(vd);
        for (auto fn : prog.func_defs)
            lower_func_declare(fn);
        for (auto fn : prog.func_defs)
            lower_func_define(fn);
    }

    // ── declarations ─────────────────────────────────────────────────────────

    auto lower_type_def(ast::node::Id<ast::node::TypeDef> id) -> void {
        const auto &node = std::get<ast::node::TypeDef>(arena.get(id));
        auto &fields = mod.get_struct(node.name);
        const auto &entry = table.structs.get(node.name).value().get();
        for (std::size_t i = 0; i < entry.fields.size(); ++i)
            fields.push_back(sema_to_llvm(entry.fields.at(i)));
    }

    auto lower_global_var(ast::node::Id<ast::node::VarDecl> id) -> void {
        const auto &node = std::get<ast::node::VarDecl>(arena.get(id));
        const auto &entry_ty = table.vars.get(node.names[0]).value().get().ty;
        auto llvm_ty = sema_to_llvm(entry_ty);
        for (auto name : node.names)
            mod.add_global_var(name, llvm_ty);
    }

    // lower_func pass 1: alloc for params and locals
    auto lower_func_declare(ast::node::Id<ast::node::FuncDef> id) -> void {
        const auto &node = std::get<ast::node::FuncDef>(arena.get(id));
        const auto &func_entry = table.funcs.get(node.name).value().get();

        // main always returns 0i64
        auto ret_ty = (node.name == "main") ? llvm::t_i64
                                            : sema_to_llvm(func_entry.ret_ty);

        auto &fn = mod.add_intern_func(node.name, ret_ty);
        auto &entry_blk = fn.entry();

        // params: add register + alloca slot + store
        for (auto param_id : node.params) {
            const auto &param =
                std::get<ast::node::FieldDecl>(arena.get(param_id));
            auto param_ty =
                sema_to_llvm(func_entry.params.get(param.name).value().get());
            auto [reg, local] = fn.add_param(param.name, param_ty);
            entry_blk.add(llvm::instr::Assign{llvm::Value{local},
                                              llvm::instr::Alloca{param_ty}});
            entry_blk.add(
                llvm::instr::Store{llvm::Value{reg}, llvm::Value{local}});
        }

        // local vars: alloca slot
        for (auto vd_id : node.local_vars) {
            const auto &vd = std::get<ast::node::VarDecl>(arena.get(vd_id));
            for (auto name : vd.names) {
                auto var_ty =
                    sema_to_llvm(func_entry.locals.get(name).value().get().ty);
                auto local = fn.add_local(name, var_ty);
                entry_blk.add(llvm::instr::Assign{llvm::Value{local},
                                                  llvm::instr::Alloca{var_ty}});
            }
        }
    }

    // lower_func pass 2: emit body instrs
    auto lower_func_define(ast::node::Id<ast::node::FuncDef> id) -> void {
        const auto &node = std::get<ast::node::FuncDef>(arena.get(id));
        auto &fn = mod.get_intern(node.name).value().get();

        auto cur = lower_stmts(node.body, 0, fn);

        if (cur) {
            // main() always return 0i64
            if (node.name == "main") {
                fn.block(*cur).set_terminator(llvm::instr::Ret{llvm::i64_zero});
            } else {
                fn.block(*cur).set_terminator(
                    llvm::instr::Ret{default_llvm_val(fn.ret_ty)});
            }
        }
    }

    auto lower_stmts(const std::vector<ast::node::id::Stmt> &stmts,
                     std::size_t blk, llvm::InternFunc &fn)
        -> std::optional<std::size_t> /* block id */ {
        auto cur = std::optional<std::size_t>{blk};
        for (auto s : stmts) {
            if (!cur)
                break;
            cur = lower_stmt(s, *cur, fn);
        }
        return cur;
    }

    auto lower_stmt(ast::node::id::Stmt sid, std::size_t blk,
                    llvm::InternFunc &fn) -> std::optional<std::size_t> {
        return std::visit(
            overloaded{
                [&](const ast::node::AssignStmt &s)
                    -> std::optional<std::size_t> {
                    auto ptr = lower_lval_ptr(s.lhs, blk, fn);
                    auto val = lower_rval(s.rhs, blk, fn);
                    fn.block(blk).add(llvm::instr::Store{val, ptr});
                    return blk;
                },
                [&](const ast::node::PrintStmt &s)
                    -> std::optional<std::size_t> {
                    auto fmt_gv = mod.add_static_str(std::string{s.fmt_str});
                    auto fmt_reg = fn.new_register(llvm::t_ptr_i8());
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{fmt_reg},
                        llvm::instr::Gep{llvm::Value{fmt_gv}, 0,
                                         llvm::t_ptr_i8()}});
                    std::vector<llvm::Value> args{llvm::Value{fmt_reg}};
                    for (auto arg : s.args)
                        args.push_back(lower_rval(arg, blk, fn));
                    auto printf_fn = mod.get_extern("printf").value().get();
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::void_val, printf_fn.make_call(std::move(args))});
                    return blk;
                },
                [&](const ast::node::ReadStmt &s)
                    -> std::optional<std::size_t> {
                    // GEP into scan format string → i8*
                    auto fmt_reg = fn.new_register(llvm::t_ptr_i8());
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{fmt_reg},
                        llvm::instr::Gep{llvm::Value{mod.scan_fmt}, 0,
                                         llvm::t_ptr_i8()}});
                    // scanf(fmt, &_scan)
                    auto scanf_fn = mod.get_extern("scanf").value().get();
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::void_val,
                        scanf_fn.make_call({llvm::Value{fmt_reg},
                                            llvm::Value{mod.scan_addr}})});
                    // load _scan → reg
                    auto scan_reg = fn.new_register(llvm::t_i64);
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{scan_reg},
                        llvm::instr::Load{llvm::Value{mod.scan_addr}}});
                    // store reg → lval
                    auto lval_ptr = lower_lval_ptr(s.lval, blk, fn);
                    fn.block(blk).add(
                        llvm::instr::Store{llvm::Value{scan_reg}, lval_ptr});
                    return blk;
                },
                [&](const ast::node::DeleteStmt &s)
                    -> std::optional<std::size_t> {
                    // bitcast to i8*,
                    auto val = lower_rval(s.expr, blk, fn);
                    auto reg = fn.new_register(llvm::t_ptr_i8());
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{reg},
                        llvm::instr::Bitcast{val, llvm::t_ptr_i8()}});
                    // call free
                    auto free_fn = mod.get_extern("free").value().get();
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::void_val, free_fn.make_call({llvm::Value{reg}})});
                    return blk;
                },
                [&](const ast::node::InvocStmt &s)
                    -> std::optional<std::size_t> {
                    lower_rval(ast::node::id::Expr{s.invoc}, blk, fn);
                    return blk;
                },
                [&](const ast::node::CondStmt &s)
                    -> std::optional<std::size_t> {
                    auto then_id = fn.new_block();
                    auto else_id = fn.new_block();
                    auto cond = lower_rval(s.cond, blk, fn);
                    fn.block(blk).add_edge(fn.block(then_id));
                    fn.block(blk).add_edge(fn.block(else_id));
                    fn.block(blk).set_terminator(
                        llvm::instr::Br2{cond, then_id, else_id});

                    auto then_end = lower_stmts(s.then_block, then_id, fn);
                    static const std::vector<ast::node::id::Stmt> empty{};
                    auto else_end = lower_stmts(
                        s.else_block ? *s.else_block : empty, else_id, fn);

                    bool then_ret = !then_end.has_value();
                    bool else_ret = !else_end.has_value();

                    if (then_ret && else_ret)
                        return std::nullopt;

                    auto next_id = fn.new_block();
                    if (!then_ret) {
                        fn.block(*then_end).add_edge(fn.block(next_id));
                        fn.block(*then_end).set_terminator(
                            llvm::instr::Br1{next_id});
                    }
                    if (!else_ret) {
                        fn.block(*else_end).add_edge(fn.block(next_id));
                        fn.block(*else_end).set_terminator(
                            llvm::instr::Br1{next_id});
                    }
                    return next_id;
                },
                [&](const ast::node::LoopStmt &s)
                    -> std::optional<std::size_t> {
                    auto entry_id = fn.new_block();
                    fn.block(blk).add_edge(fn.block(entry_id));
                    fn.block(blk).set_terminator(llvm::instr::Br1{entry_id});

                    auto loop_id = fn.new_block();
                    auto exit_id = fn.new_block();
                    auto cond = lower_rval(s.cond, entry_id, fn);
                    fn.block(entry_id).add_edge(fn.block(loop_id));
                    fn.block(entry_id).add_edge(fn.block(exit_id));
                    fn.block(entry_id).set_terminator(
                        llvm::instr::Br2{cond, loop_id, exit_id});

                    auto loop_end = lower_stmts(s.body, loop_id, fn);
                    if (loop_end) { // body didn't unconditionally return
                        fn.block(*loop_end).add_edge(fn.block(entry_id));
                        fn.block(*loop_end).set_terminator(
                            llvm::instr::Br1{entry_id});
                    }
                    return exit_id;
                },
                [&](const ast::node::ReturnStmt &s)
                    -> std::optional<std::size_t> {
                    if (!s.expr) {
                        fn.block(blk).set_terminator(
                            llvm::instr::Ret{llvm::void_val});
                    } else {
                        auto val = lower_rval(*s.expr, blk, fn);
                        fn.block(blk).set_terminator(llvm::instr::Ret{val});
                    }
                    return std::nullopt;
                },
                [](const auto &) -> std::optional<std::size_t> {
                    std::unreachable();
                },
            },
            arena.get(sid));
    }

    // ── expressions ──────────────────────────────────────────────────────────

    auto lower_rval(ast::node::id::Expr eid, std::size_t blk,
                    llvm::InternFunc &fn) -> llvm::Value /* register */ {
        return std::visit(
            overloaded{
                [](const ast::node::IntLit &e) -> llvm::Value {
                    return llvm::i64(e.value);
                },
                [](const ast::node::BoolLit &e) -> llvm::Value {
                    return llvm::i1(e.value);
                },
                [&](const ast::node::NilLit &) -> llvm::Value {
                    auto sema_ty = type_info.get(eid.index).value();
                    auto llvm_ty = sema_to_llvm(sema_ty);
                    auto *ptr = llvm::type_get_if<llvm::type::Ptr>(&llvm_ty);
                    return llvm::value::PtrNull{llvm::type::Ptr{ptr->pointee}};
                },
                [&](const ast::node::VarExpr &e) -> llvm::Value {
                    auto ptr = lookup_var_ptr(e.name, fn);
                    auto val_ty =
                        sema_to_llvm(type_info.get(eid.index).value());
                    auto reg = fn.new_register(val_ty);
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{reg}, llvm::instr::Load{ptr}});
                    return llvm::Value{reg};
                },
                [&](const ast::node::FieldExpr &e) -> llvm::Value {
                    // gep
                    auto ptr = lower_field_gep(lower_rval(e.expr, blk, fn),
                                               e.field, blk, fn);
                    // load
                    auto val_ty =
                        sema_to_llvm(type_info.get(eid.index).value());
                    auto reg = fn.new_register(val_ty);
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{reg}, llvm::instr::Load{ptr}});
                    return llvm::Value{reg};
                },
                // -- new: malloc
                [&](const ast::node::NewExpr &e) -> llvm::Value {
                    // malloc
                    auto &fields = mod.get_struct(e.type_name);
                    std::size_t max_sz = 0;
                    for (const auto &f : fields)
                        max_sz = std::max(max_sz, llvm::byte_size(f));
                    auto byte_sz =
                        static_cast<std::int32_t>(max_sz * fields.size());
                    auto malloc_fn = mod.get_extern("malloc").value().get();
                    auto raw = fn.new_register(llvm::t_ptr_i8());
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{raw},
                        malloc_fn.make_call({llvm::i32(byte_sz)})});

                    // bitcast to struct ptr
                    auto struct_ptr_ty =
                        llvm::ptr_type(llvm::type::Struct{e.type_name});
                    auto reg = fn.new_register(struct_ptr_ty);
                    fn.block(blk).add(llvm::instr::Assign{
                        llvm::Value{reg},
                        llvm::instr::Bitcast{llvm::Value{raw}, struct_ptr_ty}});
                    return llvm::Value{reg};
                },
                [&](const ast::node::InvocExpr &e) -> llvm::Value {
                    // arg values
                    auto args = std::vector<llvm::Value>{};
                    for (auto arg : e.args)
                        args.push_back(lower_rval(arg, blk, fn));

                    // call
                    auto call = make_call_instr(e.name, std::move(args));

                    // return value
                    auto ret_ty = call.ret_ty;
                    if (llvm::type_is<llvm::type::Void>(ret_ty)) {
                        fn.block(blk).add(llvm::instr::Assign{llvm::void_val,
                                                              std::move(call)});
                        return llvm::void_val;
                    }
                    auto reg = fn.new_register(ret_ty);
                    fn.block(blk).add(
                        llvm::instr::Assign{llvm::Value{reg}, std::move(call)});
                    return llvm::Value{reg};
                },
                [&](const ast::node::BinaryExpr &e) -> llvm::Value {
                    auto lhs = lower_rval(e.lhs, blk, fn);
                    auto rhs = lower_rval(e.rhs, blk, fn);
                    return std::visit(
                        overloaded{
                            [&](llvm::BinOp bop) -> llvm::Value {
                                auto reg = fn.new_register(llvm::ty_of(lhs));
                                fn.block(blk).add(llvm::instr::Assign{
                                    llvm::Value{reg},
                                    llvm::instr::BinOp{bop, lhs, rhs}});
                                return llvm::Value{reg};
                            },
                            [&](llvm::IcmpOp icmp) -> llvm::Value {
                                auto reg = fn.new_register(llvm::t_i1);
                                fn.block(blk).add(llvm::instr::Assign{
                                    llvm::Value{reg},
                                    llvm::instr::Icmp{icmp, lhs, rhs}});
                                return llvm::Value{reg};
                            },
                        },
                        sema_binop_to_llvm(e.op));
                },
                [&](const ast::node::UnaryExpr &e) -> llvm::Value {
                    auto operand = lower_rval(e.operand, blk, fn);
                    auto reg = fn.new_register(llvm::ty_of(operand));
                    switch (e.op) {
                    case sema::op::Un::Neg: // sub i64 0, x
                        fn.block(blk).add(llvm::instr::Assign{
                            llvm::Value{reg},
                            llvm::instr::BinOp{llvm::BinOp::Sub, llvm::i64_zero,
                                               operand}});
                        break;
                    case sema::op::Un::Not: // xor i1 b, 1
                        fn.block(blk).add(llvm::instr::Assign{
                            llvm::Value{reg},
                            llvm::instr::BinOp{llvm::BinOp::Xor, operand,
                                               llvm::i1_true}});
                        break;
                    }
                    return llvm::Value{reg};
                },
                [](const auto &) -> llvm::Value { std::unreachable(); },
            },
            arena.get(eid));
    }

    auto lower_lval_ptr(ast::node::id::LVal lval_id, std::size_t blk,
                        llvm::InternFunc &fn) -> llvm::Value /* ptr */ {
        return std::visit(
            overloaded{
                [&](const ast::node::VarExpr &e) -> llvm::Value {
                    return lookup_var_ptr(e.name, fn);
                },
                [&](const ast::node::FieldExpr &e) -> llvm::Value {
                    return lower_field_gep(lower_rval(e.expr, blk, fn), e.field,
                                           blk, fn);
                },
                [](const auto &) -> llvm::Value { std::unreachable(); },
            },
            arena.get(ast::node::id::Expr{lval_id}));
    }

    // ── helpers ──────────────────────────────────────────────────────────────

    // lookup: named var -> alloca ptr
    auto lookup_var_ptr(std::string_view name, llvm::InternFunc &fn)
        -> llvm::Value {
        if (auto local = fn.get_local(name))
            return llvm::Value{*local};
        if (auto gv = mod.get_global_var(name))
            return llvm::Value{*gv};
        std::unreachable();
    }

    // emit gep instr for field access
    auto lower_field_gep(llvm::Value inner, std::string_view field_name,
                         std::size_t blk, llvm::InternFunc &fn) -> llvm::Value {
        auto inner_ty = llvm::ty_of(inner);
        auto *ptr_ty = llvm::type_get_if<llvm::type::Ptr>(&inner_ty);
        auto *struct_ty =
            llvm::type_get_if<llvm::type::Struct>(ptr_ty->pointee.get());

        auto idx = field_index(struct_ty->id, field_name);
        const auto &entry = table.structs.get(struct_ty->id).value().get();
        auto field_llvm_ty = sema_to_llvm(entry.fields.at(idx));
        auto result_ptr_ty = llvm::ptr_type(field_llvm_ty);

        auto reg = fn.new_register(result_ptr_ty);
        fn.block(blk).add(llvm::instr::Assign{
            llvm::Value{reg}, llvm::instr::Gep{inner, idx, result_ptr_ty}});
        return llvm::Value{reg};
    }

    // in a struct: field name -> idx in field list
    auto field_index(std::string_view struct_name, std::string_view field_name)
        -> std::size_t {
        const auto &entry = table.structs.get(struct_name).value().get();
        for (std::size_t i = 0; i < entry.fields.size(); ++i)
            if (entry.fields.key_at(i) == field_name)
                return i;
        std::unreachable();
    }

    auto make_call_instr(std::string_view fn_name,
                         std::vector<llvm::Value> args) -> llvm::instr::Call {
        if (auto intern = mod.get_intern(fn_name)) {
            const auto &f = intern->get();
            auto param_types = std::vector<llvm::Type>{};
            for (const auto &p : f.params)
                param_types.push_back(p.ty);
            return llvm::instr::Call{std::string{fn_name}, f.ret_ty,
                                     std::move(param_types), false,
                                     std::move(args)};
        }
        if (auto ext = mod.get_extern(fn_name)) {
            return ext->get().make_call(std::move(args));
        }
        std::unreachable();
    }
};

} // namespace detail

// ── lower ────────────────────────────────────────────────────────────────────

[[nodiscard]] inline auto lower(Compiler<Phase::Sema> &&prev,
                                std::string_view source_name,
                                std::string_view target_triple = "")
    -> Compiler<Phase::IRLower> {
    auto mod = llvm::Module{source_name, target_triple};
    detail::IRLowerer{prev.arena, prev.global_table, prev.type_info, mod}.run(
        prev.program_root);
    return Compiler<Phase::IRLower>{std::move(prev), std::move(mod)};
}

} // namespace golite
