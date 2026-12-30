#include "core/document/mesh_extract.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <iterator>
#include <map>
#include <new>
#include <numeric>
#include <utility>

#include "core/document/object_operation.h"
#include "core/geometry/pieces.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = MeshElements::kNone;

// For each triangle, the number of its group, or kNone if it isn't chosen. Triangles belong
// together as in a shell: by edges with exactly two of them. The second is the number of groups.
std::pair<std::vector<std::uint32_t>, std::size_t> GroupsOf(const MeshElements& elements,
                                                            const ElementSet& chosen,
                                                            bool divides) {
  std::vector<std::uint32_t> result(chosen.size(), kNone);
  if (!divides) {
    for (std::size_t i = 0; i < chosen.size(); ++i) {
      if (chosen.Contains(i)) {
        result[i] = 0;
      }
    }
    return {std::move(result), 1};
  }
  std::vector<std::uint32_t> parents(chosen.size());
  std::iota(parents.begin(), parents.end(), 0U);
  const auto find = [&parents](std::uint32_t triangle) {
    while (parents[triangle] != triangle) {
      parents[triangle] = parents[parents[triangle]];
      triangle = parents[triangle];
    }
    return triangle;
  };
  std::vector<std::uint32_t> first(elements.edges().size(), kNone);
  for (std::uint32_t i = 0; i < chosen.size(); ++i) {
    if (!chosen.Contains(i)) {
      continue;
    }
    for (const std::uint32_t edge : elements.EdgesOf(i)) {
      if (edge == kNone || elements.TriangleCountOf(edge) != 2) {
        continue;
      }
      if (first[edge] == kNone) {
        first[edge] = i;
      } else {
        const std::uint32_t a = find(first[edge]);
        const std::uint32_t b = find(i);
        parents[std::max(a, b)] = std::min(a, b);
      }
    }
  }
  std::uint32_t count = 0;
  for (std::uint32_t i = 0; i < chosen.size(); ++i) {
    if (chosen.Contains(i)) {
      const std::uint32_t root = find(i);
      result[i] = root == i ? count++ : result[root];
    }
  }
  return {std::move(result), count};
}

// For each edge, whether it has triangles of different groups, so that taking them apart opens it.
std::vector<std::uint8_t> CutEdges(const MeshElements& elements,
                                   const std::vector<std::uint32_t>& groups) {
  std::vector<std::uint8_t> result(elements.edges().size(), 0);
  std::vector<std::uint32_t> first(elements.edges().size(), kNone);
  for (std::uint32_t i = 0; i < groups.size(); ++i) {
    for (const std::uint32_t edge : elements.EdgesOf(i)) {
      if (edge == kNone) {
        continue;
      }
      if (first[edge] == kNone) {
        first[edge] = i;
      } else if (groups[first[edge]] != groups[i]) {
        result[edge] = 1;
      }
    }
  }
  return result;
}

// Ends Extract() from the inside.
struct Failure {
  ObjectChangeError error;
};

class Maker {
 public:
  Maker(const Part& part, const MeshElements& elements, std::vector<std::uint8_t> cut_edges,
        ObjectOperationContext& context)
      : part_(part), elements_(elements), cut_edges_(std::move(cut_edges)), context_(context) {}

  // Closes the openings if there are cut edges. What is made last gets the same surfaces as all
  // before it, from the other side, so that they fit together.
  Part Make(MeshPiece piece, bool is_last) {
    std::vector<TriangleSource> sources;
    sources.reserve(piece.triangles.size());
    for (const std::uint32_t triangle : piece.triangles) {
      sources.push_back({triangle, false});
    }
    if (const std::vector<Edge> edges = OpenedEdges(piece); !edges.empty()) {
      if (is_last) {
        AddCaps(edges, piece, sources);
      }
      Fill(edges, piece, sources);
    }
    Part result = part_;
    result.mesh = std::move(piece.mesh);
    result.ForgetSettings();
    CarryOver(result, part_, sources);
    return result;
  }

 private:
  using Edge = std::array<std::uint32_t, 2>;  // By the vertices of a piece.

  std::vector<Edge> OpenedEdges(const MeshPiece& piece) const {
    std::vector<Edge> result;
    if (cut_edges_.empty()) {
      return result;
    }
    for (std::uint32_t i = 0; i < piece.triangles.size(); ++i) {
      const auto& edges = elements_.EdgesOf(piece.triangles[i]);
      for (std::size_t k = 0; k < 3; ++k) {
        if (edges.at(k) != kNone && cut_edges_[edges.at(k)] != 0) {
          const Triangle& corners = piece.mesh->triangles()[i];
          result.push_back({corners.at(k), corners.at((k + 1) % 3)});
        }
      }
    }
    return result;
  }

  void AddCaps(const std::vector<Edge>& edges, MeshPiece& piece,
               std::vector<TriangleSource>& sources) const {
    std::vector<Vec3f> vertices(piece.mesh->vertices().begin(), piece.mesh->vertices().end());
    std::vector<Triangle> triangles(piece.mesh->triangles().begin(), piece.mesh->triangles().end());
    std::map<std::array<float, 3>, std::uint32_t> numbers;  // By position.
    for (const Edge& edge : edges) {
      for (const std::uint32_t vertex : edge) {
        const Vec3f& place = vertices[vertex];
        numbers.insert({{place.x, place.y, place.z}, vertex});
      }
    }
    for (const std::array<Vec3f, 3>& cap : caps_) {
      Triangle triangle{};
      for (std::size_t i = 0; i < 3; ++i) {
        const Vec3f& place = cap.at(2 - i);
        const auto [found, is_new] = numbers.insert(
            {{place.x, place.y, place.z}, static_cast<std::uint32_t>(vertices.size())});
        if (is_new) {
          vertices.push_back(place);
        }
        triangle.at(i) = found->second;
      }
      triangles.push_back(triangle);
      sources.push_back({});
    }
    auto made = Mesh::Create(std::move(vertices), std::move(triangles));
    if (!std::holds_alternative<MeshPtr>(made)) {
      throw Failure{ObjectChangeError::kFailed};
    }
    piece.mesh = std::get<MeshPtr>(std::move(made));
  }

