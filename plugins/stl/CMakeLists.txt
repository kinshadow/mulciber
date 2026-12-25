add_mulciber_plugin(stl "${MULCIBER_PLUGIN_DIR}" stl_plugin.cc)
target_link_libraries(stl_plugin PRIVATE fast_float)
