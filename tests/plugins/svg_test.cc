#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "plugins/import_fixture.h"

namespace mulciber {
namespace {

constexpr double kThickness = 3;

double Volume(const Mesh& mesh) {
  double sum = 0;
  for (const Triangle& triangle : mesh.triangles()) {
    const Vec3f& a = mesh.vertices()[triangle[0]];
    const Vec3f& b = mesh.vertices()[triangle[1]];
    const Vec3f& c = mesh.vertices()[triangle[2]];
    sum += double{a.x} * (double{b.y} * c.z - double{b.z} * c.y) +
           double{a.y} * (double{b.z} * c.x - double{b.x} * c.z) +
           double{a.z} * (double{b.x} * c.y - double{b.y} * c.x);
  }
  return sum / 6;
}

double Area(const Part& part) { return Volume(*part.mesh) / kThickness; }

class SvgTest : public ImportTest {
 protected:
  // A page of 100 by 100 mm, with a millimeter as the unit.
  ImportedFile Draw(std::string_view shapes) {
    return FileOf(Import(Write("drawing.svg", Page(shapes))));
  }

  static std::string Page(std::string_view shapes) {
    return R"(<svg xmlns="http://www.w3.org/2000/svg" width="100mm" height="100mm")"
           R"( viewBox="0 0 100 100">)" +
           std::string(shapes) + "</svg>";
  }

  std::vector<Part> PartsOf(std::string_view shapes) {
    const ImportedFile file = Draw(shapes);
    if (file.scene.objects.size() != 1) {
      ADD_FAILURE() << file.scene.objects.size() << " objects";
      return {};
    }
    for (const Part& part : file.scene.objects[0].parts) {
      EXPECT_TRUE(CheckMesh(*part.mesh).is_solid()) << shapes;
    }
    return file.scene.objects[0].parts;
  }

  // Of a drawing with one color.
  double AreaOf(std::string_view shapes) {
    const std::vector<Part> parts = PartsOf(shapes);
    EXPECT_EQ(parts.size(), 1U) << shapes;
    return parts.empty() ? 0 : Area(parts[0]);
  }

