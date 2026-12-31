#include "repair_tool.h"

#include <QCoreApplication>
#include <QLocale>
#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "background.h"
#include "core/mesh_ops/runner/operations.h"
#include "platform/process.h"
#include "user_settings.h"

namespace mulciber {
namespace {

// More lines than this only make the picture darker.
constexpr std::size_t kMaxMarkedTriangles = 4'000;

std::shared_ptr<const RepairScript> Shared(const RepairScript& script) {
  return std::make_shared<const RepairScript>(script);
}

std::uint64_t LimitOf(int mib) {
  return mib > 0 ? static_cast<std::uint64_t>(mib) << 20U : MemoryBudget::kNoLimit;
}

std::uint64_t UsualLimit() { return LimitOf(UserSettings::Instance().repairMemoryMib()); }

QString InWords(std::string_view text) {
  return QCoreApplication::translate("Operations", std::string(text).c_str());
}

QString SizeText(std::uint64_t bytes) {
  constexpr auto kMost = static_cast<std::uint64_t>(std::numeric_limits<qint64>::max());
  return QLocale().formattedDataSize(static_cast<qint64>(std::min(bytes, kMost)), 1,
                                     QLocale::DataSizeTraditionalFormat);
}

bool HasCrossings(const MeshReport& report) {
  return report.crossings && !report.crossings->lines.empty();
}

}  // namespace

RepairTool::RepairTool(QObject* parent) : QObject(parent) {
  constexpr int kIntervalMs = 100;
  timer_.setInterval(kIntervalMs);
  connect(&timer_, &QTimer::timeout, this, &RepairTool::ShowProgress);
}

RepairTool::~RepairTool() {
  if (work_) {
    work_->progress.Cancel();
  }
  if (stops_comparing_) {
    *stops_comparing_ = true;
  }
}

void RepairTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  cancel();
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &RepairTool::DocumentChanged);
    connect(document_, &DocumentModel::meshesChecked, this, [this] {
      if (state_ == State::kDone) {
        DescribeResult();
        emit changed();
      }
    });
  }
  emit documentChanged();
}

void RepairTool::start() {
  if (!document_ || is_working()) {
    return;
  }
  Begin({.objects = Chosen(true), .script = Shared(StandardRepair())}, tr("Repair"), UsualLimit());
}

void RepairTool::startScript(const RepairScripts* scripts, int memory_mib) {
  if (!document_ || scripts == nullptr || !scripts->canRun() || is_working()) {
    return;
  }
  std::vector<ObjectId> objects = Chosen(false);
  if (!objects.empty()) {
    Begin({.objects = std::move(objects), .script = Shared(scripts->script())},
          scripts->is_standard() ? tr("Repair") : scripts->name(), LimitOf(memory_mib));
  }
}

void RepairTool::rebuild() {
  if (!document_ || !canRebuild()) {
    return;
  }
  const double precision = precision_mm_;
  const double gap = gap_mm_;
  Begin(NextRebuild(), tr("Rebuild"), limit_, is_rebuild_ ? before_ : nullptr);
  is_rebuild_ = true;
  precision_mm_ = precision;
  gap_mm_ = gap;
}

ObjectRepairRequest RepairTool::NextRebuild() const {
  ObjectRepairRequest result;
  if (is_rebuild_) {
    result.objects = request_.objects;
  } else {
    for (const Object& object : document_->scene()->objects) {
      if (std::ranges::find(request_.objects, object.id) != request_.objects.end() &&
          IsFaulty(object, false)) {
        result.objects.push_back(object.id);
      }
    }
  }
  RepairScript script = RebuildRepair();
  script.front().settings = {{"precision", precision_mm_}, {"gap", gap_mm_}};
  result.script = Shared(script);
  return result;
}

void RepairTool::setRebuildPrecision(double millimeters) {
  precision_mm_ = std::max(millimeters, 0.0);
  DescribeRebuild();
  emit changed();
}