  // Only the openings that have some of the edges.
  void Fill(const std::vector<Edge>& edges, MeshPiece& piece,
            std::vector<TriangleSource>& sources) {
    const MeshOperation* const fill = FindOperation("fill_holes");
    if (fill == nullptr) {
      throw Failure{ObjectChangeError::kNotInThisBuild};
    }
    const auto run = fill->Run(*piece.mesh, {.triangles = {}, .edges = edges}, {}, context_);
    if (const auto* error = std::get_if<OperationError>(&run)) {
      throw Failure{ErrorFor(*error)};
    }
    const auto& done = std::get<OperationResult>(run);
    if (!done.mesh) {
      return;
    }
    std::vector<TriangleSource> all;
    all.reserve(done.sources.size());
    for (std::size_t i = 0; i < done.sources.size(); ++i) {
      if (done.sources[i].triangle != TriangleSource::kNew) {
        all.push_back(sources[done.sources[i].triangle]);
        continue;
      }
      all.push_back({});
      std::array<Vec3f, 3>& cap = caps_.emplace_back();
      for (std::size_t k = 0; k < 3; ++k) {
        cap.at(k) = done.mesh->vertices()[done.mesh->triangles()[i].at(k)];
      }
    }
    piece.mesh = done.mesh;
    sources = std::move(all);
  }

  const Part& part_;
  const MeshElements& elements_;
  std::vector<std::uint8_t> cut_edges_;
  ObjectOperationContext& context_;
  std::vector<std::array<Vec3f, 3>> caps_;  // All that were made to close something.
};

}  // namespace

std::variant<ExtractedParts, ObjectChangeError> Extract(
    const Part& part, const MeshElements& elements, const ElementSet& triangles,
    const ExtractOptions& options, SolidProgress& progress, MemoryBudget& memory) {
  if (triangles.empty() || (!options.keeps_original && triangles.count() == triangles.size())) {
    return ObjectChangeError::kNothingLeft;
  }
  try {
    progress.StartStep(0, 1);
    ObjectOperationContext context(memory, progress);
    const auto [groups, count] = GroupsOf(elements, triangles, options.divides);
    if (count > ExtractedParts::kMost) {
      return ObjectChangeError::kTooMany;
    }
    std::vector<std::vector<std::uint32_t>> lists(count);
    std::vector<std::uint32_t> rest;
    for (std::uint32_t i = 0; i < groups.size(); ++i) {
      if (groups[i] != kNone) {
        lists[groups[i]].push_back(i);
      } else if (!options.keeps_original) {
        rest.push_back(i);
      }
    }
    if (!options.keeps_original) {
      lists.push_back(std::move(rest));
    }
    std::vector<MeshPiece> pieces = MakePieces(*part.mesh, std::move(lists));
    Maker maker(part, elements,
                options.closes ? CutEdges(elements, groups) : std::vector<std::uint8_t>(), context);
    ExtractedParts result;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (progress.is_canceled()) {
        return ObjectChangeError::kCanceled;
      }
      Part made = maker.Make(std::move(pieces[i]), i == count);
      if (i < count) {
        result.pieces.push_back(std::move(made));
      } else {
        result.rest = std::move(made);
      }
    }
    return result;
  } catch (const Failure& failure) {
    return failure.error;
  } catch (const std::bad_alloc&) {
    return ObjectChangeError::kOutOfMemory;
  } catch (const std::exception&) {
    return ObjectChangeError::kFailed;
  }
}

Scene WithExtracted(const Scene& scene, const EditedPart& place, ExtractedParts extracted,
                    bool as_parts, const std::string& name,
                    const std::function<ObjectId()>& new_id) {
  Scene result = scene;
  const auto object = std::ranges::find(result.objects, place.copy.object, &Object::id);
  const auto part = object->parts.begin() + static_cast<std::ptrdiff_t>(place.part);
  if (extracted.rest) {
    *part = *std::move(extracted.rest);
  }
  if (as_parts) {
    for (Part& piece : extracted.pieces) {
      piece.name = name;
    }
    object->parts.insert(part + 1, std::make_move_iterator(extracted.pieces.begin()),
                         std::make_move_iterator(extracted.pieces.end()));
    return result;
  }
  std::vector<Object> added;
  for (Part& piece : extracted.pieces) {
    Object& own = added.emplace_back();
    own.id = new_id();
    own.name = name;
    own.file_data = piece.former_object ? piece.former_object : object->file_data;
    for (Instance instance : object->instances) {
      instance.transform = instance.transform * piece.transform;
      own.instances.push_back(std::move(instance));
    }
    piece.name = name;
    piece.transform = Matrix4();
    piece.former_object = nullptr;
    // An object must have something that is printed.
    piece.role = PartRole::kNormal;
    own.parts.push_back(std::move(piece));
  }
  result.objects.insert(object + 1, std::make_move_iterator(added.begin()),
                        std::make_move_iterator(added.end()));
  return result;
}

}  // namespace mulciber
