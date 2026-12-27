#include "core/document/plates.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <utility>
#include <vector>

#include "core/document/arrange.h"

namespace mulciber {
namespace {

constexpr double kToleranceMm = 0.01;

struct Range {
  double from = std::numeric_limits<double>::infinity();
  double to = -std::numeric_limits<double>::infinity();

  void Add(double value) {
    from = std::min(from, value);
    to = std::max(to, value);
  }
};

using Corners = std::array<Vec3d, 3>;

// How far a triangle goes along x between two values of y, seen from above.
Range WidthBetween(const Corners& triangle, double low, double high) {
  Range result;
  for (std::size_t i = 0; i < 3; ++i) {
    const Vec3d& a = triangle.at(i);
    const Vec3d& b = triangle.at((i + 1) % 3);
    if (a.y >= low && a.y <= high) {
      result.Add(a.x);
    }
    for (const double y : {low, high}) {
      if ((a.y < y) != (b.y < y)) {
        result.Add(a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y));
      }
    }
  }
  return result;
}

// Calls `use` with every triangle that will be printed, until it returns false.
template <typename Use>
void ForEachTriangle(const Object& object, const Matrix4& matrix, Use use) {
  std::vector<Vec3d> points;
  for (const Part& part : object.parts) {
    if (part.role != PartRole::kNormal) {
      continue;
    }
    const Matrix4 change = matrix * part.transform;
    points.clear();
    for (const Vec3f& vertex : part.mesh->vertices()) {
      points.push_back(change.TransformPoint(ToDouble(vertex)));
    }
    for (const auto& triangle : part.mesh->triangles()) {
      if (!use(Corners{points[triangle[0]], points[triangle[1]], points[triangle[2]]})) {
        return;
      }
    }
  }
}

// Squares, some of which are set, in rows of bits.
class Grid {
 public:
  Grid() = default;
  Grid(int width, int height)
      : width_(width),
        height_(height),
        row_words_((width + 63) / 64),
        words_(static_cast<std::size_t>(row_words_) * static_cast<std::size_t>(height)) {}

  int width() const { return width_; }
  int height() const { return height_; }
  bool Get(int x, int y) const {
    return (words_[Index(x / 64, y)] >> static_cast<unsigned>(x % 64) & 1U) != 0;
  }
  void Set(int x, int y) {
    words_[Index(x / 64, y)] |= std::uint64_t{1} << static_cast<unsigned>(x % 64);
  }

  // Sets the squares of a row from `from` to `to`, as far as they exist.
  void SetRow(int y, int from, int to) {
    if (y < 0 || y >= height_) {
      return;
    }
    for (int x = std::max(from, 0); x <= std::min(to, width_ - 1); ++x) {
      Set(x, y);
    }
  }

  // Whether any square of `other`, whose corner is at x and y, is set here too. It has to be
  // inside.
  bool Touches(const Grid& other, int x, int y) const {
    const auto shift = static_cast<unsigned>(x % 64);
    for (int row = 0; row < other.height_; ++row) {
      for (int i = 0; i < other.row_words_; ++i) {
        const std::uint64_t word = other.words_[other.Index(i, row)];
        if (word == 0) {
          continue;
        }
        if ((words_[Index(x / 64 + i, y + row)] & word << shift) != 0) {
          return true;
        }
        const std::uint64_t rest = shift == 0 ? 0 : word >> (64 - shift);
        if (rest != 0 && (words_[Index(x / 64 + i + 1, y + row)] & rest) != 0) {
          return true;
        }
      }
    }
    return false;
  }

  // Sets the squares that are set in `other`, as far as they exist here.
  void Add(const Grid& other, int x, int y) {
    for (int row = 0; row < other.height_; ++row) {
      for (int column = 0; column < other.width_; ++column) {
        if (other.Get(column, row) && x + column >= 0 && x + column < width_ && y + row >= 0 &&
            y + row < height_) {
          Set(x + column, y + row);
        }
      }
    }
  }

