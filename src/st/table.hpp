#pragma once
#include "../util/indexed_map.hpp"
#include "entry.hpp"
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace golite::st {

// global symbol table
// local tables are represented by FuncEntry::locals
struct Table {
    util::indexed_map<std::string_view, VarEntry> vars;
    util::indexed_map<std::string_view, StructEntry> structs;
    util::indexed_map<std::string_view, FuncEntry> funcs;

    // -- get/set interfaces --------------------------------------------------
    //  add methods return nullopt when already exists

    // -- var
    auto get_var(std::string_view id)
        -> std::optional<std::reference_wrapper<VarEntry>>;
    auto add_var(std::string_view id)
        -> std::optional<std::reference_wrapper<VarEntry>>;

    // -- struct
    auto get_struct(std::string_view id)
        -> std::optional<std::reference_wrapper<StructEntry>>;
    auto add_struct(std::string_view id)
        -> std::optional<std::reference_wrapper<StructEntry>>;

    // -- func
    auto get_func(std::string_view id)
        -> std::optional<std::reference_wrapper<FuncEntry>>;
    auto add_func(std::string_view id)
        -> std::optional<std::reference_wrapper<FuncEntry>>;

    auto fmt() const -> std::string;
};

// -- get/add impls -----------------------------------------------------------

inline auto Table::get_var(std::string_view id)
    -> std::optional<std::reference_wrapper<VarEntry>> {
    return vars.get(id);
}
inline auto Table::add_var(std::string_view id)
    -> std::optional<std::reference_wrapper<VarEntry>> {
    return vars.insert(id, VarEntry{.id = id});
}

inline auto Table::get_struct(std::string_view id)
    -> std::optional<std::reference_wrapper<StructEntry>> {
    return structs.get(id);
}
inline auto Table::add_struct(std::string_view id)
    -> std::optional<std::reference_wrapper<StructEntry>> {
    return structs.insert(id, StructEntry{.id = id});
}

inline auto Table::get_func(std::string_view id)
    -> std::optional<std::reference_wrapper<FuncEntry>> {
    return funcs.get(id);
}
inline auto Table::add_func(std::string_view id)
    -> std::optional<std::reference_wrapper<FuncEntry>> {
    return funcs.insert(id, FuncEntry{.id = id});
}

// -- fmt impls ---------------------------------------------------------------

inline auto Table::fmt() const -> std::string {
    auto s = std::string{};

    if (!vars.empty()) {
        s += "=== Global Variables ===\n";
        for (const auto &[name, entry] : vars)
            s += entry.fmt() + "\n";
        s += "\n";
    }

    if (!structs.empty()) {
        s += "=== Types ===\n";
        for (const auto &[name, entry] : structs)
            s += entry.fmt() + "\n";
        s += "\n";
    }

    if (!funcs.empty()) {
        s += "=== Functions ===\n";
        for (const auto &[name, entry] : funcs)
            s += entry.fmt() + "\n";
    }

    return s;
}

} // namespace golite::st
