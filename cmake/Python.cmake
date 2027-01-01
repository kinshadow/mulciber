# The Python that comes with Mulciber, for plugins (PL3). Ready-made builds of CPython that run from
# any folder, and NumPy. packaging/python/make_python.py leaves out what plugins don't need.
#
# For a new version, change the numbers here, the hashes and the name of the folder in Python's library,
# and run packaging/licenses/make_python_parts.py.
set(python_release 20261215)
set(python_version 3.14.11)
set(numpy_url https://files.pythonhosted.org/packages)

# Names of the folders with the downloads.
set(MULCIBER_PYTHON_SOURCES)
function(add_python system python_hash numpy_file numpy_hash)
  string(REPLACE "-" "_" name python_${system})
  FetchContent_Declare(
    ${name}
    URL https://github.com/astral-sh/python-build-standalone/releases/download/${python_release}/cpython-${python_version}%2B${python_release}-${system}-install_only_stripped.tar.gz
    URL_HASH SHA256=${python_hash}
    DOWNLOAD_NAME ${name}.tar.gz)
  # A wheel is a .zip with another name.
  FetchContent_Declare(
    ${name}_numpy
    URL ${numpy_url}/${numpy_file}
    URL_HASH SHA256=${numpy_hash}
    DOWNLOAD_NAME ${name}_numpy.zip)
  FetchContent_MakeAvailable(${name} ${name}_numpy)
  set(MULCIBER_PYTHON_SOURCES ${MULCIBER_PYTHON_SOURCES} "${${name}_SOURCE_DIR}" "${${name}_numpy_SOURCE_DIR}"
      PARENT_SCOPE)
endfunction()

if(WIN32)
  add_python(
    x86_64-pc-windows-msvc
    2f672c11688b2da2978d8cdad544ae6b8260e015a913f0890b57855da0d7a69d
    48/1d/aeee1f52708337ff427aefb5b69e9eb32f78c03cae4bfdaa6c3740fe0d0a/numpy-2.6.0-cp314-cp314-win_amd64.whl
    5b527e3b2b601d6c9cd38ff18bdc06c8a78f22d79f2c691044d0e21302c57774)
elseif(APPLE)
  # The kind of Mac that builds comes first, since its Python runs the script.
  set(mac_kinds ${CMAKE_OSX_ARCHITECTURES})
  if(NOT mac_kinds)
    set(mac_kinds ${CMAKE_HOST_SYSTEM_PROCESSOR})
  endif()
  list(REMOVE_ITEM mac_kinds ${CMAKE_HOST_SYSTEM_PROCESSOR})
  foreach(kind ${CMAKE_HOST_SYSTEM_PROCESSOR} ${mac_kinds})
    if(kind STREQUAL arm64)
      add_python(
        aarch64-apple-darwin
        31560ea435133f1f81691492e56a84471e618ce242a835eb87e24c79c57c993c
        da/53/95613b69a717ea27bd1dc6408481d9c712110ea0700bad675373831225ac/numpy-2.6.0-cp314-cp314-macosx_11_0_arm64.whl
        683d2fc7d9362f0f84911715ba01489b2f39bad8afede38259987926abc66dad)
    else()
      add_python(
        x86_64-apple-darwin
        9e108fdb39f20ebcd1e618c3ece8d34e9b98731429e5f81729c867e94604b191
        f6/2d/6b857ead0f94fa6a0b55698b62cfec97c2097886445d735cca8dff85b24c/numpy-2.6.0-cp314-cp314-macosx_10_15_x86_64.whl
        7aea1e6638eb14b5be59da06b9388f0cc0b4338b7f5ec2082f4328c13e0766f3)
    endif()
  endforeach()
elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL x86_64)
  add_python(
    x86_64-unknown-linux-gnu
    af8720bd1e0d71d84f3da6cbf0d8ac93fc1bc381e868f173c880a3f134bd0b19
    00/45/c3eb639d9725fac8b7c9a3b349e654f3f7929b36e0d224337a8bd3c75373/numpy-2.6.0-cp314-cp314-manylinux_2_27_x86_64.manylinux_2_28_x86_64.whl
    36bd76d5de4638a9e9557e867de74853b309235e7fb4861a41ad8cc88b8c800a)
endif()

if(NOT MULCIBER_PYTHON_SOURCES)
  message(WARNING "There is no Python for this system, so plugins that are written in it won't work.")
endif()
