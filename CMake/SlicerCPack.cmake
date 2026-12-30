
# -------------------------------------------------------------------------
# Disable source generator enabled by default
# -------------------------------------------------------------------------
set(CPACK_SOURCE_TBZ2 OFF CACHE BOOL "Enable to build TBZ2 source packages" FORCE)
set(CPACK_SOURCE_TGZ  OFF CACHE BOOL "Enable to build TGZ source packages" FORCE)
set(CPACK_SOURCE_TZ   OFF CACHE BOOL "Enable to build TZ source packages" FORCE)

# -------------------------------------------------------------------------
# Select generator
# -------------------------------------------------------------------------
if(UNIX)
  if(APPLE)
    if(CPACK_GENERATOR STREQUAL "productbuild")
      set(CPACK_PACKAGING_INSTALL_PREFIX "/Applications")
      set(CPACK_PRODUCTBUILD_IDENTIFIER "${Slicer_MACOSX_BUNDLE_GUI_IDENTIFIER}")
      set(CPACK_COMPONENT_PKG_DISPLAY_NAME "${Slicer_MAIN_PROJECT_APPLICATION_DISPLAY_NAME}")
      set(CPACK_COMPONENT_PKG_REQUIRED ON)
      set(_cpack_pkg_work_dir "${Slicer_BINARY_DIR}/CMake/SlicerCPackMacOSPkg")
      set(CPACK_COMPONENT_PKG_PLIST "${_cpack_pkg_work_dir}/components.plist")
      set(CPACK_PREFLIGHT_PKG_SCRIPT "${Slicer_CMAKE_DIR}/SlicerCPackMacOSPkg/Preinstall.sh")
      set(CPACK_POSTFLIGHT_PKG_SCRIPT "${_cpack_pkg_work_dir}/scripts/postinstall")
      list(APPEND CPACK_PRE_BUILD_SCRIPTS "${Slicer_CMAKE_DIR}/SlicerCPackMacOSPkg.cmake")
      set(CPACK_MODULE_PATH "${Slicer_CMAKE_DIR}/SlicerCPackMacOSPkg;${CMAKE_MODULE_PATH}")
    endif()
    # Use the LZFSE-compressed disk image format (ULFO) instead of the CPack
    # default (UDZO, zlib). LZFSE compresses the application bundle several
    # times faster and produces a slightly smaller image. ULFO images require
    # macOS 10.11 or later to mount, well below the minimum supported version.
    if(NOT DEFINED CPACK_DMG_FORMAT)
      set(CPACK_DMG_FORMAT "ULFO")
    endif()
    # Retry detaching the temporary disk image. CPack does not retry, and the
    # detach fails if another process (e.g Finder in a logged-in GUI session)
    # is still accessing the newly attached volume.
    # Quotes are not used since CPack does not escape them when writing the
    # CPack configuration file, and directories with spaces are not supported.
    if(NOT DEFINED CPACK_COMMAND_HDIUTIL)
      set(CPACK_COMMAND_HDIUTIL "/bin/sh ${Slicer_CMAKE_DIR}/SlicerCPackHdiutil.sh")
    endif()
  else()
    set(CPACK_GENERATOR "TGZ")
  endif()
elseif(WIN32)
  set(CPACK_GENERATOR "NSIS")
endif()

# -------------------------------------------------------------------------
# Install standalone executable and plugins
# -------------------------------------------------------------------------

if(Slicer_USE_PYTHONQT AND NOT Slicer_USE_SYSTEM_python)
  # Python install rules are common to both 'bundled' and 'regular' package
  include(${Slicer_CMAKE_DIR}/SlicerBlockInstallPython.cmake)
endif()

if(NOT Slicer_USE_SYSTEM_QT)
  include(${Slicer_CMAKE_DIR}/SlicerBlockInstallQtTools.cmake)

  set(SlicerBlockInstallQtPlugins_subdirectories
    audio
    imageformats
    printsupport
    # Only the SQLite driver is packaged, which is the only one that Slicer uses
    # (CTK DICOM database). The other drivers of Qt binary distributions depend on
    # libraries that are not part of Qt (for example PostgreSQL client library),
    # so they could not be loaded on other computers and on macOS they could not
    # be embedded in the bundle.
    sqldrivers:qsqlite
    )
    if(Slicer_REQUIRED_QT_VERSION VERSION_GREATER_EQUAL "6")
      list(APPEND SlicerBlockInstallQtPlugins_subdirectories
        tls
        )
    endif()
    if(Slicer_BUILD_WEBENGINE_SUPPORT)
      list(APPEND SlicerBlockInstallQtPlugins_subdirectories
        designer:webengineview
        )
    endif()
    if(APPLE)
      list(APPEND SlicerBlockInstallQtPlugins_subdirectories
        platforms:cocoa
        )
    elseif(UNIX)
      list(APPEND SlicerBlockInstallQtPlugins_subdirectories
        platforms:xcb
        xcbglintegrations:xcb-glx-integration
        )
    elseif(WIN32)
      list(APPEND SlicerBlockInstallQtPlugins_subdirectories
        platforms:windows
        )
    endif()
  include(${Slicer_CMAKE_DIR}/SlicerBlockInstallQtPlugins.cmake)
endif()

