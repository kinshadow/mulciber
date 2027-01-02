#include "edge_tool.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <new>
#include <numeric>
#include <utility>

#include "background.h"
#include "core/document/part_edit.h"
#include "user_settings.h"

namespace mulciber {

EdgeTool::EdgeTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &EdgeTool::changed);
}

EdgeTool::~EdgeTool() { StopWork(); }

void EdgeTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    const auto forget = [this] {
      if (is_active_) {
        Forget();
      }
    };
    connect(document_, &DocumentModel::changed, this, forget);
    connect(document_, &DocumentModel::isolationChanged, this, forget);
    connect(document_, &DocumentModel::selectionChanged, this, &EdgeTool::changed);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void EdgeTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  known_.clear();
  Forget();
}

void EdgeTool::Forget() {
  StopWork();
  hovered_.reset();
  waiting_.reset();
  place_.reset();
  chosen_.clear();
  length_mm_ = 0;
  hovered_lines_.clear();
  chosen_lines_.clear();
  faulty_lines_.clear();
  preview_.reset();
  problem_.clear();
  if (is_active_) {
    std::erase_if(known_, [this](const auto& entry) {
      return std::ranges::none_of(document_->scene()->objects, [&](const Object& object) {
        return std::ranges::find(object.parts, entry.first, &Part::mesh) != object.parts.end();
      });
    });
  }
  emit changed();
}

void EdgeTool::back() {
  if (hasEdges() || waiting_) {
    Forget();
  } else {
    setActive(false);
  }
}

void EdgeTool::setBevel(bool bevel) {
  if (bevel != shape_.is_bevel) {
    shape_.is_bevel = bevel;
    Start();
    emit changed();
  }
}

void EdgeTool::setSize(double millimeters) {
  constexpr double kLeastMm = 0.01;
  constexpr double kMostMm = 1000;
  if (!std::isfinite(millimeters)) {
    return;
  }
  millimeters = std::clamp(millimeters, kLeastMm, kMostMm);
  if (millimeters != shape_.size_mm) {
    shape_.size_mm = millimeters;
    Start();
    emit changed();
  }
}

std::optional<Matrix4> EdgeTool::WorldOf(const Place& place) const {
  const Scene& scene = *document_->scene();
  const auto object = std::ranges::find(scene.objects, place.copy.object, &Object::id);
  if (object == scene.objects.end() || place.copy.index >= object->instances.size() ||
      place.part >= object->parts.size() || !object->parts[place.part].mesh) {
    return std::nullopt;
  }
  return scene.WorldTransform(object->instances[place.copy.index]) *
         object->parts[place.part].transform;
}

EdgeTool::Edges EdgeTool::EdgesOf(const Place& place) {
  const auto world = WorldOf(place);
  if (!world) {
    return nullptr;
  }
  const Scene& scene = *document_->scene();
  const MeshPtr mesh =
      std::ranges::find(scene.objects, place.copy.object, &Object::id)->parts[place.part].mesh;
  Matrix4 turned = *world;
  for (const std::size_t row : {0U, 1U, 2U}) {
    turned.at(row, 3) = 0;
  }
  const auto found = known_.find(mesh);
  if (found != known_.end() && found->second.to_world == turned) {
    return found->second.edges;
  }
  known_[mesh] = {.to_world = turned, .edges = nullptr};
  RunInBackground<Edges>(
      this,
      [mesh, turned] {
        MemoryBudget memory;
        try {
          return std::make_shared<const std::optional<SharpEdges>>(
              SharpEdges::Find(mesh, turned, memory));
        } catch (const std::bad_alloc&) {
          return std::make_shared<const std::optional<SharpEdges>>();
        }
      },
      [this, mesh, turned](const Edges& edges) {
        const auto entry = known_.find(mesh);
        if (entry != known_.end() && entry->second.to_world == turned) {
          entry->second.edges = edges;
          UseWaiting();
          UpdateHovered();
          emit changed();
        }
      });
  return nullptr;
}

std::vector<std::uint32_t> EdgeTool::EdgesAt(const SharpEdges& edges, const Place& place) const {
  if (place.is_all) {
    std::vector<std::uint32_t> all(edges.edges().size());
    std::iota(all.begin(), all.end(), 0U);
    return all;
  }
  const Matrix4 world = WorldOf(place).value_or(Matrix4());
  const Vec3d point = place.point - world.TransformPoint({0, 0, 0});
  if (const auto edge = edges.NearestTo(place.triangle, point, place.reach_mm)) {
    return edges.LineOf(*edge);
  }
  return edges.AroundSurfaceOf(place.triangle);
}

EdgeTool::Lines EdgeTool::LinesOf(const SharpEdges& edges,
                                  const std::vector<std::uint32_t>& numbers,
                                  const Place& place) const {
  const Vec3d moved = WorldOf(place).value_or(Matrix4()).TransformPoint({0, 0, 0});
  Lines result;
  result.reserve(numbers.size());
  for (const std::uint32_t number : numbers) {
    const SharpEdge& edge = edges.edges()[number];
    result.push_back({edges.places()[edge.ends[0]] + moved, edges.places()[edge.ends[1]] + moved});
  }
  return result;
}

void EdgeTool::Hover(const std::optional<PickHit>& hit, double reach_mm) {
  if (!is_active_ || (!hit && !hovered_)) {
    return;
  }
  hovered_.reset();
  if (hit && !hit->is_on_cut) {
    hovered_ = Place{.copy = hit->instance,
                     .part = hit->part,
                     .triangle = hit->triangle,
                     .point = hit->point,
                     .reach_mm = reach_mm};
  }
  UpdateHovered();
  emit changed();
}

