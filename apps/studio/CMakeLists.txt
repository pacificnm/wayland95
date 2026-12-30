# Wayland Studio: make Wayland 95 apps (Start > Programs > Programming).
#
#   win95apprt   (runtime/) what a made app is built from: the ORM
#                (AppDatabase), the elements (App*.qml), the compiler that
#                turns a project into QML and a program file, and `App`
#   win95apprun  (runner/)  runs a project or, with a compiled app on the end
#                of its file, is that app's program
#   win95studio             the Studio: Data Designer, form designer, code,
#                           and the Assistant (a model in Ollama with the MCP tools)
#   win95studio-mcp (mcp/)  the Studio's tools for Claude: an MCP server that
#                           makes and changes projects

find_package(Qt6 REQUIRED COMPONENTS Sql)

# --- the tab engine: reads Guitar Pro and MusicXML files (App.tabs) ------------
add_subdirectory(runtime/tabengine)
add_subdirectory(../../tests/studio/tabengine ${CMAKE_CURRENT_BINARY_DIR}/tabengine-tests)

# --- the runtime: the Win95App QML module, static like Win95Ui ---------------
qt_add_library(win95apprt STATIC)

set(win95app_qml
    AppElement.qml
    AppForm.qml
    AppMessageWindow.qml
    AppLabel.qml
    AppTextBox.qml
    AppButton.qml
    AppCheckBox.qml
    AppOptionButton.qml
    AppComboBox.qml
    AppListBox.qml
    AppFrame.qml
    AppImage.qml
    AppShape.qml
    AppDataGrid.qml
    AppMenuBar.qml
    AppNumberBox.qml
    AppToolBar.qml
    AppDateTimePicker.qml
    AppMediaPlayer.qml
    AppAiChat.qml
    AppGraph.qml
    AppTimer.qml
    AppSlider.qml
    AppProgressBar.qml
    AppVisualizer.qml
    AppEqualizer.qml
    AppRecorder.qml
    AppWaveform.qml
    AppStatusBar.qml
    AppTabControl.qml
    AppTabPlayer.qml
    AppTreeView.qml
    AppTuner.qml
    AppPrintWindow.qml
    AppPrinting.qml
    AppFileWindow.qml
    AppSecretsPrompt.qml
)
set(win95app_qml_paths "")
foreach(f ${win95app_qml})
    set_source_files_properties(runtime/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND win95app_qml_paths runtime/${f})
endforeach()
set_source_files_properties(runtime/elements.json PROPERTIES QT_RESOURCE_ALIAS elements.json)
set_source_files_properties(runtime/anchors.js PROPERTIES QT_RESOURCE_ALIAS anchors.js)

qt_add_qml_module(win95apprt
    URI Win95App
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    QML_FILES ${win95app_qml_paths}
    RESOURCES runtime/elements.json runtime/anchors.js
    SOURCES
        runtime/appdatabase.h
        runtime/appdatabase.cpp
        runtime/fieldrules.h
        runtime/fieldrules.cpp
        runtime/datetimes.h
        runtime/datetimes.cpp
        runtime/appsecrets.h
        runtime/appsecrets.cpp
        runtime/apphttp.h
        runtime/apphttp.cpp
        runtime/appdesktop.h
        runtime/appdesktop.cpp
        runtime/appai.h
        runtime/appai.cpp
        runtime/openapi.h
        runtime/graphql.h
        runtime/appcalendar.cpp
        runtime/appcalendar.h
        runtime/appsystem.cpp
        runtime/appsystem.h
        runtime/assistantchats.cpp
        runtime/assistantchats.h
        runtime/helppages.cpp
        runtime/helppages.h
        runtime/panelogs.cpp
        runtime/panelogs.h
        runtime/testscripts.cpp
        runtime/testscripts.h
        runtime/testside.cpp
        runtime/testside.h
        runtime/applive.cpp
        runtime/applive.h
        runtime/openapi.cpp
        runtime/graphql.cpp
        runtime/apiclient.h
        runtime/apiclient.cpp
        runtime/aiclient.h
        runtime/aiclient.cpp
        runtime/appcompiler.h
        runtime/appcompiler.cpp
        runtime/appruntime.h
        runtime/appruntime.cpp
        runtime/appaudio.h
        runtime/appaudio.cpp
        runtime/wavfile.h
        runtime/wavfile.cpp
        runtime/sounddecode.h
        runtime/sounddecode.cpp
        runtime/apprecorder.h
        runtime/apprecorder.cpp
        runtime/appwaveform.h
        runtime/appwaveform.cpp
        runtime/appaudiotools.h
        runtime/appaudiotools.cpp
        runtime/audioprocess.h
        runtime/audioprocess.cpp
        runtime/audioencode.h
        runtime/audioencode.cpp
        runtime/soundfiles.h
        runtime/soundfiles.cpp
        runtime/levelreport.h
        runtime/levelreport.cpp
        runtime/appfiles.h
        runtime/appfiles.cpp
        runtime/appdrives.h
        runtime/appdrives.cpp
        runtime/appcd.h
        runtime/appcd.cpp
        runtime/cdread.h
        runtime/cdread.cpp
        runtime/appmpris.h
        runtime/appmpris.cpp
        runtime/apptabs.h
        runtime/apptabs.cpp
        runtime/apptabplayer.h
        runtime/apptabplayer.cpp
        runtime/tabaudio.h
        runtime/tabaudio.cpp
        runtime/tabpaint.h
        runtime/tabpaint.cpp
        runtime/reportprint.h
        runtime/reportprint.cpp
        runtime/tabprint.h
        runtime/tabprint.cpp
        runtime/appprinters.h
        runtime/appprinters.cpp
        runtime/apptuner.h
        runtime/apptuner.cpp
)
find_package(Qt6 REQUIRED COMPONENTS Network Multimedia DBus WebSockets)
target_link_libraries(win95apprt PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Sql Qt6::Network Qt6::Multimedia Qt6::DBus Qt6::WebSockets win95ui)
target_link_libraries(win95apprt PRIVATE tabengine)
target_include_directories(win95apprt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/runtime)