void RepairTool::setRebuildGap(double millimeters) {
  gap_mm_ = std::max(millimeters, 0.0);
  DescribeRebuild();
  emit changed();
}

void RepairTool::DescribeRebuild() {
  if (!can_rebuild_ || !document_) {
    return;
  }
  const ObjectRepairRequest request = NextRebuild();
  const Scene& scene = is_rebuild_ ? *before_ : *document_->scene();
  used_precision_mm_ = UsedLength(scene, request, "precision");
  const std::uint64_t bytes = EstimateMemory(scene, request);
  const std::uint64_t free = FreeMemory();
  const QString needed = SizeText(bytes);
  // A rebuild of this size took eight minutes on four cores.
  constexpr std::uint64_t kLongBytes = 3'000'000'000;
  // Beyond what comes from calculating with a scale.
  constexpr double kClearlyMore = 1.001;
  rebuild_note_ =
      precision_mm_ > 0 && used_precision_mm_ > precision_mm_ * kClearlyMore
          ? tr("This is the finest precision possible here. It needs up to %1.").arg(needed)
      : free > 0 && bytes > free ? tr("This needs up to %1, but only %2 is free. The computer may "
                                      "become very slow, or the "
                                      "rebuild may fail. A coarser precision needs less.")
                                       .arg(needed, SizeText(free))
      : bytes > kLongBytes
          ? tr("This needs up to %1, and may take from many minutes to hours. You can cancel it at "
               "any time.")
                .arg(needed)
          : tr("This needs up to %1. A finer precision keeps more detail, but needs more "
               "memory and time.")
                .arg(needed);
}

std::vector<ObjectId> RepairTool::Chosen(bool only_faulty) const {
  std::vector<ObjectId> result;
  if (!document_->selection().empty()) {
    for (const InstanceId& id : document_->selection_order()) {
      if (std::ranges::find(result, id.object) == result.end()) {
        result.push_back(id.object);
      }
    }
    return result;
  }
  const Scene& scene = *document_->scene();
  const Selection hidden = document_->Hidden(scene);
  for (const Object& object : scene.objects) {
    bool is_free = true;
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      is_free &= !object.instances[i].is_locked && !hidden.contains({object.id, i});
    }
    if (is_free && (!only_faulty || IsFaulty(object, true))) {
      result.push_back(object.id);
    }
  }
  return result;
}

bool RepairTool::IsFaulty(const Object& object, bool if_unknown) const {
  const MeshReports& reports = *document_->reports();
  return std::ranges::any_of(object.parts, [&](const Part& part) {
    const auto report = reports.find(part.mesh);
    return report == reports.end()
               ? if_unknown
               : report->second->fault_count() > 0 || HasCrossings(*report->second);
  });
}

void RepairTool::startHole(const FaultListModel* faults, int row) {
  if (!document_ || faults == nullptr || is_working()) {
    return;
  }
  if (auto hole = faults->HoleOf(row)) {
    Begin({.objects = {hole->object},
           .script = Shared({{"fill_holes"}}),
           .only_mesh = std::move(hole->mesh),
           .outline = std::move(hole->outline)},
          tr("Fill Hole"), UsualLimit());
  }
}

void RepairTool::startFor(SolidTool* tool) {
  if (!document_ || tool == nullptr || is_working()) {
    return;
  }
  if (const std::optional<ObjectId> object = tool->broken_object()) {
    tool->cancel();
    Begin({.objects = {*object}, .script = Shared(StandardRepair())}, tr("Repair"), UsualLimit());
  }
}