  // Also sets what is enclosed.
  void FillHoles() {
    Grid outside(width_, height_);
    std::vector<std::pair<int, int>> open;
    const auto visit = [&](int x, int y) {
      if (x >= 0 && x < width_ && y >= 0 && y < height_ && !Get(x, y) && !outside.Get(x, y)) {
        outside.Set(x, y);
        open.emplace_back(x, y);
      }
    };
    for (int x = 0; x < width_; ++x) {
      visit(x, 0);
      visit(x, height_ - 1);
    }
    for (int y = 0; y < height_; ++y) {
      visit(0, y);
      visit(width_ - 1, y);
    }
    while (!open.empty()) {
      const auto [x, y] = open.back();
      open.pop_back();
      visit(x - 1, y);
      visit(x + 1, y);
      visit(x, y - 1);
      visit(x, y + 1);
    }
    for (int y = 0; y < height_; ++y) {
      for (int x = 0; x < width_; ++x) {
        if (!outside.Get(x, y)) {
          Set(x, y);
        }
      }
    }
  }

  // Larger by `border` on each side. Set is everything nearer to a set square than `distance`,
  // which is in squares.
  Grid Grown(double distance, int border) const {
    Grid result(width_ + 2 * border, height_ + 2 * border);
    std::vector<int> reach;  // To each side, for each row up or down.
    for (int row = 0; row <= border; ++row) {
      const double rise = std::max(row - 1, 0);
      const double left = distance * distance - rise * rise;
      reach.push_back(left > 0 ? std::min(static_cast<int>(std::ceil(std::sqrt(left))), border)
                               : (row == 0 ? 0 : -1));
    }
    for (int y = 0; y < height_; ++y) {
      for (int x = 0; x < width_;) {
        if (!Get(x, y)) {
          ++x;
          continue;
        }
        const int from = x;
        while (x < width_ && Get(x, y)) {
          ++x;
        }
        for (int row = -border; row <= border; ++row) {
          const int side = reach[static_cast<std::size_t>(std::abs(row))];
          if (side >= 0) {
            result.SetRow(y + border + row, from + border - side, x - 1 + border + side);
          }
        }
      }
    }
    return result;
  }

  int CountSet() const {
    int result = 0;
    for (const std::uint64_t word : words_) {
      result += std::popcount(word);
    }
    return result;
  }

 private:
  std::size_t Index(int word, int y) const {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(row_words_) +
           static_cast<std::size_t>(word);
  }

  int width_ = 0;
  int height_ = 0;
  int row_words_ = 0;
  std::vector<std::uint64_t> words_;
};

// Sets each square that something printed is above, even a little. Squares are `size` large, and
// the corner of the first one is where `matrix` puts the origin.
void Draw(const Object& object, const Matrix4& matrix, double size, Grid& grid) {
  constexpr double kSliver = 1e-6;
  ForEachTriangle(object, matrix, [&](Corners triangle) {
    Range rows;
    for (Vec3d& corner : triangle) {
      corner = corner * (1 / size);
      rows.Add(corner.y);
    }
    const auto first = [](double value) { return static_cast<int>(std::floor(value + kSliver)); };
    const auto last = [&](double from, double to) {
      return std::max(static_cast<int>(std::ceil(to - kSliver)) - 1, first(from));
    };
    const auto limited = [](double value) { return std::clamp(value, -1e6, 1e6); };
    const int end = std::min(last(limited(rows.from), limited(rows.to)), grid.height() - 1);
    for (int y = std::max(first(limited(rows.from)), 0); y <= end; ++y) {
      const Range width = WidthBetween(triangle, y - kSliver, y + 1 + kSliver);
      if (width.from <= width.to) {
        grid.SetRow(y, first(limited(width.from)), last(limited(width.from), limited(width.to)));
      }
    }
    return true;
  });
}

// Finds free places on one plate.
class Packer {
 public:
  // What one copy covers.
  struct Shape {
    Grid grid;
    Grid grown;  // With the gap around it.
  };

