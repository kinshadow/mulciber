# The license texts of everything that is in the package. They are installed as files, and also shown
# by the app. The names of the files are the names that the user sees.
set(MULCIBER_LICENSE_DIR ${PROJECT_BINARY_DIR}/licenses)
set(MULCIBER_LICENSE_FILES)

function(add_license name file)
  configure_file("${file}" "${MULCIBER_LICENSE_DIR}/${name}.txt" COPYONLY)
  list(APPEND MULCIBER_LICENSE_FILES "${MULCIBER_LICENSE_DIR}/${name}.txt")
  set(MULCIBER_LICENSE_FILES ${MULCIBER_LICENSE_FILES} PARENT_SCOPE)
endfunction()

add_license(Mulciber ${PROJECT_SOURCE_DIR}/LICENSE)
add_license(Qt ${PROJECT_SOURCE_DIR}/packaging/licenses/Qt.txt)
add_license("Parts of Qt" "${PROJECT_SOURCE_DIR}/packaging/licenses/Parts of Qt.txt")
add_license(LGPL-3.0 ${PROJECT_SOURCE_DIR}/packaging/licenses/LGPL-3.0.txt)
add_license(GPL-3.0 ${PROJECT_SOURCE_DIR}/packaging/licenses/GPL-3.0.txt)
add_license(Expat ${expat_SOURCE_DIR}/COPYING)
add_license(fast_float ${fast_float_SOURCE_DIR}/LICENSE-MIT)
add_license(Manifold ${manifold_SOURCE_DIR}/LICENSE)
add_license(meshoptimizer ${meshoptimizer_SOURCE_DIR}/LICENSE.md)
add_license(miniz ${miniz_SOURCE_DIR}/LICENSE)
add_license("JSON for Modern C++" ${nlohmann_json_SOURCE_DIR}/LICENSE.MIT)
add_license(pugixml ${pugixml_SOURCE_DIR}/LICENSE.md)
add_license(tinyobjloader ${tinyobjloader_SOURCE_DIR}/LICENSE)
