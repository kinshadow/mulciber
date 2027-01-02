// Reads PLY, glTF, COLLADA, FBX, 3D Studio and OFF files with Assimp. Takes only what can be
// printed: surfaces, their names and their colors.
#include <assimp/config.h>
#include <assimp/material.h>
#include <assimp/mesh.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <algorithm>
#include <array>
#include <assimp/Importer.hpp>
#include <assimp/ProgressHandler.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "assimp/assimp_files.h"
#include "assimp/format.h"
#include "common/joined_positions.h"
#include "mulciber_plugin.hpp"

namespace {

using mulciber_plugins::Format;
using mulciber_plugins::JoinedPositions;
using mulciber_plugins::Position;
using mulciber_sdk::Job;
using mulciber_sdk::PluginError;

using Rgba = std::array<std::uint8_t, 4>;

const MulciberHost* host = nullptr;
// What probe() found, for a file whose contents don't say it.
const Format* expected_format = nullptr;

class Progress : public Assimp::ProgressHandler {
 public:
  explicit Progress(const Job& job) : job_(job) {}

  bool Update(float fraction) override {
    if (!canceled_ && fraction >= 0) {
      try {
        job_.ReportProgress(static_cast<double>(fraction) * 0.8);
      } catch (const PluginError&) {
        canceled_ = true;
      }
    }
    return !canceled_;
  }
  bool canceled() const { return canceled_; }

 private:
  const Job& job_;
  bool canceled_ = false;
};

std::uint8_t ToByte(float value, bool is_linear) {
  float result = std::clamp(std::isfinite(value) ? value : 0.0F, 0.0F, 1.0F);
  if (is_linear) {
    result = result <= 0.0031308F ? result * 12.92F : 1.055F * std::pow(result, 1 / 2.4F) - 0.055F;
  }
  return static_cast<std::uint8_t>(std::lround(result * 255));
}

Rgba ToRgba(const aiColor4D& color, bool is_linear) {
  // Printed plastic isn't clear just because a picture of it was.
  return {ToByte(color.r, is_linear), ToByte(color.g, is_linear), ToByte(color.b, is_linear), 255};
}

std::string_view ToView(const aiString& text) { return {text.data, text.length}; }

// Leaves out what Assimp made up.
std::string_view RealName(const aiString& name) {
  const std::string_view text = ToView(name);
  const bool is_made_up = text.starts_with('<') || text.starts_with('$') ||
                          text.starts_with("nodes[") || text.starts_with("meshes[") ||
                          text.starts_with("3DSMesh_") || text == "ROOT" ||
                          text.find_first_not_of("0123456789") == std::string_view::npos;
  return is_made_up ? std::string_view() : text;
}

// Without the number at its end: "Bolt.003" and "Bolt_4" are both a bolt.
std::string_view WithoutNumber(std::string_view name) {
  const std::size_t end = name.find_last_not_of("0123456789._- ");
  return end == std::string_view::npos ? name : name.substr(0, end + 1);
}

class SceneReader {
 public:
  SceneReader(const Job& job, const Format& format, const aiScene& scene)
      : job_(job), format_(format), scene_(scene) {}

  void Run() {
    const double scale = FileScale();
    if (format_.millimeters > 0) {
      job_.SetUnit(Rounded(format_.millimeters * scale));
    }
    struct Step {
      const aiNode* node = nullptr;
      aiMatrix4x4 place;  // Of its parent.
    };
    job_.SetUp(format_.is_y_up ? MULCIBER_UP_Y : MULCIBER_UP_Z);
    aiMatrix4x4 start;
    if (format_.extension == "dae") {
      // Back to the numbers in the file, so that the user can choose another unit for them.
      aiMatrix4x4 smaller;
      start = start * aiMatrix4x4::Scaling(aiVector3D(static_cast<float>(1 / scale)), smaller);
    }
    std::vector<Step> steps = {{scene_.mRootNode, start}};
    while (!steps.empty()) {
      const Step step = steps.back();
      steps.pop_back();
      if (step.node == nullptr) {
        continue;
      }
      const aiMatrix4x4 place = step.place * step.node->mTransformation;
      ReadNode(*step.node, place);
      // The last one is taken first.
      for (unsigned int i = step.node->mNumChildren; i > 0; --i) {
        steps.push_back({step.node->mChildren[i - 1], place});
      }
      job_.ReportProgress(0.9);
    }
    Warn();
  }

