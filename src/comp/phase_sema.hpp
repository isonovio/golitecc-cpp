#pragma once
#include "../ast/arena.hpp"
#include "../ast/node.hpp"
#include "../sema/op.hpp"
#include "../sema/phase.hpp"
#include "../sema/type.hpp"
#include "../sema/type_info.hpp"
#include "../st/entry.hpp"
#include "../st/table.hpp"
#include "../util/overloaded.hpp"
#include "compiler.hpp"
#include "diag.hpp"
#include "phase.hpp"
#include "phase_parsing.hpp"
#include <cstddef>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace golite {

template <> struct Compiler<Phase::Sema> : Compiler<Phase::Parsing> {
    st::Table<sema::Phase::Type> global_table;
    sema::TypeInfo type_info;

    Compiler(Compiler<Phase::Parsing> &&base, st::Table<sema::Phase::Type> tbl,
             sema::TypeInfo info)
        : Compiler<Phase::Parsing>{std::move(base)},
          global_table{std::move(tbl)}, type_info{std::move(info)} {}
};

namespace detail {

// -- pass 1: symbol resolution ---------------------------------------------
//  registers names

struct SymbolPass {
    const ast::NodeArena &arena;
    st::Table<sema::Phase::Symbol> &table;
    Diags &diags;

    auto run(ast::node::Id<ast::node::Program> root) -> void {
        const auto &prog = std::get<ast::node::Program>(arena.get(root));
        for (auto td : prog.type_defs)
            visit_type_def(td);
        for (auto vd : prog.var_decls)
            visit_global_var_decl(vd);
        for (auto fn : prog.func_defs)
            visit_func_def(fn);
    }

    auto error(auto id, std::string msg) -> void {
        diags.push_back(Diag{arena.loc_of(id), Phase::Sema, std::move(msg)});
    }

    auto visit_type_def(ast::node::Id<ast::node::TypeDef> id) -> void {
        const auto &node = std::get<ast::node::TypeDef>(arena.get(id));
        auto opt_entry = table.add_struct(node.name);
        if (!opt_entry) {
            error(id, std::format("type is already defined: {}", node.name));
            return;
        }
        auto &entry = opt_entry->get();
        for (auto field_id : node.fields) {
            const auto &field =
                std::get<ast::node::FieldDecl>(arena.get(field_id));
            if (!entry.fields.insert(field.name))
                error(field_id,
                      std::format("field is already defined: {}", field.name));
        }
    }

    auto visit_global_var_decl(ast::node::Id<ast::node::VarDecl> id) -> void {
        const auto &node = std::get<ast::node::VarDecl>(arena.get(id));
        for (auto name : node.names) {
            if (!table.add_var(name))
                error(id, std::format("variable is already defined: {}", name));
        }
    }

    auto visit_func_def(ast::node::Id<ast::node::FuncDef> id) -> void {
        const auto &node = std::get<ast::node::FuncDef>(arena.get(id));
        auto opt_entry = table.add_func(node.name);
        if (!opt_entry) {
            error(id,
                  std::format("function is already defined: {}", node.name));
            return;
        }
        auto &func = opt_entry->get();

        for (auto param_id : node.params) {
            const auto &param =
                std::get<ast::node::FieldDecl>(arena.get(param_id));
            if (!func.params.insert(param.name)) {
                error(param_id, std::format("argument is already defined: {}",
                                            param.name));
            } else {
                func.locals.insert(
                    param.name,
                    st::entry::Var<sema::Phase::Symbol>::make(param.name));
            }
        }

        for (auto vd_id : node.local_vars) {
            const auto &vd = std::get<ast::node::VarDecl>(arena.get(vd_id));
            for (auto name : vd.names) {
                if (!func.locals.insert(
                        name, st::entry::Var<sema::Phase::Symbol>::make(name)))
                    error(vd_id,
                          std::format("variable is already defined: {}", name));
            }
        }
    }
};

// -- pass 2: name resolution -----------------------------------------------
//  validate name references
//  populate the symbol table with type info

struct NamePass {
    const ast::NodeArena &arena;
    const st::Table<sema::Phase::Symbol> &sym;
    st::Table<sema::Phase::Type> &table;
    Diags &diags;

