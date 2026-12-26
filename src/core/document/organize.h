#ifndef MULCIBER_CORE_DOCUMENT_ORGANIZE_H_
#define MULCIBER_CORE_DOCUMENT_ORGANIZE_H_

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/document/document.h"

namespace mulciber {

// What the list of objects is for: groups, names, order, hiding and locking.

struct Regrouped {
  Scene scene;
  Selection changed;  // What came out of it.
};

// Makes one object of several copies, with all of their parts in the same place as before. It takes
// the place of the first. Nothing if there are fewer than two.
[[nodiscard]] std::optional<Regrouped> Grouped(const Scene& scene,
                                               const std::vector<InstanceId>& copies,
                                               const std::string& name, ObjectId new_id);

// True if an object has more than one part that is printed by itself.
[[nodiscard]] bool IsGroup(const Object& object);

// Makes an object of each normal part of the selected copies. Other parts, such as holes and
// modifiers, go with every one that they touch. Nothing if there is no group among them.
[[nodiscard]] std::optional<Regrouped> Ungrouped(const Scene& scene, const Selection& selection,
                                                 const std::function<ObjectId()>& new_id);

// The disconnected pieces of a part, by object and number of the part. They keep their painting.
using PartPieces = std::map<std::pair<ObjectId, std::size_t>, std::vector<Part>>;
// Of the normal parts of the selected objects. May take long, and can run in any thread.
[[nodiscard]] PartPieces FindPieces(const Scene& scene, const Selection& selection);

// Like Ungrouped(), but makes an object of each piece. `pieces` are those of the same scene.
[[nodiscard]] std::optional<Regrouped> Separated(const Scene& scene, const Selection& selection,
                                                 const PartPieces& pieces,
                                                 const std::function<ObjectId()>& new_id);

// Names an object, or one of its parts. An object with one part has the same name as that.
[[nodiscard]] Scene Renamed(const Scene& scene, ObjectId object, std::optional<std::size_t> part,
                            const std::string& name);

// Moves an object in the list to where `target` is, which makes room.
[[nodiscard]] Scene MovedInList(const Scene& scene, ObjectId object, ObjectId target);

[[nodiscard]] Scene WithHidden(const Scene& scene, const Selection& selection, bool is_hidden);
[[nodiscard]] Scene WithLocked(const Scene& scene, const Selection& selection, bool is_locked);

// Every copy in the scene.
[[nodiscard]] Selection AllCopies(const Scene& scene);

// The same copies in another version of the scene, where others may have been added or removed.
// Without those that aren't there any more, or have moved while their number changed.
[[nodiscard]] Selection SameCopies(const Scene& scene, const Selection& copies, const Scene& other);

// True if both scenes would be saved as the same file. Which copies are hidden or locked isn't
// saved.
[[nodiscard]] bool SameWhenSaved(const Scene& a, const Scene& b);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_ORGANIZE_H_
