#pragma once
#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <unordered_map>
#include <utility>

namespace golite::util {

// indexed_map<K, V>
//  insertion-ordered: stable index access
//  map: O(1) key lookup
// invariance
//  insertion guarantees reference validity
//      maintained at std::deque::push_back() callsite
template <typename K, typename V> struct indexed_map {
  private:
    std::deque<std::pair<K, V>> storage_;
    std::unordered_map<K, std::size_t> index_;

  public:
    // if does not exist, insert and return a reference to the inserted value
    // if exists, return nullopt
    auto insert(K key, V val = V{})
        -> std::optional<std::reference_wrapper<V>> {
        if (index_.contains(key))
            return std::nullopt;
        auto pos = storage_.size();
        storage_.emplace_back(key, std::move(val));
        index_.emplace(key, pos);
        return std::ref(storage_.back().second);
    }

    auto get(K key) -> std::optional<std::reference_wrapper<V>> {
        auto it = index_.find(key);
        if (it == index_.end())
            return std::nullopt;
        return std::ref(storage_[it->second].second);
    }

    auto get(K key) const -> std::optional<std::reference_wrapper<const V>> {
        auto it = index_.find(key);
        if (it == index_.end())
            return std::nullopt;
        return std::cref(storage_[it->second].second);
    }

    auto contains(K key) const -> bool { return index_.contains(key); }

    // index-based access for insertion order
    auto at(std::size_t i) -> V & { return storage_[i].second; }
    auto at(std::size_t i) const -> const V & { return storage_[i].second; }
    auto key_at(std::size_t i) const -> const K & { return storage_[i].first; }

    auto size() const -> std::size_t { return storage_.size(); }
    auto empty() const -> bool { return storage_.empty(); }

    // range iteration over std::pair<K, V> in insertion order.
    auto begin() { return storage_.begin(); }
    auto end() { return storage_.end(); }
    auto begin() const { return storage_.cbegin(); }
    auto end() const { return storage_.cend(); }
};

} // namespace golite::util
