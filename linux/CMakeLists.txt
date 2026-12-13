cmake_minimum_required(VERSION 3.22)

# Keep in step with MARKETING_VERSION in ../project.yml, so both platforms share release tags.
project(screening VERSION 1.1.4 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(GNUInstallDirs)

option(SCREENING_BUILD_TESTS "Build the unit tests" ON)
option(SCREENING_PACKAGED "Mark the install as owned by a package manager (turns the self-updater off)" OFF)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets DBus Network Multimedia OpenGL)

# Plasma integration. All optional at build time so the app still builds elsewhere,
# but the Arch package depends on them (see packaging/arch/PKGBUILD).
find_package(KF6WindowSystem QUIET)   # Compositor blur behind the glass toolbar, window activation tokens
find_package(KF6GuiAddons QUIET)      # KSystemClipboard: clipboard writes without keyboard focus on Wayland
find_package(LayerShellQt QUIET)      # Overlays, pins and toasts above everything on Wayland

set(APP_ID "io.github.theroben.Screening")

add_library(screening_core STATIC
    src/app/Settings.cpp
    src/app/CommandLine.cpp
    src/app/ImageOutput.cpp
    src/app/Shadow.cpp
    src/app/Updater.cpp
    src/capture/Hyprland.cpp
    src/editor/Annotation.cpp
    src/editor/EditorModel.cpp
)
target_include_directories(screening_core PUBLIC src)
target_link_libraries(screening_core PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::DBus Qt6::Network)
target_compile_definitions(screening_core PUBLIC
    SCREENING_VERSION="${PROJECT_VERSION}"
    SCREENING_APP_ID="${APP_ID}"
    SCREENING_DATADIR="${CMAKE_INSTALL_FULL_DATADIR}")
if(KF6GuiAddons_FOUND)
    target_link_libraries(screening_core PUBLIC KF6::GuiAddons)
    target_compile_definitions(screening_core PUBLIC HAVE_KGUIADDONS)
endif()

add_executable(screening
    src/main.cpp
    src/app/Application.cpp
    src/app/DBusInterface.cpp
    src/app/Platform.cpp
    src/app/Notifications.cpp
    src/app/Sound.cpp
    src/app/Floating.cpp
    src/app/SettingsDialog.cpp
    src/capture/ScreenCapture.cpp
    src/capture/SelectionOverlay.cpp
    src/capture/CaptureFlash.cpp
    src/capture/TextRecognizer.cpp
    src/editor/Icons.cpp
    src/editor/Glass.cpp
    src/editor/EditorCanvas.cpp
    src/editor/EditorToolbar.cpp
    src/editor/EditorWindow.cpp
    resources.qrc
)
target_link_libraries(screening PRIVATE screening_core Qt6::Multimedia Qt6::OpenGL)
if(KF6WindowSystem_FOUND)
    target_link_libraries(screening PRIVATE KF6::WindowSystem)
    target_compile_definitions(screening PRIVATE HAVE_KWINDOWSYSTEM)
endif()
if(LayerShellQt_FOUND)
    target_link_libraries(screening PRIVATE LayerShellQt::Interface)
    target_compile_definitions(screening PRIVATE HAVE_LAYERSHELLQT)
endif()

message(STATUS "KF6WindowSystem: ${KF6WindowSystem_FOUND}  KF6GuiAddons: ${KF6GuiAddons_FOUND}  LayerShellQt: ${LayerShellQt_FOUND}")

install(TARGETS screening RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/${APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# kglobalaccel reads default shortcuts (X-KDE-Shortcuts) from desktop files in this folder.
install(FILES data/${APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/kglobalaccel)
install(FILES data/${APP_ID}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/${APP_ID}.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/interfaces)
install(FILES data/screening.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/screening RENAME screening.conf.example)
configure_file(data/${APP_ID}.service.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
# Hyprland and other bare compositors ignore XDG autostart; Settings enables this unit there instead.
configure_file(data/screening.service.in ${CMAKE_CURRENT_BINARY_DIR}/screening.service @ONLY)
set(SCREENING_SYSTEMD_USER_UNIT_DIR "${CMAKE_INSTALL_PREFIX}/lib/systemd/user" CACHE PATH "Where the systemd user unit goes")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/screening.service DESTINATION ${SCREENING_SYSTEMD_USER_UNIT_DIR})
install(FILES data/${APP_ID}-autostart.desktop DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart RENAME ${APP_ID}.desktop)
install(FILES data/screening.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
foreach(size 16 32 48 64 128 256 512)
    install(FILES data/icons/${size}/${APP_ID}.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps)
endforeach()
install(FILES data/icons/symbolic/${APP_ID}-symbolic.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/symbolic/apps)
if(SCREENING_PACKAGED)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/packaged "Installed by a package manager. Screening's self-updater is off.\n")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/packaged DESTINATION ${CMAKE_INSTALL_DATADIR}/screening)
endif()

if(SCREENING_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(screening_tests tests/tst_core.cpp)
    target_link_libraries(screening_tests PRIVATE screening_core Qt6::Test)
    add_test(NAME screening_tests COMMAND screening_tests)
    set_tests_properties(screening_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
