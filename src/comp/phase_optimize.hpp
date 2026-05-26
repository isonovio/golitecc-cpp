#pragma once
#include "../llvm/module.hpp"
#include "../llvm/optimize.hpp"

namespace golite {

inline auto optimize_ir(llvm::Module &mod, int opt_level) -> void {
    if (opt_level >= 1)
        llvm::optimize(mod);
}

} // namespace golite
