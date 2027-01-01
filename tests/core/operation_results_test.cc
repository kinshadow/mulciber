// Reference results of each mesh operation (MO5, MO6). When shared code changes, these say exactly
// which results moved. The numbers are in tests/data/operation_results.txt.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

struct Sample {
  std::string name;
  MeshPtr mesh;
};

Shape Ball(float x) {
  const MeshPtr mesh = MakeSphere(10, 24, 12);
  Shape result;
  result.vertices.assign(mesh->vertices().begin(), mesh->vertices().end());
  result.triangles.assign(mesh->triangles().begin(), mesh->triangles().end());
  for (Vec3f& vertex : result.vertices) {
    // Not straight along x, so that no edges of two balls meet by chance.
    vertex.x += x;
    vertex.y += x * 0.053F;
    vertex.z += x * 0.087F;
  }
  return result;
}

// Each operation finds something to do in at least two of them.
std::vector<Sample> Samples() {
  std::vector<Sample> result;
  const auto add = [&result](const char* name, const Shape& shape) {
    result.push_back({name, shape.ToMesh()});
  };
  const Shape box = BoxShape({0, 0, 0}, {10, 20, 30});
  const Shape ball = Ball(0);
  add("good_ball", ball);
  add("box_taken_apart", TakenApart(box));
  // Its triangles have gaps between them that are smaller than the usual distance for stitching.
  Shape shaken = TakenApart(ball);
  for (std::size_t i = 0; i < shaken.vertices.size(); ++i) {
    shaken.vertices[i].z += static_cast<float>(i % 3) * 0.002F;
  }
  add("ball_with_gaps", shaken);
  Shape holes = ball;
  holes.triangles.erase(holes.triangles.begin() + 200, holes.triangles.begin() + 206);
  holes.triangles.erase(holes.triangles.begin() + 60, holes.triangles.begin() + 63);
  add("ball_with_holes", holes);
  Shape open_box = box;
  open_box.triangles.resize(open_box.triangles.size() - 2);
  add("open_box", open_box);
  Shape turned = ball;
  for (std::size_t i = 0; i < turned.triangles.size(); i += 7) {
    std::swap(turned.triangles[i][1], turned.triangles[i][2]);
  }
  add("ball_facing_both_ways", turned);
  Shape inside_out = box;
  inside_out.TurnOver();
  add("box_inside_out", inside_out);
  Shape doubled = box;
  doubled.triangles.push_back(box.triangles[3]);
  doubled.triangles.push_back(box.triangles[8]);
  doubled.triangles.push_back({1, 1, 2});
  add("box_with_doubles", doubled);
  // Two boxes that share the numbers of one edge.
  Shape touching = box;
  touching.Add(BoxShape({10, 20, 0}, {20, 40, 30}));
  std::map<std::array<float, 3>, std::uint32_t> numbers;
  for (Triangle& triangle : touching.triangles) {
    for (std::uint32_t& corner : triangle) {
      const Vec3f& p = touching.vertices[corner];
      corner = numbers.try_emplace({p.x, p.y, p.z}, corner).first->second;
    }
  }
  add("boxes_sharing_an_edge", touching);
  Shape fin = box;
  fin.vertices.push_back({5, -10, 15});
  fin.triangles.push_back({0, 1, 8});
  add("box_with_a_fin", fin);
  Shape specks = ball;
  specks.Add(BoxShape({40, 0, 0}, {40.1F, 0.1F, 0.00001F}));
  specks.Add(BoxShape({50, 0, 0}, {50.1F, 0.1F, 0.00001F}));
  add("ball_with_specks", specks);
  Shape crumbs = box;
  crumbs.Add(BoxShape({40, 0, 0}, {40.1F, 0.1F, 0.00001F}));
  crumbs.triangles.push_back({2, 2, 5});
  crumbs.triangles.push_back({4, 7, 4});
  add("box_with_crumbs", crumbs);
  Shape crossing_balls = ball;
  crossing_balls.Add(Ball(7));
  crossing_balls.Add(Ball(14));
  add("crossing_balls", crossing_balls);
  Shape crossing_boxes = box;
  crossing_boxes.Add(BoxShape({5, 5, 5}, {25, 15, 15}));
  add("crossing_boxes", crossing_boxes);
  return result;
}

struct Numbers {
  std::size_t fixed = 0;
  std::size_t vertices = 0;
  std::size_t triangles = 0;
  std::size_t holes = 0;
  double volume = 0;
  double area = 0;
  double largest_move = 0;
};

std::string InWords(const Numbers& n) {
  std::ostringstream text;
  text.precision(7);
  text << n.fixed << ' ' << n.vertices << ' ' << n.triangles << ' ' << n.holes << ' ' << n.volume
       << ' ' << n.area << ' ' << n.largest_move;
  return text.str();
}

