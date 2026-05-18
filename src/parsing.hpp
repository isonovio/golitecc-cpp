#pragma once
#include "ast_arena.hpp"
#include "ast_node.hpp"
#include "ast_op.hpp"
#include "compiler.hpp"
#include "compiler_diag.hpp"
#include "compiler_phase.hpp"
#include "lexeme.hpp"
#include "lexeme_stream.hpp"
#include "lexing.hpp"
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
    NodeArena arena;
    NodeId<Program> program_root; // specific type: always a Program node

    Compiler(Compiler<Phase::Lexing> &&base, NodeArena arena_,
             NodeId<Program> root)
        : Compiler<Phase::Lexing>{std::move(base)}, arena{std::move(arena_)},
          program_root{root} {}
};

// ── parser implementation
// ─────────────────────────────────────────────────────

namespace detail {

struct Parser {
    const LexemeStream &stream;
    NodeArena &arena;
    Diags &errs;
    std::size_t pos = 0;

    auto peek() const -> const Lexeme & { return stream.lexemes[pos]; }
    auto cur_loc() const -> SourceLoc { return stream.locs[pos]; }

    auto advance() -> const Lexeme & {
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
        errs.push_back(
            Diag{cur_loc(), Phase::Parsing,
                 std::format("expected {}, got {}", desc, fmt_lexeme(peek()))});
        return false;
    }

