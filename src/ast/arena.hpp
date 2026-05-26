#pragma once
#include "../comp/source_loc.hpp"
#include "node.hpp"
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace golite::ast {

struct NodeArena {
    std::vector<ast::node::Node> nodes;
    std::vector<SourceLoc> locs; // parallel to nodes

    template <ast::node::Any N>
    auto alloc(N n, SourceLoc loc) -> ast::node::Id<N> {
        auto id = ast::node::Id<N>{nodes.size()};
        nodes.emplace_back(std::move(n));
        locs.push_back(loc);
        return id;
    }

    template <typename Tag>
    auto get(ast::node::Id<Tag> id) const -> const ast::node::Node & {
        return nodes[id.index];
    }

    template <typename Tag>
    auto loc_of(ast::node::Id<Tag> id) const -> SourceLoc {
        return locs[id.index];
    }

    [[nodiscard]] auto size() const -> std::size_t { return nodes.size(); }

    [[nodiscard]] auto fmt(ast::node::id::Any id, std::size_t depth = 0) const
        -> std::string {
        return ast::node::fmt_node(nodes, id, depth);
    }
};

} // namespace golite::ast
