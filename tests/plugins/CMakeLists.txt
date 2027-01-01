add_mulciber_plugin(bad "${CMAKE_CURRENT_BINARY_DIR}/installed" bad_plugin.c)
set_target_properties(bad_plugin PROPERTIES C_STANDARD 99)

add_executable(mulciber_plugin_tests export_test.cc formats_test.cc import_test.cc obj_test.cc
                                      plugin_package_test.cc python_test.cc slicer_file_test.cc svg_test.cc
                                      tool_test.cc)
target_include_directories(mulciber_plugin_tests PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(mulciber_plugin_tests PRIVATE mulciber_plugins mulciber_platform mulciber_sdk
                                                    GTest::gtest)
target_compile_definitions(
  mulciber_plugin_tests
  PRIVATE WORKER_PATH="$<TARGET_FILE:mulciber_worker>"
          PLUGIN_DIR="$<TARGET_FILE_DIR:stl_plugin>/.."
          BAD_PLUGIN_DIR="$<TARGET_FILE_DIR:bad_plugin>"
          EXAMPLE_DIR="${PROJECT_SOURCE_DIR}/sdk/examples"
          PYTHON_DIR="${MULCIBER_PYTHON_DIR}"
          HAS_PYTHON_SOLIDS=$<TARGET_EXISTS:mulciber_python_solid>
          PYTHON_PLUGIN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/python")
set_project_warnings(mulciber_plugin_tests)
add_dependencies(mulciber_plugin_tests mulciber_worker assimp_plugin gltf_plugin obj_plugin
                 ply_plugin stl_plugin svg_plugin bad_plugin mulciber_python)
# One test for ctest. On Windows, Qt's libraries may not be on the path while building, so the
# program can't be asked for its tests then.
add_test(NAME plugins COMMAND mulciber_plugin_tests)
set_tests_properties(plugins PROPERTIES TIMEOUT 120)
