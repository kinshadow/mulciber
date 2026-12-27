// The formats that the assimp plugin reads. Every sample is the same corner of a box: 10 mm wide,
// 20 mm deep and 30 mm high, in the units and directions of its format.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "plugins/import_fixture.h"

namespace mulciber {
namespace {

constexpr Color kOrange{255, 128, 0, 255};

class FormatsTest : public ImportTest {
 protected:
  // Checks the shape in millimeters, and returns the file.
  ImportedFile ExpectSample(const std::filesystem::path& path) {
    ImportedFile file = FileOf(Import(path));
    if (file.scene.objects.size() != 1 || file.scene.objects[0].parts.size() != 1) {
      ADD_FAILURE() << file.scene.objects.size() << " objects";
      return file;
    }
    const Scene scene = PlaceImported(file, file.millimeters_per_unit.value_or(1));
    const Bounds bounds = scene.WorldBounds().value_or(Bounds{});
    EXPECT_LT(Length(bounds.size() - Vec3d{10, 20, 30}), 1e-3)
        << bounds.size().x << ' ' << bounds.size().y << ' ' << bounds.size().z;
    // The corner with the three square faces is at the front left, below. So it isn't mirrored.
    const Mesh& mesh = *file.scene.objects[0].parts[0].mesh;
    EXPECT_EQ(mesh.vertices().size(), 4U);
    EXPECT_EQ(mesh.triangles().size(), 4U);
    EXPECT_TRUE(CheckMesh(mesh).is_solid());
    const Bounds own = file.scene.WorldBounds().value_or(Bounds{});
    EXPECT_TRUE(std::ranges::any_of(mesh.vertices(), [&own](const Vec3f& vertex) {
      return Length(ToDouble(vertex) - own.minimum) < 1e-6 * Length(own.size());
    }));
    return file;
  }
};

constexpr const char* kPly = R"(ply
format ascii 1.0
element vertex 4
property float x
property float y
property float z
property uchar red
property uchar green
property uchar blue
element face 4
property list uchar int vertex_indices
end_header
0 0 0 255 128 0
10 0 0 255 128 0
0 20 0 255 128 0
0 0 30 255 128 0
3 0 2 1
3 0 1 3
3 1 2 3
3 2 0 3
)";

constexpr const char* kOff =
    "OFF\n4 4 6\n0 0 0\n10 0 0\n0 20 0\n0 0 30\n"
    "3 0 2 1\n3 0 1 3\n3 1 2 3\n3 2 0 3\n";

// `up` is y or z. In centimeters.
std::string Collada(char up) {
  const std::string positions = up == 'Z' ? "0 0 0 1 0 0 0 2 0 0 0 3" : "0 0 0 1 0 0 0 0 -2 0 3 0";
  return R"(<?xml version="1.0" encoding="utf-8"?>
<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><unit name="centimeter" meter="0.01"/><up_axis>)" +
         std::string(1, up) + R"(_UP</up_axis></asset>
<library_effects><effect id="e"><profile_COMMON><technique sid="t"><lambert><diffuse>
<color>1 0.502 0 1</color></diffuse></lambert></technique></profile_COMMON></effect></library_effects>
<library_materials><material id="m" name="m"><instance_effect url="#e"/></material></library_materials>
<library_geometries><geometry id="g" name="g"><mesh>
<source id="p"><float_array id="a" count="12">)" +
         positions + R"(</float_array><technique_common>
<accessor source="#a" count="4" stride="3"><param name="X" type="float"/><param name="Y" type="float"/>
<param name="Z" type="float"/></accessor></technique_common></source>
<vertices id="v"><input semantic="POSITION" source="#p"/></vertices>
<triangles material="s" count="4"><input semantic="VERTEX" source="#v" offset="0"/>
<p>0 2 1 0 1 3 1 2 3 2 0 3</p></triangles></mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="s"><node id="n" name="Corner é">
<instance_geometry url="#g"><bind_material><technique_common>
<instance_material symbol="s" target="#m"/></technique_common></bind_material></instance_geometry>
</node></visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#s"/></scene></COLLADA>)";
}

