add_mulciber_plugin(assimp "${MULCIBER_PLUGIN_DIR}" assimp_files.cc assimp_plugin.cc format.cc)
target_link_libraries(assimp_plugin PRIVATE assimp)
