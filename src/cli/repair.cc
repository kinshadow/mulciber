#include "cli/repair.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <set>
#include <utility>

#include "core/document/repair_objects.h"
#include "core/geometry/crossings.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

std::string NameOf(const std::string& operation) {
  // The first look at a mesh is before all steps.
  if (operation.empty()) {
    return "Checking";
  }
  const MeshOperation* const found = FindOperation(operation);
  return found != nullptr ? std::string(found->info().name) : operation;
}

std::string InMegabytes(std::uint64_t bytes) { return std::to_string((bytes >> 20U) + 1) + " MB"; }

std::string Describe(const ObjectRepairError& failure, const Scene& scene, std::uint64_t limit) {
  using Kind = RepairError::Kind;
  const RepairError& error = failure.error;
  const std::string step = "The step \"" + NameOf(error.operation) + "\"";
  const auto object = std::ranges::find(scene.objects, failure.object, &Object::id);
  const std::string where =
      object != scene.objects.end() ? " The object was \"" + object->name + "\"." : "";
  switch (error.kind) {
    case Kind::kCanceled:
      return "Canceled.";
    case Kind::kOutOfMemory:
      return limit != MemoryBudget::kNoLimit && error.needed_bytes > limit
                 ? step + " needs about " + InMegabytes(error.needed_bytes) +
                       ", and the limit is " + std::to_string(limit >> 20U) +
                       " MB. Change it with --repair-memory." + where
                 : "There isn't enough memory for the step \"" + NameOf(error.operation) + "\"." +
                       where;
    case Kind::kNothingLeft:
      return "Nothing would be left, since there is no surface." + where;
    case Kind::kMissingOperation:
      return step + " is not in this version of Mulciber, or can't be used in a script.";
    case Kind::kFailed:
      break;
  }
  return step + " didn't work." + where;
}

// Null if it was canceled.
std::unique_ptr<std::map<MeshPtr, MeshReport>> CheckAll(const Scene& scene,
                                                        const LoadProgress& progress) {
  auto result = std::make_unique<std::map<MeshPtr, MeshReport>>();
  for (const Object& object : scene.objects) {
    for (const Part& part : object.parts) {
      if (result->contains(part.mesh)) {
        continue;
      }
      MeshReport report = CheckMesh(*part.mesh);
      CrossingOptions options;
      options.is_inside_out = report.is_inside_out;
      options.should_stop = [&progress] { return progress.canceled.load(); };
      report.crossings = FindCrossings(*part.mesh, options);
      if (!report.crossings) {
        return nullptr;
      }
      result->emplace(part.mesh, std::move(report));
    }
  }
  return result;
}

std::size_t CountFaults(const std::map<MeshPtr, MeshReport>& reports) {
  std::size_t result = 0;
  for (const auto& [mesh, report] : reports) {
    result += report.fault_count();
  }
  return result;
}

void CheckVersions(const RepairScript& script, std::vector<std::string>& warnings) {
  std::set<std::string> told;
  for (const RepairStep& step : script) {
    const MeshOperation* const operation = FindOperation(step.operation);
    if (operation != nullptr && step.version > 0 && step.version != operation->info().version &&
        told.insert(step.operation).second) {
      warnings.push_back("The script was made with another version of the step \"" +
                         NameOf(step.operation) + "\", so the result may differ.");
    }
  }
}

}  // namespace

const RepairScript* FindScript(const RepairSettings& settings, const std::string& name) {
  if (const RepairScript* const included = FindIncludedRepair(name)) {
    return included;
  }
  const auto own = settings.scripts.find(name);
  return own != settings.scripts.end() ? &own->second : nullptr;
}

std::variant<RepairReport, Failure> Repair(const PluginList& plugins, const RepairOptions& options,
                                           LoadProgress& progress,
                                           std::vector<std::string>& warnings) {
  const RepairScript* const script = FindScript(options.settings, options.script);
  if (script == nullptr) {
    std::string known;
    for (const std::string_view name : kIncludedRepairs) {
      known += (known.empty() ? "" : ", ") + std::string(name);
    }
    for (const auto& [name, unused] : options.settings.scripts) {
      known += ", " + name;
    }
    return Failure{"There is no script with this name. There are: " + known};
  }
  CheckVersions(*script, warnings);
  const auto read = ReadModel(plugins, options.files, progress, warnings);
  if (const auto* failure = std::get_if<Failure>(&read)) {
    return *failure;
  }
  const auto& input = std::get<InputModel>(read);
  const auto before = CheckAll(input.scene, progress);
  if (!before) {
    return Failure{"Canceled."};
  }

  ObjectRepairRequest request{.objects = {}, .script = std::make_shared<RepairScript>(*script)};
  for (const Object& object : input.scene.objects) {
    request.objects.push_back(object.id);
  }
  const std::uint64_t limit = options.settings.memory_limit.mib > 0
                                  ? static_cast<std::uint64_t>(options.settings.memory_limit.mib)
                                        << 20U
                                  : MemoryBudget::kNoLimit;
  RepairProgress repair_progress;
  MemoryBudget memory(limit);
  auto work = std::async(std::launch::async, [&] {
    return RepairObjects(input.scene, request, repair_progress, memory);
  });
  // What catches Ctrl+C can only set a number.
  constexpr std::chrono::milliseconds kPause(50);
  while (work.wait_for(kPause) != std::future_status::ready) {
    if (progress.canceled) {
      repair_progress.Cancel();
    }
  }
  const auto result = work.get();
  if (const auto* error = std::get_if<ObjectRepairError>(&result)) {
    return Failure{Describe(*error, input.scene, limit)};
  }
  const auto& repair = std::get<ObjectRepair>(result);
  const auto after = CheckAll(repair.scene, progress);
  if (!after) {
    return Failure{"Canceled."};
  }
  if (auto failure = WriteModel(plugins, options.files, input, repair.scene, progress, warnings)) {
    return *std::move(failure);
  }

  RepairReport report{.lines = {}, .faults_left = CountFaults(*after)};
  std::map<std::string_view, std::size_t> fixed;
  std::vector<std::string_view> order;
  for (const auto& [mesh, outcome] : repair.outcomes) {
    for (const RepairOutcome::Step& step : outcome.steps) {
      if (!fixed.contains(step.operation->name)) {
        order.push_back(step.operation->name);
      }
      fixed[step.operation->name] += step.fixed;
    }
  }
  report.lines.push_back("Faults before: " + std::to_string(CountFaults(*before)));
  for (const std::string_view name : order) {
    if (fixed[name] > 0) {
      report.lines.push_back(std::string(name) + ": " + std::to_string(fixed[name]));
    }
  }
  report.lines.push_back("Faults left: " + std::to_string(report.faults_left));
  return report;
}

}  // namespace mulciber
