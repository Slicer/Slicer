set(KIT ${PROJECT_NAME})

#
# ITK
#
set(${KIT}Testing_ITK_COMPONENTS
  ITKCommon
  ITKIOImageBase
  ITKImageIntensity
  ITKTestKernel
  )
find_package(ITK 4.6 COMPONENTS ${${KIT}Testing_ITK_COMPONENTS} REQUIRED)
if(ITK_VERSION VERSION_GREATER_EQUAL "5.3")
  foreach(factory_uc IN ITEMS "IMAGEIO" "MESHIO" "TRANSFORMIO")
    set(ITK_NO_${factory_uc}_FACTORY_REGISTER_MANAGER 1)
  endforeach()
else()
  set(ITK_NO_IO_FACTORY_REGISTER_MANAGER 1) # See Libs/ITKFactoryRegistration/CMakeLists.txt
endif()
include(${ITK_USE_FILE})

include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${ITKFactoryRegistration_INCLUDE_DIRS}
  )

#
# Test that the CLI test driver (itkTestMain.h) traps floating point exceptions
# exactly when SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS is non-zero
# (see itkTestMainFloatingPointExceptions.h). The same test is built three
# times: with default options, with trapping disabled for the test executable,
# and with trapping enabled for the test executable.
#
set(testname itkTestMainFloatingPointExceptionsTest)
foreach(variant IN ITEMS "" "Disabled" "Enabled")
  set(target ${testname}${variant})
  ctk_add_executable_utf8(${target} ${testname}.cxx)
  target_link_libraries(${target} ${ITK_LIBRARIES} ITKFactoryRegistration)
  set_target_properties(${target} PROPERTIES LABELS ${KIT})
  set_target_properties(${target} PROPERTIES FOLDER "Core-Base")
  add_test(
    NAME ${target}
    COMMAND ${Slicer_LAUNCH_COMMAND} $<TARGET_FILE:${target}> ${testname}
    )
  set_property(TEST ${target} PROPERTY LABELS ${KIT})
endforeach()
target_compile_definitions(${testname}Disabled PRIVATE SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS=0)
target_compile_definitions(${testname}Enabled PRIVATE SLICER_CLI_TEST_ENABLE_FLOATING_POINT_EXCEPTIONS=1)
