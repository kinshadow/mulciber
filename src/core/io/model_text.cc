#include "core/io/model_text.h"

#include <algorithm>
#include <cstddef>
#include <locale>
#include <span>
#include <sstream>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mulciber {
namespace {

// Such as "#FF8000FF".
std::string ToText(const Color& color) {
  constexpr std::string_view kDigits = "0123456789ABCDEF";
  std::string result = "#";
  for (const unsigned value : {color.red, color.green, color.blue, color.alpha}) {
    result += kDigits[value / 16];
    result += kDigits[value % 16];
  }
  return result;
}

// The colors of a part, each once, as a group in the 3MF Materials extension.
class ColorGroup {
 public:
  explicit ColorGroup(const Part& part) {
    if (part.color) {
      Add(*part.color);  // The first, since the part refers to it.
    }
    if (part.surface) {
      for (const SurfaceColors::Corners& corners : part.surface->corners) {
        std::ranges::for_each(corners.colors, [this](const Color& color) { Add(color); });
      }
    }
  }

  const std::vector<Color>& colors() const { return colors_; }
  std::size_t IndexOf(const Color& color) const { return numbers_.at(KeyOf(color)); }

 private:
  static std::uint32_t KeyOf(const Color& color) {
    return std::uint32_t{color.red} << 24U | std::uint32_t{color.green} << 16U |
           std::uint32_t{color.blue} << 8U | color.alpha;
  }

  void Add(const Color& color) {
    if (numbers_.try_emplace(KeyOf(color), colors_.size()).second) {
      colors_.push_back(color);
    }
  }

  std::vector<Color> colors_;
  std::unordered_map<std::uint32_t, std::size_t> numbers_;
};

// Goes through the values of an attribute in the order of the triangles.
struct AttributeReader {
  std::string_view name;
  std::span<const SurfaceColors::Painted> values;
  std::string_view text;

  void WriteFor(std::size_t triangle, std::ostream& out) {
    if (!values.empty() && values.front().triangle == triangle) {
      out << ' ' << name << "=\""
          << EscapedXml(text.substr(values.front().start, values.front().length)) << '"';
      values = values.subspan(1);
    }
  }
};

}  // namespace

std::string EscapedXml(std::string_view text) {
  std::string result;
  for (const char c : text) {
    switch (c) {
      case '&':
        result += "&amp;";
        break;
      case '<':
        result += "&lt;";
        break;
      case '"':
        result += "&quot;";
        break;
      default:
        // XML has no way to write the other control characters.
        result += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
  }
  return result;
}

std::string TransformText(const Matrix4& transform) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.precision(17);  // Enough to read back the same number.
  // See ParseTransform() for the order.
  for (std::size_t column = 0; column < 4; ++column) {
    for (std::size_t row = 0; row < 3; ++row) {
      out << (column + row == 0 ? "" : " ") << transform.at(row, column);
    }
  }
  return std::move(out).str();
}

bool HasOwnColors(const Part& part) {
  return part.color || (part.surface && !part.surface->corners.empty());
}

void WriteMeshObject(std::ostream& out, const MeshObject& object, const Part& part) {
  const Mesh& mesh = *part.mesh;
  const ColorGroup colors(part);
  if (!colors.colors().empty()) {
    out << R"(  <m:colorgroup xmlns:m="http://schemas.microsoft.com/3dmanufacturing/material/2015/02" id=")"
        << object.color_group << "\">\n";
    for (const Color& color : colors.colors()) {
      out << "   <m:color color=\"" << ToText(color) << "\"/>\n";
    }
    out << "  </m:colorgroup>\n";
  }
  out << "  <object id=\"" << object.id << R"(" type="model")" << object.attributes;
  if (part.color) {
    out << " pid=\"" << object.color_group << R"(" pindex="0")";
  }
  out << ">\n   <mesh>\n    <vertices>\n";
  const std::streamsize precision = out.precision(9);  // Enough for a float.
  for (const Vec3f& vertex : mesh.vertices()) {
    const Vec3f scaled =
        object.unit_mm == 1 ? vertex : ToFloat(ToDouble(vertex) * (1 / object.unit_mm));
    out << "     <vertex x=\"" << scaled.x << "\" y=\"" << scaled.y << "\" z=\"" << scaled.z
        << "\"/>\n";
  }
  out.precision(precision);
  out << "    </vertices>\n    <triangles>\n";
  std::span<const SurfaceColors::Corners> colored;
  std::vector<AttributeReader> attributes;
  if (part.surface) {
    colored = part.surface->corners;
    attributes.push_back({"paint_color", part.surface->painted, part.surface->paint_text});
  }
  if (part.file_data && part.file_data->attributes && part.file_data->mesh == part.mesh) {
    for (const TriangleAttribute& attribute : *part.file_data->attributes) {
      attributes.push_back({attribute.name, attribute.values, attribute.text});
    }
  }
  for (std::size_t i = 0; i < mesh.triangles().size(); ++i) {
    const Triangle& triangle = mesh.triangles()[i];
    out << "     <triangle v1=\"" << triangle[0] << "\" v2=\"" << triangle[1] << "\" v3=\""
        << triangle[2] << '"';
    if (!colored.empty() && colored.front().triangle == i) {
      const auto& [first, second, third] = colored.front().colors;
      out << " pid=\"" << object.color_group << "\" p1=\"" << colors.IndexOf(first) << "\" p2=\""
          << colors.IndexOf(second) << "\" p3=\"" << colors.IndexOf(third) << '"';
      colored = colored.subspan(1);
    }
    for (AttributeReader& attribute : attributes) {
      attribute.WriteFor(i, out);
    }
    out << "/>\n";
  }
  out << "    </triangles>\n   </mesh>\n  </object>\n";
}

}  // namespace mulciber
