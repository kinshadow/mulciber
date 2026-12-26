add_mulciber_plugin(obj "${MULCIBER_PLUGIN_DIR}" obj_export.cc obj_plugin.cc polygon.cc)
target_link_libraries(obj_plugin PRIVATE tinyobjloader)