if(Slicer_BUILD_DICOM_SUPPORT AND NOT Slicer_USE_SYSTEM_DCMTK)
  include(${Slicer_CMAKE_DIR}/SlicerBlockInstallDCMTKApps.cmake)
endif()

# Install Qt designer launcher
if(Slicer_BUILD_QT_DESIGNER_PLUGINS)
  set(executablename "SlicerDesigner")
  set(build_designer_executable "${QT_BINARY_DIR}/designer${CMAKE_EXECUTABLE_SUFFIX}")
  if(APPLE)
    set(build_designer_executable "${QT_BINARY_DIR}/Designer.app/Contents/MacOS/designer")
  endif()
  set(installed_designer_executable "designer-real${CMAKE_EXECUTABLE_SUFFIX}")
  set(installed_designer_subdir ".")
  if(APPLE)
    set(installed_designer_executable "Designer")
    set(installed_designer_subdir "Designer.app/Contents/MacOS")
  endif()
  # Ensure directory exists at configuration time
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/${Slicer_BIN_DIR})
  # Configure designer launcher
  find_package(CTKAppLauncher REQUIRED)
  ctkAppLauncherConfigureForExecutable(
    APPLICATION_NAME ${executablename}
    SPLASHSCREEN_DISABLED
    # Additional settings exclude groups
    ADDITIONAL_SETTINGS_EXCLUDE_GROUPS "General,Application,ExtraApplicationToLaunch"
    # Launcher settings specific to build tree
    APPLICATION_EXECUTABLE ${build_designer_executable}
    DESTINATION_DIR ${CMAKE_BINARY_DIR}/${Slicer_BIN_DIR}
    ADDITIONAL_SETTINGS_FILEPATH_BUILD "${Slicer_BINARY_DIR}/${Slicer_MAIN_PROJECT_APPLICATION_NAME}LauncherSettings.ini"
    # Launcher settings specific to install tree
    APPLICATION_INSTALL_EXECUTABLE_NAME "${installed_designer_executable}"
    APPLICATION_INSTALL_SUBDIR "${installed_designer_subdir}"
    ADDITIONAL_SETTINGS_FILEPATH_INSTALLED "<APPLAUNCHER_SETTINGS_DIR>/${Slicer_MAIN_PROJECT_APPLICATION_NAME}LauncherSettings.ini"
    )
  # Install designer launcher settings
  install(
    FILES ${CMAKE_BINARY_DIR}/${Slicer_BIN_DIR}/${executablename}LauncherSettingsToInstall.ini
    DESTINATION ${Slicer_INSTALL_BIN_DIR}
    RENAME ${executablename}LauncherSettings.ini
    COMPONENT Runtime
    )
  # Install designer launcher
  set(_launcher CTKAppLauncher)
  if(Slicer_BUILD_WIN32_CONSOLE)
    set(_launcher CTKAppLauncherW)
  endif()
  install(
    PROGRAMS ${CTKAppLauncher_DIR}/bin/${_launcher}${CMAKE_EXECUTABLE_SUFFIX}
    DESTINATION ${Slicer_INSTALL_BIN_DIR}
    RENAME ${executablename}${CMAKE_EXECUTABLE_SUFFIX}
    COMPONENT Runtime
    )
endif()

# -------------------------------------------------------------------------
# Update CPACK_INSTALL_CMAKE_PROJECTS
# -------------------------------------------------------------------------
set(CPACK_INSTALL_CMAKE_PROJECTS)
set(_cpack_install_subdir "/")
if(APPLE AND CPACK_GENERATOR STREQUAL "productbuild")
  set(_cpack_install_subdir "/pkg")
endif()

# Ensure external project associated with bundled extensions are packaged
# On macOS this raw multi-project install is not used: SlicerCPackBundleFixup's
# dependency-closure script is the sole mechanisum embedding needed dylibgs into
# the .app, and installing here too just leaves a stray copy beside the bundle.
if(NOT APPLE)
  foreach(extension_name ${Slicer_BUNDLED_EXTENSION_NAMES})
    if(DEFINED "${extension_name}_CPACK_INSTALL_CMAKE_PROJECTS")
      set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${${extension_name}_CPACK_INSTALL_CMAKE_PROJECTS}")
    endif()
  endforeach()
endif()

# Install CTK Apps and Plugins (PythonQt modules, QtDesigner plugins ...)
if(NOT "${CTK_DIR}" STREQUAL "" AND EXISTS "${CTK_DIR}/CTK-build/CMakeCache.txt")
  set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${CTK_DIR}/CTK-build;CTK;RuntimeApplications;${_cpack_install_subdir}")
  set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${CTK_DIR}/CTK-build;CTK;RuntimePlugins;${_cpack_install_subdir}")
endif()

