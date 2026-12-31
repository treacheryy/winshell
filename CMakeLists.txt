cmake_minimum_required(VERSION 3.25)
project(winshell VERSION 0.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The scene graph has no public way to show a BGRA texture.
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Svg Network Test GuiPrivate)
qt_standard_project_setup(REQUIRES 6.8)

foreach(file IconImage ClippingRectangle WrapperItem WrapperRectangle WrapperMouseArea)
    set_source_files_properties(src/qml/${file}.qml PROPERTIES QT_RESOURCE_ALIAS ${file}.qml)
endforeach()
add_library(winshellcore STATIC)
qt_add_qml_module(winshellcore
    URI Winshell
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Winshell
    DEPENDENCIES QtQuick
    SOURCES
        src/native.h src/native.cpp
        src/model.h src/model.cpp
        src/types.h src/types.cpp
        src/shell.h src/shell.cpp
        src/screens.h src/screens.cpp
        src/window.h src/window.cpp
        src/panel.h src/panel.cpp
        src/popup.h src/popup.cpp
        src/io.h src/io.cpp
        src/file.h src/file.cpp
        src/ipc.h src/ipc.cpp
        src/keys.h src/keys.cpp
        src/toplevels.h src/toplevels.cpp
        src/workspaces.h src/workspaces.cpp
        src/apps.h src/apps.cpp
        src/icons.h src/icons.cpp
        src/system.h src/system.cpp
        src/tray.h src/tray.cpp
        src/audio.h src/audio.cpp
        src/media.h src/media.cpp
        src/power.h src/power.cpp
        src/network.h src/network.cpp
        src/bluetooth.h src/bluetooth.cpp
        src/notifications.h src/notifications.cpp
        src/capture.h src/capture.cpp
        src/colors.h src/colors.cpp
        src/spectrum.h src/spectrum.cpp
        src/snapshot.h src/snapshot.cpp
        src/compat.h src/compat.cpp
        src/engine.h src/engine.cpp
    QML_FILES
        src/qml/IconImage.qml
        src/qml/ClippingRectangle.qml
        src/qml/WrapperItem.qml
        src/qml/WrapperRectangle.qml
        src/qml/WrapperMouseArea.qml
)
qt_add_resources(winshellcore internal PREFIX /winshell BASE src/qml FILES src/qml/Notice.qml src/qml/Welcome.qml src/qml/winshell.svg)

target_include_directories(winshellcore PUBLIC src)
target_precompile_headers(winshellcore PRIVATE src/pch.h)
target_compile_definitions(winshellcore PUBLIC
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN QT_NO_KEYWORDS
    _WIN32_WINNT=0x0A00 WINVER=0x0A00 WINSHELL_VERSION="${PROJECT_VERSION}")
target_compile_options(winshellcore PUBLIC /utf-8 /permissive- /W3 /EHsc /MP)
target_link_libraries(winshellcore PUBLIC
    Qt6::Quick Qt6::QuickControls2 Qt6::Svg Qt6::Network Qt6::GuiPrivate
    user32 gdi32 dwrite shell32 shlwapi ole32 oleaut32 uuid propsys dwmapi advapi32 dxva2 wlanapi powrprof
    pdh iphlpapi ws2_32 d3d11 dxgi windowsapp wtsapi32 cfgmgr32 magnification winmm winhttp taskschd secur32)

set_source_files_properties(src/winshell.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/src/winshell.ico)
# winshell is for terminals. winshellw has no console window, for autostart and shortcuts.
foreach(name winshell winshellw)
    qt_add_executable(${name} src/main.cpp src/winshell.rc src/winshell.manifest)
    target_link_libraries(${name} PRIVATE winshellcore winshellcoreplugin)
endforeach()
set_target_properties(winshellw PROPERTIES WIN32_EXECUTABLE ON)


add_subdirectory(tests)
