#pragma once
#include "../ast/arena.hpp"
#include "../ast/node.hpp"
#include "../ls/lexeme.hpp"
#include "../ls/stream.hpp"
#include "../sema/op.hpp"
#include "compiler.hpp"
#include "diag.hpp"
#include "phase.hpp"
#include "phase_lexing.hpp"
#include "source_loc.hpp"
#include <cstddef>
#include <expected>
#include <format>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace golite {

template <> struct Compiler<Phase::Parsing> : Compiler<Phase::Lexing> {
    ast::NodeArena arena;
    ast::node::Id<ast::node::Program>
        program_root; // specific type: always a Program node

    Compiler(Compiler<Phase::Lexing> &&base_, ast::NodeArena arena_,
             ast::node::Id<ast::node::Program> root_)
        : Compiler<Phase::Lexing>{std::move(base_)}, arena{std::move(arena_)},
          program_root{root_} {}
};

// -- parser impl -------------------------------------------------------------
//
namespace detail {

struct Parser {
    const ls::LexemeStream &stream;
    ast::NodeArena &arena;
    Diags &errs;
    std::size_t pos = 0;

    auto peek() const -> const ls::Lexeme & { return stream.lexemes[pos]; }
    auto cur_loc() const -> SourceLoc { return stream.locs[pos]; }

    auto advance() -> const ls::Lexeme & {
        const auto &t = stream.lexemes[pos];
        if (pos + 1 < stream.lexemes.size())
            ++pos;
        return t;
    }

    template <typename T> auto is() const -> bool {
        return std::holds_alternative<T>(peek());
    }
    template <typename T> auto is_ahead(std::size_t offset) const -> bool {
        auto i = pos + offset;
        return i < stream.lexemes.size() &&
               std::holds_alternative<T>(stream.lexemes[i]);
    }

    template <typename T> auto expect(std::string_view desc) -> bool {
        if (is<T>()) {
            advance();
            return true;
        }
        errs.push_back(Diag{
            cur_loc(), Phase::Parsing,
            std::format("expected {}, got {}", desc, ls::fmt_lexeme(peek()))});
        return false;
    }

