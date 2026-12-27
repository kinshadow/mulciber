#include "core/geometry/box_tree.h"

#include <bit>
#include <utility>

namespace mulciber {
namespace {

// Puts two zeros between the lowest 16 bits.
std::uint64_t SpreadBits(std::uint64_t bits) {
  bits = (bits | (bits << 16U)) & 0x001F'0000'FF00'00FFU;
  bits = (bits | (bits << 8U)) & 0x100F'00F0'0F00'F00FU;
  bits = (bits | (bits << 4U)) & 0x10C3'0C30'C30C'30C3U;
  return (bits | (bits << 2U)) & 0x1249'2492'4924'9249U;
}

// The numbers of the boxes, so that those that are near each other are mostly near in the list.
std::vector<std::uint32_t> SortByPlace(std::span<const Box> boxes) {
  Box all;
  for (const Box& box : boxes) {
    all.Add(box);
  }
  const auto cell = [&all](const Box& box, std::size_t axis) {
    constexpr double kCells = 65535;
    const double start = all.minimum.at(axis);
    const double length = all.maximum.at(axis) - start;
    const double middle = (static_cast<double>(box.minimum.at(axis)) + box.maximum.at(axis)) / 2;
    return length > 0 ? static_cast<std::uint64_t>(
                            std::clamp((middle - start) / length * kCells, 0.0, kCells))
                      : 0U;
  };
  std::vector<std::pair<std::uint64_t, std::uint32_t>> keys(boxes.size());
  for (std::size_t i = 0; i < boxes.size(); ++i) {
    keys[i] = {SpreadBits(cell(boxes[i], 0)) | SpreadBits(cell(boxes[i], 1)) << 1U |
                   SpreadBits(cell(boxes[i], 2)) << 2U,
               static_cast<std::uint32_t>(i)};
  }
  std::ranges::sort(keys);
  std::vector<std::uint32_t> result(boxes.size());
  std::ranges::transform(keys, result.begin(), [](const auto& key) { return key.second; });
  return result;
}

}  // namespace

BoxTree::BoxTree(std::span<const Box> boxes) {
  items_.reserve(boxes.size());
  for (const std::uint32_t number : SortByPlace(boxes)) {
    items_.push_back({boxes[number], number});
  }
  first_leaf_ = std::bit_ceil((boxes.size() + kLeafSize - 1) / kLeafSize);
  nodes_.resize(first_leaf_ * 2);
  for (std::size_t i = 0; i < items_.size(); ++i) {
    nodes_[first_leaf_ + i / kLeafSize].Add(items_[i].box);
  }
  for (std::size_t node = first_leaf_ - 1; node > 0; --node) {
    nodes_[node].Add(nodes_[node * 2]);
    nodes_[node].Add(nodes_[node * 2 + 1]);
  }
}

}  // namespace mulciber
