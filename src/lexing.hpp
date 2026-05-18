#pragma once
#include "compiler.hpp"
#include "compiler_diag.hpp"
#include "compiler_phase.hpp"
#include "lexeme.hpp"
#include "lexeme_stream.hpp"
#include "source_loc.hpp"
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace golite {

template <> struct Compiler<Phase::Lexing> {
    LexemeStream lexemes;
};

[[nodiscard]] inline auto lex(const std::filesystem::path &path)
    -> std::expected<Compiler<Phase::Lexing>, Diags> {
    auto file = std::ifstream{path};
    if (!file.is_open()) {
        return std::unexpected{
            Diags{Diag{SourceLoc{}, Phase::Lexing,
                       std::format("cannot open file: {}", path.string())}}};
    }

    auto source = std::make_unique<std::string>(
        std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{});

    auto stream = LexemeStream{std::move(source)};
    auto errs = Diags{};

    const auto &src = *stream.source;
    const auto len = src.size();
    auto pos = std::size_t{0};
    auto line = std::size_t{1};
    auto col = std::size_t{1};

    auto advance = [&]() -> char {
        auto c = src[pos++];
        if (c == '\n') {
            ++line;
            col = 1;
        } else {
            ++col;
        }
        return c;
    };

    // returns src[pos + offset], or '\0' past end
    auto peek = [&](std::size_t offset = 0) -> char {
        return pos + offset < len ? src[pos + offset] : '\0';
    };

    static const auto keywords = std::unordered_map<std::string_view, Lexeme>{
        {"type", tok::KwType{}}, {"int", tok::KwInt{}},
        {"bool", tok::KwBool{}}, {"struct", tok::KwStruct{}},
        {"var", tok::KwVar{}},   {"func", tok::KwFunc{}},
        {"true", tok::KwTrue{}}, {"false", tok::KwFalse{}},
        {"nil", tok::KwNil{}},   {"return", tok::KwReturn{}},
        {"new", tok::KwNew{}},   {"delete", tok::KwDelete{}},
        {"scan", tok::KwScan{}}, {"printf", tok::KwPrintf{}},
        {"if", tok::KwIf{}},     {"else", tok::KwElse{}},
        {"for", tok::KwFor{}},
    };

    while (pos < len) {
        auto c = src[pos];

        // skip whitespace
        if (std::isspace(static_cast<unsigned char>(c))) {
            advance();
            continue;
        }

        // skip line comments
        if (c == '/' && peek(1) == '/') {
            while (pos < len && src[pos] != '\n')
                advance();
            continue;
        }

        auto tok_loc = SourceLoc{line, col};

        // identifier or keyword  [a-zA-Z][a-zA-Z0-9]*
        if (std::isalpha(static_cast<unsigned char>(c))) {
            auto start = pos;
            while (pos < len &&
                   std::isalnum(static_cast<unsigned char>(src[pos])))
                advance();
            auto text = std::string_view{src.data() + start, pos - start};
            if (auto it = keywords.find(text); it != keywords.end())
                stream.push(it->second, tok_loc);
            else
                stream.push(tok::Ident{text}, tok_loc);
            continue;
        }

        // integer literal  [0-9]+
        if (std::isdigit(static_cast<unsigned char>(c))) {
            auto start = pos;
            while (pos < len &&
                   std::isdigit(static_cast<unsigned char>(src[pos])))
                advance();
            auto text = std::string_view{src.data() + start, pos - start};
            auto value = std::int64_t{0};
            auto res =
                std::from_chars(text.data(), text.data() + text.size(), value);
            if (res.ec == std::errc::result_out_of_range)
                errs.push_back(Diag{
                    tok_loc, Phase::Lexing,
                    std::format("integer literal out of range: {}", text)});
            else
                stream.push(tok::IntLit{value}, tok_loc);
            continue;
        }

        // string literal  "..."
        if (c == '"') {
            advance(); // consume opening "
            auto start = pos;
            while (pos < len && src[pos] != '"') {
                if (src[pos] == '\\' && pos + 1 < len)
                    advance(); // skip escape char
                advance();
            }
            auto text = std::string_view{src.data() + start, pos - start};
            if (pos < len) {
                advance();
                stream.push(tok::StrLit{text}, tok_loc);
            } else
                errs.push_back(Diag{tok_loc, Phase::Lexing,
                                    "unterminated string literal"});
            continue;
        }

        // two-character operators (or single-char fallthrough)
        if (c == '&') {
            if (peek(1) == '&') {
                advance();
                advance();
                stream.push(tok::AndAnd{}, tok_loc);
            } else {
                advance();
                errs.push_back(
                    Diag{tok_loc, Phase::Lexing, "unexpected character: '&'"});
            }
            continue;
        }
        if (c == '|') {
            if (peek(1) == '|') {
                advance();
                advance();
                stream.push(tok::OrOr{}, tok_loc);
            } else {
                advance();
                errs.push_back(
                    Diag{tok_loc, Phase::Lexing, "unexpected character: '|'"});
            }
            continue;
        }
        if (c == '=') {
            if (peek(1) == '=') {
                advance();
                advance();
                stream.push(tok::EqEq{}, tok_loc);
            } else {
                advance();
                stream.push(tok::Eq{}, tok_loc);
            }
            continue;
        }
        if (c == '!') {
            if (peek(1) == '=') {
                advance();
                advance();
                stream.push(tok::BangEq{}, tok_loc);
            } else {
                advance();
                stream.push(tok::Bang{}, tok_loc);
            }
            continue;
        }
        if (c == '<') {
            if (peek(1) == '=') {
                advance();
                advance();
                stream.push(tok::LtEq{}, tok_loc);
            } else {
                advance();
                stream.push(tok::Lt{}, tok_loc);
            }
            continue;
        }
        if (c == '>') {
            if (peek(1) == '=') {
                advance();
                advance();
                stream.push(tok::GtEq{}, tok_loc);
            } else {
                advance();
                stream.push(tok::Gt{}, tok_loc);
            }
            continue;
        }

        // single-character tokens
        advance();
        switch (c) {
        case '{':
            stream.push(tok::LBrace{}, tok_loc);
            break;
        case '}':
            stream.push(tok::RBrace{}, tok_loc);
            break;
        case '(':
            stream.push(tok::LParen{}, tok_loc);
            break;
        case ')':
            stream.push(tok::RParen{}, tok_loc);
            break;
        case '[':
            stream.push(tok::LBrack{}, tok_loc);
            break;
        case ']':
            stream.push(tok::RBrack{}, tok_loc);
            break;
        case ';':
            stream.push(tok::Semi{}, tok_loc);
            break;
        case ',':
            stream.push(tok::Comma{}, tok_loc);
            break;
        case '.':
            stream.push(tok::Dot{}, tok_loc);
            break;
        case '+':
            stream.push(tok::Plus{}, tok_loc);
            break;
        case '-':
            stream.push(tok::Minus{}, tok_loc);
            break;
        case '/':
            stream.push(tok::Slash{}, tok_loc);
            break;
        case '*':
            stream.push(tok::Star{}, tok_loc);
            break;
        default:
            errs.push_back(Diag{tok_loc, Phase::Lexing,
                                std::format("unexpected character: '{}'", c)});
        }
    }

    stream.push(tok::Eof{}, SourceLoc{line, col});

    if (!errs.empty())
        return std::unexpected{std::move(errs)};
    return Compiler<Phase::Lexing>{std::move(stream)};
}

} // namespace golite
