#include "core/geometry/pieces.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <variant>

#include "core/geometry/joined_vertices.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

// Finds which vertices are connected.
class Groups {
 public:
  explicit Groups(std::size_t count) : parents_(count) {
    std::iota(parents_.begin(), parents_.end(), 0U);
  }
  std::uint32_t Find(std::uint32_t item) {
    while (parents_[item] != item) {
      parents_[item] = parents_[parents_[item]];
      item = parents_[item];
    }
    return item;
  }
  void Join(std::uint32_t a, std::uint32_t b) {
    a = Find(a);
    b = Find(b);
    parents_[std::max(a, b)] = std::min(a, b);
  }

 private:
  std::vector<std::uint32_t> parents_;
};

struct Shell {
  std::vector<std::uint32_t> triangles;
  Bounds bounds;
  double volume = 0;  // Negative if it is inside out, as a cavity is.
};

bool Contains(const Bounds& outer, const Bounds& inner) {
  return outer.minimum.x < inner.minimum.x && outer.minimum.y < inner.minimum.y &&
         outer.minimum.z < inner.minimum.z && outer.maximum.x > inner.maximum.x &&
         outer.maximum.y > inner.maximum.y && outer.maximum.z > inner.maximum.z;
}

// Whether `point` is inside a closed shell: a line from there goes through it an odd number of
// times.
bool IsInside(const Vec3d& point, const Mesh& mesh, const Shell& shell) {
  // Not along anything that models usually have.
  const Vec3d direction{0.5377, 0.3129, 0.7831};
  bool result = false;
  for (const std::uint32_t triangle : shell.triangles) {
    const Triangle& corners = mesh.triangles()[triangle];
    const Vec3d a = ToDouble(mesh.vertices()[corners[0]]);
    const Vec3d ab = ToDouble(mesh.vertices()[corners[1]]) - a;
    const Vec3d ac = ToDouble(mesh.vertices()[corners[2]]) - a;
    const Vec3d p = Cross(direction, ac);
    const double determinant = Dot(ab, p);
    if (determinant == 0) {
      continue;
    }
    const Vec3d from_a = point - a;
    const double u = Dot(from_a, p) / determinant;
    const Vec3d q = Cross(from_a, ab);
    const double v = Dot(direction, q) / determinant;
    if (u >= 0 && v >= 0 && u + v <= 1 && Dot(ac, q) / determinant > 0) {
      result = !result;
    }
  }
  return result;
}

std::vector<Shell> FindShells(const Mesh& mesh) {
  const std::vector<std::uint32_t> joined = JoinVertices(mesh.vertices());
  Groups groups(joined.size());
  for (const Triangle& triangle : mesh.triangles()) {
    groups.Join(joined[triangle[0]], joined[triangle[1]]);
    groups.Join(joined[triangle[0]], joined[triangle[2]]);
  }
  std::vector<std::uint32_t> shell_of(joined.size(), kNone);
  std::vector<Shell> result;
  const Vec3d middle = mesh.bounds().center();
  for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
    const Triangle& triangle = mesh.triangles()[i];
    const Vec3d a = ToDouble(mesh.vertices()[triangle[0]]);
    const Vec3d b = ToDouble(mesh.vertices()[triangle[1]]);
    const Vec3d c = ToDouble(mesh.vertices()[triangle[2]]);
    std::uint32_t& number = shell_of[groups.Find(joined[triangle[0]])];
    if (number == kNone) {
      number = static_cast<std::uint32_t>(result.size());
      result.push_back({{}, {a, a}, 0});
    }
    Shell& shell = result[number];
    shell.triangles.push_back(i);
    shell.bounds = shell.bounds.MergedWith({a, a}).MergedWith({b, b}).MergedWith({c, c});
    shell.volume += Dot(a - middle, Cross(b - middle, c - middle));
  }
  return result;
}

// The shell that a cavity is in, or nothing. `tests_left` limits how much work this may be.
std::optional<std::size_t> FindAround(const Mesh& mesh, const std::vector<Shell>& shells,
                                      const Shell& cavity, std::size_t& tests_left) {
  std::vector<std::size_t> candidates;
  for (std::size_t i = 0; i < shells.size(); ++i) {
    if (shells[i].volume > 0 && Contains(shells[i].bounds, cavity.bounds)) {
      candidates.push_back(i);
    }
  }
  std::ranges::stable_sort(candidates, {},
                           [&](std::size_t i) { return Length(shells[i].bounds.size()); });
  const Vec3d point = ToDouble(mesh.vertices()[mesh.triangles()[cavity.triangles.front()][0]]);
  for (const std::size_t i : candidates) {
    const std::size_t cost = shells[i].triangles.size();
    if (cost > tests_left) {
      return i;  // Likely enough.
    }
    tests_left -= cost;
    if (IsInside(point, mesh, shells[i])) {
      return i;
    }
  }
  return std::nullopt;
}

}  // namespace

std::vector<MeshPiece> SeparatePieces(const MeshPtr& mesh) {
  std::vector<Shell> shells = FindShells(*mesh);
  std::size_t tests_left = 100'000'000;
  std::vector<std::optional<std::size_t>> around(shells.size());
  for (std::size_t i = 0; i < shells.size(); ++i) {
    if (shells[i].volume < 0) {
      around[i] = FindAround(*mesh, shells, shells[i], tests_left);
    }
  }
  for (std::size_t i = 0; i < shells.size(); ++i) {
    if (const std::optional<std::size_t> outer = around[i]) {
      std::vector<std::uint32_t>& target = shells[*outer].triangles;
      const std::vector<std::uint32_t> added = std::exchange(shells[i].triangles, {});
      target.insert(target.end(), added.begin(), added.end());
    }
  }
  std::erase_if(shells, [](const Shell& shell) { return shell.triangles.empty(); });

  if (shells.size() == 1) {
    std::ranges::sort(shells.front().triangles);
    return {{mesh, std::move(shells.front().triangles)}};
  }
  std::vector<std::vector<std::uint32_t>> triangles;
  triangles.reserve(shells.size());
  for (Shell& shell : shells) {
    std::ranges::sort(shell.triangles);
    triangles.push_back(std::move(shell.triangles));
  }
  return MakePieces(*mesh, std::move(triangles));
}

std::vector<MeshPiece> MakePieces(const Mesh& mesh,
                                  std::vector<std::vector<std::uint32_t>> triangles) {
  std::vector<MeshPiece> result;
  std::vector<std::uint32_t> new_numbers(mesh.vertices().size(), kNone);
  result.reserve(triangles.size());
  for (std::vector<std::uint32_t>& chosen : triangles) {
    std::vector<Vec3f> vertices;
    std::vector<Triangle> own_triangles;
    std::vector<std::uint32_t> used;
    own_triangles.reserve(chosen.size());
    for (const std::uint32_t number : chosen) {
      Triangle triangle = mesh.triangles()[number];
      for (std::uint32_t& corner : triangle) {
        std::uint32_t& new_number = new_numbers[corner];
        if (new_number == kNone) {
          new_number = static_cast<std::uint32_t>(vertices.size());
          vertices.push_back(mesh.vertices()[corner]);
          used.push_back(corner);
        }
        corner = new_number;
      }
      own_triangles.push_back(triangle);
    }
    for (const std::uint32_t corner : used) {
      new_numbers[corner] = kNone;
    }
    // Can't fail, since it is a part of a mesh.
    result.push_back(
        {std::get<MeshPtr>(Mesh::Create(std::move(vertices), std::move(own_triangles))),
         std::move(chosen)});
  }
  return result;
}

}  // namespace mulciber
