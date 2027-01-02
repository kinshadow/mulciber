find_package(Qt6 6.8 REQUIRED COMPONENTS QuickTest Test)

# Uses an installed GoogleTest if there is one, otherwise downloads the pinned release.
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926
  FIND_PACKAGE_ARGS NAMES GTest)
set(INSTALL_GTEST OFF)
FetchContent_MakeAvailable(googletest)
include(GoogleTest)

add_executable(
  mulciber_core_tests
  core/arrange_test.cc
  core/boolean_test.cc
  core/bridge_test.cc
  core/camera_test.cc
  core/colored_surface_test.cc
  core/smooth_normals_test.cc
  core/balance_test.cc
  core/copies_test.cc
  core/fit_test.cc
  core/cavity_test.cc
  core/hollow_test.cc
  core/flat_outline_test.cc core/text_shape_test.cc
  core/thicken_test.cc
  core/work_plane_test.cc
  core/combine_test.cc
  core/document_test.cc
  core/ground_test.cc
  core/handles_test.cc
  core/input_map_test.cc
  core/join_test.cc
  core/libraries_test.cc
  core/crossings_test.cc
  core/mesh_check_test.cc
  core/measure_test.cc
  core/mesh_edges_test.cc
  core/mesh_features_test.cc
  core/place_test.cc
  core/push_test.cc
  core/move_face_test.cc
  core/screw_hole_test.cc
  core/screw_thread_test.cc
  core/snap_levels_test.cc
  core/surface_fit_test.cc
  core/mesh_test.cc
  core/nearest_test.cc
  core/organize_test.cc
  core/offset_surface_test.cc
  core/round_edges_test.cc
  core/overhang_test.cc
  core/thin_walls_test.cc
  core/operation_results_test.cc
  core/paint_layer_test.cc
  core/paint_tree_test.cc
  core/part_edit_test.cc
  core/plates_test.cc
  core/package_test.cc
  core/picture_test.cc
  core/pieces_test.cc
  core/scrolling_test.cc
  core/extrude_down_test.cc
  core/coloring_test.cc
  core/face_selection_test.cc
  core/mesh_elements_test.cc
  core/element_box_test.cc
  core/element_brush_test.cc
  core/mesh_edit_test.cc
  core/mesh_extract_test.cc
  core/mesh_change_test.cc
  core/saved_selection_test.cc
    core/pull_mesh_test.cc
    core/shape_mesh_test.cc
  core/shell_facts_test.cc
  core/mesh_faults_test.cc
  core/curved_filling_test.cc
  core/self_crossings_test.cc
  core/wrap_test.cc
  core/level_surface_test.cc
  core/simplify_objects_test.cc
  core/simplify_test.cc
  core/smooth_objects_test.cc
  core/thicken_objects_test.cc
  core/offset_objects_test.cc
  core/edge_rounding_test.cc
  core/thread_place_test.cc
  core/dimensions_test.cc
  core/smooth_test.cc
  core/command_line_test.cc
  core/slicer_test.cc
  core/update_install_test.cc
  core/view_colors_test.cc
  core/view_cube_test.cc
  core/plane_section_test.cc
  core/plate_lines_test.cc
  core/primitives_test.cc
  core/profile_test.cc
  core/project_reader_test.cc
  core/repair_objects_test.cc
  core/repair_change_test.cc
  core/repair_comparison_test.cc
  core/repair_script_test.cc
  core/repair_test.cc
  core/project_updater_test.cc
  core/paint_brush_test.cc core/project_writer_test.cc
  update/manifest_test.cc)
target_link_libraries(
  mulciber_core_tests
  PRIVATE mulciber_document
          mulciber_input
          mulciber_io
          mulciber_platform
          mulciber_profile
          mulciber_update
          mulciber_view
          meshoptimizer
          miniz
          pugixml
          GTest::gtest_main nlohmann_json::nlohmann_json)
target_compile_definitions(mulciber_core_tests
                           PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
                                   SAMPLES_DIR="${PROJECT_SOURCE_DIR}/samples")
set_project_warnings(mulciber_core_tests)
calculate_alike(mulciber_core_tests)
gtest_discover_tests(mulciber_core_tests)

# ProfileTest compares what is written with this file, so what is written fits the schema too.
find_program(XMLLINT xmllint)
if(XMLLINT)
  add_test(NAME profile_schema
           COMMAND ${XMLLINT} --noout --nonet --schema ${PROJECT_SOURCE_DIR}/docs/profile.xsd
                   ${CMAKE_CURRENT_SOURCE_DIR}/data/profile_v1.xml)
endif()

add_subdirectory(plugins)

add_executable(mulciber_log_tests ui/app_log_test.cc)
target_link_libraries(mulciber_log_tests PRIVATE mulciber_ui Qt6::Test GTest::gtest_main)
set_project_warnings(mulciber_log_tests)
add_test(NAME log COMMAND mulciber_log_tests)

