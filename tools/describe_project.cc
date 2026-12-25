// Prints what Mulciber finds in 3MF files, and how long reading them takes. For comparing with what
// Bambu Studio shows, and for PE3.
#include <chrono>
#include <cstddef>
#include <exception>
#include <iostream>
#include <span>
#include <string_view>
#include <variant>

#include "core/document/document.h"
#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/io/project_reader.h"
#include "core/view/camera.h"
#include "core/view/colored_surface.h"
#include "core/view/pick.h"

namespace {

using Clock = std::chrono::steady_clock;

double MillisecondsSince(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

std::string_view RoleName(mulciber::PartRole role) {
  switch (role) {
    case mulciber::PartRole::kNormal:
      return "normal";
    case mulciber::PartRole::kNegative:
      return "negative";
    case mulciber::PartRole::kModifier:
      return "modifier";
    case mulciber::PartRole::kSupportBlocker:
      return "support blocker";
    case mulciber::PartRole::kSupportEnforcer:
      return "support enforcer";
  }
  return "?";
}

std::ostream& operator<<(std::ostream& out, const mulciber::Bounds& bounds) {
  const mulciber::Vec3d size = bounds.size();
  return out << size.x << " x " << size.y << " x " << size.z << " mm at " << bounds.minimum.x
             << ", " << bounds.minimum.y << ", " << bounds.minimum.z;
}

void Describe(const mulciber::LoadedProject& project) {
  const mulciber::Scene& scene = project.scene;
  std::cout << (project.is_bambu_project ? "  Bambu project" : "  plain 3MF")
            << (project.is_from_newer_version ? ", newer than tested" : "") << "; "
            << scene.plates.size() << " plate(s) of " << scene.plate_width_mm << " x "
            << scene.plate_depth_mm << " mm; " << scene.filaments.size() << " filament(s)\n";
  for (const mulciber::Object& object : scene.objects) {
    std::cout << "  \"" << object.name << "\"\n";
    for (const mulciber::Part& part : object.parts) {
      std::cout << "    " << RoleName(part.role) << " \"" << part.name << "\", "
                << part.mesh->triangles().size() << " triangles";
      if (part.filament) {
        std::cout << ", filament " << *part.filament + 1;
      }
      if (part.surface) {
        std::cout << ", " << part.surface->painted.size() << " painted and "
                  << part.surface->corners.size() << " colored";
        const Clock::time_point start = Clock::now();
        const auto colored =
            mulciber::MakeColoredSurface(*part.mesh, *part.surface, scene.filaments, {});
        std::cout << ", drawn as " << colored.triangles.size() << " triangles, made in "
                  << MillisecondsSince(start) << " ms";
      }
      const Clock::time_point start = Clock::now();
      const mulciber::MeshReport report = mulciber::CheckMesh(*part.mesh);
      std::cout << "; " << (report.is_solid() ? "solid" : "not solid") << ": "
                << report.holes.size() << " hole(s), " << report.crowded_edges.size()
                << " crowded and " << report.misfacing_edges << " misfacing edge(s), "
                << report.duplicate_faces << " duplicate and " << report.flat_faces
                << " flat face(s)" << (report.is_inside_out ? ", inside out" : "")
                << "; checked in " << MillisecondsSince(start) << " ms";
      const Clock::time_point search_start = Clock::now();
      mulciber::CrossingOptions options;
      options.is_inside_out = report.is_inside_out;
      if (const auto crossings = mulciber::FindCrossings(*part.mesh, options)) {
        std::cout << "; " << (crossings->has_more ? "more than " : "") << crossings->lines.size()
                  << " crossing(s), found in " << MillisecondsSince(search_start) << " ms";
      }
      std::cout << '\n';
    }
    for (const mulciber::Instance& instance : object.instances) {
      std::cout << "    on plate " << instance.plate + 1 << ": "
                << scene.WorldBounds(object, instance)
                << (scene.IsOutsidePlate(object, instance) ? ", outside it" : "") << '\n';
    }
  }
}

bool DescribeFile(const char* path) {
  mulciber::LoadProgress progress;
  const Clock::time_point start = Clock::now();
  const auto result = mulciber::LoadProject(path, progress);
  std::cout << path << ": " << MillisecondsSince(start) << " ms\n";
  if (const auto* error = std::get_if<mulciber::LoadError>(&result)) {
    std::cout << "  error " << static_cast<int>(error->kind) << ' ' << error->detail << '\n';
    return false;
  }
  const auto& project = std::get<mulciber::LoadedProject>(result);
  Describe(project);

  mulciber::Camera camera;
  camera.FitTo(project.scene.WorldBounds().value_or(mulciber::Bounds{}), 1);
  const Clock::time_point pick_start = Clock::now();
  const bool found = mulciber::Pick(project.scene, camera.RayThrough(0.5, 0.5, 1)).has_value();
  std::cout << "  picking in the middle: " << (found ? "found" : "nothing") << " in "
            << MillisecondsSince(pick_start) << " ms\n";
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    bool all_opened = true;
    for (const char* path : std::span(argv, static_cast<std::size_t>(argc)).subspan(1)) {
      all_opened = DescribeFile(path) && all_opened;
    }
    return all_opened ? 0 : 1;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
