#include "core/document/paint_brush.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/geometry/nearest.h"

namespace mulciber {
namespace {

double SquareLength(const Vec3d& vector) { return Dot(vector, vector); }

double SquareFromLine(const Vec3d& point, const Vec3d& from, const Vec3d& to) {
  const Vec3d along = to - from;
  const double square = SquareLength(along);
  const double share = square > 0 ? std::clamp(Dot(point - from, along) / square, 0.0, 1.0) : 0;
  return SquareLength(point - (from + along * share));
}

double LongestSide(const Facet& corners) {
  return std::max({Length(corners[1] - corners[0]), Length(corners[2] - corners[1]),
                   Length(corners[0] - corners[2])});
}

}  // namespace

PaintStroke::PaintStroke(const Part& part, std::shared_ptr<const MeshFeatures> features,
                         const Matrix4& world, double radius_mm, std::size_t state)
    : mesh_(part.mesh),
      old_(part.surface),
      features_(std::move(features)),
      world_(world),
      radius_(radius_mm),
      // Finer than a printer can show, except for brushes that are wider than most objects.
      finest_(std::clamp(radius_mm / 20, 0.05, 0.2)),
      state_(state) {}

std::array<Vec3d, 3> PaintStroke::CornersOf(std::uint32_t triangle) const {
  const Triangle& vertices = mesh_->triangles()[triangle];
  return {world_.TransformPoint(ToDouble(mesh_->vertices()[vertices[0]])),
          world_.TransformPoint(ToDouble(mesh_->vertices()[vertices[1]])),
          world_.TransformPoint(ToDouble(mesh_->vertices()[vertices[2]]))};
}

void PaintStroke::MoveTo(const Spot& spot, bool is_apart) {
  const Spot from = last_ && !is_apart ? *last_ : spot;
  last_ = spot;
  const Ball ball{from.point, spot.point, radius_ * radius_};
  const Facet way = {ball.from, ball.to, ball.to};
  std::unordered_set<std::uint32_t> seen = {from.triangle, spot.triangle};
  std::vector<std::uint32_t> next(seen.begin(), seen.end());
  while (!next.empty()) {
    const std::uint32_t triangle = next.back();
    next.pop_back();
    if (NearestOf(CornersOf(triangle), way).Distance() > radius_) {
      continue;
    }
    Paint(triangle, ball);
    for (const std::uint32_t neighbor : features_->NeighborsOf(triangle)) {
      if (neighbor != MeshFeatures::kNoNeighbor && seen.insert(neighbor).second) {
        next.push_back(neighbor);
      }
    }
  }
}

void PaintStroke::Paint(std::uint32_t triangle, const Ball& ball) {
  const auto [entry, is_new] = changed_.try_emplace(triangle);
  if (is_new && old_) {
    const auto painted =
        std::ranges::lower_bound(old_->painted, triangle, {}, &SurfaceColors::Painted::triangle);
    if (painted != old_->painted.end() && painted->triangle == triangle) {
      entry->second = ReadPaintNode(old_->TextOf(*painted)).value_or(PaintNode());
    }
  }
  const Facet way = {ball.from, ball.to, ball.to};
  const PaintArea area = {
      .state = state_, .relation = [&](const Facet& corners) {
        const auto is_inside = [&](const Vec3d& corner) {
          return SquareFromLine(corner, ball.from, ball.to) <= ball.square_radius;
        };
        if (std::ranges::all_of(corners, is_inside)) {
          return PaintArea::Relation::kInside;
        }
        if (LongestSide(corners) <= finest_) {
          return is_inside((corners[0] + corners[1] + corners[2]) * (1.0 / 3))
                     ? PaintArea::Relation::kInside
                     : PaintArea::Relation::kOutside;
        }
        return NearestOf(corners, way).Distance() > radius_ ? PaintArea::Relation::kOutside
                                                            : PaintArea::Relation::kPartly;
      }};
  PaintInside(entry->second, CornersOf(triangle), area);
}

SurfaceColorsPtr PaintStroke::Result() const {
  SurfaceColors result;
  if (old_) {
    result.corners = old_->corners;
    if (state_ == 0) {
      // Painting that is taken away also uncovers colors of single triangles. Those go too, as with
      // a click, but only if the whole triangle was touched.
      std::erase_if(result.corners, [this](const SurfaceColors::Corners& item) {
        const auto changed = changed_.find(item.triangle);
        return changed != changed_.end() && changed->second.parts.empty();
      });
    }
  }
  const auto add = [&result](std::uint32_t triangle, std::string_view text) {
    result.painted.push_back(
        {triangle, static_cast<std::uint32_t>(text.size()), result.paint_text.size()});
    result.paint_text += text;
  };
  auto next = changed_.begin();
  const auto add_changed = [&] {
    if (!next->second.parts.empty() || next->second.state != 0) {
      add(next->first, WritePaintNode(next->second));
    }
    ++next;
  };
  if (old_) {
    for (const SurfaceColors::Painted& item : old_->painted) {
      while (next != changed_.end() && next->first < item.triangle) {
        add_changed();
      }
      if (next != changed_.end() && next->first == item.triangle) {
        add_changed();
      } else {
        add(item.triangle, old_->TextOf(item));
      }
    }
  }
  while (next != changed_.end()) {
    add_changed();
  }
  return result.empty() ? nullptr : std::make_shared<const SurfaceColors>(std::move(result));
}

}  // namespace mulciber
