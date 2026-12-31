import QtQuick
import Win95Ui

// A line (or, with `width` set, a paragraph) of text in the program's font.
Text {
    wrapMode: Text.WordWrap
    color: Theme.text
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSize
}