if(NOT APPLE)
  if(NOT Slicer_USE_SYSTEM_QT)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallQt.cmake)
  endif()
  if(Slicer_BUILD_DICOM_SUPPORT AND NOT Slicer_USE_SYSTEM_DCMTK)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallDCMTKLibs.cmake)
  endif()
  if(Slicer_USE_PYTHONQT AND NOT Slicer_USE_SYSTEM_CTK)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallPythonQt.cmake)
  endif()
  if(Slicer_USE_PYTHONQT_WITH_OPENSSL AND NOT Slicer_USE_SYSTEM_OpenSSL)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallOpenSSL.cmake)
  endif()
  if(Slicer_USE_TBB AND NOT Slicer_USE_SYSTEM_TBB)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallTBB.cmake)
  endif()
  if(Slicer_USE_QtTesting AND NOT Slicer_USE_SYSTEM_CTK)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallQtTesting.cmake)
  endif()
  if(NOT Slicer_USE_SYSTEM_LibArchive)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallLibArchive.cmake)
  endif()
  if(Slicer_BUILD_DICOM_SUPPORT AND NOT Slicer_USE_SYSTEM_OpenJPEG)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallOpenJPEG.cmake)
  endif()
  # XXX Note that installation of OpenMP libraries is available only
  #     when using msvc compiler.
  if(NOT DEFINED CMAKE_INSTALL_OPENMP_LIBRARIES)
    set(CMAKE_INSTALL_OPENMP_LIBRARIES ON)
  endif()
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT "RuntimeLibraries")
  include(InstallRequiredSystemLibraries)

  include(${Slicer_CMAKE_DIR}/SlicerBlockInstallCMakeProjects.cmake)

else()

  #------------------------------------------------------------------------------
  # macOS specific configuration used by the "fixup" script
  #------------------------------------------------------------------------------
  if(Slicer_USE_PYTHONQT)
    include(${Slicer_CMAKE_DIR}/SlicerBlockInstallExternalPythonModules.cmake)
  endif()

  # Calling find_package will ensure the *_LIBRARY_DIRS expected by the fixup script are set.
  find_package(SlicerExecutionModel REQUIRED)
  set(VTK_LIBRARY_DIRS "${VTK_DIR}/lib")

  # Get Qt root directory
  get_property(_filepath TARGET "Qt${CTK_QT_VERSION}::Core" PROPERTY LOCATION_RELEASE)
  if(APPLE)
    # On macOS, Qt::Core lives inside a framework. Two possible layouts:
    #   Qt5: .../lib/QtCore.framework/QtCore          (symlink → Versions/N/QtCore)
    #   Qt6: .../lib/QtCore.framework/Versions/A/QtCore  (versioned path)
    # Strip everything from the framework name onward to get the lib directory.
    string(REGEX REPLACE "/Qt[^/]+\\.framework.*" "" qt_root_dir "${_filepath}")
  else()
    get_filename_component(_dir ${_filepath} PATH)
    set(qt_root_dir "${_dir}/..")
  endif()

  #------------------------------------------------------------------------------
  # <ExtensionName>_FIXUP_BUNDLE_CANDIDATES_PATTERNS
  #------------------------------------------------------------------------------

  #
  # Extensions can define this variable in their CMakeLists.txt to specify
  # additional glob patterns used by the "fixup" script to locate libraries
  # that should be processed (e.g., to update rpaths or install names).
  #
  # The variable must be set as a CACHE entry to be visible during packaging.
  # Each pattern should be relative to the extension’s install prefix.
  #

  set(dollar "$")
  set(ext_dir "${dollar}{CMAKE_INSTALL_PREFIX}")

  set(EXTENSION_FIXUP_BUNDLE_CANDIDATES_PATTERNS)

  foreach(project ${Slicer_BUNDLED_EXTENSION_NAMES})
    if(DEFINED ${project}_FIXUP_BUNDLE_CANDIDATES_PATTERNS)
      foreach(candidates_pattern IN LISTS ${project}_FIXUP_BUNDLE_CANDIDATES_PATTERNS)
        message(STATUS "[${project}] Using fixup candidates pattern [${candidates_pattern}]")
        set(candidates_pattern "${ext_dir}/${candidates_pattern}")
        list(APPEND EXTENSION_FIXUP_BUNDLE_CANDIDATES_PATTERNS ${candidates_pattern})
      endforeach()
    endif()
  endforeach()

  #------------------------------------------------------------------------------
  # <ExtensionName>_FIXUP_BUNDLE_EMBEDDED_PATH_OVERRIDES
  #------------------------------------------------------------------------------

  #
  # Extensions can define this variable in their CMakeLists.txt to override
  # how the `install_name_tool` sets the install name (`id`) and resolves
  # references (`@rpath`) for libraries or executables.
  #
  # The value should be a list of entries in the format:
  #
  #   "<regex>|<relative_path>"
  #
  # - <regex>: A regular expression used to match a given library or executable path.
  # - <relative_path>: The relative destination path under the bundle, used both
  #   to compute the relocated path and to define the corresponding `@rpath` entry.
  #
  # The relocation behavior is context-aware: it takes into account whether the
  # fixup is happening as part of the application or extension packaging process.
  #
  # This variable must be set as a CACHE entry to be picked up during packaging.

  set(EXTENSION_FIXUP_BUNDLE_EMBEDDED_PATH_OVERRIDES)

  foreach(project ${Slicer_BUNDLED_EXTENSION_NAMES})
    if(DEFINED ${project}_FIXUP_BUNDLE_EMBEDDED_PATH_OVERRIDES)
      foreach(embedded_path_override IN LISTS ${project}_FIXUP_BUNDLE_EMBEDDED_PATH_OVERRIDES)
        message(STATUS "[${project}] Using fixup embedded path override [${embedded_path_override}]")
        list(APPEND EXTENSION_FIXUP_BUNDLE_EMBEDDED_PATH_OVERRIDES ${embedded_path_override})
      endforeach()
    endif()
  endforeach()

  #------------------------------------------------------------------------------
  # <ExtensionName>_FIXUP_BUNDLE_LIBRARY_DIRECTORIES
  #------------------------------------------------------------------------------

  #
  # Setting this variable in the CMakeLists.txt of an extension allows to update
  # the list of directories used by the "fixup" script to look up libraries
  # that should be copied into the Slicer package when the extension is bundled.
  #
  # To ensure the extension can be bundled, the variable should be set as a CACHE
  # variable.
  #

  set(EXTENSION_BUNDLE_FIXUP_LIBRARY_DIRECTORIES)
  foreach(project ${Slicer_BUNDLED_EXTENSION_NAMES})
    if(DEFINED ${project}_FIXUP_BUNDLE_LIBRARY_DIRECTORIES)
      # Exclude system directories.
      foreach(lib_path IN LISTS ${project}_FIXUP_BUNDLE_LIBRARY_DIRECTORIES)
        if(lib_path MATCHES "^(/lib|/lib32|/libx32|/lib64|/usr/lib|/usr/lib32|/usr/libx32|/usr/lib64|/usr/X11R6|/usr/bin)"
            OR lib_path MATCHES "^(/System/Library|/usr/lib)")
          continue()
        endif()
        message(STATUS "[${project}] Using fixup library directory [${lib_path}]")
        list(APPEND EXTENSION_BUNDLE_FIXUP_LIBRARY_DIRECTORIES ${lib_path})
      endforeach()
    endif()
  endforeach()

  #------------------------------------------------------------------------------
  # Configure "fixup" script
  #------------------------------------------------------------------------------
  set(fixup_path @rpath)
  set(slicer_cpack_bundle_fixup_directory ${Slicer_BINARY_DIR}/CMake/SlicerCPackBundleFixup)
  configure_file(
    "${Slicer_SOURCE_DIR}/CMake/SlicerCPackBundleFixup.cmake.in"
    "${slicer_cpack_bundle_fixup_directory}/SlicerCPackBundleFixup.cmake"
    @ONLY)
  # HACK - For a given directory, "install(SCRIPT ...)" rule will be evaluated first,
  #        let's make sure the following install rule is evaluated within its own directory.
  #        Otherwise, the associated script will be executed before any other relevant install rules.
  set(_cpack_fixup_component Runtime)
  if(CPACK_GENERATOR STREQUAL "productbuild")
    set(_cpack_fixup_component pkg)
  endif()
  file(WRITE ${slicer_cpack_bundle_fixup_directory}/CMakeLists.txt
    "install(SCRIPT \"${slicer_cpack_bundle_fixup_directory}/SlicerCPackBundleFixup.cmake\" COMPONENT ${_cpack_fixup_component})")
  add_subdirectory(${slicer_cpack_bundle_fixup_directory} ${slicer_cpack_bundle_fixup_directory}-binary)

