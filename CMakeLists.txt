cmake_minimum_required(VERSION 3.25)
# Has no effect on other systems. Must come before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Oldest macOS version that the app runs on")

project(mulciber_desktop VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Multimedia Quick QuickControls2 ShaderTools)
qt_standard_project_setup(REQUIRES 6.8)

include(cmake/CompilerWarnings.cmake)
include(cmake/Tooling.cmake)

add_subdirectory(src)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

include(packaging/Packaging.cmake)
