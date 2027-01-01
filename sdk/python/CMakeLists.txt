# The module `mulciber` for Python plugins, inside the Python that comes with the app.
if(NOT MULCIBER_PYTHON_SOURCES)
  return()
endif()

# Where the app looks for it. See PluginPlaces::Standard().
if(APPLE)
  set(folder "$<TARGET_BUNDLE_CONTENT_DIR:mulciber_desktop>/Resources/python")
else()
  set(folder "$<TARGET_FILE_DIR:mulciber_desktop>/mulciber_python")
endif()
set(MULCIBER_PYTHON_DIR "${folder}" CACHE INTERNAL "")
list(GET MULCIBER_PYTHON_SOURCES 0 first_source)
if(WIN32)
  set(program python.exe)
  set(packages "${folder}/Lib/site-packages")
  set(builder "${first_source}/python.exe")
else()
  set(program bin/python3)
  set(packages "${folder}/lib/python3.14/site-packages")
  set(builder "${first_source}/bin/python3.14")
endif()

set(make_python ${PROJECT_SOURCE_DIR}/packaging/python/make_python.py)
set(stamp ${CMAKE_CURRENT_BINARY_DIR}/python.stamp)
add_custom_command(
  OUTPUT ${stamp}
  COMMAND "${builder}" -I -B ${make_python} "${folder}" ${MULCIBER_PYTHON_SOURCES}
  COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
  DEPENDS ${make_python} ${PROJECT_SOURCE_DIR}/cmake/Python.cmake
  COMMENT "Making the Python for plugins"
  VERBATIM)
add_custom_target(mulciber_python_files DEPENDS ${stamp})

# What the module can't do in Python. Has the sources itself and not our libraries, which the asan preset
# builds with the sanitizer. That only works in programs that were built with it.
add_library(mulciber_python_native MODULE ${PROJECT_SOURCE_DIR}/src/worker/python_native.cc
                                          ${PROJECT_SOURCE_DIR}/src/worker/watch.cc
                                          ${PROJECT_SOURCE_DIR}/src/platform/process.cc)
target_include_directories(mulciber_python_native PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(mulciber_python_native PRIVATE mulciber_sdk Threads::Threads)
set_project_warnings(mulciber_python_native)
if(NOT MSVC)
  target_compile_options(mulciber_python_native PRIVATE -fno-sanitize=all)
  target_link_options(mulciber_python_native PRIVATE -fno-sanitize=all)
endif()
set_target_properties(
  mulciber_python_native
  PROPERTIES OUTPUT_NAME _native
             PREFIX ""
             SUFFIX "${CMAKE_SHARED_LIBRARY_SUFFIX}"
             AUTOMOC OFF
             C_VISIBILITY_PRESET hidden
             CXX_VISIBILITY_PRESET hidden
             VISIBILITY_INLINES_HIDDEN ON
             LIBRARY_OUTPUT_DIRECTORY "${packages}/mulciber")
add_dependencies(mulciber_python_native mulciber_python_files)
set(libraries mulciber_python_native)

# The app's geometry. Uses our libraries, so there is none with the sanitizer.
if(NOT CMAKE_CXX_FLAGS MATCHES "-fsanitize")
  add_library(mulciber_python_solid MODULE ${PROJECT_SOURCE_DIR}/src/worker/python_solid.cc)
  target_link_libraries(mulciber_python_solid PRIVATE mulciber_geometry mulciber_sdk)
  set_project_warnings(mulciber_python_solid)
  set_target_properties(
    mulciber_python_solid
    PROPERTIES OUTPUT_NAME _solid
               PREFIX ""
               SUFFIX "${CMAKE_SHARED_LIBRARY_SUFFIX}"
               AUTOMOC OFF
               C_VISIBILITY_PRESET hidden
               CXX_VISIBILITY_PRESET hidden
               VISIBILITY_INLINES_HIDDEN ON
               LIBRARY_OUTPUT_DIRECTORY "${packages}/mulciber")
  if(UNIX AND NOT APPLE)
    # Nothing of the geometry is visible outside.
    target_link_options(mulciber_python_solid PRIVATE -Wl,--exclude-libs,ALL)
  endif()
  add_dependencies(mulciber_python_solid mulciber_python_files)
  list(APPEND libraries mulciber_python_solid)
endif()

set(module_files "")
foreach(name IN ITEMS __init__ _library _worker solid)
  list(APPEND module_files ${CMAKE_CURRENT_SOURCE_DIR}/mulciber/${name}.py)
endforeach()
set(module_stamp ${CMAKE_CURRENT_BINARY_DIR}/module.stamp)
add_custom_command(
  OUTPUT ${module_stamp}
  COMMAND ${CMAKE_COMMAND} -E copy ${module_files} "${packages}/mulciber"
  # Doesn't look at the time of the files, which packing changes.
  COMMAND "${folder}/${program}" -I -m compileall -q -f --invalidation-mode unchecked-hash
          "${packages}/mulciber"
  COMMAND ${CMAKE_COMMAND} -E touch ${module_stamp}
  DEPENDS ${module_files} ${stamp} ${libraries}
  COMMENT "Adding the module for Python plugins"
  VERBATIM)
add_custom_target(mulciber_python ALL DEPENDS ${module_stamp})
add_dependencies(mulciber_python mulciber_python_files)
