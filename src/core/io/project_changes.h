#ifndef MULCIBER_CORE_IO_PROJECT_CHANGES_H_
#define MULCIBER_CORE_IO_PROJECT_CHANGES_H_

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/document/document.h"
#include "core/io/project_index.h"

namespace mulciber {

// Something that saving loses or only approximates.
struct SaveNote {
  enum class Kind {
    kSlicing,         // The G-code of a plate no longer fits, so it is removed.
    kPainting,        // Of an object whose shape was changed.
    kHeightSettings,  // Settings for certain heights and places, for the same reason.
    kText,            // Text or a drawing that Bambu Studio could edit is now a plain shape.
    kCutLink,         // Bambu Studio no longer knows that the object is part of a cut one.
    kObjectSettings,  // Print settings of an object that is now part of a group.
    kNewFilaments,    // The file has no place for filaments from another one.
    kLeftOutParts,    // Such as holes, which only a Bambu Studio project can have.
    kUncutParts,      // The same in a file of Mulciber, which keeps them, but only for itself.
    kFilaments,       // For the same reason, colors take their place.
  };

  Kind kind = Kind::kSlicing;
  std::string object;     // Its name, or empty if it is about more than one.
  std::size_t plate = 0;  // Only for kSlicing.

  friend auto operator<=>(const SaveNote&, const SaveNote&) = default;
};

// What the user should know before `scene` is saved, but not what `saved_scene` had already lost.
// `index` is null for a document that has no file from another program.
std::vector<SaveNote> NotesFor(const Scene& scene, const Scene& saved_scene,
                               const ProjectIndex* index);

// Which things of a document are which in its file. Nothing for new ones. Never gives the same one
// of the file twice, so if something was duplicated or cut, the first continues as the old one.
struct ProjectMatches {
  struct Copy {
    std::size_t object = 0;  // Indices into ProjectIndex::scene.
    std::size_t index = 0;
  };

  std::vector<std::optional<std::size_t>> objects;
  std::vector<std::vector<std::optional<Copy>>> copies;  // Of each object.
};

ProjectMatches Match(const Scene& scene, const ProjectIndex& index);

// True if an object from a file still has all of the parts that it had there, in the same place.
bool HasOriginalShape(const Object& object);

// True if a part refers to filaments that the file doesn't have. That comes from pasting. Painting
// counts as such if it may.
bool NeedsNewFilaments(const Part& part, const Scene& scene, const ProjectIndex& index);

// Which plate of the file each plate of a document is. Nothing for new ones.
std::vector<std::optional<std::size_t>> MatchPlates(const Scene& scene, const ProjectIndex& index);

// A Bambu Studio project always has the plate of its own printer. Showing it with another one only
// changes the scene.
[[nodiscard]] Scene WithBedOfFile(const Scene& scene, const ProjectIndex& index);

// The plate that each copy of each object is on. It counts as on the one that the file says until
// it is moved.
std::vector<std::vector<std::size_t>> PlatesOf(const Scene& scene, const ProjectIndex& index);

// Bambu Studio cuts a negative part only out of the parts before it, though it always shows it. So
// holes go after the last normal part of their object. Objects where they are already stay the
// same.
[[nodiscard]] Scene WithHolesAfterParts(Scene scene);

// The plates of `scene` and of the file on which something would be printed in another way than on
// the one with the same number in the other.
std::set<std::size_t> ChangedPlates(const Scene& scene, const ProjectIndex& index);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PROJECT_CHANGES_H_
