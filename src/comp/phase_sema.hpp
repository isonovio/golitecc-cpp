#pragma once
#include "../ast/arena.hpp"
#include "../ast/node.hpp"
#include "../sema/phase.hpp"
#include "../sema/type.hpp"
#include "../st/entry.hpp"
#include "../st/table.hpp"
#include "../util/overloaded.hpp"
#include "compiler.hpp"
#include "diag.hpp"
#include "phase.hpp"
#include "phase_parsing.hpp"
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace golite {

template <> struct Compiler<Phase::Sema> : Compiler<Phase::Parsing> {
    st::Table<sema::Phase::Type> global_table;

    Compiler(Compiler<Phase::Parsing> &&base, st::Table<sema::Phase::Type> tbl)
        : Compiler<Phase::Parsing>{std::move(base)},
          global_table{std::move(tbl)} {}
};

namespace detail {

// -- pass 1: symbol resolution -----------------------------------------------
//  register declared names in st::Table<sema::Phase::Symbol>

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
//  convert the table into st::Table<sema::Phase::Type> by populating type info
//  validates that name references are valid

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

    // Resolve an AST type annotation to a sema::Type.
    // Returns nullopt and emits an error if a referenced struct is not defined.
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
        // Silently skip duplicate types — already errored in symbol pass.
        auto opt_entry = table.add_struct(node.name);
        if (!opt_entry)
            return;
        auto &entry = opt_entry->get();
        for (auto field_id : node.fields) {
            const auto &field =
                std::get<ast::node::FieldDecl>(arena.get(field_id));
            auto ty = resolve_type(field.type, field_id);
            if (!ty)
                continue;                         // type error already reported
            entry.fields.insert(field.name, *ty); // silently skip dup fields
        }
    }

    auto visit_global_var_decl(ast::node::Id<ast::node::VarDecl> id) -> void {
        const auto &node = std::get<ast::node::VarDecl>(arena.get(id));
        auto ty = resolve_type(node.type, id);
        if (!ty)
            return;
        for (auto name : node.names)
            table.add_var(name, *ty); // silently skip duplicate names
    }

    auto visit_func_def(ast::node::Id<ast::node::FuncDef> id) -> void {
        const auto &node = std::get<ast::node::FuncDef>(arena.get(id));

        // main-specific constraints
        if (node.name == "main") {
            if (!node.params.empty())
                error(node.params[0], "main function cannot have parameters");
            if (node.ret_type.has_value())
                error(id, "main function cannot have return type");
        }

        // Resolve return type (absent ret_type means void)
        auto ret_ty = sema::Type{sema::type::Void{}};
        if (node.ret_type.has_value()) {
            if (auto resolved = resolve_type(*node.ret_type, id))
                ret_ty = *resolved;
        }

        // Create Type-phase func entry; silently skip duplicates.
        auto opt_entry = table.add_func(node.name, ret_ty);
        if (!opt_entry)
            return;
        auto &func = opt_entry->get();

        // Resolve param types and register them in both params and locals.
        for (auto param_id : node.params) {
            const auto &param =
                std::get<ast::node::FieldDecl>(arena.get(param_id));
            auto ty = resolve_type(param.type, param_id);
            if (!ty)
                continue;
            if (func.params.insert(param.name, *ty)) // silently skip dup params
                func.locals.insert(param.name,
                                   st::entry::Var<sema::Phase::Type>{
                                       .id = param.name, .ty = *ty});
        }

        // Resolve local var types.
        for (auto vd_id : node.local_vars) {
            const auto &vd = std::get<ast::node::VarDecl>(arena.get(vd_id));
            auto ty = resolve_type(vd.type, vd_id);
            if (!ty)
                continue;
            for (auto name : vd.names)
                func.locals.insert( // silently skip duplicate local names
                    name,
                    st::entry::Var<sema::Phase::Type>{.id = name, .ty = *ty});
        }

        // Validate name references in the function body.
        // Use sym (Symbol-phase) for scope lookups — this avoids cascading
        // "not declared" errors when a variable's type annotation failed.
        auto sym_func = sym.funcs.get(node.name);
        if (!sym_func)
            return; // should always exist at this point
        visit_stmts(node.body, sym_func->get());
    }

    // -- statement/expression visitors ----------------------------------------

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
                       [](const auto &) {}, // defensive: non-stmt nodes
                   },
                   arena.get(stmt_id));
    }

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
                           // field existence is checked in the type pass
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
                       [](const auto &) {}, // defensive: non-expr nodes
                   },
                   arena.get(expr_id));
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

    return Compiler<Phase::Sema>{std::move(prev), std::move(type_table)};
}

} // namespace golite
