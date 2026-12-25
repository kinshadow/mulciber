// Uses once each library that no code needs yet, so that a platform where it doesn't build is found
// early. Remove a test here when real code uses its library.
#include <expat.h>
#include <gtest/gtest.h>
#include <meshoptimizer.h>

#include <array>
#include <nlohmann/json.hpp>
#include <pugixml.hpp>
#include <string_view>

namespace {

TEST(LibrariesTest, ExpatParses) {
  constexpr std::string_view kXml = "<a><b/></a>";
  int elements = 0;
  const XML_Parser parser = XML_ParserCreate(nullptr);
  XML_SetUserData(parser, &elements);
  XML_SetStartElementHandler(
      parser, [](void* data, const XML_Char*, const XML_Char**) { ++*static_cast<int*>(data); });
  EXPECT_EQ(XML_Parse(parser, kXml.data(), static_cast<int>(kXml.size()), XML_TRUE), XML_STATUS_OK);
  XML_ParserFree(parser);
  EXPECT_EQ(elements, 2);
}

TEST(LibrariesTest, PugixmlParses) {
  pugi::xml_document document;
  ASSERT_TRUE(document.load_string("<a b='3'/>"));
  EXPECT_EQ(document.child("a").attribute("b").as_int(), 3);
}

TEST(LibrariesTest, JsonParsesWithoutExceptions) {
  EXPECT_EQ(nlohmann::json::parse(R"({"a": 3})", nullptr, false).value("a", 0), 3);
  EXPECT_TRUE(nlohmann::json::parse("{", nullptr, false).is_discarded());
}

TEST(LibrariesTest, MeshoptimizerSimplifies) {
  // A flat square of four triangles around a point in the middle, which isn't needed.
  constexpr std::array<float, 15> kVertices = {0, 0, 0, 2, 0, 0, 2, 2, 0, 0, 2, 0, 1, 1, 0};
  constexpr std::array<unsigned int, 12> kIndices = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4};
  std::array<unsigned int, 12> result{};
  EXPECT_EQ(meshopt_simplify(result.data(), kIndices.data(), kIndices.size(), kVertices.data(), 5,
                             3 * sizeof(float), 6, 0.01F),
            6U);
}

}  // namespace