void RepairTool::Begin(ObjectRepairRequest request, const QString& title, std::uint64_t limit,
                       ScenePtr source) {
  Close();
  source_ = std::move(source);
  request_ = std::move(request);
  title_ = title;
  has_steps_ = request_.objects.size() > 1 || request_.script->size() > 1;
  subject_ = request_.objects.size() == 1 ? tr("“%1”").arg(NameOf(request_.objects.front()))
                                          : tr("%L1 objects").arg(request_.objects.size());
  limit_ = limit;
  const std::uint64_t needed = EstimateMemory(source_ ? *source_ : *document_->scene(), request_);
  const std::uint64_t free = FreeMemory();
  if (needed > limit_) {
    report_ = {tr("This repair may need about %1, and the limit is %2.")
                   .arg(SizeText(needed), SizeText(limit_)),
               tr("If it reaches the limit, it stops and changes nothing. The limit is in the "
                  "settings.")};
  } else if (UserSettings::Instance().warnAboutRepairMemory() && free > 0 && needed > free) {
    report_ = {
        tr("This repair may need about %1, and %2 is free.").arg(SizeText(needed), SizeText(free)),
        tr("The computer may become slow. You can cancel the repair at any time.")};
  }
  if (!report_.empty()) {
    state_ = State::kAsking;
    emit changed();
    return;
  }
  Run();
}

void RepairTool::goOn() {
  if (state_ == State::kAsking && document_) {
    report_.clear();
    Run();
  }
}

void RepairTool::Run() {
  const auto work = std::make_shared<Work>(limit_);
  work_ = work;
  state_ = State::kWorking;
  is_slow_ = false;
  is_stopping_ = false;
  elapsed_.start();
  timer_.start();

  RunInBackground<Finished>(
      this,
      [work, scene = source_ ? source_ : document_->scene(), request = request_] {
        return std::make_shared<const std::variant<ObjectRepair, ObjectRepairError>>(
            RepairObjects(*scene, request, work->progress, work->memory));
      },
      [this, work](const Finished& result) { Receive(work, result); });
  emit changed();
}

void RepairTool::Receive(const std::shared_ptr<Work>& work, const Finished& result) {
  if (work != work_) {
    return;
  }
  Stop();
  if (const auto* error = std::get_if<ObjectRepairError>(result.get())) {
    Fail(*error);
  } else {
    Finish({result, &std::get<ObjectRepair>(*result)});
  }
  emit changed();
  emit pictureChanged();
}

void RepairTool::Finish(const std::shared_ptr<const ObjectRepair>& repair) {
  state_ = State::kDone;
  has_changed_ = !repair->outcomes.empty();
  was_stopped_ = repair->was_stopped;
  outcomes_ = {repair, &repair->outcomes};
  if (has_changed_) {
    is_applying_ = true;
    const Selection selection = document_->selection();
    if (source_) {
      // This one takes the place of the last.
      document_->undo();
    }
    before_ = document_->scene();
    document_->Apply(title_, repair->scene, selection);
    is_applying_ = false;
    AddChangedLines();
  }
  DescribeResult();
}

void RepairTool::AddChangedLines() {
  for (const auto& [before, outcome] : *outcomes_) {
    std::vector<std::uint32_t> triangles;
    for (std::uint32_t i = 0; i < outcome.sources.size(); ++i) {
      const TriangleSource& source = outcome.sources[i];
      if (source.is_changed || source.triangle == TriangleSource::kNew) {
        triangles.push_back(i);
      }
    }
    AddLines(outcome.mesh, *outcome.mesh, triangles);
  }
}

