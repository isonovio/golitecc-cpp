#pragma once
#include "type.hpp"
#include <cstddef>
#include <optional>
#include <vector>

namespace golite::sema {

// stores type of expr ast nodes
//  parallel to ast::NodeArena.nodes.
//  inxed by ast::node::Id::index
struct TypeInfo {
    std::vector<std::optional<Type>> expr_types;

    explicit TypeInfo(std::size_t arena_size) : expr_types(arena_size) {}

    auto set(std::size_t index, Type ty) -> void { expr_types[index] = ty; }

    [[nodiscard]] auto get(std::size_t index) const -> std::optional<Type> {
        return index < expr_types.size() ? expr_types[index] : std::nullopt;
    }
};

} // namespace golite::sema
