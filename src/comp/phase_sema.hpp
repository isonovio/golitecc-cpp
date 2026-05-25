#pragma once
#include "../ast/arena.hpp"
#include "../ast/node.hpp"
#include "../st/entry.hpp"
#include "../st/table.hpp"
#include "compiler.hpp"
#include "diag.hpp"
#include "phase.hpp"
#include "phase_parsing.hpp"
#include <expected>
#include <format>
#include <string>
#include <utility>

namespace golite {

template <> struct Compiler<Phase::Sema> : Compiler<Phase::Parsing> {
    st::Table<sema::Phase::Symbol> global_table;

    Compiler(Compiler<Phase::Parsing> &&base,
             st::Table<sema::Phase::Symbol> tbl)
        : Compiler<Phase::Parsing>{std::move(base)},
          global_table{std::move(tbl)} {}
};

// -- semantic analysis impls -------------------------------------------------

// -- pass 1: symbol resolution

namespace detail {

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

} // namespace detail

// -- caller interface --------------------------------------------------------

[[nodiscard]] inline auto analyse(Compiler<Phase::Parsing> &&prev)
    -> std::expected<Compiler<Phase::Sema>, Diags> {
    auto table = st::Table<sema::Phase::Symbol>{};
    auto diags = Diags{};

    detail::SymbolPass{prev.arena, table, diags}.run(prev.program_root);

    if (!diags.empty())
        return std::unexpected{std::move(diags)};

    return Compiler<Phase::Sema>{std::move(prev), std::move(table)};
}

} // namespace golite