double AreaOf(const Mesh& mesh) {
  double area = 0;
  for (const Triangle& t : mesh.triangles()) {
    const Vec3d corner = ToDouble(mesh.vertices()[t[0]]);
    area += Length(Cross(ToDouble(mesh.vertices()[t[1]]) - corner,
                         ToDouble(mesh.vertices()[t[2]]) - corner)) /
            2;
  }
  return area;
}

// Processors round differently, but not by more than this.
bool AreClose(double a, double b) { return std::abs(a - b) <= 1e-4 * std::abs(b) + 1e-6; }

bool AreSame(const Numbers& a, const Numbers& b) {
  return a.fixed == b.fixed && a.vertices == b.vertices && a.triangles == b.triangles &&
         a.holes == b.holes && AreClose(a.volume, b.volume) && AreClose(a.area, b.area) &&
         AreClose(a.largest_move, b.largest_move);
}

// Whether triangles can be left out depends on the last digits where a surface is made anew, so
// their count differs between computers.
bool AreAlike(const Numbers& a, const Numbers& b) {
  constexpr double kShare = 0.01;
  return a.fixed == b.fixed && a.holes == b.holes &&
         std::abs(a.volume - b.volume) <= kShare * std::abs(b.volume) &&
         std::abs(a.area - b.area) <= kShare * b.area;
}

// By operation, version and sample.
std::map<std::string, Numbers> ReadReferences() {
  std::map<std::string, Numbers> result;
  std::ifstream file(TEST_DATA_DIR "/operation_results.txt");
  std::string line;
  while (std::getline(file, line)) {
    if (line.empty() || line.starts_with('#')) {
      continue;
    }
    std::istringstream words(line);
    std::string operation;
    std::string version;
    std::string sample;
    Numbers n;
    words >> operation >> version >> sample >> n.fixed >> n.vertices >> n.triangles >> n.holes >>
        n.volume >> n.area >> n.largest_move;
    EXPECT_FALSE(words.fail()) << line;
    result[operation + ' ' + version + ' ' + sample] = n;
  }
  return result;
}

class PlainContext : public OperationContext {
 public:
  using OperationContext::OperationContext;
  bool is_canceled() const override { return false; }
  void ReportProgress(double /*fraction*/) override {}
  void ReportArea(std::span<const std::uint32_t> /*triangles*/) override {}
  void SetLibraryWork(const LibraryWork* /*work*/) override {}
};

class OperationResultsTest : public testing::TestWithParam<const MeshOperation*> {};

TEST_P(OperationResultsTest, AreTheSameAsBefore) {
  const std::map<std::string, Numbers> references = ReadReferences();
  const OperationInfo& info = GetParam()->info();
  const bool is_made_anew = SettingsFor(*GetParam()).contains("precision");
  int useful = 0;
  std::string moved;
  for (const auto& [name, mesh] : Samples()) {
    MemoryBudget memory;
    PlainContext context(memory);
    const auto run =
        GetParam()->Run(*mesh, SelectionFor(*GetParam(), *mesh), SettingsFor(*GetParam()), context);
    const auto* result = std::get_if<OperationResult>(&run);
    if (result == nullptr) {
      // It may refuse a sample if it says where. Then all numbers are 0.
      ASSERT_FALSE(std::get<OperationError>(run).where.empty()) << name;
    }
    const Mesh& after = result != nullptr && result->mesh ? *result->mesh : *mesh;
    const Numbers now = result == nullptr ? Numbers()
                                          : Numbers{.fixed = result->fixed,
                                                    .vertices = after.vertices().size(),
                                                    .triangles = after.triangles().size(),
                                                    .holes = CheckMesh(after).holes.size(),
                                                    .volume = VolumeOf(after),
                                                    .area = AreaOf(after),
                                                    .largest_move = result->largest_move_mm};
    useful += now.fixed > 0 ? 1 : 0;
    const std::string key = std::string(info.id) + ' ' + std::to_string(info.version) + ' ' + name;
    const auto reference = references.find(key);
    if (reference == references.end()) {
      moved += key + ' ' + InWords(now) + "    (new)\n";
    } else if (!(is_made_anew ? AreAlike : AreSame)(now, reference->second)) {
      moved += key + ' ' + InWords(now) + "    (was " + InWords(reference->second) + ")\n";
    }
  }
  EXPECT_GE(useful, 2) << "the samples hardly test this operation";
  EXPECT_TRUE(moved.empty()) << "If this was on purpose, raise the version of the operation, and "
                                "put these into tests/data/operation_results.txt:\n"
                             << moved;
}

INSTANTIATE_TEST_SUITE_P(AllOperations, OperationResultsTest,
                         testing::ValuesIn(AllOperations().begin(), AllOperations().end()),
                         [](const auto& tested) { return std::string(tested.param->info().id); });

}  // namespace
}  // namespace mulciber
