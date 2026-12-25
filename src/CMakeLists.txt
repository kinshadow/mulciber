# Plain C++ with no Qt, so that it can be tested and reused anywhere.
add_library(mulciber_core STATIC core/duration.cc)
target_include_directories(mulciber_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_project_warnings(mulciber_core)

# The user interface: QML files, and the C++ types that they use.
qt_add_library(mulciber_ui STATIC)
set(UI_SOURCES ui/formatter.cc ui/formatter.h)
qt_add_qml_module(
  mulciber_ui
  URI App
  OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/App
  QML_FILES ui/GraphicsView.qml ui/Main.qml ui/MediaView.qml
  SOURCES ${UI_SOURCES})
target_link_libraries(mulciber_ui PUBLIC mulciber_core Qt6::Multimedia Qt6::Quick)
target_include_directories(mulciber_ui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ui)

# Our own files get our warnings. The code that Qt generates for this target does not.
set_source_files_properties(
  ${UI_SOURCES} PROPERTIES COMPILE_OPTIONS "$<TARGET_PROPERTY:mulciber_core,COMPILE_OPTIONS>")

# Compiled at build time for Direct3D, Metal, Vulkan and OpenGL.
qt_add_shaders(mulciber_ui mulciber_shaders PREFIX /shaders BASE ui/shaders FILES
               ui/shaders/wave.frag)

qt_add_executable(mulciber_desktop main.cc)
target_link_libraries(mulciber_desktop PRIVATE mulciber_ui mulciber_uiplugin
                                                  Qt6::QuickControls2)
target_compile_definitions(mulciber_desktop PRIVATE APP_VERSION="${PROJECT_VERSION}")
set_source_files_properties(
  main.cc PROPERTIES COMPILE_OPTIONS "$<TARGET_PROPERTY:mulciber_core,COMPILE_OPTIONS>")
set_target_properties(
  mulciber_desktop
  PROPERTIES OUTPUT_NAME mulciber
             WIN32_EXECUTABLE ON
             MACOSX_BUNDLE ON
             MACOSX_BUNDLE_BUNDLE_NAME mulciber
             MACOSX_BUNDLE_GUI_IDENTIFIER io.github.kinshadow.mulciber
             MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
             MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
