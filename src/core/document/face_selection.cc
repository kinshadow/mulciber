#include "core/document/face_selection.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace mulciber {
namespace {

const Object* Find(const Scene& scene, const PartPlace& place) {
  const auto object = std::ranges::find(scene.objects, place.object, &Object::id);
  return object != scene.objects.end() && place.part < object->parts.size() ? &*object : nullptr;
}

Facet FacetOf(const Mesh& mesh, std::uint32_t triangle, const Matrix4& world) {
  Facet result;
  const Triangle& corners = mesh.triangles()[triangle];
  for (std::size_t i = 0; i < result.size(); ++i) {
    result.at(i) = world.TransformPoint(ToDouble(mesh.vertices()[corners.at(i)]));
  }
  return result;
}

}  // namespace

std::size_t FaceSelection::count() const {
  std::size_t result = 0;
  for (const auto& [place, faces] : parts_) {
    result += faces.triangles.size();
  }
  return result;
}

bool FaceSelection::Contains(const PartPlace& place, std::uint32_t triangle) const {
  const auto found = parts_.find(place);
  return found != parts_.end() && std::ranges::binary_search(found->second.triangles, triangle);
}

void FaceSelection::Toggle(const Scene& scene, const PartPlace& place,
                           std::span<const std::uint32_t> triangles) {
  const Object* const object = Find(scene, place);
  if (object == nullptr || triangles.empty() ||
      triangles.back() >= object->parts[place.part].mesh->triangles().size()) {
    return;
  }
  Faces& faces = parts_[place];
  if (faces.mesh != object->parts[place.part].mesh) {
    faces = {object->parts[place.part].mesh, {}};
  }
  std::vector<std::uint32_t> result;
  if (std::ranges::includes(faces.triangles, triangles)) {
    std::ranges::set_difference(faces.triangles, triangles, std::back_inserter(result));
  } else {
    std::ranges::set_union(faces.triangles, triangles, std::back_inserter(result));
  }
  faces.triangles = std::move(result);
  if (faces.triangles.empty()) {
    parts_.erase(place);
  }
}

bool FaceSelection::KeepOnly(const Scene& scene) {
  return std::erase_if(parts_, [&scene](const auto& entry) {
           const Object* const object = Find(scene, entry.first);
           return object == nullptr || object->parts[entry.first.part].mesh != entry.second.mesh;
         }) > 0;
}

double FaceSelection::Area(const Scene& scene) const {
  double result = 0;
  for (const auto& [place, faces] : parts_) {
    const Object* const object = Find(scene, place);
    if (object == nullptr || object->instances.empty()) {
      continue;
    }
    const Matrix4 world =
        scene.WorldTransform(object->instances.front()) * object->parts[place.part].transform;
    for (const std::uint32_t triangle : faces.triangles) {
      const Facet facet = FacetOf(*faces.mesh, triangle, world);
      result += Length(Cross(facet[1] - facet[0], facet[2] - facet[0])) / 2;
    }
  }
  return result;
}

std::vector<Facet> FaceSelection::Facets(const Scene& scene, const Selection& hidden) const {
  std::vector<Facet> result;
  for (const auto& [place, faces] : parts_) {
    const Object* const object = Find(scene, place);
    if (object == nullptr) {
      continue;
    }
    for (std::size_t copy = 0; copy < object->instances.size(); ++copy) {
      if (hidden.contains({place.object, copy})) {
        continue;
      }
      const Matrix4 world =
          scene.WorldTransform(object->instances[copy]) * object->parts[place.part].transform;
      for (const std::uint32_t triangle : faces.triangles) {
        result.push_back(FacetOf(*faces.mesh, triangle, world));
      }
    }
  }
  return result;
}

std::vector<ObjectId> FaceSelection::Objects() const {
  std::vector<ObjectId> result;
  for (const auto& [place, faces] : parts_) {
    if (result.empty() || result.back() != place.object) {
      result.push_back(place.object);
    }
  }
  return result;
}

Scene FaceSelection::Colored(const Scene& scene, const ColorChoice& choice) const {
  Scene result = scene;
  for (const auto& [place, faces] : parts_) {
    result = WithTrianglesColored(result, place.object, place.part, faces.triangles, choice);
  }
  return result;
}

}  // namespace mulciber