  double AreaOfPath(std::string_view path) {
    return AreaOf("<path d=\"" + std::string(path) + "\"/>");
  }
};

TEST_F(SvgTest, HasTheSizeAndPlaceThatTheFileSays) {
  const ImportedFile file = Draw(R"(<rect x="10" y="20" width="30" height="5"/>)");
  EXPECT_EQ(file.millimeters_per_unit, 1);
  const Bounds bounds = file.scene.objects.at(0).parts.at(0).mesh->bounds();
  EXPECT_NEAR(bounds.minimum.x, 10, 1e-4);
  EXPECT_NEAR(bounds.maximum.x, 40, 1e-4);
  EXPECT_NEAR(bounds.minimum.y, 75, 1e-4);  // Up is up.
  EXPECT_NEAR(bounds.maximum.y, 80, 1e-4);
  EXPECT_NEAR(bounds.minimum.z, 0, 1e-6);
  EXPECT_NEAR(bounds.maximum.z, kThickness, 1e-6);
}

TEST_F(SvgTest, WithoutAUnitPixelsAreAsLargeAsOnAScreen) {
  const ImportedFile file = FileOf(
      Import(Write("a.svg", R"(<svg viewBox="0 0 96 96"><rect width="96" height="48"/></svg>)")));
  EXPECT_FALSE(file.millimeters_per_unit);
  EXPECT_NEAR(file.LargestSide(), 25.4, 1e-3);
}

TEST_F(SvgTest, ReadsEveryShape) {
  constexpr double kPi = std::numbers::pi;
  EXPECT_NEAR(AreaOf(R"(<circle cx="50" cy="50" r="10"/>)"), kPi * 100, 0.5);
  EXPECT_NEAR(AreaOf(R"(<ellipse cx="50" cy="50" rx="10" ry="5"/>)"), kPi * 50, 0.5);
  EXPECT_NEAR(AreaOf(R"(<rect width="20" height="10" rx="2"/>)"), 200 - (4 - kPi) * 4, 0.1);
  EXPECT_NEAR(AreaOf(R"(<polygon points="0,0 10,0 10,10"/>)"), 50, 0.01);
  EXPECT_NEAR(AreaOf(R"(<polyline points="0 0 10 0 10 10"/>)"), 50, 0.01);
  EXPECT_NEAR(AreaOf(R"(<line x1="5" y1="5" x2="25" y2="5" stroke="red" stroke-width="2"/>)"), 40,
              0.01);
}

TEST_F(SvgTest, ReadsEveryCommandOfAPath) {
  constexpr double kPi = std::numbers::pi;
  EXPECT_NEAR(AreaOfPath("M10 10H30V20H10Z"), 200, 0.01);
  EXPECT_NEAR(AreaOfPath("m10,10 20,0 0,10-20,0z"), 200, 0.01);
  EXPECT_NEAR(AreaOfPath("M.5.5h10v1e1h-10z"), 100, 0.01);
  // A square after a closed one starts where that did.
  EXPECT_NEAR(AreaOfPath("M20 20h10v10h-10z l-10 0 0 -10 10 0z"), 200, 0.01);
  EXPECT_NEAR(AreaOfPath("M10 50A10 10 0 0 1 30 50Z"), kPi * 50, 0.3);
  EXPECT_NEAR(AreaOfPath("M10 50a10 10 0 0120 0z"), kPi * 50, 0.3);
  EXPECT_NEAR(AreaOfPath("M20 40A10 10 0 1 0 30 50L20 50Z"), kPi * 75, 0.5);
  // Too small, so it grows until it fits.
  EXPECT_NEAR(AreaOfPath("M10 50A1 1 0 0 1 30 50Z"), kPi * 50, 0.3);
  // Two thirds of the box around a parabola.
  EXPECT_NEAR(AreaOfPath("M0 50Q10 30 20 50Z"), 20 * 10 * 2 / 3.0, 0.2);
  EXPECT_NEAR(AreaOfPath("M0 50C6.6666667 36.6666667 13.3333333 36.6666667 20 50Z"),
              20 * 10 * 2 / 3.0, 0.2);
  // A wave: as much above as below.
  EXPECT_NEAR(AreaOfPath("M0 50Q10 30 20 50T40 50Z"), 2 * 20 * 10 * 2 / 3.0, 0.4);
  EXPECT_NEAR(AreaOfPath("M0 50C0 40 20 40 20 50S40 60 40 50Z"), 2 * 120, 0.4);
}

TEST_F(SvgTest, ReadsPathsUpToAMistake) {
  const ImportedFile file = Draw(R"(<path d="M0 0H10V10H0Z M20 20 L oops"/>)");
  EXPECT_NEAR(Area(file.scene.objects.at(0).parts.at(0)), 100, 0.01);
  ASSERT_EQ(file.warnings.size(), 1U);
}

TEST_F(SvgTest, HolesFollowTheRuleOfTheShape) {
  const std::string path = R"(d="M0 0H30V30H0Z M10 10H20V20H10Z"/>)";
  EXPECT_NEAR(AreaOf("<path " + path), 900, 0.01);
  EXPECT_NEAR(AreaOf("<path fill-rule=\"evenodd\" " + path), 800, 0.01);
  EXPECT_NEAR(AreaOfPath("M0 0H30V30H0Z M10 10V20H20V10Z"), 800, 0.01);
}

TEST_F(SvgTest, LinesHaveWidthCapsAndCorners) {
  constexpr double kPi = std::numbers::pi;
  const auto area = [&](std::string_view path, std::string_view style) {
    return AreaOf("<path fill=\"none\" stroke=\"#000\" stroke-width=\"4\" " + std::string(style) +
                  " d=\"" + std::string(path) + "\"/>");
  };
  EXPECT_NEAR(area("M10 10H30", ""), 80, 0.01);
  EXPECT_NEAR(area("M10 10H30", R"(stroke-linecap="square")"), 96, 0.01);
  EXPECT_NEAR(area("M10 10H30", R"(stroke-linecap="round")"), 80 + 4 * kPi, 0.1);
  EXPECT_NEAR(area("M10 10h0", R"(stroke-linecap="round")"), 4 * kPi, 0.1);
  // An L: the corner is whole, cut off, or round.
  EXPECT_NEAR(area("M10 10H30V30", ""), 160, 0.01);
  EXPECT_NEAR(area("M10 30H30V10", R"(stroke-linejoin="bevel")"), 158, 0.01);
  EXPECT_NEAR(area("M10 10H30V30", R"(stroke-linejoin="round")"), 156 + kPi, 0.05);
  // So sharp that it is cut off.
  EXPECT_LT(area("M10 10H40L10 11", ""), area("M10 10H40L10 11", R"(stroke-miterlimit="99")"));
  // Around a square, outside and inside.
  EXPECT_NEAR(area("M10 10H30V30H10Z", ""), 24 * 24 - 16 * 16, 0.01);
  EXPECT_NEAR(area("M10 10H50", R"(stroke-dasharray="5")"), 80, 0.01);
  EXPECT_NEAR(area("M10 10H50", R"(stroke-dasharray="10 5" stroke-dashoffset="5")"), 4 * 25, 0.01);
}

TEST_F(SvgTest, EveryColorIsAPartAndCoversWhatIsBelow) {
  const std::vector<Part> parts = PartsOf(
      R"svg(<rect width="50" height="50" fill="white"/>
            <rect x="10" y="10" width="20" height="20" style="fill:rgb(255, 0, 0)"/>
            <rect x="15" y="15" width="10" height="10" fill="#FFF"/>)svg");
  ASSERT_EQ(parts.size(), 2U);
  EXPECT_EQ(parts[0].name, "#FFFFFF");
  EXPECT_NEAR(Area(parts[0]), 2500 - 400 + 100, 0.01);
  EXPECT_EQ(parts[1].name, "#FF0000");
  EXPECT_NEAR(Area(parts[1]), 300, 0.01);
}

TEST_F(SvgTest, StylesComeFromEverywhere) {
  const std::vector<Part> parts = PartsOf(
      R"svg(<style>/* x */ @media print { rect { fill: none } }
              .a, .b { fill: #0f0; } g .c { fill: blue } #d { fill: red } rect { fill: gray }</style>
            <rect class="x a" width="1" height="1"/>
            <g fill="yellow"><rect class="c" x="10" width="2" height="1"/>
            <circle cx="50" cy="50" r="1"/></g>
            <rect class="a" id="d" x="20" width="3" height="1"/>
            <rect class="a" id="d" x="30" width="4" height="1" style="fill: black"/>)svg");
  std::vector<std::string> names;
  names.reserve(parts.size());
  for (const Part& part : parts) {
    names.push_back(part.name);
  }
  EXPECT_EQ(names,
            (std::vector<std::string>{"#00FF00", "#0000FF", "#FFFF00", "#FF0000", "#000000"}));
}

TEST_F(SvgTest, HiddenShapesAreLeftOut) {
  EXPECT_NEAR(AreaOf(R"svg(<rect width="10" height="10"/>
                           <rect x="20" width="10" height="10" display="none"/>
                           <g opacity="0"><rect x="20" width="10" height="10"/></g>
                           <g visibility="hidden"><rect x="20" width="10" height="10"/>
                           <rect x="40" width="10" height="10" visibility="visible"/></g>
                           <rect x="20" width="10" height="10" fill="none"/>
                           <defs><rect x="60" width="10" height="10"/></defs>)svg"),
              200, 0.01);
}

TEST_F(SvgTest, TransformsAndCopiesPlaceShapes) {
  const ImportedFile file = Draw(
      R"svg(<defs><symbol id="s" viewBox="0 0 2 2"><rect id="r" width="2" height="1"/></symbol></defs>
            <g transform="translate(10,20) scale(2)"><rect width="5" height="5"/></g>
            <use href="#r" x="5" y="-30" transform="rotate(90)"/>
            <use xlink:href="#s" x="60" y="60" width="20" height="20"/>)svg");
  const Part& part = file.scene.objects.at(0).parts.at(0);
  EXPECT_NEAR(Area(part), 100 + 2 + 200, 0.01);
  EXPECT_NEAR(part.mesh->bounds().maximum.x, 80, 1e-3);
  EXPECT_NEAR(part.mesh->bounds().minimum.y, 30, 1e-3);
  EXPECT_NEAR(part.mesh->bounds().maximum.y, 95, 1e-3);
}

TEST_F(SvgTest, ClipPathsCutShapes) {
  EXPECT_NEAR(AreaOf(R"svg(<clipPath id="c"><rect width="10" height="10"/>
                           <rect x="20" width="10" height="10"/></clipPath>
                           <g clip-path="url(#c)"><rect x="5" y="5" width="50" height="50"/></g>)svg"),
              25 + 50, 0.01);
}

TEST_F(SvgTest, SaysWhatIsLeftOut) {
  const ImportedFile file = Draw(R"svg(<text>Hi</text><text>Ho</text><image/>
      <linearGradient id="g"><stop stop-color="red"/></linearGradient>
      <rect width="10" height="10" fill="url(#g)"/>)svg");
  ASSERT_EQ(file.warnings.size(), 1U);
  EXPECT_NE(file.warnings[0].find("text, pictures, gradients"), std::string::npos);

  const Result only_text = Import(Write("text.svg", Page("<text>Hi</text>")));
  EXPECT_EQ(ErrorOf(only_text), Kind::kImportFailed);
  EXPECT_EQ(ErrorOf(Import(Write("none.svg", Page("")))), Kind::kNothingToShow);
}

TEST_F(SvgTest, FaintShapesAreLeftOutUnlessThereIsNothingElse) {
  const std::string shadow =
      R"(<g opacity=".8"><rect x="50" width="10" height="10" fill-opacity="50%"/></g>)";
  EXPECT_NEAR(AreaOf(shadow), 100, 0.01);
  EXPECT_NEAR(AreaOf(shadow + R"(<rect width="5" height="5"/>)"), 25, 0.01);
}

TEST_F(SvgTest, SurvivesBadFiles) {
  for (const std::string& text :
       {std::string("<svg"), std::string("<html/>"), std::string(),
        Page(R"svg(<g id="a"><use href="#a"/></g>)svg"),
        Page(R"svg(<clipPath id="c" clip-path="url(#c)"><rect width="9" height="9"/></clipPath>
                   <rect clip-path="url(#c)" width="9" height="9"/>)svg"),
        Page(R"svg(<rect width="1e300" height="1e300"/><path d="M0 0L1e999 5"/>)svg"),
        Page(R"svg(<rect width="9" height="9" transform="scale(0)"/>)svg"),
        Page(R"svg(<path d="M0 0L5 5L0 0Z M1 1Z"/>)svg")}) {
    EXPECT_NE(ErrorOf(Import(Write("bad.svg", text))), Kind::kPluginCrashed) << text;
  }
}

}  // namespace
}  // namespace mulciber