endif()

include(${Slicer_CMAKE_DIR}/SlicerBlockInstallExtensionPackages.cmake)

# -------------------------------------------------------------------------
# Update CPACK_INSTALL_CMAKE_PROJECTS
# -------------------------------------------------------------------------

# Install additional projects if any, but also do a find_package to load CPACK
# variables of the Slicer_MAIN_PROJECT if different from SlicerApp
set(additional_projects ${Slicer_ADDITIONAL_DEPENDENCIES} ${Slicer_ADDITIONAL_PROJECTS})
foreach(additional_project ${additional_projects})
  if(NOT Slicer_USE_SYSTEM_${additional_project})
    find_package(${additional_project} QUIET)
    if(${additional_project}_FOUND)
      if(${additional_project}_USE_FILE)
        include(${${additional_project}_USE_FILE})
      endif()
      if(NOT APPLE)
        if(DEFINED ${additional_project}_CPACK_INSTALL_CMAKE_PROJECTS)
          set(CPACK_INSTALL_CMAKE_PROJECTS
            "${CPACK_INSTALL_CMAKE_PROJECTS};${${additional_project}_CPACK_INSTALL_CMAKE_PROJECTS}")
        endif()
      endif()
    endif()
  endif()
endforeach()

# Install Slicer
set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${Slicer_BINARY_DIR};Slicer;RuntimeLibraries;${_cpack_install_subdir}")
set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${Slicer_BINARY_DIR};Slicer;RuntimePlugins;${_cpack_install_subdir}")
if(NOT Slicer_INSTALL_NO_DEVELOPMENT)
  set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${Slicer_BINARY_DIR};Slicer;Development;${_cpack_install_subdir}")
endif()

# Install all bundle files before running the fixup script.
set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${Slicer_BINARY_DIR};Slicer;Runtime;${_cpack_install_subdir}")
if(APPLE AND CPACK_GENERATOR STREQUAL "productbuild")
  # Register one productbuild component and run its fixup after staging.
  set(CPACK_INSTALL_CMAKE_PROJECTS "${CPACK_INSTALL_CMAKE_PROJECTS};${Slicer_BINARY_DIR};Slicer;ALL;/")
endif()

# -------------------------------------------------------------------------
# Define helper macros and functions
# -------------------------------------------------------------------------
function(slicer_verbose_set varname)
  message(STATUS "Setting ${varname} to '${ARGN}'")
  set(${varname} "${ARGN}" PARENT_SCOPE)
endfunction()

