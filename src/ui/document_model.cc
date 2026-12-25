#include "document_model.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

QString ToQString(const std::optional<std::string_view>& text) {
  return text ? QString::fromUtf8(text->data(), static_cast<qsizetype>(text->size())) : QString();
}

}  // namespace

int DocumentModel::objectCount() const { return static_cast<int>(scene()->objects.size()); }

qint64 DocumentModel::triangleCount() const {
  std::size_t count = 0;
  for (const Object& object : scene()->objects) {
    count += object.mesh->triangles().size();
  }
  return static_cast<qint64>(count);
}

QString DocumentModel::undoName() const { return ToQString(document_.undo_name()); }

QString DocumentModel::redoName() const { return ToQString(document_.redo_name()); }

void DocumentModel::addBox() { Add(tr("Box"), MakeBox({20, 20, 20})); }

void DocumentModel::addTestSphere(int triangles) {
  // MakeSphere gives 2 * segments * (rings - 1) triangles. Twice as many segments as rings makes
  // them roughly square.
  const auto rings =
      std::max<std::size_t>(3, static_cast<std::size_t>(std::lround(std::sqrt(triangles / 4.0))));
  Add(tr("Test Sphere"), MakeSphere(80, rings * 2, rings + 1));
}

void DocumentModel::undo() {
  if (document_.Undo()) {
    emit changed();
  }
}

void DocumentModel::redo() {
  if (document_.Redo()) {
    emit changed();
  }
}

void DocumentModel::Add(const QString& name, MeshPtr mesh) {
  constexpr double kGapMm = 5;
  Scene scene = *document_.scene();
  double x = 0;
  if (const auto bounds = scene.WorldBounds()) {
    x = bounds->maximum.x + kGapMm - mesh->bounds().minimum.x;
  }
  scene.objects.push_back(
      {document_.NewId(), name.toStdString(), std::move(mesh), Matrix4::Translation({x, 0, 0})});
  //: The name of an undo step. %1 is what was added, such as "Box".
  document_.Commit(tr("Add %1").arg(name).toStdString(), std::move(scene));
  emit changed();
}

}  // namespace mulciber