  Packer(const Bed& bed, const PlateSpacing& spacing)
      : size_(std::max({kSmallestMm, bed.width_mm / kMostSquares, bed.depth_mm / kMostSquares})),
        gap_(std::max(spacing.gap_mm, 0.0) / size_),
        border_(static_cast<int>(std::ceil(gap_)) + 1),
        empty_(static_cast<int>(bed.width_mm / size_), static_cast<int>(bed.depth_mm / size_)) {
    const double margin = std::max(spacing.margin_mm, 0.0);
    const double middle_x = bed.width_mm / 2;
    const double middle_y = bed.depth_mm / 2;
    const auto is_usable = [&](double x, double y) {
      if (bed.is_round) {
        const double radius_x = std::max(middle_x - margin, 1e-9);
        const double radius_y = std::max(middle_y - margin, 1e-9);
        return std::hypot((x - middle_x) / radius_x, (y - middle_y) / radius_y) <= 1 + 1e-9;
      }
      return x >= margin - 1e-9 && x <= bed.width_mm - margin + 1e-9 && y >= margin - 1e-9 &&
             y <= bed.depth_mm - margin + 1e-9;
    };
    for (int y = 0; y < empty_.height(); ++y) {
      for (int x = 0; x < empty_.width(); ++x) {
        const double left = x * size_;
        const double front = y * size_;
        const double right = left + size_;
        const double back = front + size_;
        const bool is_blocked = std::ranges::any_of(bed.blocked, [&](const Bounds& area) {
          return left < area.maximum.x + margin && right > area.minimum.x - margin &&
                 front < area.maximum.y + margin && back > area.minimum.y - margin;
        });
        if (is_blocked || !is_usable(left, front) || !is_usable(right, front) ||
            !is_usable(left, back) || !is_usable(right, back)) {
          empty_.Set(x, y);
        }
      }
    }
    Clear();
  }

  // Starts with an empty plate.
  void Clear() {
    taken_ = empty_;
    before_ = empty_;
    placed_.clear();
  }

  // Something that stays where it is. `on_plate` is its place there. Call before Place().
  void Block(const Object& object, const Matrix4& on_plate) {
    // What is beside the plate can still be too near.
    Grid grid(empty_.width() + 2 * border_, empty_.height() + 2 * border_);
    const double border = border_ * size_;
    Draw(object, Matrix4::Translation({border, border, 0}) * on_plate, size_, grid);
    grid.FillHoles();
    taken_.Add(grid.Grown(gap_, border_), -2 * border_, -2 * border_);
    before_ = taken_;
  }

  // `matrix` is from the object to millimeters from the lowest corner of its bounds.
  Shape ShapeOf(const Object& object, const Matrix4& matrix, const Vec3d& bounds) const {
    const auto squares = [this](double length) {
      return static_cast<int>(std::clamp(std::ceil(length / size_ - 1e-6), 1.0, 1e4));
    };
    Shape result;
    // Too large ones don't fit anyway.
    if (squares(bounds.x) <= empty_.width() && squares(bounds.y) <= empty_.height()) {
      result.grid = Grid(squares(bounds.x), squares(bounds.y));
      Draw(object, matrix, size_, result.grid);
      result.grid.FillHoles();
      result.grown = result.grid.Grown(gap_, border_);
    }
    return result;
  }

  // Takes the first free place, from the front to the back. `shape` must stay where it is.
  bool Place(const Shape& shape, std::size_t number) {
    if (shape.grid.width() == 0) {
      return false;
    }
    for (int y = 0; y + shape.grid.height() <= taken_.height(); ++y) {
      for (int x = 0; x + shape.grid.width() <= taken_.width(); ++x) {
        if (!taken_.Touches(shape.grid, x, y)) {
          taken_.Add(shape.grown, x - border_, y - border_);
          placed_.push_back({&shape, number, x, y});
          return true;
        }
      }
    }
    return false;
  }

