#pragma once
#include "block.hpp"
#include "instr.hpp"
#include "type.hpp"
#include "value.hpp"
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace golite::llvm {

// ── external function ────────────────────────────────────

struct ExternFunc {
    std::string name;
    Type ret_ty;
    std::vector<Type> param_types;
    bool variadic;

    auto fmt_decl() const -> std::string {
        auto params = std::string{};
        for (std::size_t i = 0; i < param_types.size(); ++i) {
            if (i > 0)
                params += ", ";
            params += fmt_type(param_types[i]);
        }
        if (variadic)
            params += (params.empty() ? "..." : ", ...");
        return std::format("declare {} @{}({})", fmt_type(ret_ty), name,
                           params);
    }

    // instr::Call for calling this function
    auto make_call(std::vector<Value> args) const -> instr::Call {
        return instr::Call{name, ret_ty, param_types, variadic,
                           std::move(args)};
    }
};

// ── built-in extern functions ───────────────────────────────────────────────

inline ExternFunc extern_malloc() {
    return {"malloc", t_ptr_i8(), {t_i32}, false};
}
inline ExternFunc extern_free() {
    return {"free", t_void, {t_ptr_i8()}, false};
}
inline ExternFunc extern_printf() {
    return {"printf", t_i32, {t_ptr_i8()}, true};
}
inline ExternFunc extern_scanf() {
    return {"scanf", t_i32, {t_ptr_i8()}, true};
}

// ── internal function ────────────────────────────────────────

struct InternFunc {
    std::string_view name;
    Type ret_ty;
    std::vector<value::Register> params; // SSA parameter values
    std::unordered_map<std::string, value::LocalVar> local_vars;
    std::vector<Block> blocks;
    std::vector<std::size_t> rpo; // reverse post-order block ids for to_ssa
    std::size_t reg_cnt = 0;

    InternFunc(std::string_view name, Type ret_ty)
        : name{name}, ret_ty{ret_ty} {
        blocks.emplace_back(0); // entry block
    }

    // -- block
    auto new_block() -> std::size_t /* block id */ {
        auto id = blocks.size();
        blocks.emplace_back(id);
        return id;
    }
    auto entry() -> Block & { return blocks[0]; }
    auto block(std::size_t id) -> Block & { return blocks[id]; }

    // -- value
    auto new_register(Type ty) -> value::Register {
        return value::Register{std::format("r{}", ++reg_cnt), std::move(ty)};
    }
    auto add_param(std::string_view param_name, Type ty)
        -> std::pair<value::Register, value::LocalVar> {
        auto reg = value::Register{std::string{param_name}, ty};
        params.push_back(reg);
        auto local = value::LocalVar{std::string{param_name}, ptr_type(ty)};
        local_vars.emplace(local.name, local);
        return {reg, local};
    }
    auto add_local(std::string_view var_name, Type ty) -> value::LocalVar {
        auto local = value::LocalVar{std::string{var_name}, ptr_type(ty)};
        local_vars.emplace(local.name, local);
        return local;
    }
    auto get_local(std::string_view var_name) const
        -> std::optional<value::LocalVar> {
        auto it = local_vars.find(std::string{var_name});
        if (it == local_vars.end())
            return std::nullopt;
        return it->second;
    }

    // -- format
    auto fmt_sig() const -> std::string {
        auto ps = std::string{};
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (i > 0)
                ps += ", ";
            ps += typed_val(Value{params[i]});
        }
        return std::format("{} @{}({})", fmt_type(ret_ty), name, ps);
    }
    auto fmt() const -> std::string {
        auto s = std::format("define {} {{\n", fmt_sig());
        if (rpo.empty()) {
            for (const auto &b : blocks)
                s += b.fmt();
        } else {
            for (auto id : rpo)
                s += blocks[id].fmt();
        }
        s += "}";
        return s;
    }
};

} // namespace golite::llvm
