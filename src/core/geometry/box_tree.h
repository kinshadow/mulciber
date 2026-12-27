#ifndef MULCIBER_CORE_GEOMETRY_BOX_TREE_H_
#define MULCIBER_CORE_GEOMETRY_BOX_TREE_H_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "core/geometry/vector.h"

namespace mulciber {

// Upright, and empty at first.
struct Box {
  static constexpr float kFar = std::numeric_limits<float>::infinity();

  std::array<float, 3> minimum = {kFar, kFar, kFar};
  std::array<float, 3> maximum = {-kFar, -kFar, -kFar};

  void Add(const Vec3f& point) {
    minimum = {std::min(minimum[0], point.x), std::min(minimum[1], point.y),
               std::min(minimum[2], point.z)};
    maximum = {std::max(maximum[0], point.x), std::max(maximum[1], point.y),
               std::max(maximum[2], point.z)};
  }

  void Add(const Box& box) {
    for (std::size_t i = 0; i < 3; ++i) {
      minimum[i] = std::min(minimum[i], box.minimum[i]);
      maximum[i] = std::max(maximum[i], box.maximum[i]);
    }
  }

  // An empty box meets nothing.
  bool Meets(const Box& box) const {
    return minimum[0] <= box.maximum[0] && box.minimum[0] <= maximum[0] &&
           minimum[1] <= box.maximum[1] && box.minimum[1] <= maximum[1] &&
           minimum[2] <= box.maximum[2] && box.minimum[2] <= maximum[2];
  }
};

// Boxes in a tree, to find those that are near something without looking at all of them. The
// children of node n are 2n and 2n + 1, and the root is 1. All leaves are on the same level.
class BoxTree {
 public:
  struct Item {
    Box box;
    std::uint32_t number = 0;  // In the list that the tree was made from.
  };

  explicit BoxTree(std::span<const Box> boxes);

  // While it is made, with the list that it is made from.
  static std::uint64_t EstimateBytes(std::size_t box_count) {
    return std::uint64_t{box_count} * 4 * sizeof(Item);
  }

  // Around everything below it. Empty if there is nothing.
  const Box& node(std::size_t node) const { return nodes_[node]; }
  bool IsLeaf(std::size_t node) const { return node >= first_leaf_; }
  std::span<const Item> Items(std::size_t leaf) const {
    const std::size_t start = std::min((leaf - first_leaf_) * kLeafSize, items_.size());
    return std::span(items_).subspan(start, std::min(kLeafSize, items_.size() - start));
  }

  // Calls `visit` with the number of each box that meets `box`.
  template <typename Visit>
  void ForEachMeeting(const Box& box, Visit visit) const {
    std::vector<std::size_t> waiting = {1};
    while (!waiting.empty()) {
      const std::size_t node = waiting.back();
      waiting.pop_back();
      if (!nodes_[node].Meets(box)) {
        continue;
      }
      if (!IsLeaf(node)) {
        waiting.push_back(2 * node);
        waiting.push_back(2 * node + 1);
        continue;
      }
      for (const Item& item : Items(node)) {
        if (item.box.Meets(box)) {
          visit(item.number);
        }
      }
    }
  }

 private:
  static constexpr std::size_t kLeafSize = 4;

  std::vector<Item> items_;  // Those that are near each other are mostly near in the list.
  std::vector<Box> nodes_;
  std::size_t first_leaf_ = 1;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_BOX_TREE_H_
