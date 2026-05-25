#pragma once
#include "../comp/source_loc.hpp"
#include "../util/overloaded.hpp"
#include "node.hpp"
#include "op.hpp"
#include <cstddef>
#include <format>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace golite {

struct NodeArena {
    std::vector<Node> nodes;
    std::vector<SourceLoc> locs; // parallel to nodes

    template <AnyNode N> auto alloc(N n, SourceLoc loc) -> NodeId<N> {
        auto id = NodeId<N>{nodes.size()};
        nodes.emplace_back(std::move(n));
        locs.push_back(loc);
        return id;
    }

    template <typename Tag> auto get(NodeId<Tag> id) const -> const Node & {
        return nodes[id.index];
    }

    template <typename Tag> auto loc_of(NodeId<Tag> id) const -> SourceLoc {
        return locs[id.index];
    }

    [[nodiscard]] auto size() const -> std::size_t { return nodes.size(); }

    [[nodiscard]] auto fmt(AnyNodeId id, std::size_t depth = 0) const
        -> std::string {
        auto pad = std::string(depth * 4, ' ');
        auto sub = [&](auto child_id) {
            return fmt(AnyNodeId{child_id}, depth + 1);
        };

        return std::visit(
            overloaded{
                [&](const Program &p) {
                    auto s = pad + "Program\n";
                    for (auto x : p.type_defs)
                        s += sub(x);
                    for (auto x : p.var_decls)
                        s += sub(x);
                    for (auto x : p.func_defs)
                        s += sub(x);
                    return s;
                },
                [&](const TypeDef &t) {
                    auto s = std::format("{}TypeDef {}\n", pad, t.name);
                    for (auto x : t.fields)
                        s += sub(x);
                    return s;
                },
                [&](const VarDecl &v) {
                    auto names = std::string{};
                    for (auto n : v.names) {
                        if (!names.empty())
                            names += ", ";
                        names += n;
                    }
                    return std::format("{}VarDecl {} {}\n", pad, names,
                                       fmt_type_node(v.type));
                },
                [&](const FieldDecl &f) {
                    return std::format("{}FieldDecl {} {}\n", pad, f.name,
                                       fmt_type_node(f.type));
                },
                [&](const FuncDef &fn) {
                    auto ret = fn.ret_type ? fmt_type_node(*fn.ret_type)
                                           : std::string{"void"};
                    auto s =
                        std::format("{}FuncDef {} -> {}\n", pad, fn.name, ret);
                    for (auto x : fn.params)
                        s += sub(x);
                    for (auto x : fn.local_vars)
                        s += sub(x);
                    for (auto x : fn.body)
                        s += sub(x);
                    return s;
                },
                [&](const AssignStmt &a) {
                    return std::format("{}AssignStmt\n", pad) + sub(a.lhs) +
                           sub(a.rhs);
                },
                [&](const PrintStmt &p) {
                    auto s =
                        std::format("{}PrintStmt \"{}\"\n", pad, p.fmt_str);
                    for (auto x : p.args)
                        s += sub(x);
                    return s;
                },
                [&](const ReadStmt &r) {
                    return std::format("{}ReadStmt\n", pad) + sub(r.lval);
                },
                [&](const DeleteStmt &d) {
                    return std::format("{}DeleteStmt\n", pad) + sub(d.expr);
                },
                [&](const InvocStmt &i) {
                    return std::format("{}InvocStmt\n", pad) + sub(i.invoc);
                },
                [&](const CondStmt &c) {
                    auto s = std::format("{}CondStmt\n", pad) + sub(c.cond);
                    s += std::format("{}    then\n", pad);
                    for (auto x : c.then_block)
                        s += sub(x);
                    if (c.else_block) {
                        s += std::format("{}    else\n", pad);
                        for (auto x : *c.else_block)
                            s += sub(x);
                    }
                    return s;
                },
                [&](const LoopStmt &l) {
                    auto s = std::format("{}LoopStmt\n", pad) + sub(l.cond);
                    for (auto x : l.body)
                        s += sub(x);
                    return s;
                },
                [&](const ReturnStmt &r) {
                    auto s = std::format("{}ReturnStmt\n", pad);
                    if (r.expr)
                        s += sub(*r.expr);
                    return s;
                },
                [&](const BinaryExpr &b) {
                    return std::format("{}BinaryExpr {}\n", pad,
                                       fmt_binop(b.op)) +
                           sub(b.lhs) + sub(b.rhs);
                },
                [&](const UnaryExpr &u) {
                    return std::format("{}UnaryExpr {}\n", pad,
                                       fmt_unop(u.op)) +
                           sub(u.operand);
                },
                [&](const VarExpr &v) {
                    return std::format("{}VarExpr {}\n", pad, v.name);
                },
                [&](const FieldExpr &f) {
                    return std::format("{}FieldExpr .{}\n", pad, f.field) +
                           sub(f.expr);
                },
                [&](const InvocExpr &i) {
                    auto s = std::format("{}InvocExpr {}\n", pad, i.name);
                    for (auto x : i.args)
                        s += sub(x);
                    return s;
                },
                [&](const NewExpr &n) {
                    return std::format("{}NewExpr {}\n", pad, n.type_name);
                },
                [&](const IntLit &l) {
                    return std::format("{}IntLit {}\n", pad, l.value);
                },
                [&](const BoolLit &l) {
                    return std::format("{}BoolLit {}\n", pad, l.value);
                },
                [&](const NilLit &) { return std::format("{}NilLit\n", pad); },
            },
            nodes[id.index]);
    }
};

} // namespace golite
