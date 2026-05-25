#pragma once
#include <string_view>
#include <utility>

namespace golite {

enum class Phase {
    Lexing,
    Parsing,
    Sema,
    IRLower,
    ToSSA,
    CodeGen,
};

constexpr auto phase_name(Phase p) -> std::string_view {
    switch (p) {
    case Phase::Lexing:
        return "lexing";
    case Phase::Parsing:
        return "parsing";
    case Phase::Sema:
        return "sema";
    case Phase::IRLower:
        return "ir-lower";
    case Phase::ToSSA:
        return "to-ssa";
    case Phase::CodeGen:
        return "codegen";
    }
    std::unreachable();
}

} // namespace golite
