# SigAn: signal analyser built on the RadarSim core. Included from the top-level CMakeLists.txt.
add_library(sigan INTERFACE)
target_include_directories(sigan INTERFACE ${CMAKE_SOURCE_DIR}/analyzer/include)
find_package(Threads REQUIRED)
target_link_libraries(sigan INTERFACE radar_export Threads::Threads)

add_executable(sigan_cli apps/sigan_cli.cpp)
target_link_libraries(sigan_cli PRIVATE sigan)
install(TARGETS sigan_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

add_executable(sigan_live_cli apps/sigan_live_cli.cpp)   # headless live analysis (scope / SDR stream / simulator)
target_link_libraries(sigan_live_cli PRIVATE sigan)
install(TARGETS sigan_live_cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

add_executable(sigan_demo apps/sigan_demo.cpp)   # writes sample captures (not installed)
target_link_libraries(sigan_demo PRIVATE sigan)

if(RADARSIM_BUILD_TESTS)
  add_executable(test_sigan tests/test_sigan.cpp)
  target_link_libraries(test_sigan PRIVATE sigan GTest::gtest_main)
  add_test(NAME sigan COMMAND test_sigan)
  add_executable(test_live tests/test_live.cpp)
  target_link_libraries(test_live PRIVATE sigan GTest::gtest_main)
  add_test(NAME sigan_live COMMAND test_live)
endif()

# ---- SigAn GUI (Qt6 widgets + OpenGL; reuses RadarSim's lab-grade plot widgets) ----
if(RADARSIM_BUILD_GUI)
  find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets OpenGLWidgets)
  set(CMAKE_AUTOMOC ON)
  add_executable(sigan_gui
    gui_sigan/main.cpp gui_sigan/SigMainWindow.cpp gui_sigan/SigMainWindow.h gui_sigan/AnalysisData.h gui_sigan/LiveDialog.h
    gui/SeriesPlot.cpp gui/SeriesPlot.h gui/RdPlot.cpp gui/RdPlot.h gui/CpiData.h)
  target_include_directories(sigan_gui PRIVATE gui gui_sigan)
  target_compile_definitions(sigan_gui PRIVATE SIGAN_VERSION="0.2.0")
  target_link_libraries(sigan_gui PRIVATE sigan Qt6::Widgets Qt6::OpenGLWidgets)
  install(TARGETS sigan_gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES packaging/sigan.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/sigan.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
endif()