    template <typename T> auto take(std::string_view desc) -> std::optional<T> {
        if (is<T>())
            return std::get<T>(advance());
        errs.push_back(Diag{
            cur_loc(), Phase::Parsing,
            std::format("expected {}, got {}", desc, ls::fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto is_type_start() const -> bool {
        return is<ls::tok::KwInt>() || is<ls::tok::KwBool>() ||
               is<ls::tok::Star>();
    }

    template <typename Specific>
    static auto as_stmt(std::optional<ast::node::Id<Specific>> opt)
        -> std::optional<ast::node::Id<ast::node::tag::Stmt>> {
        if (!opt)
            return std::nullopt;
        return *opt;
    }

    // -- grammar rules
    auto parse_type() -> std::optional<ast::node::Type> {
        if (is<ls::tok::KwInt>()) {
            advance();
            return ast::node::Type{ast::node::IntTy{}};
        }
        if (is<ls::tok::KwBool>()) {
            advance();
            return ast::node::Type{ast::node::BoolTy{}};
        }
        if (is<ls::tok::Star>()) {
            advance();
            auto name = take<ls::tok::Ident>("struct name");
            if (!name)
                return std::nullopt;
            return ast::node::Type{ast::node::StructPtrTy{name->name}};
        }
        errs.push_back(
            Diag{cur_loc(), Phase::Parsing,
                 std::format("expected type, got {}", ls::fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto parse_field_decl()
        -> std::optional<ast::node::Id<ast::node::FieldDecl>> {
        auto loc = cur_loc();
        auto name = take<ls::tok::Ident>("field name");
        if (!name)
            return std::nullopt;
        auto type = parse_type();
        if (!type)
            return std::nullopt;
        return arena.alloc(ast::node::FieldDecl{name->name, *type}, loc);
    }

    auto parse_type_decl() -> std::optional<ast::node::Id<ast::node::TypeDef>> {
        auto loc = cur_loc();
        advance(); // TYPE
        auto name = take<ls::tok::Ident>("type name");
        if (!name)
            return std::nullopt;
        if (!expect<ls::tok::KwStruct>("struct"))
            return std::nullopt;
        if (!expect<ls::tok::LBrace>("{"))
            return std::nullopt;
        auto fields = std::vector<ast::node::Id<ast::node::FieldDecl>>{};
        do {
            auto fd = parse_field_decl();
            if (!fd)
                return std::nullopt;
            fields.push_back(*fd);
            if (!expect<ls::tok::Semi>(";"))
                return std::nullopt;
        } while (!is<ls::tok::RBrace>() && !is<ls::tok::Eof>());
        if (!expect<ls::tok::RBrace>("}"))
            return std::nullopt;
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::TypeDef{name->name, std::move(fields)},
                           loc);
    }

    auto parse_var_decl() -> std::optional<ast::node::Id<ast::node::VarDecl>> {
        auto loc = cur_loc();
        advance(); // VAR
        auto names = std::vector<std::string_view>{};
        auto first = take<ls::tok::Ident>("variable name");
        if (!first)
            return std::nullopt;
        names.push_back(first->name);
        while (is<ls::tok::Comma>()) {
            advance();
            auto n = take<ls::tok::Ident>("variable name");
            if (!n)
                return std::nullopt;
            names.push_back(n->name);
        }
        auto type = parse_type();
        if (!type)
            return std::nullopt;
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::VarDecl{std::move(names), *type}, loc);
    }

    auto parse_invoc_expr()
        -> std::optional<ast::node::Id<ast::node::InvocExpr>> {
        auto loc = cur_loc();
        auto name = std::get<ls::tok::Ident>(advance()).name;
        if (!expect<ls::tok::LParen>("("))
            return std::nullopt;
        auto args = std::vector<ast::node::Id<ast::node::tag::Expr>>{};
        if (!is<ls::tok::RParen>()) {
            auto arg = parse_expr();
            if (!arg)
                return std::nullopt;
            args.push_back(*arg);
            while (is<ls::tok::Comma>()) {
                advance();
                arg = parse_expr();
                if (!arg)
                    return std::nullopt;
                args.push_back(*arg);
            }
        }
        if (!expect<ls::tok::RParen>(")"))
            return std::nullopt;
        return arena.alloc(ast::node::InvocExpr{name, std::move(args)}, loc);
    }

    auto parse_factor() -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto loc = cur_loc();
        if (is<ls::tok::LParen>()) {
            advance();
            auto e = parse_expr();
            if (!e)
                return std::nullopt;
            if (!expect<ls::tok::RParen>(")"))
                return std::nullopt;
            return e;
        }
        if (is<ls::tok::Ident>()) {
            if (is_ahead<ls::tok::LParen>(1)) {
                auto inv = parse_invoc_expr();
                if (!inv)
                    return std::nullopt;
                return *inv; // ast::node::Id<InvocExpr> →
                             // ast::node::Id<ast::node::tag::Expr>
            }
            return arena.alloc(
                ast::node::VarExpr{std::get<ls::tok::Ident>(advance()).name},
                loc);
        }
        if (is<ls::tok::KwNew>()) {
            advance();
            auto name = take<ls::tok::Ident>("struct name");
            if (!name)
                return std::nullopt;
            return arena.alloc(ast::node::NewExpr{name->name}, loc);
        }
        if (is<ls::tok::IntLit>())
            return arena.alloc(
                ast::node::IntLit{std::get<ls::tok::IntLit>(advance()).value},
                loc);
        if (is<ls::tok::KwTrue>()) {
            advance();
            return arena.alloc(ast::node::BoolLit{true}, loc);
        }
        if (is<ls::tok::KwFalse>()) {
            advance();
            return arena.alloc(ast::node::BoolLit{false}, loc);
        }
        if (is<ls::tok::KwNil>()) {
            advance();
            return arena.alloc(ast::node::NilLit{}, loc);
        }
        errs.push_back(Diag{loc, Phase::Parsing,
                            std::format("expected expression, got {}",
                                        ls::fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto parse_selector_term()
        -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto e = parse_factor();
        if (!e)
            return std::nullopt;
        while (is<ls::tok::Dot>()) {
            auto loc = cur_loc();
            advance();
            auto f = take<ls::tok::Ident>("field name");
            if (!f)
                return std::nullopt;
            e = arena.alloc(ast::node::FieldExpr{*e, f->name}, loc);
        }
        return e;
    }

    auto parse_unary_term()
        -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto loc = cur_loc();
        if (is<ls::tok::Bang>()) {
            advance();
            auto e = parse_selector_term();
            if (!e)
                return std::nullopt;
            return arena.alloc(ast::node::UnaryExpr{sema::op::Un::Not, *e},
                               loc);
        }
        if (is<ls::tok::Minus>()) {
            advance();
            auto e = parse_selector_term();
            if (!e)
                return std::nullopt;
            return arena.alloc(ast::node::UnaryExpr{sema::op::Un::Neg, *e},
                               loc);
        }
        return parse_selector_term();
    }

    auto parse_mult_term()
        -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto left = parse_unary_term();
        if (!left)
            return std::nullopt;
        while (is<ls::tok::Star>() || is<ls::tok::Slash>()) {
            auto loc = cur_loc();
            auto op =
                is<ls::tok::Star>() ? sema::op::Bin::Mul : sema::op::Bin::Div;
            advance();
            auto right = parse_unary_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(ast::node::BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_add_term()
        -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto left = parse_mult_term();
        if (!left)
            return std::nullopt;
        while (is<ls::tok::Plus>() || is<ls::tok::Minus>()) {
            auto loc = cur_loc();
            auto op =
                is<ls::tok::Plus>() ? sema::op::Bin::Add : sema::op::Bin::Sub;
            advance();
            auto right = parse_mult_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(ast::node::BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_rel_term()
        -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto left = parse_add_term();
        if (!left)
            return std::nullopt;
        while (is<ls::tok::Lt>() || is<ls::tok::LtEq>() || is<ls::tok::Gt>() ||
               is<ls::tok::GtEq>()) {
            auto loc = cur_loc();
            auto op = is<ls::tok::Lt>()     ? sema::op::Bin::Lt
                      : is<ls::tok::LtEq>() ? sema::op::Bin::LtEq
                      : is<ls::tok::Gt>()   ? sema::op::Bin::Gt
                                            : sema::op::Bin::GtEq;
            advance();
            auto right = parse_add_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(ast::node::BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_eq_term() -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto left = parse_rel_term();
        if (!left)
            return std::nullopt;
        while (is<ls::tok::EqEq>() || is<ls::tok::BangEq>()) {
            auto loc = cur_loc();
            auto op =
                is<ls::tok::EqEq>() ? sema::op::Bin::Eq : sema::op::Bin::Neq;
            advance();
            auto right = parse_rel_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(ast::node::BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_and_term()
        -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto left = parse_eq_term();
        if (!left)
            return std::nullopt;
        while (is<ls::tok::AndAnd>()) {
            auto loc = cur_loc();
            advance();
            auto right = parse_eq_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(
                ast::node::BinaryExpr{sema::op::Bin::And, *left, *right}, loc);
        }
        return left;
    }

    auto parse_expr() -> std::optional<ast::node::Id<ast::node::tag::Expr>> {
        auto left = parse_and_term();
        if (!left)
            return std::nullopt;
        while (is<ls::tok::OrOr>()) {
            auto loc = cur_loc();
            advance();
            auto right = parse_and_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(
                ast::node::BinaryExpr{sema::op::Bin::Or, *left, *right}, loc);
        }
        return left;
    }

    auto parse_lvalue() -> std::optional<ast::node::Id<ast::node::tag::LVal>> {
        auto loc = cur_loc();
        auto name = take<ls::tok::Ident>("identifier");
        if (!name)
            return std::nullopt;
        auto base = ast::node::Id<ast::node::tag::LVal>{
            arena.alloc(ast::node::VarExpr{name->name}, loc)};
        while (is<ls::tok::Dot>()) {
            auto dloc = cur_loc();
            advance();
            auto f = take<ls::tok::Ident>("field name");
            if (!f)
                return std::nullopt;
            base = arena.alloc(
                ast::node::FieldExpr{ast::node::Id<ast::node::tag::Expr>{base},
                                     f->name},
                dloc);
        }
        return base;
    }

    auto parse_block()
        -> std::optional<std::vector<ast::node::Id<ast::node::tag::Stmt>>> {
        if (!expect<ls::tok::LBrace>("{"))
            return std::nullopt;
        auto stmts = std::vector<ast::node::Id<ast::node::tag::Stmt>>{};
        while (!is<ls::tok::RBrace>() && !is<ls::tok::Eof>()) {
            auto s = parse_stmt();
            if (!s)
                return std::nullopt;
            stmts.push_back(*s);
        }
        if (!expect<ls::tok::RBrace>("}"))
            return std::nullopt;
        return stmts;
    }

    auto parse_assign_stmt()
        -> std::optional<ast::node::Id<ast::node::AssignStmt>> {
        auto loc = cur_loc();
        auto lhs = parse_lvalue();
        if (!lhs)
            return std::nullopt;
        if (!expect<ls::tok::Eq>("="))
            return std::nullopt;
        auto rhs = parse_expr();
        if (!rhs)
            return std::nullopt;
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::AssignStmt{*lhs, *rhs}, loc);
    }

    auto parse_print_stmt()
        -> std::optional<ast::node::Id<ast::node::PrintStmt>> {
        auto loc = cur_loc();
        advance(); // PRINTF
        if (!expect<ls::tok::LParen>("("))
            return std::nullopt;
        auto fmt = take<ls::tok::StrLit>("format string");
        if (!fmt)
            return std::nullopt;
        auto args = std::vector<ast::node::Id<ast::node::tag::Expr>>{};
        while (is<ls::tok::Comma>()) {
            advance();
            auto arg = parse_expr();
            if (!arg)
                return std::nullopt;
            args.push_back(*arg);
        }
        if (!expect<ls::tok::RParen>(")"))
            return std::nullopt;
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::PrintStmt{fmt->text, std::move(args)},
                           loc);
    }

    auto parse_read_stmt()
        -> std::optional<ast::node::Id<ast::node::ReadStmt>> {
        auto loc = cur_loc();
        advance(); // SCAN
        auto lval = parse_lvalue();
        if (!lval)
            return std::nullopt;
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::ReadStmt{*lval}, loc);
    }

    auto parse_delete_stmt()
        -> std::optional<ast::node::Id<ast::node::DeleteStmt>> {
        auto loc = cur_loc();
        advance(); // DELETE
        auto e = parse_expr();
        if (!e)
            return std::nullopt;
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::DeleteStmt{*e}, loc);
    }

    auto parse_cond_stmt()
        -> std::optional<ast::node::Id<ast::node::CondStmt>> {
        auto loc = cur_loc();
        advance(); // IF
        if (!expect<ls::tok::LParen>("("))
            return std::nullopt;
        auto cond = parse_expr();
        if (!cond)
            return std::nullopt;
        if (!expect<ls::tok::RParen>(")"))
            return std::nullopt;
        auto then_b = parse_block();
        if (!then_b)
            return std::nullopt;
        auto else_b =
            std::optional<std::vector<ast::node::Id<ast::node::tag::Stmt>>>{};
        if (is<ls::tok::KwElse>()) {
            advance();
            auto eb = parse_block();
            if (!eb)
                return std::nullopt;
            else_b = std::move(*eb);
        }
        return arena.alloc(
            ast::node::CondStmt{*cond, std::move(*then_b), std::move(else_b)},
            loc);
    }

    auto parse_loop_stmt()
        -> std::optional<ast::node::Id<ast::node::LoopStmt>> {
        auto loc = cur_loc();
        advance(); // FOR
        if (!expect<ls::tok::LParen>("("))
            return std::nullopt;
        auto cond = parse_expr();
        if (!cond)
            return std::nullopt;
        if (!expect<ls::tok::RParen>(")"))
            return std::nullopt;
        auto body = parse_block();
        if (!body)
            return std::nullopt;
        return arena.alloc(ast::node::LoopStmt{*cond, std::move(*body)}, loc);
    }

    auto parse_return_stmt()
        -> std::optional<ast::node::Id<ast::node::ReturnStmt>> {
        auto loc = cur_loc();
        advance(); // RETURN
        auto expr = std::optional<ast::node::Id<ast::node::tag::Expr>>{};
        if (!is<ls::tok::Semi>()) {
            auto e = parse_expr();
            if (!e)
                return std::nullopt;
            expr = *e;
        }
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::ReturnStmt{expr}, loc);
    }

    auto parse_invoc_stmt()
        -> std::optional<ast::node::Id<ast::node::InvocStmt>> {
        auto loc = cur_loc();
        auto invoc = parse_invoc_expr();
        if (!invoc)
            return std::nullopt;
        if (!expect<ls::tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ast::node::InvocStmt{*invoc}, loc);
    }

    auto parse_stmt() -> std::optional<ast::node::Id<ast::node::tag::Stmt>> {
        if (is<ls::tok::KwIf>())
            return as_stmt(parse_cond_stmt());
        if (is<ls::tok::KwFor>())
            return as_stmt(parse_loop_stmt());
        if (is<ls::tok::KwReturn>())
            return as_stmt(parse_return_stmt());
        if (is<ls::tok::KwPrintf>())
            return as_stmt(parse_print_stmt());
        if (is<ls::tok::KwScan>())
            return as_stmt(parse_read_stmt());
        if (is<ls::tok::KwDelete>())
            return as_stmt(parse_delete_stmt());
        if (is<ls::tok::Ident>())
            return is_ahead<ls::tok::LParen>(1) ? as_stmt(parse_invoc_stmt())
                                                : as_stmt(parse_assign_stmt());
        errs.push_back(Diag{cur_loc(), Phase::Parsing,
                            std::format("unexpected token in statement: {}",
                                        ls::fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto parse_func_decl() -> std::optional<ast::node::Id<ast::node::FuncDef>> {
        auto loc = cur_loc();
        advance(); // FUNC
        auto name = take<ls::tok::Ident>("function name");
        if (!name)
            return std::nullopt;
        if (!expect<ls::tok::LParen>("("))
            return std::nullopt;
        auto params = std::vector<ast::node::Id<ast::node::FieldDecl>>{};
        if (!is<ls::tok::RParen>()) {
            auto p = parse_field_decl();
            if (!p)
                return std::nullopt;
            params.push_back(*p);
            while (is<ls::tok::Comma>()) {
                advance();
                p = parse_field_decl();
                if (!p)
                    return std::nullopt;
                params.push_back(*p);
            }
        }
        if (!expect<ls::tok::RParen>(")"))
            return std::nullopt;
        auto ret_type = std::optional<ast::node::Type>{};
        if (is_type_start()) {
            ret_type = parse_type();
            if (!ret_type)
                return std::nullopt;
        }
        if (!expect<ls::tok::LBrace>("{"))
            return std::nullopt;
        auto local_vars = std::vector<ast::node::Id<ast::node::VarDecl>>{};
        while (is<ls::tok::KwVar>()) {
            auto vd = parse_var_decl();
            if (!vd)
                return std::nullopt;
            local_vars.push_back(*vd);
        }
        auto body = std::vector<ast::node::Id<ast::node::tag::Stmt>>{};
        while (!is<ls::tok::RBrace>() && !is<ls::tok::Eof>()) {
            auto s = parse_stmt();
            if (!s)
                return std::nullopt;
            body.push_back(*s);
        }
        if (!expect<ls::tok::RBrace>("}"))
            return std::nullopt;
        return arena.alloc(ast::node::FuncDef{name->name, std::move(params),
                                              ret_type, std::move(local_vars),
                                              std::move(body)},
                           loc);
    }

    auto parse_program() -> std::optional<ast::node::Id<ast::node::Program>> {
        auto loc = cur_loc();
        auto prog = ast::node::Program{};
        while (is<ls::tok::KwType>()) {
            auto td = parse_type_decl();
            if (!td)
                return std::nullopt;
            prog.type_defs.push_back(*td);
        }
        while (is<ls::tok::KwVar>()) {
            auto vd = parse_var_decl();
            if (!vd)
                return std::nullopt;
            prog.var_decls.push_back(*vd);
        }
        while (is<ls::tok::KwFunc>()) {
            auto fd = parse_func_decl();
            if (!fd)
                return std::nullopt;
            prog.func_defs.push_back(*fd);
        }
        if (!is<ls::tok::Eof>()) {
            errs.push_back(Diag{
                cur_loc(), Phase::Parsing,
                std::format("unexpected token: {}", ls::fmt_lexeme(peek()))});
            return std::nullopt;
        }
        return arena.alloc(std::move(prog), loc);
    }
};

} // namespace detail

[[nodiscard]] inline auto parse(Compiler<Phase::Lexing> &&prev)
    -> std::expected<Compiler<Phase::Parsing>, Diags> {
    auto arena = ast::NodeArena{};
    auto errs = Diags{};
    auto p = detail::Parser{prev.lexemes, arena, errs};
    auto root = p.parse_program();

    if (!errs.empty())
        return std::unexpected{std::move(errs)};
    return Compiler<Phase::Parsing>{std::move(prev), std::move(arena), *root};
}

} // namespace golite
