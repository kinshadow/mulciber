#include "core/geometry/solids.h"

#include <manifold/manifold.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <exception>
#include <numeric>
#include <span>
#include <utility>

#include "core/geometry/joined_vertices.h"

namespace mulciber {

struct SolidProgress::Impl {
  manifold::ExecutionContext context;
  std::atomic<std::size_t> step = 0;
  std::atomic<std::size_t> step_count = 1;
  std::atomic<bool> has_started = false;
  std::atomic<double> fraction = 0;  // Until then.
};

namespace {

using manifold::Manifold;
using Kind = SolidError::Kind;

// Thrown and caught only in this file.
class SolidFailure : public std::exception {
 public:
  explicit SolidFailure(SolidError error) : error_(error) {}
  const char* what() const noexcept override { return "combining failed"; }
  const SolidError& error() const { return error_; }

 private:
  SolidError error_;
};

void Check(const Manifold& solid) {
  switch (solid.Status()) {
    case Manifold::Error::NoError:
      return;
    case Manifold::Error::Cancelled:
      throw SolidFailure({.kind = Kind::kCanceled});
    case Manifold::Error::ResultTooLarge:
      throw SolidFailure({.kind = Kind::kTooLarge});
    default:
      throw SolidFailure({.kind = Kind::kFailed});
  }
}

manifold::MeshGL ToMeshGl(std::span<const Vec3f> vertices, std::span<const Triangle> triangles,
                          std::uint32_t id) {
  manifold::MeshGL result;
  result.numProp = 3;
  result.vertProperties.reserve(vertices.size() * 3);
  for (const Vec3f& v : vertices) {
    result.vertProperties.insert(result.vertProperties.end(), {v.x, v.y, v.z});
  }
  result.triVerts.reserve(triangles.size() * 3);
  for (const Triangle& triangle : triangles) {
    result.triVerts.insert(result.triVerts.end(), triangle.begin(), triangle.end());
  }
  result.runIndex = {0, static_cast<std::uint32_t>(result.triVerts.size())};
  result.runOriginalID = {id};
  return result;
}

// `id` marks the triangles, so that they can be recognized in a result.
manifold::MeshGL ToMeshGl(const Mesh& mesh, std::uint32_t id, bool is_traced) {
  manifold::MeshGL result = ToMeshGl(mesh.vertices(), mesh.triangles(), id);
  if (is_traced) {
    result.faceID.resize(mesh.triangles().size());
    std::iota(result.faceID.begin(), result.faceID.end(), 0U);
  }
  return result;
}

// The same mesh, except that corners at the same position are one.
manifold::MeshGL JoinedMeshGl(const Mesh& mesh, std::uint32_t id, bool is_traced) {
  const std::vector<std::uint32_t> joined = JoinVertices(mesh.vertices());
  std::vector<Triangle> triangles;
  triangles.reserve(mesh.triangles().size());
  std::vector<std::uint32_t> numbers;
  for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
    const Triangle& triangle = mesh.triangles()[i];
    const Triangle now{joined[triangle[0]], joined[triangle[1]], joined[triangle[2]]};
    if (now[0] != now[1] && now[1] != now[2] && now[2] != now[0]) {
      triangles.push_back(now);
      numbers.push_back(i);
    }
  }
  manifold::MeshGL result = ToMeshGl(mesh.vertices(), triangles, id);
  if (is_traced) {
    result.faceID = std::move(numbers);
  }
  return result;
}

Manifold ToSolid(const PlacedMesh& placed, std::uint32_t id, std::size_t group,
                 SolidProgress& progress) {
  manifold::ExecutionContext& context = progress.impl().context;
  const Mesh& mesh = *placed.mesh;
  Manifold solid = context.FromMeshGL(ToMeshGl(mesh, id, placed.is_traced));
  if (solid.Status() == Manifold::Error::NotManifold) {
    // Files may give each triangle corners of its own.
    solid = context.FromMeshGL(JoinedMeshGl(mesh, id, placed.is_traced));
  }
  if (solid.Status() == Manifold::Error::Cancelled) {
    throw SolidFailure({.kind = Kind::kCanceled});
  }
  // One that is inside out has a negative volume.
  if (solid.Status() != Manifold::Error::NoError || solid.Volume() <= 0) {
    throw SolidFailure({.kind = Kind::kNotSolid, .group = group});
  }
  manifold::mat3x4 transform;
  for (int column = 0; column < 4; ++column) {
    for (int row = 0; row < 3; ++row) {
      transform[column][row] =
          placed.transform.at(static_cast<std::size_t>(row), static_cast<std::size_t>(column));
    }
  }
  return solid.Transform(transform);
}

// The mesh is null if there is nothing in it. The meshes that went in have `mesh_count` marks from
// `first_id` on, in their order. Triangles without one of these count as from the next mesh.
SolidMesh ToMesh(const Manifold& solid, std::uint32_t first_id, std::uint32_t mesh_count) {
  Check(solid);
  if (solid.IsEmpty()) {
    return {};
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
  std::vector<SolidTriangle> origins(triangles.size());
  for (std::size_t run = 0; run < output.runOriginalID.size(); ++run) {
    const std::uint32_t mesh = std::min(output.runOriginalID[run] - first_id, mesh_count);
    for (std::size_t i = output.runIndex[run] / 3; i < output.runIndex[run + 1] / 3; ++i) {
      // Empty if no mesh is traced.
      origins[i] = {mesh, output.faceID.empty() ? 0 : output.faceID[i]};
    }
  }
  Mesh::CreateResult mesh = Mesh::Create(std::move(vertices), std::move(triangles));
  if (!std::holds_alternative<MeshPtr>(mesh)) {
    throw SolidFailure({.kind = Kind::kFailed});
  }
  return {std::get<MeshPtr>(std::move(mesh)), std::move(origins)};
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

// Runs `work`, and turns exceptions into a SolidError.
template <typename Work>
auto WithoutThrowing(Work work) -> std::variant<decltype(work()), SolidError> {
  try {
    return work();
  } catch (const SolidFailure& failure) {
    return failure.error();
  } catch (const std::exception&) {
    return SolidError{.kind = Kind::kFailed};
  }
}

}  // namespace

SolidProgress::SolidProgress() : impl_(std::make_unique<Impl>()) {}

SolidProgress::~SolidProgress() = default;

void SolidProgress::Cancel() { impl_->context.Cancel(); }

bool SolidProgress::is_canceled() const { return impl_->context.Cancelled(); }

double SolidProgress::fraction() const {
  // The context says 1 before its first work.
  const double within =
      impl_->has_started ? std::clamp(impl_->context.Progress(), 0.0, 1.0) : impl_->fraction.load();
  return std::min(
      1.0, (static_cast<double>(impl_->step) + within) / static_cast<double>(impl_->step_count));
}

void SolidProgress::StartStep(std::size_t index, std::size_t count) {
  impl_->step_count = std::max<std::size_t>(count, 1);
  impl_->step = index;
  impl_->has_started = false;
  impl_->fraction = 0;
}

void SolidProgress::SetFraction(double fraction) {
  impl_->fraction = std::clamp(fraction, 0.0, 1.0);
}

std::variant<SolidMesh, SolidError> CombineGroups(const std::vector<SolidGroup>& groups,
                                                  BooleanOperation operation,
                                                  SolidProgress& progress) {
  return WithoutThrowing([&]() -> SolidMesh {
    std::uint32_t mesh_count = 0;
    for (const SolidGroup& group : groups) {
      mesh_count += static_cast<std::uint32_t>(group.added.size() + group.removed.size());
    }
    const std::uint32_t first_id = Manifold::ReserveIDs(mesh_count);
    std::uint32_t next_id = first_id;
    std::vector<Manifold> solids;
    solids.reserve(groups.size());
    for (std::size_t i = 0; i < groups.size(); ++i) {
      const auto merged = [&](const std::vector<PlacedMesh>& meshes) {
        std::vector<Manifold> parts;
        parts.reserve(meshes.size());
        for (const PlacedMesh& mesh : meshes) {
          parts.push_back(ToSolid(mesh, next_id++, i, progress));
        }
        return Manifold::BatchBoolean(parts, manifold::OpType::Add);
      };
      Manifold added = merged(groups[i].added);
      solids.push_back(groups[i].removed.empty() ? std::move(added)
                                                 : added - merged(groups[i].removed));
    }
    // Nothing was combined so far. This does it all.
    progress.impl().has_started = true;
    const Manifold result =
        Manifold::BatchBoolean(solids, ToOpType(operation)).WithContext(progress.impl().context);
    Check(result);
    return ToMesh(result, first_id, mesh_count);
  });
}

std::variant<SplitMesh, SolidError> SplitByPlane(const PlacedMesh& mesh, const Vec3d& point,
                                                 const Vec3d& normal, SolidProgress& progress) {
  return WithoutThrowing([&] {
    const std::uint32_t id = Manifold::ReserveIDs(1);
    const Manifold solid = ToSolid(mesh, id, 0, progress);
    const Vec3d unit = Normalized(normal);
    const auto [above, below] = solid.SplitByPlane({unit.x, unit.y, unit.z}, Dot(unit, point));
    if (progress.is_canceled()) {
      throw SolidFailure({.kind = Kind::kCanceled});
    }
    return SplitMesh{ToMesh(above, id, 1), ToMesh(below, id, 1)};
  });
}

}  // namespace mulciber