 private:
  // How many meters (COLLADA) or centimeters (FBX) a unit of the file is. Otherwise 1.
  double FileScale() const {
    float scale = 1;
    if (format_.extension == "fbx" && scene_.mMetaData != nullptr) {
      // Assimp forgets to apply this.
      scene_.mMetaData->Get("UnitScaleFactor", scale);
    } else if (format_.extension == "dae" && scene_.mRootNode != nullptr) {
      // Assimp has applied it, and says it nowhere else.
      scale = std::cbrt(std::abs(aiMatrix3x3(scene_.mRootNode->mTransformation).Determinant()));
    }
    return std::isfinite(scale) && scale > 0 ? static_cast<double>(scale) : 1;
  }

  // To 6 digits, so that an inch is 25.4 mm again, and not 25.39999962.
  static double Rounded(double value) {
    const double digits = std::pow(10, 5 - std::floor(std::log10(value)));
    return std::round(value * digits) / digits;
  }

  // The color of everything with this material, if it says any.
  std::optional<aiColor4D> MaterialColor(unsigned int number) {
    if (!format_.has_materials || number >= scene_.mNumMaterials) {
      return std::nullopt;
    }
    const aiMaterial& material = *scene_.mMaterials[number];
    aiString name;
    // Assimp adds one where a file has none.
    if (material.Get(AI_MATKEY_NAME, name) == aiReturn_SUCCESS &&
        ToView(name) == AI_DEFAULT_MATERIAL_NAME) {
      return std::nullopt;
    }
    const bool has_picture = material.GetTextureCount(aiTextureType_DIFFUSE) > 0 ||
                             material.GetTextureCount(aiTextureType_BASE_COLOR) > 0;
    has_pictures_ = has_pictures_ || has_picture;
    aiColor4D color;
    if (material.Get(AI_MATKEY_BASE_COLOR, color) != aiReturn_SUCCESS &&
        material.Get(AI_MATKEY_COLOR_DIFFUSE, color) != aiReturn_SUCCESS) {
      return std::nullopt;
    }
    // This only says how to change the picture, which is left out.
    return has_picture ? std::nullopt : std::optional(color);
  }

  using Exact = aiMatrix4x4t<double>;

  // The meshes of a node, and its name. Nodes with the same are copies of one object.
  using CopyKey = std::pair<std::vector<unsigned int>, std::string_view>;
  struct Original {
    std::uint32_t object = 0;
    Exact back;  // Undoes its place.
  };

  static Exact ToExact(const aiMatrix4x4& m) {
    return {m.a1, m.a2, m.a3, m.a4, m.b1, m.b2, m.b3, m.b4,
            m.c1, m.c2, m.c3, m.c4, m.d1, m.d2, m.d3, m.d4};
  }

  // False if nothing like it was there yet, or if it can't be a copy because it is flat.
  bool AddCopy(const CopyKey& key, const aiMatrix4x4& place) const {
    const auto found = originals_.find(key);
    if (found == originals_.end()) {
      return false;
    }
    const Exact change = ToExact(place) * found->second.back;
    constexpr double kSmallest = 1e-6;
    constexpr double kLargest = 1e6;
    const double volume = std::abs(change.Determinant());
    if (!(volume > kSmallest && volume < kLargest)) {
      return false;
    }
    job_.AddCopy(found->second.object,
                 {change.a1, change.a2, change.a3, change.a4, change.b1, change.b2, change.b3,
                  change.b4, change.c1, change.c2, change.c3, change.c4});
    return true;
  }

