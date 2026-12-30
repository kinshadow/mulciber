#include "mesh_edit_tool.h"

#include <QLocale>
#include <algorithm>
#include <cmath>
#include <utility>

#include "background.h"
#include "core/document/part_edit.h"
#include "core/geometry/mesh_check.h"

namespace mulciber {

MeshEditTool::MeshEditTool(QObject* parent) : QObject(parent) {}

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
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
  is_checking_ = false;
  first_mesh_.reset();
  mesh_.reset();
  known_.reset();
  problem_.clear();
  selection_ = {};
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
    Learn();
    UpdateLook();  // The object may have been moved.
    emit changed();
  }
}

void MeshEditTool::Learn() {
  const Part* const part = FindPart(*document_->scene(), place_);
  if (part == nullptr || part->mesh == mesh_) {
    return;
  }
  mesh_ = part->mesh;
  known_.reset();
  selection_ = {};
  RunInBackground<std::shared_ptr<const Known>>(
      this, [mesh = mesh_] { return std::make_shared<const Known>(mesh); },
      [this, mesh = mesh_](const std::shared_ptr<const Known>& known) {
        if (mesh == mesh_) {
          known_ = known;
          selection_ = known_->elements.None(kind_);
          emit changed();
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
  return part != nullptr && (part->primitive || part->text);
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
  const Reach reach = kind_ == ElementKind::kTriangle ? triangle_reach_
                      : kind_ == ElementKind::kEdge   ? edge_reach_
                                                      : Reach::One;
  return static_cast<int>(reach);
}

void MeshEditTool::setReach(int reach) {
  const auto chosen = static_cast<Reach>(reach);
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
  const int count = this->count();
  const QString number = QLocale().toString(count);
  switch (kind_) {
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
  } else if (!keeps) {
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
  ElementSet found = ElementsInside(known_->elements, kind_, WorldOf(*document_->scene(), place_),
                                    camera, aspect_ratio, box, takes_hidden_, cut);
  if (is_adding_) {
    for (const std::uint32_t element : selection_.Elements()) {
      found.Set(element, true);
    }
  }
  Use(std::move(found));
}

void MeshEditTool::Use(ElementSet selection) {
  selection_ = std::move(selection);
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
    switch (*error) {
      case ObjectChangeError::kNothingLeft:
        problem_ = tr("Nothing would be left. To delete all of it, press Done first.");
        break;
      case ObjectChangeError::kOutOfMemory:
        problem_ = tr("There isn't enough memory for this.");
        break;
      default:
        problem_ = tr("This couldn't be done.");
    }
  } else if (document_->scene() == before) {
    document_->CommitPreview(step, std::get<std::shared_ptr<const ChangedObjects>>(result)->scene);
  }
  emit changed();
}

}  // namespace mulciber
