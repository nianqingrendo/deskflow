# SPDX-FileCopyrightText: (C) 2025 Deskflow Developers
# SPDX-License-Identifier: MIT

add_subdirectory(config)
add_subdirectory(core)

create_test(
  NAME SharedFolderTests
  DEPENDS gui
  SOURCE SharedFolderTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
)

create_test(
  NAME LoggerTests
  DEPENDS gui
  SOURCE LoggerTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
)

create_test(
  NAME VersionCheckerTests
  DEPENDS gui
  SOURCE VersionCheckerTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
)

foreach(test IN ITEMS ComputerSetupModelTests DeviceTopologyTests DesktopShellTests)
  create_test(
    NAME ${test}
    DEPENDS gui
    SOURCE ${test}.cpp
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
  )
  target_include_directories(${test} PRIVATE "${CMAKE_SOURCE_DIR}/src/lib/gui")
  target_sources(${test} PRIVATE ../../apps/res/deskflow.qrc)
  if(WIN32)
    set_target_properties(${test} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${test}-bin")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.29)
      set_property(TARGET ${test} PROPERTY TEST_LAUNCHER "${CMAKE_COMMAND};-P;${CMAKE_CURRENT_SOURCE_DIR}/RunGuiTest.cmake")
    endif()
  endif()
endforeach()

if(WIN32)
  # The offscreen plugin on MSVC has no system fonts. Measure the same text as the packaged desktop.
  set_tests_properties(DesktopShellTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")
  add_custom_command(TARGET DesktopShellTests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:${CMAKE_PROJECT_NAME}-core>" "$<TARGET_FILE_DIR:DesktopShellTests>"
    VERBATIM
  )
endif()
