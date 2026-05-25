#pragma once
#include "../sema/phase.hpp"
#include "../sema/type.hpp"
#include "../util/indexed_map.hpp"
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <variant>

namespace golite::st::entry {

// -- Var ---------------------------------------------------------------------

template <sema::Phase P> struct Var;

template <> struct Var<sema::Phase::Symbol> {
    std::string_view id;

    static auto make(std::string_view id) -> Var { return {.id = id}; }
    auto fmt() const -> std::string;
};

template <> struct Var<sema::Phase::Type> {
    std::string_view id;
    sema::Type ty;

    auto fmt() const -> std::string;
};

// -- Struct ------------------------------------------------------------------

template <sema::Phase P> struct Struct;

template <> struct Struct<sema::Phase::Symbol> {
    std::string_view id;
    util::indexed_map<std::string_view, std::monostate> fields;

    static auto make(std::string_view id) -> Struct {
        return {.id = id, .fields = {}};
    }
    auto fmt() const -> std::string;
};

template <> struct Struct<sema::Phase::Type> {
    std::string_view id;
    util::indexed_map<std::string_view, sema::Type> fields;

    auto ptr_type() const -> sema::Type { return sema::type::StructPtr{id}; }
    auto fmt() const -> std::string;
};

// -- Func --------------------------------------------------------------------

template <sema::Phase P> struct Func;

template <> struct Func<sema::Phase::Symbol> {
    std::string_view id;
    util::indexed_map<std::string_view, std::monostate> params;
    util::indexed_map<std::string_view, Var<sema::Phase::Symbol>> locals;

    static auto make(std::string_view id) -> Func {
        return {.id = id, .params = {}, .locals = {}};
    }
    auto fmt() const -> std::string;
};

template <> struct Func<sema::Phase::Type> {
    std::string_view id;
    util::indexed_map<std::string_view, sema::Type> params;
    sema::Type ret_ty;
    util::indexed_map<std::string_view, Var<sema::Phase::Type>> locals;

    auto fmt() const -> std::string;
};

// -- fmt impls ---------------------------------------------------------------

inline auto Var<sema::Phase::Symbol>::fmt() const -> std::string {
    return std::format("var {}", id);
}

inline auto Var<sema::Phase::Type>::fmt() const -> std::string {
    return std::format("var {} {}", id, sema::fmt_type(ty));
}

inline auto Struct<sema::Phase::Symbol>::fmt() const -> std::string {
    auto s = std::format("type {} struct {{", id);
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0)
            s += ", ";
        s += fields.key_at(i);
    }
    s += "}";
    return s;
}

inline auto Struct<sema::Phase::Type>::fmt() const -> std::string {
    auto s = std::format("type {} struct {{", id);
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0)
            s += ", ";
        s += std::format("{} {}", fields.key_at(i),
                         sema::fmt_type(fields.at(i)));
    }
    s += "}";
    return s;
}

inline auto Func<sema::Phase::Symbol>::fmt() const -> std::string {
    auto s = std::format("func {}(", id);
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i > 0)
            s += ", ";
        s += params.key_at(i);
    }
    s += ")";
    for (std::size_t i = 0; i < locals.size(); ++i)
        s += "\n    " + locals.at(i).fmt();
    return s;
}

inline auto Func<sema::Phase::Type>::fmt() const -> std::string {
    auto s = std::format("func {}(", id);
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i > 0)
            s += ", ";
        s += std::format("{} {}", params.key_at(i),
                         sema::fmt_type(params.at(i)));
    }
    s += ")";
    if (!std::holds_alternative<sema::type::Void>(ret_ty))
        s += " " + sema::fmt_type(ret_ty);
    for (std::size_t i = 0; i < locals.size(); ++i)
        s += "\n    " + locals.at(i).fmt();
    return s;
}

} // namespace golite::st::entry
