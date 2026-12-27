#include "repair_tool.h"

#include <QCoreApplication>
#include <QFuture>
#include <QLocale>
#include <QPromise>
#include <QThreadPool>
#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/mesh_ops/runner/operations.h"
#include "platform/process.h"
#include "user_settings.h"

namespace mulciber {
namespace {

// More lines than this only make the picture darker.
constexpr std::size_t kMaxMarkedTriangles = 4'000;

const RepairScript& FillHoleScript() {
  static const RepairScript script = {{"fill_holes"}};
  return script;
}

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
      if (canUndo()) {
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
  ObjectRepairRequest request{.objects = {}, .script = &StandardRepair()};
  const Scene& scene = *document_->scene();
  if (!document_->selection().empty()) {
    for (const InstanceId& id : document_->selection_order()) {
      if (std::ranges::find(request.objects, id.object) == request.objects.end()) {
        request.objects.push_back(id.object);
      }
    }
  } else {
    const MeshReports& reports = *document_->reports();
    const Selection hidden = document_->Hidden(scene);
    for (const Object& object : scene.objects) {
      bool is_free = true;
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        is_free &= !object.instances[i].is_locked && !hidden.contains({object.id, i});
      }
      const bool is_faulty = std::ranges::any_of(object.parts, [&reports](const Part& part) {
        const auto report = reports.find(part.mesh);
        return report == reports.end() || report->second->fault_count() > 0 ||
               HasCrossings(*report->second);
      });
      if (is_free && is_faulty) {
        request.objects.push_back(object.id);
      }
    }
  }
  Begin(std::move(request));
}

void RepairTool::startHole(const FaultListModel* faults, int row) {
  if (!document_ || faults == nullptr || is_working()) {
    return;
  }
  if (auto hole = faults->HoleOf(row)) {
    Begin({.objects = {hole->object},
           .script = &FillHoleScript(),
           .only_mesh = std::move(hole->mesh),
           .outline = std::move(hole->outline)});
  }
}

void RepairTool::startFor(SolidTool* tool) {
  if (!document_ || tool == nullptr || is_working()) {
    return;
  }
  if (const std::optional<ObjectId> object = tool->broken_object()) {
    tool->cancel();
    Begin({.objects = {*object}, .script = &StandardRepair()});
  }
}

void RepairTool::Begin(ObjectRepairRequest request) {
  Close();
  request_ = std::move(request);
  subject_ = request_.objects.size() == 1 ? tr("“%1”").arg(NameOf(request_.objects.front()))
                                          : tr("%L1 objects").arg(request_.objects.size());
  const RepairSettings& settings = UserSettings::Instance().settings().repair;
  limit_ = settings.memory_limit.mib > 0
               ? static_cast<std::uint64_t>(settings.memory_limit.mib) << 20U
               : MemoryBudget::kNoLimit;
  const std::uint64_t needed = EstimateMemory(*document_->scene(), request_);
  const std::uint64_t free = FreeMemory();
  if (needed > limit_) {
    report_ = {tr("This repair may need about %1, and the limit is %2.")
                   .arg(SizeText(needed), SizeText(limit_)),
               tr("If it reaches the limit, it stops and changes nothing. The limit is in the "
                  "settings.")};
  } else if (settings.warn_about_memory && free > 0 && needed > free) {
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
  elapsed_.start();
  timer_.start();

  auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(this, [this, work](const Result& result) { Receive(work, result); });
  promise->start();
  QThreadPool::globalInstance()->start(
      [promise, work, scene = document_->scene(), request = request_] {
        promise->addResult(std::make_shared<const std::variant<ObjectRepair, ObjectRepairError>>(
            RepairObjects(*scene, request, work->progress, work->memory)));
        promise->finish();
      });
  emit changed();
}

void RepairTool::Receive(const std::shared_ptr<Work>& work, const Result& result) {
  if (work != work_) {
    return;
  }
  Stop();
  if (const auto* error = std::get_if<ObjectRepairError>(result.get())) {
    Fail(*error);
  } else {
    Finish(std::get<ObjectRepair>(*result));
  }
  emit changed();
  emit pictureChanged();
}

void RepairTool::Finish(const ObjectRepair& repair) {
  state_ = State::kDone;
  has_changed_ = !repair.outcomes.empty();
  if (!has_changed_) {
    report_ = {tr("There was nothing to repair.")};
    return;
  }
  outcomes_ = repair.outcomes;
  lost_painting_ = repair.lost_painting;
  is_applying_ = true;
  document_->Apply(request_.only_mesh ? tr("Fill Hole") : tr("Repair"), repair.scene,
                   document_->selection());
  is_applying_ = false;
  for (const auto& [before, outcome] : outcomes_) {
    std::vector<std::uint32_t> triangles;
    for (std::uint32_t i = 0; i < outcome.sources.size(); ++i) {
      const TriangleSource& source = outcome.sources[i];
      if (source.is_changed || source.triangle == TriangleSource::kNew) {
        triangles.push_back(i);
      }
    }
    AddLines(outcome.mesh, *outcome.mesh, triangles);
  }
  DescribeResult();
}

void RepairTool::DescribeResult() {
  report_.clear();
  std::vector<RepairOutcome::Step> steps;
  double largest_move = 0;
  std::size_t faults = 0;
  bool has_crossings = false;
  const MeshReports& reports = *document_->reports();
  for (const auto& [before, outcome] : outcomes_) {
    for (const RepairOutcome::Step& step : outcome.steps) {
      const auto same = std::ranges::find(steps, step.operation, &RepairOutcome::Step::operation);
      if (same == steps.end()) {
        steps.push_back(step);
      } else {
        same->fixed += step.fixed;
      }
    }
    largest_move = std::max(largest_move, outcome.largest_move_mm);
    faults += outcome.after.fault_count();
    // The search for crossings takes longer, and is done when the document has the new mesh.
    const auto report = reports.find(outcome.mesh);
    has_crossings |= report != reports.end() && HasCrossings(*report->second);
  }
  if (faults > 0) {
    report_.append(tr("Repaired in part. Faults that are left: %L1").arg(faults));
  } else if (has_crossings) {
    report_.append(tr("Repaired, but some faces still cross each other."));
  } else {
    report_.append(tr("Repaired."));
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
  if (lost_painting_ > 0) {
    report_.append(tr("Triangles that lost their painting: %L1").arg(lost_painting_));
  }
}

void RepairTool::Fail(const ObjectRepairError& failure) {
  using Kind = RepairError::Kind;
  const RepairError& error = failure.error;
  const MeshOperation* operation = FindOperation(error.operation);
  const QString step = operation != nullptr ? InWords(operation->info().name)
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
  outcomes_.clear();
  has_changed_ = false;
  lost_painting_ = 0;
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