# Convenience variable used below: This is the name of the application (e.g Slicer)
# whereas Slicer_MAIN_PROJECT is the application project name (e.g SlicerApp, AwesomeApp, ...)
set(app_name ${${Slicer_MAIN_PROJECT}_APPLICATION_NAME})

macro(slicer_cpack_set varname)
  if(DEFINED ${app_name}_${varname})
    slicer_verbose_set(${varname} ${${app_name}_${varname}})
  elseif(DEFINED Slicer_${varname})
    slicer_verbose_set(${varname} ${Slicer_${varname}})
  else()
    if(NOT "Slicer" STREQUAL "${app_name}")
      set(_error_msg "Neither Slicer_${varname} or ${app_name}_${varname} are defined.")
    else()
      set(_error_msg "${app_name}_${varname} is not defined")
    endif()
    message(FATAL_ERROR "Failed to set variable ${varname}. ${_error_msg}")
  endif()
endmacro()

# -------------------------------------------------------------------------
# Common package properties
# -------------------------------------------------------------------------
if(APPLE AND CPACK_GENERATOR STREQUAL "productbuild")
  set(CPACK_MONOLITHIC_INSTALL OFF)
  set(CPACK_COMPONENTS_ALL pkg)
else()
  set(CPACK_MONOLITHIC_INSTALL ON)
endif()
if(UNIX AND NOT APPLE AND "${CMAKE_BUILD_TYPE}" STREQUAL "Release")
  # Reduce package size stripping symbols from the regular symbol table
  # for ELF libraries and executables.
  # See also use of slicerInstallLibrary() and slicerStripInstalledLibrary() functions
  set(CPACK_STRIP_FILES 1)
endif()

set(${app_name}_CPACK_PACKAGE_NAME ${app_name})
slicer_cpack_set("CPACK_PACKAGE_NAME")

set(Slicer_CPACK_PACKAGE_VENDOR ${Slicer_ORGANIZATION_NAME})
slicer_cpack_set("CPACK_PACKAGE_VENDOR")

set(Slicer_CPACK_PACKAGE_VERSION_MAJOR "${Slicer_VERSION_MAJOR}")
set(${app_name}_CPACK_PACKAGE_VERSION_MAJOR ${Slicer_MAIN_PROJECT_VERSION_MAJOR})
slicer_cpack_set("CPACK_PACKAGE_VERSION_MAJOR")

set(Slicer_CPACK_PACKAGE_VERSION_MINOR "${Slicer_VERSION_MINOR}")
set(${app_name}_CPACK_PACKAGE_VERSION_MINOR ${Slicer_MAIN_PROJECT_VERSION_MINOR})
slicer_cpack_set("CPACK_PACKAGE_VERSION_MINOR")

set(Slicer_CPACK_PACKAGE_VERSION_PATCH "${Slicer_VERSION_PATCH}")
set(${app_name}_CPACK_PACKAGE_VERSION_PATCH ${Slicer_MAIN_PROJECT_VERSION_PATCH})
slicer_cpack_set("CPACK_PACKAGE_VERSION_PATCH")

set(Slicer_CPACK_PACKAGE_VERSION "${Slicer_VERSION_FULL}")
set(${app_name}_CPACK_PACKAGE_VERSION ${Slicer_MAIN_PROJECT_VERSION_FULL})
slicer_cpack_set("CPACK_PACKAGE_VERSION")

set(CPACK_SYSTEM_NAME "${Slicer_OS}-${Slicer_ARCHITECTURE}")

set(Slicer_CPACK_PACKAGE_INSTALL_DIRECTORY "${Slicer_MAIN_PROJECT_APPLICATION_DISPLAY_NAME} ${CPACK_PACKAGE_VERSION}")
slicer_cpack_set("CPACK_PACKAGE_INSTALL_DIRECTORY")

#
# The following global properties are defined in Applications/<main_application_name>/slicer-application-properties.cmake
#

get_property(${app_name}_CPACK_PACKAGE_DESCRIPTION_FILE GLOBAL PROPERTY ${app_name}_DESCRIPTION_FILE)
slicer_cpack_set("CPACK_PACKAGE_DESCRIPTION_FILE")

get_property(${app_name}_CPACK_RESOURCE_FILE_LICENSE GLOBAL PROPERTY ${app_name}_LICENSE_FILE)
slicer_cpack_set("CPACK_RESOURCE_FILE_LICENSE")

get_property(${app_name}_CPACK_PACKAGE_DESCRIPTION_SUMMARY GLOBAL PROPERTY ${app_name}_DESCRIPTION_SUMMARY)
slicer_cpack_set("CPACK_PACKAGE_DESCRIPTION_SUMMARY")

get_property(${app_name}_CPACK_PACKAGE_ICON GLOBAL PROPERTY ${app_name}_APPLE_ICON_FILE)
if(APPLE)
  slicer_cpack_set("CPACK_PACKAGE_ICON")
endif()

