#ifndef MULCIBER_CORE_IO_MODEL_PARSER_H_
#define MULCIBER_CORE_IO_MODEL_PARSER_H_

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/mesh.h"
#include "core/io/load_error.h"

namespace mulciber {

// What one 3D model part of a 3MF package says, before references between parts are followed.
struct ModelPart {
  struct ColorReference {
    std::uint32_t group = 0;
    std::uint32_t index = 0;
  };
  struct Component {
    std::string path;  // The package part that has the object. Empty if it is this one.
    std::uint32_t object_id = 0;
    Matrix4 transform;
  };
  // The colors of a triangle's corners.
  struct TriangleColors {
    std::uint32_t triangle = 0;
    std::uint32_t group = 0;
    std::array<std::uint32_t, 3> indices{};
  };
  // Has either triangles or components.
  struct Object {
    std::string name;
    std::vector<Vec3f> vertices;
    std::vector<Triangle> triangles;
    std::vector<Component> components;
    std::optional<ColorReference> color;
    std::vector<TriangleColors> triangle_colors;
    SurfaceColors surface;  // Only has painting.
    TriangleAttributes other_attributes;
  };
  struct Item {
    std::string path;
    std::uint32_t object_id = 0;
    Matrix4 transform;
    std::string printable;
  };

  double unit_mm = 1;
  std::map<std::string, std::string, std::less<>> metadata;
  std::map<std::uint32_t, Object> objects;
  std::vector<Item> items;
  std::map<std::uint32_t, std::vector<Color>> colors;  // Base materials and color groups.
};

// Reads a 3D model part, piece by piece. Refuses document type declarations, so nothing outside the
// file is ever read.
class ModelParser {
 public:
  ModelParser();
  ModelParser(const ModelParser&) = delete;
  ModelParser& operator=(const ModelParser&) = delete;
  ~ModelParser();

  // Returns false after an error. The rest is then ignored.
  bool Add(std::string_view piece);

  // Call once, after the last piece. `detail` of an error is empty, except for the name of an
  // extension.
  std::optional<LoadError> Finish();

  ModelPart& result();

 private:
  struct Impl;

  std::unique_ptr<Impl> impl_;
};

// Reads 12 numbers in the order that 3MF and Bambu Studio use, or nothing.
std::optional<Matrix4> ParseTransform(std::string_view text);

// Reads "#RRGGBB" or "#RRGGBBAA", or nothing.
std::optional<Color> ParseColor(std::string_view text);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_MODEL_PARSER_H_
