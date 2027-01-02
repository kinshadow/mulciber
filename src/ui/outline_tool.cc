#include "outline_tool.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <variant>

#include "core/document/arrange.h"
#include "core/document/part_edit.h"
#include "core/document/work_plane.h"

namespace mulciber {
namespace {

constexpr double kDegreesPerRadian = 180 / std::numbers::pi;
constexpr std::size_t kMostUndo = 200;

double AngleOf(const FlatPoint& from, const FlatPoint& to) {
  return std::atan2(to.y - from.y, to.x - from.x) * kDegreesPerRadian;
}

FlatShape BetweenCorners(const FlatPoint& a, const FlatPoint& b) {
  return {.kind = FlatShape::Kind::kRectangle,
          .place = {(a.x + b.x) / 2, (a.y + b.y) / 2},
          .width = std::abs(b.x - a.x),
          .height = std::abs(b.y - a.y)};
}

// Where the last line or arc of a path starts.
FlatPoint StartOfLast(const FlatShape& path) {
  return path.steps.size() > 1 ? path.steps[path.steps.size() - 2].end : path.place;
}

// Whether all of it is on what the others cover.
bool IsOnOthers(const FlatShape& shape, const std::vector<FlatShape>& others) {
  return std::ranges::all_of(PointsAlong(shape), [&others](const FlatPoint& point) {
    const auto grip = GripAt(others, point, 0);
    return grip && !others[grip->shape].is_hole;
  });
}

Bounds BoundsOf(const std::vector<FlatShape>& shapes) {
  std::vector<Vec3d> points;
  for (const FlatShape& shape : shapes) {
    for (const FlatPoint& point : PointsAlong(shape)) {
      points.push_back({point.x, point.y, 0});
    }
  }
  Bounds result{points.empty() ? Vec3d{} : points.front(),
                points.empty() ? Vec3d{} : points.front()};
  for (const Vec3d& point : points) {
    result = result.MergedWith({point, point});
  }
  return result;
}

}  // namespace

OutlineTool::OutlineTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (hovered_hit_ && !hovered_face_) {
      HoverFace(hovered_hit_);
    }
  });
}

void OutlineTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, [this] {
      if (!is_active_) {
        return;
      }
      features_.KeepOnly(*document_->scene());
      // Another change may have taken away what it is a part of.
      const auto& objects = document_->scene()->objects;
      if (copy_ && std::ranges::find(objects, copy_->object, &Object::id) == objects.end()) {
        setActive(false);
      } else {
        Changed();
      }
    });
  }
  emit documentChanged();
}

void OutlineTool::Forget() {
  ForgetDrawing();
  outline_.shapes.clear();
  undo_.clear();
  redo_.clear();
  copy_.reset();
  part_.reset();
  guides_.clear();
  is_choosing_face_ = false;
  is_making_ = false;
  waiting_click_.reset();
  hovered_hit_.reset();
  hovered_face_.reset();
  problem_.clear();
}

void OutlineTool::ForgetDrawing() {
  drawn_.reset();
  is_bending_ = false;
  was_just_started_ = false;
  drag_.reset();
  selected_.reset();
  pointer_.reset();
}

void OutlineTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  Forget();
  if (active) {
    pen_ = Rectangle;
    Start(document_->work_plane().value_or(Matrix4::Translation(document_->origin())),
          std::nullopt);
  } else {
    Changed();
  }
}

void OutlineTool::Start(const Matrix4& frame, std::optional<InstanceId> copy) {
  frame_ = frame;
  copy_ = copy;
  outline_.is_on_face = copy.has_value();
  if (!copy && outline_.use == OutlineUse::kCut) {
    outline_.use = OutlineUse::kRaise;
  }
  is_choosing_face_ = false;
  hovered_face_.reset();
  Changed();
  emit lookRequested();
}

void OutlineTool::setChoosingFace(bool value) {
  if (!is_active_ || value == is_choosing_face_ || isEditing()) {
    return;
  }
  ForgetDrawing();
  is_choosing_face_ = value;
  hovered_face_.reset();
  hovered_hit_.reset();
  waiting_click_.reset();
  problem_.clear();
  Changed();
}