    auto run(ast::node::Id<ast::node::Program> root) -> void {
        const auto &prog = std::get<ast::node::Program>(arena.get(root));
        for (auto td : prog.type_defs)
            visit_type_def(td);
        for (auto vd : prog.var_decls)
            visit_global_var_decl(vd);
        for (auto fn : prog.func_defs)
            visit_func_def(fn);
        if (!sym.funcs.contains("main"))
            error(root, "main function not found");
    }

    auto error(auto loc_id, std::string msg) -> void {
        diags.push_back(
            Diag{arena.loc_of(loc_id), Phase::Sema, std::move(msg)});
    }

    // ast::node::Type -> sema::Type
    auto resolve_type(ast::node::Type ast_ty, auto loc_id)
        -> std::optional<sema::Type> {
        return std::visit(
            overloaded{
                [](ast::node::IntTy) -> std::optional<sema::Type> {
                    return sema::type::Int{};
                },
                [](ast::node::BoolTy) -> std::optional<sema::Type> {
                    return sema::type::Bool{};
                },
                [&](ast::node::StructPtrTy s) -> std::optional<sema::Type> {
                    if (!sym.structs.contains(s.name)) {
                        error(loc_id,
                              std::format("type is not defined: {}", s.name));
                        return std::nullopt;
                    }
                    return sema::type::StructPtr{s.name};
                },
            },
            ast_ty);
    }

    // -- declarations ---------------------------------------------------------

    auto visit_type_def(ast::node::Id<ast::node::TypeDef> id) -> void {
        const auto &node = std::get<ast::node::TypeDef>(arena.get(id));
        auto opt_entry = table.add_struct(node.name);
        if (!opt_entry)
            return std::unreachable();
        auto &entry = opt_entry->get();
        for (auto field_id : node.fields) {
            const auto &field =
                std::get<ast::node::FieldDecl>(arena.get(field_id));
            auto ty = resolve_type(field.type, field_id);
            if (!ty)
                continue;
            entry.fields.insert(field.name, *ty);
        }
    }

    auto visit_global_var_decl(ast::node::Id<ast::node::VarDecl> id) -> void {
        const auto &node = std::get<ast::node::VarDecl>(arena.get(id));
        auto ty = resolve_type(node.type, id);
        if (!ty)
            return;
        for (auto name : node.names)
            table.add_var(name, *ty);
    }

    auto visit_func_def(ast::node::Id<ast::node::FuncDef> id) -> void {
        const auto &node = std::get<ast::node::FuncDef>(arena.get(id));

        if (node.name == "main") {
            if (!node.params.empty())
                error(node.params[0], "main function cannot have parameters");
            if (node.ret_type.has_value())
                error(id, "main function cannot have return type");
        }

        auto ret_ty = sema::Type{sema::type::Void{}};
        if (node.ret_type.has_value()) {
            if (auto resolved = resolve_type(*node.ret_type, id))
                ret_ty = *resolved;
        }

        auto opt_entry = table.add_func(node.name, ret_ty);
        if (!opt_entry)
            return std::unreachable();
        auto &func = opt_entry->get();

        for (auto param_id : node.params) {
            const auto &param =
                std::get<ast::node::FieldDecl>(arena.get(param_id));
            auto ty = resolve_type(param.type, param_id);
            if (!ty)
                continue;
            if (func.params.insert(param.name, *ty))
                func.locals.insert(param.name,
                                   st::entry::Var<sema::Phase::Type>{
                                       .id = param.name, .ty = *ty});
        }

        for (auto vd_id : node.local_vars) {
            const auto &vd = std::get<ast::node::VarDecl>(arena.get(vd_id));
            auto ty = resolve_type(vd.type, vd_id);
            if (!ty)
                continue;
            for (auto name : vd.names)
                func.locals.insert(name, st::entry::Var<sema::Phase::Type>{
                                             .id = name, .ty = *ty});
        }

        auto sym_func = sym.funcs.get(node.name);
        if (!sym_func)
            return;
        visit_stmts(node.body, sym_func->get());
    }

    // -- statements -------------------------------------------------

