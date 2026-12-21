# Add the OpenSSL external project that downloads pre-built OpenSSL libraries
# (Windows only).
#
# Each package contains "Debug" and "Release" install trees. OpenSSL exposes a
# C interface and links against the dynamic C runtime (/MD), so packages built
# with Visual Studio 2015 or later can be used with any later version of Visual
# Studio.
#
# This file is included by External_OpenSSL.cmake, which sets the package URLs,
# selects the OpenSSL version and exports the variables set here.

if(NOT DEFINED _openssl_prebuilt_${_openssl_arch}_url)
  message(FATAL_ERROR "There is no pre-compiled version of OpenSSL ${_openssl_version} available for
the ${_openssl_arch} architecture. Set Slicer_USE_PREBUILT_${proj} to OFF to build it from source. ${_error_msg_options}
     The options to specify are OPENSSL_INCLUDE_DIR, LIB_EAY_DEBUG, LIB_EAY_RELEASE,
     SSL_EAY_DEBUG and SSL_EAY_RELEASE.")
endif()

set(EP_SOURCE_DIR ${CMAKE_BINARY_DIR}/${proj}-install)

ExternalProject_Add(${proj}
  ${${proj}_EP_ARGS}
  URL ${_openssl_prebuilt_${_openssl_arch}_url}
  URL_HASH ${_openssl_prebuilt_${_openssl_arch}_hash}
  DOWNLOAD_DIR ${CMAKE_BINARY_DIR}
  SOURCE_DIR ${EP_SOURCE_DIR}
  CONFIGURE_COMMAND ""
  BUILD_COMMAND ""
  INSTALL_COMMAND ""
  DEPENDS
    ${${proj}_DEPENDENCIES}
  )

set(OpenSSL_DIR ${EP_SOURCE_DIR})
set(_openssl_base_dir ${OpenSSL_DIR})
if(DEFINED CMAKE_CONFIGURATION_TYPES)
  set(OpenSSL_DIR ${OpenSSL_DIR}/$<CONFIG>)
  set(_copy_release_directory 1)
else()
  set(OpenSSL_DIR ${OpenSSL_DIR}/${CMAKE_BUILD_TYPE})
  if(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    set(_copy_release_directory 1)
  endif()
endif()

# Support building in RelWithDebInfo configuration
if(_copy_release_directory)
  ExternalProject_Add_Step(${proj} copy_release_directory
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${_openssl_base_dir}/Release" "${_openssl_base_dir}/RelWithDebInfo"
    COMMENT "Copying '${_openssl_base_dir}/Release' to '${_openssl_base_dir}/RelWithDebInfo'"
    DEPENDEES install
    )
endif()

set(OPENSSL_INCLUDE_DIR "${OpenSSL_DIR}/include")
set(OPENSSL_LIBRARY_DIR "${OpenSSL_DIR}/lib")
set(OPENSSL_EXPORT_LIBRARY_DIR "${OpenSSL_DIR}/bin")

set(LIB_EAY_DEBUG "${EP_SOURCE_DIR}/Debug/lib/libcrypto.lib")
set(LIB_EAY_RELEASE "${EP_SOURCE_DIR}/Release/lib/libcrypto.lib")
set(SSL_EAY_DEBUG "${EP_SOURCE_DIR}/Debug/lib/libssl.lib")
set(SSL_EAY_RELEASE "${EP_SOURCE_DIR}/Release/lib/libssl.lib")
