#pragma once
#include "../sema/phase.hpp"
#include "../util/indexed_map.hpp"
#include "entry.hpp"
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace golite::st {

// global symbol table
//  add_ methods
//      returns nullopt when name collision occurs
//      only provided for the sema::Phase::Symbol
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