# -------------------------------------------------------------------------
# NSIS package properties
# -------------------------------------------------------------------------
if(CPACK_GENERATOR STREQUAL "NSIS")

  # Conditionally set the variable so that a different value
  # can be passed to the inner build (usually done by a custom
  # application).
  if(NOT DEFINED Slicer_CPACK_NSIS_INSTALL_SUBDIRECTORY)
    set(Slicer_CPACK_NSIS_INSTALL_SUBDIRECTORY "")
  endif()
  slicer_cpack_set("CPACK_NSIS_INSTALL_SUBDIRECTORY")

  set(_nsis_install_root "${Slicer_CPACK_NSIS_INSTALL_ROOT}")

  # Use ManifestDPIAware to improve appearance of installer
  set(CPACK_NSIS_MANIFEST_DPI_AWARE True)

  # Use ManifestLongPathAware to support packaging of application where an install prefix like the following
  # would lead to paths having their length beyond the 260 characters limit:
  # "C:/path/to/Slicer-build/_CPack_Packages/win-amd64/NSIS/<Slicer_MAIN_PROJECT>-X.Y.Z-YYYY-MM-DD-win-amd64"
  string(APPEND CPACK_NSIS_DEFINES "\n  ;Use ManifestLongPathAware to support longer install prefix")
  string(APPEND CPACK_NSIS_DEFINES "\n  ManifestLongPathAware true\n")

  if (NOT Slicer_CPACK_NSIS_INSTALL_REQUIRES_ADMIN_ACCOUNT)
    # Install as regular user (UAC dialog will not be shown).
    string(APPEND CPACK_NSIS_DEFINES "\n  ;Install as regular user (UAC dialog will not be shown).")
    string(APPEND CPACK_NSIS_DEFINES "\n  RequestExecutionLevel user")
  endif()

  # Installers for 32- vs. 64-bit CMake:
  #  - "NSIS package/display name" (text used in the installer GUI)
  #  - Registry key used to store info about the installation

  if(CMAKE_CL_64)
    slicer_verbose_set(CPACK_NSIS_PACKAGE_NAME "${CPACK_PACKAGE_INSTALL_DIRECTORY}")
    slicer_verbose_set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "${CPACK_PACKAGE_INSTALL_DIRECTORY} (Win64)")
  else()
    slicer_verbose_set(CPACK_NSIS_PACKAGE_NAME "${CPACK_PACKAGE_INSTALL_DIRECTORY} (Win32)")
    slicer_verbose_set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "${CPACK_PACKAGE_INSTALL_DIRECTORY}")
  endif()

  if(NOT CPACK_NSIS_INSTALL_SUBDIRECTORY STREQUAL "")
    set(_nsis_install_root "${_nsis_install_root}/${CPACK_NSIS_INSTALL_SUBDIRECTORY}")
  endif()
  string(REPLACE "/" "\\\\" _nsis_install_root "${_nsis_install_root}")
  slicer_verbose_set(CPACK_NSIS_INSTALL_ROOT ${_nsis_install_root})

  # Slicer does *NOT* require setting the windows path
  set(CPACK_NSIS_MODIFY_PATH OFF)

  # An empty application name would make the registry paths generated below
  # (file associations, GPU preference) refer to their parent key, and the
  # uninstaller would then recursively delete unrelated registry entries.
  # See https://github.com/Slicer/Slicer/issues/9383
  if("${Slicer_MAIN_PROJECT_APPLICATION_NAME}" STREQUAL "")
    message(FATAL_ERROR "Slicer_MAIN_PROJECT_APPLICATION_NAME must not be empty when generating an NSIS package")
  endif()
  set(APPLICATION_NAME "${Slicer_MAIN_PROJECT_APPLICATION_NAME}")
  set(EXECUTABLE_NAME "${Slicer_MAIN_PROJECT_APPLICATION_NAME}")

  # ProgID used to register file associations and the URL protocol.
  # It is defined as an NSIS constant (instead of being expanded by CMake directly
  # into the registry commands below) so that the NSIS compiler fails if the name
  # is empty: an empty name would make the uninstaller delete the whole
  # SOFTWARE\Classes registry key.
  string(APPEND CPACK_NSIS_DEFINES "\n  ;ProgID used for file associations (must not be empty)")
  string(APPEND CPACK_NSIS_DEFINES "\n  !define SLICER_FILE_ASSOCIATION_PROGID \\\"${APPLICATION_NAME}\\\"")
  string(APPEND CPACK_NSIS_DEFINES "\n  !if \\\"\\\${SLICER_FILE_ASSOCIATION_PROGID}\\\" == \\\"\\\"")
  string(APPEND CPACK_NSIS_DEFINES "\n    !error \\\"SLICER_FILE_ASSOCIATION_PROGID must not be empty: the uninstaller would delete the whole Classes registry key\\\"")
  string(APPEND CPACK_NSIS_DEFINES "\n  !endif\n")
  # Reference to the NSIS constant, escaped so that it is expanded by the NSIS
  # compiler and not by CPack.
  set(_file_association_progid "\\\${SLICER_FILE_ASSOCIATION_PROGID}")

  # Set application name used to create Start Menu shortcuts
  set(CPACK_NSIS_DISPLAY_NAME "${Slicer_MAIN_PROJECT_APPLICATION_DISPLAY_NAME} ${CPACK_PACKAGE_VERSION}")
  slicer_verbose_set(CPACK_PACKAGE_EXECUTABLES "..\\\\${EXECUTABLE_NAME}" "${CPACK_NSIS_DISPLAY_NAME}")

  get_property(${app_name}_CPACK_NSIS_MUI_ICON GLOBAL PROPERTY ${app_name}_WIN_ICON_FILE)
  slicer_cpack_set("CPACK_NSIS_MUI_ICON")
  slicer_verbose_set(CPACK_NSIS_INSTALLED_ICON_NAME "${EXECUTABLE_NAME}.exe")
  slicer_verbose_set(CPACK_NSIS_MUI_FINISHPAGE_RUN "../${EXECUTABLE_NAME}.exe")
  set(CPACK_NSIS_BRANDING_TEXT " ")

  # Header
  if(EXISTS "${Slicer_CPACK_NSIS_INSTALLER_HEADER_FILE}")
    string(REPLACE "/" "\\\\" _nsis_installer_file ${Slicer_CPACK_NSIS_INSTALLER_HEADER_FILE})
    slicer_verbose_set(CPACK_NSIS_MUI_HEADERIMAGE "${_nsis_installer_file}")
  endif()

  # Welcome
  if(EXISTS "${Slicer_CPACK_NSIS_INSTALLER_WELCOME_FILE}")
    string(REPLACE "/" "\\\\" _nsis_installer_file ${Slicer_CPACK_NSIS_INSTALLER_WELCOME_FILE})
    slicer_verbose_set(CPACK_NSIS_MUI_WELCOMEFINISHPAGE_BITMAP "${_nsis_installer_file}")
  endif()

  # Unwelcome
  if(EXISTS "${Slicer_CPACK_NSIS_INSTALLER_UNWELCOME_FILE}")
    string(REPLACE "/" "\\\\" _nsis_installer_file ${Slicer_CPACK_NSIS_INSTALLER_UNWELCOME_FILE})
    slicer_verbose_set(CPACK_NSIS_MUI_UNWELCOMEFINISHPAGE_BITMAP "${_nsis_installer_file}")
  endif()

  set(CPACK_NSIS_WELCOME_TITLE "Welcome to the ${CPACK_NSIS_DISPLAY_NAME} Setup Wizard")
  set(CPACK_NSIS_WELCOME_TITLE_3LINES True)
  set(CPACK_NSIS_FINISH_TITLE "Completed the ${CPACK_NSIS_DISPLAY_NAME} Setup Wizard")
  set(CPACK_NSIS_FINISH_TITLE_3LINES True)

  # -------------------------------------------------------------------------
  # Graphics Preference
  # -------------------------------------------------------------------------
  # Windows Settings -> System -> Display -> Graphics
  # This area has options for setting custom graphics settings for an individual app with the following options:
  # GpuPreference=0 -> "Let Windows Decide (default)"
  # GpuPreference=1 -> "Power Saving" - uses integrated graphics
  # GpuPreference=2 -> "High Performance" - uses discrete graphics
  # Note: This is a user setting that has to be applied at the HKCU (HKEY_CURRENT_USER) level and cannot be set at the HKLM (HKEY_LOCAL_MACHINE) level
  set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
