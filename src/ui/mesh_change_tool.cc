#include "mesh_change_tool.h"

#include <QLocale>
#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <utility>

#include "background.h"
#include "core/document/arrange.h"
#include "core/document/object_operation.h"
#include "core/document/screw_place.h"
#include "user_settings.h"

namespace mulciber {
namespace {

constexpr double kMostMm = 10'000;
constexpr double kNothing = 1e-6;

bool IsNothing(const Vec3d& v) { return Length(v) < kNothing; }

}  // namespace

MeshChangeTool::MeshChangeTool(QObject* parent) : QObject(parent) {}

MeshChangeTool::~MeshChangeTool() { StopWork(); }

void MeshChangeTool::setEdit(MeshEditTool* edit) {
  if (edit == edit_) {
    return;
  }
  if (edit_) {
    disconnect(edit_, nullptr, this, nullptr);
  }
  edit_ = edit;
  if (edit_) {
    connect(edit_, &MeshEditTool::changed, this, &MeshChangeTool::EditChanged);
  }
  EditChanged();
  emit editChanged();
}

void MeshChangeTool::EditChanged() {
  if (!edit_ || !edit_->isEditing()) {
    if (mode_ != Mode::Off) {
      setMode(static_cast<int>(Mode::Off));
    }
    return;
  }
  if (mode_ == Mode::Off) {
    return;
  }
  const MeshElements* const elements = edit_->elements();
  if (elements == nullptr) {
    if (extruded_ || running_) {
      StopWork();
      shown_.reset();
      ForgetLook();
      extruded_.reset();
      bounds_.reset();
      hovered_edge_ = {};
      seen_selection_ = -1;
      emit changed();
    }
    return;
  }
  const bool is_other_scene = base_ && base_ != edit_->document()->scene();
  if (edit_->selectionNumber() == seen_selection_ && !is_other_scene) {
    return;
  }
  seen_selection_ = edit_->selectionNumber();
  if (seen_mesh_ != elements->mesh()) {
    seen_mesh_ = elements->mesh();
    ClearNumbers();
  }
  extruded_.reset();
  bounds_.reset();
  hollow_side_.reset();
  if (!edit_->selection().empty()) {
    extruded_ = mode_ == Mode::Extrude ? FindToExtrude(*elements, edit_->selection(), World())
                                       : ToExtrude();
    bounds_ = edit_->BoundsToShow();
  }
  // Even while the old one is being worked on, as that is about something else.
  StopWork();
  shown_.reset();
  ForgetLook();
  Update();
}

void MeshChangeTool::setMode(int mode) {
  const auto chosen = static_cast<Mode>(mode);
  if (chosen == mode_ || mode < 0 || mode > static_cast<int>(Mode::Thicken) ||
      (chosen != Mode::Off && (!edit_ || !edit_->isEditing()))) {
    return;
  }
  StopWork();
  mode_ = chosen;
  way_ = Way::Normal;
  edge_way_.reset();
  hovered_edge_ = {};
  shown_.reset();
  ForgetLook();
  base_.reset();
  problem_.clear();
  edge_length_ = 0;  // Another selection has other triangles.
  other_side_ = false;
  may_cut_ = false;
  hollow_side_.reset();
  arrow_.clear();
  extruded_.reset();
  bounds_.reset();
  seen_selection_ = -1;
  seen_mesh_.reset();
  ClearNumbers();
  emit changed();
  if (mode_ != Mode::Off) {
    EditChanged();
  }
}

void MeshChangeTool::ClearNumbers() {
  amounts_ = mode_ == Mode::Scale ? Vec3d{100, 100, 100} : Vec3d();
  drag_.reset();
  distance_ = 0;
}

void MeshChangeTool::SetAmount(double Vec3d::*axis, double value) {
  if (!std::isfinite(value) || mode_ == Mode::Off || mode_ >= Mode::Extrude) {
    return;
  }
  constexpr double kLeastPercent = 0.01;
  constexpr double kMostPercent = 100'000;
  Vec3d amounts = amounts_;
  if (mode_ == Mode::Scale) {
    // Zero can't be undone by scaling again, and flattens everything.
    const double percent = std::clamp(value, kLeastPercent, kMostPercent);
    if (is_proportional_) {
      amounts = {percent, percent, percent};
    } else {
      amounts.*axis = percent;
    }
  } else {
    amounts.*axis = std::clamp(value, -kMostMm, kMostMm);
  }
  if (amounts != amounts_) {
    amounts_ = amounts;
    Update();
  }
}

void MeshChangeTool::setX(double value) { SetAmount(&Vec3d::x, value); }
void MeshChangeTool::setY(double value) { SetAmount(&Vec3d::y, value); }
void MeshChangeTool::setZ(double value) { SetAmount(&Vec3d::z, value); }

void MeshChangeTool::setProportional(bool is_proportional) {
  if (is_proportional != is_proportional_) {
    is_proportional_ = is_proportional;
    emit changed();
  }
}

void MeshChangeTool::setReach(double millimeters) {
  const double reach = std::isfinite(millimeters) ? std::clamp(millimeters, 0.0, kMostMm) : reach_;
  if (reach != reach_) {
    reach_ = reach;
    Update();
  }
}

void MeshChangeTool::setDistance(double millimeters) {
  if (mode_ != Mode::Extrude || !std::isfinite(millimeters)) {
    return;
  }
  const double distance = std::clamp(millimeters, -kMostMm, kMostMm);
  if (distance != distance_) {
    distance_ = distance;
    Update();
  }
}

void MeshChangeTool::setWay(int way) {
  const auto chosen = static_cast<Way>(way);
  if (way < 0 || way > static_cast<int>(Way::Free) ||
      (chosen == way_ && chosen != Way::Edge && chosen != Way::View)) {
    return;
  }
  const Vec3d before = Direction();
  way_ = chosen;
  edge_way_.reset();
  hovered_edge_ = {};
  if (way_ == Way::Free) {
    free_way_ = before;
  } else if (way_ == Way::View) {
    view_way_ = view_direction_;
  }
  Update();
}

void MeshChangeTool::SetDirection(const Vec3d& direction) {
  way_ = Way::Free;
  free_way_ = direction;
  Update();
}

void MeshChangeTool::SetDirectionPart(double Vec3d::*axis, double value) {
  if (!std::isfinite(value)) {
    return;
  }
  Vec3d direction = way_ == Way::Free ? free_way_ : Direction();
  direction.*axis = std::clamp(value, -kMostMm, kMostMm);
  SetDirection(direction);
}

void MeshChangeTool::setDirectionX(double value) { SetDirectionPart(&Vec3d::x, value); }
void MeshChangeTool::setDirectionY(double value) { SetDirectionPart(&Vec3d::y, value); }
void MeshChangeTool::setDirectionZ(double value) { SetDirectionPart(&Vec3d::z, value); }

void MeshChangeTool::setTipSize(double millimeters) {
  constexpr double kLeastMm = 0.001;
  const double size =
      std::isfinite(millimeters) ? std::clamp(millimeters, kLeastMm, kMostMm) : tip_size_;
  if (size != tip_size_) {
    tip_size_ = size;
    Update();
  }
}

void MeshChangeTool::setMakesSolid(bool makes_solid) {
  if (makes_solid != makes_solid_) {
    makes_solid_ = makes_solid;
    Update();
  }
}

template <typename T>
void MeshChangeTool::Set(T& own, T value) {
  if (value != own) {
    own = value;
    Update();
  }
}

void MeshChangeTool::setLineUpTo(int line_up) {
  if (line_up >= 0 && line_up <= static_cast<int>(LineUp::kAlongZ)) {
    Set(line_up_to_, static_cast<LineUp>(line_up));
  }
}

void MeshChangeTool::setMergesAll(bool merges_all) { Set(merges_all_, merges_all); }

void MeshChangeTool::setMergeDistance(double millimeters) {
  if (std::isfinite(millimeters)) {
    Set(merge_distance_, std::clamp(millimeters, 0.0, kMostMm));
  }
}

void MeshChangeTool::setTimes(int times) {
  constexpr int kMostTimes = 6;
  Set(times_, std::clamp(times, 1, kMostTimes));
}

void MeshChangeTool::setEdgeLength(double millimeters) {
  if (std::isfinite(millimeters)) {
    Set(edge_length_, std::clamp(millimeters, 0.0, kMostMm));
  }
}

void MeshChangeTool::setKeepsSharp(bool keeps) { Set(keeps_sharp_, keeps); }

void MeshChangeTool::setKeptPercent(double percent) {
  if (std::isfinite(percent)) {
    Set(kept_percent_, std::clamp(percent, 0.0, 100.0));
  }
}

void MeshChangeTool::setLargestChange(double millimeters) {
  if (std::isfinite(millimeters)) {
    Set(largest_change_, std::clamp(millimeters, 0.0, kMostMm));
  }
}

void MeshChangeTool::setStrength(int percent) { Set(strength_, std::clamp(percent, 1, 100)); }

void MeshChangeTool::setStitchDistance(double millimeters) {
  constexpr double kMostStitchedMm = 10;
  if (std::isfinite(millimeters)) {
    Set(stitch_distance_, std::clamp(millimeters, 0.0, kMostStitchedMm));
  }
}

void MeshChangeTool::setLongestHole(double millimeters) {
  if (std::isfinite(millimeters)) {
    Set(longest_hole_, std::clamp(millimeters, 0.0, kMostMm));
  }
}

void MeshChangeTool::setPrecision(double millimeters) {
  constexpr double kCoarsestMm = 100;
  if (std::isfinite(millimeters)) {
    Set(precision_, std::clamp(millimeters, 0.0, kCoarsestMm));
  }
}

void MeshChangeTool::setWidestGap(double millimeters) {
  constexpr double kWidestMm = 1000;
  if (std::isfinite(millimeters)) {
    Set(widest_gap_, std::clamp(millimeters, 0.0, kWidestMm));
  }
}

void MeshChangeTool::setFilling(int filling) {
  if (filling >= 0 && filling <= static_cast<int>(HoleFilling::kCurved)) {
    Set(filling_, static_cast<HoleFilling>(filling));
  }
}

void MeshChangeTool::setThickness(double millimeters) {
  constexpr double kThinnestMm = 0.01;
  constexpr double kThickestMm = 1000;
  if (std::isfinite(millimeters)) {
    Set(thickness_, std::clamp(millimeters, kThinnestMm, kThickestMm));
  }
}

void MeshChangeTool::setOtherSide(bool other_side) { Set(other_side_, other_side); }
void MeshChangeTool::setMayCut(bool may_cut) { Set(may_cut_, may_cut); }

void MeshChangeTool::setRemovesWalls(bool removes_walls) { Set(removes_walls_, removes_walls); }

QString MeshChangeTool::ThickenSummary() const {
  const ChangedObjects& objects = shown_->objects;
  QString text = tr("Surfaces that become solid: %L1.").arg(objects.fixed);
  if (objects.short_of > 0) {
    text += ' ' + tr("There is less room behind %L1 triangles, so it is thinner there. They are "
                     "marked.")
                      .arg(objects.short_of);
  }
  if (objects.cut_away > 0) {
    text += ' ' + tr("Triangles of the old surface that are cut: %L1.").arg(objects.cut_away);
  }
  return text;
}

QString MeshChangeTool::FailureText(const Failure& failure) const {
  if (failure.error == ObjectChangeError::kFailed) {
    if (mode_ == Mode::Wrap && failure.where) {
      return tr(
          "The new surface doesn't fit to what is around the area at the marked places. Select a "
          "bit more there, or use a finer precision.");
    }
    if (mode_ == Mode::Wrap && !edit_->selection().empty()) {
      return tr(
          "The new surface doesn't fit to what is around the area. Select a bit more "
          "around it, or use a finer precision.");
    }
    if (mode_ == Mode::Thicken && failure.where) {
      return way_ == Way::Normal
                 ? tr("This doesn't fit at the marked places. Use less, the other side, or let the "
                      "surface be cut there. Repairing it first can help too.")
                 : tr("This doesn't fit at the marked places, or the surface runs along this "
                      "direction there. Use less, or another direction.");
    }
  }
  return MeshEditTool::ProblemText(failure.error);
}

void MeshChangeTool::MakeArrow() {
  arrow_.clear();
  if (mode_ != Mode::Thicken || !hollow_side_) {
    return;
  }
  const Vec3d way = Direction() * (other_side_ ? -1 : 1);
  if (IsNothing(way)) {
    return;
  }
  constexpr double kPartOfSize = 0.15;
  const Bounds box = edit_->document()->scene()->WorldBounds().value_or(Bounds());
  const Bounds around = bounds_.value_or(box);
  const double length = thickness_ + kPartOfSize * Length(around.maximum - around.minimum);
  const Matrix4 frame = ScrewToWorld({hollow_side_->place, way});
  const auto place = [&](double x, double y, double z) {
    return frame.TransformPoint({x * length, y * length, z * length});
  };
  constexpr double kHead = 0.2;
  constexpr double kHeadWidth = 0.08;
  arrow_ = {{place(0, 0, 0), place(0, 0, 1)}};
  for (const auto& [x, y] :
       {std::pair(1, 0), std::pair(-1, 0), std::pair(0, 1), std::pair(0, -1)}) {
    arrow_.push_back({place(0, 0, 1), place(x * kHeadWidth, y * kHeadWidth, 1 - kHead)});
  }
}

QString MeshChangeTool::RepairSummary() const {
  const std::size_t count = shown_->objects.fixed;
  switch (mode_) {
    case Mode::Stitch:
      return tr("Open edges that are joined: %L1. The surface moves by up to %2.")
          .arg(count)
          .arg(UserSettings::Instance().SmallLengthText(shown_->objects.change_mm));
    case Mode::FillHoles:
      return tr("Holes that are filled: %L1.").arg(count);
    case Mode::TurnFaces:
      return tr("Triangles that are turned over: %L1.").arg(count);
    case Mode::RemoveFaulty:
      return tr("Double and flat triangles that are removed: %L1.").arg(count);
    case Mode::SplitShared:
      return tr("Edges that are separated: %L1.").arg(count);
    case Mode::ResolveCrossings:
      return tr("Shells that are cut, or joined with another: %L1.").arg(count);
    case Mode::Thicken:
      return ThickenSummary();
    default: {
      if (const std::size_t area = shown_->objects.selected.triangles.size(); area > 0) {
        return tr("Triangles of the new area: %L1. It is up to %2 away from the old one.")
            .arg(area)
            .arg(UserSettings::Instance().SmallLengthText(shown_->objects.change_mm));
      }
      const Part* const part = FindPart(shown_->objects.scene, edit_->place());
      return tr("Triangles of the new surface: %L1. It is up to %2 away from the old one.")
          .arg(part != nullptr ? part->mesh->triangles().size() : 0)
          .arg(UserSettings::Instance().SmallLengthText(shown_->objects.change_mm));
    }
  }
}

QString MeshChangeTool::NothingToRepair() const {
  const bool has_selection = edit_ && !edit_->selection().empty();
  switch (mode_) {
    case Mode::Stitch:
      return has_selection ? tr("No open edges of the selection are that near to each other.")
                           : tr("No open edges are that near to each other.");
    case Mode::FillHoles:
      if (has_selection) {
        return tr("The selection has no edge of a hole that can be filled.");
      }
      return longest_hole_ > 0 ? tr("There is no hole that is so small.")
                               : tr("There is no hole that can be filled.");
    case Mode::TurnFaces:
      return has_selection ? tr("Select triangles or shells to turn them over, or nothing to find "
                                "those that face the wrong way.")
                           : tr("All triangles face the right way.");
    case Mode::RemoveFaulty:
      return tr("There are no double or flat triangles.");
    case Mode::SplitShared:
      return tr("No edge has more than two triangles.");
    case Mode::ResolveCrossings:
      return tr(
          "There is no crossing between closed shells. Fill holes first, or rebuild the surface.");
    case Mode::Thicken:
      return has_selection
                 ? tr("The selected shells are closed already, so they have no open side.")
                 : tr("All shells are closed already, so there is no surface to thicken.");
    default:
      return has_selection ? tr("Select triangles or shells, or nothing to rebuild the whole part.")
                           : tr("There is nothing to rebuild.");
  }
}

QString MeshChangeTool::summary() const {
  if (!shown_ || !base_) {
    return {};
  }
  if (isRepair()) {
    return RepairSummary();
  }
  if (mode_ == Mode::Smooth) {
    return tr("The surface moves by up to %1.")
        .arg(UserSettings::Instance().SmallLengthText(shown_->objects.change_mm));
  }
  const Part* const before = FindPart(*base_, edit_->place());
  const Part* const after = FindPart(shown_->objects.scene, edit_->place());
  if (mode_ <= Mode::LineUp || before == nullptr || after == nullptr) {
    return {};
  }
  const auto count = [](const Part& part) {
    return QLocale().toString(static_cast<qulonglong>(part.mesh->triangles().size()));
  };
  QString counts =
      tr("Triangles of the part: %1, and %2 before.").arg(count(*after), count(*before));
  if (mode_ != Mode::Remesh) {
    return counts;
  }
  return counts + ' ' +
         tr("The surface moves by up to %1.")
             .arg(UserSettings::Instance().SmallLengthText(shown_->objects.change_mm));
}

QString MeshChangeTool::NothingToDo() const {
  switch (mode_) {
    case Mode::LineUp:
      return tr("These are lined up already.");
    case Mode::Merge:
      return merges_all_ ? tr("Select at least two vertices.")
                         : tr("None of these are that near to each other.");
    case Mode::AddFaces:
      return tr(
          "Select open edges that follow each other, two rows of them, or three or four "
          "vertices.");
    case Mode::Divide:
      return tr("Select edges, triangles or shells.");
    case Mode::Remesh:
      return tr("Select triangles or shells. Those at lines between colors stay.");
    case Mode::Simplify:
      return tr(
          "No triangle can be taken out with these limits. The outline and lines between "
          "colors stay.");
    case Mode::Smooth:
      return tr("There is nothing to smooth here. The outline of selected triangles stays.");
    default:
      return isRepair() ? NothingToRepair() : QString();
  }
}

Matrix4 MeshChangeTool::World() const {
  return WorldOf(*edit_->document()->scene(), edit_->place());
}

Matrix4 MeshChangeTool::Axes() const {
  if (!edit_ || !edit_->isEditing()) {
    return {};
  }
  const DocumentModel& document = *edit_->document();
  return document.usesObjectAxes() ? AxesOf(World())
                                   : AxesOf(document.work_plane().value_or(Matrix4()));
}

Vec3d MeshChangeTool::Direction() const {
  const Vec3d normal = mode_ == Mode::Thicken && hollow_side_ ? hollow_side_->direction
                       : extruded_                            ? extruded_->normal
                                                              : Vec3d{0, 0, 1};
  switch (way_) {
    case Way::X:
      return Axes().TransformVector({1, 0, 0});
    case Way::Y:
      return Axes().TransformVector({0, 1, 0});
    case Way::Z:
      return Axes().TransformVector({0, 0, 1});
    case Way::View:
      return view_way_;
    case Way::Edge:
      return edge_way_.value_or(normal);
    case Way::Free:
      return IsNothing(free_way_) ? free_way_ : Normalized(free_way_);
    default:
      return normal;
  }
}

bool MeshChangeTool::isPending() const {
  if (!hasSelection()) {
    return false;
  }
  switch (mode_) {
    case Mode::Off:
      return false;
    case Mode::Extrude:
      return std::abs(distance_) >= kNothing && !isChoosingEdge() && !IsNothing(Direction());
    case Mode::Scale:
      return drag_ || !IsNothing(amounts_ - Vec3d{100, 100, 100});
    case Mode::Move:
    case Mode::Rotate:
      return drag_ || !IsNothing(amounts_);
    case Mode::Thicken:
      return !IsNothing(Direction());
    default:
      return true;
  }
}

Matrix4 MeshChangeTool::ChangeByNumbers() const {
  Matrix4 change;
  switch (mode_) {
    case Mode::Move:
      change = Matrix4::Translation(amounts_);
      break;
    case Mode::Rotate:
      change = RotationAround(Axis::kZ, amounts_.z, {}) * RotationAround(Axis::kY, amounts_.y, {}) *
               RotationAround(Axis::kX, amounts_.x, {});
      break;
    case Mode::Scale:
      change = ScalingAround(amounts_ * 0.01, {});
      break;
    default:
      return {};
  }
  const Matrix4 frame = Matrix4::Translation(bounds_.value_or(Bounds()).center()) * Axes();
  return frame * change * frame.Inverse().value_or(Matrix4());
}

Matrix4 MeshChangeTool::HandleFrame() const {
  const Vec3d middle = bounds_.value_or(Bounds()).center();
  if (mode_ == Mode::Extrude) {
    const Vec3d direction = IsNothing(Direction()) ? Vec3d{0, 0, 1} : Direction();
    return ScrewToWorld({middle + direction * distance_, direction});
  }
  return Matrix4::Translation(ChangeByNumbers().TransformPoint(middle)) * Axes();
}

void MeshChangeTool::Drag(const Matrix4& frame, const Matrix4& change) {
  drag_ = frame * change * frame.Inverse().value_or(Matrix4()) * ChangeByNumbers();
  Update();
}

void MeshChangeTool::reset() {
  if (mode_ > Mode::Extrude) {
    setMode(static_cast<int>(Mode::Off));
    return;
  }
  ClearNumbers();
  if (way_ == Way::Edge) {
    way_ = Way::Normal;
  }
  Update();
}

void MeshChangeTool::Update() {
  if (!isPending()) {
    StopWork();
    shown_.reset();
    ForgetLook();
    base_.reset();
    problem_.clear();
    if ((mode_ == Mode::Extrude || mode_ == Mode::Thicken) && way_ == Way::Free &&
        IsNothing(free_way_)) {
      problem_ = tr("Type another direction than 0, 0, 0.");
    }
  } else if (running_ && mode_ <= Mode::Extrude) {
    // Ends first, so that something is seen while dragging.
    is_outdated_ = true;
  } else {
    // Without a handle nothing is dragged, and the old work may take long.
    const bool applies = applies_when_ready_;
    StopWork();
    StartWork();
    applies_when_ready_ = applies && running_;
  }
  MakeArrow();
  emit changed();
}

void MeshChangeTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
  is_outdated_ = false;
  applies_when_ready_ = false;
}