void RepairTool::DescribeResult() {
  report_.clear();
  std::vector<RepairOutcome::Step> steps;
  double largest_move = 0;
  for (const auto& [before, outcome] : *outcomes_) {
    for (const RepairOutcome::Step& step : outcome.steps) {
      const auto same = std::ranges::find(steps, step.operation, &RepairOutcome::Step::operation);
      if (same == steps.end()) {
        steps.push_back(step);
      } else {
        same->fixed += step.fixed;
      }
    }
    largest_move = std::max(largest_move, outcome.largest_move_mm);
  }
  // The search for crossings takes longer, and is done when the document has the new mesh. So are
  // the others, but their numbers are known already.
  std::size_t faults = 0;
  bool has_crossings = false;
  bool is_closed = true;
  const MeshReports& reports = *document_->reports();
  for (const Object& object : document_->scene()->objects) {
    if (std::ranges::find(request_.objects, object.id) == request_.objects.end()) {
      continue;
    }
    for (const Part& part : object.parts) {
      const auto outcome = std::ranges::find_if(
          *outcomes_, [&part](const auto& entry) { return entry.second.mesh == part.mesh; });
      if (request_.only_mesh && part.mesh != request_.only_mesh && outcome == outcomes_->end()) {
        continue;
      }
      const auto report = reports.find(part.mesh);
      if (report != reports.end()) {
        has_crossings |= HasCrossings(*report->second);
        is_closed &= report->second->is_solid();
        faults += report->second->fault_count() -
                  (report->second->crossings ? report->second->crossings->lines.size() : 0);
      } else if (outcome != outcomes_->end()) {
        faults += outcome->second.after.fault_count();
        is_closed &= outcome->second.after.is_solid();
      }
    }
  }
  const bool is_wrapped = std::ranges::any_of(
      *request_.script, [](const RepairStep& step) { return step.operation == "wrap"; });
  const bool could_rebuild = can_rebuild_;
  can_rebuild_ = is_rebuild_
                     ? has_changed_
                     : (faults > 0 || has_crossings) && !is_wrapped && !request_.only_mesh &&
                           !was_stopped_ && FindOperation("wrap") != nullptr;
  if (can_rebuild_ && !could_rebuild) {
    DescribeRebuild();
  }

  if (was_stopped_) {
    report_.append(has_changed_ ? tr("Stopped. What was finished until then is kept.")
                                : tr("Stopped before anything was changed."));
  } else if (faults > 0) {
    report_.append(has_changed_
                       ? tr("Repaired in part. Faults that are left: %L1").arg(faults)
                       : tr("Nothing could be repaired. Faults that are left: %L1").arg(faults));
  } else if (has_crossings) {
    report_.append(has_changed_ ? tr("Repaired, but some faces still cross each other.")
                                : tr("Nothing could be repaired. Some faces cross each other."));
  } else {
    report_.append(has_changed_ ? tr("Repaired.") : tr("There was nothing to repair."));
  }
  if (can_rebuild_ && is_rebuild_) {
    report_.append(
        tr("Rebuild Again starts from the shape before this one, with the values below."));
  } else if (can_rebuild_) {
    report_.append(
        is_closed
            ? tr("It is closed, so it can most likely be printed as it is. Rebuild makes a new "
                 "surface around it, but loses fine detail.")
            : tr("Rebuild makes a new closed surface around it. Fine detail is lost by that."));
  }
  for (const RepairOutcome::Step& step : steps) {
    if (step.fixed > 0) {
      report_.append(tr("%1: %L2").arg(InWords(step.operation->name)).arg(step.fixed));
    }
  }
  if (largest_move > 0) {
    const UserSettings& user = UserSettings::Instance();
    report_.append(tr("No corner was moved by more than %1 %2.")
                       .arg(QLocale().toString(largest_move / user.unitMillimeters(), 'g', 2),
                            user.unitName()));
  }
}

void RepairTool::setShown(int shown) {
  if (!canUndo() || shown == shown_ || shown < Result || shown > Original) {
    return;
  }
  shown_ = shown;
  if (shown_ != Result && !comparison_ && !stops_comparing_) {
    Compare();
  }
  preview_ = shown_ == Original              ? before_
             : shown_ == Both && comparison_ ? comparison_->scene
                                             : nullptr;
  lines_.clear();
  if (shown_ != Original) {
    AddChangedLines();
  }
  emit changed();
  emit pictureChanged();
}

void RepairTool::Compare() {
  using Compared = std::shared_ptr<const RepairComparison>;
  const auto stops = std::make_shared<std::atomic<bool>>(false);
  stops_comparing_ = stops;
  has_failed_to_compare_ = false;
  RunInBackground<Compared>(
      this,
      [stops, scene = document_->scene(), outcomes = outcomes_] {
        return CompareRepair(*scene, *outcomes, [&stops] { return stops->load(); });
      },
      [this, stops](const Compared& result) {
        if (stops != stops_comparing_) {
          return;
        }
        stops_comparing_.reset();
        comparison_ = result;
        has_failed_to_compare_ = !result;
        if (shown_ == Both && comparison_) {
          preview_ = comparison_->scene;
        }
        emit changed();
        emit pictureChanged();
      });
}

