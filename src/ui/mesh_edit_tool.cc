#include "mesh_edit_tool.h"

#include <QElapsedTimer>
#include <QLocale>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <utility>

#include "background.h"
#include "core/document/mesh_change.h"
#include "core/document/part_edit.h"
#include "core/geometry/mesh_check.h"
#include "core/input/input_map.h"

namespace mulciber {

MeshEditTool::MeshEditTool(QObject* parent) : QObject(parent) {
  look_timer_.setSingleShot(true);
  connect(&look_timer_, &QTimer::timeout, this, [this] {
    QElapsedTimer time;
    time.start();
    UpdateLook();
    emit changed();
    // Most of the time is left for following the pointer.
    constexpr qint64 kLongest = 400;
    look_timer_.setInterval(static_cast<int>(std::min(2 * time.elapsed(), kLongest)));
  });
}

MeshEditTool::~MeshEditTool() {
  if (running_) {
    running_->Cancel();
  }
}

void MeshEditTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  End();
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &MeshEditTool::DocumentChanged);
    connect(document_, &DocumentModel::selectionChanged, this, [this] {
      if (state_ == State::kEditing && !document_->selection().empty()) {
        End();
      }
    });
    connect(document_, &DocumentModel::opened, this, &MeshEditTool::End);
  }
  emit documentChanged();
}

void MeshEditTool::setActive(bool active) {
  if (active == isActive() || !document_) {
    return;
  }
  if (!active) {
    if (isEditing()) {
      leaveAsItIs();
    } else {
      End();
    }
    return;
  }
  state_ = State::kChoosing;
  problem_.clear();
  if (document_->selection().size() == 1) {
    const InstanceId copy = *document_->selection().begin();
    const Scene& scene = *document_->scene();
    const auto object = std::ranges::find(scene.objects, copy.object, &Object::id);
    const auto part = document_->selected_part();
    if (object != scene.objects.end() && (part || object->parts.size() == 1)) {
      Choose({copy, part.value_or(0)});
      return;
    }
  }
  emit changed();
}

void MeshEditTool::Choose(const EditedPart& place) {
  const Scene& scene = *document_->scene();
  if (FindPart(scene, place) == nullptr) {
    return;
  }
  const auto object = std::ranges::find(scene.objects, place.copy.object, &Object::id);
  if (!CanEditParts(*object)) {
    problem_ = tr("A copy of “%1” is locked.").arg(QString::fromStdString(object->name));
    emit changed();
    return;
  }
  problem_.clear();
  place_ = place;
  state_ = State::kAsking;
  if (copyCount() > 1 || losesSettings()) {
    emit changed();
    emit asked();
  } else {
    enter(false);
  }
}

void MeshEditTool::enter(bool alone) {
  if (state_ != State::kAsking) {
    return;
  }
  if (alone) {
    const ObjectId id = document_->NewObjectId();
    if (auto scene = WithCopyAlone(*document_->scene(), place_.copy, id)) {
      place_.copy = {id, 0};
      document_->Apply(tr("Make Copy Separate"), *std::move(scene), {});
    }
  }
  // Before the state changes, since the mode ends when something is selected.
  document_->clearSelection();
  state_ = State::kEditing;
  steps_scene_ = document_->scene();
  const Part* const part = FindPart(*document_->scene(), place_);
  first_mesh_ = part != nullptr ? part->mesh : nullptr;
  Learn();
  emit changed();
}

void MeshEditTool::End() {
  if (state_ == State::kOff) {
    return;
  }
  state_ = State::kOff;
  is_in_list_ = false;
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
  is_checking_ = false;
  first_mesh_.reset();
  mesh_.reset();
  known_.reset();
  LearnShells();
  problem_.clear();
  remembered_.clear();
  saved_.clear();
  saved_known_.reset();
  sources_.reset();
  sources_mesh_.reset();
  emit savedChanged();
  ForgetSteps();
  steps_scene_.reset();
  brush_.reset();
  brush_place_ = {};
  selection_ = {};
  ++selection_number_;
  UpdateLook();
  ForgetHovered();
  emit changed();
}

void MeshEditTool::leaveAsItIs() {
  if (!isEditing()) {
    return;
  }
  const EditedPart place = place_;
  End();
  document_->SelectPart(place.copy, place.part);
}