std::optional<MeshJob> MeshChangeTool::MakeJob() {
  const MeshElements& elements = *edit_->elements();
  const ElementSet& selection = edit_->selection();
  const Matrix4 world = World();
  const auto by_moving = [&](const Matrix4& change, double reach_mm) -> std::optional<MeshJob> {
    running_change_ = change;
    running_moves_alike_ = true;
    auto settings = SettingsForMoving(world, change, reach_mm);
    if (!settings) {
      return std::nullopt;
    }
    return MeshJob{.operation = "move_vertices",
                   .selection = ForOperation(elements, selection),
                   .settings = *std::move(settings)};
  };
  running_moves_alike_ = false;
  const auto scale = [this] {
    const Scene& scene = *edit_->document()->scene();
    const auto object = std::ranges::find(scene.objects, edit_->place().copy.object, &Object::id);
    return LargestScale(*object, object->parts.at(edit_->place().part));
  };
  switch (mode_) {
    case Mode::Extrude: {
      const bool is_own = way_ == Way::OwnNormal;
      const Vec3d move = is_own ? Vec3d() : Direction() * distance_;
      auto settings = SettingsForExtruding(world, {.move = move,
                                                   .own_way_mm = is_own ? distance_ : 0,
                                                   .tip_mm = tip_size_,
                                                   .makes_solid = makes_solid_});
      if (!settings) {
        return std::nullopt;
      }
      running_change_ = Matrix4::Translation(move);
      running_moves_alike_ = !is_own;
      return MeshJob{.operation = "extrude",
                     .selection = extruded_.value_or(ToExtrude()).selection,
                     .settings = *std::move(settings)};
    }
    case Mode::LineUp:
      return by_moving(LineUpChange(elements, selection, world, Axes(), line_up_to_), 0);
    case Mode::Merge:
      return ToMerge(elements, selection, world,
                     merges_all_ ? std::nullopt : std::optional(merge_distance_));
    case Mode::AddFaces:
      return ToAddFaces(elements, selection);
    case Mode::Divide:
      return ToDivide(elements, selection, times_);
    case Mode::Remesh: {
      const Part& part = *FindPart(*edit_->document()->scene(), edit_->place());
      used_edge_length_ = EdgeLengthFor(elements, selection, scale(), edge_length_);
      return ToRemesh(part, elements, selection, scale(), used_edge_length_, keeps_sharp_);
    }
    case Mode::Simplify: {
      const Scene& scene = *edit_->document()->scene();
      const auto object = std::ranges::find(scene.objects, edit_->place().copy.object, &Object::id);
      const Part& part = object->parts.at(edit_->place().part);
      constexpr double kPercent = 100;
      return ToSimplify(part, elements, selection, LargestScale(*object, part),
                        {.kept_share = kept_percent_ / kPercent, .most_mm = largest_change_});
    }
    case Mode::Smooth: {
      constexpr double kPercent = 100;
      return ToSmooth(elements, selection, strength_ / kPercent);
    }
    case Mode::Stitch:
      return ToStitch(elements, selection, scale(), stitch_distance_);
    case Mode::FillHoles:
      return ToFillHoles(elements, selection, scale(), longest_hole_, filling_);
    case Mode::TurnFaces:
      return ToTurnFaces(elements, selection);
    case Mode::RemoveFaulty:
      return MeshJob{
          .operation = "remove_faulty", .selection = {}, .settings = {}, .takes_all = true};
    case Mode::SplitShared:
      return MeshJob{.operation = "split_shared",
                     .selection = {},
                     .settings = {{"remove_walls", removes_walls_ ? 1 : 0}},
                     .takes_all = true};
    case Mode::ResolveCrossings:
      return MeshJob{
          .operation = "resolve_intersections", .selection = {}, .settings = {}, .takes_all = true};
    case Mode::Wrap:
      return ToRebuild(elements, selection, scale(), precision_, widest_gap_);
    case Mode::Thicken:
      return ToThicken(elements, selection, world,
                       {.thickness_mm = thickness_,
                        .other_side = other_side_,
                        .way = way_ == Way::Normal ? std::nullopt : std::optional(Direction()),
                        .may_cut = may_cut_});
    default:
      return by_moving(drag_ ? *drag_ : ChangeByNumbers(), reach_);
  }
}

