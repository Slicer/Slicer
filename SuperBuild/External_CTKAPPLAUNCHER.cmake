
if(Slicer_USE_CTKAPPLAUNCHER)

  set(proj CTKAPPLAUNCHER)

  # Sanity checks
  if(DEFINED CTKAPPLAUNCHER_DIR AND NOT EXISTS ${CTKAPPLAUNCHER_DIR})
    message(FATAL_ERROR "CTKAPPLAUNCHER_DIR variable is defined but corresponds to nonexistent directory")
  endif()

  # Set dependency list
  set(${proj}_DEPENDENCIES "")
  if(WIN32)
    set(${proj}_DEPENDENCIES CTKResEdit)
  endif()

  # Include dependent projects if any
  ExternalProject_Include_Dependencies(${proj} PROJECT_VAR proj DEPENDS_VAR ${proj}_DEPENDENCIES)

  if(Slicer_USE_SYSTEM_${proj})
    message(FATAL_ERROR "Enabling Slicer_USE_SYSTEM_${proj} is not supported !")
  endif()

  if(NOT DEFINED CTKAppLauncher_DIR)

    SlicerMacroGetOperatingSystemArchitectureBitness(VAR_PREFIX CTKAPPLAUNCHER)
    if(Slicer_REQUIRED_QT_VERSION VERSION_GREATER_EQUAL "6")
      # Launcher built against static Qt 6. It is released for amd64 and arm64 on all
      # platforms.
      set(launcher_version "0.1.35")
      set(sha256_win-amd64 "6a1f0b6a2ddfe515061e43471c01e3d1373d3e764a64688c9307d81d214a241b")
      set(sha256_win-arm64 "c5c16f6efd26a00b061aca6a2c1798f30bde1d102a68b8bb4e928f62c0f87acf")
      set(sha256_linux-amd64 "0b97f807fa7d5eb29354d1903cf1e24493e77e01db2ff3e739ec43d3059fe41b")
      set(sha256_linux-arm64 "1b0fbe7705a08dbb2f2985e865bbdc7a54e22a6e2fd6525e5e422e1bd43bf106")
      set(sha256_macosx-amd64 "529f9dacb1161c470004c76e538f1d1fcd498450fbf52a21df16ecf775f9bb11")
      set(sha256_macosx-arm64 "d03531e65d978588817fc45553d053f3019b4cc9b3900612a99ec44ebcbc9f85")
    else()
      # Launcher built against static Qt 5. It is only released as an i386 binary for
      # Windows and as amd64 binaries for Linux and macOS, so use these on Windows and
      # macOS regardless of the target architecture.
      set(launcher_version "0.1.34")
      if("${CTKAPPLAUNCHER_OS}" STREQUAL "win")
        set(CTKAPPLAUNCHER_ARCHITECTURE "i386")
      elseif("${CTKAPPLAUNCHER_OS}" STREQUAL "macosx")
        set(CTKAPPLAUNCHER_ARCHITECTURE "amd64")
      endif()
      set(sha256_win-i386 "8b91093a18476749b5687dc433909d61916a9983e832be3fb0a43d494b208924")
      set(sha256_linux-amd64 "e39f82151be485e2e097a254077c4f3b7c962765c0e1564cbc09360355f87b76")
      set(sha256_macosx-amd64 "9d2f08fd68071562b17a2bfc18b6510a2a19596c593bf19deda1a9f1d3038ad0")
    endif()
    set(sha256 "${sha256_${CTKAPPLAUNCHER_OS}-${CTKAPPLAUNCHER_ARCHITECTURE}}")
    if(NOT sha256)
      message(FATAL_ERROR "CTKAppLauncher ${launcher_version} is not available for ${CTKAPPLAUNCHER_OS}-${CTKAPPLAUNCHER_ARCHITECTURE}")
    endif()

    set(EP_BINARY_DIR ${CMAKE_BINARY_DIR}/${proj})

    set(CTKAppLauncherFileName CTKAppLauncher-${launcher_version}-${CTKAPPLAUNCHER_OS}-${CTKAPPLAUNCHER_ARCHITECTURE}.tar.gz)
    ExternalProject_Add(${proj}
      ${${proj}_EP_ARGS}
      URL https://github.com/commontk/AppLauncher/releases/download/v${launcher_version}/${CTKAppLauncherFileName}
      URL_HASH SHA256=${sha256}
      DOWNLOAD_DIR ${CMAKE_BINARY_DIR}
      SOURCE_DIR ${EP_BINARY_DIR}
      BUILD_IN_SOURCE 1
      CONFIGURE_COMMAND ""
      BUILD_COMMAND ""
      INSTALL_COMMAND ""
      DEPENDS
        ${${proj}_DEPENDENCIES}
      )

    # The extracted files keep the time stamps of the archive (see DOWNLOAD_EXTRACT_TIMESTAMP
    # in ExternalProjectDependency.cmake). Update the time stamps of the launcher executables
    # so that they are newer than the launchers configured from a previous version, which are
    # copied again only if the executable they are copied from is newer.
    set(_launcher_executables ${EP_BINARY_DIR}/bin/CTKAppLauncher${CMAKE_EXECUTABLE_SUFFIX})
    if(WIN32)
      list(APPEND _launcher_executables ${EP_BINARY_DIR}/bin/CTKAppLauncherW${CMAKE_EXECUTABLE_SUFFIX})
    endif()
    ExternalProject_Add_Step(${proj} touch_launcher_executables
      COMMAND ${CMAKE_COMMAND} -E touch ${_launcher_executables}
      DEPENDEES download
      DEPENDERS configure
      )

    ExternalProject_GenerateProjectDescription_Step(${proj}
      VERSION ${launcher_version}
      LICENSE_FILES "https://raw.githubusercontent.com/commontk/AppLauncher/v${launcher_version}/LICENSE_Apache_20"
      )

    set(CTKAppLauncher_DIR ${EP_BINARY_DIR})

  else()
    ExternalProject_Add_Empty(${proj} DEPENDS ${${proj}_DEPENDENCIES})
  endif()

  mark_as_superbuild(
    VARS
      CTKAppLauncher_DIR:PATH
    LABELS "FIND_PACKAGE"
    )

endif()
