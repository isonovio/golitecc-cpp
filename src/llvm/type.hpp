#pragma once
#include "../util/overloaded.hpp"
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace golite::llvm {

struct Type; // forward declaration

namespace type {

struct I1 {
    auto operator==(const I1 &) const -> bool = default;
};
struct I8 {
    auto operator==(const I8 &) const -> bool = default;
};
struct I32 {
    auto operator==(const I32 &) const -> bool = default;
};
struct I64 {
    auto operator==(const I64 &) const -> bool = default;
};
struct Void {
    auto operator==(const Void &) const -> bool = default;
};

struct Ptr {
    std::shared_ptr<Type> pointee;
    auto operator==(const Ptr &) const -> bool;
};
struct Array {
    std::shared_ptr<Type> element;
    std::size_t len;
    auto operator==(const Array &) const -> bool;
};
struct Struct {
    std::string_view id;
    auto operator==(const Struct &) const -> bool = default;
};

} // namespace type

namespace detail {
using TypeBase = std::variant<type::I1, type::I8, type::I32, type::I64,
                              type::Void, type::Ptr, type::Array, type::Struct>;
}

// hacky for forward declaration
struct Type : detail::TypeBase {
    using detail::TypeBase::TypeBase;
    auto operator==(const Type &) const -> bool = default;
};

inline auto type::Ptr::operator==(const Ptr &o) const -> bool {
    return *pointee == *o.pointee;
}
inline auto type::Array::operator==(const Array &o) const -> bool {
    return len == o.len && *element == *o.element;
}

// -- queries ---------------------------------------------------------------

template <typename T> auto type_is(const Type &ty) -> bool {
    return std::holds_alternative<T>(static_cast<const detail::TypeBase &>(ty));
}
template <typename T> auto type_get_if(Type *ty) -> T * {
    return std::get_if<T>(static_cast<detail::TypeBase *>(ty));
}
template <typename T> auto type_get_if(const Type *ty) -> const T * {
    return std::get_if<T>(static_cast<const detail::TypeBase *>(ty));
}

// -- factories ---------------------------------------------------------------

inline auto ptr_type(Type pointee) -> Type {
    return type::Ptr{std::make_shared<Type>(std::move(pointee))};
}
inline auto array_type(Type element, std::size_t len) -> Type {
    return type::Array{std::make_shared<Type>(std::move(element)), len};
}

// -- common singletons -------------------------------------------------------

inline const Type t_i1 = type::I1{};
inline const Type t_i8 = type::I8{};
inline const Type t_i32 = type::I32{};
inline const Type t_i64 = type::I64{};
inline const Type t_void = type::Void{};
inline auto t_ptr_i8() -> Type { return ptr_type(t_i8); }

// -- format ------------------------------------------------------------------
inline auto fmt_type(const Type &ty) -> std::string {
    return std::visit(
        overloaded{
            [](const type::I1 &) -> std::string { return "i1"; },
            [](const type::I8 &) -> std::string { return "i8"; },
            [](const type::I32 &) -> std::string { return "i32"; },
            [](const type::I64 &) -> std::string { return "i64"; },
            [](const type::Void &) -> std::string { return "void"; },
            [](const type::Ptr &p) -> std::string {
                return fmt_type(*p.pointee) + "*";
            },
            [](const type::Array &a) -> std::string {
                return std::format("[{} x {}]", a.len, fmt_type(*a.element));
            },
            [](const type::Struct &s) -> std::string {
                return std::format("%struct_{}", s.id);
            },
        },
        ty);
}

// -- byte size -------------------------------------------
//  should not be called on Struct, which needs module context
inline auto byte_size(const Type &ty) -> std::size_t {
    return std::visit(
        overloaded{
            [](const type::I1 &) -> std::size_t { return 8; },
            [](const type::I8 &) -> std::size_t { return 8; },
            [](const type::I32 &) -> std::size_t { return 8; },
            [](const type::I64 &) -> std::size_t { return 8; },
            [](const type::Void &) -> std::size_t { return 0; },
            [](const type::Ptr &) -> std::size_t { return 8; },
            [](const type::Array &a) -> std::size_t {
                return byte_size(*a.element) * a.len;
            },
            [](const type::Struct &) -> std::size_t { std::unreachable(); },
        },
        ty);
}

} // namespace golite::llvm
