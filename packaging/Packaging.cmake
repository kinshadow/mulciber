# `cpack --preset release` builds a package for the system it runs on, with Qt included:
# a .zip on Windows, a .dmg on macOS and a .tar.gz on Linux. The Windows installer is made from the .zip,
# with windows/mulciber.iss.
include(GNUInstallDirs)

install(TARGETS mulciber_desktop BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(APPLE)
  install(TARGETS mulciber_cli mulciber_worker DESTINATION mulciber.app/Contents/MacOS)
  set(plugin_destination mulciber.app/Contents/Resources/plugins)
  set(license_destination mulciber.app/Contents/Resources/licenses)
else()
  install(TARGETS mulciber_cli mulciber_worker DESTINATION ${CMAKE_INSTALL_BINDIR})
  set(plugin_destination ${CMAKE_INSTALL_BINDIR}/mulciber_plugins)
  if(WIN32)
    set(license_destination licenses)
  else()
    set(license_destination ${CMAKE_INSTALL_DATADIR}/doc/mulciber/licenses)
  endif()
endif()
foreach(plugin assimp gltf obj ply stl svg)
  install(TARGETS ${plugin}_plugin DESTINATION ${plugin_destination}/${plugin})
  install(FILES plugins/${plugin}/plugin.json DESTINATION ${plugin_destination}/${plugin})
endforeach()
if(MULCIBER_PYTHON_SOURCES)
  if(APPLE)
    set(python_destination mulciber.app/Contents/Resources/python)
  else()
    set(python_destination ${CMAKE_INSTALL_BINDIR}/mulciber_python)
  endif()
  install(DIRECTORY "${MULCIBER_PYTHON_DIR}/" DESTINATION ${python_destination} USE_SOURCE_PERMISSIONS)
endif()
install(FILES ${MULCIBER_LICENSE_FILES} DESTINATION ${license_destination})

if(MSVC)
  # Beside the app, so that it also runs on a computer that doesn't have them. Qt would only add
  # Microsoft's own installer for them, which nobody would start.
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
  include(InstallRequiredSystemLibraries)
endif()

# Qt needs none of these from Windows 10 on: that has the first one, and the others are for OpenGL
# without a graphics driver and for Direct3D 12, which we don't choose.
set(deploy_options)
if(WIN32)
  set(deploy_options DEPLOY_TOOL_OPTIONS --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw)
endif()

qt_generate_deploy_qml_app_script(TARGET mulciber_desktop OUTPUT_SCRIPT deploy_script
                                  NO_COMPILER_RUNTIME NO_UNSUPPORTED_PLATFORM_ERROR
                                  ${deploy_options})
install(SCRIPT ${deploy_script})

if(UNIX AND NOT APPLE)
  install(FILES packaging/io.github.kinshadow.mulciber.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/icon/mulciber.png
          DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
          RENAME io.github.kinshadow.mulciber.png)
endif()

set(CPACK_PACKAGE_NAME mulciber)
set(CPACK_PACKAGE_VENDOR "io.github.kinshadow")
if(WIN32)
  set(CPACK_GENERATOR ZIP)
  set(package_system windows-x64)
elseif(APPLE)
  set(CPACK_GENERATOR DragNDrop)
  set(package_system macos)
else()
  set(CPACK_GENERATOR TGZ)
  set(package_system linux-${CMAKE_SYSTEM_PROCESSOR})
endif()
set(CPACK_PACKAGE_FILE_NAME Mulciber-${PROJECT_VERSION}-${package_system})
include(CPack)