void MeshEditTool::leave() {
  if (!isEditing() || running_ || is_checking_) {
    return;
  }
  if (mesh_ == first_mesh_) {
    leaveAsItIs();
    return;
  }
  is_checking_ = true;
  emit changed();
  RunInBackground<bool>(
      this, [mesh = mesh_] { return CheckMesh(*mesh).is_solid(); },
      [this, mesh = mesh_](bool is_solid) {
        if (!is_checking_ || mesh != mesh_) {
          return;
        }
        is_checking_ = false;
        if (is_solid) {
          leaveAsItIs();
        } else {
          emit changed();
          emit brokenFound();
        }
      });
}

void MeshEditTool::back() {
  if (running_) {
    running_->Cancel();
    running_.reset();
    emit changed();
  } else if (!isEditing()) {
    End();
  } else if (!selection_.empty()) {
    unselectAll();
  } else {
    leave();
  }
}

void MeshEditTool::DocumentChanged() {
  if (!has_place()) {
    return;
  }
  if (FindPart(*document_->scene(), place_) == nullptr) {
    End();
    return;
  }
  if (isEditing()) {
    is_checking_ = false;
    ForgetHovered();
    if (document_->scene() != steps_scene_) {
      CancelSweep();
      ForgetSteps();
      steps_scene_ = document_->scene();
    }
    Learn();
    LearnShells();
    UpdateLook();  // The object may have been moved.
    emit changed();
  }
}

void MeshEditTool::Learn() {
  const Part* const part = FindPart(*document_->scene(), place_);
  if (part == nullptr || part->mesh == mesh_) {
    return;
  }
  if (known_ && !selection_.empty()) {
    Remember(mesh_, ForOperation(known_->elements, selection_));
  }
  mesh_ = part->mesh;
  known_.reset();
  ForgetSteps();
  brush_.reset();
  brush_place_ = {};
  selection_ = {};
  ++selection_number_;
  // They count only for the step from the mesh that the saved ones are about.
  const auto sources = sources_mesh_.lock() == mesh_ ? sources_ : nullptr;
  sources_.reset();
  sources_mesh_.reset();
  RunInBackground<Learned>(
      this,
      [mesh = mesh_, saved = saved_, before = saved_known_, sources]() -> Learned {
        const auto known = std::make_shared<const Known>(mesh);
        if (!before || saved.empty()) {
          return {.known = known, .saved = {}};
        }
        return {.known = known,
                .saved =
                    CarriedOver(saved, before->elements, known->elements,
                                sources ? std::span(*sources) : std::span<const TriangleSource>())};
      },
      [this, mesh = mesh_](const Learned& learned) {
        if (mesh == mesh_) {
          known_ = learned.known;
          saved_known_ = known_;
          for (SavedSelection& saved : saved_) {
            // Some may have been removed meanwhile.
            const auto carried = std::ranges::find(learned.saved, saved.id, &SavedSelection::id);
            if (carried != learned.saved.end()) {
              saved = *carried;
            }
          }
          emit savedChanged();
          const auto found = std::ranges::find_if(
              remembered_, [&mesh](const auto& entry) { return entry.first.lock() == mesh; });
          LearnShells();
          Show(found == remembered_.end() ? known_->elements.None(kind_)
                                          : FromOperation(known_->elements, found->second, kind_));
        }
      });
}

void MeshEditTool::Remember(const MeshPtr& mesh, MeshSelection selection) {
  constexpr std::size_t kMost = 30;
  std::erase_if(remembered_, [&mesh](const auto& entry) {
    const MeshPtr other = entry.first.lock();
    return !other || other == mesh;
  });
  if (remembered_.size() == kMost) {
    remembered_.erase(remembered_.begin());
  }
  remembered_.emplace_back(mesh, std::move(selection));
}

void MeshEditTool::Commit(const QString& step, const ChangedObjects& changed) {
  if (!isEditing()) {
    return;
  }
  if (const Part* const part = FindPart(changed.scene, place_);
      part != nullptr && !changed.selected.empty()) {
    Remember(part->mesh, changed.selected);
  }
  // Only right if the saved ones are about the mesh that was changed.
  if (const Part* const part = FindPart(changed.scene, place_);
      part != nullptr && !saved_.empty() && known_ && saved_known_ == known_ &&
      !changed.sources.empty()) {
    sources_mesh_ = part->mesh;
    sources_ = std::make_shared<const std::vector<TriangleSource>>(changed.sources);
  }
  document_->CommitPreview(step, changed.scene);
}