# With a server of its own on this computer.
add_executable(mulciber_update_tests update/update_fetcher_test.cc)
target_link_libraries(mulciber_update_tests PRIVATE mulciber_update Qt6::Test GTest::gtest)
target_compile_definitions(mulciber_update_tests
                           PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_project_warnings(mulciber_update_tests)
add_test(NAME update COMMAND mulciber_update_tests)
set_tests_properties(update PROPERTIES TIMEOUT 120)

find_package(Python3 3.10 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME sign_update COMMAND Python3::Interpreter
                                    ${CMAKE_CURRENT_SOURCE_DIR}/update/sign_update_test.py)
  add_test(NAME network_use COMMAND Python3::Interpreter
                                    ${CMAKE_CURRENT_SOURCE_DIR}/update/network_use_test.py)
  add_test(NAME array_iterators COMMAND Python3::Interpreter
                                        ${CMAKE_CURRENT_SOURCE_DIR}/array_iterator_test.py)
  add_test(NAME tooltips COMMAND Python3::Interpreter
                                 ${CMAKE_CURRENT_SOURCE_DIR}/tooltips_test.py)
  add_test(NAME mesh_op_independence
           COMMAND Python3::Interpreter
                   ${CMAKE_CURRENT_SOURCE_DIR}/mesh_ops/independence_test.py)
  add_test(NAME cli COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/cli/cli_test.py
                            $<TARGET_FILE:mulciber_cli>)
  set_tests_properties(cli PROPERTIES TIMEOUT 120)
endif()

# Starts itself again, and ends that process.
add_executable(mulciber_recovery_tests ui/recovery_test.cc)
target_link_libraries(mulciber_recovery_tests PRIVATE mulciber_ui Qt6::Test GTest::gtest)
target_compile_definitions(mulciber_recovery_tests
                           PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_project_warnings(mulciber_recovery_tests)
add_test(NAME recovery COMMAND mulciber_recovery_tests)
set_tests_properties(recovery PROPERTIES TIMEOUT 120)

add_executable(mulciber_running_tests ui/running_app_test.cc)
target_link_libraries(mulciber_running_tests PRIVATE mulciber_ui Qt6::Test GTest::gtest)
set_project_warnings(mulciber_running_tests)
add_test(NAME running_app COMMAND mulciber_running_tests)
set_tests_properties(running_app PROPERTIES TIMEOUT 120)

# Runs every tests/qml/tst_*.qml in a real window.
qt_add_executable(mulciber_ui_tests ui_test_main.cc)
# Stands for a slicer.
add_executable(mulciber_argument_writer ui/argument_writer.cc)
if(MINGW)
  target_link_options(mulciber_argument_writer PRIVATE -municode)
endif()
set_target_properties(mulciber_argument_writer PROPERTIES AUTOMOC OFF)
set_project_warnings(mulciber_argument_writer)
target_link_libraries(mulciber_ui_tests PRIVATE mulciber_ui mulciber_uiplugin Qt6::QuickControls2
                                                Qt6::QuickTest)
target_include_directories(mulciber_ui_tests PRIVATE ${PROJECT_SOURCE_DIR}/sdk)
target_compile_definitions(mulciber_ui_tests
                           PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml"
                                   TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
                                   WORKER_PATH="$<TARGET_FILE:mulciber_worker>"
                                   ARGUMENT_WRITER="$<TARGET_FILE:mulciber_argument_writer>"
                                   PLUGIN_DIR="$<TARGET_FILE_DIR:stl_plugin>/.."
                                   EXAMPLE_DIR="${PROJECT_SOURCE_DIR}/sdk/examples"
                                   PYTHON_DIR="${MULCIBER_PYTHON_DIR}"
                                   HAS_PYTHON_SOLIDS=$<TARGET_EXISTS:mulciber_python_solid>
                                   BAD_PLUGIN_DIR="$<TARGET_FILE_DIR:bad_plugin>")
add_dependencies(mulciber_ui_tests mulciber_argument_writer mulciber_worker assimp_plugin gltf_plugin obj_plugin ply_plugin
                 stl_plugin svg_plugin bad_plugin mulciber_python)
# Each file is a test of its own, so that a slow or hanging one is easy to see. Windows shows none of
# its output, so it also goes to a file.
file(GLOB ui_test_files CONFIGURE_DEPENDS qml/tst_*.qml)
foreach(file ${ui_test_files})
  cmake_path(GET file STEM name)
  string(REPLACE tst_ ui_ name ${name})
  add_test(NAME ${name} COMMAND mulciber_ui_tests -input ${file} -o -,txt -o ${name}.txt,txt
                                -o ${name}.xml,junitxml)
  # Only ends a run that hangs. If one that works comes near it, look for what became slow.
  set_tests_properties(${name} PROPERTIES TIMEOUT 600)
endforeach()

add_test(NAME self_check COMMAND mulciber_desktop --self-check ${CMAKE_CURRENT_SOURCE_DIR}/data/box.stl)
# The app prints this only after it has drawn a frame.
set_tests_properties(
  self_check PROPERTIES PASS_REGULAR_EXPRESSION "started, (Software|OpenGL|Direct3D|Vulkan|Metal)")
set_tests_properties(self_check PROPERTIES TIMEOUT 60)
# Not the developer's own profile.
set_tests_properties(self_check PROPERTIES ENVIRONMENT
                                           "MULCIBER_PROFILE=${CMAKE_CURRENT_BINARY_DIR}")

# On macOS, the system itself finds the app that runs.
if(Python3_FOUND AND NOT APPLE)
  add_test(NAME start_again
           COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/start_again_test.py
                   $<TARGET_FILE:mulciber_desktop>)
  set_tests_properties(start_again PROPERTIES TIMEOUT 300)
endif()
