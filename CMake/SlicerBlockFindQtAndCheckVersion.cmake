################################################################################
#
#  Program: 3D Slicer
#
#  Copyright (c) Kitware Inc.
#
#  See COPYRIGHT.txt
#  or http://www.slicer.org/copyright/copyright.txt for details.
#
#  Unless required by applicable law or agreed to in writing, software
#  distributed under the License is distributed on an "AS IS" BASIS,
#  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#  See the License for the specific language governing permissions and
#  limitations under the License.
#
#  This file was originally developed by Jean-Christophe Fillion-Robin, Kitware Inc.
#  and was partially funded by NIH grant 3P41RR013218-12S1
#
################################################################################

macro(__SlicerBlockFindQtAndCheckVersion_find_qt)
  if(Slicer_REQUIRED_QT_VERSION VERSION_GREATER_EQUAL "6")
    foreach(_qt_additional_packages_prefix IN LISTS QT_ADDITIONAL_PACKAGES_PREFIX_PATH)
      if(EXISTS "${_qt_additional_packages_prefix}/Qt6Config.cmake")
        get_filename_component(_qt_additional_packages_prefix_parent
          "${_qt_additional_packages_prefix}" DIRECTORY)
        message(FATAL_ERROR
          "QT_ADDITIONAL_PACKAGES_PREFIX_PATH points to the Qt6 package directory:\n"
          "  ${_qt_additional_packages_prefix}\n"
          "Set it to the parent CMake package directory instead:\n"
          "  ${_qt_additional_packages_prefix_parent}")
      endif()
    endforeach()
    find_package(Qt6 COMPONENTS ${Slicer_REQUIRED_QT_MODULES})
    set(_found_var Qt6_FOUND)
    set(_error_details "You probably need to set the Qt6_DIR variable.")
    set(_major ${Qt6_VERSION_MAJOR})
    set(_minor ${Qt6_VERSION_MINOR})
    set(_patch ${Qt6_VERSION_PATCH})
    set(_found_prefix "Qt6")
  else()
    find_package(Qt5 COMPONENTS ${Slicer_REQUIRED_QT_MODULES})
    set(_found_var Qt5_FOUND)
    set(_error_details "You probably need to set the Qt5_DIR variable.")
    set(_major ${Qt5_VERSION_MAJOR})
    set(_minor ${Qt5_VERSION_MINOR})
    set(_patch ${Qt5_VERSION_PATCH})
    set(_found_prefix "Qt5")
  endif()
  if(NOT ${_found_var})
    message(FATAL_ERROR
      "error: Qt ${Slicer_REQUIRED_QT_VERSION} was not found on your system. "
      "${_error_details}")
  endif()

  # Check version
  if("${_major}.${_minor}.${_patch}" VERSION_LESS "${Slicer_REQUIRED_QT_VERSION}")
    message(FATAL_ERROR "error: Slicer requires at least Qt ${Slicer_REQUIRED_QT_VERSION} "
                        "-- you cannot use Qt ${_major}.${_minor}.${_patch}. ${extra_error_message}")
  endif()

  # MSVC 1951 (VS 2022 17.11) introduced ABI changes that require Qt 5.15.17 or newer.
  if(WIN32 AND MSVC_VERSION VERSION_GREATER_EQUAL 1951)
    if("${_major}.${_minor}.${_patch}" VERSION_LESS "5.15.17")
      message(FATAL_ERROR "error: MSVC toolset version ${MSVC_VERSION} requires that Qt 5 is 5.15.17 or newer "
                          "-- you cannot use Qt ${_major}.${_minor}.${_patch} with this compiler.")
    endif()
  endif()

  set(command_separated_module_list)
  # Check if all expected Qt modules have been discovered
  foreach(module ${Slicer_REQUIRED_QT_MODULES})
    if(NOT "${${_found_prefix}${module}_FOUND}")
      message(FATAL_ERROR "error: Missing Qt module named \"${module}\"")
    endif()
    set(command_separated_module_list "${command_separated_module_list}${module}, ")
  endforeach()
endmacro()

# Sanity checks - Check if variable are defined
set(expected_defined_vars
  Slicer_REQUIRED_QT_VERSION
  Slicer_REQUIRED_QT_MODULES
  )
foreach(v ${expected_defined_vars})
  if(NOT DEFINED ${v})
    message(FATAL_ERROR "error: ${v} CMake variable is not defined.")
  endif()
endforeach()

# Check that either Qt5_DIR or Qt6_DIR is provided by CTK
set(extra_error_message)
  if(DEFINED CTK_Qt5_DIR AND NOT EXISTS "${CTK_Qt5_DIR}")
    message(FATAL_ERROR "error: You should probably re-configure CTK. CTK_Qt5_DIR points to a nonexistent directory: ${CTK_Qt5_DIR}")
  endif()
if(DEFINED CTK_Qt6_DIR AND NOT EXISTS "${CTK_Qt6_DIR}")
  message(FATAL_ERROR "error: You should probably re-configure CTK. CTK_Qt6_DIR points to a nonexistent directory: ${CTK_Qt6_DIR}")
endif()

__SlicerBlockFindQtAndCheckVersion_find_qt()

