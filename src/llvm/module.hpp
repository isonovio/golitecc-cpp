#pragma once
#include "../util/overloaded.hpp"
#include "func.hpp"
#include "type.hpp"
#include "value.hpp"
#include <cstddef>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace golite::llvm {

struct StaticStr {
    std::string name; // without @
    std::string cstr; // c"..." encoded including \00
    std::size_t len;  // byte count including \00
    std::string orig; // original golite string

    auto ptr_type() const -> Type {
        return llvm::ptr_type(array_type(t_i8, len));
    }
    auto global_var() const -> value::GlobalVar {
        return value::GlobalVar{name, ptr_type()};
    }
    auto fmt_decl() const -> std::string {
        return std::format("@{} = private unnamed_addr constant [{} x i8] {}",
                           name, len, cstr);
    }
};

// ── Module ------------------------------------------------------------------
//  owns the full LLVM IR for one translation unit.

struct Module {
    std::string source_filename;
    std::string target_triple;

    std::vector<std::pair<std::string, std::vector<Type>>> structs;
    std::vector<value::GlobalVar> global_vars;
    std::vector<StaticStr> static_strs;
    std::vector<InternFunc> intern_funcs;
    std::vector<ExternFunc> extern_funcs;

    // helpers
    value::GlobalVar scan_fmt;  // @_str_0 -> "%d\00"
    value::GlobalVar scan_addr; // @_scan  : i64*

    explicit Module(std::string_view src, std::string_view triple)
        : source_filename{src}, target_triple{triple},
          // placeholders
          scan_fmt{"", t_ptr_i8()}, scan_addr{"_scan", ptr_type(t_i64)} {
        scan_fmt = add_static_str("%d");
        add_global_var("_scan", t_i64);
        add_extern_func(extern_malloc());
        add_extern_func(extern_free());
        add_extern_func(extern_printf());
        add_extern_func(extern_scanf());
    }

    // -- add/get
    auto get_struct(std::string_view id) -> std::vector<Type> & {
        for (auto &[name, fields] : structs)
            if (name == id)
                return fields;
        structs.emplace_back(std::string{id}, std::vector<Type>{});
        return structs.back().second;
    }
    auto add_global_var(std::string_view id, Type ty) -> value::GlobalVar {
        auto gv = value::GlobalVar{std::string{id}, ptr_type(ty)};
        global_vars.push_back(gv);
        return gv;
    }
    auto get_global_var(std::string_view id) const
        -> std::optional<value::GlobalVar> {
        for (const auto &gv : global_vars)
            if (gv.name == id)
                return gv;
        return std::nullopt;
    }
    auto add_static_str(std::string str) -> value::GlobalVar {
        auto [cstr, len] = to_cstring(str);
        auto name = std::format("_str_{}", static_strs.size());
        auto &ss = static_strs.emplace_back(StaticStr{name, cstr, len, str});
        return ss.global_var();
    }
    auto add_extern_func(ExternFunc fn) -> void {
        extern_funcs.push_back(std::move(fn));
    }
    auto add_intern_func(std::string_view id, Type ret_ty) -> InternFunc & {
        intern_funcs.emplace_back(id, std::move(ret_ty));
        return intern_funcs.back();
    }
    auto get_extern(std::string_view id) const
        -> std::optional<std::reference_wrapper<const ExternFunc>> {
        for (const auto &f : extern_funcs)
            if (f.name == id)
                return std::cref(f);
        return std::nullopt;
    }
    auto get_intern(std::string_view id)
        -> std::optional<std::reference_wrapper<InternFunc>> {
        for (auto &f : intern_funcs)
            if (f.name == id)
                return std::ref(f);
        return std::nullopt;
    }

    // -- format
    auto fmt() const -> std::string {
        auto s = std::string{"; Auto-Generated LLVM IR\n\n"};
        s += std::format("source_filename = \"{}\"\n", source_filename);
        s += std::format("target triple = \"{}\"\n\n", target_triple);

        if (!structs.empty()) {
            s += "; Type Definitions\n";
            for (const auto &[name, fields] : structs) {
                auto fs = std::string{};
                for (std::size_t i = 0; i < fields.size(); ++i) {
                    if (i > 0)
                        fs += ", ";
                    fs += fmt_type(fields[i]);
                }
                s += std::format("%struct_{} = type {{ {} }}\n", name, fs);
            }
            s += "\n";
        }

        if (!global_vars.empty()) {
            s += "; Global Variables\n";
            for (const auto &gv : global_vars) {
                auto init = type_get_if<type::Ptr>(&gv.ty)->pointee;
                s += std::format(
                    "{} = common global {}\n", fmt_val(Value{gv}),
                    typed_val(std::visit(
                        overloaded{
                            [](const type::I1 &) -> Value { return i1_false; },
                            [](const type::I64 &) -> Value { return i64_zero; },
                            [](const type::Ptr &p) -> Value {
                                return value::PtrNull{type::Ptr{p.pointee}};
                            },
                            [](const auto &) -> Value { std::unreachable(); },
                        },
                        *init)));
            }
            s += "\n";
        }

        if (!static_strs.empty()) {
            s += "; Static Strings\n";
            for (const auto &ss : static_strs)
                s += ss.fmt_decl() + "\n";
            s += "\n";
        }

        if (!intern_funcs.empty()) {
            s += "; Function Definitions\n";
            for (const auto &f : intern_funcs)
                s += f.fmt() + "\n";
            s += "\n";
        }

        if (!extern_funcs.empty()) {
            s += "; Function Declarations\n";
            for (const auto &f : extern_funcs)
                s += f.fmt_decl() + "\n";
        }

        return s;
    }

    // -- helpers

    // convert a golite string to LLVM c"..." encoding.
    // returns (cstr, byte_len_including_null).
    static auto to_cstring(std::string s)
        -> std::pair<std::string, std::size_t> {
        // Replace \n escape and %d -> %ld
        for (std::size_t i = 0; i + 1 < s.size(); ++i) {
            if (s[i] == '\\' && s[i + 1] == 'n') {
                s.replace(i, 2, "\n");
            }
        }
        // %d -> %ld for printf/scanf
        for (std::size_t i = 0; i + 1 < s.size(); ++i) {
            if (s[i] == '%' && s[i + 1] == 'd') {
                s.replace(i, 2, "%ld");
                i += 2; // skip the inserted 'l'
            }
        }
        auto len = s.size() + 1; // +1 for \00
        auto out = std::string{"c\""};
        for (unsigned char c : s) {
            if (c < 0x20 || c > 0x7e || c == '"' || c == '\\')
                out += std::format("\\{:02X}", c);
            else
                out += static_cast<char>(c);
        }
        out += "\\00\"";
        return {out, len};
    }
};

} // namespace golite::llvm