"WriteRegStr HKCU \\\"SOFTWARE\\\\Microsoft\\\\DirectX\\\\UserGpuPreferences\\\" \\\"$INSTDIR\\\\bin\\\\${EXECUTABLE_NAME}App-real.exe\\\" \\\"GpuPreference=2;\\\"
")
  set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS
"DeleteRegValue HKCU \\\"SOFTWARE\\\\Microsoft\\\\DirectX\\\\UserGpuPreferences\\\" \\\"$INSTDIR\\\\bin\\\\${EXECUTABLE_NAME}App-real.exe\\\"
")

  # -------------------------------------------------------------------------
  # Uninstall guard
  # -------------------------------------------------------------------------
  # The uninstallers of 3D Slicer releases from 5.9.0-2025-09-18 up to 5.13.0-2026-09-04
  # recursively delete the whole HKCU\Software\Classes registry key (see
  # https://github.com/Slicer/Slicer/issues/9383). The installer adds a registry key that
  # sorts before all other keys and cannot be deleted, which makes these uninstallers
  # stop before they can do any damage. The key is intentionally not removed by the
  # uninstaller, since it protects against uninstallers of other (older) installations.
  # The script is extracted to the temporary plugins directory of the installer, which
  # is deleted when the installer exits.
  string(REPLACE "/" "\\\\" _uninstall_guard_script "${Slicer_SOURCE_DIR}/CMake/SlicerUninstallGuard.ps1")
  set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
    "${CPACK_NSIS_EXTRA_INSTALL_COMMANDS}
DetailPrint \\\"Adding Slicer Uninstall Guard registry key\\\"
InitPluginsDir
File \\\"/oname=$PLUGINSDIR\\\\SlicerUninstallGuard.ps1\\\" \\\"${_uninstall_guard_script}\\\"
nsExec::ExecToLog 'powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \\\"$PLUGINSDIR\\\\SlicerUninstallGuard.ps1\\\"'
Pop $0
")

  # -------------------------------------------------------------------------
  # URL protocol
  # -------------------------------------------------------------------------
  # Register the ProgID and its open command. The ProgID is the URL protocol handler
  # (for example, slicer://...) and the file extensions below are associated with it.
  # It is registered even if no file extensions are associated, so that the URL
  # protocol keeps working.
  set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
    "${CPACK_NSIS_EXTRA_INSTALL_COMMANDS}
