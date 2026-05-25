#pragma once
#include "../llvm/tossa.hpp"
#include "diag.hpp"
#include "phase_irlower.hpp"
#include "phase_lexing.hpp"
#include "phase_parsing.hpp"
#include "phase_sema.hpp"
#include "target.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <print>
#include <string_view>
#include <utility>

namespace golite {

struct Args {
    std::filesystem::path source_path;
    bool show_lexemes = false;
    bool show_ast = false;
    bool show_st = false;
    Target target = Target::SsaLlvm;
};

inline auto parse_args(int argc, char *argv[]) -> Args {
    if (argc < 2) {
        std::println(
            stderr,
            "usage: golitecc [-L] [-P] [-ST] [-T <target>] <source.golite>");
        std::exit(1);
    }

    auto args = Args{};

    for (auto i = 1; i < argc; ++i) {
        auto sv = std::string_view{argv[i]};
        if (sv == "-L") {
            args.show_lexemes = true;
        } else if (sv == "-P") {
            args.show_ast = true;
        } else if (sv == "-ST") {
            args.show_st = true;
        } else if (sv == "-T") {
            if (++i >= argc) {
                std::println(stderr, "golitecc: missing target after -T");
                std::exit(1);
            }
            auto t = std::string_view{argv[i]};
            if (t == "StackLlvm") {
                args.target = Target::StackLlvm;
            } else if (t == "SsaLlvm") {
                args.target = Target::SsaLlvm;
            } else {
                std::println(stderr, "golitecc: unknown target: {}", t);
                std::println(stderr, "  supported: StackLlvm, SsaLlvm");
                std::exit(1);
            }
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
        std::println(
            stderr,
            "usage: golitecc [-L] [-P] [-ST] [-T <target>] <source.golite>");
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
    if (args.show_lexemes)
        std::print("{}", lex_result->lexemes.fmt());

    auto parse_result = parse(std::move(*lex_result));
    if (!parse_result) {
        print_diags(parse_result.error());
        std::exit(1);
    }
    if (args.show_ast)
        std::print("{}", parse_result->arena.fmt(parse_result->program_root));

    auto sema_result = analyse(std::move(*parse_result));
    if (!sema_result) {
        print_diags(sema_result.error());
        std::exit(1);
    }
    if (args.show_st)
        std::print("{}", sema_result->global_table.fmt());

    auto ir =
        lower(std::move(*sema_result), args.source_path.filename().string());

    switch (args.target) {
    case Target::StackLlvm:
        break; // module already in stack form
    case Target::SsaLlvm:
        llvm::to_ssa(ir.module);
        break;
    }

    auto out_path = args.source_path.string() + ".ll";
    std::ofstream{out_path} << ir.module.fmt();
}

} // namespace golite
