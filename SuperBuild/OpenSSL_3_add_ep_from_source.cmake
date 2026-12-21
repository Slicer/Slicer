# Add the OpenSSL 3 external project that builds OpenSSL from source.
#
# This file is included by External_OpenSSL.cmake, which sets the source archive
# URLs, selects the OpenSSL version and exports the variables set here.

# Build from source, using OpenSSL's Perl-based "Configure" script and make
# (nmake on Windows). The configure, build and install steps are CMake scripts,
# which set up the build environment and run the commands. The source archive
# URLs are set in External_OpenSSL.cmake.

if(NOT DEFINED _openssl_source_url)
  message(FATAL_ERROR "There is no source version of OpenSSL ${_openssl_version} available. ${_error_msg_options}")
endif()

set(EP_SOURCE_DIR ${CMAKE_BINARY_DIR}/${proj})
set(EP_INSTALL_DIR ${CMAKE_BINARY_DIR}/${proj}-install)

include(ExternalProjectForNonCMakeProject)

# Perl
# On Windows, OpenSSL requires a native Windows Perl (the MSYS Perl distributed
# with Git for Windows is not supported). If no Perl is specified then a
# portable Strawberry Perl is downloaded.
set(_tool_dependencies)
if(WIN32)
  set(OpenSSL_PERL_EXECUTABLE "" CACHE FILEPATH "Native Windows Perl executable used for configuring OpenSSL (Strawberry Perl is downloaded if not set)")
  mark_as_advanced(OpenSSL_PERL_EXECUTABLE)
  if(OpenSSL_PERL_EXECUTABLE)
    set(_perl_executable ${OpenSSL_PERL_EXECUTABLE})
  else()
    set(_perl_dir ${CMAKE_BINARY_DIR}/${proj}-perl)
    ExternalProject_Add(${proj}-perl
      URL https://github.com/StrawberryPerl/Perl-Dist-Strawberry/releases/download/SP_54231_64bit/strawberry-perl-5.42.3.1-64bit-portable.zip
      URL_HASH SHA256=6a081a811781c30aca51dbc036afd93092af91e3297901f02c17043795a10690
      DOWNLOAD_DIR ${CMAKE_BINARY_DIR}
      SOURCE_DIR ${_perl_dir}
      CONFIGURE_COMMAND ""
      BUILD_COMMAND ""
      INSTALL_COMMAND ""
      )
    set(_perl_executable ${_perl_dir}/perl/bin/perl.exe)
    set(_tool_dependencies ${proj}-perl)
  endif()
else()
  find_program(OpenSSL_PERL_EXECUTABLE perl)
  mark_as_advanced(OpenSSL_PERL_EXECUTABLE)
  if(NOT OpenSSL_PERL_EXECUTABLE)
    message(FATAL_ERROR "Perl is required for building OpenSSL. Set OpenSSL_PERL_EXECUTABLE.")
  endif()
  set(_perl_executable ${OpenSSL_PERL_EXECUTABLE})
endif()

# OpenSSL target and options
set(_openssl_target)
set(_openssl_options shared no-tests
  --prefix=${EP_INSTALL_DIR}
  --openssldir=${EP_INSTALL_DIR}/ssl
  --libdir=lib
  )