  // Calls `use` with the number and the place of the lowest corner of each. Together they are in
  // the middle of the plate, if nothing is in the way there.
  template <typename Use>
  void ForEachPlaced(Use use) const {
    if (placed_.empty()) {
      return;
    }
    Range columns;
    Range rows;
    for (const Placed& placed : placed_) {
      columns.Add(placed.x);
      columns.Add(placed.x + placed.shape->grid.width());
      rows.Add(placed.y);
      rows.Add(placed.y + placed.shape->grid.height());
    }
    const auto to_middle = [](const Range& range, int length) {
      return static_cast<int>(std::lround((length - range.from - range.to) / 2));
    };
    const int right = to_middle(columns, taken_.width());
    const int back = to_middle(rows, taken_.height());
    std::pair<int, int> move{0, 0};
    for (const std::pair<int, int>& candidate :
         {std::pair{right, back}, std::pair{right, 0}, std::pair{0, back}}) {
      if (std::ranges::none_of(placed_, [&](const Placed& placed) {
            return before_.Touches(placed.shape->grid, placed.x + candidate.first,
                                   placed.y + candidate.second);
          })) {
        move = candidate;
        break;
      }
    }
    for (const Placed& placed : placed_) {
      use(placed.number,
          Vec3d{(placed.x + move.first) * size_, (placed.y + move.second) * size_, 0});
    }
  }

 private:
  static constexpr double kSmallestMm = 1;
  static constexpr double kMostSquares = 512;

  struct Placed {
    const Shape* shape = nullptr;
    std::size_t number = 0;
    int x = 0;
    int y = 0;
  };

  double size_;  // Of a square, in millimeters.
  double gap_;   // In squares.
  int border_;
  Grid empty_;   // What can't be used of an empty plate.
  Grid before_;  // The same, with what stays where it is.
  Grid taken_;
  std::vector<Placed> placed_;
};

bool IsPrinted(const Part& part) { return part.role == PartRole::kNormal; }

// The area of the shadow in square millimeters, to about one part in a hundred.
double AreaUnder(const Object& object, const Instance& instance, const Bounds& bounds) {
  constexpr double kSquares = 400;
  const Vec3d size = bounds.size();
  if (!std::isfinite(size.x) || !std::isfinite(size.y)) {
    return 0;
  }
  const double step = std::max({size.x, size.y, 1e-3}) / kSquares;
  Grid grid(static_cast<int>(size.x / step) + 1, static_cast<int>(size.y / step) + 1);
  // Squares that are only touched count half, so the ones around the edge are right on average.
  Draw(object, Matrix4::Translation(bounds.minimum * -1) * instance.transform, step, grid);
  const int all = grid.CountSet();
  int inner = 0;
  for (int y = 1; y + 1 < grid.height(); ++y) {
    for (int x = 1; x + 1 < grid.width(); ++x) {
      if (grid.Get(x, y) && grid.Get(x - 1, y) && grid.Get(x + 1, y) && grid.Get(x, y - 1) &&
          grid.Get(x, y + 1)) {
        ++inner;
      }
    }
  }
  return (all + inner) / 2.0 * step * step;
}

Plate NewPlate() { return {{}, std::make_shared<const PlateFileData>()}; }

}  // namespace