void MeshEditTool::LearnShells() {
  const MeshPtr mesh = known_ ? mesh_ : nullptr;
  const Matrix4 world = mesh ? WorldOf(*document_->scene(), place_) : Matrix4();
  if (mesh == shells_mesh_ && world == shells_world_) {
    return;
  }
  shells_mesh_ = mesh;
  shells_world_ = world;
  if (shells_) {
    shells_.reset();
    emit shellsChanged();
  }
  if (!mesh) {
    return;
  }
  using Facts = std::shared_ptr<const std::vector<ShellFacts>>;
  RunInBackground<Facts>(
      this,
      [known = known_, world]() -> Facts {
        return std::make_shared<const std::vector<ShellFacts>>(
            FindShellFacts(known->elements, world));
      },
      [this, mesh, world](const Facts& facts) {
        if (mesh == shells_mesh_ && world == shells_world_) {
          shells_ = facts;
          emit shellsChanged();
        }
      });
}

QString MeshEditTool::name() const {
  if (!has_place()) {
    return {};
  }
  const Scene& scene = *document_->scene();
  const Part* const part = FindPart(scene, place_);
  if (part == nullptr) {
    return {};
  }
  const auto object = std::ranges::find(scene.objects, place_.copy.object, &Object::id);
  const QString object_name = QString::fromStdString(object->name);
  //: The name of an object, and that of one of its parts.
  return object->parts.size() < 2
             ? object_name
             : tr("%1 / %2").arg(object_name, QString::fromStdString(part->name));
}

int MeshEditTool::copyCount() const {
  if (!has_place() || FindPart(*document_->scene(), place_) == nullptr) {
    return 0;
  }
  const auto& objects = document_->scene()->objects;
  return static_cast<int>(
      std::ranges::find(objects, place_.copy.object, &Object::id)->instances.size());
}

bool MeshEditTool::losesSettings() const {
  const Part* const part = has_place() ? FindPart(*document_->scene(), place_) : nullptr;
  return part != nullptr && (part->primitive || part->text || part->outline);
}

void MeshEditTool::setKind(int kind) {
  const auto chosen = static_cast<ElementKind>(kind);
  if (chosen == kind_ || kind < 0 || kind > static_cast<int>(ElementKind::kShell)) {
    return;
  }
  kind_ = chosen;
  ForgetHovered();
  if (known_) {
    Use(known_->elements.Converted(selection_, kind_));
  }
  emit changed();
}

int MeshEditTool::reach() const {
  if (is_brushing_) {
    return static_cast<int>(Reach::Brush);
  }
  const Reach reach = kind_ == ElementKind::kTriangle ? triangle_reach_
                      : kind_ == ElementKind::kEdge   ? edge_reach_
                                                      : Reach::One;
  return static_cast<int>(reach);
}

void MeshEditTool::setReach(int reach) {
  const auto chosen = static_cast<Reach>(reach);
  if (is_brushing_ != (chosen == Reach::Brush)) {
    ToggleBrush();
  }
  if (is_brushing_) {
    return;
  }
  if (kind_ == ElementKind::kTriangle && reach >= 0 && chosen <= Reach::Smooth) {
    triangle_reach_ = chosen;
  } else if (kind_ == ElementKind::kEdge && (chosen == Reach::One || chosen == Reach::Loop)) {
    edge_reach_ = chosen;
  } else {
    return;
  }
  ForgetHovered();
  emit changed();
}

void MeshEditTool::setAngle(double degrees) {
  if (!std::isfinite(degrees)) {
    return;
  }
  const double angle = std::clamp(degrees, 0.0, 180.0);
  if (angle != angle_) {
    angle_ = angle;
    ForgetHovered();
    emit changed();
  }
}

void MeshEditTool::ToggleBrush() {
  FinishSweep();
  is_brushing_ = !is_brushing_;
  ForgetHovered();
  emit changed();
}

void MeshEditTool::setBrushSize(double points) {
  constexpr double kSmallest = 2;
  constexpr double kLargest = 1000;
  if (!std::isfinite(points)) {
    return;
  }
  const double size = std::clamp(std::round(points), kSmallest, kLargest);
  if (size != brush_size_) {
    brush_size_ = size;
    emit changed();
  }
}

void MeshEditTool::setAdding(bool is_adding) {
  if (is_adding != is_adding_) {
    is_adding_ = is_adding;
    emit changed();
  }
}

