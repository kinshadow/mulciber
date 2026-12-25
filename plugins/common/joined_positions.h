#ifndef MULCIBER_PLUGINS_COMMON_JOINED_POSITIONS_H_
#define MULCIBER_PLUGINS_COMMON_JOINED_POSITIONS_H_

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace mulciber_plugins {

using Position = std::array<float, 3>;

// Gives the same number to equal positions, so that triangles that touch share their corners.
class JoinedPositions {
 public:
  JoinedPositions() : table_(1024, kNone) {}

  // Numbers count from 0. `position` must be finite.
  std::uint32_t NumberOf(const Position& position) {
    const std::size_t slot = SlotFor(position);
    if (table_[slot] != kNone) {
      return table_[slot];
    }
    const auto number = static_cast<std::uint32_t>(size());
    values_.insert(values_.end(), position.begin(), position.end());
    table_[slot] = number;
    if (size() * 2 > table_.size()) {
      Grow();
    }
    return number;
  }

  std::size_t size() const { return values_.size() / 3; }
  Position at(std::uint32_t number) const {
    const std::size_t start = std::size_t{number} * 3;
    return {values_[start], values_[start + 1], values_[start + 2]};
  }
  // x, y and z of each position.
  std::span<const float> values() const { return values_; }

 private:
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

  static std::size_t Hash(const Position& position) {
    std::uint64_t hash = 0;
    for (const float value : position) {
      // Adding 0 turns -0 into 0, which is equal to it.
      hash = (hash ^ std::bit_cast<std::uint32_t>(value + 0.0F)) * 0x9E3779B97F4A7C15U;
      hash ^= hash >> 32U;
    }
    return static_cast<std::size_t>(hash);
  }

  // The place of a position in the table, or the free one where it belongs.
  std::size_t SlotFor(const Position& position) const {
    std::size_t slot = Hash(position) & (table_.size() - 1);
    while (table_[slot] != kNone && at(table_[slot]) != position) {
      slot = (slot + 1) & (table_.size() - 1);
    }
    return slot;
  }

  void Grow() {
    table_.assign(table_.size() * 4, kNone);
    for (std::uint32_t i = 0; i < size(); ++i) {
      table_[SlotFor(at(i))] = i;
    }
  }

  std::vector<float> values_;
  std::vector<std::uint32_t> table_;  // Numbers of positions. Its size is a power of 2.
};

}  // namespace mulciber_plugins

#endif  // MULCIBER_PLUGINS_COMMON_JOINED_POSITIONS_H_
