#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>

#include "EASTL/utility.h"
#include "EASTL/vector.h"

#include "runtime/function/scene/entity_id.h"

namespace Blunder {

/// Sparse-set dense component storage indexed by entitySlotIndex(EntityId).
///
/// Memory layout:
///   m_components : contiguous dense T array (cache-friendly iteration)
///   m_entities   : parallel dense EntityId array (exact generational owner)
///   m_sparse     : flat slot -> dense index map (grown lazily on insert;
///                  0 bytes when pool is unused; k_invalid_dense_index = ~0u)
///
/// Generation safety:
///   has(), tryGet(), and remove() verify m_entities[dense_idx] == id,
///   so stale-generation handles are rejected even after slot reuse.
template <typename T>
class ComponentPool final {
 public:
  static constexpr uint32_t k_invalid_dense_index = ~0u;

  ComponentPool() = default;

  bool has(EntityId id) const {
    if (!isValid(id)) {
      return false;
    }
    const uint32_t slot = entitySlotIndex(id);
    if (slot >= m_sparse.size()) {
      return false;
    }
    const uint32_t dense = m_sparse[slot];
    return dense != k_invalid_dense_index && m_entities[dense] == id;
  }

  const T* tryGet(EntityId id) const {
    if (!isValid(id)) {
      return nullptr;
    }
    const uint32_t slot = entitySlotIndex(id);
    if (slot >= m_sparse.size()) {
      return nullptr;
    }
    const uint32_t dense = m_sparse[slot];
    if (dense == k_invalid_dense_index || m_entities[dense] != id) {
      return nullptr;
    }
    return &m_components[dense];
  }

  T* tryGet(EntityId id) {
    if (!isValid(id)) {
      return nullptr;
    }
    const uint32_t slot = entitySlotIndex(id);
    if (slot >= m_sparse.size()) {
      return nullptr;
    }
    const uint32_t dense = m_sparse[slot];
    if (dense == k_invalid_dense_index || m_entities[dense] != id) {
      return nullptr;
    }
    return &m_components[dense];
  }

  /// Inserts a new component for `id` or replaces the existing component at
  /// `entitySlotIndex(id)` in place (no reallocation on replace, safe during
  /// dense iteration for already-present keys). Returns nullptr if `!isValid(id)`.
  template <typename... TARGS>
  T* emplaceOrReplace(EntityId id, TARGS&&... args) {
    if (!isValid(id)) {
      return nullptr;
    }
    const uint32_t slot = entitySlotIndex(id);
    if (slot >= m_sparse.size()) {
      m_sparse.resize(static_cast<size_t>(slot) + 1u, k_invalid_dense_index);
    }
    const uint32_t dense = m_sparse[slot];
    if (dense != k_invalid_dense_index) {
      m_entities[dense] = id;
      m_components[dense] = T(eastl::forward<TARGS>(args)...);
      return &m_components[dense];
    }
    const uint32_t new_dense = static_cast<uint32_t>(m_entities.size());
    m_entities.push_back(id);
    m_components.emplace_back(eastl::forward<TARGS>(args)...);
    m_sparse[slot] = new_dense;
    return &m_components[new_dense];
  }

  /// O(1) swap-and-pop removal. Verifies exact EntityId (including generation)
  /// so a stale handle never removes a newer entity occupying the same slot.
  bool remove(EntityId id) {
    if (!isValid(id)) {
      return false;
    }
    const uint32_t slot = entitySlotIndex(id);
    if (slot >= m_sparse.size()) {
      return false;
    }
    const uint32_t dense = m_sparse[slot];
    if (dense == k_invalid_dense_index || m_entities[dense] != id) {
      return false;
    }
    const uint32_t last = static_cast<uint32_t>(m_entities.size() - 1u);
    if (dense != last) {
      const EntityId moved_id = m_entities[last];
      m_entities[dense] = moved_id;
      m_components[dense] = eastl::move(m_components[last]);
      m_sparse[entitySlotIndex(moved_id)] = dense;
    }
    m_entities.pop_back();
    m_components.pop_back();
    m_sparse[slot] = k_invalid_dense_index;
    return true;
  }

  void clear() {
    m_entities.clear();
    m_components.clear();
    m_sparse.clear();
  }

  void reserve(size_t dense_capacity, size_t sparse_capacity = 0u) {
    if (dense_capacity > 0u) {
      m_entities.reserve(dense_capacity);
      m_components.reserve(dense_capacity);
    }
    if (sparse_capacity > 0u) {
      m_sparse.reserve(sparse_capacity);
    }
  }

  size_t size() const { return m_entities.size(); }
  bool empty() const { return m_entities.empty(); }

  const eastl::vector<EntityId>& entities() const { return m_entities; }
  const eastl::vector<T>& components() const { return m_components; }
  eastl::vector<T>& components() { return m_components; }

  /// Iterates dense entries in slot-storage order. Structural mutations
  /// (inserting a new key, remove(), or clear()) are forbidden during iteration;
  /// in-place replacement of an already-present key via emplaceOrReplace() is safe.
  template <typename Fn>
  void forEach(Fn&& fn) const {
    const size_t count = m_entities.size();
    for (size_t i = 0; i < count; ++i) {
      fn(m_entities[i], m_components[i]);
      assert(m_entities.size() == count);
    }
  }

  template <typename Fn>
  void forEach(Fn&& fn) {
    const size_t count = m_entities.size();
    for (size_t i = 0; i < count; ++i) {
      fn(m_entities[i], m_components[i]);
      assert(m_entities.size() == count);
    }
  }

 private:
  eastl::vector<EntityId> m_entities;
  eastl::vector<T> m_components;
  eastl::vector<uint32_t> m_sparse;
};

}  // namespace Blunder