void MeshEditTool::setTakesHidden(bool takes_hidden) {
  if (takes_hidden != takes_hidden_) {
    takes_hidden_ = takes_hidden;
    emit changed();
  }
}

QString MeshEditTool::summary() const {
  if (selection_.empty()) {
    return {};
  }
  return CountText(kind_, selection_.count());
}

QString MeshEditTool::CountText(ElementKind kind, std::size_t count) {
  const QString number = QLocale().toString(static_cast<qulonglong>(count));
  switch (kind) {
    case ElementKind::kVertex:
      return count == 1 ? tr("1 vertex") : tr("%1 vertices").arg(number);
    case ElementKind::kEdge:
      return count == 1 ? tr("1 edge") : tr("%1 edges").arg(number);
    case ElementKind::kTriangle:
      return count == 1 ? tr("1 triangle") : tr("%1 triangles").arg(number);
    case ElementKind::kShell:
      break;
  }
  return count == 1 ? tr("1 shell") : tr("%1 shells").arg(number);
}

ScenePtr MeshEditTool::clickable_scene() const {
  if (!document_ || !isEditing()) {
    return document_ ? document_->scene() : nullptr;
  }
  auto alone = WithNothingElse(*document_->scene(), place_);
  return alone ? std::make_shared<const Scene>(*std::move(alone)) : document_->scene();
}

ElementSet MeshEditTool::At(const PickHit& hit) const {
  if (!known_ || hit.is_on_cut || hit.triangle >= mesh_->triangles().size()) {
    return {};
  }
  const MeshElements& elements = known_->elements;
  const Matrix4 world = WorldOf(*document_->scene(), place_);
  const auto triangle = static_cast<std::uint32_t>(hit.triangle);
  ElementSet result = elements.None(kind_);
  const auto reach = static_cast<Reach>(this->reach());
  if (reach == Reach::Flat || reach == Reach::Smooth) {
    const double degrees = reach == Reach::Flat ? 0 : angle_;
    for (const std::uint32_t found : known_->features.AreaAt(triangle, world, degrees).triangles) {
      result.Set(found, true);
    }
    return result;
  }
  const std::uint32_t element = ElementAt(elements, kind_, triangle, hit.point, world);
  if (element == MeshElements::kNone) {
    return result;
  }
  if (reach == Reach::Loop) {
    for (const std::uint32_t edge : elements.LoopOf(element)) {
      result.Set(edge, true);
    }
  } else {
    result.Set(element, true);
  }
  return result;
}

void MeshEditTool::Hover(const std::optional<PickHit>& hit) {
  if (!isEditing()) {
    return;
  }
  if (!hit && is_in_list_) {
    return;
  }
  if (!hit || !known_ || running_) {
    if (!hovered_.empty()) {
      ForgetHovered();
      emit changed();
    }
    return;
  }
  ElementSet found = At(*hit);
  if (found != hovered_) {
    hovered_ = std::move(found);
    hovered_look_ = LookOf(known_->elements, hovered_, WorldOf(*document_->scene(), place_));
    emit changed();
  }
}

void MeshEditTool::ForgetHovered() {
  hovered_ = {};
  hovered_look_ = {};
}

void MeshEditTool::Click(const std::optional<PickHit>& hit, bool toggles) {
  if (state_ == State::kChoosing && hit) {
    Choose({hit->instance, hit->part});
    return;
  }
  if (!isEditing() || !known_ || running_ || (hit && hit->is_on_cut)) {
    return;
  }
  problem_.clear();
  const bool keeps = toggles || is_adding_;
  if (hit) {
    const std::vector<std::uint32_t> found = At(*hit).Elements();
    ElementSet next = keeps ? selection_ : known_->elements.None(kind_);
    // All of it goes only if all of it was selected.
    const bool is_in = !toggles || !std::ranges::all_of(found, [this](std::uint32_t element) {
      return selection_.Contains(element);
    });
    for (const std::uint32_t element : found) {
      next.Set(element, is_in);
    }
    Use(std::move(next));
  } else if (!keeps && !is_brushing_) {
    unselectAll();
  }
  emit changed();
}

void MeshEditTool::SelectInside(const Camera& camera, double aspect_ratio, const ViewBox& box,
                                const std::optional<Cut>& cut) {
  if (!isEditing() || !known_ || running_) {
    return;
  }
  problem_.clear();
  UseFound(ElementsInside(known_->elements, kind_, WorldOf(*document_->scene(), place_), camera,
                          aspect_ratio, box, takes_hidden_, cut));
}