    template <typename T> auto take(std::string_view desc) -> std::optional<T> {
        if (is<T>())
            return std::get<T>(advance());
        errs.push_back(
            Diag{cur_loc(), Phase::Parsing,
                 std::format("expected {}, got {}", desc, fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto is_type_start() const -> bool {
        return is<tok::KwInt>() || is<tok::KwBool>() || is<tok::Star>();
    }

    // Widen optional<NodeId<Specific>> to optional<NodeId<StmtTag>>
    template <typename Specific>
    static auto as_stmt(std::optional<NodeId<Specific>> opt)
        -> std::optional<NodeId<StmtTag>> {
        if (!opt)
            return std::nullopt;
        return *opt; // NodeId<Specific> → NodeId<StmtTag> via converting ctor
    }

    // ── grammar rules
    // ──────────────────────────────────────────────────────────

    auto parse_type() -> std::optional<TypeNode> {
        if (is<tok::KwInt>()) {
            advance();
            return TypeNode{IntTy{}};
        }
        if (is<tok::KwBool>()) {
            advance();
            return TypeNode{BoolTy{}};
        }
        if (is<tok::Star>()) {
            advance();
            auto name = take<tok::Ident>("struct name");
            if (!name)
                return std::nullopt;
            return TypeNode{StructPtrTy{name->name}};
        }
        errs.push_back(
            Diag{cur_loc(), Phase::Parsing,
                 std::format("expected type, got {}", fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto parse_field_decl() -> std::optional<NodeId<FieldDecl>> {
        auto loc = cur_loc();
        auto name = take<tok::Ident>("field name");
        if (!name)
            return std::nullopt;
        auto type = parse_type();
        if (!type)
            return std::nullopt;
        return arena.alloc(FieldDecl{name->name, *type}, loc);
    }

    auto parse_type_decl() -> std::optional<NodeId<TypeDef>> {
        auto loc = cur_loc();
        advance(); // TYPE
        auto name = take<tok::Ident>("type name");
        if (!name)
            return std::nullopt;
        if (!expect<tok::KwStruct>("struct"))
            return std::nullopt;
        if (!expect<tok::LBrace>("{"))
            return std::nullopt;
        auto fields = std::vector<NodeId<FieldDecl>>{};
        do {
            auto fd = parse_field_decl();
            if (!fd)
                return std::nullopt;
            fields.push_back(*fd);
            if (!expect<tok::Semi>(";"))
                return std::nullopt;
        } while (!is<tok::RBrace>() && !is<tok::Eof>());
        if (!expect<tok::RBrace>("}"))
            return std::nullopt;
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(TypeDef{name->name, std::move(fields)}, loc);
    }

    auto parse_var_decl() -> std::optional<NodeId<VarDecl>> {
        auto loc = cur_loc();
        advance(); // VAR
        auto names = std::vector<std::string_view>{};
        auto first = take<tok::Ident>("variable name");
        if (!first)
            return std::nullopt;
        names.push_back(first->name);
        while (is<tok::Comma>()) {
            advance();
            auto n = take<tok::Ident>("variable name");
            if (!n)
                return std::nullopt;
            names.push_back(n->name);
        }
        auto type = parse_type();
        if (!type)
            return std::nullopt;
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(VarDecl{std::move(names), *type}, loc);
    }

    auto parse_invoc_expr() -> std::optional<NodeId<InvocExpr>> {
        auto loc = cur_loc();
        auto name = std::get<tok::Ident>(advance()).name;
        if (!expect<tok::LParen>("("))
            return std::nullopt;
        auto args = std::vector<NodeId<ExprTag>>{};
        if (!is<tok::RParen>()) {
            auto arg = parse_expr();
            if (!arg)
                return std::nullopt;
            args.push_back(*arg);
            while (is<tok::Comma>()) {
                advance();
                arg = parse_expr();
                if (!arg)
                    return std::nullopt;
                args.push_back(*arg);
            }
        }
        if (!expect<tok::RParen>(")"))
            return std::nullopt;
        return arena.alloc(InvocExpr{name, std::move(args)}, loc);
    }

    auto parse_factor() -> std::optional<NodeId<ExprTag>> {
        auto loc = cur_loc();
        if (is<tok::LParen>()) {
            advance();
            auto e = parse_expr();
            if (!e)
                return std::nullopt;
            if (!expect<tok::RParen>(")"))
                return std::nullopt;
            return e;
        }
        if (is<tok::Ident>()) {
            if (is_ahead<tok::LParen>(1)) {
                auto inv = parse_invoc_expr();
                if (!inv)
                    return std::nullopt;
                return *inv; // NodeId<InvocExpr> → NodeId<ExprTag>
            }
            return arena.alloc(VarExpr{std::get<tok::Ident>(advance()).name},
                               loc);
        }
        if (is<tok::KwNew>()) {
            advance();
            auto name = take<tok::Ident>("struct name");
            if (!name)
                return std::nullopt;
            return arena.alloc(NewExpr{name->name}, loc);
        }
        if (is<tok::IntLit>())
            return arena.alloc(IntLit{std::get<tok::IntLit>(advance()).value},
                               loc);
        if (is<tok::KwTrue>()) {
            advance();
            return arena.alloc(BoolLit{true}, loc);
        }
        if (is<tok::KwFalse>()) {
            advance();
            return arena.alloc(BoolLit{false}, loc);
        }
        if (is<tok::KwNil>()) {
            advance();
            return arena.alloc(NilLit{}, loc);
        }
        errs.push_back(Diag{
            loc, Phase::Parsing,
            std::format("expected expression, got {}", fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto parse_selector_term() -> std::optional<NodeId<ExprTag>> {
        auto e = parse_factor();
        if (!e)
            return std::nullopt;
        while (is<tok::Dot>()) {
            auto loc = cur_loc();
            advance();
            auto f = take<tok::Ident>("field name");
            if (!f)
                return std::nullopt;
            // NodeId<FieldExpr> implicitly widens to NodeId<ExprTag> on
            // assignment
            e = arena.alloc(FieldExpr{*e, f->name}, loc);
        }
        return e;
    }

    auto parse_unary_term() -> std::optional<NodeId<ExprTag>> {
        auto loc = cur_loc();
        if (is<tok::Bang>()) {
            advance();
            auto e = parse_selector_term();
            if (!e)
                return std::nullopt;
            return arena.alloc(UnaryExpr{UnOp::Not, *e}, loc);
        }
        if (is<tok::Minus>()) {
            advance();
            auto e = parse_selector_term();
            if (!e)
                return std::nullopt;
            return arena.alloc(UnaryExpr{UnOp::Neg, *e}, loc);
        }
        return parse_selector_term();
    }

    auto parse_mult_term() -> std::optional<NodeId<ExprTag>> {
        auto left = parse_unary_term();
        if (!left)
            return std::nullopt;
        while (is<tok::Star>() || is<tok::Slash>()) {
            auto loc = cur_loc();
            auto op = is<tok::Star>() ? BinOp::Mul : BinOp::Div;
            advance();
            auto right = parse_unary_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_add_term() -> std::optional<NodeId<ExprTag>> {
        auto left = parse_mult_term();
        if (!left)
            return std::nullopt;
        while (is<tok::Plus>() || is<tok::Minus>()) {
            auto loc = cur_loc();
            auto op = is<tok::Plus>() ? BinOp::Add : BinOp::Sub;
            advance();
            auto right = parse_mult_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_rel_term() -> std::optional<NodeId<ExprTag>> {
        auto left = parse_add_term();
        if (!left)
            return std::nullopt;
        while (is<tok::Lt>() || is<tok::LtEq>() || is<tok::Gt>() ||
               is<tok::GtEq>()) {
            auto loc = cur_loc();
            auto op = is<tok::Lt>()     ? BinOp::Lt
                      : is<tok::LtEq>() ? BinOp::LtEq
                      : is<tok::Gt>()   ? BinOp::Gt
                                        : BinOp::GtEq;
            advance();
            auto right = parse_add_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_eq_term() -> std::optional<NodeId<ExprTag>> {
        auto left = parse_rel_term();
        if (!left)
            return std::nullopt;
        while (is<tok::EqEq>() || is<tok::BangEq>()) {
            auto loc = cur_loc();
            auto op = is<tok::EqEq>() ? BinOp::Eq : BinOp::Neq;
            advance();
            auto right = parse_rel_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(BinaryExpr{op, *left, *right}, loc);
        }
        return left;
    }

    auto parse_and_term() -> std::optional<NodeId<ExprTag>> {
        auto left = parse_eq_term();
        if (!left)
            return std::nullopt;
        while (is<tok::AndAnd>()) {
            auto loc = cur_loc();
            advance();
            auto right = parse_eq_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(BinaryExpr{BinOp::And, *left, *right}, loc);
        }
        return left;
    }

    auto parse_expr() -> std::optional<NodeId<ExprTag>> {
        auto left = parse_and_term();
        if (!left)
            return std::nullopt;
        while (is<tok::OrOr>()) {
            auto loc = cur_loc();
            advance();
            auto right = parse_and_term();
            if (!right)
                return std::nullopt;
            left = arena.alloc(BinaryExpr{BinOp::Or, *left, *right}, loc);
        }
        return left;
    }

    // lvalue: ID (DOT ID)* — returns LValueTag (VarExpr or chain of FieldExprs)
    auto parse_lvalue() -> std::optional<NodeId<LValueTag>> {
        auto loc = cur_loc();
        auto name = take<tok::Ident>("identifier");
        if (!name)
            return std::nullopt;
        auto base = NodeId<LValueTag>{arena.alloc(VarExpr{name->name}, loc)};
        while (is<tok::Dot>()) {
            auto dloc = cur_loc();
            advance();
            auto f = take<tok::Ident>("field name");
            if (!f)
                return std::nullopt;
            base = arena.alloc(FieldExpr{NodeId<ExprTag>{base}, f->name}, dloc);
        }
        return base;
    }

    auto parse_block() -> std::optional<std::vector<NodeId<StmtTag>>> {
        if (!expect<tok::LBrace>("{"))
            return std::nullopt;
        auto stmts = std::vector<NodeId<StmtTag>>{};
        while (!is<tok::RBrace>() && !is<tok::Eof>()) {
            auto s = parse_stmt();
            if (!s)
                return std::nullopt;
            stmts.push_back(*s);
        }
        if (!expect<tok::RBrace>("}"))
            return std::nullopt;
        return stmts;
    }

    auto parse_assign_stmt() -> std::optional<NodeId<AssignStmt>> {
        auto loc = cur_loc();
        auto lhs = parse_lvalue();
        if (!lhs)
            return std::nullopt;
        if (!expect<tok::Eq>("="))
            return std::nullopt;
        auto rhs = parse_expr();
        if (!rhs)
            return std::nullopt;
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(AssignStmt{*lhs, *rhs}, loc);
    }

    auto parse_print_stmt() -> std::optional<NodeId<PrintStmt>> {
        auto loc = cur_loc();
        advance(); // PRINTF
        if (!expect<tok::LParen>("("))
            return std::nullopt;
        auto fmt = take<tok::StrLit>("format string");
        if (!fmt)
            return std::nullopt;
        auto args = std::vector<NodeId<ExprTag>>{};
        while (is<tok::Comma>()) {
            advance();
            auto arg = parse_expr();
            if (!arg)
                return std::nullopt;
            args.push_back(*arg);
        }
        if (!expect<tok::RParen>(")"))
            return std::nullopt;
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(PrintStmt{fmt->text, std::move(args)}, loc);
    }

    auto parse_read_stmt() -> std::optional<NodeId<ReadStmt>> {
        auto loc = cur_loc();
        advance(); // SCAN
        auto lval = parse_lvalue();
        if (!lval)
            return std::nullopt;
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ReadStmt{*lval}, loc);
    }

    auto parse_delete_stmt() -> std::optional<NodeId<DeleteStmt>> {
        auto loc = cur_loc();
        advance(); // DELETE
        auto e = parse_expr();
        if (!e)
            return std::nullopt;
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(DeleteStmt{*e}, loc);
    }

    auto parse_cond_stmt() -> std::optional<NodeId<CondStmt>> {
        auto loc = cur_loc();
        advance(); // IF
        if (!expect<tok::LParen>("("))
            return std::nullopt;
        auto cond = parse_expr();
        if (!cond)
            return std::nullopt;
        if (!expect<tok::RParen>(")"))
            return std::nullopt;
        auto then_b = parse_block();
        if (!then_b)
            return std::nullopt;
        auto else_b = std::optional<std::vector<NodeId<StmtTag>>>{};
        if (is<tok::KwElse>()) {
            advance();
            auto eb = parse_block();
            if (!eb)
                return std::nullopt;
            else_b = std::move(*eb);
        }
        return arena.alloc(
            CondStmt{*cond, std::move(*then_b), std::move(else_b)}, loc);
    }

    auto parse_loop_stmt() -> std::optional<NodeId<LoopStmt>> {
        auto loc = cur_loc();
        advance(); // FOR
        if (!expect<tok::LParen>("("))
            return std::nullopt;
        auto cond = parse_expr();
        if (!cond)
            return std::nullopt;
        if (!expect<tok::RParen>(")"))
            return std::nullopt;
        auto body = parse_block();
        if (!body)
            return std::nullopt;
        return arena.alloc(LoopStmt{*cond, std::move(*body)}, loc);
    }

    auto parse_return_stmt() -> std::optional<NodeId<ReturnStmt>> {
        auto loc = cur_loc();
        advance(); // RETURN
        auto expr = std::optional<NodeId<ExprTag>>{};
        if (!is<tok::Semi>()) {
            auto e = parse_expr();
            if (!e)
                return std::nullopt;
            expr = *e;
        }
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(ReturnStmt{expr}, loc);
    }

    auto parse_invoc_stmt() -> std::optional<NodeId<InvocStmt>> {
        auto loc = cur_loc();
        auto invoc = parse_invoc_expr();
        if (!invoc)
            return std::nullopt;
        if (!expect<tok::Semi>(";"))
            return std::nullopt;
        return arena.alloc(InvocStmt{*invoc}, loc);
    }

    auto parse_stmt() -> std::optional<NodeId<StmtTag>> {
        if (is<tok::KwIf>())
            return as_stmt(parse_cond_stmt());
        if (is<tok::KwFor>())
            return as_stmt(parse_loop_stmt());
        if (is<tok::KwReturn>())
            return as_stmt(parse_return_stmt());
        if (is<tok::KwPrintf>())
            return as_stmt(parse_print_stmt());
        if (is<tok::KwScan>())
            return as_stmt(parse_read_stmt());
        if (is<tok::KwDelete>())
            return as_stmt(parse_delete_stmt());
        if (is<tok::Ident>())
            return is_ahead<tok::LParen>(1) ? as_stmt(parse_invoc_stmt())
                                            : as_stmt(parse_assign_stmt());
        errs.push_back(Diag{cur_loc(), Phase::Parsing,
                            std::format("unexpected token in statement: {}",
                                        fmt_lexeme(peek()))});
        return std::nullopt;
    }

    auto parse_func_decl() -> std::optional<NodeId<FuncDef>> {
        auto loc = cur_loc();
        advance(); // FUNC
        auto name = take<tok::Ident>("function name");
        if (!name)
            return std::nullopt;
        if (!expect<tok::LParen>("("))
            return std::nullopt;
        auto params = std::vector<NodeId<FieldDecl>>{};
        if (!is<tok::RParen>()) {
            auto p = parse_field_decl();
            if (!p)
                return std::nullopt;
            params.push_back(*p);
            while (is<tok::Comma>()) {
                advance();
                p = parse_field_decl();
                if (!p)
                    return std::nullopt;
                params.push_back(*p);
            }
        }
        if (!expect<tok::RParen>(")"))
            return std::nullopt;
        auto ret_type = std::optional<TypeNode>{};
        if (is_type_start()) {
            ret_type = parse_type();
            if (!ret_type)
                return std::nullopt;
        }
        if (!expect<tok::LBrace>("{"))
            return std::nullopt;
        auto local_vars = std::vector<NodeId<VarDecl>>{};
        while (is<tok::KwVar>()) {
            auto vd = parse_var_decl();
            if (!vd)
                return std::nullopt;
            local_vars.push_back(*vd);
        }
        auto body = std::vector<NodeId<StmtTag>>{};
        while (!is<tok::RBrace>() && !is<tok::Eof>()) {
            auto s = parse_stmt();
            if (!s)
                return std::nullopt;
            body.push_back(*s);
        }
        if (!expect<tok::RBrace>("}"))
            return std::nullopt;
        return arena.alloc(FuncDef{name->name, std::move(params), ret_type,
                                   std::move(local_vars), std::move(body)},
                           loc);
    }

    auto parse_program() -> std::optional<NodeId<Program>> {
        auto loc = cur_loc();
        auto prog = Program{};
        while (is<tok::KwType>()) {
            auto td = parse_type_decl();
            if (!td)
                return std::nullopt;
            prog.type_defs.push_back(*td);
        }
        while (is<tok::KwVar>()) {
            auto vd = parse_var_decl();
            if (!vd)
                return std::nullopt;
            prog.var_decls.push_back(*vd);
        }
        while (is<tok::KwFunc>()) {
            auto fd = parse_func_decl();
            if (!fd)
                return std::nullopt;
            prog.func_defs.push_back(*fd);
        }
        if (!is<tok::Eof>()) {
            errs.push_back(
                Diag{cur_loc(), Phase::Parsing,
                     std::format("unexpected token: {}", fmt_lexeme(peek()))});
            return std::nullopt;
        }
        return arena.alloc(std::move(prog), loc);
    }
};

} // namespace detail

[[nodiscard]] inline auto parse(Compiler<Phase::Lexing> &&prev)
    -> std::expected<Compiler<Phase::Parsing>, Diags> {
    auto arena = NodeArena{};
    auto errs = Diags{};
    auto p = detail::Parser{prev.lexemes, arena, errs};
    auto root = p.parse_program();

    if (!errs.empty())
        return std::unexpected{std::move(errs)};
    return Compiler<Phase::Parsing>{std::move(prev), std::move(arena), *root};
}

} // namespace golite
