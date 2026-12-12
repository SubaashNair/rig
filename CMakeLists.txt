cmake_minimum_required(VERSION 3.21)
project(rig LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB rig_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM rig_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(rig_core STATIC ${rig_sources})
target_include_directories(rig_core PUBLIC src)
target_link_libraries(rig_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(rig_core PUBLIC -Wall -Wextra)

add_executable(rig src/main.cpp src/resources.qrc)
target_link_libraries(rig PRIVATE rig_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(rig_tests tests/rig_tests.cpp src/resources.qrc)
target_link_libraries(rig_tests PRIVATE rig_core Qt6::Test)
add_test(NAME rig_tests COMMAND rig_tests)
set_tests_properties(rig_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS rig RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/rig.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# Omarchy draws share/icons/<set>/rig.svg.tpl in the theme's colors and links it over the
# icon in ~/.local, so a link already there is left as it is.
install(CODE "
  set(rig_icon_dir \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps\")
  if(IS_SYMLINK \"\$ENV{DESTDIR}\${rig_icon_dir}/rig.svg\")
    message(STATUS \"Keeping the theme's icon: \$ENV{DESTDIR}\${rig_icon_dir}/rig.svg\")
  else()
    file(INSTALL \"${CMAKE_CURRENT_SOURCE_DIR}/share/rig.svg\" DESTINATION \"\${rig_icon_dir}\")
  endif()
")
# The Omarchy bar widget; the app links it into ~/.config/omarchy/plugins on
# its first launch (src/widgetsetup.h).
install(DIRECTORY widget/ DESTINATION ${CMAKE_INSTALL_DATADIR}/rig/widget
  PATTERN tests EXCLUDE
  PATTERN README.md EXCLUDE)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/rig)