void MeshEditTool::SelectInside(const Camera& camera, double aspect_ratio,
                                std::span<const ViewSpot> outline, const std::optional<Cut>& cut) {
  if (!CanSelect()) {
    return;
  }
  problem_.clear();
  UseFound(ElementsWithin(known_->elements, kind_, WorldOf(*document_->scene(), place_), camera,
                          aspect_ratio, outline, takes_hidden_, cut));
}

void MeshEditTool::UseFound(ElementSet found) {
  if (is_adding_) {
    for (const std::uint32_t element : selection_.Elements()) {
      found.Set(element, true);
    }
  }
  Use(std::move(found));
}

bool MeshEditTool::StartSweep(const Camera& camera, const ViewSize& size,
                              const std::optional<Cut>& cut, const ViewSpot& spot, bool removes) {
  FinishSweep();
  if (!CanBrush()) {
    return false;
  }
  const Matrix4 world = WorldOf(*document_->scene(), place_);
  const BrushPlace place = {.known = known_,
                            .kind = kind_,
                            .world = world,
                            .camera = camera,
                            .size = size,
                            .is_through = takes_hidden_,
                            .cut = cut};
  if (!brush_ || place != brush_place_) {
    brush_ = std::make_shared<const ElementBrush>(
        std::shared_ptr<const MeshElements>(known_, &known_->elements), kind_, world, camera, size,
        takes_hidden_, cut);
    brush_place_ = place;
  }
  if (brush_->Sweep(spot, spot, brush_size_ / 2).empty()) {
    return false;
  }
  problem_.clear();
  ForgetHovered();
  sweep_ = Sweep{.before = selection_, .last = spot, .removes = removes};
  SweepTo(spot);
  return true;
}

void MeshEditTool::SweepTo(const ViewSpot& spot) {
  if (!sweep_) {
    return;
  }
  const std::size_t count = selection_.count();
  for (const std::uint32_t element : brush_->Sweep(sweep_->last, spot, brush_size_ / 2)) {
    selection_.Set(element, !sweep_->removes);
  }
  sweep_->last = spot;
  if (selection_.count() != count && !look_timer_.isActive()) {
    look_timer_.start();
  }
}

void MeshEditTool::FinishSweep() {
  if (sweep_) {
    ElementSet swept = std::exchange(selection_, std::move(sweep_->before));
    sweep_.reset();
    Use(std::move(swept));
  }
}

bool MeshEditTool::CancelSweep() {
  if (!sweep_) {
    return false;
  }
  ElementSet before = std::move(sweep_->before);
  sweep_.reset();
  Show(std::move(before));
  return true;
}

void MeshEditTool::Use(ElementSet selection) {
  // What was swept until now is a step of its own.
  FinishSweep();
  if (selection != selection_ && !(selection.empty() && selection_.empty())) {
    AddStep(undo_steps_, std::move(selection_));
    redo_steps_.clear();
  }
  Show(std::move(selection));
}

void MeshEditTool::AddStep(std::vector<ElementSet>& steps, ElementSet selection) {
  constexpr std::size_t kMostBytes = 100'000'000;
  constexpr std::size_t kMost = 100;
  const std::size_t most =
      std::clamp(kMostBytes / std::max(selection.size(), std::size_t{1}), std::size_t{5}, kMost);
  if (steps.size() >= most) {
    steps.erase(steps.begin());
  }
  steps.push_back(std::move(selection));
}

void MeshEditTool::TakeStep(std::vector<ElementSet>& from, std::vector<ElementSet>& to) {
  FinishSweep();
  if (!CanSelect() || from.empty()) {
    return;
  }
  problem_.clear();
  ForgetHovered();
  ElementSet next = std::move(from.back());
  from.pop_back();
  AddStep(to, std::move(selection_));
  kind_ = next.kind();
  Show(std::move(next));
}

void MeshEditTool::undoSelecting() { TakeStep(undo_steps_, redo_steps_); }

void MeshEditTool::redoSelecting() { TakeStep(redo_steps_, undo_steps_); }

void MeshEditTool::ForgetSteps() {
  sweep_.reset();
  undo_steps_.clear();
  redo_steps_.clear();
}

void MeshEditTool::Show(ElementSet selection) {
  look_timer_.stop();
  look_timer_.setInterval(0);
  selection_ = std::move(selection);
  ++selection_number_;
  UpdateLook();
  emit changed();
}