if(WIN32)
  if(_openssl_arch STREQUAL "arm64")
    set(_openssl_target VC-WIN64-ARM)
  elseif(_openssl_arch STREQUAL "x64")
    set(_openssl_target VC-WIN64A)
  else()
    set(_openssl_target VC-WIN32)
  endif()
  set(_make_command nmake)

  # OpenSSL's assembly code makes cryptographic operations much faster (it uses
  # the AES and SHA instructions of the CPU). On x64 and x86 it requires NASM,
  # which is downloaded if no NASM is specified. On arm64, OpenSSL only has
  # assembly code in its VC-WIN64-CLANGASM-ARM target, which compiles with MSVC
  # and assembles with clang-cl (from the "C++ Clang Compiler for Windows"
  # component of Visual Studio, or from LLVM): if clang-cl is not found then
  # OpenSSL is built without assembly code.
  set(_assembler_dir)
  if(_openssl_arch STREQUAL "arm64")
    find_program(OpenSSL_CLANG_CL_EXECUTABLE clang-cl
      PATHS
        "${CMAKE_GENERATOR_INSTANCE}/VC/Tools/Llvm/ARM64/bin"
        "${CMAKE_GENERATOR_INSTANCE}/VC/Tools/Llvm/x64/bin"
        "$ENV{ProgramFiles}/LLVM/bin"
      DOC "clang-cl executable used for assembling OpenSSL's arm64 assembly code"
      )
    mark_as_advanced(OpenSSL_CLANG_CL_EXECUTABLE)
    if(OpenSSL_CLANG_CL_EXECUTABLE)
      set(_openssl_target VC-WIN64-CLANGASM-ARM)
      get_filename_component(_assembler_dir ${OpenSSL_CLANG_CL_EXECUTABLE} DIRECTORY)
    else()
      message(STATUS "SuperBuild - ${proj}: clang-cl not found, OpenSSL is built without assembly code, "
        "which makes cryptographic operations slower. Install the \"C++ Clang Compiler for Windows\" "
        "component of Visual Studio or set OpenSSL_CLANG_CL_EXECUTABLE.")
      list(APPEND _openssl_options no-asm)
    endif()
  else()
    set(OpenSSL_NASM_EXECUTABLE "" CACHE FILEPATH "NASM executable used for building OpenSSL (NASM is downloaded if not set)")
    mark_as_advanced(OpenSSL_NASM_EXECUTABLE)
    if(OpenSSL_NASM_EXECUTABLE)
      get_filename_component(_assembler_dir ${OpenSSL_NASM_EXECUTABLE} DIRECTORY)
    else()
      # Same NASM package and SHA512 as vcpkg uses, see
      # https://github.com/microsoft/vcpkg/blob/master/scripts/cmake/vcpkg_find_acquire_program(NASM).cmake
      set(_nasm_version "3.01")
      set(_assembler_dir ${CMAKE_BINARY_DIR}/${proj}-nasm)
      ExternalProject_Add(${proj}-nasm
        URL
          https://www.nasm.us/pub/nasm/releasebuilds/${_nasm_version}/win64/nasm-${_nasm_version}-win64.zip
          https://www.nasm.dev/pub/nasm/releasebuilds/${_nasm_version}/win64/nasm-${_nasm_version}-win64.zip
          https://vcpkg.github.io/assets/nasm/nasm-${_nasm_version}-win64.zip
        URL_HASH SHA512=771c238ddb17c98d5736ccaba4ade1d1601d896f09e588489cb43a4f6381bc0ae14d1869f5316fe94f847f54867e65cf12665529b1e7ad88e5e7d3e162719a4f
        DOWNLOAD_DIR ${CMAKE_BINARY_DIR}
        SOURCE_DIR ${_assembler_dir}
        CONFIGURE_COMMAND ""
        BUILD_COMMAND ""
        INSTALL_COMMAND ""
        )
      list(APPEND _tool_dependencies ${proj}-nasm)
    endif()
  endif()
