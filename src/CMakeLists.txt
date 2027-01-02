# core/: plain C++ with no Qt. One library for each folder, so that CMake enforces which may use
# which.
function(add_core_library name)
  add_library(${name} STATIC ${ARGN})
  target_include_directories(${name} PUBLIC ${PROJECT_SOURCE_DIR}/src)
  set_project_warnings(${name})
  calculate_alike(${name})
endfunction()

add_core_library(mulciber_geometry core/geometry/boolean.cc core/geometry/box_tree.cc core/geometry/border_loops.cc core/geometry/bridge.cc core/geometry/cavity.cc
                 core/geometry/crossings.cc core/geometry/face_gaps.cc core/geometry/join_openings.cc
                 core/geometry/joined_vertices.cc core/geometry/mesh.cc
                 core/geometry/mesh_check.cc core/geometry/mesh_edges.cc core/geometry/mesh_elements.cc
                 core/geometry/memory_budget.cc core/geometry/mesh_features.cc
                 core/geometry/contact.cc core/geometry/near_surface.cc core/geometry/nearest.cc core/geometry/shells.cc core/geometry/sides.cc
                 core/geometry/move_face.cc core/geometry/pieces.cc core/geometry/plane_section.cc core/geometry/primitives.cc core/geometry/screw_hole.cc core/geometry/screw_thread.cc core/geometry/surface_finder.cc core/geometry/surface_rays.cc core/geometry/level_surface.cc core/geometry/extrude_down.cc core/geometry/surface_fit.cc core/geometry/text_shape.cc core/geometry/flat_outline.cc
                 core/geometry/solids.cc core/geometry/vector.cc core/geometry/open_shells.cc
                 core/geometry/offset_surface.cc core/geometry/corner_move.cc core/geometry/flat_faces.cc core/geometry/sharp_edges.cc core/geometry/round_edges.cc core/geometry/offset_surface.cc core/geometry/outer_surface.cc core/geometry/swept_solid.cc core/geometry/tidy_cuts.cc)
