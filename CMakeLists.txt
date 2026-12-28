cmake_minimum_required(VERSION 3.16)
project(elve-terminal VERSION 1.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Use Qt 6 when its QTermWidget is installed, otherwise Qt 5.
find_package(qtermwidget6 QUIET)
if(qtermwidget6_FOUND)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Svg DBus)
    set(QT_LIBS Qt6::Widgets Qt6::Svg Qt6::DBus qtermwidget6)
else()
    find_package(qtermwidget5 REQUIRED)
    find_package(Qt5 5.15 REQUIRED COMPONENTS Widgets Svg DBus)
    set(QT_LIBS Qt5::Widgets Qt5::Svg Qt5::DBus qtermwidget5)
endif()

add_library(elve-bashfiles STATIC src/BashFiles.cpp)
target_include_directories(elve-bashfiles PUBLIC src)
target_link_libraries(elve-bashfiles PUBLIC ${QT_LIBS})

add_executable(elve-terminal
    src/main.cpp src/MainWindow.cpp src/TerminalTab.cpp src/Theme.cpp src/SystemColors.cpp src/TabStrip.cpp src/HistoryPanel.cpp
    src/HistoryDock.cpp src/BlurEffect.cpp
    assets/resources.qrc)
target_link_libraries(elve-terminal PRIVATE elve-bashfiles ${QT_LIBS})

# Background blur on Wayland (ext-background-effect-v1).
find_package(PkgConfig)
if(PkgConfig_FOUND)
    pkg_check_modules(WAYLAND_CLIENT IMPORTED_TARGET wayland-client)
endif()
find_program(WAYLAND_SCANNER wayland-scanner)
if(qtermwidget6_FOUND)
    find_package(Qt6 QUIET COMPONENTS GuiPrivate) # separate package since Qt 6.10
    set(QT_GUI_PRIVATE Qt6::GuiPrivate)
else()
    set(QT_GUI_PRIVATE Qt5::GuiPrivate)
endif()
if(WAYLAND_CLIENT_FOUND AND WAYLAND_SCANNER AND TARGET ${QT_GUI_PRIVATE})
    foreach(protocol ext-background-effect-v1 server-decoration-palette)
        set(xml ${CMAKE_CURRENT_SOURCE_DIR}/protocols/${protocol}.xml)
        set(header ${CMAKE_CURRENT_BINARY_DIR}/${protocol}-client-protocol.h)
        set(code ${CMAKE_CURRENT_BINARY_DIR}/${protocol}-protocol.c)
        add_custom_command(OUTPUT ${header} ${code}
            COMMAND ${WAYLAND_SCANNER} client-header ${xml} ${header}
            COMMAND ${WAYLAND_SCANNER} private-code ${xml} ${code}
            DEPENDS ${xml})
        target_sources(elve-terminal PRIVATE ${code} ${header})
    endforeach()
    target_include_directories(elve-terminal PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_compile_definitions(elve-terminal PRIVATE ELVE_WAYLAND_BLUR)
    target_link_libraries(elve-terminal PRIVATE PkgConfig::WAYLAND_CLIENT ${QT_GUI_PRIVATE})
else()
    message(WARNING "Building without Wayland blur (needs wayland-client, wayland-scanner and Qt private headers)")
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(test_bashfiles tests/test_bashfiles.cpp)
    target_link_libraries(test_bashfiles PRIVATE elve-bashfiles)
    add_test(NAME bashfiles COMMAND test_bashfiles)
endif()

include(GNUInstallDirs)
install(TARGETS elve-terminal RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/elve-terminal.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
foreach(size 16 32 48 64 128 256 512)
    install(FILES assets/${size}x${size}.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
            RENAME elve-terminal.png)
endforeach()