    auto visit_stmts(const std::vector<ast::node::id::Stmt> &stmts,
                     const st::entry::Func<sema::Phase::Symbol> &func_sym)
        -> void {
        for (auto s : stmts)
            visit_stmt(s, func_sym);
    }

    auto visit_stmt(ast::node::id::Stmt stmt_id,
                    const st::entry::Func<sema::Phase::Symbol> &func_sym)
        -> void {
        std::visit(overloaded{
                       [&](const ast::node::AssignStmt &s) {
                           visit_expr(ast::node::id::Expr{s.lhs}, func_sym);
                           visit_expr(s.rhs, func_sym);
                       },
                       [&](const ast::node::PrintStmt &s) {
                           for (auto arg : s.args)
                               visit_expr(arg, func_sym);
                       },
                       [&](const ast::node::ReadStmt &s) {
                           visit_expr(ast::node::id::Expr{s.lval}, func_sym);
                       },
                       [&](const ast::node::DeleteStmt &s) {
                           visit_expr(s.expr, func_sym);
                       },
                       [&](const ast::node::InvocStmt &s) {
                           visit_expr(ast::node::id::Expr{s.invoc}, func_sym);
                       },
                       [&](const ast::node::CondStmt &s) {
                           visit_expr(s.cond, func_sym);
                           visit_stmts(s.then_block, func_sym);
                           if (s.else_block)
                               visit_stmts(*s.else_block, func_sym);
                       },
                       [&](const ast::node::LoopStmt &s) {
                           visit_expr(s.cond, func_sym);
                           visit_stmts(s.body, func_sym);
                       },
                       [&](const ast::node::ReturnStmt &s) {
                           if (s.expr)
                               visit_expr(*s.expr, func_sym);
                       },
                       [](const auto &) {},
                   },
                   arena.get(stmt_id));
    }

    // -- expressions -------------------------------------------------

    auto visit_expr(ast::node::id::Expr expr_id,
                    const st::entry::Func<sema::Phase::Symbol> &func_sym)
        -> void {
        std::visit(overloaded{
                       [&](const ast::node::VarExpr &e) {
                           if (!func_sym.locals.contains(e.name) &&
                               !sym.vars.contains(e.name))
                               error(expr_id,
                                     std::format("variable is not declared: {}",
                                                 e.name));
                       },
                       [&](const ast::node::InvocExpr &e) {
                           if (!sym.funcs.contains(e.name))
                               error(expr_id,
                                     std::format("function is not defined: {}",
                                                 e.name));
                           for (auto arg : e.args)
                               visit_expr(arg, func_sym);
                       },
                       [&](const ast::node::NewExpr &e) {
                           if (!sym.structs.contains(e.type_name))
                               error(expr_id,
                                     std::format("type is not defined: {}",
                                                 e.type_name));
                       },
                       [&](const ast::node::FieldExpr &e) {
                           visit_expr(e.expr, func_sym);
                       },
                       [&](const ast::node::BinaryExpr &e) {
                           visit_expr(e.lhs, func_sym);
                           visit_expr(e.rhs, func_sym);
                       },
                       [&](const ast::node::UnaryExpr &e) {
                           visit_expr(e.operand, func_sym);
                       },
                       [](const ast::node::IntLit &) {},
                       [](const ast::node::BoolLit &) {},
                       [](const ast::node::NilLit &) {},
                       [](const auto &) {},
                   },
                   arena.get(expr_id));
    }
};

// -- pass 3: type resolution -----------------------------------------------
//  infers sema::Type of each ast::node::Expr and stores it in TypeInfo
//  checks type consistency
//
struct TypePass {
    const ast::NodeArena &arena;
    const st::Table<sema::Phase::Type> &table;
    sema::TypeInfo &type_info;
    Diags &diags;

    auto run(ast::node::Id<ast::node::Program> root) -> void {
        const auto &prog = std::get<ast::node::Program>(arena.get(root));
        for (auto fn : prog.func_defs)
            check_func(fn);
    }

    auto error(auto loc_id, std::string msg) -> void {
        diags.push_back(
            Diag{arena.loc_of(loc_id), Phase::Sema, std::move(msg)});
    }