target_link_libraries(mulciber_geometry PRIVATE manifold meshoptimizer)
# It is also in the library for Python plugins.
set_target_properties(mulciber_geometry PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_subdirectory(core/mesh_ops)

add_core_library(mulciber_document core/document/arrange.cc
                 core/document/carried_surface.cc core/document/combine.cc core/document/split_view.cc
                 core/document/balance.cc core/document/copies.cc core/document/document.cc core/document/face_move.cc core/document/fit.cc core/document/hollow.cc core/document/work_plane.cc core/document/measure.cc core/document/overhang.cc core/document/thin_walls.cc core/document/place.cc core/document/printed_surface.cc core/document/push.cc core/document/screw_place.cc core/document/snap_levels.cc
                 core/document/paint_brush.cc core/document/palette.cc
                 core/document/paint_tree.cc
                 core/document/organize.cc core/document/part_edit.cc core/document/plates.cc core/document/printers.cc
                 core/document/repair_comparison.cc core/document/repair_objects.cc core/document/simplify_objects.cc
                 core/document/object_operation.cc core/document/smooth_objects.cc core/document/thicken_objects.cc core/document/offset_objects.cc core/document/edge_rounding.cc core/document/thread_place.cc core/document/dimensions.cc
                 core/document/extrude_objects.cc core/document/coloring.cc
                 core/document/face_selection.cc core/document/mesh_change.cc core/document/saved_selection.cc core/document/mesh_edit.cc core/document/mesh_extract.cc core/geometry/shell_facts.cc core/geometry/mesh_faults.cc)
target_link_libraries(mulciber_document PUBLIC mulciber_geometry mulciber_mesh_ops)

add_core_library(mulciber_input core/input/input_map.cc core/input/input_presets.cc core/input/scrolling.cc)

add_core_library(mulciber_view core/view/camera.cc core/view/colored_surface.cc core/view/smooth_normals.cc
                 core/view/depth_picture.cc
                 core/view/element_box.cc core/view/element_brush.cc core/view/view_outline.cc core/view/handles.cc core/view/pick.cc core/view/picture.cc
                 core/view/ground.cc core/view/paint_layer.cc core/view/plate_lines.cc core/view/tilted_plane.cc core/view/view_colors.cc core/view/view_cube.cc)
target_link_libraries(mulciber_view PUBLIC mulciber_document)

add_core_library(mulciber_io core/io/bambu_settings.cc core/io/model_outline.cc
                 core/io/model_parser.cc core/io/model_text.cc core/io/package.cc
                 core/io/primitive_records.cc core/io/project_reader.cc
                 core/io/project_changes.cc core/io/project_updater.cc
                 core/io/project_writer.cc
                 core/io/replacement_file.cc)
target_link_libraries(
  mulciber_io
  PUBLIC mulciber_document
  PRIVATE mulciber_view expat fast_float miniz nlohmann_json::nlohmann_json pugixml)

add_core_library(mulciber_profile core/profile/command_line.cc core/profile/profile.cc)
target_link_libraries(
  mulciber_profile
  PUBLIC mulciber_input mulciber_view
  PRIVATE fast_float mulciber_io pugixml)

# platform/: the only place for code that differs between operating systems. No Qt.
add_core_library(mulciber_platform platform/process.cc platform/scroll_message.cc
                 platform/running_mark.cc platform/shared_library.cc
                 platform/slicer.cc platform/update_install.cc)
target_link_libraries(mulciber_platform PRIVATE ${CMAKE_DL_LIBS})

# plugins/: finds plugins, and runs them in mulciber_worker.
add_core_library(mulciber_plugins plugins/export_file.cc plugins/import_file.cc
                 plugins/part_message.cc plugins/plugin_list.cc plugins/plugin_package.cc
                 plugins/run_tool.cc plugins/slicer_file.cc
                 plugins/worker_process.cc)
target_link_libraries(
  mulciber_plugins
  PUBLIC mulciber_document mulciber_io mulciber_profile Qt6::Core
  PRIVATE mulciber_platform mulciber_sdk mulciber_view)

# worker/: the program that a plugin runs in. No Qt, so that it starts fast.
find_package(Threads REQUIRED)
add_executable(mulciber_worker worker/main.cc worker/watch.cc)
target_include_directories(mulciber_worker PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(mulciber_worker PROPERTIES AUTOMOC OFF)
target_link_libraries(mulciber_worker PRIVATE mulciber_platform mulciber_sdk Threads::Threads)
set_project_warnings(mulciber_worker)

# cli/: what can be done without a window. Doesn't need Qt's parts for windows.
add_executable(mulciber_cli cli/convert.cc cli/main.cc cli/model_files.cc cli/repair.cc)
target_include_directories(mulciber_cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mulciber_cli PRIVATE mulciber_plugins mulciber_profile)
target_compile_definitions(mulciber_cli PRIVATE APP_VERSION="${PROJECT_VERSION}")
set_project_warnings(mulciber_cli)
add_dependencies(mulciber_cli mulciber_worker)

# update/: gets new versions of the app. The only place that uses the network.
add_core_library(mulciber_update update/manifest.cc update/update_fetcher.cc)
target_link_libraries(
  mulciber_update
  PUBLIC Qt6::Core Qt6::Network
  PRIVATE monocypher nlohmann_json::nlohmann_json)

# render/: the only place that uses QRhi.
qt_add_library(mulciber_render STATIC render/viewport_renderer.cc render/viewport_renderer.h)
target_include_directories(mulciber_render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(
  mulciber_render
  PUBLIC mulciber_document mulciber_view Qt6::Quick
  PRIVATE Qt6::GuiPrivate)
set_project_warnings(mulciber_render)

# Compiled at build time for Direct3D, Metal, Vulkan and OpenGL. These OpenGL versions are the oldest
# that have dFdx() without an extension.
qt_add_shaders(
  mulciber_render
  mulciber_shaders
  GLSL
  "300es,130,150"
  PREFIX
  /shaders
  BASE
  render/shaders
  FILES
  render/shaders/cap.frag
  render/shaders/cap.vert
  render/shaders/colored.frag
  render/shaders/colored.vert
  render/shaders/ground.frag
  render/shaders/ground.vert
  render/shaders/line.frag
  render/shaders/line.vert
  render/shaders/mesh.frag
  render/shaders/mesh.vert
  render/shaders/overlay.frag
  render/shaders/overlay.vert)

# ui/: QML files, and the C++ types that they use.
qt_add_library(mulciber_ui STATIC)
set(UI_QML_FILES ui/AboutDialog.qml ui/ActionButton.qml ui/ActionItem.qml ui/ActionMenu.qml ui/AlignMenu.qml ui/AddDialog.qml ui/ColorsPage.qml ui/ControlsPage.qml ui/FaceSelectBar.qml ui/GroundDialog.qml ui/IconButton.qml ui/InputDialog.qml ui/Main.qml ui/MainToolBar.qml ui/ManyFilesDialog.qml ui/ObjectPanel.qml ui/PaintingPane.qml ui/PushMenu.qml ui/PluginDialog.qml ui/PluginsPage.qml ui/TryOutPane.qml ui/UpdateBar.qml ui/UpdateNotesDialog.qml ui/PresetDialog.qml ui/ProfileDialog.qml ui/ProfileProblemDialog.qml ui/ProgressPane.qml ui/SlicerSettings.qml ui/FileConflictDialog.qml ui/RecoverDialog.qml ui/ResetControlsDialog.qml ui/ListEdge.qml ui/RowButton.qml ui/RowPicture.qml ui/StateMark.qml ui/SaveNotesDialog.qml ui/SettingsDialog.qml ui/SolidToolBar.qml
    ui/BalanceBar.qml ui/CopiesBar.qml ui/FaceBar.qml ui/FitBar.qml ui/HollowBar.qml ui/ThickenBar.qml ui/PluginToolBar.qml ui/PluginMenu.qml ui/LineList.qml ui/OutlineBar.qml ui/TextBar.qml ui/TextPanel.qml ui/WorkPlaneBar.qml ui/MeasureBar.qml ui/MeshEnterDialog.qml ui/MeshSaveDialog.qml ui/MeshExtractDialog.qml ui/MeshChangeBar.qml ui/MeshPanel.qml ui/MeshRepairMenu.qml ui/MeshLeaveDialog.qml ui/MeshToolBar.qml ui/NumberField.qml ui/OverhangBar.qml ui/ThinWallBar.qml ui/PlaceBar.qml ui/PlaneField.qml ui/PlateDialog.qml ui/PrimitivePanel.qml ui/RepairBar.qml ui/RepairScriptsDialog.qml ui/ScrewBar.qml ui/SectionBar.qml ui/SimplifyBar.qml ui/SmoothBar.qml ui/OffsetBar.qml ui/EdgeBar.qml ui/ThreadBar.qml ui/DimensionLabel.qml ui/ExtrudeBar.qml ui/ChoiceButton.qml ui/HelpTip.qml ui/PushButton.qml ui/ColorBar.qml ui/ColorListDialog.qml ui/ColorSwatch.qml ui/TickBox.qml ui/TransformBar.qml ui/UnitDialog.qml)
set(UI_SOURCES
    ui/about_info.cc
    ui/about_info.h
    ui/app_log.cc
    ui/app_log.h
    ui/controls.cc
    ui/controls.h
    ui/controls_model.cc
    ui/controls_model.h
    ui/document_model.cc
    ui/document_model.h
    ui/exporter.cc
    ui/exporter.h
    ui/fault_list_model.cc
    ui/fault_list_model.h
    ui/input_catcher.cc
    ui/input_catcher.h
    ui/main_thread_watch.cc
    ui/main_thread_watch.h
    ui/mesh_checker.cc
    ui/mesh_checker.h
    ui/object_list_model.cc
    ui/object_list_model.h
    ui/object_pictures.cc
    ui/object_pictures.h
    ui/picture_item.cc
    ui/picture_item.h
    ui/clipboard.h
    ui/open_requests.cc
    ui/open_requests.h
    ui/running_app.cc
    ui/running_app.h
    ui/windows.cc
    ui/windows.h
    ui/axis_label_model.cc
    ui/axis_label_model.h
    ui/plate_checker.cc
    ui/plate_checker.h
    ui/plate_options.cc
    ui/plate_options.h
    ui/plugins.cc
    ui/plugins.h
    ui/recovery_folder.cc
    ui/recovery_folder.h
    ui/repair_scripts.cc
    ui/repair_scripts.h
    ui/repair_tool.cc
    ui/repair_tool.h
    ui/scroll_input.cc
    ui/scroll_input.h
    ui/profile_transfer.cc
    ui/profile_transfer.h
    ui/background.h
    ui/feature_cache.cc
    ui/feature_cache.h
    ui/normal_cache.cc
    ui/normal_cache.h
    ui/measure_tool.cc
    ui/measure_tool.h
    ui/section_view.cc
    ui/section_view.h
    ui/slicer.cc
    ui/slicer.h
    ui/place_tool.cc
    ui/place_tool.h
    ui/balance_tool.cc
    ui/overhang_tool.cc
    ui/thin_wall_tool.cc
    ui/thin_wall_tool.h
    ui/overhang_tool.h
    ui/balance_tool.h
    ui/copy_tool.cc
    ui/copy_tool.h
    ui/fit_tool.cc
    ui/fit_tool.h
    ui/hollow_tool.cc
    ui/hollow_tool.h
    ui/object_change_tool.cc
    ui/object_change_tool.h
    ui/simplify_tool.cc
    ui/simplify_tool.h
    ui/thread_tool.cc
    ui/thread_tool.h
    ui/edge_tool.cc
    ui/edge_tool.h
    ui/offset_tool.cc
    ui/offset_tool.h
    ui/smooth_tool.cc
    ui/smooth_tool.h
    ui/shown_places.cc
    ui/shown_places.h
    ui/thicken_tool.cc
    ui/thicken_tool.h
    ui/plugin_tool.cc
    ui/plugin_tool.h
    ui/extrude_tool.cc
    ui/extrude_tool.h
    ui/color_presets.cc
    ui/color_presets.h
    ui/view_colors.cc
    ui/view_colors.h
    ui/color_tool.cc
    ui/mesh_change_tool.cc
    ui/mesh_change_tool.h
    ui/line_item.cc
    ui/line_item.h
    ui/mesh_edit_tool.cc
    ui/mesh_edit_tool.h
    ui/mesh_fault_model.cc
    ui/mesh_fault_model.h
    ui/mesh_shell_model.cc
    ui/mesh_shell_model.h
    ui/face_select_tool.cc
    ui/face_select_tool.h
    ui/color_tool.h
    ui/text_outlines.cc
    ui/text_outlines.h
    ui/text_settings.cc
    ui/text_settings.h
    ui/outline_tool.cc
    ui/outline_tool.h
    ui/text_tool.cc
    ui/text_tool.h
    ui/work_plane_tool.cc
    ui/work_plane_tool.h
    ui/face_tool.cc
    ui/face_tool.h
    ui/screw_tool.cc
    ui/screw_tool.h
    ui/tool_icon.cc
    ui/tool_tips.cc
    ui/tool_tips.h
    ui/tool_icon.h
    ui/solid_tool.cc
    ui/solid_tool.h
    ui/updates.cc
    ui/updates.h
    ui/user_settings.cc
    ui/user_settings.h
    ui/view_cube.cc
    ui/view_cube.h
    ui/viewport.cc
    ui/viewport.h
    ui/viewport_benchmark.cc
    ui/viewport_benchmark.h)
qt_add_qml_module(
  mulciber_ui
  URI App
  DEPENDENCIES QtQuick
  OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/App
  QML_FILES ${UI_QML_FILES}
  SOURCES ${UI_SOURCES})
target_link_libraries(
  mulciber_ui PUBLIC mulciber_document mulciber_input mulciber_io mulciber_platform
                     mulciber_plugins mulciber_profile mulciber_render mulciber_update
                     Qt6::Quick)
if(NOT MULCIBER_UPDATES)
  target_compile_definitions(mulciber_ui PRIVATE MULCIBER_NO_UPDATES)
endif()
target_include_directories(mulciber_ui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ui)

# Our own files get our warnings. The code that Qt generates for this target does not.
set_source_files_properties(
  ${UI_SOURCES} PROPERTIES COMPILE_OPTIONS
                           "$<TARGET_PROPERTY:mulciber_geometry,COMPILE_OPTIONS>")

qt_add_resources(mulciber_ui icon PREFIX /icon BASE ${PROJECT_SOURCE_DIR}/packaging/icon
                 FILES ${PROJECT_SOURCE_DIR}/packaging/icon/mulciber.png)
qt_add_resources(mulciber_ui licenses PREFIX /licenses BASE ${MULCIBER_LICENSE_DIR}
                 FILES ${MULCIBER_LICENSE_FILES})

qt_add_executable(mulciber_desktop main.cc)
if(WIN32)
  configure_file(${PROJECT_SOURCE_DIR}/packaging/windows/mulciber.rc.in mulciber.rc @ONLY)
  target_sources(mulciber_desktop PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/mulciber.rc)
elseif(APPLE)
  set(app_icon ${PROJECT_SOURCE_DIR}/packaging/icon/mulciber.icns)
  target_sources(mulciber_desktop PRIVATE ${app_icon})
  set_source_files_properties(${app_icon} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
target_link_libraries(mulciber_desktop PRIVATE mulciber_ui mulciber_uiplugin Qt6::QuickControls2)
target_compile_definitions(mulciber_desktop PRIVATE APP_VERSION="${PROJECT_VERSION}")
set_source_files_properties(
  main.cc PROPERTIES COMPILE_OPTIONS "$<TARGET_PROPERTY:mulciber_geometry,COMPILE_OPTIONS>")
# Beside the app, where it looks for it.
set_target_properties(mulciber_worker mulciber_cli PROPERTIES RUNTIME_OUTPUT_DIRECTORY
                                                              "$<TARGET_FILE_DIR:mulciber_desktop>")
set_target_properties(mulciber_cli PROPERTIES OUTPUT_NAME mulciber-cli)
if(APPLE)
  set_target_properties(mulciber_cli PROPERTIES INSTALL_RPATH "@executable_path/../Frameworks")
elseif(UNIX)
  set_target_properties(mulciber_cli PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
endif()
add_dependencies(mulciber_desktop mulciber_worker)
set_target_properties(
  mulciber_desktop
  PROPERTIES OUTPUT_NAME mulciber
             WIN32_EXECUTABLE ON
             MACOSX_BUNDLE ON
             MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/packaging/Info.plist.in
             MACOSX_BUNDLE_BUNDLE_NAME mulciber
             MACOSX_BUNDLE_GUI_IDENTIFIER io.github.kinshadow.mulciber
             MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
             MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})

# Qt looks for the QML modules to package while building, but not again when a QML file changes. A
# newly imported module would then be missing from the package. Runs after Qt has added its command.
function(rescan_changed_qml_files)
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/.qt/qml_imports/mulciber_desktop_build.cmake
    APPEND
    DEPENDS ${UI_QML_FILES})
endfunction()
cmake_language(DEFER CALL rescan_changed_qml_files)