// In inches, with z up.
constexpr const char* kFbx = R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {
	FBXHeaderVersion: 1003
	FBXVersion: 7400
}
GlobalSettings:  {
	Version: 1000
	Properties70:  {
		P: "UpAxis", "int", "Integer", "",2
		P: "UpAxisSign", "int", "Integer", "",1
		P: "FrontAxis", "int", "Integer", "",1
		P: "FrontAxisSign", "int", "Integer", "",-1
		P: "CoordAxis", "int", "Integer", "",0
		P: "CoordAxisSign", "int", "Integer", "",1
		P: "UnitScaleFactor", "double", "Number", "",2.54
	}
}
Objects:  {
	Geometry: 1, "Geometry::", "Mesh" {
		Vertices: *12 {
			a: 0,0,0,0.39370079,0,0,0,0.78740157,0,0,0,1.18110236
		}
		PolygonVertexIndex: *12 {
			a: 0,2,-2,0,1,-4,1,2,-4,2,0,-4
		}
		GeometryVersion: 124
		LayerElementMaterial: 0 {
			Version: 101
			Name: ""
			MappingInformationType: "AllSame"
			ReferenceInformationType: "IndexToDirect"
			Materials: *1 {
				a: 0
			}
		}
		Layer: 0 {
			Version: 100
			LayerElement:  {
				Type: "LayerElementMaterial"
				TypedIndex: 0
			}
		}
	}
	Model: 2, "Model::Corner é", "Mesh" {
		Version: 232
	}
	Material: 3, "Material::Orange", "" {
		Version: 102
		ShadingModel: "lambert"
		Properties70:  {
			P: "DiffuseColor", "Color", "", "A",1,0.502,0
		}
	}
}
Connections:  {
	C: "OO",2,0
	C: "OO",1,2
	C: "OO",3,2
}
)";

std::string Bytes(std::uint32_t value, int count) {
  std::string result;
  for (int i = 0; i < count; ++i) {
    result.push_back(static_cast<char>(value >> (8 * i) & 0xFFU));
  }
  return result;
}

std::string Block(std::uint32_t id, const std::string& contents) {
  return Bytes(id, 2) + Bytes(static_cast<std::uint32_t>(contents.size()) + 6, 4) + contents;
}

std::string Floats(const std::vector<float>& values) {
  std::string result;
  for (const float value : values) {
    result += Bytes(std::bit_cast<std::uint32_t>(value), 4);
  }
  return result;
}

std::string Make3ds() {
  std::string faces = Bytes(4, 2);
  for (const std::array<std::uint32_t, 3>& face :
       std::vector<std::array<std::uint32_t, 3>>{{0, 2, 1}, {0, 1, 3}, {1, 2, 3}, {2, 0, 3}}) {
    faces += Bytes(face[0], 2) + Bytes(face[1], 2) + Bytes(face[2], 2) + Bytes(0, 2);
  }
  const std::string name("Orange\0", 7);
  faces +=
      Block(0x4130, name + Bytes(4, 2) + Bytes(0, 2) + Bytes(1, 2) + Bytes(2, 2) + Bytes(3, 2));
  const std::string mesh =
      Block(0x4110, Bytes(4, 2) + Floats({0, 0, 0, 10, 0, 0, 0, 20, 0, 0, 0, 30})) +
      Block(0x4120, faces);
  const std::string material =
      Block(0xAFFF, Block(0xA000, name) + Block(0xA020, Block(0x0011, "\xFF\x80" + Bytes(0, 1))));
  const std::string object = Block(0x4000, std::string("Corner\0", 7) + Block(0x4100, mesh));
  // Only here are names given to what is in the scene.
  const std::string node =
      Block(0xB002, Block(0xB010, std::string("Corner\0", 7) + Bytes(0, 4) + Bytes(0xFFFF, 2)));
  return Block(0x4D4D,
               Block(0x0002, Bytes(3, 4)) + Block(0x3D3D, material + object) + Block(0xB000, node));
}

// The numbers of a glTF file: positions in meters with y up, colors, and corners.
std::string GltfNumbers() {
  std::string result = Floats({0, 0, 0, .01F, 0, 0, 0, 0, -.02F, 0, .03F, 0});
  for (const std::uint32_t corner : {0U, 2U, 1U, 0U, 1U, 3U, 1U, 2U, 3U, 2U, 0U, 3U}) {
    result += Bytes(corner, 4);
  }
  return result;
}