    // local-first lookup
    auto lookup_var(std::string_view name,
                    const st::entry::Func<sema::Phase::Type> &func)
        -> std::optional<sema::Type> {
        if (auto local = func.locals.get(name))
            return local->get().ty;
        if (auto global = table.vars.get(name))
            return global->get().ty;
        std::unreachable();
        return std::nullopt;
    }

    // -- function / statement checking ----------------------------------------

    auto check_func(ast::node::Id<ast::node::FuncDef> id) -> void {
        const auto &node = std::get<ast::node::FuncDef>(arena.get(id));
        auto fe = table.funcs.get(node.name);
        if (!fe)
            return std::unreachable();
        check_stmts(node.body, fe->get());
    }

    auto check_stmts(const std::vector<ast::node::id::Stmt> &stmts,
                     const st::entry::Func<sema::Phase::Type> &func) -> void {
        for (auto s : stmts)
            check_stmt(s, func);
    }

    auto check_stmt(ast::node::id::Stmt sid,
                    const st::entry::Func<sema::Phase::Type> &func) -> void {
        std::visit(
            overloaded{
                // -- assign: infer lval, then constrain rval ------------------
                [&](const ast::node::AssignStmt &s) {
                    auto lval_ty =
                        infer(ast::node::id::Expr{s.lhs}, std::nullopt, func);
                    if (!lval_ty) {
                        error(ast::node::id::Expr{s.lhs},
                              "cannot infer type for nil");
                        return;
                    }
                    infer(s.rhs, lval_ty, func);
                },
                // -- printf: placeholder count + all args must be int ---------
                [&](const ast::node::PrintStmt &s) {
                    auto n_ph = count_d(s.fmt_str);
                    if (n_ph != s.args.size())
                        error(sid,
                              std::format(
                                  "number of placeholders ({}) does not match "
                                  "number of expressions ({})",
                                  n_ph, s.args.size()));
                    for (auto arg : s.args)
                        infer(arg, sema::Type{sema::type::Int{}}, func);
                },
                // -- scan: lval must be int -----------------------------------
                [&](const ast::node::ReadStmt &s) {
                    infer(ast::node::id::Expr{s.lval},
                          sema::Type{sema::type::Int{}}, func);
                },
                // -- delete: expr must be a struct pointer --------------------
                [&](const ast::node::DeleteStmt &s) {
                    auto ty = infer(s.expr, std::nullopt, func);
                    if (!ty) {
                        error(s.expr, "cannot infer type for nil");
                        return;
                    }
                    if (!std::holds_alternative<sema::type::StructPtr>(*ty))
                        error(s.expr, "not a struct pointer");
                },
                // -- invocation statement: type is discarded ------------------
                [&](const ast::node::InvocStmt &s) {
                    infer(ast::node::id::Expr{s.invoc}, std::nullopt, func);
                },
                // -- if / for: condition must be bool -------------------------
                [&](const ast::node::CondStmt &s) {
                    infer(s.cond, sema::Type{sema::type::Bool{}}, func);
                    check_stmts(s.then_block, func);
                    if (s.else_block)
                        check_stmts(*s.else_block, func);
                },
                [&](const ast::node::LoopStmt &s) {
                    infer(s.cond, sema::Type{sema::type::Bool{}}, func);
                    check_stmts(s.body, func);
                },
                // -- return ---------------------------------------------------
                [&](const ast::node::ReturnStmt &s) {
                    bool is_void =
                        std::holds_alternative<sema::type::Void>(func.ret_ty);
                    if (s.expr && !is_void) {
                        infer(*s.expr, func.ret_ty, func);
                    } else if (!s.expr && !is_void) {
                        error(sid, "missing return value");
                    } else if (s.expr && is_void) {
                        error(sid, "function does not take return value");
                    }
                },
                [](const auto &) {},
            },
            arena.get(sid));
    }

