#pragma once
#include "../sema/op.hpp"
#include "../util/overloaded.hpp"
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace golite::ast::node {

// -- node id -----------------------------------------------------------------

// -- tags
namespace tag {
struct Expr {};
struct Stmt {};
struct LVal {};
struct Any {};
} // namespace tag

// -- unions
template <typename N> struct is_expr : std::false_type {};
template <typename N> struct is_stmt : std::false_type {};
template <typename N> struct is_lval : std::false_type {};
template <typename N> struct is_any : std::false_type {};
template <typename N>
concept Expr = is_expr<N>::value;
template <typename N>
concept Stmt = is_stmt<N>::value;
template <typename N>
concept LVal = is_lval<N>::value;
template <typename N>
concept Any = is_any<N>::value;

// -- node id
template <typename N> struct Id {
    std::size_t index;
    auto operator==(const Id &) const -> bool = default;
};
template <> struct Id<tag::LVal> {
    std::size_t index = 0;
    auto operator==(const Id &) const -> bool = default;

    template <LVal N> Id(Id<N> id) noexcept : index{id.index} {}
};
template <> struct Id<tag::Expr> {
    std::size_t index = 0;
    auto operator==(const Id &) const -> bool = default;

    template <Expr N> Id(Id<N> id) noexcept : index{id.index} {}

    Id(Id<tag::LVal> id) noexcept : index{id.index} {} // LValue <= Expr
};
template <> struct Id<tag::Stmt> {
    std::size_t index = 0;
    auto operator==(const Id &) const -> bool = default;

    template <Stmt N> Id(Id<N> id) noexcept : index{id.index} {}
};
template <> struct Id<tag::Any> {
    std::size_t index = 0;
    auto operator==(const Id &) const -> bool = default;

    template <Any N> Id(Id<N> id) noexcept : index{id.index} {}

    Id(Id<tag::Expr> id) noexcept : index{id.index} {} // Expr <= Any
    Id(Id<tag::Stmt> id) noexcept : index{id.index} {} // Stmt <= Any
    Id(Id<tag::LVal> id) noexcept : index{id.index} {} // LValue <= Any
};
namespace id {
using Expr = Id<tag::Expr>;
using Stmt = Id<tag::Stmt>;
using LVal = Id<tag::LVal>;
using Any = Id<tag::Any>;
} // namespace id

// -- ast nodes ---------------------------------------------------------------

// -- ast type nodes

struct IntTy {};
struct BoolTy {};
struct StructPtrTy {
    std::string_view name;
};
using Type = std::variant<IntTy, BoolTy, StructPtrTy>;

// -- expression nodes

struct BinaryExpr {
    sema::op::Bin op;
    Id<tag::Expr> lhs;
    Id<tag::Expr> rhs;
};

struct UnaryExpr {
    sema::op::Un op;
    Id<tag::Expr> operand;
};

struct VarExpr {
    std::string_view name;
};
struct FieldExpr {
    Id<tag::Expr> expr;
    std::string_view field;
};

struct InvocExpr {
    std::string_view name;
    std::vector<Id<tag::Expr>> args;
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
    Id<tag::LVal> lhs;
    Id<tag::Expr> rhs;
};

struct PrintStmt {
    std::string_view fmt_str;
    std::vector<Id<tag::Expr>> args;
};

struct ReadStmt {
    Id<tag::LVal> lval;
};
struct DeleteStmt {
    Id<tag::Expr> expr;
};
struct InvocStmt {
    Id<InvocExpr> invoc;
};

struct CondStmt {
    Id<tag::Expr> cond;
    std::vector<Id<tag::Stmt>> then_block;
    std::optional<std::vector<Id<tag::Stmt>>> else_block;
};

struct LoopStmt {
    Id<tag::Expr> cond;
    std::vector<Id<tag::Stmt>> body;
};

struct ReturnStmt {
    std::optional<Id<tag::Expr>> expr;
};

// -- structural nodes

struct FieldDecl {
    std::string_view name;
    Type type;
};

struct TypeDef {
    std::string_view name;
    std::vector<Id<FieldDecl>> fields;
};

struct VarDecl {
    std::vector<std::string_view> names;
    Type type;
};

struct FuncDef {
    std::string_view name;
    std::vector<Id<FieldDecl>> params;
    std::optional<Type> ret_type;
    std::vector<Id<VarDecl>> local_vars;
    std::vector<Id<tag::Stmt>> body;
};

struct Program {
    std::vector<Id<TypeDef>> type_defs;
    std::vector<Id<VarDecl>> var_decls;
    std::vector<Id<FuncDef>> func_defs;
};

// -- unions ------------------------------------------------------------------

// -- variants
using Node =
    std::variant<BinaryExpr, UnaryExpr, VarExpr, FieldExpr, InvocExpr, NewExpr,
                 IntLit, BoolLit, NilLit, AssignStmt, PrintStmt, ReadStmt,
                 DeleteStmt, CondStmt, LoopStmt, ReturnStmt, InvocStmt,
                 FieldDecl, TypeDef, VarDecl, FuncDef, Program>;

// -- trait specializations
template <> struct is_expr<BinaryExpr> : std::true_type {};
template <> struct is_expr<UnaryExpr> : std::true_type {};
template <> struct is_expr<VarExpr> : std::true_type {};
template <> struct is_expr<FieldExpr> : std::true_type {};
template <> struct is_expr<InvocExpr> : std::true_type {};
template <> struct is_expr<NewExpr> : std::true_type {};
template <> struct is_expr<IntLit> : std::true_type {};
template <> struct is_expr<BoolLit> : std::true_type {};
template <> struct is_expr<NilLit> : std::true_type {};

template <> struct is_stmt<AssignStmt> : std::true_type {};
template <> struct is_stmt<PrintStmt> : std::true_type {};
template <> struct is_stmt<ReadStmt> : std::true_type {};
template <> struct is_stmt<DeleteStmt> : std::true_type {};
template <> struct is_stmt<CondStmt> : std::true_type {};
template <> struct is_stmt<LoopStmt> : std::true_type {};
template <> struct is_stmt<ReturnStmt> : std::true_type {};
template <> struct is_stmt<InvocStmt> : std::true_type {};

template <> struct is_lval<VarExpr> : std::true_type {};
template <> struct is_lval<FieldExpr> : std::true_type {};

template <> struct is_any<BinaryExpr> : std::true_type {};
template <> struct is_any<UnaryExpr> : std::true_type {};
template <> struct is_any<VarExpr> : std::true_type {};
template <> struct is_any<FieldExpr> : std::true_type {};
template <> struct is_any<InvocExpr> : std::true_type {};
template <> struct is_any<NewExpr> : std::true_type {};
template <> struct is_any<IntLit> : std::true_type {};
template <> struct is_any<BoolLit> : std::true_type {};
template <> struct is_any<NilLit> : std::true_type {};
template <> struct is_any<AssignStmt> : std::true_type {};
template <> struct is_any<PrintStmt> : std::true_type {};
template <> struct is_any<ReadStmt> : std::true_type {};
template <> struct is_any<DeleteStmt> : std::true_type {};
template <> struct is_any<CondStmt> : std::true_type {};
template <> struct is_any<LoopStmt> : std::true_type {};
template <> struct is_any<ReturnStmt> : std::true_type {};
template <> struct is_any<InvocStmt> : std::true_type {};
template <> struct is_any<FieldDecl> : std::true_type {};
template <> struct is_any<TypeDef> : std::true_type {};
template <> struct is_any<VarDecl> : std::true_type {};
template <> struct is_any<FuncDef> : std::true_type {};
template <> struct is_any<Program> : std::true_type {};

// -- formatting --------------------------------------------------------------

inline auto fmt_type(const Type &t) -> std::string {
    return std::visit(overloaded{
                          [](IntTy) -> std::string { return "int"; },
                          [](BoolTy) -> std::string { return "bool"; },
                          [](StructPtrTy s) -> std::string {
                              return std::format("*{}", s.name);
                          },
                      },
                      t);
};

} // namespace golite::ast::node