std::string Gltf(const std::string& buffer) {
  return R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
"nodes":[{"name":"Corner é","mesh":0}],"meshes":[{"primitives":[
{"attributes":{"POSITION":0},"indices":1,"material":0}]}],
"materials":[{"name":"Orange","pbrMetallicRoughness":{"baseColorFactor":[1,0.21586,0,1]}}],
"accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3",
"min":[0,0,-0.02],"max":[0.01,0.03,0]},
{"bufferView":1,"componentType":5125,"count":12,"type":"SCALAR"}],
"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":48},
{"buffer":0,"byteOffset":48,"byteLength":48}],"buffers":[{)" +
         buffer + R"("byteLength":96}]})";
}

std::string Glb() {
  std::string text = Gltf("");
  text.resize((text.size() + 3) / 4 * 4, ' ');
  const std::string numbers = GltfNumbers();
  return "glTF" + Bytes(2, 4) +
         Bytes(static_cast<std::uint32_t>(28 + text.size() + numbers.size()), 4) +
         Bytes(static_cast<std::uint32_t>(text.size()), 4) + "JSON" + text +
         Bytes(static_cast<std::uint32_t>(numbers.size()), 4) + std::string("BIN\0", 4) + numbers;
}

TEST_F(FormatsTest, ReadsPly) {
  const ImportedFile file = ExpectSample(Write("scan.ply", kPly));
  EXPECT_FALSE(file.millimeters_per_unit);
  EXPECT_EQ(file.scene.objects.at(0).name, "scan");
  EXPECT_EQ(file.scene.objects[0].parts.at(0).color, kOrange);
}

TEST_F(FormatsTest, ReadsOff) {
  const ImportedFile file = ExpectSample(Write("shape.off", kOff));
  EXPECT_FALSE(file.millimeters_per_unit);
  EXPECT_FALSE(file.scene.objects.at(0).parts.at(0).color);
}

TEST_F(FormatsTest, ReadsColladaWithItsUnitAndDirection) {
  for (const char up : {'Y', 'Z'}) {
    const ImportedFile file = ExpectSample(Write("model.dae", Collada(up)));
    EXPECT_EQ(file.scene.objects.at(0).name, "Corner é");
    EXPECT_EQ(file.scene.objects[0].parts.at(0).color, kOrange);
    EXPECT_EQ(file.millimeters_per_unit, 10);
    EXPECT_NEAR(file.LargestSide(), 3, 1e-6);  // As in the file.
  }
}

TEST_F(FormatsTest, ReadsFbxWithItsUnitAndDirection) {
  const ImportedFile file = ExpectSample(Write("model.fbx", kFbx));
  EXPECT_EQ(file.millimeters_per_unit, 25.4);
  EXPECT_EQ(file.scene.objects.at(0).name, "Corner é");
  EXPECT_EQ(file.scene.objects[0].parts.at(0).color, kOrange);
}

TEST_F(FormatsTest, Reads3ds) {
  const ImportedFile file = ExpectSample(Write("model.3ds", Make3ds()));
  EXPECT_FALSE(file.millimeters_per_unit);
  EXPECT_EQ(file.scene.objects.at(0).name, "Corner");
  EXPECT_EQ(file.scene.objects[0].parts.at(0).color, kOrange);
}

TEST_F(FormatsTest, ReadsGltfInOneFileOrWithItsNumbersBesideIt) {
  Write("numbers é.bin", GltfNumbers());
  for (const auto& path :
       {Write("model.glb", Glb()), Write("model.gltf", Gltf(R"("uri":"numbers%20%C3%A9.bin",)"))}) {
    const ImportedFile file = ExpectSample(path);
    EXPECT_EQ(file.scene.objects.at(0).name, "Corner é");
    EXPECT_EQ(file.scene.objects[0].parts.at(0).color, kOrange);
    EXPECT_TRUE(file.warnings.empty());
  }
}

