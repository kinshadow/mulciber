#ifndef MULCIBER_CORE_MESH_OPS_THICKEN_BACK_SIDE_H_
#define MULCIBER_CORE_MESH_OPS_THICKEN_BACK_SIDE_H_

#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {

// Where the corners of a surface go when it gets a second side behind it. In millimeters.
class BackSide {
 public:
  // Each corner of the surface has its own number, also where two parts of it only touch.
  // `surroundings` is the surface itself and everything else that must not be reached. Those of its
  // facets where `is_turned` isn't 0 face the other way. All must stay while this is used.
  BackSide(std::span<const Vec3d> places, std::span<const Triangle> triangles,
           const SurfaceFinder& surroundings, std::span<const std::uint8_t> is_turned,
           std::function<void()> check);

  // Behind every triangle by this much, and along `way` with length 1, if there is one. Less where
  // something else is in the way. Corners are drawn together where the new side would fold over.
  void Place(double thickness_mm, const std::optional<Vec3d>& way,
             const std::function<void(double)>& report);

  // Evens out the ways of these corners, and makes them shorter.
  void DrawBack(std::span<const std::uint8_t> is_moving, double share);

  std::span<const Vec3d> ways() const { return ways_; }
  void set_ways(std::vector<Vec3d> ways) { ways_ = std::move(ways); }

 private:
  void FindOwnWays();
  void LimitWays();
  // Keeps corners that have moved from going through what is behind them.
  void StayInRoom();
  // Where parts of the surface touch at a corner, their new sides would cut each other if they went
  // nearly the same way.
  void AlignTouching();
  // Marks the corners of triangles that are turned over, and says how many there are.
  std::size_t FindFolds(std::vector<std::uint8_t>& is_folded) const;
  void AddNeighbors(std::vector<std::uint8_t>& is_marked) const;
  void EvenOut(std::span<const std::uint8_t> is_moving, int passes);
  // Says how much these corners lack from the distance that they should have, and moves them there.
  // Less far where the reach is larger, and not at all if `reaches` is empty.
  double MoveToDistance(std::span<const std::uint8_t> is_marked,
                        std::span<const std::uint8_t> reaches);
  // Every corner gets at least one less than those beside it.
  void Spread(std::vector<std::uint8_t>& reaches) const;
  void Unfold(const std::function<void(double)>& report);

  std::span<const Vec3d> places_;
  std::span<const Triangle> triangles_;
  const SurfaceFinder& surroundings_;
  std::span<const std::uint8_t> is_turned_;
  std::function<void()> check_;
  std::vector<Vec3d> normals_;  // Of the triangles.
  std::vector<Vec3d> ways_;
  std::vector<double> wanted_;           // How far each corner should be from the surface.
  std::vector<std::uint32_t> by_place_;  // The corners, with those at the same place together.
  double thickness_ = 0;
  bool is_one_way_ = false;
};

// The first facet on a way, without those that have a corner where it starts.
struct Meeting {
  double distance = 0;  // In units of the way. As far as the reach if there is none.
  std::optional<std::uint32_t> facet;
};
[[nodiscard]] Meeting FirstAlong(const SurfaceFinder& finder, const Vec3d& from, const Vec3d& way,
                                 double reach);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_THICKEN_BACK_SIDE_H_
