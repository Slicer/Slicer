
set(proj OpenSSL)

# Set dependency list
set(${proj}_DEPENDENCIES "")
if(UNIX)
  set(${proj}_DEPENDENCIES zlib)
endif()

# Include dependent projects if any
ExternalProject_Include_Dependencies(${proj} PROJECT_VAR proj DEPENDS_VAR ${proj}_DEPENDENCIES)

if(Slicer_USE_SYSTEM_${proj})
  unset(OPENSSL_INCLUDE_DIR CACHE)
  if(UNIX)
    unset(OPENSSL_CRYPTO_LIBRARY CACHE)
    unset(OPENSSL_SSL_LIBRARY CACHE)
  elseif(WIN32)
    unset(LIB_EAY_DEBUG CACHE)
    unset(LIB_EAY_RELEASE CACHE)
    unset(SSL_EAY_DEBUG CACHE)
    unset(SSL_EAY_RELEASE CACHE)
  endif()
  find_package(OpenSSL REQUIRED)
endif()


if(UNIX)
  set(_has_openssl_libraries
    DEFINED OPENSSL_CRYPTO_LIBRARY
    AND DEFINED OPENSSL_SSL_LIBRARY
    )
elseif(WIN32)
  set(_has_openssl_libraries
    (DEFINED LIB_EAY_DEBUG
    AND DEFINED SSL_EAY_DEBUG)
    OR
    (DEFINED LIB_EAY_RELEASE
    AND DEFINED SSL_EAY_RELEASE)
    )
endif()