    // -- expr type inference -------------------------------------------------
    //  if expected != inferred, emit type-mismatch error, return nullopt
    //  if successful, record type in type_info, return it
    auto infer(ast::node::id::Expr eid, std::optional<sema::Type> expected,
               const st::entry::Func<sema::Phase::Type> &func)
        -> std::optional<sema::Type> {

        auto raw = std::visit(
            overloaded{
                [&](const ast::node::IntLit &) -> std::optional<sema::Type> {
                    return sema::type::Int{};
                },
                [&](const ast::node::BoolLit &) -> std::optional<sema::Type> {
                    return sema::type::Bool{};
                },
                [&](const ast::node::NilLit &) -> std::optional<sema::Type> {
                    return expected; // nil adopts context; nullopt = unknown
                },
                [&](const ast::node::VarExpr &e) -> std::optional<sema::Type> {
                    return lookup_var(e.name, func);
                },
                [&](const ast::node::NewExpr &e) -> std::optional<sema::Type> {
                    return sema::type::StructPtr{e.type_name};
                },
                // -- field expr: is not struct, no member field --------------
                [&](const ast::node::FieldExpr &e)
                    -> std::optional<sema::Type> {
                    auto expr_ty = infer(e.expr, std::nullopt, func);
                    if (!expr_ty)
                        return std::nullopt;
                    auto *sptr = std::get_if<sema::type::StructPtr>(&*expr_ty);
                    if (!sptr) {
                        error(eid,
                              std::format("type {} is not a struct pointer",
                                          sema::fmt_type(*expr_ty)));
                        return std::nullopt;
                    }
                    auto se = table.structs.get(sptr->name);
                    if (!se) {
                        std::unreachable(); // name pass err: struct not found
                        return std::nullopt;
                    }
                    auto field_ty = se->get().fields.get(e.field);
                    if (!field_ty) {
                        error(eid, std::format("type {} has no field {}",
                                               sptr->name, e.field));
                        return std::nullopt;
                    }
                    return field_ty->get();
                },
                // -- field expr: is not struct, no member field --------------
                [&](const ast::node::InvocExpr &e)
                    -> std::optional<sema::Type> {
                    auto fe = table.funcs.get(e.name);
                    if (!fe) {
                        std::unreachable(); // name pass err: func undefined
                        return std::nullopt;
                    }
                    const auto &fentry = fe->get();
                    if (e.args.size() != fentry.params.size()) {
                        error(eid,
                              std::format("function {} expects {} arguments, "
                                          "but {} were provided",
                                          e.name, fentry.params.size(),
                                          e.args.size()));
                        return std::nullopt;
                    }
                    for (std::size_t i = 0; i < e.args.size(); ++i) {
                        if (!infer(e.args[i], fentry.params.at(i), func))
                            return std::nullopt;
                    }
                    return fentry.ret_ty;
                },
                // -- binary expr: lhs then rhs, opeartor-operand mismatch ----
                [&](const ast::node::BinaryExpr &e)
                    -> std::optional<sema::Type> {
                    auto lhs_ty = infer(e.lhs, std::nullopt, func);
                    std::optional<sema::Type> op_ty;
                    if (lhs_ty) {
                        if (!infer(e.rhs, lhs_ty, func))
                            return std::nullopt;
                        op_ty = lhs_ty;
                    } else {
                        // lhs is nil: derive operand type from rhs instead
                        auto rhs_ty = infer(e.rhs, std::nullopt, func);
                        if (!rhs_ty) {
                            error(e.lhs, "cannot infer type for nil");
                            return std::nullopt;
                        }
                        if (!infer(e.lhs, rhs_ty, func)) // pin nil's type
                            return std::nullopt;
                        op_ty = rhs_ty;
                    }
                    auto result = sema::binop_result_type(e.op, *op_ty);
                    if (!result) {
                        error(eid,
                              std::format("binary operator {} does not allow "
                                          "operands of type {}",
                                          sema::op::fmt_binop(e.op),
                                          sema::fmt_type(*op_ty)));
                        return std::nullopt;
                    }
                    return result;
                },
                // -- unary expr: opeartor-operand mismatch -------------------
                [&](const ast::node::UnaryExpr &e)
                    -> std::optional<sema::Type> {
                    auto operand_ty = infer(e.operand, std::nullopt, func);
                    if (!operand_ty)
                        return std::nullopt;
                    auto result = sema::unop_result_type(e.op, *operand_ty);
                    if (!result) {
                        error(eid,
                              std::format("unary operator {} does not allow "
                                          "operand of type {}",
                                          sema::op::fmt_unop(e.op),
                                          sema::fmt_type(*operand_ty)));
                        return std::nullopt;
                    }
                    return result;
                },
                [](const auto &) -> std::optional<sema::Type> {
                    return std::nullopt;
                },
            },
            arena.get(eid));

        if (!raw)
            return std::nullopt;

        if (expected && *raw != *expected) {
            error(eid,
                  std::format("type mismatch: expected {}, got {}",
                              sema::fmt_type(*expected), sema::fmt_type(*raw)));
            return std::nullopt;
        }

        type_info.set(eid.index, *raw);
        return raw;
    }