PlateFault FaultOf(const Scene& scene, const Object& object, const Instance& instance) {
  const Bed& bed = scene.bed;
  if (scene.IsOutsidePlate(object, instance)) {
    return PlateFault::kOutside;
  }
  std::optional<Bounds> bounds;  // Of its box, which may be too large.
  for (const Part& part : object.parts) {
    if (IsPrinted(part)) {
      const Bounds box = part.mesh->bounds().Transformed(instance.transform * part.transform);
      bounds = bounds ? bounds->MergedWith(box) : box;
    }
  }
  if (!bounds) {
    return PlateFault::kNone;
  }
  const auto top_of = [&instance](const Part& part) {
    return part.mesh->BoundsAfter(instance.transform * part.transform).maximum.z;
  };
  if (bounds->maximum.z <= kToleranceMm ||
      std::ranges::none_of(object.parts, [&](const Part& part) {
        return IsPrinted(part) &&
               (bounds->minimum.z > -kToleranceMm || top_of(part) > kToleranceMm);
      })) {
    return PlateFault::kBelow;
  }
  for (const Bounds& area : bed.blocked) {
    if (bounds->maximum.x <= area.minimum.x || bounds->minimum.x >= area.maximum.x ||
        bounds->maximum.y <= area.minimum.y || bounds->minimum.y >= area.maximum.y) {
      continue;
    }
    bool is_over = false;
    ForEachTriangle(object, instance.transform, [&](const Corners& triangle) {
      const Range width =
          WidthBetween(triangle, area.minimum.y + kToleranceMm, area.maximum.y - kToleranceMm);
      is_over =
          width.from < area.maximum.x - kToleranceMm && width.to > area.minimum.x + kToleranceMm;
      return !is_over;
    });
    if (is_over) {
      return PlateFault::kBlockedArea;
    }
  }
  if (bounds->maximum.z > bed.height_mm + kToleranceMm &&
      std::ranges::any_of(object.parts, [&](const Part& part) {
        return IsPrinted(part) &&
               part.mesh->BoundsAfter(instance.transform * part.transform).maximum.z >
                   bed.height_mm + kToleranceMm;
      })) {
    return PlateFault::kTooHigh;
  }
  return PlateFault::kNone;
}

Scene WithPlatesUnder(Scene scene, const Selection& selection) {
  const Scene before = scene;
  for (Object& object : scene.objects) {
    for (std::size_t copy = 0; copy < object.instances.size(); ++copy) {
      if (!selection.contains({object.id, copy})) {
        continue;
      }
      Instance& instance = object.instances[copy];
      const Vec3d middle = before.WorldBounds(object, instance).center();
      for (std::size_t i = 0; i < before.plates.size(); ++i) {
        const Vec3d corner = before.PlateOrigin(i);
        if (i != instance.plate && middle.x >= corner.x &&
            middle.x <= corner.x + before.bed.width_mm && middle.y >= corner.y &&
            middle.y <= corner.y + before.bed.depth_mm) {
          instance.transform = Matrix4::Translation(before.PlateOrigin(instance.plate) - corner) *
                               instance.transform;
          instance.plate = i;
          break;
        }
      }
    }
  }
  return scene;
}

std::optional<Scene> WithPlateAdded(const Scene& scene) {
  if (scene.plates.size() >= kMostPlates) {
    return std::nullopt;
  }
  Scene result = scene;
  result.plates.push_back(NewPlate());
  return result;
}

std::optional<Scene> WithoutPlate(const Scene& scene, std::size_t plate) {
  if (plate >= scene.plates.size() || scene.plates.size() == 1) {
    return std::nullopt;
  }
  Scene result = scene;
  result.plates.erase(result.plates.begin() + static_cast<std::ptrdiff_t>(plate));
  for (Object& object : result.objects) {
    if (std::ranges::any_of(object.instances, [plate](const Instance& instance) {
          return instance.plate == plate && instance.is_locked;
        })) {
      return std::nullopt;
    }
    std::erase_if(object.instances,
                  [plate](const Instance& instance) { return instance.plate == plate; });
    for (Instance& instance : object.instances) {
      if (instance.plate > plate) {
        --instance.plate;
      }
    }
  }
  std::erase_if(result.objects, [](const Object& object) { return object.instances.empty(); });
  return result;
}

