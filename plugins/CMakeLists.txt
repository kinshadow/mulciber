# Plugins that come with the app. They use only the public interface in sdk/ (PL2).

# Where the app looks for them. See PluginPlaces::Standard().
if(APPLE)
  set(MULCIBER_PLUGIN_DIR "$<TARGET_BUNDLE_CONTENT_DIR:mulciber_desktop>/Resources/plugins"
      CACHE INTERNAL "")
else()
  set(MULCIBER_PLUGIN_DIR "$<TARGET_FILE_DIR:mulciber_desktop>/mulciber_plugins" CACHE INTERNAL "")
endif()

# Builds a plugin into a folder of its own under `folder`, with the plugin.json that is beside its
# sources.
function(add_mulciber_plugin name folder)
  add_library(${name}_plugin MODULE ${ARGN})
  target_link_libraries(${name}_plugin PRIVATE mulciber_sdk)
  target_include_directories(${name}_plugin PRIVATE ${PROJECT_SOURCE_DIR}/plugins)
  set_project_warnings(${name}_plugin)
  set_target_properties(
    ${name}_plugin
    PROPERTIES OUTPUT_NAME ${name}
               PREFIX ""
               SUFFIX "${CMAKE_SHARED_LIBRARY_SUFFIX}"
               C_VISIBILITY_PRESET hidden
               CXX_VISIBILITY_PRESET hidden
               VISIBILITY_INLINES_HIDDEN ON
               LIBRARY_OUTPUT_DIRECTORY "${folder}/${name}")
  add_custom_command(
    TARGET ${name}_plugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/plugin.json
            "${folder}/${name}/plugin.json"
    VERBATIM)
  # Links again, and so copies again, when only plugin.json has changed.
  set_property(TARGET ${name}_plugin APPEND PROPERTY LINK_DEPENDS
                                                     ${CMAKE_CURRENT_SOURCE_DIR}/plugin.json)
endfunction()

add_library(mulciber_sdk INTERFACE)
target_include_directories(mulciber_sdk INTERFACE ${PROJECT_SOURCE_DIR}/sdk)

add_subdirectory(assimp)
add_subdirectory(gltf)
add_subdirectory(obj)
add_subdirectory(ply)
add_subdirectory(stl)
add_subdirectory(svg)
