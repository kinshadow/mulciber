#include "core/document/saved_selection.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <set>
#include <utility>

namespace mulciber {
namespace {

using Place = std::array<float, 3>;

Place PlaceOf(const MeshElements& elements, std::uint32_t vertex) {
  const Vec3f position = elements.Position(vertex);
  // Adding zero makes the two zeros one.
  return {position.x + 0.0F, position.y + 0.0F, position.z + 0.0F};
}

// The same for triangles that only start with another corner.
Triangle FromLowest(const Triangle& triangle) {
  const auto& [a, b, c] = triangle;
  if (a < b && a < c) {
    return triangle;
  }
  return b < c ? Triangle{b, c, a} : Triangle{c, a, b};
}

// For each new vertex, which one it was, or kNone. Of those that are only known by their place,
// finds those of `set`.
std::vector<std::uint32_t> OldVertices(const ElementSet& set, const MeshElements& before,
                                       const MeshElements& after,
                                       std::span<const TriangleSource> sources) {
  std::vector<std::uint32_t> result(after.CountOf(ElementKind::kVertex), MeshElements::kNone);
  for (std::size_t i = 0; i < sources.size(); ++i) {
    if (sources[i].triangle != TriangleSource::kNew && !sources[i].is_changed) {
      for (std::size_t k = 0; k < 3; ++k) {
        result[after.triangles()[i].at(k)] = before.triangles()[sources[i].triangle].at(k);
      }
    }
  }
  std::map<Place, std::uint32_t> places;
  for (const std::uint32_t vertex : before.Converted(set, ElementKind::kVertex).Elements()) {
    places.emplace(PlaceOf(before, vertex), vertex);
  }
  for (std::uint32_t i = 0; i < result.size(); ++i) {
    if (result[i] == MeshElements::kNone) {
      const auto found = places.find(PlaceOf(after, i));
      if (found != places.end()) {
        result[i] = found->second;
      }
    }
  }
  return result;
}

ElementSet CarriedTriangles(const ElementSet& triangles, const MeshElements& before,
                            const MeshElements& after, std::span<const TriangleSource> sources) {
  ElementSet result = after.None(ElementKind::kTriangle);
  if (!sources.empty()) {
    for (std::size_t i = 0; i < sources.size(); ++i) {
      const std::uint32_t source = sources[i].triangle;
      result.Set(i, source != TriangleSource::kNew && triangles.Contains(source));
    }
    return result;
  }
  const std::vector<std::uint32_t> old = OldVertices(triangles, before, after, sources);
  std::set<Triangle> wanted;
  for (const std::uint32_t triangle : triangles.Elements()) {
    wanted.insert(FromLowest(before.triangles()[triangle]));
  }
  for (std::size_t i = 0; i < result.size(); ++i) {
    const auto& [a, b, c] = after.triangles()[i];
    const Triangle was = {old[a], old[b], old[c]};
    result.Set(i, std::ranges::find(was, MeshElements::kNone) == was.end() &&
                      wanted.contains(FromLowest(was)));
  }
  return result;
}

}  // namespace

ElementSet CarriedOver(const ElementSet& set, const MeshElements& before, const MeshElements& after,
                       std::span<const TriangleSource> sources) {
  if (sources.size() != after.triangles().size()) {
    sources = {};
  }
  ElementSet result = after.None(set.kind());
  if (set.empty()) {
    return result;
  }
  switch (set.kind()) {
    case ElementKind::kVertex: {
      const std::vector<std::uint32_t> old = OldVertices(set, before, after, sources);
      for (std::size_t i = 0; i < old.size(); ++i) {
        result.Set(i, old[i] != MeshElements::kNone && set.Contains(old[i]));
      }
      return result;
    }
    case ElementKind::kEdge: {
      const std::vector<std::uint32_t> old = OldVertices(set, before, after, sources);
      for (std::size_t i = 0; i < after.edges().size(); ++i) {
        const auto& [a, b] = after.edges()[i];
        const MeshElements::Edge was = {std::min(old[a], old[b]), std::max(old[a], old[b])};
        const auto found = std::ranges::lower_bound(before.edges(), was);
        result.Set(i, found != before.edges().end() && *found == was &&
                          set.Contains(static_cast<std::size_t>(found - before.edges().begin())));
      }
      return result;
    }
    default:
      return after.Converted(
          CarriedTriangles(before.Converted(set, ElementKind::kTriangle), before, after, sources),
          set.kind());
  }
}

std::vector<SavedSelection> CarriedOver(std::vector<SavedSelection> saved,
                                        const MeshElements& before, const MeshElements& after,
                                        std::span<const TriangleSource> sources) {
  constexpr std::size_t kMost = 30;
  for (SavedSelection& one : saved) {
    std::erase_if(one.earlier, [&before](const SavedSelection::Earlier& earlier) {
      const MeshPtr mesh = earlier.mesh.lock();
      return !mesh || mesh == before.mesh();
    });
    if (one.earlier.size() == kMost) {
      one.earlier.erase(one.earlier.begin());
    }
    one.earlier.push_back(
        {.mesh = before.mesh(), .kind = one.elements.kind(), .elements = one.elements.Elements()});
    const auto known =
        std::ranges::find_if(one.earlier, [&after](const SavedSelection::Earlier& earlier) {
          return earlier.mesh.lock() == after.mesh();
        });
    if (known == one.earlier.end()) {
      one.elements = CarriedOver(one.elements, before, after, sources);
      continue;
    }
    one.elements = after.None(known->kind);
    for (const std::uint32_t element : known->elements) {
      one.elements.Set(element, true);
    }
  }
  return saved;
}

}  // namespace mulciber
