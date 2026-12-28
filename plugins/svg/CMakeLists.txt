add_mulciber_plugin(svg "${MULCIBER_PLUGIN_DIR}" drawing.cc path.cc stroke.cc style.cc svg_plugin.cc)
target_link_libraries(svg_plugin PRIVATE fast_float manifold pugixml)
