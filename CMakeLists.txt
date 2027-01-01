cmake_minimum_required(VERSION 3.28)
# Has no effect on other systems. Must come before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Oldest macOS version that the app runs on")

project(mulciber_desktop VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# We have no C++20 modules, and scanning for them adds options that clang-tidy doesn't know.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Network Quick QuickControls2 ShaderTools)
qt_standard_project_setup(REQUIRES 6.8)

if(Qt6_VERSION VERSION_GREATER_EQUAL 6.10)
  # Before that, it comes with Gui.
  find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()

if(MSVC)
  # Our files are UTF-8. Qt sets this only for targets that use it. Not with add_compile_options(),
  # where Assimp doesn't see it and adds an option that contradicts it.
  string(APPEND CMAKE_C_FLAGS " /utf-8")
  string(APPEND CMAKE_CXX_FLAGS " /utf-8")
endif()

option(MULCIBER_UPDATES "Look for new versions, if the user agrees. Off for package managers" ON)

include(cmake/CompilerWarnings.cmake)
include(cmake/Dependencies.cmake)
include(cmake/Python.cmake)
include(cmake/Licenses.cmake)
include(cmake/Tooling.cmake)

add_subdirectory(src)
add_subdirectory(plugins)
add_subdirectory(sdk/python)
add_subdirectory(tools)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

include(packaging/Packaging.cmake)