void MeshChangeTool::StartWork() {
  if (edit_->elements() == nullptr) {
    return;
  }
  std::optional<MeshJob> job = MakeJob();
  if (!job) {
    problem_ = MeshEditTool::ProblemText(ObjectChangeError::kFailed);
    return;
  }
  if (job->selection.empty() && !job->takes_all) {
    shown_.reset();
    ForgetLook();
    problem_ = NothingToDo();
    return;
  }
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  base_ = edit_->document()->scene();
  RunInBackground<Result>(
      this,
      [work, scene = base_, place = edit_->place(), job = *std::move(job),
       // What a repair has done is best seen as triangles.
       kind = isRepair() ? ElementKind::kTriangle : edit_->selection().kind(),
       finds_hollow_side = mode_ == Mode::Thicken && !hollow_side_,
       finds_look = !running_moves_alike_]() -> Result {
        MemoryBudget memory;
        Result all;
        if (finds_hollow_side) {
          try {
            all.hollow_side =
                FindHollowSide(*FindPart(*scene, place)->mesh, job.selection.triangles,
                               WorldOf(*scene, place), memory);
          } catch (const std::bad_alloc&) {
            all.hollow_side.reset();  // Then the operation says so.
          }
        }
        std::vector<std::uint32_t> where;
        auto done = WithOperation(*scene, place, job.operation, job.selection, job.settings, *work,
                                  memory, &where);
        if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
          Failure failure{.error = *error, .where = nullptr};
          if (!where.empty()) {
            const MeshElements elements(FindPart(*scene, place)->mesh);
            failure.where = std::make_shared<const ElementLook>(LookOf(
                elements, FromOperation(elements, {.triangles = where}, ElementKind::kTriangle),
                WorldOf(*scene, place)));
          }
          all.done = std::move(failure);
          return all;
        }
        Shown result{.objects = std::get<ChangedObjects>(std::move(done)), .look = nullptr};
        if (finds_look && result.objects.is_changed) {
          const MeshElements elements(FindPart(result.objects.scene, place)->mesh);
          result.look = std::make_shared<const ElementLook>(
              LookOf(elements, FromOperation(elements, result.objects.selected, kind),
                     WorldOf(result.objects.scene, place)));
        }
        all.done = std::make_shared<const Shown>(std::move(result));
        return all;
      },
      [this, work](const Result& result) { Receive(work, result); });
}