if(NOT DEFINED OPENSSL_LIBRARIES
   AND NOT (${_has_openssl_libraries}) AND NOT Slicer_USE_SYSTEM_${proj})

  # OpenSSL is either built from source (on all platforms) or, on Windows, a
  # pre-built package is downloaded (built from the same OpenSSL source package
  # by the GitHub Actions workflow of https://github.com/Slicer/Slicer-OpenSSL).
  #
  # Pre-built packages are used by default on Windows, because building OpenSSL
  # there is about 10 times slower than on Linux and macOS (about 15-25 minutes
  # instead of 1-2 minutes): OpenSSL's nmake makefile compiles one file at a time,
  # and each compiler run is slow to start. Building it also requires a native
  # Windows Perl. OpenSSL 4.1 and later support parallel builds on Windows (with
  # jom), but no long-term support (LTS) version does yet. If building OpenSSL on
  # Windows becomes fast enough then pre-built packages may no longer be needed.
  set(_default_use_prebuilt OFF)
  if(WIN32)
    set(_default_use_prebuilt ON)
  endif()
  option(Slicer_USE_PREBUILT_${proj} "Download pre-built ${proj} libraries instead of building ${proj} from source (Windows only)" ${_default_use_prebuilt})
  mark_as_advanced(Slicer_USE_PREBUILT_${proj})
  if(Slicer_USE_PREBUILT_${proj} AND NOT WIN32)
    message(FATAL_ERROR "Pre-built ${proj} libraries are only available for Windows. Set Slicer_USE_PREBUILT_${proj} to OFF.")
  endif()

  #------------------------------------------------------------------------------
  # OpenSSL versions. To update OpenSSL, only this section needs to be changed.

  # OpenSSL 3 is used by default with Qt 6, because official Qt 6 binaries are
  # built against OpenSSL 3. OpenSSL 1.1 is used by default with Qt 5, because
  # official Qt 5 binaries are built against OpenSSL 1.1 (see
  # OpenSSL_1_add_ep_from_source.cmake).
  if(TARGET Qt5::Core)
    set(_default_major_version "1")
  elseif(TARGET Qt6::Core)
    set(_default_major_version "3")
  else()
    message(FATAL_ERROR "Failed to locate target Qt5::Core or Qt6::Core")
  endif()
  set(Slicer_${proj}_MAJOR_VERSION "${_default_major_version}" CACHE STRING "Major version of ${proj} to download (1 or 3)")
  set_property(CACHE Slicer_${proj}_MAJOR_VERSION PROPERTY STRINGS "1" "3")

  # Version, download URLs and checksums of the selected OpenSSL version:
  # - _openssl_version: version number
  # - _openssl_source_url, _openssl_source_hash: source archive
  # - _openssl_prebuilt_<arch>_url, _openssl_prebuilt_<arch>_hash: pre-built
  #   package (Windows only, with "Debug" and "Release" install trees), where
  #   <arch> is x64 or arm64
  if(Slicer_${proj}_MAJOR_VERSION STREQUAL "3")
    # Pre-built packages are built by https://github.com/Slicer/Slicer-OpenSSL;
    # the release description lists the SHA256 checksum of each package.
    set(_openssl_version "3.5.10")
    set(_openssl_source_url https://github.com/openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz)
    set(_openssl_source_hash SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03)
    set(_openssl_prebuilt_x64_url https://github.com/Slicer/Slicer-OpenSSL/releases/download/3.5.10/OpenSSL_3_5_10-install-msvc1944-x64.tar.gz)
    set(_openssl_prebuilt_x64_hash SHA256=abd31878f83ae47126fa690987554db673c135948d11331c629ab7bc7eeb4d34)
    set(_openssl_prebuilt_arm64_url https://github.com/Slicer/Slicer-OpenSSL/releases/download/3.5.10/OpenSSL_3_5_10-install-msvc1952-arm64.tar.gz)
    set(_openssl_prebuilt_arm64_hash SHA256=31a5cbb6ba8ac9d135df5c7f870fb15cfe15e6641ea0716b79bcdc8465fcaca1)
  elseif(Slicer_${proj}_MAJOR_VERSION STREQUAL "1" AND WIN32)
    # Only a pre-built package is available on Windows, and only for x64.
    set(_openssl_version "1.1.1g")
    set(_openssl_prebuilt_x64_url https://github.com/Slicer/Slicer-OpenSSL/releases/download/1.1.1g/OpenSSL_1_1_1g-install-msvc1900-64.tar.gz)
    set(_openssl_prebuilt_x64_hash MD5=f89ea6a4fcfb279af30cbe01c1d7f879)
  elseif(Slicer_${proj}_MAJOR_VERSION STREQUAL "1")
    # The source archive includes a workaround for a linking error when building
    # against non-system zlib on macOS, see https://github.com/openssl/openssl/pull/12238
    set(_openssl_version "1.1.1w")
    set(_openssl_source_url https://github.com/Slicer/Slicer-OpenSSL/releases/download/sources/openssl-1.1.1w-pr12238.tar.gz)
    set(_openssl_source_hash MD5=6d9543e9fbfac5914a8597e3a14c4ece)
  else()
    message(FATAL_ERROR "Slicer_${proj}_MAJOR_VERSION is set to '${Slicer_${proj}_MAJOR_VERSION}'. Set it to 1 or 3.")
  endif()

  if(Slicer_ARCHITECTURE STREQUAL "arm64")
    set(_openssl_arch "arm64")
  elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_openssl_arch "x64")
  else()
    set(_openssl_arch "x86")
  endif()

  set(_error_msg_options "You could either:
 (1) disable SSL support configuring with option Slicer_USE_PYTHONQT_WITH_OPENSSL:BOOL=OFF
 or
 (2) configure Slicer providing your own version of OpenSSL that matches the version
     of OpenSSL also used to compile Qt library.")

  #------------------------------------------------------------------------------
  if(Slicer_USE_PREBUILT_${proj})
    include(${Slicer_SOURCE_DIR}/SuperBuild/OpenSSL_add_ep_prebuilt.cmake)
  elseif(Slicer_${proj}_MAJOR_VERSION STREQUAL "1")
    if(WIN32)
      message(FATAL_ERROR "Building OpenSSL ${_openssl_version} from source is not supported on Windows.
      Set Slicer_USE_PREBUILT_${proj} to ON or set Slicer_${proj}_MAJOR_VERSION to 3.")
    endif()
    include(${Slicer_SOURCE_DIR}/SuperBuild/OpenSSL_1_add_ep_from_source.cmake)
  else()
    include(${Slicer_SOURCE_DIR}/SuperBuild/OpenSSL_3_add_ep_from_source.cmake)
  endif()

  if(WIN32)
    ExternalProject_Message(${proj} "LIB_EAY_DEBUG:${LIB_EAY_DEBUG}")
    ExternalProject_Message(${proj} "LIB_EAY_RELEASE:${LIB_EAY_RELEASE}")
    ExternalProject_Message(${proj} "SSL_EAY_DEBUG:${SSL_EAY_DEBUG}")
    ExternalProject_Message(${proj} "SSL_EAY_RELEASE:${SSL_EAY_RELEASE}")
  else()
    ExternalProject_Message(${proj} "OPENSSL_CRYPTO_LIBRARY:${OPENSSL_CRYPTO_LIBRARY}")
    ExternalProject_Message(${proj} "OPENSSL_SSL_LIBRARY:${OPENSSL_SSL_LIBRARY}")
  endif()

  ExternalProject_GenerateProjectDescription_Step(${proj}
    VERSION ${_openssl_version}
    LICENSE_FILES "https://www.openssl.org/source/license.txt"
    )

  #-----------------------------------------------------------------------------
  # Launcher setting specific to build tree

  set(${proj}_LIBRARY_PATHS_LAUNCHER_BUILD ${OPENSSL_EXPORT_LIBRARY_DIR})
  mark_as_superbuild(
    VARS ${proj}_LIBRARY_PATHS_LAUNCHER_BUILD
    LABELS "LIBRARY_PATHS_LAUNCHER_BUILD"
    )

  set(OPENSSL_VERSION "${_openssl_version}")

  ExternalProject_Message(${proj} "OPENSSL_LIBRARY_DIR:${OPENSSL_LIBRARY_DIR}")
  ExternalProject_Message(${proj} "OPENSSL_EXPORT_LIBRARY_DIR:${OPENSSL_EXPORT_LIBRARY_DIR}")
else()
  # OPENSSL_VERSION is set by find_package for system OpenSSL. For externally
  # provided OpenSSL libraries, get it from the header unless already set.
  if(NOT OPENSSL_VERSION AND EXISTS "${OPENSSL_INCLUDE_DIR}/openssl/opensslv.h")
    file(STRINGS "${OPENSSL_INCLUDE_DIR}/openssl/opensslv.h" _openssl_version_lines
      REGEX "^#[ \t]*define[ \t]+OPENSSL_VERSION_(STR|TEXT)[ \t]+\"")
    # OpenSSL >= 3.0 defines OPENSSL_VERSION_STR (e.g. "3.5.10"), older versions
    # only define OPENSSL_VERSION_TEXT (e.g. "OpenSSL 1.1.1w  11 Sep 2023").
    if(_openssl_version_lines MATCHES "OPENSSL_VERSION_STR[ \t]+\"([^\"]+)\"")
      set(OPENSSL_VERSION "${CMAKE_MATCH_1}")
    elseif(_openssl_version_lines MATCHES "OPENSSL_VERSION_TEXT[ \t]+\"OpenSSL ([0-9][0-9a-z.]*)")
      set(OPENSSL_VERSION "${CMAKE_MATCH_1}")
    endif()
  endif()
  ExternalProject_Add_Empty(${proj} DEPENDS ${${proj}_DEPENDENCIES})
endif()

mark_as_superbuild(
  VARS OPENSSL_INCLUDE_DIR:PATH
  LABELS "FIND_PACKAGE"
  )

# XXX What should we do when OpenSSL is on the system or in a custom location ?
mark_as_superbuild(
  VARS
    OPENSSL_EXPORT_LIBRARY_DIR:PATH
  )

if(UNIX)
  mark_as_superbuild(
    VARS
      OPENSSL_SSL_LIBRARY:FILEPATH
      OPENSSL_CRYPTO_LIBRARY:FILEPATH
    LABELS "FIND_PACKAGE"
    )
  # OPENSSL_LIBRARIES
  set(OPENSSL_LIBRARIES ${OPENSSL_CRYPTO_LIBRARY} ${OPENSSL_SSL_LIBRARY})
  mark_as_superbuild(
    VARS
      OPENSSL_LIBRARIES:STRING
    )
elseif(WIN32)
  mark_as_superbuild(
    VARS
      LIB_EAY_DEBUG:FILEPATH
      LIB_EAY_RELEASE:FILEPATH
      SSL_EAY_DEBUG:FILEPATH
      SSL_EAY_RELEASE:FILEPATH
    LABELS "FIND_PACKAGE"
    )
  # OPENSSL_LIBRARIES
  include(SelectLibraryConfigurations)
  set(LIB_EAY_LIBRARY_DEBUG "${LIB_EAY_DEBUG}")
  set(LIB_EAY_LIBRARY_RELEASE "${LIB_EAY_RELEASE}")
  set(SSL_EAY_LIBRARY_DEBUG "${SSL_EAY_DEBUG}")
  set(SSL_EAY_LIBRARY_RELEASE "${SSL_EAY_RELEASE}")
  select_library_configurations(LIB_EAY)
  select_library_configurations(SSL_EAY)
  set(OPENSSL_LIBRARIES ${SSL_EAY_LIBRARY} ${LIB_EAY_LIBRARY})
  mark_as_superbuild(
    VARS
      OPENSSL_LIBRARIES:STRING
    )
endif()

ExternalProject_Message(${proj} "OPENSSL_VERSION:${OPENSSL_VERSION}")
ExternalProject_Message(${proj} "OPENSSL_INCLUDE_DIR:${OPENSSL_INCLUDE_DIR}")
ExternalProject_Message(${proj} "OPENSSL_LIBRARIES:${OPENSSL_LIBRARIES}")