    // count '%d' in a printf format string.
    static auto count_d(std::string_view s) -> std::size_t {
        std::size_t n = 0;
        for (std::size_t i = 0; i + 1 < s.size(); ++i)
            if (s[i] == '%' && s[i + 1] == 'd')
                ++n;
        return n;
    }
};

// -- pass 4: return checking -----------------------------------------------
//  every non-void function must return on all control-flow paths

struct ReturnPass {
    const ast::NodeArena &arena;
    Diags &diags;

    auto run(ast::node::Id<ast::node::Program> root) -> void {
        const auto &prog = std::get<ast::node::Program>(arena.get(root));
        for (auto fn : prog.func_defs)
            check_func(fn);
    }

    auto error(auto loc_id, std::string msg) -> void {
        diags.push_back(
            Diag{arena.loc_of(loc_id), Phase::Sema, std::move(msg)});
    }

    auto check_func(ast::node::Id<ast::node::FuncDef> id) -> void {
        const auto &node = std::get<ast::node::FuncDef>(arena.get(id));
        if (!node.ret_type.has_value())
            return; // void: no return required
        if (!block_returns(node.body))
            error(id, "function needs a return value");
    }

    // true if the block unconditionally returns on every path
    auto block_returns(const std::vector<ast::node::id::Stmt> &stmts) -> bool {
        for (auto s : stmts)
            if (stmt_returns(s))
                return true;
        return false;
    }

    auto stmt_returns(ast::node::id::Stmt sid) -> bool {
        return std::visit(
            overloaded{
                [](const ast::node::ReturnStmt &) -> bool { return true; },
                [&](const ast::node::CondStmt &s) -> bool {
                    return block_returns(s.then_block) &&
                           s.else_block.has_value() &&
                           block_returns(*s.else_block);
                },
                [](const ast::node::AssignStmt &) -> bool { return false; },
                [](const ast::node::PrintStmt &) -> bool { return false; },
                [](const ast::node::ReadStmt &) -> bool { return false; },
                [](const ast::node::DeleteStmt &) -> bool { return false; },
                [](const ast::node::InvocStmt &) -> bool { return false; },
                // loops may execute zero times, so body returns do not count
                [](const ast::node::LoopStmt &) -> bool { return false; },
                [](const auto &) -> bool { std::unreachable(); },
            },
            arena.get(sid));
    }
};

} // namespace detail

// -- analyse ----------------------------------------------------------------

[[nodiscard]] inline auto analyse(Compiler<Phase::Parsing> &&prev)
    -> std::expected<Compiler<Phase::Sema>, Diags> {
    auto diags = Diags{};

    // SymbolPass
    auto sym_table = st::Table<sema::Phase::Symbol>{};
    detail::SymbolPass{prev.arena, sym_table, diags}.run(prev.program_root);
    if (!diags.empty())
        return std::unexpected{std::move(diags)};

    // NamePass
    auto type_table = st::Table<sema::Phase::Type>{};
    detail::NamePass{prev.arena, sym_table, type_table, diags}.run(
        prev.program_root);
    if (!diags.empty())
        return std::unexpected{std::move(diags)};

    // TypePass
    auto type_info = sema::TypeInfo{prev.arena.size()};
    detail::TypePass{prev.arena, type_table, type_info, diags}.run(
        prev.program_root);
    if (!diags.empty())
        return std::unexpected{std::move(diags)};

    // ReturnPass
    detail::ReturnPass{prev.arena, diags}.run(prev.program_root);
    if (!diags.empty())
        return std::unexpected{std::move(diags)};

    return Compiler<Phase::Sema>{std::move(prev), std::move(type_table),
                                 std::move(type_info)};
}

} // namespace golite
