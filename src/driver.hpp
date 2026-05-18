#pragma once
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <print>
#include <string_view>

namespace golite {

struct Args {
    std::filesystem::path source_path;
    bool show_lexemes = false;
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
    // TODO: lex(args.source_path), then parse, sema, ...
    std::println("golitecc: compiling {}", args.source_path.string());
}

} // namespace golite
