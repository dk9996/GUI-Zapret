cmake_minimum_required(VERSION 3.16)
project(ZapretGUI VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

if(WIN32)
    set(PLATFORM_LIBS ws2_32 Advapi32)
endif()

set(SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    src/BatController.cpp
    src/BatController.h
    src/DomainChecker.cpp
    src/DomainChecker.h
    src/BatTester.cpp
    src/BatTester.h
    src/Settings.cpp
    src/Settings.h
    src/Autostart.cpp
    src/Autostart.h
    src/HostlistManager.cpp
    src/HostlistManager.h
    src/Updater.cpp
    src/Updater.h
    src/DraggableTable.cpp
    src/DraggableTable.h
    src/SingleInstance.cpp
    src/SingleInstance.h
    src/ThemeManager.cpp
    src/ThemeManager.h
    src/DebugLog.h
)

# Ресурсы Qt: иконка для setWindowIcon/QSystemTrayIcon
set(RESOURCES
    resources/resources.qrc
)

# Win32-ресурсы: иконка exe (.ico) — отображается в проводнике/панели задач
add_executable(ZapretGUI WIN32
    ${SOURCES}
    ${RESOURCES}
    resources/app.rc
)

target_compile_definitions(ZapretGUI PRIVATE ZAPRETGUI_VERSION="${PROJECT_VERSION}")

target_link_libraries(ZapretGUI PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    ${PLATFORM_LIBS}
)

if(MSVC)
    target_link_options(ZapretGUI PRIVATE
        "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'"
    )
elseif(MINGW)
    target_compile_definitions(ZapretGUI PRIVATE ZAPRETGUI_EMBED_ELEVATION_MANIFEST)
endif()

set_target_properties(ZapretGUI PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