Scene WithBed(const Scene& scene, const Bed& bed, bool keeps_middle) {
  Scene result = scene;
  result.bed = bed;
  if (keeps_middle) {
    const Matrix4 move = Matrix4::Translation(
        {(bed.width_mm - scene.bed.width_mm) / 2, (bed.depth_mm - scene.bed.depth_mm) / 2, 0});
    for (Object& object : result.objects) {
      for (Instance& instance : object.instances) {
        instance.transform = move * instance.transform;
      }
    }
  }
  return result;
}

std::optional<Scene> OnOtherPlate(const Scene& scene, const Selection& selection,
                                  std::size_t plate) {
  if (plate >= scene.plates.size()) {
    return std::nullopt;
  }
  Scene result = scene;
  bool has_changed = false;
  for (Object& object : result.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (object.instances[i].plate != plate && selection.contains({object.id, i})) {
        object.instances[i].plate = plate;
        has_changed = true;
      }
    }
  }
  return has_changed ? std::optional(std::move(result)) : std::nullopt;
}

PlatesFilled FillPlates(const Scene& scene, const Selection& selection, const PlateSpacing& spacing,
                        bool may_add_plates) {
  struct Item {
    std::size_t object = 0;
    std::size_t copy = 0;
    Bounds bounds;  // On its plate now.
    const Packer::Shape* shape = nullptr;
    int area = 0;
  };
  PlatesFilled result{scene, {}, 0};
  Packer packer(scene.bed, spacing);
  // Copies that are turned and sized alike share a shape.
  struct Known {
    Packer::Shape shape;
    bool fits = false;  // On an empty plate.
  };
  std::map<std::pair<std::size_t, std::array<double, 9>>, Known> shapes;
  std::vector<Item> left;
  std::size_t first_plate = 0;
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    const Object& object = scene.objects[i];
    for (std::size_t j = 0; j < object.instances.size(); ++j) {
      const InstanceId id{object.id, j};
      const Instance& instance = object.instances[j];
      if (!selection.contains(id) || instance.is_locked) {
        continue;
      }
      // The same as for standing on the plate.
      Bounds bounds = ExactBounds(scene, {id}).value_or(Bounds{});
      const Vec3d origin = scene.PlateOrigin(instance.plate);
      bounds = {bounds.minimum - origin, bounds.maximum - origin};
      if (left.empty() && result.left_out.empty()) {
        first_plate = instance.plate;
      }
      if (bounds.size().z > scene.bed.height_mm + kToleranceMm ||
          std::ranges::none_of(object.parts, IsPrinted)) {
        result.left_out.insert(id);
        continue;
      }
      std::pair<std::size_t, std::array<double, 9>> key{i, {}};
      for (std::size_t k = 0; k < 9; ++k) {
        key.second.at(k) = instance.transform.at(k / 3, k % 3);
      }
      auto shape = shapes.find(key);
      if (shape == shapes.end()) {
        const Matrix4 from_corner = Matrix4::Translation(bounds.minimum * -1) * instance.transform;
        shape =
            shapes.emplace(key, Known{packer.ShapeOf(object, from_corner, bounds.size())}).first;
        packer.Clear();
        shape->second.fits = packer.Place(shape->second.shape, 0);
      }
      if (!shape->second.fits) {
        result.left_out.insert(id);
        continue;
      }
      left.push_back({i, j, bounds, &shape->second.shape, shape->second.shape.grid.CountSet()});
    }
  }
  std::ranges::stable_sort(left, std::greater(), &Item::area);

  const auto fill = [&](std::size_t plate) {
    std::vector<Item> rest;
    std::vector<Item> placed;
    for (const Item& item : left) {
      if (packer.Place(*item.shape, placed.size())) {
        placed.push_back(item);
      } else {
        rest.push_back(item);
      }
    }
    packer.ForEachPlaced([&](std::size_t number, const Vec3d& corner) {
      const Item& item = placed[number];
      Instance& instance = result.scene.objects[item.object].instances[item.copy];
      instance.transform = Matrix4::Translation(corner - item.bounds.minimum) * instance.transform;
      instance.plate = plate;
    });
    left = std::move(rest);
  };
  const auto stays = [&](const Object& object, std::size_t copy) {
    const InstanceId id{object.id, copy};
    return !selection.contains(id) || object.instances[copy].is_locked ||
           result.left_out.contains(id);
  };
  for (std::size_t i = 0; i < scene.plates.size() && !left.empty(); ++i) {
    // The first one, then the others in their order.
    const std::size_t plate = i == 0 ? first_plate : (i <= first_plate ? i - 1 : i);
    packer.Clear();
    for (const Object& object : scene.objects) {
      for (std::size_t j = 0; j < object.instances.size(); ++j) {
        if (object.instances[j].plate == plate && stays(object, j)) {
          packer.Block(object, object.instances[j].transform);
        }
      }
    }
    fill(plate);
  }
  while (may_add_plates && !left.empty() && result.scene.plates.size() < kMostPlates) {
    packer.Clear();
    fill(result.scene.plates.size());
    result.scene.plates.push_back(NewPlate());
    ++result.plates_added;
  }
  // Where they were, something else may be now.
  Vec3d beside{result.scene.PlateBounds().maximum.x + spacing.gap_mm, 0, 0};
  for (const Item& item : left) {
    Instance& instance = result.scene.objects[item.object].instances[item.copy];
    instance.transform = Matrix4::Translation(beside - item.bounds.minimum -
                                              result.scene.PlateOrigin(instance.plate)) *
                         instance.transform;
    beside.x += item.bounds.size().x + spacing.gap_mm;
    result.left_out.insert({scene.objects[item.object].id, item.copy});
  }
  return result;
}

