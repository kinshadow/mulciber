add_mulciber_plugin(gltf "${MULCIBER_PLUGIN_DIR}" gltf_plugin.cc)
target_link_libraries(gltf_plugin PRIVATE nlohmann_json::nlohmann_json)