TEST_F(FormatsTest, NodesWithTheSameMeshAreCopiesOfOneObject) {
  Write("numbers.bin", GltfNumbers());
  std::string text = Gltf(R"("uri":"numbers.bin",)");
  const std::string nodes = R"("nodes":[{"name":"Corner é","mesh":0}])";
  text.replace(text.find(R"("nodes":[0])"), 11, R"("nodes":[0,1,2,3])");
  // One is higher, one is mirrored, and one has another name.
  text.replace(text.find(nodes), nodes.size(), R"("nodes":[
{"name":"Bolt.001","mesh":0,"translation":[1,0,0],"scale":[2,2,2]},
{"name":"Bolt.002","mesh":0,"translation":[1,0.1,0],"scale":[2,2,2]},
{"name":"Bolt.003","mesh":0,"scale":[-1,1,1]},
{"name":"Nut","mesh":0}])");
  const ImportedFile file = FileOf(Import(Write("model.gltf", text)));
  ASSERT_EQ(file.scene.objects.size(), 2U);
  const Object& bolt = file.scene.objects[0];
  EXPECT_EQ(bolt.name, "Bolt.001");
  EXPECT_EQ(file.scene.objects[1].name, "Nut");
  EXPECT_EQ(file.scene.objects[1].instances.size(), 1U);
  ASSERT_EQ(bolt.instances.size(), 3U);
  const Mesh& mesh = *bolt.parts.at(0).mesh;
  EXPECT_TRUE(CheckMesh(mesh).is_solid());
  const auto place = [&](std::size_t copy, const Vec3d& in_node) {
    // In the first one, the node is moved by 1 and twice as large.
    return bolt.instances[copy].transform.TransformPoint(in_node * 2 + Vec3d{1, 0, 0});
  };
  EXPECT_LT(Length(place(0, {0.01, 0, 0}) - Vec3d{1.02, 0, 0}), 1e-6);
  EXPECT_LT(Length(place(1, {0.01, 0, 0}) - Vec3d{1.02, 0, 0.1}), 1e-6);
  EXPECT_LT(Length(place(2, {0.01, 0, 0.03}) - Vec3d{-0.01, 0, 0.03}), 1e-6);
}

TEST_F(FormatsTest, KnowsAFileWithAWrongExtension) {
  for (const std::string& contents :
       {std::string(kPly), std::string(kOff), Collada('Y'), std::string(kFbx), Make3ds(), Glb()}) {
    ExpectSample(Write("model.stl", contents));
    ExpectSample(Write("model.dat", contents));
  }
}

TEST_F(FormatsTest, SaysWhatItLeftOut) {
  std::string text = Collada('Y');
  text.replace(
      text.find("<library_visual_scenes>"), 0,
      R"(<library_lights><light id="l"><technique_common><ambient><color>1 1 1</color></ambient>
</technique_common></light></library_lights>)");
  text.replace(text.find("</visual_scene>"), 0,
               R"(<node id="k"><instance_light url="#l"/></node>)");
  const ImportedFile file = ExpectSample(Write("model.dae", text));
  ASSERT_EQ(file.warnings.size(), 1U);
  EXPECT_EQ(file.warnings[0], "Left out: lights.");
}

TEST_F(FormatsTest, AMirroredCopyIsNotInsideOut) {
  std::string text = Collada('Y');
  text.replace(text.find("<instance_geometry"), 0, "<scale>-1 1 1</scale>");
  const ImportedFile file = FileOf(Import(Write("model.dae", text)));
  ASSERT_EQ(file.scene.objects.size(), 1U);
  EXPECT_TRUE(CheckMesh(*file.scene.objects[0].parts.at(0).mesh).is_solid());
}

TEST_F(FormatsTest, DamagedFilesAreRefused) {
  Write("other.txt", "");
  const std::string glb = Glb();
  for (const auto& [name, contents] : std::vector<std::pair<std::string, std::string>>{
           {"a.ply", std::string(kPly).substr(0, 200)},
           {"a.off", "OFF\n4 4 6\n0 0 0\n1 2"},
           {"a.dae", Collada('Y').substr(0, 900)},
           {"a.fbx", std::string(kFbx).substr(0, 1000)},
           {"a.3ds", Make3ds().substr(0, 60)},
           {"a.glb", glb.substr(0, glb.size() - 50)},
           {"a.gltf", Gltf(R"("uri":"missing.bin",)")},
           {"b.gltf", Gltf(R"("uri":"../other.txt",)")},
           {"c.gltf", "{"},
           {"b.fbx", "nothing"}}) {
    const Result result = Import(Write(name, contents));
    EXPECT_TRUE(std::holds_alternative<LoadError>(result)) << name;
    if (const auto* error = std::get_if<LoadError>(&result)) {
      EXPECT_NE(error->kind, Kind::kPluginCrashed) << name;
    }
  }
}

TEST_F(FormatsTest, ACornerThatDoesNotExistIsRefused) {
  std::string text = kPly;
  text.replace(text.rfind("3 2 0 3"), 7, "3 2 0 9");
  EXPECT_NE(ErrorOf(Import(Write("bad.ply", text))), Kind::kPluginCrashed);
}

}  // namespace
}  // namespace mulciber