# --- the runner ---------------------------------------------------------------
qt_add_executable(win95apprun runner/main.cpp)
set_target_properties(win95apprun PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_include_directories(win95apprun PRIVATE runtime)
target_link_libraries(win95apprun PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::Qml
    Qt6::Quick
    Qt6::Sql
    Qt6::DBus
    Qt6::Multimedia
    win95apprtplugin
    win95uiplugin
)
install(TARGETS win95apprun RUNTIME DESTINATION bin)

# --- the Studio ---------------------------------------------------------------
qt_add_executable(win95studio
    src/main.cpp
    src/studiotools.h
    src/studiotools.cpp
    src/appdebugger.h
    src/appdebugger.cpp
    src/projectfiles.h
    src/projectfiles.cpp
    src/codehighlighter.h
    src/codehighlighter.cpp
    src/studioagent.h
    src/studioagent.cpp
    src/claudeagent.h
    src/claudeagent.cpp
    src/transcriptmodel.h
    src/transcriptmodel.cpp
    src/attachments.h
    src/attachments.cpp
)
set_target_properties(win95studio PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_include_directories(win95studio PRIVATE src runtime ${CMAKE_SOURCE_DIR}/apps/common)

qt_add_qml_module(win95studio
    URI Win95Studio
    VERSION 1.0
    QML_FILES
        Main.qml
        FormDesigner.qml
        CodeWindow.qml
        TableDesigner.qml
        PropertyGrid.qml
        DebugPane.qml
        StudioDialogs.qml
        NetworkWindow.qml
        SourceControl.qml
        DiffView.qml
        netmocks.js
        Label95.qml
        AssistantPane.qml
        ChatInput.qml
        codeassist.js
    RESOURCE_PREFIX /qt/qml
)

# the manual (Help): installed in share/wayland95/studio-manual; a build
# that isn't installed reads it from the source tree
include(GNUInstallDirs)
target_compile_definitions(win95studio PRIVATE
    WAYLAND95_STUDIO_MANUAL="${CMAKE_INSTALL_FULL_DATADIR}/wayland95/studio-manual"
    WAYLAND95_STUDIO_MANUAL_SOURCE="${CMAKE_SOURCE_DIR}/docs/studio-manual")
install(DIRECTORY ${CMAKE_SOURCE_DIR}/docs/studio-manual/
        DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland95/studio-manual
        FILES_MATCHING PATTERN "*.md" PATTERN "*.png"
                       PATTERN "bookclub.w95proj" PATTERN "bookclub.db")

target_link_libraries(win95studio PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Sql
    Qt6::Network
    win95apprtplugin
    win95uiplugin
)

install(TARGETS win95studio RUNTIME DESTINATION bin)

# --- the MCP server (Claude builds apps with it) ----------------------------------
qt_add_executable(win95studio-mcp mcp/main.cpp)
set_target_properties(win95studio-mcp PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_include_directories(win95studio-mcp PRIVATE runtime ${CMAKE_SOURCE_DIR}/apps/common)
qt_add_resources(win95studio-mcp "studiomcp"
    PREFIX /studio-mcp
    BASE mcp
    FILES mcp/reference.md)
# (the code window's lists: what code can use, for studio_reference)
set_source_files_properties(codeassist.js PROPERTIES QT_RESOURCE_ALIAS codeassist.js)
qt_add_resources(win95studio-mcp "studiomcpcode"
    PREFIX /studio-mcp
    FILES codeassist.js)
target_compile_definitions(win95studio-mcp PRIVATE
    WAYLAND95_STUDIO_MANUAL="${CMAKE_INSTALL_FULL_DATADIR}/wayland95/studio-manual"
    WAYLAND95_STUDIO_MANUAL_SOURCE="${CMAKE_SOURCE_DIR}/docs/studio-manual")
target_link_libraries(win95studio-mcp PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Sql
    win95apprtplugin
    win95uiplugin
)
install(TARGETS win95studio-mcp RUNTIME DESTINATION bin)
