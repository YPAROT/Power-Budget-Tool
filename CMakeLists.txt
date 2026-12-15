# SPDX-FileCopyrightText: 2026 Yann Parot
# SPDX-License-Identifier: LGPL-3.0-or-later
# Developed with generative AI assistance; see NOTICE.md.

cmake_minimum_required(VERSION 3.25)
project(PowerBudgetToolV2 VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)

# Keep the Windows portable package flat: the executable and its runtime DLLs
# must live in the same directory so it can start directly after extraction.
if(WIN32)
  set(CMAKE_INSTALL_BINDIR ".")
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Core CorePrivate Gui Widgets Concurrent Test)
set(pbt_odbdesign_default "${CMAKE_CURRENT_SOURCE_DIR}/../ODBDesign/.build/ODBDesign-0.2.5-Qt6.10.1-MinGW64")
if(DEFINED PBT_ODBSDK_PREFIX)
  cmake_path(SET pbt_odbdesign_cached NORMALIZE "${PBT_ODBSDK_PREFIX}")
  foreach(pbt_odbdesign_version IN ITEMS 0.1.0 0.2.0 0.2.1 0.2.2 0.2.3 0.2.4)
    cmake_path(SET pbt_odbdesign_previous NORMALIZE
      "${CMAKE_CURRENT_SOURCE_DIR}/../ODBDesign/.build/ODBDesign-${pbt_odbdesign_version}-Qt6.10.1-MinGW64")
    if(pbt_odbdesign_cached STREQUAL pbt_odbdesign_previous)
      unset(PBT_ODBSDK_PREFIX CACHE)
      break()
    endif()
  endforeach()
endif()
set(PBT_ODBSDK_PREFIX "${pbt_odbdesign_default}" CACHE PATH "ODBDesign 0.2.5 SDK prefix")
find_package(ODBDesign 0.2.5 EXACT CONFIG REQUIRED COMPONENTS Widgets HINTS "${PBT_ODBSDK_PREFIX}")
include(CTest)
add_library(pbt_domain src/domain/model.cpp src/domain/calculator.cpp src/domain/display_labels.cpp src/domain/custom_law.cpp)
target_include_directories(pbt_domain PUBLIC src)
add_library(pbt_application
  src/application/project_service.cpp
  src/application/project_service_block_ports.cpp)
target_include_directories(pbt_application PUBLIC src)
target_link_libraries(pbt_application PUBLIC pbt_domain)
if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # Debug information can push project_service.cpp past the COFF section limit.
  target_compile_options(pbt_application PRIVATE -Wa,-mbig-obj)
endif()
add_library(pbt_persistence src/persistence/json_project_store.cpp src/persistence/project_bundle.cpp src/persistence/odb_importer.cpp src/persistence/xlsx_exporter.cpp)
target_include_directories(pbt_persistence PUBLIC src)
target_link_libraries(pbt_persistence PUBLIC pbt_domain Qt6::Core PRIVATE Qt6::CorePrivate)
add_library(pbt_presentation
  src/presentation/board_view_window.cpp
  src/presentation/component_card_item.cpp
  src/presentation/container_frame_item.cpp
  src/presentation/help_window.cpp
  src/presentation/main_window.cpp
  src/presentation/navigable_graphics_view.cpp
  src/presentation/power_analysis_window.cpp
  src/presentation/schematic_items.cpp
  src/presentation/scenario_editor_window.cpp)
if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # Debug information can push main_window.cpp past the COFF section limit.
  set_property(SOURCE src/presentation/main_window.cpp APPEND PROPERTY COMPILE_OPTIONS -Wa,-mbig-obj)
endif()
target_include_directories(pbt_presentation PUBLIC src)
target_link_libraries(pbt_presentation PUBLIC pbt_application pbt_persistence Qt6::Widgets Qt6::Concurrent ODBDesign::Widgets)
qt_add_resources(pbt_presentation "pbt_icons"
  PREFIX "/icons"
  FILES
    resources/source.svg
    resources/load.svg
    resources/linear.svg
    resources/dcdc.svg
    resources/custom-law.svg
    resources/container.svg
    resources/block.svg
    resources/duplicate.svg
    resources/block-from-selection.svg
    resources/empty-block.svg
    resources/manual.html
    resources/manual-main.png
    resources/manual-scenarios.png
    resources/manual-analysis.png
    NOTICE.md
    THIRD_PARTY_NOTICES.md
    LICENSES/LGPL-3.0.txt
    LICENSES/GPL-3.0.txt)
