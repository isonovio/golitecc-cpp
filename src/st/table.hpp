#pragma once
#include "../sema/phase.hpp"
#include "../sema/type.hpp"
#include "../util/indexed_map.hpp"
#include "entry.hpp"
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace golite::st {

// global symbol table, parameterised on the sema phase.
//
//  add_ methods
//      return nullopt when the name was already registered
//      Symbol phase: add_(id)        — name only; no types yet
//      Type phase:   add_(id, ...)   — name + fully resolved types
template <sema::Phase P> struct Table {
    util::indexed_map<std::string_view, entry::Var<P>> vars;
    util::indexed_map<std::string_view, entry::Struct<P>> structs;
    util::indexed_map<std::string_view, entry::Func<P>> funcs;

    // -- Var -----------------------------------------------------------------

    auto get_var(std::string_view id)
        -> std::optional<std::reference_wrapper<entry::Var<P>>> {
        return vars.get(id);
    }
    auto add_var(std::string_view id)
        -> std::optional<std::reference_wrapper<entry::Var<P>>>
        requires(P == sema::Phase::Symbol)
    {
        return vars.insert(id, entry::Var<P>::make(id));
    }
    auto add_var(std::string_view id, sema::Type ty)
        -> std::optional<std::reference_wrapper<entry::Var<P>>>
        requires(P == sema::Phase::Type)
    {
        return vars.insert(id,
                           entry::Var<sema::Phase::Type>{.id = id, .ty = ty});
    }

    // -- Struct --------------------------------------------------------------

    auto get_struct(std::string_view id)
        -> std::optional<std::reference_wrapper<entry::Struct<P>>> {
        return structs.get(id);
    }
    auto add_struct(std::string_view id)
        -> std::optional<std::reference_wrapper<entry::Struct<P>>>
        requires(P == sema::Phase::Symbol)
    {
        return structs.insert(id, entry::Struct<P>::make(id));
    }
    // Type phase:
    //  creates an empty entry; caller populates fields.
    auto add_struct(std::string_view id)
        -> std::optional<std::reference_wrapper<entry::Struct<P>>>
        requires(P == sema::Phase::Type)
    {
        return structs.insert(
            id, entry::Struct<sema::Phase::Type>{.id = id, .fields = {}});
    }

    // -- Func -----------------------------------------------------------------

    auto get_func(std::string_view id)
        -> std::optional<std::reference_wrapper<entry::Func<P>>> {
        return funcs.get(id);
    }
    auto add_func(std::string_view id)
        -> std::optional<std::reference_wrapper<entry::Func<P>>>
        requires(P == sema::Phase::Symbol)
    {
        return funcs.insert(id, entry::Func<P>::make(id));
    }
    // Type phase:
    //  creates an empty entry with the resolved return type
    //  caller populates params and locals.
    auto add_func(std::string_view id, sema::Type ret_ty)
        -> std::optional<std::reference_wrapper<entry::Func<P>>>
        requires(P == sema::Phase::Type)
    {
        return funcs.insert(
            id, entry::Func<sema::Phase::Type>{
                    .id = id, .params = {}, .ret_ty = ret_ty, .locals = {}});
    }

    // -- fmt ------------------------------------------------------------------

    auto fmt() const -> std::string {
        auto s = std::string{};

        if (!vars.empty()) {
            s += "=== Global Variables ===\n";
            for (const auto &[name, e] : vars)
                s += e.fmt() + "\n";
            s += "\n";
        }
        if (!structs.empty()) {
            s += "=== Types ===\n";
            for (const auto &[name, e] : structs)
                s += e.fmt() + "\n";
            s += "\n";
        }
        if (!funcs.empty()) {
            s += "=== Functions ===\n";
            for (const auto &[name, e] : funcs)
                s += e.fmt() + "\n";
        }
        return s;
    }
};

} // namespace golite::st
