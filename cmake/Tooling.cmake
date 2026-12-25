# Defines the format, format-check and lint targets for tools that are installed.
file(
  GLOB_RECURSE
  PROJECT_CXX_FILES
  CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/*.h
  ${CMAKE_CURRENT_SOURCE_DIR}/plugins/*.cc
  ${CMAKE_CURRENT_SOURCE_DIR}/sdk/*.h
  ${CMAKE_CURRENT_SOURCE_DIR}/sdk/*.hpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h
  ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cc
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.c
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cc
  ${CMAKE_CURRENT_SOURCE_DIR}/tools/*.cc)
set(PROJECT_CXX_SOURCES ${PROJECT_CXX_FILES})
list(FILTER PROJECT_CXX_SOURCES INCLUDE REGEX "\\.cc$")

find_program(CLANG_FORMAT clang-format)
if(CLANG_FORMAT)
  add_custom_target(format COMMAND ${CLANG_FORMAT} -i ${PROJECT_CXX_FILES} VERBATIM)
  add_custom_target(format-check COMMAND ${CLANG_FORMAT} --dry-run --Werror ${PROJECT_CXX_FILES}
                                 VERBATIM)
endif()

find_program(CLANG_TIDY clang-tidy)
if(CLANG_TIDY)
  add_custom_target(lint COMMAND ${CLANG_TIDY} --quiet -p ${CMAKE_BINARY_DIR}
                                 ${PROJECT_CXX_SOURCES} VERBATIM)
endif()