void MeshEditTool::UpdateLook() {
  facets_.reset();
  lines_.reset();
  points_.reset();
  if (selection_.empty() || !known_) {
    return;
  }
  ElementLook look = LookOf(known_->elements, selection_, WorldOf(*document_->scene(), place_));
  facets_ = std::make_shared<const std::vector<Facet>>(std::move(look.facets));
  lines_ = std::make_shared<const std::vector<std::array<Vec3d, 2>>>(std::move(look.lines));
  points_ = std::make_shared<const std::vector<Vec3d>>(std::move(look.points));
}

std::optional<Bounds> MeshEditTool::BoundsToShow() const {
  if (!isEditing()) {
    return std::nullopt;
  }
  const Scene& scene = *document_->scene();
  const Matrix4 world = WorldOf(scene, place_);
  if (!known_ || selection_.empty()) {
    return FindPart(scene, place_)->mesh->BoundsAfter(world);
  }
  const ElementSet vertices = known_->elements.Converted(selection_, ElementKind::kVertex);
  std::optional<Bounds> result;
  for (const std::uint32_t vertex : vertices.Elements()) {
    const Vec3d place = world.TransformPoint(ToDouble(known_->elements.Position(vertex)));
    const Bounds only{place, place};
    result = result ? result->MergedWith(only) : only;
  }
  return result;
}

void MeshEditTool::selectAll() {
  if (known_ && !running_) {
    Use(known_->elements.Inverted(known_->elements.None(kind_)));
  }
}

void MeshEditTool::unselectAll() {
  problem_.clear();
  if (known_) {
    Use(known_->elements.None(kind_));
  }
}

void MeshEditTool::invert() {
  if (known_ && !running_) {
    Use(known_->elements.Inverted(selection_));
  }
}

void MeshEditTool::grow() {
  if (known_ && !running_) {
    Use(known_->elements.Grown(selection_));
  }
}

void MeshEditTool::shrink() {
  if (known_ && !running_) {
    Use(known_->elements.Shrunk(selection_));
  }
}

void MeshEditTool::selectConnected() {
  if (known_ && !running_) {
    Use(known_->elements.Connected(selection_));
  }
}

void MeshEditTool::deleteSelected() {
  if (!selection_.empty()) {
    //: The name of an undo step. %1 is what was deleted, such as "3 triangles".
    Run("delete", tr("Delete %1").arg(summary()));
  }
}

void MeshEditTool::ClickShell(std::uint32_t shell, bool toggles) {
  if (!known_ || running_ || shell >= known_->elements.CountOf(ElementKind::kShell)) {
    return;
  }
  setKind(static_cast<int>(ElementKind::kShell));
  problem_.clear();
  const bool keeps = toggles || is_adding_;
  ElementSet next = keeps ? selection_ : known_->elements.None(kind_);
  next.Set(shell, !toggles || !selection_.Contains(shell));
  Use(std::move(next));
}

bool MeshEditTool::SelectOnly(ElementKind kind, std::span<const std::uint32_t> elements) {
  if (!CanSelect()) {
    return false;
  }
  ElementSet set = known_->elements.None(kind);
  for (const std::uint32_t element : elements) {
    set.Set(element, true);
  }
  problem_.clear();
  ForgetHovered();
  // As one step, instead of another one for the kind.
  kind_ = kind;
  Use(std::move(set));
  return true;
}

void MeshEditTool::HoverShell(std::optional<std::uint32_t> shell) {
  is_in_list_ = shell.has_value();
  if (!known_ || running_ || (shell && *shell >= known_->elements.CountOf(ElementKind::kShell))) {
    return;
  }
  ForgetHovered();
  if (shell) {
    hovered_ = known_->elements.None(ElementKind::kShell);
    hovered_.Set(*shell, true);
    hovered_look_ = LookOf(known_->elements, hovered_, WorldOf(*document_->scene(), place_));
  }
  emit changed();
}

bool MeshEditTool::IsShellSelected(std::uint32_t shell) const {
  return kind_ == ElementKind::kShell && shell < selection_.size() && selection_.Contains(shell);
}

