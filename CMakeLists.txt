cmake_minimum_required(VERSION 3.16)

project(win95wayland
    VERSION 0.1.0
    LANGUAGES C CXX  # C: wayland-scanner's protocol tables
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Target Qt 6.4 (what Ubuntu 24.04 "noble" ships). Bump this if you build
# against a newer Qt - qt_add_qml_module() gains the nicer TARGET-based
# IMPORTS/DEPENDENCIES syntax (QTP0005) from 6.8 onward.
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
find_package(PkgConfig REQUIRED)
find_package(Fontconfig REQUIRED) # (how a skin's fonts are hinted: apps/common/skin.cpp)

qt_standard_project_setup(REQUIRES 6.4)

# The version problem reports give: the newest in debian/changelog (what the
# update system publishes), else the project's
set(WAYLAND95_VERSION ${PROJECT_VERSION})
if(EXISTS ${CMAKE_SOURCE_DIR}/debian/changelog)
    file(STRINGS ${CMAKE_SOURCE_DIR}/debian/changelog _changelog LIMIT_COUNT 1)
    if(_changelog MATCHES "^wayland95 \\(([^)]+)\\)")
        set(WAYLAND95_VERSION ${CMAKE_MATCH_1})
    endif()
endif()
add_compile_definitions(
    WAYLAND95_VERSION="${WAYLAND95_VERSION}"
    WAYLAND95_ISSUES_URL="https://github.com/pacificnm/wayland95/issues/new"
)
# debian/changelog decides the version: rerun cmake when it changes
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/debian/changelog)

# --- the old Qt compositor ----------------------------------------------------
# Replaced by wayland95-compositor (wlroots) and win95shell. Built only for
# the tests that compare the two (tests/run.sh's classic and screen
# suites), and never installed; it goes in phase 6 (docs/migration.md).
option(WAYLAND95_QT_COMPOSITOR "build the old Qt compositor (for the comparison tests)" OFF)
if(WAYLAND95_QT_COMPOSITOR)
# QPlatformScreen::setPowerState: turning the display off (screensaver.cpp).
# Qt 6.9+ wants the private module asked for; before that Gui provides it.
find_package(Qt6 QUIET COMPONENTS GuiPrivate)
if(NOT TARGET Qt6::GuiPrivate)
    message(FATAL_ERROR "Qt's private Gui headers are needed (Debian/Ubuntu: qt6-base-private-dev)")
endif()

qt_add_executable(win95compositor
    src/main.cpp
    src/windowmanager.h
    src/windowmanager.cpp
    src/launcher.h
    src/launcher.cpp
    src/programmenu.h
    src/programmenu.cpp
    src/desktopshortcuts.h
    src/desktopshortcuts.cpp
    src/polkitagent.h
    src/polkitagent.cpp
    src/accessibility.h
    src/accessibility.cpp
    src/nmsecretagent.h
    src/nmsecretagent.cpp
    src/keyringprompter.h
    src/keyringprompter.cpp
    src/xdgactivation.h
    src/xdgactivation.cpp
    src/taskswitcher.h
    src/taskswitcher.cpp
    src/touchpad.h
    src/touchpad.cpp
    src/screengrab.h
    src/screengrab.cpp
    src/updatecheck.h
    src/updatecheck.cpp
    src/inputfixes.h
    src/inputfixes.cpp
    src/pointerframes.h
    src/pointerframes.cpp
    src/trashwatcher.h
    src/trashwatcher.cpp
    src/seatsettings.h
    src/seatsettings.cpp
    src/xwayland.h
    src/xwayland.cpp
    src/statusnotifier.h
    src/statusnotifier.cpp
    src/screensaver.h
    src/screensaver.cpp
    src/notifications.h
    src/notifications.cpp
)

# X11 programs: we run Xwayland and are its window manager (src/xwayland.*)
pkg_check_modules(XWM REQUIRED IMPORTED_TARGET xcb wayland-server)

# Touchpads: src/touchpad.cpp catches libinput_get_event(), which Qt's
# eglfs input code calls; the compositor's own definition must be the one
# found, so its symbols are exported
pkg_check_modules(LIBINPUT REQUIRED IMPORTED_TARGET libinput)
set_target_properties(win95compositor PROPERTIES ENABLE_EXPORTS ON)

# xdg-activation-v1 (Qt doesn't provide it for compositors)
find_package(Qt6 REQUIRED COMPONENTS WaylandCompositor WaylandScannerTools)
qt6_generate_wayland_protocol_server_sources(win95compositor PRIVATE_CODE
    FILES /usr/share/wayland-protocols/staging/xdg-activation/xdg-activation-v1.xml
)

target_include_directories(win95compositor PRIVATE
    src
    apps/common
)

