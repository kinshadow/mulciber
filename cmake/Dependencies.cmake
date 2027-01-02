# Third-party libraries, each fixed to a release and checked with a hash. All are linked statically.
# EXCLUDE_FROM_ALL keeps their own install rules out of our package.
include(FetchContent)

set(BUILD_SHARED_LIBS OFF)

set(MANIFOLD_TEST OFF)
set(MANIFOLD_CBIND OFF)
set(MANIFOLD_PAR OFF)
FetchContent_Declare(
  manifold
  URL https://github.com/elalish/manifold/archive/refs/tags/v4.0.0.tar.gz
  URL_HASH SHA256=9de660d74004d2fd0ee13f5c05638069130e3ca9afc4ef75d2089283788ab13e
  SYSTEM EXCLUDE_FROM_ALL)

set(MESHOPT_INSTALL OFF)
FetchContent_Declare(
  meshoptimizer
  URL https://github.com/zeux/meshoptimizer/archive/refs/tags/v1.3.tar.gz
  URL_HASH SHA256=ca4f47d451201593904b9e3067fa54b65db94bc34ab5173864950862b748a145
  SYSTEM EXCLUDE_FROM_ALL)

set(EXPAT_BUILD_TOOLS OFF)
set(EXPAT_BUILD_EXAMPLES OFF)
set(EXPAT_BUILD_TESTS OFF)
set(EXPAT_BUILD_DOCS OFF)
set(EXPAT_BUILD_PKGCONFIG OFF)
set(EXPAT_ENABLE_INSTALL OFF)
set(EXPAT_SHARED_LIBS OFF)
FetchContent_Declare(
  expat
  URL https://github.com/libexpat/libexpat/releases/download/R_2_11_0/expat-2.11.0.tar.xz
  URL_HASH SHA256=61e7614b602201c28a189dafee78f5bceaee192bbde46a930752ff09cf5542fa
  SYSTEM EXCLUDE_FROM_ALL)

set(PUGIXML_INSTALL OFF)
FetchContent_Declare(
  pugixml
  URL https://github.com/zeux/pugixml/releases/download/v1.16/pugixml-1.16.tar.gz
  URL_HASH SHA256=4cee1ca4aad395170f4c7a07824f3bdd41f28316c6e1e1090a1425b278ec0b4b
  SYSTEM EXCLUDE_FROM_ALL)

set(JSON_Install OFF)
FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  SYSTEM EXCLUDE_FROM_ALL)

# Reads numbers from text. Apple's std::from_chars can't read fractions on the macOS versions we support.
set(FASTFLOAT_INSTALL OFF)
FetchContent_Declare(
  fast_float
  URL https://github.com/fastfloat/fast_float/archive/refs/tags/v9.0.2.tar.gz
  URL_HASH SHA256=9626c2e310e0ae2f96efb971ccfa612c92fe9a3a4b13620098bf95feaf9b25a6
  SYSTEM EXCLUDE_FROM_ALL)

# Comes as one source file, without a CMakeLists.txt.
FetchContent_Declare(
  miniz
  URL https://github.com/richgel999/miniz/releases/download/3.1.2/miniz-3.1.2.zip
  URL_HASH SHA256=f0446d863f9c19926ad9483c523fdc42e42b8d4a6a431d27e09d49c79a140d9a)

# SOURCE_SUBDIR names a folder that doesn't exist, so that its CMakeLists.txt isn't used.
FetchContent_Declare(
  tinyobjloader
  URL https://github.com/tinyobjloader/tinyobjloader/archive/refs/tags/v2.0.1.tar.gz
  URL_HASH SHA256=ef3b16bf969698337a1107e2f1d16c7cf7c50d87b881ccf2721e02f1244fb116
  SOURCE_SUBDIR not-used)

# Checks the signatures of updates.
FetchContent_Declare(
  monocypher
  URL https://github.com/LoupVaillant/Monocypher/archive/refs/tags/4.0.3.tar.gz
  URL_HASH SHA256=a7cbae546fbdc489bca632c3747e1ceb8ca3d4bd39e2706a0916f28ccd280e50)

# For the formats that no plugin of ours reads itself. Only these are built, and nothing that writes.
set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF)
foreach(format 3DS COLLADA FBX GLTF OFF PLY)
  set(ASSIMP_BUILD_${format}_IMPORTER ON)
endforeach()
set(ASSIMP_NO_EXPORT ON)
set(ASSIMP_BUILD_TESTS OFF)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF)
set(ASSIMP_BUILD_USE_CCACHE OFF)
set(ASSIMP_BUILD_ZLIB ON)
set(ASSIMP_INSTALL OFF)
set(ASSIMP_INSTALL_PDB OFF)
set(ASSIMP_INJECT_DEBUG_POSTFIX OFF)
set(ASSIMP_WARNINGS_AS_ERRORS OFF)
FetchContent_Declare(
  assimp
  URL https://github.com/assimp/assimp/archive/refs/tags/v6.0.6.tar.gz
  URL_HASH SHA256=5f7ed412b76575621df0525a762b31da5874afff352b3a890c6308db4ac7204c
  SYSTEM EXCLUDE_FROM_ALL)

FetchContent_MakeAvailable(manifold meshoptimizer expat pugixml nlohmann_json fast_float miniz
                           tinyobjloader monocypher assimp)
# Plugins are shared libraries.
set_target_properties(assimp manifold meshoptimizer pugixml-static PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(APPLE)
  # The zlib in Assimp takes macOS for the one before it, and replaces fdopen, which breaks the
  # system's own header. It leaves it alone if it is defined.
  target_compile_definitions(zlibstatic PRIVATE fdopen=fdopen)
endif()

add_library(monocypher STATIC ${monocypher_SOURCE_DIR}/src/monocypher.c
                              ${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c)
target_include_directories(monocypher SYSTEM PUBLIC ${monocypher_SOURCE_DIR}/src
                                                    ${monocypher_SOURCE_DIR}/src/optional)

add_library(tinyobjloader STATIC ${tinyobjloader_SOURCE_DIR}/tiny_obj_loader.cc)
target_include_directories(tinyobjloader SYSTEM PUBLIC ${tinyobjloader_SOURCE_DIR})
# It becomes part of a plugin, which is a shared library. As C++20, it has constexpr functions that
# aren't valid, and some compilers complain.
set_target_properties(tinyobjloader PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17)

add_library(miniz STATIC ${miniz_SOURCE_DIR}/miniz.c)
target_include_directories(miniz SYSTEM PUBLIC ${miniz_SOURCE_DIR})
# We read and write through streams, which open files with non-English names on Windows too.
target_compile_definitions(miniz PUBLIC MINIZ_NO_STDIO)