void MeshChangeTool::ForgetLook() {
  look_.reset();
  problem_place_.reset();
}

void MeshChangeTool::MarkProblem(std::shared_ptr<const ElementLook> where) {
  look_ = std::move(where);
  if (!look_ || look_->facets.empty()) {
    return;
  }
  const Vec3d start = look_->facets.front().front();
  ProblemPlace place{.bounds = {start, start}, .facing = {}};
  for (const auto& [a, b, c] : look_->facets) {
    for (const Vec3d& corner : {a, b, c}) {
      place.bounds = place.bounds.MergedWith({corner, corner});
    }
    place.facing = place.facing + Cross(b - a, c - a);
  }
  problem_place_ = place;
}

void MeshChangeTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  const bool is_outdated = is_outdated_;
  const bool applies = applies_when_ready_;
  StopWork();
  problem_.clear();
  shown_.reset();
  ForgetLook();
  if (result.hollow_side) {
    hollow_side_ = result.hollow_side;
  }
  MakeArrow();
  if (const auto* failure = std::get_if<Failure>(&result.done)) {
    problem_ = FailureText(*failure);
    MarkProblem(failure->where);
  } else if (const auto& done = std::get<std::shared_ptr<const Shown>>(result.done);
             done->objects.is_changed) {
    shown_ = done;
    look_ = done->look;
    if (const MeshElements* const elements = edit_->elements();
        elements != nullptr && running_moves_alike_) {
      look_ = std::make_shared<const ElementLook>(
          LookOf(*elements, edit_->selection(), running_change_ * World()));
    }
  } else {
    problem_ = NothingToDo();
  }
  if (is_outdated) {
    StartWork();
    applies_when_ready_ = applies;
  } else if (applies) {
    if (shown_) {
      Commit();
    } else if (mode_ <= Mode::Extrude) {
      reset();
    }
  }
  emit changed();
}

