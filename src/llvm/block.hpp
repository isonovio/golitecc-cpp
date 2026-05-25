#pragma once
#include "instr.hpp"
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace golite::llvm {

struct Block {
    std::size_t id;
    std::vector<instr::Instr> instrs;
    std::optional<instr::Instr> terminator;
    std::vector<std::size_t> preds; // predecessor block ids
    std::vector<std::size_t> succs; // successor block ids

    explicit Block(std::size_t id) : id{id} {}

    auto add(instr::Instr i) -> void { instrs.push_back(std::move(i)); }

    auto set_terminator(instr::Instr i) -> void { terminator = std::move(i); }

    // link this to a succ
    auto add_edge(Block &succ) -> void {
        succs.push_back(succ.id);
        succ.preds.push_back(id);
    }

    auto label() const -> std::string { return std::format("L{}", id); }
    auto label_ref() const -> std::string { return std::format("%L{}", id); }

    auto fmt() const -> std::string {
        auto s = std::format("  {}:\n", label());
        for (const auto &i : instrs)
            s += std::format("    {}\n", instr::fmt_instr(i));
        if (!terminator)
            s += "    ; MISSING TERMINATOR\n";
        else
            s += std::format("    {}\n", instr::fmt_instr(*terminator));
        return s;
    }
};

} // namespace golite::llvm
