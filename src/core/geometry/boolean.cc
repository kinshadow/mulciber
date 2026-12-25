#include "core/geometry/boolean.h"

#include <manifold/manifold.h>

#include <cstddef>
#include <exception>
#include <utility>

namespace mulciber {
namespace {

using manifold::Manifold;

// `id` marks the triangles, so that they can be recognized in a result.
Manifold ToManifold(const Mesh& mesh, std::uint32_t id) {
  manifold::MeshGL input;
  input.numProp = 3;
  input.vertProperties.reserve(mesh.vertices().size() * 3);
  for (const Vec3f& v : mesh.vertices()) {
    input.vertProperties.insert(input.vertProperties.end(), {v.x, v.y, v.z});
  }
  input.triVerts.reserve(mesh.triangles().size() * 3);
  input.faceID.reserve(mesh.triangles().size());
  std::uint32_t index = 0;
  for (const Triangle& triangle : mesh.triangles()) {
    input.triVerts.insert(input.triVerts.end(), triangle.begin(), triangle.end());
    input.faceID.push_back(index++);
  }
  input.runIndex = {0, static_cast<std::uint32_t>(input.triVerts.size())};
  input.runOriginalID = {id};
  return Manifold(input);
}

std::variant<BooleanResult, BooleanError> FromManifold(const Manifold& solid,
                                                       std::uint32_t second_id) {
  if (solid.Status() != Manifold::Error::NoError) {
    return solid.Status() == Manifold::Error::ResultTooLarge ? BooleanError::kTooLarge
                                                             : BooleanError::kFailed;
  }
  if (solid.IsEmpty()) {
    return BooleanResult{};
  }
  const manifold::MeshGL output = solid.GetMeshGL();

  std::vector<Vec3f> vertices;
  vertices.reserve(output.NumVert());
  for (std::size_t i = 0; i < output.vertProperties.size(); i += output.numProp) {
    vertices.push_back(
        {output.vertProperties[i], output.vertProperties[i + 1], output.vertProperties[i + 2]});
  }
  std::vector<Triangle> triangles;
  triangles.reserve(output.NumTri());
  for (std::size_t i = 0; i < output.triVerts.size(); i += 3) {
    triangles.push_back({output.triVerts[i], output.triVerts[i + 1], output.triVerts[i + 2]});
  }
  std::vector<TriangleOrigin> origins(triangles.size());
  for (std::size_t run = 0; run < output.runOriginalID.size(); ++run) {
    for (std::size_t i = output.runIndex[run] / 3; i < output.runIndex[run + 1] / 3; ++i) {
      origins[i] = {output.runOriginalID[run] == second_id, output.faceID[i]};
    }
  }

  Mesh::CreateResult mesh = Mesh::Create(std::move(vertices), std::move(triangles));
  if (!std::holds_alternative<MeshPtr>(mesh)) {
    return BooleanError::kFailed;
  }
  return BooleanResult{std::get<MeshPtr>(std::move(mesh)), std::move(origins)};
}

manifold::OpType ToOpType(BooleanOperation operation) {
  switch (operation) {
    case BooleanOperation::kMerge:
      return manifold::OpType::Add;
    case BooleanOperation::kSubtract:
      return manifold::OpType::Subtract;
    case BooleanOperation::kIntersect:
      return manifold::OpType::Intersect;
  }
  return manifold::OpType::Add;
}

}  // namespace

std::variant<BooleanResult, BooleanError> Combine(const Mesh& first, const Mesh& second,
                                                  BooleanOperation operation) {
  try {
    const std::uint32_t ids = Manifold::ReserveIDs(2);
    const Manifold a = ToManifold(first, ids);
    if (a.Status() != Manifold::Error::NoError) {
      return BooleanError::kFirstNotSolid;
    }
    const Manifold b = ToManifold(second, ids + 1);
    if (b.Status() != Manifold::Error::NoError) {
      return BooleanError::kSecondNotSolid;
    }
    return FromManifold(a.Boolean(b, ToOpType(operation)), ids + 1);
  } catch (const std::exception&) {
    return BooleanError::kFailed;
  }
}

std::optional<double> SolidVolume(const Mesh& mesh) {
  try {
    const Manifold solid = ToManifold(mesh, Manifold::ReserveIDs(1));
    if (solid.Status() != Manifold::Error::NoError) {
      return std::nullopt;
    }
    return solid.Volume();
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

}  // namespace mulciber