WriteRegStr SHCTX \\\"SOFTWARE\\\\Classes\\\\${_file_association_progid}\\\" \\\"\\\" \\\"${Slicer_MAIN_PROJECT_APPLICATION_DISPLAY_NAME} supported file\\\"
WriteRegStr SHCTX \\\"SOFTWARE\\\\Classes\\\\${_file_association_progid}\\\" \\\"URL Protocol\\\" \\\"\\\"
WriteRegStr SHCTX \\\"SOFTWARE\\\\Classes\\\\${_file_association_progid}\\\\shell\\\\open\\\\command\\\" \
\\\"\\\" \\\"$\\\\\\\"$INSTDIR\\\\${EXECUTABLE_NAME}.exe$\\\\\\\" $\\\\\\\"%1$\\\\\\\"\\\"
")
  set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "${CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS}
DeleteRegKey SHCTX \\\"SOFTWARE\\\\Classes\\\\${_file_association_progid}\\\"
")

  # -------------------------------------------------------------------------
  # File extensions
  # -------------------------------------------------------------------------
  # The entries are checked where the option is defined (SlicerApplicationOptions.cmake),
  # so each one is a plain file extension.
  set(FILE_EXTENSIONS ${Slicer_FILE_ASSOCIATION_EXTENSIONS})
  if(FILE_EXTENSIONS)
    # NSIS versions older than 3.06 delete a key that still has values even when
    # /ifempty is specified, which would remove associations that other applications made.
    string(APPEND CPACK_NSIS_DEFINES "\n  ;DeleteRegKey /ifempty must also check for values")
    string(APPEND CPACK_NSIS_DEFINES "\n  !if \\\${NSIS_PACKEDVERSION} < 0x03006000")
    string(APPEND CPACK_NSIS_DEFINES "\n    !error \\\"NSIS 3.06 or later is required to uninstall file associations safely\\\"")
    string(APPEND CPACK_NSIS_DEFINES "\n  !endif\n")
    # Associate each file extension with the ProgID
    foreach(ext ${FILE_EXTENSIONS})
      string(LENGTH "${ext}" len)
      math(EXPR len_m1 "${len} - 1")
      string(SUBSTRING "${ext}" 1 ${len_m1} ext_wo_dot)
      set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
        "${CPACK_NSIS_EXTRA_INSTALL_COMMANDS}
WriteRegStr SHCTX \\\"SOFTWARE\\\\Classes\\\\${ext}\\\" \\\"\\\" \\\"${_file_association_progid}\\\"
WriteRegStr SHCTX \\\"SOFTWARE\\\\Classes\\\\${ext}\\\" \\\"Content Type\\\" \\\"application/x-${ext_wo_dot}\\\"
")
      # Another application may have associated the same extension since installation, so
      # only remove the values that still hold what this installer wrote, and remove the
      # key only if nothing else is left in it.
      set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "${CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS}
Push $0
ReadRegStr $0 SHCTX \\\"SOFTWARE\\\\Classes\\\\${ext}\\\" \\\"\\\"
StrCmp $0 \\\"${_file_association_progid}\\\" 0 +2
DeleteRegValue SHCTX \\\"SOFTWARE\\\\Classes\\\\${ext}\\\" \\\"\\\"
ReadRegStr $0 SHCTX \\\"SOFTWARE\\\\Classes\\\\${ext}\\\" \\\"Content Type\\\"
StrCmp $0 \\\"application/x-${ext_wo_dot}\\\" 0 +2
DeleteRegValue SHCTX \\\"SOFTWARE\\\\Classes\\\\${ext}\\\" \\\"Content Type\\\"
DeleteRegKey /ifempty SHCTX \\\"SOFTWARE\\\\Classes\\\\${ext}\\\"
Pop $0
")
    endforeach()
  endif()

endif()

# CPack replaces CPACK_GENERATOR while configuring the source package.
set(_binary_package_generator "${CPACK_GENERATOR}")
include(CPack)

# -------------------------------------------------------------------------
# macOS: 'packageverify' convenience target
# -------------------------------------------------------------------------
# Add a 'packageverify' target that checks whether the already-built application
# bundle is self-contained by running SlicerCPackBundleVerify.cmake on the bundle
# staged by CPack. It does NOT (re)build the package; run 'make package' first.
# This avoids having to locate the staged bundle and pass the required variable
# by hand.
if(APPLE)

  # Directory where CPack stages the packaged bundle:
  #   <build>/_CPack_Packages/<system>/<generator>/<package-file-name>/<app>.app
  # The productbuild generator adds pkg/Applications before the bundle.
  # The <system> component is built directly from Slicer_OS/Slicer_ARCHITECTURE
  # rather than from CPACK_SYSTEM_NAME, since including CPack repurposes the
  # CPACK_SYSTEM_NAME and CPACK_PACKAGE_FILE_NAME variables for the source
  # package. The <package-file-name> and bundle name embed a build date and are
  # discovered by the verify script, so only the generator directory is passed.
  set(_packageverify_dir
    "${CMAKE_BINARY_DIR}/_CPack_Packages/${Slicer_OS}-${Slicer_ARCHITECTURE}/${_binary_package_generator}")

  add_custom_target(packageverify
    COMMAND ${CMAKE_COMMAND}
      "-DSlicer_INSTALL_DIR=${_packageverify_dir}"
      -P "${Slicer_CMAKE_DIR}/SlicerCPackBundleVerify.cmake"
    COMMENT "Verifying packaged application bundle is self-contained"
    VERBATIM
    )

endif()
