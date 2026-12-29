#ifndef MULCIBER_CORE_DOCUMENT_COMBINE_H_
#define MULCIBER_CORE_DOCUMENT_COMBINE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/join_openings.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Merging, subtracting, intersecting and splitting objects. All of them may take long, and can run
// in any thread. What is cut is no longer a primitive.

// What happens to colors and painting of single triangles.
struct PaintingChoice {
  // Surfaces inside a cut get the color of the object, or that of what cut them with its painting,
  // or a filament. A plane has no color, so kCutter is then like kObject.
  enum class NewSurfaces { kObject, kCutter, kFilament };

  // Otherwise all of it goes. When merging, what is kept includes the color of each object.
  bool is_kept = true;
  NewSurfaces new_surfaces = NewSurfaces::kObject;
  std::size_t filament = 0;  // For kFilament. If there is no such filament, like kObject.
};

struct CombineRequest {
  BooleanOperation operation = BooleanOperation::kMerge;
  InstanceId base;                 // Stays, with its name, its place and its colors.
  std::vector<InstanceId> others;  // For kSubtract, what is taken away.
  bool keeps_others = false;       // Not for kMerge.
  ObjectId new_id{};               // For the result.
  // For kSubtract: only makes negative parts of the others, so that the slicer cuts.
  bool makes_holes = false;
  PaintingChoice painting = {};
};

// Takes objects away from all others at once.
struct SubtractFromAllRequest {
  std::vector<InstanceId> cutters;
  bool keeps_cutters = false;
  std::vector<ObjectId> new_ids;  // One for each copy in the scene.
  PaintingChoice painting = {};
};

struct CutHolesRequest {
  std::vector<ObjectId> objects;
  std::optional<std::size_t> part = {};  // Only this hole. Otherwise all of them.
  PaintingChoice painting = {};
};

// The numbers are used in the user interface.
enum class KeptSide { kBoth, kAbove, kBelow };

struct SplitRequest {
  Selection objects;
  Vec3d point;  // Of the plane, in the world.
  Vec3d normal{0, 0, 1};
  KeptSide kept = KeptSide::kBoth;
  std::vector<ObjectId> new_ids;  // Two for each of `objects`.
  PaintingChoice painting = {};
};

// Joins objects that lie against each other.
struct JoinRequest {
  InstanceId base;  // Stays, with its name, its place and its colors.
  std::vector<InstanceId> others;
  double largest_gap = 0.5;  // Between two of them, in millimeters.
  double largest_move = 0;   // How far corners at the edge of an opening may move to fit.
  ObjectId new_id{};         // For the result.
  PaintingChoice painting = {};
  // Openings by hand, numbered as in JoinEdges.
  PairingChoice choice = {};
  // Moves the others along the faces, so that holes that meet are in line.
  bool lines_up_holes = false;
};

// The edge of an opening in a surface, or of a hole in a flat face that is joined.
struct JoinEdge {
  std::vector<Vec3d> outline;  // In the world.
  InstanceId object;
  std::optional<std::size_t> partner = {};  // The one that it is joined with.
};
struct JoinEdges {
  bool are_openings = false;  // Otherwise holes.
  std::vector<JoinEdge> list;
};

// What was joined.
struct JoinReport {
  std::size_t joined_faces = 0;  // Pairs of flat faces, for solids.
  JoinEdges edges;
  bool has_ledges = false;      // Flat faces between the openings had to close them.
  double largest_shift_mm = 0;  // How far holes that meet are out of line.
  bool sizes_differ = false;    // Some holes that meet don't have the same size.
  // Triangles of the first part of the result.
  std::vector<std::uint32_t> added;
  std::vector<std::uint32_t> moved;  // A corner of them has moved to fit.
};

struct CombineError {
  enum class Kind {
    kNotSolid,
    kNothingLeft,
    kNoContact,  // So nothing would change.
    kTooLarge,
    kFailed,
    kCanceled,
    kCutterHasHoles,  // Which can't be a hole.
    kNoPartner,       // When joining: nothing of it is near enough to the others.
    kCrossing,        // The same: surfaces would pass through each other.
  };
  Kind kind = Kind::kFailed;
  // For kNotSolid, kNothingLeft, kCutterHasHoles and kNoPartner, which one it is about, if known.
  std::optional<ObjectId> object = {};
  JoinEdges edges = {};                     // When joining, also if it failed.
  std::vector<InstanceId> left_alone = {};  // As in CombineResult.
};

struct CombineResult {
  Scene scene;
  Selection changed;     // What came out of it.
  JoinReport join = {};  // Only for joining.
  // Only for subtracting from all, with the names of the scene before: what was cut, and what would
  // have been if it weren't hidden or locked. The latter may include some that aren't solid.
  std::vector<InstanceId> cut = {};
  std::vector<InstanceId> left_alone = {};
};

// A merged object is one part with the filament or the color of the base. When subtracting or
// intersecting, each part of the base is cut by itself. Negative parts count as holes, except those
// of the base, which stay what they are. Modifiers and supports of the base stay, and when merging,
// also those of the others.
[[nodiscard]] std::variant<CombineResult, CombineError> CombineObjects(
    const Scene& scene, const CombineRequest& request, SolidProgress& progress);

// Takes the cutters away from every other copy that they overlap. Each of those becomes an object
// of its own in the same place, cut like by CombineObjects(). What only touches them stays the
// same, as do hidden and locked copies.
[[nodiscard]] std::variant<CombineResult, CombineError> SubtractFromAll(
    const Scene& scene, const SubtractFromAllRequest& request, SolidProgress& progress);

// Joins solids at flat faces that look at each other, without a gap or a wall between them, so that
// holes that meet stay open. If a surface isn't closed, joins all of them at their openings
// instead, and nothing of what is inside is taken away. The result is one part, like after merging.
[[nodiscard]] std::variant<CombineResult, CombineError> JoinObjects(const Scene& scene,
                                                                    const JoinRequest& request,
                                                                    SolidProgress& progress);

// The scene of a joined result, with what is new or has moved in colors of its own.
[[nodiscard]] Scene WithJoinColors(const CombineResult& result, const Color& added,
                                   const Color& moved);

// Cuts the negative parts out of the normal ones, in all copies of the objects, which stay the same
// objects. The cut holes go. Objects without holes stay as they are.
[[nodiscard]] std::variant<CombineResult, CombineError> CutHoles(const Scene& scene,
                                                                 const CutHolesRequest& request,
                                                                 SolidProgress& progress);

// Cuts each part of the objects along a plane. Objects that it doesn't go through stay as they are.
[[nodiscard]] std::variant<CombineResult, CombineError> SplitObjects(const Scene& scene,
                                                                     const SplitRequest& request,
                                                                     SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_COMBINE_H_