std::vector<double> PlateUsage::Of(const Scene& scene) {
  std::map<Key, double> areas;
  std::vector<double> result(scene.plates.size());
  for (const Object& object : scene.objects) {
    for (const Instance& instance : object.instances) {
      Key key;
      std::optional<Bounds> bounds;
      for (const Part& part : object.parts) {
        if (!IsPrinted(part)) {
          continue;
        }
        const Matrix4 place = instance.transform * part.transform;
        auto& [mesh, numbers] = key.emplace_back(part.mesh, std::array<double, 12>{});
        for (std::size_t i = 0; i < numbers.size(); ++i) {
          numbers.at(i) = place.at(i / 4, i % 4);
        }
        const Bounds box = part.mesh->bounds().Transformed(place);
        bounds = bounds ? bounds->MergedWith(box) : box;
      }
      if (!bounds) {
        continue;
      }
      const Bounds box = *bounds;
      const Vec3d middle = box.center();
      if (!(middle.x >= 0 && middle.x <= scene.bed.width_mm && middle.y >= 0 &&
            middle.y <= scene.bed.depth_mm)) {
        continue;  // It lies beside the plate.
      }
      // Only how parts lie to each other matters, and rounded, since moving changes the last
      // digits.
      const std::array<double, 12> first = key.front().second;
      for (auto& [mesh, numbers] : key) {
        for (std::size_t i = 0; i < numbers.size(); ++i) {
          const double value = i % 4 == 3 ? numbers.at(i) - first.at(i) : numbers.at(i);
          numbers.at(i) = std::round(value * 1e6) / 1e6 + 0.0;
        }
      }
      auto area = areas.find(key);
      if (area == areas.end()) {
        const auto known = areas_.find(key);
        const double value =
            known != areas_.end() ? known->second : AreaUnder(object, instance, box);
        area = areas.emplace(key, value).first;
      }
      if (instance.plate < result.size()) {
        result[instance.plate] += area->second;
      }
    }
  }
  areas_ = std::move(areas);
  const double whole =
      scene.bed.width_mm * scene.bed.depth_mm * (scene.bed.is_round ? std::numbers::pi / 4 : 1);
  for (double& used : result) {
    used = std::min(used / whole, 1.0);
  }
  return result;
}

}  // namespace mulciber