QString RepairTool::change() const {
  if (shown_ == Result) {
    return {};
  }
  if (stops_comparing_) {
    return tr("Measuring how much the shape changed…");
  }
  if (has_failed_to_compare_ || !comparison_) {
    return tr("The change in shape could not be measured.");
  }
  const UserSettings& user = UserSettings::Instance();
  return comparison_->place
             ? tr("The surface is at most %1 %2 from where it was.")
                   .arg(
                       QLocale().toString(comparison_->largest_mm / user.unitMillimeters(), 'g', 3),
                       user.unitName())
             : tr("The shape is the same as before.");
}

void RepairTool::Fail(const ObjectRepairError& failure) {
  using Kind = RepairError::Kind;
  const RepairError& error = failure.error;
  const MeshOperation* operation = FindOperation(error.operation);
  // The first look at a mesh is before all steps.
  const QString step = error.operation.empty() ? tr("Checking")
                       : operation != nullptr  ? InWords(operation->info().name)
                                               : QString::fromStdString(error.operation);
  const QString nothing_changed = tr("Nothing was changed.");
  state_ = State::kFailed;
  switch (error.kind) {
    case Kind::kOutOfMemory:
      if (limit_ != MemoryBudget::kNoLimit && error.needed_bytes > limit_) {
        report_ = {tr("The step “%1” needs about %2, and the limit is %3.")
                       .arg(step, SizeText(error.needed_bytes), SizeText(limit_)),
                   nothing_changed + " " +
                       tr("Raise the limit in the settings, or repair fewer objects at a time.")};
      } else {
        report_ = {
            tr("There is not enough memory for the step “%1”.").arg(step),
            nothing_changed + " " + tr("Close other programs, or repair fewer objects at a time.")};
      }
      return;
    case Kind::kNothingLeft:
      report_ = {tr("Nothing would be left of %1, since it has no surface.")
                     .arg(tr("“%1”").arg(NameOf(failure.object.value_or(ObjectId{})))),
                 nothing_changed};
      return;
    case Kind::kMissingOperation:
      report_ = {tr("The step “%1” is not in this version of Mulciber.").arg(step),
                 nothing_changed};
      return;
    case Kind::kFailed:
    case Kind::kCanceled:
      break;
  }
  report_ = {tr("The step “%1” didn't work.").arg(step), nothing_changed};
}

void RepairTool::stopHere() {
  if (canStopHere()) {
    is_stopping_ = true;
    work_->progress.StopHere();
    emit progressChanged();
  }
}

void RepairTool::cancel() {
  if (is_active()) {
    Close();
    emit changed();
    emit pictureChanged();
  }
}

void RepairTool::undo() {
  if (canUndo() && document_) {
    // Also closes the report.
    document_->undo();
  }
}

void RepairTool::Stop() {
  timer_.stop();
  if (work_) {
    work_->progress.Cancel();
    work_.reset();
  }
  status_ = {};
  finished_.clear();
  preview_.reset();
  lines_.clear();
}

void RepairTool::Close() {
  Stop();
  state_ = State::kIdle;
  request_ = {};
  outcomes_.reset();
  before_.reset();
  has_changed_ = false;
  was_stopped_ = false;
  can_rebuild_ = false;
  is_rebuild_ = false;
  source_.reset();
  precision_mm_ = 0;
  used_precision_mm_ = 0;
  gap_mm_ = 0;
  rebuild_note_.clear();
  shown_ = Result;
  if (stops_comparing_) {
    *stops_comparing_ = true;
    stops_comparing_.reset();
  }
  comparison_.reset();
  report_.clear();
}