qt_add_executable(power_budget_tool WIN32 src/app/main.cpp)
target_link_libraries(power_budget_tool PRIVATE pbt_presentation)
target_compile_definitions(power_budget_tool PRIVATE PBT_VERSION="${PROJECT_VERSION}")
install(TARGETS power_budget_tool RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES NOTICE.md THIRD_PARTY_NOTICES.md DESTINATION .)
install(FILES
  LICENSES/LGPL-3.0.txt
  LICENSES/GPL-3.0.txt
  LICENSES/QT-LICENSES.txt
  LICENSES/QT-COPYRIGHT.txt
  LICENSES/GCC-RUNTIME-LIBRARY-EXCEPTION.txt
  LICENSES/MINGW-W64-RUNTIME.txt
  DESTINATION licenses)
qt_generate_deploy_app_script(
  TARGET power_budget_tool
  OUTPUT_SCRIPT pbt_deploy_script
  NO_UNSUPPORTED_PLATFORM_ERROR)
if(WIN32)
  add_custom_command(TARGET power_budget_tool POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:ODBDesign::Widgets>" "$<TARGET_FILE:ODBDesign::Core>"
      "$<TARGET_FILE_DIR:power_budget_tool>")
  install(IMPORTED_RUNTIME_ARTIFACTS ODBDesign::Widgets ODBDesign::Core
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES "${ODBDesign_DIR}/../../../share/doc/ODBDesign/NOTICE.md"
                "${ODBDesign_DIR}/../../../share/doc/ODBDesign/THIRD_PARTY_NOTICES.md"
                "${ODBDesign_DIR}/../../../share/doc/ODBDesign/LICENSES/Clipper2.txt"
    DESTINATION licenses/ODBDesign)
endif()
install(SCRIPT ${pbt_deploy_script})
set(CPACK_PACKAGE_NAME "PowerBudgetToolV2")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR "ZIP")
include(CPack)
option(PBT_BUILD_MANUAL_ASSETS "Build the manual screenshot generator" OFF)
if(PBT_BUILD_MANUAL_ASSETS)
  add_executable(pbt_manual_screenshots tools/manual_screenshots.cpp)
  target_link_libraries(pbt_manual_screenshots PRIVATE pbt_presentation)
endif()
if(BUILD_TESTING)
  add_test(NAME pbt_spdx_headers
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_spdx.cmake)
  add_test(NAME pbt_manual_resources
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_manual.cmake)
  add_executable(pbt_domain_tests tests/unit/domain_tests.cpp)
  target_link_libraries(pbt_domain_tests PRIVATE pbt_domain Qt6::Test)
  add_test(NAME pbt_domain_tests COMMAND pbt_domain_tests)
  add_executable(pbt_persistence_tests tests/integration/persistence_tests.cpp)
  target_link_libraries(pbt_persistence_tests PRIVATE pbt_persistence Qt6::Test Qt6::CorePrivate)
  add_test(NAME pbt_persistence_tests COMMAND pbt_persistence_tests)
  add_executable(pbt_application_tests tests/integration/application_tests.cpp)
  target_link_libraries(pbt_application_tests PRIVATE pbt_application Qt6::Test)
  add_test(NAME pbt_application_tests COMMAND pbt_application_tests)
  add_executable(pbt_presentation_tests tests/integration/presentation_tests.cpp)
  target_link_libraries(pbt_presentation_tests PRIVATE pbt_presentation Qt6::Test Qt6::CorePrivate)
  add_test(NAME pbt_presentation_tests COMMAND pbt_presentation_tests)
  set_tests_properties(pbt_domain_tests pbt_persistence_tests pbt_application_tests pbt_presentation_tests PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>;PATH=path_list_prepend:$<TARGET_FILE_DIR:ODBDesign::Widgets>"
  )
  set_tests_properties(pbt_presentation_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
