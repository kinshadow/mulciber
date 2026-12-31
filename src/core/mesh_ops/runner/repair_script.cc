#include "core/mesh_ops/runner/repair_script.h"

#include <algorithm>

#include "core/mesh_ops/runner/operations.h"

namespace mulciber {

const RepairScript& SimpleRepair() {
  // Some are done again: filling can add triangles that are double or flat, and only a closed shell
  // has an outside.
  static const RepairScript script = {{"stitch"},     {"remove_faulty"}, {"fix_facing"},
                                      {"fill_holes"}, {"remove_faulty"}, {"fix_facing"}};
  return script;
}

const RepairScript& StandardRepair() {
  static const RepairScript script = {
      {"stitch"},        {"remove_faulty"},        {"fix_facing"},   {"split_shared"},
      {"fill_holes"},    {"remove_faulty"},        {"split_shared"}, {"fix_facing"},
      {"remove_shells"}, {"resolve_intersections"}};
  return script;
}

const RepairScript& RebuildRepair() {
  static const RepairScript script = {{"wrap"}};
  return script;
}

const RepairScript* FindIncludedRepair(std::string_view name) {
  if (name == "simple") {
    return &SimpleRepair();
  }
  if (name == "standard") {
    return &StandardRepair();
  }
  return name == "rebuild" ? &RebuildRepair() : nullptr;
}

bool CanBeRepairStep(const OperationInfo& operation) { return !operation.needs_selection; }

RepairScript ForScale(RepairScript script, double scale) {
  if (!(scale > 0)) {
    return script;
  }
  for (RepairStep& step : script) {
    const MeshOperation* const operation = FindOperation(step.operation);
    if (operation == nullptr) {
      continue;
    }
    for (const SettingInfo& setting : operation->info().settings) {
      const auto given = step.settings.find(setting.id);
      if (setting.is_length && given != step.settings.end()) {
        given->second /= scale;
      }
    }
  }
  return script;
}

}  // namespace mulciber
