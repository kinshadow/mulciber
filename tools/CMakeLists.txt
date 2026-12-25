# Small programs for experiments and measurements. Built with everything else, so that they keep
# working, but not part of the package.
add_executable(rewrite_project rewrite_project.cc)
target_link_libraries(rewrite_project PRIVATE mulciber_io)
set_project_warnings(rewrite_project)
