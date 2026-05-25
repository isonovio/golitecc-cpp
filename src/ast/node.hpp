#pragma once
#include "../util/overloaded.hpp"
#include "op.hpp"
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace golite {

// -- node id -----------------------------------------------------------------

// -- tag types
struct ExprTag {};
struct StmtTag {};
struct LValueTag {};
struct AnyTag {};

// -- traits: forward declarations
template <typename N> struct is_expr_node : std::false_type {};
template <typename N> struct is_stmt_node : std::false_type {};
template <typename N> struct is_lvalue_node : std::false_type {};
template <typename N> struct is_any_node : std::false_type {};

// -- concepts
template <typename N>
concept ExprNode = is_expr_node<N>::value;
template <typename N>
concept StmtNode = is_stmt_node<N>::value;
template <typename N>
concept LValueNode = is_lvalue_node<N>::value;
template <typename N>
concept AnyNode = is_any_node<N>::value;

// -- primary template
template <typename N> struct NodeId {
    std::size_t index;
    auto operator==(const NodeId &) const -> bool = default;
};

// -- tempalte specializations
template <> struct NodeId<LValueTag> {
    std::size_t index = 0;
    auto operator==(const NodeId &) const -> bool = default;

    template <LValueNode N> NodeId(NodeId<N> id) noexcept : index{id.index} {}
};

template <> struct NodeId<ExprTag> {
    std::size_t index = 0;
    auto operator==(const NodeId &) const -> bool = default;

    template <ExprNode N> NodeId(NodeId<N> id) noexcept : index{id.index} {}

    NodeId(NodeId<LValueTag> id) noexcept : index{id.index} {} // LValue <= Expr
};

template <> struct NodeId<StmtTag> {
    std::size_t index = 0;
    auto operator==(const NodeId &) const -> bool = default;

    template <StmtNode N> NodeId(NodeId<N> id) noexcept : index{id.index} {}
};

template <> struct NodeId<AnyTag> {
    std::size_t index = 0;
    auto operator==(const NodeId &) const -> bool = default;

    template <AnyNode N> NodeId(NodeId<N> id) noexcept : index{id.index} {}

    NodeId(NodeId<ExprTag> id) noexcept : index{id.index} {}   // Expr <= Any
    NodeId(NodeId<StmtTag> id) noexcept : index{id.index} {}   // Stmt <= Any
    NodeId(NodeId<LValueTag> id) noexcept : index{id.index} {} // LValue <= Any
};

using ExprNodeId = NodeId<ExprTag>;
using StmtNodeId = NodeId<StmtTag>;
using LValueNodeId = NodeId<LValueTag>;
using AnyNodeId = NodeId<AnyTag>;

// -- ast nodes ---------------------------------------------------------------

// -- ast type nodes

struct IntTy {};
struct BoolTy {};
struct StructPtrTy {
    std::string_view name;
};
using TypeNode = std::variant<IntTy, BoolTy, StructPtrTy>;

// -- expression nodes

struct BinaryExpr {
    BinOp op;
    NodeId<ExprTag> lhs;
    NodeId<ExprTag> rhs;
};

struct UnaryExpr {
    UnOp op;
    NodeId<ExprTag> operand;
};

struct VarExpr {
    std::string_view name;
};
struct FieldExpr {
    NodeId<ExprTag> expr;
    std::string_view field;
};

struct InvocExpr {
    std::string_view name;
    std::vector<NodeId<ExprTag>> args;
};

struct NewExpr {
    std::string_view type_name;
};

struct IntLit {
    std::int64_t value;
};
struct BoolLit {
    bool value;
};
struct NilLit {};

// -- statement nodes

struct AssignStmt {
    NodeId<LValueTag> lhs;
    NodeId<ExprTag> rhs;
};

struct PrintStmt {
    std::string_view fmt_str;
    std::vector<NodeId<ExprTag>> args;
};

struct ReadStmt {
    NodeId<LValueTag> lval;
};
struct DeleteStmt {
    NodeId<ExprTag> expr;
};
struct InvocStmt {
    NodeId<InvocExpr> invoc;
};

struct CondStmt {
    NodeId<ExprTag> cond;
    std::vector<NodeId<StmtTag>> then_block;
    std::optional<std::vector<NodeId<StmtTag>>> else_block;
};

struct LoopStmt {
    NodeId<ExprTag> cond;
    std::vector<NodeId<StmtTag>> body;
};

struct ReturnStmt {
    std::optional<NodeId<ExprTag>> expr;
};

// -- structural nodes

struct FieldDecl {
    std::string_view name;
    TypeNode type;
};

struct TypeDef {
    std::string_view name;
    std::vector<NodeId<FieldDecl>> fields;
};

struct VarDecl {
    std::vector<std::string_view> names;
    TypeNode type;
};

struct FuncDef {
    std::string_view name;
    std::vector<NodeId<FieldDecl>> params;
    std::optional<TypeNode> ret_type;
    std::vector<NodeId<VarDecl>> local_vars;
    std::vector<NodeId<StmtTag>> body;
};

struct Program {
    std::vector<NodeId<TypeDef>> type_defs;
    std::vector<NodeId<VarDecl>> var_decls;
    std::vector<NodeId<FuncDef>> func_defs;
};

// -- unions ------------------------------------------------------------------

// -- variants
using Node =
    std::variant<BinaryExpr, UnaryExpr, VarExpr, FieldExpr, InvocExpr, NewExpr,
                 IntLit, BoolLit, NilLit, AssignStmt, PrintStmt, ReadStmt,
                 DeleteStmt, CondStmt, LoopStmt, ReturnStmt, InvocStmt,
                 FieldDecl, TypeDef, VarDecl, FuncDef, Program>;

// -- trait specializations
template <> struct is_expr_node<BinaryExpr> : std::true_type {};
template <> struct is_expr_node<UnaryExpr> : std::true_type {};
template <> struct is_expr_node<VarExpr> : std::true_type {};
template <> struct is_expr_node<FieldExpr> : std::true_type {};
template <> struct is_expr_node<InvocExpr> : std::true_type {};
template <> struct is_expr_node<NewExpr> : std::true_type {};
template <> struct is_expr_node<IntLit> : std::true_type {};
template <> struct is_expr_node<BoolLit> : std::true_type {};
template <> struct is_expr_node<NilLit> : std::true_type {};

template <> struct is_stmt_node<AssignStmt> : std::true_type {};
template <> struct is_stmt_node<PrintStmt> : std::true_type {};
template <> struct is_stmt_node<ReadStmt> : std::true_type {};
template <> struct is_stmt_node<DeleteStmt> : std::true_type {};
template <> struct is_stmt_node<CondStmt> : std::true_type {};
template <> struct is_stmt_node<LoopStmt> : std::true_type {};
template <> struct is_stmt_node<ReturnStmt> : std::true_type {};
template <> struct is_stmt_node<InvocStmt> : std::true_type {};

template <> struct is_lvalue_node<VarExpr> : std::true_type {};
template <> struct is_lvalue_node<FieldExpr> : std::true_type {};

template <> struct is_any_node<BinaryExpr> : std::true_type {};
template <> struct is_any_node<UnaryExpr> : std::true_type {};
template <> struct is_any_node<VarExpr> : std::true_type {};
template <> struct is_any_node<FieldExpr> : std::true_type {};
template <> struct is_any_node<InvocExpr> : std::true_type {};
template <> struct is_any_node<NewExpr> : std::true_type {};
template <> struct is_any_node<IntLit> : std::true_type {};
template <> struct is_any_node<BoolLit> : std::true_type {};
template <> struct is_any_node<NilLit> : std::true_type {};
template <> struct is_any_node<AssignStmt> : std::true_type {};
template <> struct is_any_node<PrintStmt> : std::true_type {};
template <> struct is_any_node<ReadStmt> : std::true_type {};
template <> struct is_any_node<DeleteStmt> : std::true_type {};
template <> struct is_any_node<CondStmt> : std::true_type {};
template <> struct is_any_node<LoopStmt> : std::true_type {};
template <> struct is_any_node<ReturnStmt> : std::true_type {};
template <> struct is_any_node<InvocStmt> : std::true_type {};
template <> struct is_any_node<FieldDecl> : std::true_type {};
template <> struct is_any_node<TypeDef> : std::true_type {};
template <> struct is_any_node<VarDecl> : std::true_type {};
template <> struct is_any_node<FuncDef> : std::true_type {};
template <> struct is_any_node<Program> : std::true_type {};

// -- formatting --------------------------------------------------------------

inline auto fmt_type_node(const TypeNode &t) -> std::string {
    return std::visit(overloaded{
                          [](IntTy) -> std::string { return "int"; },
                          [](BoolTy) -> std::string { return "bool"; },
                          [](StructPtrTy s) -> std::string {
                              return std::format("*{}", s.name);
                          },
                      },
                      t);
};

} // namespace golite
