#pragma once
#include <string_view>
#include <utility>

namespace golite {

// output target format.
enum class Target {
    StackLlvm // stack-based LLVM IR (pre-SSA)
};

constexpr auto target_name(Target t) -> std::string_view {
    switch (t) {
    case Target::StackLlvm:
        return "StackLlvm";
    }
    std::unreachable();
}

} // namespace golite
