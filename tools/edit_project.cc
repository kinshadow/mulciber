// Makes one edit to a 3MF file, mostly to its first object, and saves the result as the app would.
// For trying this on many real projects, whose results can then be compared and opened in Bambu
// Studio.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "core/document/arrange.h"
#include "core/document/combine.h"
#include "core/document/document.h"
#include "core/document/mesh_extract.h"
#include "core/document/organize.h"
#include "core/document/part_edit.h"
#include "core/document/plates.h"
#include "core/io/project_changes.h"
#include "core/io/project_reader.h"
#include "core/io/project_updater.h"
#include "core/io/project_writer.h"

namespace mulciber {
namespace {

// Leaves the scene as it is if it doesn't know the name.
Scene Edited(const Scene& scene, std::string_view edit, std::uint64_t& next_id) {
  const InstanceId first{scene.objects.front().id, 0};
  const auto new_id = [&next_id] { return ObjectId{next_id++}; };
  const Bounds bounds = scene.WorldBounds({first}).value_or(Bounds{});
  if (edit == "move") {
    return Transformed(scene, {first}, Matrix4::Translation({7, 3, 0})).value_or(scene);
  }
  if (edit == "mirror") {
    return Transformed(scene, {first}, ScalingAround({-1, 1, 1}, bounds.center())).value_or(scene);
  }
  if (edit == "delete") {
    return Without(scene, {first});
  }
  if (edit == "duplicate") {
    return WithCopies(scene, scene, {first}, new_id).scene;
  }
  const Selection all = AllCopies(scene);
  if (edit == "group") {
    const auto result = Grouped(scene, {all.begin(), all.end()}, "Group", new_id());
    return result ? result->scene : scene;
  }
  if (edit == "ungroup") {
    const auto result = Ungrouped(scene, all, new_id);
    return result ? result->scene : scene;
  }
  if (edit == "separate") {
    const auto result = Separated(scene, all, FindPieces(scene, all), new_id);
    return result ? result->scene : scene;
  }
  if (edit == "box") {
    Scene result = scene;
    const Primitive primitive = DefaultPrimitive(PrimitiveShape::kBox);
    Part part;
    part.name = "Box";
    part.mesh = MakePrimitive(primitive);
    part.primitive = primitive;
    const Instance place = FreePlace(scene, part.mesh->bounds(), bounds.center());
    result.objects.insert(result.objects.begin(), {new_id(), "Box", {std::move(part)}, {place}});
    return result;
  }
  if (edit == "remove_plate") {
    return WithoutPlate(scene, 0).value_or(scene);
  }
  if (edit == "fill") {
    return FillPlates(scene, AllCopies(scene), {}, true).scene;
  }
  if (edit == "subtract") {
    CombineRequest request;
    request.operation = BooleanOperation::kSubtract;
    request.base = first;
    request.others = {{scene.objects.back().id, 0}};
    request.new_id = new_id();
    request.makes_holes = true;
    SolidProgress progress;
    auto result = CombineObjects(scene, request, progress);
    if (auto* cut = std::get_if<CombineResult>(&result)) {
      return std::move(cut->scene);
    }
    std::cerr << "can't be subtracted\n";
    return scene;
  }
  if (edit == "hole") {
    const auto result = WithHole(scene, first, PrimitiveShape::kCylinder, "Cylinder");
    return result ? result->scene : scene;
  }
  if (edit == "extract" || edit == "extract_part") {
    // Half of the first part, as another object or part.
    const Part& part = scene.objects.front().parts.front();
    const MeshElements elements(part.mesh);
    ElementSet half = elements.None(ElementKind::kTriangle);
    for (std::size_t i = 0; i < half.size() / 2; ++i) {
      half.Set(i, true);
    }
    SolidProgress progress;
    MemoryBudget memory;
    auto result = Extract(part, elements, half, {.closes = true}, progress, memory);
    if (auto* parts = std::get_if<ExtractedParts>(&result)) {
      return WithExtracted(scene, {first, 0}, std::move(*parts), edit == "extract_part", "Piece",
                           new_id);
    }
    std::cerr << "can't be extracted\n";
    return scene;
  }
  if (edit == "cut") {
    SplitRequest request;
    request.objects = {first};
    request.point = bounds.center();
    request.normal = {1, 0, 0};
    request.new_ids = {new_id(), new_id()};
    SolidProgress progress;
    auto result = SplitObjects(scene, request, progress);
    if (auto* cut = std::get_if<CombineResult>(&result)) {
      return std::move(cut->scene);
    }
    std::cerr << "can't be cut\n";
  }
  return scene;
}

int Run(std::span<char*> arguments) {
  if (arguments.size() != 4 && arguments.size() != 5) {
    std::cerr << "Usage: edit_project input.3mf output.3mf "
                 "move|mirror|delete|duplicate|cut|group|ungroup|separate|hole|box|subtract|fill|"
                 "extract|extract_part|"
                 "remove_plate|none, "
                 "or several with + between them, "
                 "and then new for a file that isn't based on the input\n";
    return 2;
  }
  LoadProgress progress;
  auto loaded = LoadProject(arguments[1], progress);
  auto* const project = std::get_if<LoadedProject>(&loaded);
  if (project == nullptr) {
    std::cerr << "can't be read\n";
    return 1;
  }
  std::uint64_t next_id = 1;
  for (Object& object : project->scene.objects) {
    object.id = ObjectId{next_id++};
  }
  Scene scene = project->scene;
  std::istringstream edits(arguments[3]);
  for (std::string edit; std::getline(edits, edit, '+');) {
    scene = Edited(scene, edit, next_id);
  }
  for (const SaveNote& note : NotesFor(scene, project->scene, project->index.get())) {
    std::cout << "note " << static_cast<int>(note.kind) << " \"" << note.object << "\" plate "
              << note.plate + 1 << '\n';
  }
  if (arguments.size() == 5) {
    return WriteProject(scene, arguments[2], "0.0.0") ? 1 : 0;
  }
  const auto result =
      UpdateProject(scene, *project->index, arguments[1], project->stamp, arguments[2]);
  if (const auto* error = std::get_if<SaveError>(&result)) {
    std::cerr << "can't be saved, error " << static_cast<int>(*error) << '\n';
    return 1;
  }
  return 0;
}

}  // namespace
}  // namespace mulciber

int main(int argc, char** argv) {
  try {
    return mulciber::Run({argv, static_cast<std::size_t>(argc)});
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