void MeshEditTool::selectShells(int kind, double millimeters) {
  const auto is_wanted = [kind, millimeters](const ShellFacts& facts) {
    switch (static_cast<ShellKind>(kind)) {
      case ShellKind::Small:
        return facts.LongestSide() < millimeters;
      case ShellKind::Hidden:
        return facts.place == ShellFacts::Place::kInside;
      case ShellKind::Cavities:
        return facts.place == ShellFacts::Place::kCavity;
      case ShellKind::InsideOut:
        return facts.is_inside_out;
    }
    return false;
  };
  if (!known_ || running_ || !shells_) {
    return;
  }
  setKind(static_cast<int>(ElementKind::kShell));
  ElementSet found = is_adding_ ? selection_ : known_->elements.None(kind_);
  for (std::size_t i = 0; i < shells_->size(); ++i) {
    if (is_wanted((*shells_)[i])) {
      found.Set(i, true);
    }
  }
  problem_ = found.empty() ? tr("There is no such shell.") : QString();
  Use(std::move(found));
}

void MeshEditTool::selectTriangles(int kind, double millimeters) {
  if (!CanSelect()) {
    return;
  }
  setKind(static_cast<int>(ElementKind::kTriangle));
  const MeshElements& elements = known_->elements;
  const Matrix4 world = WorldOf(*document_->scene(), place_);
  ElementSet found = elements.None(kind_);
  for (std::uint32_t i = 0; i < found.size(); ++i) {
    const auto [a, b, c] = elements.triangles()[i];
    const auto side = [&](std::uint32_t from, std::uint32_t to) {
      return Length(world.TransformVector(ToDouble(elements.Position(to)) -
                                          ToDouble(elements.Position(from))));
    };
    const double longest = std::max({side(a, b), side(b, c), side(c, a)});
    found.Set(i, static_cast<TriangleKind>(kind) == TriangleKind::AllSidesShorter
                     ? longest < millimeters
                     : longest > millimeters);
  }
  problem_ = found.empty() ? tr("There is no such triangle.") : QString();
  UseFound(std::move(found));
}

QVariantList MeshEditTool::saved() const {
  QVariantList result;
  for (const SavedSelection& saved : saved_) {
    const bool is_empty = saved.elements.empty();
    result.push_back(QVariantMap{
        {"name", QString::fromStdString(saved.name)},
        {"summary", is_empty ? tr("Nothing of it is in the mesh now")
                             : CountText(saved.elements.kind(), saved.elements.count())},
        {"isEmpty", is_empty}});
  }
  return result;
}

void MeshEditTool::askToSave() {
  if (CanSelect() && !selection_.empty()) {
    FinishSweep();
    emit saveAsked();
  }
}

bool MeshEditTool::isNameUsed(const QString& name) const {
  return std::ranges::find(saved_, name.trimmed().toStdString(), &SavedSelection::name) !=
         saved_.end();
}

QString MeshEditTool::freeName() const {
  for (int i = 1;; ++i) {
    //: The name that a saved selection gets unless the user enters another.
    QString name = tr("Selection %L1").arg(i);
    if (!isNameUsed(name)) {
      return name;
    }
  }
}

void MeshEditTool::saveSelection(const QString& name) {
  const std::string wanted = name.trimmed().toStdString();
  if (!CanSelect() || selection_.empty() || wanted.empty()) {
    return;
  }
  FinishSweep();
  const SavedSelection next{.id = next_saved_id_++, .name = wanted, .elements = selection_};
  saved_known_ = known_;
  const auto found = std::ranges::find(saved_, wanted, &SavedSelection::name);
  if (found != saved_.end()) {
    *found = next;
  } else {
    saved_.push_back(next);
  }
  emit savedChanged();
}

void MeshEditTool::selectSaved(int row, const QString& action) {
  if (!CanSelect() || row < 0 || row >= static_cast<int>(saved_.size())) {
    return;
  }
  ElementSet found = saved_[static_cast<std::size_t>(row)].elements;
  if (found.empty()) {
    return;
  }
  FinishSweep();
  problem_.clear();
  ForgetHovered();
  if (is_adding_ || action.toStdString() == action::kToggleSelected) {
    for (const std::uint32_t element :
         known_->elements.Converted(selection_, found.kind()).Elements()) {
      found.Set(element, true);
    }
  }
  // As one step, instead of another one for the kind.
  kind_ = found.kind();
  Use(std::move(found));
}

void MeshEditTool::removeSaved(int row) {
  if (row >= 0 && row < static_cast<int>(saved_.size())) {
    saved_.erase(saved_.begin() + row);
    emit savedChanged();
  }
}