  void ReadNode(const aiNode& node, const aiMatrix4x4& place) {
    // All meshes of a node are one thing. They are only apart where the material changes.
    JoinedPositions positions;
    std::vector<std::uint32_t> corners;
    std::vector<Rgba> colors;  // For each corner. An alpha of 0 is none.
    bool has_colors = false;
    std::string_view name = RealName(node.mName);
    const CopyKey key = {{node.mMeshes, node.mMeshes + node.mNumMeshes}, WithoutNumber(name)};
    if (AddCopy(key, place)) {
      return;
    }
    const bool is_mirrored = aiMatrix3x3(place).Determinant() < 0;
    for (unsigned int i = 0; i < node.mNumMeshes; ++i) {
      if (node.mMeshes[i] >= scene_.mNumMeshes) {
        throw PluginError(MULCIBER_DAMAGED);
      }
      const aiMesh& mesh = *scene_.mMeshes[node.mMeshes[i]];
      if (name.empty()) {
        name = RealName(mesh.mName);
      }
      has_bones_ = has_bones_ || mesh.mNumBones > 0;
      const std::optional<aiColor4D> material = MaterialColor(mesh.mMaterialIndex);
      const aiColor4D* own_colors = mesh.mColors[0];
      has_colors = has_colors || material || own_colors != nullptr;

      std::vector<std::uint32_t> numbers(mesh.mNumVertices);
      for (unsigned int vertex = 0; vertex < mesh.mNumVertices; ++vertex) {
        const aiVector3D& position = mesh.mVertices[vertex];
        if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
            !std::isfinite(position.z)) {
          throw PluginError(MULCIBER_DAMAGED, "It has a position that isn't a number.");
        }
        numbers[vertex] = positions.NumberOf({position.x, position.y, position.z});
      }
      for (unsigned int j = 0; j < mesh.mNumFaces; ++j) {
        const aiFace& face = mesh.mFaces[j];
        if (face.mNumIndices != 3) {
          has_lines_ = true;
          continue;
        }
        for (unsigned int k = 0; k < 3; ++k) {
          const unsigned int vertex = face.mIndices[is_mirrored ? 2 - k : k];
          if (vertex >= mesh.mNumVertices) {
            throw PluginError(MULCIBER_DAMAGED);
          }
          corners.push_back(numbers[vertex]);
          colors.push_back(ColorOf(material, own_colors, vertex));
        }
      }
    }
    if (!corners.empty()) {
      const std::uint32_t object =
          AddPart(name, positions, corners, has_colors ? colors : std::vector<Rgba>(), place);
      if (Exact back = ToExact(place); back.Determinant() != 0) {
        originals_.try_emplace(key, Original{object, back.Inverse()});
      }
    }
  }

  Rgba ColorOf(const std::optional<aiColor4D>& material, const aiColor4D* own,
               unsigned int vertex) const {
    if (own == nullptr) {
      return material ? ToRgba(*material, format_.has_linear_colors) : Rgba{};
    }
    aiColor4D color = own[vertex];
    if (material && format_.has_linear_colors) {
      color = color * *material;  // As glTF defines it. In other formats, one replaces the other.
    }
    return ToRgba(color, format_.has_linear_colors);
  }

  // Returns the number of its object.
  std::uint32_t AddPart(std::string_view name, const JoinedPositions& positions,
                        const std::vector<std::uint32_t>& corners, const std::vector<Rgba>& colors,
                        const aiMatrix4x4& place) const {
    std::vector<float> placed;
    placed.reserve(positions.size() * 3);
    for (std::uint32_t i = 0; i < positions.size(); ++i) {
      const Position position = positions.at(i);
      const aiVector3D result = place * aiVector3D(position[0], position[1], position[2]);
      placed.insert(placed.end(), {result.x, result.y, result.z});
    }
    mulciber_sdk::Part part{.name = name, .positions = placed, .triangles = corners};
    std::vector<std::uint8_t> bytes;
    if (!colors.empty()) {
      const Rgba& first = colors.front();
      if (std::ranges::all_of(colors, [&first](const Rgba& color) { return color == first; })) {
        part.color = first[3] > 0 ? first.data() : nullptr;
      } else {
        bytes.reserve(colors.size() * 4);
        for (const Rgba& color : colors) {
          bytes.insert(bytes.end(), color.begin(), color.end());
        }
        part.corner_colors = bytes;
      }
    }
    const std::uint32_t object = job_.AddObject(name);
    job_.AddPart(object, part);
    return object;
  }