void EdgeTool::UpdateHovered() {
  hovered_lines_.clear();
  if (hovered_) {
    if (const Edges edges = EdgesOf(*hovered_)) {
      if (const std::optional<SharpEdges>& found = *edges) {
        hovered_lines_ = LinesOf(*found, EdgesAt(*found, *hovered_), *hovered_);
      }
    }
  }
}

void EdgeTool::Click(const PickHit& hit, double reach_mm) {
  if (!is_active_ || hit.is_on_cut) {
    return;
  }
  waiting_ = Place{.copy = hit.instance,
                   .part = hit.part,
                   .triangle = hit.triangle,
                   .point = hit.point,
                   .reach_mm = reach_mm};
  UseWaiting();
  emit changed();
}

std::optional<EdgeTool::Place> EdgeTool::PlaceForAll() const {
  if (!is_active_) {
    return std::nullopt;
  }
  std::optional<Place> result = place_;
  if (!result && !document_->selection().empty()) {
    const InstanceId copy = *document_->selection().begin();
    const auto& objects = document_->scene()->objects;
    const auto object = std::ranges::find(objects, copy.object, &Object::id);
    if (object != objects.end()) {
      const auto part = std::ranges::find(object->parts, PartRole::kNormal, &Part::role);
      if (part != object->parts.end()) {
        result =
            Place{.copy = copy, .part = static_cast<std::size_t>(part - object->parts.begin())};
      }
    }
  }
  if (result) {
    result->is_all = true;
  }
  return result;
}

bool EdgeTool::canChooseAll() const { return PlaceForAll().has_value(); }

void EdgeTool::chooseAll() {
  if (const auto place = PlaceForAll()) {
    waiting_ = place;
    UseWaiting();
    emit changed();
  }
}

void EdgeTool::UseWaiting() {
  if (!waiting_) {
    return;
  }
  const Place place = *waiting_;
  if (!WorldOf(place)) {
    waiting_.reset();
    return;
  }
  const auto& objects = document_->scene()->objects;
  if (!CanEditParts(*std::ranges::find(objects, place.copy.object, &Object::id))) {
    waiting_.reset();
    problem_ = tr("That object is locked.");
    return;
  }
  const Edges edges = EdgesOf(place);
  if (!edges) {
    return;
  }
  waiting_.reset();
  if (const std::optional<SharpEdges>& found = *edges) {
    Use(place, *found);
  } else {
    problem_ = tr("This object isn't a closed solid. Repair it first.");
  }
}

void EdgeTool::Use(const Place& place, const SharpEdges& edges) {
  const std::vector<std::uint32_t> clicked = EdgesAt(edges, place);
  if (clicked.empty()) {
    problem_ = tr("There are no sharp edges there.");
    return;
  }
  // Only one part at a time. Another one begins anew.
  if (!place_ || place_->copy != place.copy || place_->part != place.part) {
    chosen_.clear();
    place_ = place;
  }
  std::vector<std::uint32_t> result;
  if (!place.is_all && std::ranges::includes(chosen_, clicked)) {
    std::ranges::set_difference(chosen_, clicked, std::back_inserter(result));
  } else {
    std::ranges::set_union(chosen_, clicked, std::back_inserter(result));
  }
  chosen_ = std::move(result);
  chosen_lines_ = LinesOf(edges, chosen_, place);
  length_mm_ = 0;
  for (const auto& line : chosen_lines_) {
    length_mm_ += Length(line[1] - line[0]);
  }
  Start();
}

QString EdgeTool::summary() const {
  return hasEdges()
             ? tr("%1 of edges are chosen. Click more, or click some again to let go of them.")
                   .arg(UserSettings::Instance().LengthText(length_mm_))
             : QString();
}

void EdgeTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
}

void EdgeTool::Start() {
  StopWork();
  problem_.clear();
  faulty_lines_.clear();
  if (!is_active_ || !hasEdges() || !place_) {
    preview_.reset();
    return;
  }
  const Edges edges = EdgesOf(*place_);
  if (!edges) {
    return;
  }
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  RunInBackground<Result>(
      this,
      [work, edges, scene = document_->scene(),
       request = EdgeRoundingRequest{.object = place_->copy.object,
                                     .part = place_->part,
                                     .edges = chosen_,
                                     .shape = shape_}] {
        MemoryBudget memory;
        const std::optional<SharpEdges>& found = *edges;
        return std::make_shared<const std::variant<Scene, RoundEdgesError>>(
            found ? WithEdgesRounded(*scene, *found, request, memory, *work) : RoundEdgesError{});
      },
      [this, work](const Result& result) { Receive(work, result); });
}

void EdgeTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  StopWork();
  preview_.reset();
  if (const auto* error = std::get_if<RoundEdgesError>(result.get())) {
    switch (error->kind) {
      case RoundEdgesError::Kind::kTooLarge:
        problem_ = tr("There is too little room for this size at the marked edges.");
        break;
      case RoundEdgesError::Kind::kTooSharp:
        problem_ = tr("The marked edges are too sharp for this.");
        break;
      default:
        problem_ = tr("This doesn't work with these edges. Try another size.");
        break;
    }
    if (place_) {
      if (const Edges edges = EdgesOf(*place_)) {
        if (const std::optional<SharpEdges>& found = *edges) {
          faulty_lines_ = LinesOf(*found, error->edges, *place_);
        }
      }
    }
  } else {
    preview_ = ScenePtr(result, &std::get<Scene>(*result));
  }
  emit changed();
}

void EdgeTool::apply() {
  if (canApply()) {
    const ScenePtr result = preview_;
    document_->CommitPreview(isBevel() ? tr("Bevel Edges") : tr("Round Edges"), *result);
  }
}

}  // namespace mulciber
