# win95calendar - Calendar: the desktop calendar's events by day, week or
# month, and New Event (repeating, reminders). Start > Programs >
# Accessories > Calendar, or the clock's pop-up.
# win95event - the same events from the command line, for scripts and other
# programs (the events themselves: apps/common/calendarevents.h).

qt_add_executable(win95calendar
    src/main.cpp
)

set_target_properties(win95calendar PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)

target_include_directories(win95calendar PRIVATE src ${CMAKE_SOURCE_DIR}/apps/common)

qt_add_qml_module(win95calendar
    URI Win95Calendar
    VERSION 1.0
    QML_FILES
        Main.qml
        MonthView.qml
        TimeGridView.qml
        EventEditor.qml
        DateField.qml
    RESOURCE_PREFIX /qt/qml
)

target_link_libraries(win95calendar PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    win95uiplugin
)

qt_add_executable(win95event
    src/eventcli.cpp
)
set_target_properties(win95event PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)
target_include_directories(win95event PRIVATE ${CMAKE_SOURCE_DIR}/apps/common)
target_link_libraries(win95event PRIVATE
    Qt6::Core
    Qt6::Qml
    win95uiplugin
)

install(TARGETS win95calendar win95event RUNTIME DESTINATION bin)
install(FILES win95calendar.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