set(win95shell_qml_files
    Main.qml
    WindowFrame.qml
    TitleBar.qml
    Taskbar.qml
    TaskButton.qml
    StartButton.qml
    StartMenu.qml
    Clock.qml
    Bevel.qml
    DesktopIcons.qml
    DesktopBackground.qml
    Theme.qml
    MenuIcon.qml
    Tray.qml
    TrayIcon.qml
    ClockTray.qml
    NotificationPopup.qml
    LevelOsd.qml
    NotificationsTray.qml
    ClipboardTray.qml
    VolumeTray.qml
    NetworkTray.qml
    BluetoothTray.qml
    BatteryTray.qml
    DrivesTray.qml
    XWindowFrame.qml
    XPopup.qml
    RunDialog.qml
    PasswordDialog.qml
    NetworkPasswordDialog.qml
    KeyringPasswordDialog.qml
    UnlockDialog.qml
    TaskSwitcher.qml
    ScreenCapture.qml
    ShutDownDialog.qml
    SystemNotices.qml
)

# qt_add_qml_module() has to run in this (the executable's own) directory
# scope - calling it from an add_subdirectory() for this single-target
# layout trips a CMake AUTOMOC finalization cycle. Because of that, the
# physical files live under qml/Win95Shell/ but are listed here with a
# QT_RESOURCE_ALIAS stripped back to the bare filename, so the module's
# resource path comes out as the expected ":/qt/qml/Win95Shell/Main.qml"
# rather than duplicating "Win95Shell" twice.
foreach(qml_file ${win95shell_qml_files})
    set_source_files_properties(qml/Win95Shell/${qml_file} PROPERTIES
        QT_RESOURCE_ALIAS ${qml_file}
    )
endforeach()

