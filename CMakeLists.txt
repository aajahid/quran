cmake_minimum_required(VERSION 3.21)
project(quran LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test Multimedia)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB quran_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM quran_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(quran_core STATIC ${quran_sources})
target_include_directories(quran_core PUBLIC src)
target_link_libraries(quran_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus
  Qt6::Multimedia)
target_compile_options(quran_core PUBLIC -Wall -Wextra)

add_executable(quran src/main.cpp src/resources.qrc)
target_link_libraries(quran PRIVATE quran_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(quran_tests tests/quran_tests.cpp src/resources.qrc)
target_link_libraries(quran_tests PRIVATE quran_core Qt6::Test)
add_test(NAME quran_tests COMMAND quran_tests)
set_tests_properties(quran_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS quran RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/quran.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/quran.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# The data file sits next to the binary, so the backend finds it.
add_custom_command(TARGET quran POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_SOURCE_DIR}/quran.json
          $<TARGET_FILE_DIR:quran>)
install(FILES quran.json DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/quran)
