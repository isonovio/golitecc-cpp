#pragma once
#include <string_view>
#include <utility>

namespace golite {

enum class Target {
    StackLlvm, // stack-based LLVM IR (pre-SSA)
    SsaLlvm,   // register-based SSA LLVM IR
    Arm64,     // ARM64 assembly
};

constexpr auto target_name(Target t) -> std::string_view {
    switch (t) {
    case Target::StackLlvm:
        return "StackLlvm";
    case Target::SsaLlvm:
        return "SsaLlvm";
    case Target::Arm64:
        return "Arm64";
    }
    std::unreachable();
}

} // namespace golite