void MeshChangeTool::apply() {
  if (!isPending()) {
    return;
  }
  if (running_) {
    applies_when_ready_ = true;
  } else if (shown_) {
    Commit();
  }
}

void MeshChangeTool::Commit() {
  const std::shared_ptr<const Shown> done = shown_;
  const std::array names = {QString(),
                            //: The names of undo steps. %1 is what was selected, such as "3 edges".
                            tr("Move %1"), tr("Rotate %1"), tr("Scale %1"), tr("Extrude %1"),
                            tr("Line Up %1"), tr("Merge %1"), tr("Add Faces at %1"),
                            tr("Divide %1"), tr("Remesh %1"), tr("Simplify %1"), tr("Smooth %1"),
                            tr("Stitch Open Edges"), tr("Fill Holes"), tr("Turn Faces"),
                            tr("Remove Faulty Triangles"), tr("Separate Shared Edges"),
                            tr("Resolve Crossings"), tr("Rebuild Surface"), tr("Thicken Surface")};
  static_assert(names.size() == static_cast<std::size_t>(Mode::Thicken) + 1);
  const QString& name = names.at(static_cast<std::size_t>(mode_));
  const QString step = isRepair() ? name : name.arg(edit_->summary());
  const bool was_repair = isRepair();
  ClearNumbers();
  shown_.reset();
  ForgetLook();
  base_.reset();
  if (mode_ > Mode::Extrude) {
    setMode(static_cast<int>(Mode::Off));
  }
  if (was_repair) {
    edit_->setKind(static_cast<int>(MeshEditTool::Kind::Triangles));
  }
  edit_->Commit(step, done->objects);
  emit changed();
}

