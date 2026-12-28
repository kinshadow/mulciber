#ifndef MULCIBER_CORE_GEOMETRY_JOIN_OPENINGS_H_
#define MULCIBER_CORE_GEOMETRY_JOIN_OPENINGS_H_

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/solids.h"

namespace mulciber {

// The edge of an opening in a surface.
struct Opening {
  std::size_t mesh = 0;  // Which of the meshes it is in.
  // In the order in which the triangles beside it go around.
  std::vector<Vec3d> outline;
};

// Two openings that belong together, by their numbers.
struct OpeningPair {
  std::size_t first = 0;
  std::size_t second = 0;

  friend bool operator==(const OpeningPair&, const OpeningPair&) = default;
};

// What was decided by hand.
struct PairingChoice {
  std::vector<OpeningPair> pairs;      // Of different meshes. However far they are apart.
  std::vector<std::size_t> left_open;  // Openings that get no partner.
};

// All openings of the meshes.
[[nodiscard]] std::vector<Opening> FindOpenings(std::span<const MeshPtr> meshes);

// Those of different meshes that look at each other, and whose edges come within `largest_gap`
// millimeters somewhere. The nearest ones first. Each opening is in one pair at most. What was
// chosen comes before that.
[[nodiscard]] std::vector<OpeningPair> PairOpenings(std::span<const Opening> openings,
                                                    double largest_gap,
                                                    const PairingChoice& choice = {});

struct JoinedOpenings {
  // How the openings were closed.
  enum class Way {
    kMoved,  // Corners that were near were moved together, and triangles fill the rest.
    kBand,   // Nothing was moved. Triangles go from edge to edge.
    kStep,   // Both edges go straight on to a plane between them. There may be a ledge.
  };

  // `origins` has the mesh and the triangle of each. New ones count as the triangle beside them.
  SolidMesh mesh;
  Way way = Way::kBand;
  std::vector<std::uint32_t> added = {};  // The new triangles, by their numbers in the result.
  std::vector<std::uint32_t> moved = {};  // Old ones of which a corner has moved.
};

enum class JoinError {
  kCrossing,  // Every way leaves surfaces that pass through each other.
  kTooLong,   // An outline has too many corners.
  kFailed,
  kCanceled,
};

// Joins meshes at pairs of their openings, which are numbered as in FindOpenings(). Other openings
// stay. Only corners at the edges of the paired openings may move, and by no more than
// `largest_move` millimeters.
[[nodiscard]] std::variant<JoinedOpenings, JoinError> JoinOpenings(
    std::span<const MeshPtr> meshes, std::span<const OpeningPair> pairs, double largest_move,
    SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_JOIN_OPENINGS_H_