else()
  if(APPLE)
    # If no architecture is specified then OpenSSL detects it
    if(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
      set(_openssl_target darwin64-arm64-cc)
    elseif(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
      set(_openssl_target darwin64-x86_64-cc)
    endif()
  endif()
  get_filename_component(_zlib_library_dir ${ZLIB_LIBRARY} PATH)
  list(APPEND _openssl_options threads zlib
    --with-zlib-lib=${_zlib_library_dir}
    --with-zlib-include=${ZLIB_INCLUDE_DIR}
    )
  set(_make_command make)
endif()

# Environment
set(_env_script ${CMAKE_BINARY_DIR}/${proj}_Env.cmake)
if(WIN32)
  # Compiler options are set by OpenSSL's Configure script for the selected
  # target, therefore only the Visual Studio environment is needed.
  file(WRITE ${_env_script}
"include(\"${Slicer_CMAKE_DIR}/ExternalProjectForNonCMakeProject.cmake\")
set(CMAKE_BINARY_DIR \"${CMAKE_BINARY_DIR}\")
set(ENV{VS_UNICODE_OUTPUT} \"\")
")
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    # nmake and the compiler are not available in the environment of Visual
    # Studio custom build steps. Get the environment of the Visual Studio
    # instance and architecture selected by CMake from vcvarsall.bat.
    if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64)$")
      set(_vcvars_host "arm64")
    else()
      set(_vcvars_host "amd64")
    endif()
    if(_openssl_arch STREQUAL "arm64")
      set(_vcvars_target "arm64")
    elseif(_openssl_arch STREQUAL "x64")
      set(_vcvars_target "amd64")
    else()
      set(_vcvars_target "x86")
    endif()
    if(_vcvars_host STREQUAL _vcvars_target)
      set(_vcvars_arch "${_vcvars_host}")
    else()
      set(_vcvars_arch "${_vcvars_host}_${_vcvars_target}")
    endif()
    set(_vcvars_ver)
    if(CMAKE_VS_PLATFORM_TOOLSET_VERSION)
      set(_vcvars_ver "-vcvars_ver=${CMAKE_VS_PLATFORM_TOOLSET_VERSION}")
    endif()
    file(TO_NATIVE_PATH "${CMAKE_GENERATOR_INSTANCE}/VC/Auxiliary/Build/vcvarsall.bat" _vcvarsall)
    execute_process(
      COMMAND cmd /c call ${_vcvarsall} ${_vcvars_arch} ${_vcvars_ver} >nul 2>nul && set
      OUTPUT_VARIABLE _vcvars_output
      RESULT_VARIABLE _vcvars_result
      )
    if(NOT _vcvars_result EQUAL 0)
      message(FATAL_ERROR "${proj}: '${_vcvarsall} ${_vcvars_arch} ${_vcvars_ver}' failed")
    endif()
    string(REPLACE ";" "|" _vcvars_output "${_vcvars_output}")
    string(REPLACE "\n" ";" _vcvars_lines "${_vcvars_output}")
    foreach(_line IN LISTS _vcvars_lines)
      if(_line MATCHES "^(PATH|INCLUDE|LIB|LIBPATH)=(.*)$")
        set(_name "${CMAKE_MATCH_1}")
        string(REPLACE "|" ";" _value "${CMAKE_MATCH_2}")
        file(TO_CMAKE_PATH "${_value}" _value)
        file(APPEND ${_env_script} "set(ENV{${_name}} \"${_value}\")\n")
      endif()
    endforeach()
  endif()
  if(_assembler_dir)
    # OpenSSL's makefile runs "nasm" or "clang-cl.exe" from PATH
    file(APPEND ${_env_script} "set(ENV{PATH} \"${_assembler_dir};\$ENV{PATH}\")\n")
  endif()
else()
  ExternalProject_Write_SetBuildEnv_Commands(${_env_script})
  file(APPEND ${_env_script}
"#------------------------------------------------------------------------------
# Added by '${CMAKE_CURRENT_LIST_FILE}'
include(\"${Slicer_CMAKE_DIR}/ExternalProjectForNonCMakeProject.cmake\")
set(CMAKE_BINARY_DIR \"${CMAKE_BINARY_DIR}\")
")
  if(APPLE)
    file(APPEND ${_env_script}
"# Allow 'sysctl' executable used in OpenSSL Configure script to be found.
# This is required when building Slicer using a cronjob where the
# default environment is restricted.
set(ENV{PATH} \"/usr/sbin:\$ENV{PATH}\")
")
  endif()
endif()

# Step scripts
set(_configure_args)
foreach(_arg IN ITEMS ${_perl_executable} Configure ${_openssl_target} ${_openssl_options})
  string(APPEND _configure_args " \"${_arg}\"")
endforeach()

set(_configure_script ${CMAKE_BINARY_DIR}/${proj}_configure_step.cmake)
file(WRITE ${_configure_script}
"include(\"${_env_script}\")
set(${proj}_WORKING_DIR \"${EP_SOURCE_DIR}\")
")
if(UNIX AND NOT Slicer_USE_SYSTEM_zlib)
  # OpenSSL links against "libz"
  file(APPEND ${_configure_script}
"ExternalProject_Execute(${proj} \"configure-zlib\" \"${CMAKE_COMMAND}\" -E copy \"${ZLIB_LIBRARY}\" \"${_zlib_library_dir}/libz.a\")
")
endif()
file(APPEND ${_configure_script}
"ExternalProject_Execute(${proj} \"configure\"${_configure_args})
")

set(_build_script ${CMAKE_BINARY_DIR}/${proj}_build_step.cmake)
file(WRITE ${_build_script}
"include(\"${_env_script}\")
set(${proj}_WORKING_DIR \"${EP_SOURCE_DIR}\")
ExternalProject_Execute(${proj} \"build\" ${_make_command} build_libs)
")

set(_install_script ${CMAKE_BINARY_DIR}/${proj}_install_step.cmake)
file(WRITE ${_install_script}
"include(\"${_env_script}\")
set(${proj}_WORKING_DIR \"${EP_SOURCE_DIR}\")
ExternalProject_Execute(${proj} \"install\" ${_make_command} install_dev install_runtime_libs)
")
if(WIN32)
  # Python "_ssl" extension expects "applink.c", which OpenSSL only installs
  # for targets using OPENSSL_USE_APPLINK (not the case for VC-WIN64-ARM).
  file(APPEND ${_install_script}
"file(COPY \"${EP_SOURCE_DIR}/ms/applink.c\" DESTINATION \"${EP_INSTALL_DIR}/include/openssl\")
")
endif()

ExternalProject_Add(${proj}
  ${${proj}_EP_ARGS}
  URL ${_openssl_source_url}
  URL_HASH ${_openssl_source_hash}
  DOWNLOAD_DIR ${CMAKE_BINARY_DIR}
  SOURCE_DIR ${EP_SOURCE_DIR}
  INSTALL_DIR ${EP_INSTALL_DIR}
  BUILD_IN_SOURCE 1
  CONFIGURE_COMMAND ${CMAKE_COMMAND} -P ${_configure_script}
  BUILD_COMMAND ${CMAKE_COMMAND} -P ${_build_script}
  INSTALL_COMMAND ${CMAKE_COMMAND} -P ${_install_script}
  DEPENDS
    ${${proj}_DEPENDENCIES}
    ${_tool_dependencies}
  )

set(OpenSSL_DIR ${EP_INSTALL_DIR})
set(OPENSSL_INCLUDE_DIR "${OpenSSL_DIR}/include")
set(OPENSSL_LIBRARY_DIR "${OpenSSL_DIR}/lib")

if(WIN32)
  set(OPENSSL_EXPORT_LIBRARY_DIR "${OpenSSL_DIR}/bin")
  # OpenSSL exposes a C interface, so the same release-mode libraries can be
  # used in all build configurations.
  set(LIB_EAY_DEBUG "${OPENSSL_LIBRARY_DIR}/libcrypto.lib")
  set(LIB_EAY_RELEASE "${OPENSSL_LIBRARY_DIR}/libcrypto.lib")
  set(SSL_EAY_DEBUG "${OPENSSL_LIBRARY_DIR}/libssl.lib")
  set(SSL_EAY_RELEASE "${OPENSSL_LIBRARY_DIR}/libssl.lib")
else()
  set(OPENSSL_EXPORT_LIBRARY_DIR "${OPENSSL_LIBRARY_DIR}")
  set(OPENSSL_CRYPTO_LIBRARY ${OPENSSL_LIBRARY_DIR}/libcrypto${CMAKE_SHARED_LIBRARY_SUFFIX})
  set(OPENSSL_SSL_LIBRARY ${OPENSSL_LIBRARY_DIR}/libssl${CMAKE_SHARED_LIBRARY_SUFFIX})
endif()
