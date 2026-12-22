# tabengine: Wayland Studio's own tab engine (App.tabs and the TabPlayer).
# It reads Guitar Pro and MusicXML files into a score and a song to play, and
# lays the score out as tab or notation, and plays the song through FluidSynth. Plain C++20, no Qt; it started from
# the song code of Krate (https://github.com/pacificnm/krate), and is its own now.
find_package(ZLIB REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FLUIDSYNTH REQUIRED IMPORTED_TARGET fluidsynth)
add_library(tabengine STATIC
    ChordSheet.h ChordSheet.cpp
    Gp345File.h Gp345File.cpp
    GpFile.h GpFile.cpp
    GpxFile.h GpxFile.cpp
    Lyrics.h Lyrics.cpp
    MidiFile.h MidiFile.cpp
    MidiWriter.h MidiWriter.cpp
    MusicXml.h MusicXml.cpp
    Pitch.h Pitch.cpp
    Player.h Player.cpp
    Score.h
    Song.h Song.cpp
    Synth.h Synth.cpp
    TabFile.h TabFile.cpp
    TabInfo.h TabInfo.cpp
    TabLayout.h TabLayout.cpp
    Text.h Text.cpp
    Timeline.h Timeline.cpp
    Transpose.h Transpose.cpp
    Xml.h Xml.cpp
    Zip.h Zip.cpp
)
set_target_properties(tabengine PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON AUTOMOC OFF)
target_include_directories(tabengine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_options(tabengine PRIVATE -Wall -Wextra)
target_link_libraries(tabengine PRIVATE ZLIB::ZLIB PkgConfig::FLUIDSYNTH)