std::optional<std::uint32_t> MeshChangeTool::EdgeAt(const std::optional<PickHit>& hit) const {
  const MeshElements* const elements = edit_ ? edit_->elements() : nullptr;
  if (!hit || hit->is_on_cut || elements == nullptr ||
      hit->triangle >= elements->triangles().size()) {
    return std::nullopt;
  }
  const std::uint32_t edge =
      ElementAt(*elements, ElementKind::kEdge, static_cast<std::uint32_t>(hit->triangle),
                hit->point, World());
  return edge == MeshElements::kNone ? std::nullopt : std::optional(edge);
}

void MeshChangeTool::HoverEdge(const std::optional<PickHit>& hit) {
  const auto edge = isChoosingEdge() ? EdgeAt(hit) : std::nullopt;
  if (!edge) {
    if (!hovered_edge_.lines.empty()) {
      hovered_edge_ = {};
      emit changed();
    }
    return;
  }
  ElementSet set = edit_->elements()->None(ElementKind::kEdge);
  set.Set(*edge, true);
  hovered_edge_ = LookOf(*edit_->elements(), set, World());
  emit changed();
}

void MeshChangeTool::ClickEdge(const std::optional<PickHit>& hit) {
  const auto edge = isChoosingEdge() ? EdgeAt(hit) : std::nullopt;
  if (!edge) {
    return;
  }
  const MeshElements& elements = *edit_->elements();
  const auto& [a, b] = elements.edges()[*edge];
  const Vec3d along =
      World().TransformVector(ToDouble(elements.Position(b)) - ToDouble(elements.Position(a)));
  if (IsNothing(along)) {
    return;
  }
  // Away from the surface rather than into it.
  const bool goes_in = extruded_ && Dot(along, extruded_->normal) < 0;
  edge_way_ = Normalized(along) * (goes_in ? -1 : 1);
  hovered_edge_ = {};
  Update();
}

void MeshChangeTool::RefuseClick() {
  problem_ = tr("Press Apply first, or Escape to take this back.");
  emit changed();
}

}  // namespace mulciber
