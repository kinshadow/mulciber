#ifndef MULCIBER_CORE_IO_PROJECT_INDEX_H_
#define MULCIBER_CORE_IO_PROJECT_INDEX_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "core/document/document.h"

namespace mulciber {

// Where things of a document are in the file that it was read from or last saved to.
struct ProjectIndex {
  // The package part and number of an object.
  using Key = std::pair<std::string, std::uint32_t>;
  // What makes two parts share an object that holds a mesh.
  using Shape = std::tuple<const Mesh*, const SurfaceColors*, std::optional<std::uint32_t>>;

  static Shape ShapeOf(const Part& part) {
    std::optional<std::uint32_t> color;
    if (part.color) {
      color = std::uint32_t{part.color->red} << 24U | std::uint32_t{part.color->green} << 16U |
              std::uint32_t{part.color->blue} << 8U | part.color->alpha;
    }
    return {part.mesh.get(), part.surface.get(), color};
  }

  // What the file has. Also keeps alive what the pointers below refer to. Its objects have the
  // IDs of the document, or none after reading.
  Scene scene;
  std::vector<Key> objects;  // Of each object of the scene.
  struct Copy {
    std::size_t plate = 0;
    std::size_t item = 0;  // Its place in the list of build items.
    std::string number;    // Its identify_id, or empty.
  };
  std::vector<std::vector<Copy>> copies;  // Of each object of the scene.

  std::string root_name;      // The package part with the build items.
  bool has_settings = false;  // It is a Bambu Studio project with kModelSettings.
  std::map<Shape, Key> meshes;
  std::map<Key, std::vector<Key>> components;  // Of every object.
  std::uint32_t largest_id = 0;                // Of all objects and resources.
  std::set<std::size_t> sliced_plates;         // Those that have G-code.
};

using ProjectIndexPtr = std::shared_ptr<const ProjectIndex>;

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PROJECT_INDEX_H_