  void Warn() const {
    std::string list;
    const auto add = [&list](bool is_there, std::string_view what) {
      if (is_there) {
        list += (list.empty() ? "" : ", ") + std::string(what);
      }
    };
    add(has_pictures_, "textures");
    add(scene_.mNumAnimations > 0, "animations");
    add(has_bones_, "bones");
    add(has_lines_, "points and lines");
    add(scene_.mNumCameras > 0, "cameras");
    add(scene_.mNumLights > 0, "lights");
    if (!list.empty()) {
      job_.AddWarning("Left out: " + list + ".");
    }
  }

  const Job& job_;
  const Format& format_;
  const aiScene& scene_;
  std::map<CopyKey, Original> originals_;
  bool has_pictures_ = false;
  bool has_bones_ = false;
  bool has_lines_ = false;
};

int32_t Probe(const MulciberProbe* probe) {
  const std::string_view head(reinterpret_cast<const char*>(probe->head), probe->head_length);
  const mulciber_plugins::Guess guess =
      mulciber_plugins::GuessFormat(head, mulciber_sdk::ToView(probe->extension));
  expected_format = guess.format;
  return guess.score;
}

void Import(const Job& job) {
  constexpr std::size_t kHeadLength = 1 << 16;
  std::string head(kHeadLength, '\0');
  head.resize(job.Read(0, head));
  const Format* format = mulciber_plugins::GuessFormat(head, {}).format;
  format = format != nullptr ? format : expected_format;
  if (format == nullptr) {
    throw PluginError(MULCIBER_UNSUPPORTED);
  }

  Assimp::Importer importer;
  Progress progress(job);
  const std::string name = "model." + std::string(format->extension);
  // The importer owns what it is given, unless it gets nothing in its place.
  mulciber_plugins::AssimpFiles files(job, name);
  importer.SetIOHandler(&files);
  importer.SetProgressHandler(&progress);
  // One node for each object, instead of a chain of helpers.
  importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
  importer.SetPropertyBool(AI_CONFIG_IMPORT_NO_SKELETON_MESHES, true);
  importer.SetPropertyBool(AI_CONFIG_IMPORT_COLLADA_USE_COLLADA_NAMES, true);
  const aiScene* scene = importer.ReadFile(name, aiProcess_Triangulate);
  const std::string error = importer.GetErrorString();
  importer.SetIOHandler(nullptr);
  importer.SetProgressHandler(nullptr);
  if (progress.canceled()) {
    throw PluginError(MULCIBER_CANCELED);
  }
  if (scene == nullptr) {
    if (error.find("raco") != std::string::npos) {
      throw PluginError(MULCIBER_UNSUPPORTED,
                        "It is compressed with Draco. Export it again without compression.");
    }
    throw PluginError(MULCIBER_DAMAGED, error);
  }
  SceneReader(job, *format, *scene).Run();
}

MulciberStatus ImportFile(MulciberJob* job) { return mulciber_sdk::Guard(*host, job, Import); }

constexpr MulciberImporter kImporter{
    .struct_size = sizeof(MulciberImporter), .probe = Probe, .import_file = ImportFile};

constexpr MulciberPlugin kPlugin{.struct_size = sizeof(MulciberPlugin),
                                 .interface_major = MULCIBER_INTERFACE_MAJOR,
                                 .interface_minor = MULCIBER_INTERFACE_MINOR,
                                 .importer = &kImporter,
                                 .exporter = nullptr,
                                 .tools = nullptr};

}  // namespace

const MulciberPlugin* mulciber_plugin_init(const MulciberHost* plugin_host) {
  host = plugin_host;
  return &kPlugin;
}
