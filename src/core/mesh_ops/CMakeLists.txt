# Mesh operations. Each is a library of its own that uses only `api` and the geometry, never another
# one. Leaving any of them out of this list must still build. See docs/mesh-editing.md, "Modules".
set(MULCIBER_MESH_OPERATIONS
    stitch
    remove_faulty
    fix_facing
    split_shared
    fill_holes
    remove_shells
    resolve_intersections
    simplify
    smooth
    delete
    move_vertices
    extrude
    merge_vertices
    add_faces
    subdivide
    remesh
    wrap
    CACHE STRING "The mesh operations to build")

add_core_library(mulciber_mesh_ops_api api/mesh_operation.cc)
target_link_libraries(mulciber_mesh_ops_api PUBLIC mulciber_geometry)

# Outside libraries that an operation needs.
set(libraries_of_fill_holes manifold)
set(libraries_of_resolve_intersections manifold)
# Files beside the one with its name.
set(more_files_of_simplify simplify/edge_joiner.cc)
set(more_files_of_fill_holes fill_holes/curved_patch.cc)
set(more_files_of_resolve_intersections resolve_intersections/self_crossings.cc
    resolve_intersections/tidy_cuts.cc)
set(more_files_of_wrap wrap/area.cc wrap/inner_edges.cc)

set(OPERATION_DECLARATIONS "")
set(OPERATION_ENTRIES "")
set(operation_targets "")
foreach(operation IN LISTS MULCIBER_MESH_OPERATIONS)
  add_core_library(mulciber_op_${operation} ${operation}/${operation}.cc
                   ${more_files_of_${operation}})
  target_link_libraries(mulciber_op_${operation} PRIVATE mulciber_mesh_ops_api
                                                         ${libraries_of_${operation}})
  list(APPEND operation_targets mulciber_op_${operation})
  # fill_holes has the function FillHolesOperation().
  string(REPLACE "_" ";" words ${operation})
  set(function "")
  foreach(word IN LISTS words)
    string(SUBSTRING ${word} 0 1 first)
    string(SUBSTRING ${word} 1 -1 rest)
    string(TOUPPER ${first} first)
    string(APPEND function ${first}${rest})
  endforeach()
  string(APPEND OPERATION_DECLARATIONS "const MeshOperation& ${function}Operation();\n")
  string(APPEND OPERATION_ENTRIES "      &${function}Operation(),\n")
endforeach()
list(LENGTH MULCIBER_MESH_OPERATIONS OPERATION_COUNT)
configure_file(runner/operations.cc.in runner/operations.cc @ONLY)

add_core_library(mulciber_mesh_ops ${CMAKE_CURRENT_BINARY_DIR}/runner/operations.cc
                 runner/repair.cc runner/repair_change.cc runner/repair_script.cc)
target_link_libraries(
  mulciber_mesh_ops
  PUBLIC mulciber_mesh_ops_api
  PRIVATE ${operation_targets})