set_source_files_properties(qml/Win95Shell/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

set(win95shell_qml_paths "")
foreach(qml_file ${win95shell_qml_files})
    list(APPEND win95shell_qml_paths "qml/Win95Shell/${qml_file}")
endforeach()

qt_add_qml_module(win95compositor
    URI Win95Shell
    VERSION 1.0
    QML_FILES ${win95shell_qml_paths}
    RESOURCE_PREFIX /qt/qml
)

target_link_libraries(win95compositor PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::WaylandCompositor
    PkgConfig::XWM
    PkgConfig::LIBINPUT
    ${CMAKE_DL_LIBS}
    Qt6::DBus
    Qt6::GuiPrivate
    win95uiplugin # shared Win95Ui controls (dialogs, buttons) from apps/common
)

endif()

# --- bundled programs --------------------------------------------------------
# Each lives in apps/<name>/ as its own Wayland client executable, built into
# the same output directory as win95shell so its Launcher finds it.

# the compositor (wlroots, C) and the test tools (w95input...)
include(GNUInstallDirs)
add_subdirectory(compositor)    # wayland95-compositor
add_subdirectory(tests/tools)   # w95input... (tests/run.sh; not installed)

add_subdirectory(apps/common)   # Win95Ui shared QML controls
add_subdirectory(shell)         # win95shell: the taskbar, desktop and Start menu
add_subdirectory(apps/files)    # win95files
add_subdirectory(apps/notepad)  # win95notepad
add_subdirectory(apps/control)  # win95control
add_subdirectory(apps/volume)   # win95volume
add_subdirectory(apps/sysmon)   # win95sysmon
add_subdirectory(apps/notify)   # win95notify (command line)
add_subdirectory(apps/portal)   # win95portal (file dialogs for other programs)
add_subdirectory(apps/keyring)  # win95keyring (the Secret Service), pam_wayland95_keyring
add_subdirectory(apps/imagewriter) # win95imagewriter (disk images to USB drives)
add_subdirectory(apps/disks)    # win95disks (Disk Manager: partitions, S.M.A.R.T.)
add_subdirectory(apps/machines) # win95machines (Virtual Machines: other systems in QEMU)
add_subdirectory(apps/games)    # win95solitaire, win95mines
add_subdirectory(apps/repos)    # win95repos
add_subdirectory(apps/markdown) # win95markdown
add_subdirectory(apps/photos)   # win95photos (Photo Gallery)
add_subdirectory(apps/calc)     # win95calc
add_subdirectory(apps/calendar) # win95calendar (Calendar), win95event (its events from the command line)
add_subdirectory(apps/email)    # win95email
add_subdirectory(apps/web)      # win95web
add_subdirectory(apps/athenaeum) # win95athenaeum (Athenaeum: offline Wikipedia, KAthenaeum)
add_subdirectory(apps/tradinglab) # win95tradinglab (Trading Lab: paper trading, charts, Claude)
add_subdirectory(apps/netmanager) # win95netmanager (Network Manager: devices' web pages)
add_subdirectory(apps/studio)   # win95studio, win95apprun

pkg_check_modules(VTERM IMPORTED_TARGET vterm)
if(VTERM_FOUND)
    add_subdirectory(apps/terminal)
else()
    message(WARNING "libvterm not found - skipping win95terminal. "
                    "Install it with: sudo apt-get install libvterm-dev")
endif()

find_package(LibArchive 3.3 QUIET)
if(LibArchive_FOUND)
    add_subdirectory(apps/archive) # win95archive (Archive Manager)
else()
    message(WARNING "libarchive not found - skipping win95archive. "
                    "Install it with: sudo apt-get install libarchive-dev")
endif()

# --- the login session -------------------------------------------------------
# "Wayland 95" in the login screen's session list (SDDM and GDM read
# share/wayland-sessions), the script it runs, and the portal choices for it.
include(GNUInstallDirs)
configure_file(session/wayland95.desktop.in ${CMAKE_BINARY_DIR}/wayland95.desktop @ONLY)
install(PROGRAMS session/wayland95-session DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_BINARY_DIR}/wayland95.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland-sessions)
install(FILES session/wayland95-portals.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal)
# which of our programs opens which files (Notepad for text, Photo Gallery
# for pictures...): the desktop's defaults, read when XDG_CURRENT_DESKTOP is
# Wayland95, after the user's own mimeapps.list
install(FILES session/wayland95-mimeapps.list DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# the session's fonts (FONTCONFIG_FILE, from wayland95-session)
install(FILES session/wayland95-fonts.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland95 RENAME fonts.conf)
# the skins (skins/README.md): installed, and next to the programs for
# running from the build tree
install(DIRECTORY skins/ DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland95/skins PATTERN README.md EXCLUDE)
file(GLOB_RECURSE _skin_files CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}/skins skins/*/*)
set(_skin_copies)
foreach(_f ${_skin_files})
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/skins/${_f}
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/skins/${_f} ${CMAKE_BINARY_DIR}/skins/${_f}
        DEPENDS ${CMAKE_SOURCE_DIR}/skins/${_f})
    list(APPEND _skin_copies ${CMAKE_BINARY_DIR}/skins/${_f})
endforeach()
add_custom_target(skins ALL DEPENDS ${_skin_copies})
# win95portal: D-Bus starts it on demand; xdg-desktop-portal only looks for
# backends in its own folder (/usr/share/... whatever our prefix is)
configure_file(session/org.freedesktop.impl.portal.desktop.wayland95.service.in
               ${CMAKE_BINARY_DIR}/org.freedesktop.impl.portal.desktop.wayland95.service @ONLY)
install(FILES ${CMAKE_BINARY_DIR}/org.freedesktop.impl.portal.desktop.wayland95.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
set(WAYLAND95_PORTAL_DIR "/usr/share/xdg-desktop-portal/portals" CACHE PATH
    "Where xdg-desktop-portal looks for backends")
install(FILES session/wayland95.portal DESTINATION ${WAYLAND95_PORTAL_DIR})

# The login screen: an SDDM theme (sddm/wayland95). SDDM looks for themes only
# in its own folder, whatever our prefix. Installing it doesn't switch to it:
# /etc/sddm.conf.d/ does that (the live ISO's does, see live/config).
set(WAYLAND95_SDDM_THEMES_DIR "/usr/share/sddm/themes" CACHE PATH "Where SDDM looks for login themes")
install(DIRECTORY sddm/wayland95 DESTINATION ${WAYLAND95_SDDM_THEMES_DIR})
# its Home Panel look's files: copies of the skin's, as the login screen can't
# count on the desktop's folders (sddm/assets.txt lists them; tests/login.sh
# reads it too)
file(STRINGS sddm/assets.txt _login_assets REGEX "^[^#]")
foreach(_asset IN LISTS _login_assets)
    install(FILES skins/${_asset} DESTINATION ${WAYLAND95_SDDM_THEMES_DIR}/wayland95/home-panel)
endforeach()

# The boot menu: a GRUB theme (grub/wayland95; its pictures are drawn by
# grub/make-theme.py), with fonts made here from Liberation Sans and Mono.
# Installing it doesn't switch to it: GRUB_THEME in /etc/default/grub.d/
# does that, then update-grub (the live ISO's does, see live/config).
set(WAYLAND95_GRUB_THEMES_DIR "/usr/share/grub/themes" CACHE PATH "Where GRUB themes go")
find_program(GRUB_MKFONT NAMES grub-mkfont grub2-mkfont)
set(_liberation_dirs /usr/share/fonts/truetype/liberation /usr/share/fonts/liberation-sans
    /usr/share/fonts/liberation-mono /usr/share/fonts/liberation)
find_file(LIBERATION_SANS LiberationSans-Regular.ttf PATHS ${_liberation_dirs} NO_DEFAULT_PATH)
find_file(LIBERATION_SANS_BOLD LiberationSans-Bold.ttf PATHS ${_liberation_dirs} NO_DEFAULT_PATH)
find_file(LIBERATION_MONO LiberationMono-Regular.ttf PATHS ${_liberation_dirs} NO_DEFAULT_PATH)
if(GRUB_MKFONT AND LIBERATION_SANS AND LIBERATION_SANS_BOLD AND LIBERATION_MONO)
    # theme.txt names them "W95 Sans Regular 12" and so on. The small sizes
    # cover Latin text; the banner's only ASCII; the command line's
    # everything (GRUB's own unicode.pf2 fills in what Liberation lacks).
    set(_latin 0x20-0x7e,0xa0-0x17f,0x2010-0x2027,0x20ac-0x20ac)
    set(_grub_fonts)
    foreach(_font
            "sans-12|12|W95 Sans|${LIBERATION_SANS}|${_latin}"
            "sans-bold-12|12|W95 Sans|${LIBERATION_SANS_BOLD}|${_latin}"
            "sans-26|26|W95 Sans|${LIBERATION_SANS}|0x20-0x7e"
            "sans-bold-26|26|W95 Sans|${LIBERATION_SANS_BOLD}|0x20-0x7e"
            "mono-14|14|W95 Mono|${LIBERATION_MONO}|")
        string(REPLACE "|" ";" _font "${_font}")
        list(GET _font 0 _name)
        list(GET _font 1 _size)
        list(GET _font 2 _family)
        list(GET _font 3 _ttf)
        list(GET _font 4 _range)
        set(_out ${CMAKE_BINARY_DIR}/grub/${_name}.pf2)
        set(_range_args)
        if(_range)
            set(_range_args -r ${_range})
        endif()
        add_custom_command(OUTPUT ${_out}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/grub
            COMMAND ${GRUB_MKFONT} -s ${_size} -n "${_family}" ${_range_args} -o ${_out} ${_ttf}
            DEPENDS ${_ttf} VERBATIM)
        list(APPEND _grub_fonts ${_out})
    endforeach()
    add_custom_target(grub-theme-fonts ALL DEPENDS ${_grub_fonts})
    install(DIRECTORY grub/wayland95 DESTINATION ${WAYLAND95_GRUB_THEMES_DIR})
    install(FILES ${_grub_fonts} DESTINATION ${WAYLAND95_GRUB_THEMES_DIR}/wayland95)
else()
    message(STATUS "No grub-mkfont or Liberation fonts: the boot menu theme isn't installed "
                   "(sudo apt install grub-common fonts-liberation)")
endif()

# Control Panel > Services: its root helper, and the polkit action that lets
# pkexec run it (polkit reads actions only from /usr/share, whatever our prefix)
install(PROGRAMS session/wayland95-services DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/wayland95)
# Control Panel > Backup's engine (cron runs it): next to the programs in a
# build tree too, where the applet and the desktop look first
install(PROGRAMS session/wayland95-backup DESTINATION ${CMAKE_INSTALL_BINDIR})
file(CREATE_LINK ${CMAKE_SOURCE_DIR}/session/wayland95-backup ${CMAKE_BINARY_DIR}/wayland95-backup SYMBOLIC)
set(WAYLAND95_SERVICES_HELPER "${CMAKE_INSTALL_FULL_LIBEXECDIR}/wayland95/wayland95-services")
configure_file(session/org.wayland95.services.policy.in ${CMAKE_BINARY_DIR}/org.wayland95.services.policy @ONLY)
set(WAYLAND95_POLKIT_ACTIONS_DIR "/usr/share/polkit-1/actions" CACHE PATH "Where polkit looks for actions")
install(FILES ${CMAKE_BINARY_DIR}/org.wayland95.services.policy DESTINATION ${WAYLAND95_POLKIT_ACTIONS_DIR})
# Start menu > Open as Admin (Root): the desktop's helper that runs a
# program as root on the user's display, and its polkit action
install(PROGRAMS session/wayland95-run-as-admin DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/wayland95)
set(WAYLAND95_RUN_AS_ADMIN_HELPER "${CMAKE_INSTALL_FULL_LIBEXECDIR}/wayland95/wayland95-run-as-admin")
configure_file(session/org.wayland95.run-as-admin.policy.in ${CMAKE_BINARY_DIR}/org.wayland95.run-as-admin.policy @ONLY)
install(FILES ${CMAKE_BINARY_DIR}/org.wayland95.run-as-admin.policy DESTINATION ${WAYLAND95_POLKIT_ACTIONS_DIR})