ElementSet MeshEditTool::ToExtract() const {
  if (!known_ || selection_.empty()) {
    return {};
  }
  return takes_touching_ ? known_->elements.TrianglesTouching(selection_)
                         : known_->elements.Converted(selection_, ElementKind::kTriangle);
}

bool MeshEditTool::extractsAll() const {
  const ElementSet triangles = ToExtract();
  return !triangles.empty() && triangles.count() == triangles.size();
}

void MeshEditTool::askToExtract() {
  if (known_ && !running_ && !is_checking_ && !selection_.empty()) {
    problem_.clear();
    ForgetHovered();
    emit changed();
    emit extractAsked();
  }
}

void MeshEditTool::extract() {
  if (!known_ || running_ || is_checking_ || selection_.empty()) {
    return;
  }
  problem_.clear();
  ForgetHovered();
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  const ScenePtr scene = document_->scene();
  //: The name of an undo step. %1 is what was extracted, such as "3 triangles".
  const QString step = tr("Extract %1").arg(summary());
  RunInBackground<ExtractResult>(
      this,
      [work, scene, place = place_, known = known_, triangles = ToExtract(),
       options = extract_options_]() -> ExtractResult {
        MemoryBudget memory;
        auto done =
            Extract(*FindPart(*scene, place), known->elements, triangles, options, *work, memory);
        if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
          return *error;
        }
        return std::make_shared<const ExtractedParts>(std::get<ExtractedParts>(std::move(done)));
      },
      [this, work, scene, step](const ExtractResult& result) {
        ReceiveExtracted(work, scene, step, result);
      });
  emit changed();
}

void MeshEditTool::ReceiveExtracted(const std::shared_ptr<SolidProgress>& work,
                                    const ScenePtr& before, const QString& step,
                                    const ExtractResult& result) {
  if (work != running_) {
    return;
  }
  running_.reset();
  if (const auto* error = std::get_if<ObjectChangeError>(&result)) {
    problem_ = ProblemText(*error);
  } else if (document_->scene() == before) {
    //: The name of something that was a piece of an object. %1 is the name of that.
    const QString piece =
        tr("Piece of %1").arg(QString::fromStdString(FindPart(*before, place_)->name));
    document_->CommitPreview(
        step,
        WithExtracted(*before, place_, *std::get<std::shared_ptr<const ExtractedParts>>(result),
                      extracts_parts_, piece.toStdString(),
                      [this] { return document_->NewObjectId(); }));
  }
  emit changed();
}

QString MeshEditTool::ProblemText(ObjectChangeError error) {
  switch (error) {
    case ObjectChangeError::kNothingLeft:
      return tr("Nothing would be left. To take all of it, press Done first.");
    case ObjectChangeError::kOutOfMemory:
      return tr("There isn't enough memory for this.");
    case ObjectChangeError::kTooMany:
      return tr("These are more than %L1 pieces. Select fewer, or don't divide them.")
          .arg(ExtractedParts::kMost);
    default:
      return tr("This couldn't be done.");
  }
}

void MeshEditTool::Run(std::string_view operation, const QString& step) {
  if (!known_ || running_ || is_checking_) {
    return;
  }
  problem_.clear();
  ForgetHovered();
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  const ScenePtr scene = document_->scene();
  MeshSelection selection{.triangles = known_->elements.TrianglesTouching(selection_).Elements(),
                          .edges = {}};
  RunInBackground<Result>(
      this,
      [work, scene, place = place_, operation, selection = std::move(selection)]() -> Result {
        MemoryBudget memory;
        auto done = WithOperation(*scene, place, operation, selection, {}, *work, memory);
        if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
          return *error;
        }
        return std::make_shared<const ChangedObjects>(std::get<ChangedObjects>(std::move(done)));
      },
      [this, work, scene, step](const Result& result) { Receive(work, scene, step, result); });
  emit changed();
}

void MeshEditTool::Receive(const std::shared_ptr<SolidProgress>& work, const ScenePtr& before,
                           const QString& step, const Result& result) {
  if (work != running_) {
    return;
  }
  running_.reset();
  if (const auto* error = std::get_if<ObjectChangeError>(&result)) {
    problem_ = ProblemText(*error);
  } else if (document_->scene() == before) {
    Commit(step, *std::get<std::shared_ptr<const ChangedObjects>>(result));
  }
  emit changed();
}

}  // namespace mulciber
