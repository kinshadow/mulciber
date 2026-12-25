# `cpack --preset release` builds a package for the system it runs on, with Qt included:
# a .zip on Windows, a .dmg on macOS and a .tar.gz on Linux.
include(GNUInstallDirs)

install(TARGETS mulciber_desktop BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
qt_generate_deploy_qml_app_script(TARGET mulciber_desktop OUTPUT_SCRIPT deploy_script
                                  NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT ${deploy_script})

if(UNIX AND NOT APPLE)
  install(FILES packaging/io.github.kinshadow.mulciber.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()

set(CPACK_PACKAGE_NAME mulciber)
set(CPACK_PACKAGE_VENDOR "io.github.kinshadow")
if(WIN32)
  set(CPACK_GENERATOR ZIP)
elseif(APPLE)
  set(CPACK_GENERATOR DragNDrop)
else()
  set(CPACK_GENERATOR TGZ)
endif()
include(CPack)