void OutlineTool::HoverFace(const std::optional<PickHit>& hit) {
  if (!is_choosing_face_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit;
  hovered_face_.reset();
  if (hit && !hit->is_on_cut) {
    hovered_face_ = features_.At(*document_->scene(), {*hit, 0});
    if (hovered_face_ && hovered_face_->kind != Feature::Kind::kFace) {
      hovered_face_.reset();
    }
  }
  emit changed();
}

void OutlineTool::ClickFace(const PickHit& hit) {
  if (is_choosing_face_ && !hit.is_on_cut) {
    waiting_click_ = hit;
    UseWaitingClick();
  }
}

void OutlineTool::UseWaitingClick() {
  if (!waiting_click_) {
    return;
  }
  const PickHit click = *waiting_click_;
  const ScenePtr scene = document_->scene();
  const auto feature = features_.At(*scene, {click, 0});
  if (!feature) {
    if (!FeatureCache::MeshOf(*scene, click)) {
      waiting_click_.reset();
    }
    return;
  }
  waiting_click_.reset();
  const auto object = std::ranges::find(scene->objects, click.instance.object, &Object::id);
  if (object == scene->objects.end() || click.part >= object->parts.size()) {
    return;
  }
  if (object->parts[click.part].role != PartRole::kNormal) {
    problem_ = tr("That isn't printed. Click a face of the object itself.");
  } else if (!CanEditParts(*object)) {
    problem_ = tr("That object is locked.");
  } else if (feature->kind != Feature::Kind::kFace) {
    problem_ = tr("That isn't flat. Click a flat face.");
  } else {
    problem_.clear();
    // Numbers count from the lower left of the face, so that they say how far something is from its
    // edges.
    Matrix4 frame = FrameOnFace(click.point, feature->direction);
    const Matrix4 to_plane = frame.Inverse().value_or(Matrix4());
    std::vector<Vec3d> corners;
    corners.reserve(feature->outline.size());
    for (const auto& line : feature->outline) {
      corners.push_back(to_plane.TransformPoint(line[0]));
    }
    if (corners.empty()) {
      corners.push_back({});
    }
    Bounds bounds{corners.front(), corners.front()};
    for (const Vec3d& corner : corners) {
      bounds = bounds.MergedWith({corner, corner});
    }
    frame = frame * Matrix4::Translation({bounds.minimum.x, bounds.minimum.y, 0});
    face_bounds_ = {{}, {bounds.size().x, bounds.size().y, 0}};
    guides_.clear();
    constexpr std::size_t kMostGuides = 2000;
    for (std::size_t i = 0; i < std::min(corners.size(), kMostGuides); ++i) {
      guides_.push_back({corners[i].x - bounds.minimum.x, corners[i].y - bounds.minimum.y});
    }
    Start(frame, click.instance);
    return;
  }
  emit changed();
}

void OutlineTool::edit() {
  const auto selected = document_ ? document_->FindSelectedOutline() : std::nullopt;
  if (!selected) {
    return;
  }
  setActive(false);
  is_active_ = true;
  Forget();
  outline_ = *selected->outline;
  part_ = selected->part;
  turn_cuts_ = selected->is_cut && outline_.use == OutlineUse::kTurn;
  pen_ = Select;
  frame_ = selected->world;
  copy_ = selected->copy;
  face_bounds_ = BoundsOf(outline_.shapes);
  Changed();
  emit lookRequested();
}

void OutlineTool::setPen(int pen) {
  if (pen == pen_ || pen < Select || pen > Circle) {
    return;
  }
  // Lines and arcs take turns in one path.
  const bool goes_on = drawn_ && (pen == Line || pen == Arc) && (pen_ == Line || pen_ == Arc);
  if (!goes_on) {
    ForgetDrawing();
  }
  pen_ = pen;
  is_choosing_face_ = false;
  problem_.clear();
  Changed();
}

void OutlineTool::setMaking(bool value) {
  if (!is_active_ || value == is_making_ || (value && !hasShapes())) {
    return;
  }
  ForgetDrawing();
  is_choosing_face_ = false;
  is_making_ = value;
  problem_.clear();
  Changed();
  emit lookRequested();
}

FlatPoint OutlineTool::Snapped(const Pointer& pointer) const {
  if (!pointer.snaps) {
    return pointer.place;
  }
  std::optional<FlatPoint> nearest;
  double best = pointer.reach_mm;
  const auto look_at = [&](const FlatPoint& point) {
    if (const double distance = DistanceOf(point, pointer.place); distance < best) {
      best = distance;
      nearest = point;
    }
  };
  for (std::size_t i = 0; i < outline_.shapes.size(); ++i) {
    if (drag_ && selected_ == i) {
      continue;  // It would stick to itself.
    }
    std::ranges::for_each(CornersOf(outline_.shapes[i]), look_at);
    if (outline_.shapes[i].kind == FlatShape::Kind::kCircle) {
      look_at(outline_.shapes[i].place);
    }
  }
  std::ranges::for_each(guides_, look_at);
  if (drawn_ && drawn_->kind == FlatShape::Kind::kPath) {
    std::ranges::for_each(CornersOf(*drawn_), look_at);
  }
  if (nearest) {
    return *nearest;
  }
  if (pointer.step_mm <= 0) {
    return pointer.place;
  }
  return {std::round(pointer.place.x / pointer.step_mm) * pointer.step_mm,
          std::round(pointer.place.y / pointer.step_mm) * pointer.step_mm};
}

void OutlineTool::Hover(const std::optional<Pointer>& pointer) {
  if (!is_active_ || is_making_ || is_choosing_face_) {
    return;
  }
  if (!pointer) {
    if (pointer_) {
      pointer_.reset();
      emit changed();
    }
    return;
  }
  const FlatPoint place = Snapped(*pointer);
  if (drag_ && selected_) {
    Drag& drag = *drag_;
    if (!drag.has_moved && DistanceOf(drag.start, pointer->place) < pointer->reach_mm / 2) {
      return;
    }
    if (!drag.has_moved) {
      Keep();
      drag.has_moved = true;
    }
    FlatShape shape;
    if (drag.is_corner) {
      shape = WithCornerAt(drag.shape, drag.corner, place);
    } else {
      // Its first corner goes to round places.
      const FlatPoint first = CornersOf(drag.shape).front();
      Pointer moved = *pointer;
      moved.place = {first.x + pointer->place.x - drag.start.x,
                     first.y + pointer->place.y - drag.start.y};
      const FlatPoint to = Snapped(moved);
      shape = Moved(drag.shape, to.x - first.x, to.y - first.y);
    }
    outline_.shapes[*selected_] = shape;
    outline_ = Corrected(std::move(outline_));
    Changed();
    return;
  }
  if (pen_ == Select || pointer_ == place) {
    return;
  }
  pointer_ = place;
  emit changed();
}

bool OutlineTool::Press(const Pointer& pointer) {
  if (!is_active_ || is_making_ || is_choosing_face_) {
    return false;
  }
  problem_.clear();
  if (pen_ != Select) {
    const FlatPoint place = Snapped(pointer);
    pointer_ = place;
    DrawAt(place, pointer.reach_mm);
    return true;
  }
  const auto grip = GripAt(outline_.shapes, pointer.place, pointer.reach_mm);
  selected_ = grip ? std::optional(grip->shape) : std::nullopt;
  if (grip) {
    chosen_corner_ = grip->corner.value_or(0);
    drag_ = {.corner = chosen_corner_,
             .is_corner = grip->corner.has_value(),
             .shape = outline_.shapes[grip->shape],
             .start = pointer.place};
  }
  emit changed();
  return grip.has_value();
}

void OutlineTool::EndDrag() {
  drag_.reset();
  was_just_started_ = false;
}

void OutlineTool::Release(const Pointer& pointer) {
  drag_.reset();
  if (std::exchange(was_just_started_, false) && drawn_) {
    // Drawn with one movement instead of two clicks.
    const FlatPoint place = Snapped(pointer);
    if (DistanceOf(place, drawn_->place) > pointer.reach_mm) {
      DrawAt(place, pointer.reach_mm);
    }
  }
}

void OutlineTool::DrawAt(const FlatPoint& place, double reach_mm) {
  selected_.reset();
  was_just_started_ = false;
  if (!drawn_) {
    drawn_ = FlatShape{};
    drawn_->place = place;
    drawn_->kind = pen_ == Rectangle ? FlatShape::Kind::kRectangle
                   : pen_ == Circle  ? FlatShape::Kind::kCircle
                                     : FlatShape::Kind::kPath;
    was_just_started_ = drawn_->kind != FlatShape::Kind::kPath;
    emit changed();
    return;
  }
  FlatShape& shape = *drawn_;
  if (shape.kind != FlatShape::Kind::kPath) {
    FlatShape finished = shape;
    if (shape.kind == FlatShape::Kind::kRectangle) {
      finished = BetweenCorners(shape.place, place);
    } else {
      finished.width = 2 * DistanceOf(shape.place, place);
    }
    const bool is_flat =
        finished.width <= 0 || (shape.kind == FlatShape::Kind::kRectangle && finished.height <= 0);
    if (!is_flat) {
      FinishShape(std::move(finished));
    }
    return;
  }
  if (is_bending_) {
    shape.steps.back().bulge = BulgeThrough(StartOfLast(shape), place, shape.steps.back().end);
    is_bending_ = false;
    if (shape.steps.back().end == shape.place) {
      finishPath();
      return;
    }
    emit changed();
    return;
  }
  const FlatPoint last = shape.steps.empty() ? shape.place : shape.steps.back().end;
  if (DistanceOf(place, last) < reach_mm / 2) {
    finishPath();  // A double click.
    return;
  }
  const bool closes = place == shape.place;
  shape.steps.push_back({place});
  if (pen_ == Arc) {
    is_bending_ = true;
  } else if (closes) {
    finishPath();
    return;
  }
  emit changed();
}

void OutlineTool::finishPath() {
  if (!drawn_ || drawn_->kind != FlatShape::Kind::kPath) {
    return;
  }
  const bool has_arc =
      std::ranges::any_of(drawn_->steps, [](const FlatStep& step) { return step.bulge != 0; });
  if (CornersOf(*drawn_).size() < 3 && !has_arc) {
    problem_ = tr("A shape needs at least three corners, or an arc.");
    emit changed();
    return;
  }
  FinishShape(FlatShape(*drawn_));
}

void OutlineTool::FinishShape(FlatShape shape) {
  drawn_.reset();
  is_bending_ = false;
  // What is drawn on another shape is most likely a hole.
  shape.is_hole = IsOnOthers(shape, outline_.shapes);
  Keep();
  chosen_corner_ = shape.kind == FlatShape::Kind::kPath ? CornersOf(shape).size() - 1 : 0;
  outline_.shapes.push_back(std::move(shape));
  outline_ = Corrected(std::move(outline_));
  selected_ = outline_.shapes.size() - 1;
  Changed();
}

void OutlineTool::Keep() {
  redo_.clear();
  if (undo_.size() >= kMostUndo) {
    undo_.erase(undo_.begin());
  }
  undo_.push_back(outline_.shapes);
}

void OutlineTool::undo() {
  if (!canUndo()) {
    return;
  }
  problem_.clear();
  if (drawn_) {
    is_bending_ = false;
    if (drawn_->steps.empty()) {
      drawn_.reset();
    } else {
      drawn_->steps.pop_back();
    }
  } else {
    redo_.push_back(std::exchange(outline_.shapes, std::move(undo_.back())));
    undo_.pop_back();
    selected_.reset();
  }
  Changed();
}

void OutlineTool::redo() {
  if (canRedo()) {
    ForgetDrawing();
    undo_.push_back(std::exchange(outline_.shapes, std::move(redo_.back())));
    redo_.pop_back();
    Changed();
  }
}

void OutlineTool::removeSelected() {
  if (selected_ && !is_making_) {
    Keep();
    outline_.shapes.erase(outline_.shapes.begin() + static_cast<std::ptrdiff_t>(*selected_));
    selected_.reset();
    Changed();
  }
}

void OutlineTool::back() {
  problem_.clear();
  if (is_making_) {
    setMaking(false);
  } else if (is_choosing_face_) {
    setChoosingFace(false);
  } else if (drawn_ || selected_) {
    ForgetDrawing();
    Changed();
  } else if (hasShapes() && !undo_.empty()) {
    problem_ = tr("Use Close to leave the drawing. It isn't kept.");
    emit changed();
  } else {
    setActive(false);
  }
}

const FlatShape* OutlineTool::Chosen() const {
  return !drawn_ && selected_ && *selected_ < outline_.shapes.size() ? &outline_.shapes[*selected_]
                                                                     : nullptr;
}

FlatShape OutlineTool::DrawnNow() const {
  FlatShape shape = drawn_.value_or(FlatShape{});
  const FlatPoint place = pointer_.value_or(shape.place);
  if (shape.kind == FlatShape::Kind::kRectangle) {
    return BetweenCorners(shape.place, place);
  }
  if (shape.kind == FlatShape::Kind::kCircle) {
    shape.width = 2 * DistanceOf(shape.place, place);
  } else if (is_bending_) {
    shape.steps.back().bulge = BulgeThrough(StartOfLast(shape), place, shape.steps.back().end);
  } else {
    shape.steps.push_back({place});
  }
  return shape;
}

int OutlineTool::drawnKind() const {
  if (!drawn_) {
    return Nothing;
  }
  return drawn_->kind == FlatShape::Kind::kRectangle ? DrawnRectangle
         : drawn_->kind == FlatShape::Kind::kCircle  ? DrawnCircle
         : is_bending_                               ? DrawnArc
                                                     : DrawnLine;
}

double OutlineTool::drawnSize() const {
  const FlatShape shape = DrawnNow();
  if (!drawn_ || shape.kind != FlatShape::Kind::kPath) {
    return shape.width;
  }
  const double length = DistanceOf(StartOfLast(shape), shape.steps.back().end);
  return is_bending_ ? RadiusOf(length, shape.steps.back().bulge) : length;
}

double OutlineTool::drawnSecondSize() const {
  const FlatShape shape = DrawnNow();
  if (!drawn_ || shape.kind != FlatShape::Kind::kPath) {
    return shape.height;
  }
  return is_bending_ ? 0 : AngleOf(StartOfLast(shape), shape.steps.back().end);
}

int OutlineTool::shape() const {
  const FlatShape* const chosen = Chosen();
  return chosen != nullptr ? static_cast<int>(chosen->kind) : NoShape;
}

template <typename Change>
void OutlineTool::ChangeShape(const Change& change) {
  const FlatShape* const chosen = Chosen();
  if (chosen == nullptr || is_making_) {
    return;
  }
  FlatOutline changed{.shapes = {*chosen}};
  change(changed.shapes.front());
  changed = Corrected(std::move(changed));
  if (IsValid(changed) && changed.shapes.front() != *chosen) {
    Keep();
    outline_.shapes[selected_.value_or(0)] = changed.shapes.front();
  }
  Changed();
}

double OutlineTool::x() const {
  const FlatShape* const chosen = Chosen();
  if (chosen == nullptr) {
    return 0;
  }
  if (chosen->kind == FlatShape::Kind::kRectangle) {
    return chosen->place.x - (chosen->width / 2);
  }
  const auto step = ChosenStep();
  return step ? step->step.end.x : chosen->place.x;
}

double OutlineTool::y() const {
  const FlatShape* const chosen = Chosen();
  if (chosen == nullptr) {
    return 0;
  }
  if (chosen->kind == FlatShape::Kind::kRectangle) {
    return chosen->place.y - (chosen->height / 2);
  }
  const auto step = ChosenStep();
  return step ? step->step.end.y : chosen->place.y;
}

void OutlineTool::setX(double value) {
  const double way = value - x();
  ChangeShape([&](FlatShape& shape) {
    if (const auto step = ChosenStep()) {
      shape = WithCornerAt(shape, step->number + 1, {value, step->step.end.y});
    } else if (shape.kind == FlatShape::Kind::kPath) {
      shape = WithCornerAt(shape, 0, {value, shape.place.y});
    } else {
      shape = Moved(shape, way, 0);
    }
  });
}

void OutlineTool::setY(double value) {
  const double way = value - y();
  ChangeShape([&](FlatShape& shape) {
    if (const auto step = ChosenStep()) {
      shape = WithCornerAt(shape, step->number + 1, {step->step.end.x, value});
    } else if (shape.kind == FlatShape::Kind::kPath) {
      shape = WithCornerAt(shape, 0, {shape.place.x, value});
    } else {
      shape = Moved(shape, 0, way);
    }
  });
}

double OutlineTool::width() const {
  const FlatShape* const chosen = Chosen();
  return chosen != nullptr ? chosen->width : 0;
}

// The lower left of a rectangle stays, and the middle of a circle.
void OutlineTool::setWidth(double value) {
  ChangeShape([value](FlatShape& shape) {
    if (shape.kind == FlatShape::Kind::kRectangle) {
      shape.place.x += (std::max(value, 0.01) - shape.width) / 2;
    }
    shape.width = value;
  });
}

double OutlineTool::height() const {
  const FlatShape* const chosen = Chosen();
  return chosen != nullptr ? chosen->height : 0;
}

void OutlineTool::setHeight(double value) {
  ChangeShape([value](FlatShape& shape) {
    shape.place.y += (std::max(value, 0.01) - shape.height) / 2;
    shape.height = value;
  });
}

double OutlineTool::corner() const {
  const FlatShape* const chosen = Chosen();
  return chosen != nullptr ? chosen->corner : 0;
}

void OutlineTool::setCorner(double value) {
  ChangeShape([value](FlatShape& shape) { shape.corner = value; });
}

std::optional<OutlineTool::Step> OutlineTool::ChosenStep() const {
  const FlatShape* const chosen = Chosen();
  if (chosen == nullptr || chosen->kind != FlatShape::Kind::kPath || chosen->steps.empty()) {
    return std::nullopt;
  }
  // The corner at the start only has a step if the path was closed there with one.
  if (chosen_corner_ == 0 && chosen->steps.back().end != chosen->place) {
    return std::nullopt;
  }
  const std::size_t last = chosen->steps.size() - 1;
  const std::size_t number = chosen_corner_ == 0 ? last : std::min(chosen_corner_ - 1, last);
  return Step{number, number == 0 ? chosen->place : chosen->steps[number - 1].end,
              chosen->steps[number]};
}

bool OutlineTool::hasStep() const { return ChosenStep().has_value(); }

double OutlineTool::length() const {
  const auto step = ChosenStep();
  return step ? DistanceOf(step->from, step->step.end) : 0;
}

double OutlineTool::angle() const {
  const auto step = ChosenStep();
  return step ? AngleOf(step->from, step->step.end) : 0;
}

double OutlineTool::radius() const {
  const auto step = ChosenStep();
  return step ? RadiusOf(DistanceOf(step->from, step->step.end), step->step.bulge) : 0;
}

void OutlineTool::SetStepEnd(double length, double degrees) {
  const auto step = ChosenStep();
  if (!step || !(length > 0) || !std::isfinite(degrees)) {
    Changed();
    return;
  }
  const double radians = degrees / kDegreesPerRadian;
  const FlatPoint end = {step->from.x + (length * std::cos(radians)),
                         step->from.y + (length * std::sin(radians))};
  ChangeShape([&](FlatShape& shape) {
    const bool is_start = shape.steps[step->number].end == shape.place;
    shape = WithCornerAt(shape, is_start ? 0 : step->number + 1, end);
  });
}

void OutlineTool::setLength(double value) { SetStepEnd(value, angle()); }

void OutlineTool::setAngle(double degrees) { SetStepEnd(length(), degrees); }

void OutlineTool::setRadius(double value) {
  const auto step = ChosenStep();
  if (!step || !std::isfinite(value)) {
    return;
  }
  is_bending_ = false;
  ChangeShape([&](FlatShape& shape) {
    FlatStep& changed = shape.steps[step->number];
    changed.bulge =
        value <= 0 ? 0 : BulgeWithRadius(DistanceOf(step->from, changed.end), value, changed.bulge);
  });
}

bool OutlineTool::isHole() const {
  const FlatShape* const chosen = Chosen();
  return chosen != nullptr && chosen->is_hole;
}

void OutlineTool::setHole(bool value) {
  ChangeShape([value](FlatShape& shape) { shape.is_hole = value; });
}

void OutlineTool::setUse(int use) {
  if (use < Raise || use > Turn || use == this->use() || (use == Cut && !isOnFace())) {
    return;
  }
  outline_.use = static_cast<OutlineUse>(use);
  if (outline_.use == OutlineUse::kTurn) {
    // At the edge of the drawing, which always works.
    const Bounds bounds = BoundsOf(outline_.shapes);
    const double least = outline_.is_axis_level ? bounds.minimum.y : bounds.minimum.x;
    const double most = outline_.is_axis_level ? bounds.maximum.y : bounds.maximum.x;
    if (outline_.axis_mm > least && outline_.axis_mm < most) {
      outline_.axis_mm = least;
    }
  }
  Changed();
  if (is_making_) {
    emit lookRequested();  // Its size may be quite another one.
  }
}

void OutlineTool::setAxisLevel(bool value) {
  if (value != outline_.is_axis_level) {
    outline_.is_axis_level = value;
    const Bounds bounds = BoundsOf(outline_.shapes);
    outline_.axis_mm = value ? bounds.minimum.y : bounds.minimum.x;
    Changed();
  }
}

void OutlineTool::setTurnCuts(bool value) {
  if (value != turn_cuts_) {
    turn_cuts_ = value;
    Changed();
  }
}

void OutlineTool::SetNumber(double& number, double value) {
  if (std::isfinite(value)) {
    number = value;
    outline_ = Corrected(std::move(outline_));
  }
  Changed();
}

void OutlineTool::Changed() {
  preview_ = nullptr;
  without_ = nullptr;
  area_ = nullptr;
  if (is_active_ && !is_making_ && copy_ && part_) {
    without_ =
        std::make_shared<const Scene>(WithoutPart(*document_->scene(), copy_->object, *part_));
  }
  if (is_active_ && hasShapes()) {
    if (is_making_) {
      MakePreview();
    } else {
      auto facets = std::make_shared<std::vector<Facet>>();
      const std::vector<std::array<FlatPoint, 3>> areas = FilledAreas(outline_.shapes);
      facets->reserve(areas.size());
      for (const auto& corners : areas) {
        facets->push_back({ToWorld(corners[0]), ToWorld(corners[1]), ToWorld(corners[2])});
      }
      area_ = std::move(facets);
    }
  }
  emit changed();
}

void OutlineTool::MakePreview() {
  problem_.clear();
  const auto made = MakeOutline(outline_);
  if (const auto* const fault = std::get_if<OutlineFault>(&made)) {
    switch (*fault) {
      case OutlineFault::kEmpty:
        problem_ = tr("Nothing is left of this drawing. Holes take away all of it.");
        break;
      case OutlineFault::kCrossesAxis:
        problem_ = tr("The drawing is on both sides of the axis. Move one of them.");
        break;
      case OutlineFault::kFailed:
        problem_ = tr("No solid can be made of this drawing.");
        break;
    }
    return;
  }
  const bool cuts = outline_.is_on_face && (outline_.use == OutlineUse::kCut ||
                                            (outline_.use == OutlineUse::kTurn && turn_cuts_));
  Scene scene = *document_->scene();
  if (part_ && copy_) {
    const auto object = std::ranges::find(scene.objects, copy_->object, &Object::id);
    if (object == scene.objects.end() || *part_ >= object->parts.size()) {
      return;
    }
    Part& part = object->parts[*part_];
    part.mesh = std::get<MeshPtr>(made);
    part.surface = nullptr;
    part.ForgetSettings();
    part.outline = std::make_shared<const FlatOutline>(outline_);
    if (outline_.is_on_face && part.role != PartRole::kModifier) {
      part.role = cuts ? PartRole::kNegative : PartRole::kNormal;
    }
    made_ = *copy_;
    made_part_ = *part_;
    made_world_ = frame_;
    preview_ = std::make_shared<const Scene>(std::move(scene));
    return;
  }
  Part part;
  part.name = tr("Outline").toStdString();
  part.role = cuts ? PartRole::kNegative : PartRole::kNormal;
  part.mesh = std::get<MeshPtr>(made);
  part.outline = std::make_shared<const FlatOutline>(outline_);
  if (copy_) {
    auto added = WithPartAdded(scene, *copy_, std::move(part), frame_);
    if (!added) {
      return;
    }
    made_ = *copy_;
    made_part_ = std::ranges::find(added->objects, copy_->object, &Object::id)->parts.size() - 1;
    preview_ = std::make_shared<const Scene>(*std::move(added));
    return;
  }
  Matrix4 world = frame_;
  if (outline_.use == OutlineUse::kTurn) {
    // It stands upright, in the middle of where it was drawn.
    world = world * Matrix4::Translation(BoundsOf(outline_.shapes).center());
  }
  const std::size_t plate = NearestPlate(scene, world.TransformPoint(part.mesh->bounds().center()));
  Object object{document_->NewObjectId(), part.name, {}, {}};
  made_world_ = world;
  object.parts.push_back(std::move(part));
  object.instances.push_back({plate, Matrix4::Translation(scene.PlateOrigin(plate) * -1) * world});
  made_ = {object.id, 0};
  made_part_ = 0;
  scene.objects.push_back(std::move(object));
  preview_ = std::make_shared<const Scene>(std::move(scene));
}

void OutlineTool::apply() {
  if (!preview_) {
    return;
  }
  const ScenePtr made = preview_;
  const InstanceId copy = made_;
  const std::size_t part = made_part_;
  const QString name = isEditing() ? tr("Change Outline") : tr("Add Outline");
  setActive(false);
  document_->CommitPreview(name, *made);
  document_->SelectPart(copy, part);
}

Vec3d OutlineTool::ToWorld(const FlatPoint& point) const {
  return frame_.TransformPoint({point.x, point.y, 0});
}

void OutlineTool::AddLines(Lines& to, const FlatShape& shape, bool is_open) const {
  const std::vector<FlatPoint> points = PointsAlong(shape);
  const std::size_t count = points.size() - (is_open && !points.empty() ? 1 : 0);
  for (std::size_t i = 0; i < count; ++i) {
    to.push_back({ToWorld(points[i]), ToWorld(points[(i + 1) % points.size()])});
  }
}

OutlineTool::Lines OutlineTool::lines() const {
  Lines result;
  for (std::size_t i = 0; i < outline_.shapes.size(); ++i) {
    if (is_active_ && selected_ != i) {
      AddLines(result, outline_.shapes[i], false);
    }
  }
  return result;
}

OutlineTool::Lines OutlineTool::selected_lines() const {
  Lines result;
  if (!is_active_) {
    return result;
  }
  if (const FlatShape* const chosen = Chosen()) {
    AddLines(result, *chosen, false);
  } else if (drawn_) {
    const FlatShape shape = DrawnNow();
    AddLines(result, shape,
             shape.kind == FlatShape::Kind::kPath && shape.steps.back().end != shape.place);
  }
  return result;
}

OutlineTool::Lines OutlineTool::axis_line() const {
  // Also while drawing, if it was there before.
  if (!is_active_ || outline_.use != OutlineUse::kTurn) {
    return {};
  }
  if (is_making_ && !outline_.is_on_face) {
    const auto solid = MadeBounds();
    if (!solid) {
      return {};
    }
    // It stands on the plane, with its axis upright.
    const Vec3d foot = made_world_.TransformPoint({});
    const Vec3d up = Normalized(made_world_.TransformVector({0, 0, 1}));
    const double size = Length(solid->size());
    return {{foot - (up * (size / 8)), foot + (up * size)}};
  }
  const Bounds bounds = BoundsOf(outline_.shapes);
  const double more = std::max({bounds.size().x, bounds.size().y, 1.0}) / 4;
  const double at = outline_.axis_mm;
  if (outline_.is_axis_level) {
    return {{ToWorld({bounds.minimum.x - more, at}), ToWorld({bounds.maximum.x + more, at})}};
  }
  return {{ToWorld({at, bounds.minimum.y - more}), ToWorld({at, bounds.maximum.y + more})}};
}

std::vector<Vec3d> OutlineTool::corners() const {
  std::vector<Vec3d> result;
  const FlatShape* const chosen = drawn_ ? &*drawn_ : Chosen();
  if (is_active_ && chosen != nullptr && !(drawn_ && chosen->kind != FlatShape::Kind::kPath)) {
    for (const FlatPoint& corner : CornersOf(*chosen)) {
      result.push_back(ToWorld(corner));
    }
  }
  return result;
}

std::optional<Vec3d> OutlineTool::pointer_place() const {
  return is_active_ && !is_making_ && pen_ != Select && pointer_ ? std::optional(ToWorld(*pointer_))
                                                                 : std::nullopt;
}

Bounds OutlineTool::BoundsToShow() const {
  Bounds flat{{}, {100, 100, 0}};
  if (outline_.is_on_face || isEditing()) {
    flat = face_bounds_;
  } else if (!DocumentModel::IsDesign() && !document_->hasWorkPlane()) {
    flat.maximum = {document_->scene()->bed.width_mm, document_->scene()->bed.depth_mm, 0};
  } else {
    flat = {{-50, -50, 0}, {50, 50, 0}};
  }
  if (hasShapes()) {
    flat = is_making_ ? BoundsOf(outline_.shapes) : flat.MergedWith(BoundsOf(outline_.shapes));
  }
  if (!is_making_) {
    flat.minimum.y -= flat.size().y / 4;  // For the bar below.
  }
  const Bounds result = flat.Transformed(frame_);
  const auto solid = MadeBounds();
  if (!solid) {
    return result;
  }
  // A turned solid may stand somewhere else than its drawing.
  const bool stands = outline_.use == OutlineUse::kTurn && !outline_.is_on_face;
  return stands ? *solid : result.MergedWith(*solid);
}

std::optional<Bounds> OutlineTool::MadeBounds() const {
  if (!preview_) {
    return std::nullopt;
  }
  const auto object = std::ranges::find(preview_->objects, made_.object, &Object::id);
  if (object == preview_->objects.end() || made_.index >= object->instances.size()) {
    return std::nullopt;
  }
  return preview_->WorldBounds(*object, object->instances[made_.index]);
}

}  // namespace mulciber
