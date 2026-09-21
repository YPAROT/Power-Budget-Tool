cmake_minimum_required(VERSION 3.25)
project(PowerBudgetToolV2 VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Widgets Concurrent Test)
include(CTest)
add_library(pbt_domain src/domain/model.cpp src/domain/calculator.cpp src/domain/display_labels.cpp src/domain/custom_law.cpp)
target_include_directories(pbt_domain PUBLIC src)
add_library(pbt_application src/application/project_service.cpp)
target_include_directories(pbt_application PUBLIC src)
target_link_libraries(pbt_application PUBLIC pbt_domain)
add_library(pbt_persistence src/persistence/json_project_store.cpp src/persistence/xlsx_exporter.cpp)
target_include_directories(pbt_persistence PUBLIC src)
target_link_libraries(pbt_persistence PUBLIC pbt_domain Qt6::Core)
add_library(pbt_presentation
  src/presentation/component_card_item.cpp
  src/presentation/container_frame_item.cpp
  src/presentation/main_window.cpp
  src/presentation/navigable_graphics_view.cpp
  src/presentation/power_analysis_window.cpp
  src/presentation/schematic_items.cpp
  src/presentation/scenario_editor_window.cpp)
target_include_directories(pbt_presentation PUBLIC src)
target_link_libraries(pbt_presentation PUBLIC pbt_application pbt_persistence Qt6::Widgets Qt6::Concurrent)
qt_add_resources(pbt_presentation "pbt_icons"
  PREFIX "/icons"
  FILES
    resources/source.svg
    resources/load.svg
    resources/linear.svg
    resources/dcdc.svg
    resources/custom-law.svg
    resources/container.svg)
add_executable(power_budget_tool src/app/main.cpp)
target_link_libraries(power_budget_tool PRIVATE pbt_presentation)
install(TARGETS power_budget_tool RUNTIME DESTINATION .)
qt_generate_deploy_app_script(
  TARGET power_budget_tool
  OUTPUT_SCRIPT pbt_deploy_script
  NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT ${pbt_deploy_script})
set(CPACK_PACKAGE_NAME "PowerBudgetToolV2")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR "ZIP")
include(CPack)
if(BUILD_TESTING)
  add_executable(pbt_domain_tests tests/unit/domain_tests.cpp)
  target_link_libraries(pbt_domain_tests PRIVATE pbt_domain Qt6::Test)
  add_test(NAME pbt_domain_tests COMMAND pbt_domain_tests)
  add_executable(pbt_persistence_tests tests/integration/persistence_tests.cpp)
  target_link_libraries(pbt_persistence_tests PRIVATE pbt_persistence Qt6::Test)
  add_test(NAME pbt_persistence_tests COMMAND pbt_persistence_tests)
  add_executable(pbt_application_tests tests/integration/application_tests.cpp)
  target_link_libraries(pbt_application_tests PRIVATE pbt_application Qt6::Test)
  add_test(NAME pbt_application_tests COMMAND pbt_application_tests)
  add_executable(pbt_presentation_tests tests/integration/presentation_tests.cpp)
  target_link_libraries(pbt_presentation_tests PRIVATE pbt_presentation Qt6::Test)
  add_test(NAME pbt_presentation_tests COMMAND pbt_presentation_tests)
  set_tests_properties(pbt_domain_tests pbt_persistence_tests pbt_application_tests pbt_presentation_tests PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
  )
  set_tests_properties(pbt_presentation_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
