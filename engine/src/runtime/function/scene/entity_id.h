#pragma once

#include <cstdint>

namespace Blunder {

/// Generational entity handle within a SceneInstance (0 = invalid).
/// Bit layout (32-bit, bit 31 reserved 0 so valid handles are always > 0 in Slint int):
///   bits [0..19]  (20 bits): slot index (0 .. 1,048,575)
///   bits [20..30] (11 bits): generation (1 .. 2,047; 0 reserved for invalid)
///   bit  [31]     ( 1 bit ): always 0
using EntityId = uint32_t;

constexpr EntityId k_invalid_entity_id = 0u;

constexpr uint32_t k_entity_slot_bits = 20u;
constexpr uint32_t k_entity_generation_bits = 11u;
constexpr uint32_t k_entity_slot_mask = (1u << k_entity_slot_bits) - 1u;  // 0x000FFFFFu
constexpr uint32_t k_entity_generation_mask =
    (1u << k_entity_generation_bits) - 1u;                                // 0x000007FFu
constexpr uint32_t k_entity_reserved_bit_mask = 0x80000000u;
constexpr uint32_t k_max_entity_slot_index = k_entity_slot_mask;          // 1,048,575
constexpr uint32_t k_max_entity_generation = k_entity_generation_mask;    // 2,047

inline constexpr bool isValid(EntityId id) {
  return id != k_invalid_entity_id;
}

inline constexpr uint32_t entitySlotIndex(EntityId id) {
  return static_cast<uint32_t>(id & k_entity_slot_mask);
}

inline constexpr uint32_t entityGeneration(EntityId id) {
  return static_cast<uint32_t>((id >> k_entity_slot_bits) &
                               k_entity_generation_mask);
}

inline constexpr uint32_t nextEntityGeneration(uint32_t generation) {
  const uint32_t next = (generation + 1u) & k_entity_generation_mask;
  return next == 0u ? 1u : next;
}

inline constexpr EntityId makeEntityId(uint32_t slot_index,
                                       uint32_t generation) {
  if (generation == 0u || generation > k_max_entity_generation ||
      slot_index > k_max_entity_slot_index) {
    return k_invalid_entity_id;
  }
  return (generation << k_entity_slot_bits) | slot_index;
}

}  // namespace Blunder
