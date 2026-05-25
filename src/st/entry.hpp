#pragma once
#include "../sema/type.hpp"
#include "../util/indexed_map.hpp"
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace golite::st {

// -- entry types -------------------------------------------------------------

struct VarEntry {
    std::string_view id;
    std::optional<sema::Type> ty; // nullopt until name resolution sets it

    auto fmt() const -> std::string;
};

struct StructEntry {
    std::string_view id;
    // fields: insertion-ordered; type starts nullopt, set during name
    // resolution.
    util::indexed_map<std::string_view, std::optional<sema::Type>> fields;

    // returns the `*id` semantic type for this struct (constructed on demand).
    auto ptr_type() const -> sema::Type { return sema::StructPtr{id}; }
    auto fmt() const -> std::string;
};

struct FuncEntry {
    std::string_view id;
    // params: ordered parameter list; type starts nullopt, set during name
    // resolution.
    util::indexed_map<std::string_view, std::optional<sema::Type>> params;
    // ret_ty: nullopt until name resolution (void functions become
    // sema::Void{}).
    std::optional<sema::Type> ret_ty;
    // locals: all in-scope vars (params + local vars) for in-body lookup.
    // Params are inserted here first; local vars follow.
    util::indexed_map<std::string_view, VarEntry> locals;

    auto fmt() const -> std::string;
};

// -- fmt impls ---------------------------------------------------------------

inline auto VarEntry::fmt() const -> std::string {
    auto ty_str = ty ? sema::fmt_type(*ty) : std::string{"?"};
    return std::format("var {} {}", id, ty_str);
}

inline auto StructEntry::fmt() const -> std::string {
    auto s = std::format("type {} struct {{", id);
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0)
            s += ", ";
        auto ty_str =
            fields.at(i) ? sema::fmt_type(*fields.at(i)) : std::string{"?"};
        s += std::format("{} {}", fields.key_at(i), ty_str);
    }
    s += "}";
    return s;
}

inline auto FuncEntry::fmt() const -> std::string {
    auto s = std::format("func {}(", id);
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i > 0)
            s += ", ";
        auto ty_str =
            params.at(i) ? sema::fmt_type(*params.at(i)) : std::string{"?"};
        s += std::format("{} {}", params.key_at(i), ty_str);
    }
    s += ")";
    if (ret_ty && !std::holds_alternative<sema::Void>(*ret_ty))
        s += " " + sema::fmt_type(*ret_ty);
    for (const auto &[name, entry] : locals)
        s += "\n    " + entry.fmt();
    return s;
}

} // namespace golite::st
