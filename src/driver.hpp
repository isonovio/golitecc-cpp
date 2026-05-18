#pragma once
#include "compiler_diag.hpp"
#include "lexing.hpp"
#include "parsing.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <print>
#include <string_view>
#include <utility>

namespace golite {

struct Args {
    std::filesystem::path source_path;
    bool show_lexemes = false;
    bool show_ast = false;
};

inline auto parse_args(int argc, char *argv[]) -> Args {
    if (argc < 2) {
        std::println(stderr, "usage: golitecc [-L] <source.golite>");
        std::exit(1);
    }

    auto args = Args{};

    for (auto i = 1; i < argc; ++i) {
        auto sv = std::string_view{argv[i]};
        if (sv == "-L") {
            args.show_lexemes = true;
        } else if (sv == "-P") {
            args.show_ast = true;
        } else if (!sv.starts_with('-')) {
            if (!args.source_path.empty()) {
                std::println(stderr, "golitecc: unexpected argument: {}", sv);
                std::exit(1);
            }
            args.source_path = sv;
        } else {
            std::println(stderr, "golitecc: unknown flag: {}", sv);
            std::exit(1);
        }
    }

    if (args.source_path.empty()) {
        std::println(stderr, "golitecc: no source file specified");
        std::println(stderr, "usage: golitecc [-L] <source.golite>");
        std::exit(1);
    }

    return args;
}

inline auto run(const Args &args) -> void {
    auto lex_result = lex(args.source_path);
    if (!lex_result) {
        print_diags(lex_result.error());
        std::exit(1);
    }
    if (args.show_lexemes) {
        std::print("{}", lex_result->lexemes.fmt());
    }

    auto parse_result = parse(std::move(*lex_result));
    if (!parse_result) {
        print_diags(parse_result.error());
        std::exit(1);
    }
    if (args.show_ast) {
        std::print("{}", parse_result->arena.fmt(parse_result->program_root));
    }

    // TODO: sema(std::move(*parse_result))
}

} // namespace golite