void RepairTool::DocumentChanged() {
  if (is_applying_ || !is_active()) {
    return;
  }
  if (!is_working()) {
    cancel();
    return;
  }
  Stop();
  state_ = State::kFailed;
  report_ = {tr("The repair was stopped, since the objects were changed meanwhile.")};
  emit changed();
  emit pictureChanged();
}

void RepairTool::ShowProgress() {
  if (!work_ || !document_) {
    return;
  }
  // So short a time that the user would only see something flash.
  constexpr qint64 kSlowMs = 500;
  if (elapsed_.elapsed() < kSlowMs) {
    return;
  }
  const bool was_slow = std::exchange(is_slow_, true);
  status_ = work_->progress.Look();
  ShowPreview();
  if (!was_slow) {
    emit changed();
  }
  emit progressChanged();
}

void RepairTool::ShowPreview() {
  const bool is_wanted = UserSettings::Instance().showRepairs();
  bool has_changed = !lines_.empty();
  lines_.clear();
  if (!is_wanted) {
    has_changed |= preview_ != nullptr;
    preview_.reset();
    finished_.clear();
  } else if (status_.original) {
    MeshPtr& shown = finished_[status_.original];
    if (shown != status_.mesh) {
      shown = status_.mesh;
      has_changed = true;
      auto scene = std::make_shared<Scene>(*document_->scene());
      for (Object& object : scene->objects) {
        for (Part& part : object.parts) {
          const auto found = finished_.find(part.mesh);
          if (found != finished_.end() && found->second != part.mesh) {
            part.mesh = found->second;
            // It is about the triangles that were there before.
            part.surface = nullptr;
          }
        }
      }
      preview_ = std::move(scene);
    }
    AddLines(status_.original, *status_.mesh, status_.area);
    has_changed |= !lines_.empty();
  }
  if (has_changed) {
    emit pictureChanged();
  }
}

void RepairTool::AddLines(const MeshPtr& in_scene, const Mesh& mesh,
                          const std::vector<std::uint32_t>& triangles) {
  const std::size_t count = std::min(triangles.size(), kMaxMarkedTriangles);
  const Scene& scene = *document_->scene();
  for (const Object& object : scene.objects) {
    for (const Part& part : object.parts) {
      if (part.mesh != in_scene) {
        continue;
      }
      for (const Instance& instance : object.instances) {
        if (lines_.size() >= kMaxMarkedTriangles * 3) {
          return;
        }
        const Matrix4 world = scene.WorldTransform(instance) * part.transform;
        for (std::size_t i = 0; i < count; ++i) {
          const Triangle& triangle = mesh.triangles()[triangles[i]];
          std::array<Vec3d, 3> corners;
          for (std::size_t k = 0; k < 3; ++k) {
            corners.at(k) = world.TransformPoint(ToDouble(mesh.vertices()[triangle.at(k)]));
          }
          lines_.push_back({corners[0], corners[1]});
          lines_.push_back({corners[1], corners[2]});
          lines_.push_back({corners[2], corners[0]});
        }
      }
    }
  }
}

QString RepairTool::step() const {
  if (is_stopping_) {
    return tr("Stopping");
  }
  return status_.doing.empty() ? tr("Checking")
                               : tr("Step %L1 of %L2: %3")
                                     .arg(status_.step + 1)
                                     .arg(status_.step_count)
                                     .arg(InWords(status_.doing));
}

QString RepairTool::faultsLeft() const {
  return status_.original ? tr("Faults left: %L1").arg(status_.faults_left) : QString();
}

QString RepairTool::memory() const {
  if (!work_) {
    return {};
  }
  const QString used = SizeText(work_->memory.used());
  return limit_ == MemoryBudget::kNoLimit ? tr("Memory: %1").arg(used)
                                          : tr("Memory: %1 of %2").arg(used, SizeText(limit_));
}

QString RepairTool::NameOf(ObjectId id) const {
  if (document_) {
    const auto& objects = document_->scene()->objects;
    const auto object = std::ranges::find(objects, id, &Object::id);
    if (object != objects.end()) {
      return QString::fromStdString(object->name);
    }
  }
  return {};
}

}  // namespace mulciber