set(_project_name ${Slicer_MAIN_PROJECT_APPLICATION_NAME})
if(NOT Slicer_SOURCE_DIR)
  set(_project_name ${PROJECT_NAME})
endif()
message(STATUS "Configuring ${_project_name} with Qt ${_major}.${_minor}.${_patch} (using modules: ${command_separated_module_list})")

# Since neither Qt5 or Qt6 set CMake variables for plugins and binary directories,
# we explicitly set them here.
get_target_property(QMAKE_EXECUTABLE Qt${_major}::qmake LOCATION)

execute_process(
    COMMAND ${QMAKE_EXECUTABLE} -query QT_INSTALL_PLUGINS
    OUTPUT_VARIABLE QT_PLUGINS_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE qmake_result
)
if(NOT qmake_result EQUAL 0)
    message(FATAL_ERROR "Failed to get QT_PLUGINS_DIR using qmake")
endif()
message(STATUS "Setting QT_PLUGINS_DIR: ${QT_PLUGINS_DIR}")

execute_process(
    COMMAND ${QMAKE_EXECUTABLE} -query QT_INSTALL_BINS
    OUTPUT_VARIABLE QT_BINARY_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE qmake_result
)
if(NOT qmake_result EQUAL 0)
    message(FATAL_ERROR "Failed to get QT_BINARY_DIR using qmake")
endif()
message(STATUS "Setting QT_BINARY_DIR: ${QT_BINARY_DIR}")

execute_process(
    COMMAND ${QMAKE_EXECUTABLE} -query QT_INSTALL_LIBS
    OUTPUT_VARIABLE QT_LIBRARY_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE qmake_result
)
if(NOT qmake_result EQUAL 0)
    message(FATAL_ERROR "Failed to get QT_LIBRARY_DIR using qmake")
endif()
message(STATUS "Setting QT_LIBRARY_DIR: ${QT_LIBRARY_DIR}")

if(Slicer_BUILD_WEBENGINE_SUPPORT AND TARGET Qt6::WebEngineCore)
  get_target_property(_qt_webengine_core_location Qt6::WebEngineCore IMPORTED_LOCATION_RELEASE)
  if(NOT _qt_webengine_core_location)
    get_target_property(_qt_webengine_core_location Qt6::WebEngineCore IMPORTED_LOCATION)
  endif()
  get_filename_component(QT_WEBENGINE_BINARY_DIR "${_qt_webengine_core_location}" DIRECTORY)
  message(STATUS "Setting QT_WEBENGINE_BINARY_DIR: ${QT_WEBENGINE_BINARY_DIR}")
endif()

# Sanity checks
foreach(varname IN ITEMS QT_PLUGINS_DIR QT_BINARY_DIR QT_LIBRARY_DIR)
  if("${${varname}}" STREQUAL "" OR NOT EXISTS "${${varname}}")
    message(FATAL_ERROR "Variable ${varname} is expected to be set to an existing path [${${varname}}]")
  endif()
endforeach()

if(DEFINED QT_WEBENGINE_BINARY_DIR AND NOT EXISTS "${QT_WEBENGINE_BINARY_DIR}")
  message(FATAL_ERROR
    "Variable QT_WEBENGINE_BINARY_DIR is expected to be set to an existing path "
    "[${QT_WEBENGINE_BINARY_DIR}]")
endif()

# Check that qmake belongs to the same Qt installation as the Qt libraries.
# Qt tool packages (e.g Qt6CoreTools providing Qt6::qmake) are looked up using
# the default CMake search paths before the Qt installation itself. If another
# Qt is installed in a system prefix (e.g Homebrew in "/opt/homebrew"), plugins
# from that installation would be bundled with incompatible Qt libraries.
# See https://github.com/Slicer/Slicer/issues/9484
execute_process(
    COMMAND ${QMAKE_EXECUTABLE} -query QT_INSTALL_PREFIX
    OUTPUT_VARIABLE _qt_install_prefix
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE qmake_result
)
if(NOT qmake_result EQUAL 0)
    message(FATAL_ERROR "Failed to get QT_INSTALL_PREFIX using qmake")
endif()
get_target_property(_qt_core_location Qt${_major}::Core LOCATION)
file(REAL_PATH "${_qt_core_location}" _qt_core_location)
file(REAL_PATH "${_qt_install_prefix}" _qt_install_prefix)
cmake_path(IS_PREFIX _qt_install_prefix "${_qt_core_location}" NORMALIZE _qt_core_in_install_prefix)
if(NOT _qt_core_in_install_prefix)
  message(FATAL_ERROR
    "Qt${_major}::qmake and Qt${_major}::Core come from different Qt installations:\n"
    "  qmake: ${QMAKE_EXECUTABLE} (QT_INSTALL_PREFIX: ${_qt_install_prefix})\n"
    "  Core: ${_qt_core_location}\n"
    "Consider setting CMAKE_IGNORE_PREFIX_PATH to exclude the other Qt installation "
    "(e.g -DCMAKE_IGNORE_PREFIX_PATH:PATH=/opt/homebrew) or setting CMAKE_PREFIX_PATH "
    "to the Qt installation prefix.")
endif()
