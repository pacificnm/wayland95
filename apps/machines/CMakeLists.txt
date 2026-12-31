# win95machines - Virtual Machines (a standalone Wayland client): runs other
# computers and their systems (old Unix, DOS...) in QEMU: a list of machines,
# a New Machine wizard with presets, start, stop and snapshots. QEMU runs as
# a program of its own, one per machine, and goes on when this one is closed;
# they talk over QMP (a socket in the user's runtime folder).

find_package(Qt6 REQUIRED COMPONENTS Network)

qt_add_executable(win95machines
    src/main.cpp
    src/machine.h
    src/machine.cpp
    src/machinemanager.h
    src/machinemanager.cpp
    src/qmp.h
    src/qmp.cpp
)

set_target_properties(win95machines PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)

target_include_directories(win95machines PRIVATE src ${CMAKE_SOURCE_DIR}/apps/common)

qt_add_qml_module(win95machines
    URI Win95Machines
    VERSION 1.0
    QML_FILES
        Main.qml
        GroupBox95.qml
        Label95.qml
        FileRow.qml
        MachineIcon.qml
        NewMachineDialog.qml
        SettingsDialog.qml
        SnapshotsDialog.qml
        CommandDialog.qml
    RESOURCES
        presets.json
    RESOURCE_PREFIX /qt/qml
)

target_link_libraries(win95machines PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Network
    win95uiplugin
)

install(TARGETS win95machines RUNTIME DESTINATION bin)
