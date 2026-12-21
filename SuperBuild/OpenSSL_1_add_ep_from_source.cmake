# Add the OpenSSL 1.1 external project that builds OpenSSL from source (Linux
# and macOS), for building with Qt 5.
#
# Official Qt 5 binaries (starting with Qt 5.12.4) are built against OpenSSL 1.1.1
# and load the OpenSSL 1.1 libraries at runtime. OpenSSL 3 is supported only by
# Qt 5.15.13 and later.
# See https://www.qt.io/blog/2019/06/17/qt-5-12-4-released-support-openssl-1-1-1
#
# This file is included by External_OpenSSL.cmake, which sets the source archive
# URLs, selects the OpenSSL version and exports the variables set here. It can be
# removed when Qt 5 support is removed from Slicer.

if(NOT DEFINED _openssl_source_url)
  message(FATAL_ERROR "There is no source version of OpenSSL ${_openssl_version} available.
You could either:
 (1) disable SSL support configuring with option Slicer_USE_PYTHONQT_WITH_OPENSSL:BOOL=OFF
 or
 (2) configure Slicer providing your own version of OpenSSL that matches the version
   of OpenSSL also used to compile Qt library.
   The options to specify are OPENSSL_INCLUDE_DIR, OPENSSL_SSL_LIBRARY, OPENSSL_CRYPTO_LIBRARY.")
endif()

#------------------------------------------------------------------------------
set(EP_SOURCE_DIR ${CMAKE_BINARY_DIR}/${proj})

include(ExternalProjectForNonCMakeProject)

# environment
set(_env_script ${CMAKE_BINARY_DIR}/${proj}_Env.cmake)
ExternalProject_Write_SetBuildEnv_Commands(${_env_script})
file(APPEND ${_env_script}
"#------------------------------------------------------------------------------
# Added by '${CMAKE_CURRENT_LIST_FILE}'
include(\"${Slicer_CMAKE_DIR}/ExternalProjectForNonCMakeProject.cmake\")
set(CMAKE_BINARY_DIR \"${CMAKE_BINARY_DIR}\")
set(ENV{VS_UNICODE_OUTPUT} \"\")
set(Slicer_USE_SYSTEM_zlib ${Slicer_USE_SYSTEM_zlib})
")
if(APPLE)
  file(APPEND ${_env_script}
"# Hint OpenSSL that we prefer a 64-bit build.
set(ENV{KERNEL_BITS} \"64\")
# Allow 'sysctl' executable used in OpenSSL config script to be found.
# This is required when building Slicer using a cronjob where the
# default environment is restricted.
set(ENV{PATH} \"/usr/sbin:\$ENV{PATH}\")

# Allow the SDKROOT to be found on macOS when building OpenSSL.
# For more details, see https://github.com/Slicer/Slicer/issues/4681.
# This is needed to find standard header files and avoid errors
# like the following:
# | ./cryptlib.h:62:11: fatal error: 'stdlib.h' file not found
# | # include <stdlib.h>
# |
if(NOT DEFINED ENV{SDKROOT})
  set(ENV{SDKROOT} \"\${CMAKE_OSX_SYSROOT}\")
endif()
")
endif()

get_filename_component(_zlib_library_dir ${ZLIB_LIBRARY} PATH)

# configure step
set(_configure_script ${CMAKE_BINARY_DIR}/${proj}_configure_step.cmake)
file(WRITE ${_configure_script}
"include(\"${_env_script}\")
set(${proj}_WORKING_DIR \"${EP_SOURCE_DIR}\")
if(NOT Slicer_USE_SYSTEM_zlib)
ExternalProject_Execute(${proj} \"configure-zlib\" cp ${ZLIB_LIBRARY} ${_zlib_library_dir}/libz.a
)
endif()
if(APPLE AND NOT \"\${CMAKE_OSX_ARCHITECTURES}\" STREQUAL \"\")
set(_openssl_target)
if(\"\${CMAKE_OSX_ARCHITECTURES}\" STREQUAL \"arm64\")
  set(_openssl_target darwin64-arm64-cc)
elseif(\"\${CMAKE_OSX_ARCHITECTURES}\" STREQUAL \"x86_64\")
  set(_openssl_target darwin64-x86_64-cc)
endif()

if(_openssl_target)
  ExternalProject_Execute(${proj} \"configure\" perl ./Configure \${_openssl_target} --prefix=${EP_SOURCE_DIR} --openssldir=${EP_SOURCE_DIR} --libdir=${EP_SOURCE_DIR}
    --with-zlib-lib=${_zlib_library_dir} --with-zlib-include=${ZLIB_INCLUDE_DIR} threads zlib shared
    )
else()
  ExternalProject_Execute(${proj} \"configure\" sh config --prefix=${EP_SOURCE_DIR} --openssldir=${EP_SOURCE_DIR} --libdir=${EP_SOURCE_DIR}
    --with-zlib-lib=${_zlib_library_dir} --with-zlib-include=${ZLIB_INCLUDE_DIR} threads zlib shared
    )
endif()
else()
ExternalProject_Execute(${proj} \"configure\" sh config --prefix=${EP_SOURCE_DIR} --openssldir=${EP_SOURCE_DIR} --libdir=${EP_SOURCE_DIR}
  --with-zlib-lib=${_zlib_library_dir} --with-zlib-include=${ZLIB_INCLUDE_DIR} threads zlib shared
  )
endif()
")

# build step
set(_build_script ${CMAKE_BINARY_DIR}/${proj}_build_step.cmake)
file(WRITE ${_build_script}
"include(\"${_env_script}\")
set(_openssl_version \"${_openssl_version}\")
set(jflag \"\")
if(_openssl_version VERSION_LESS \"1.1.0\")
# Unset MAKEFLAGS to avoid \"warning: -jN forced in submake: disabling jobserver mode.\"
unset(ENV{MAKEFLAGS})
set(jflag \"-j1\")
endif()
set(${proj}_WORKING_DIR \"${EP_SOURCE_DIR}\")
ExternalProject_Execute(${proj} \"build\" make \${jflag} build_libs)
")

#------------------------------------------------------------------------------
ExternalProject_Add(${proj}
  ${${proj}_EP_ARGS}
  URL ${_openssl_source_url}
  URL_HASH ${_openssl_source_hash}
  DOWNLOAD_DIR ${CMAKE_BINARY_DIR}
  SOURCE_DIR ${EP_SOURCE_DIR}
  BUILD_IN_SOURCE 1
  PATCH_COMMAND ${CMAKE_COMMAND} -P ${_configure_script}
  CONFIGURE_COMMAND ""
  BUILD_COMMAND ${CMAKE_COMMAND} -P ${_build_script}
  INSTALL_COMMAND ""
  DEPENDS
    ${${proj}_DEPENDENCIES}
  )

# To address "-Wnonportable-include-path" warning, resolve "e_os2.h" symlink found
# in ${EP_SOURCE_DIR}/include/openssl.
# See https://github.com/Slicer/Slicer/issues/4875
ExternalProject_Add_Step(${proj} resolve_e_os2_symlink
  COMMAND ${CMAKE_COMMAND}
    -DOPENSSL_SOURCE_DIR:PATH=${EP_SOURCE_DIR}
    -P ${Slicer_SOURCE_DIR}/SuperBuild/OpenSSL_resolve_e_os2_symlink.cmake
  DEPENDEES configure
  DEPENDERS build
  )

set(OpenSSL_DIR ${EP_SOURCE_DIR})
set(OPENSSL_INCLUDE_DIR ${OpenSSL_DIR}/include)
set(OPENSSL_LIBRARY_DIR ${OpenSSL_DIR})
set(OPENSSL_EXPORT_LIBRARY_DIR ${OpenSSL_DIR})

set(OPENSSL_CRYPTO_LIBRARY ${OPENSSL_LIBRARY_DIR}/libcrypto${CMAKE_SHARED_LIBRARY_SUFFIX})
set(OPENSSL_SSL_LIBRARY ${OPENSSL_LIBRARY_DIR}/libssl${CMAKE_SHARED_LIBRARY_SUFFIX})
