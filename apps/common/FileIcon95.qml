import QtQuick

// FileIcon95: a file's icon by its type, Win95-style, drawn from rectangles
// and Icon95's glyphs (no artwork). Designed on a 32x32 grid and scaled
// for 16px lists (the details view, the file dialogs). The kinds are
// FileTypes::iconKind's (filetypes.h), which the C++ side picks from the
// file's MIME type:
//
//   folder home drive removable network             places
//   text script web markdown document spreadsheet   documents (a page with
//   presentation pdf image audio video archive font  a mark of their type)
//   exec                                            a program
//   file                                            anything else
//
//   FileIcon95 { kind: "image" }               // 32x32
//   FileIcon95 { kind: "web"; size: 16 }        // for a list
Item {
    id: icon

    property string kind: "file"
    property bool symlink: false
    property bool selected: false
    property int size: 32

    width: size
    height: size

    // the skin's own, if it has one
    readonly property string skinArt: Theme.icon(["file-" + kind, kind], size)
    SkinIcon { anchors.fill: parent; source: icon.skinArt }
    SkinIcon {
        visible: icon.skinArt !== "" && icon.symlink
        y: parent.height - height
        width: Math.round(parent.width * 0.42); height: width
        source: icon.skinArt !== "" ? Theme.icon(["shortcut"], width) : ""
    }

    Item {
        id: art
        visible: icon.skinArt === ""
        width: 32
        height: 32
        scale: icon.size / 32
        transformOrigin: Item.TopLeft
        // smaller than drawn: rendered at 32 and shrunk smoothly, so the
        // 1px outlines stay (grey) instead of dropping out
        layer.enabled: icon.size < 32
        layer.smooth: true
        layer.mipmap: true

        readonly property bool isPage: ["file", "text", "script", "web", "markdown", "document", "spreadsheet",
                                        "presentation", "pdf", "image", "audio", "video", "archive", "font"].indexOf(icon.kind) >= 0

        // --- folder / home -------------------------------------------------
        Item {
            visible: icon.kind === "folder" || icon.kind === "home"
            anchors.fill: parent
            Rectangle { x: 2; y: 6; width: 12; height: 5; color: "#e8c048"; border.color: "#806000" }
            Rectangle { x: 2; y: 9; width: 28; height: 19; color: "#f8d878"; border.color: "#806000" }
            Rectangle { x: 3; y: 10; width: 26; height: 1; color: "#fff0b0" }
            Text {
                visible: icon.kind === "home"
                anchors.horizontalCenter: parent.horizontalCenter
                y: 9
                text: "⌂"
                color: "#004080"
                font.pixelSize: 17
                font.bold: true
            }
        }

        // --- drive -----------------------------------------------------------
        Item {
            visible: icon.kind === "drive"
            anchors.fill: parent
            Rectangle { x: 1; y: 11; width: 30; height: 13; color: "#c0c0c0"; border.color: "#000000" }
            Rectangle { x: 2; y: 12; width: 28; height: 1; color: "#ffffff" }
            Rectangle { x: 4; y: 19; width: 16; height: 2; color: "#808080" }
            Rectangle { x: 25; y: 18; width: 3; height: 3; color: "#00e000"; border.color: "#006000" }
        }

        // --- network: a drive on a cable (a mapped network folder) -----------
        Item {
            visible: icon.kind === "network"
            anchors.fill: parent
            Rectangle { x: 1; y: 5; width: 30; height: 13; color: "#c0c0c0"; border.color: "#000000" }
            Rectangle { x: 2; y: 6; width: 28; height: 1; color: "#ffffff" }
            Rectangle { x: 4; y: 13; width: 16; height: 2; color: "#808080" }
            Rectangle { x: 25; y: 12; width: 3; height: 3; color: "#00e000"; border.color: "#006000" }
            Rectangle { x: 15; y: 18; width: 2; height: 7; color: "#000000" }
            Rectangle { x: 2; y: 25; width: 28; height: 4; color: "#00a000"; border.color: "#004000" }
            Rectangle { x: 3; y: 26; width: 26; height: 1; color: "#80e080" }
        }

        // --- removable: a USB stick ------------------------------------------
        Item {
            visible: icon.kind === "removable"
            anchors.fill: parent
            Rectangle { x: 22; y: 12; width: 8; height: 8; color: "#c0c0c0"; border.color: "#000000" }
            Rectangle { x: 25; y: 14; width: 2; height: 1; color: "#000000" }
            Rectangle { x: 25; y: 17; width: 2; height: 1; color: "#000000" }
            Rectangle { x: 2; y: 9; width: 21; height: 14; radius: 2; color: "#2050b0"; border.color: "#000000" }
            Rectangle { x: 4; y: 11; width: 17; height: 2; color: "#5080e0" }
            Rectangle { x: 5; y: 16; width: 10; height: 3; color: "#ffffff"; border.color: "#000040" }
            Rectangle { x: 18; y: 16; width: 2; height: 2; color: "#00e000" }
        }

        // --- executable: a little application window -------------------------
        Item {
            visible: icon.kind === "exec"
            anchors.fill: parent
            Rectangle { x: 2; y: 5; width: 28; height: 22; color: "#ffffff"; border.color: "#000000" }
            Rectangle { x: 3; y: 6; width: 26; height: 5; color: "#000080" }
            Rectangle { x: 25; y: 7; width: 3; height: 3; color: "#c0c0c0" }
            Rectangle { x: 6; y: 15; width: 20; height: 2; color: "#c0c0c0" }
            Rectangle { x: 6; y: 20; width: 14; height: 2; color: "#c0c0c0" }
        }

        // --- documents: page with a folded corner ----------------------------
        Item {
            visible: art.isPage
            anchors.fill: parent

            Rectangle { x: 6; y: 1; width: 21; height: 30; color: "#ffffff"; border.color: "#000000" }
            // folded corner
            Rectangle { x: 21; y: 1; width: 6; height: 6; color: "#c0c0c0"; border.color: "#000000" }

            // text lines
            Column {
                visible: icon.kind === "text" || icon.kind === "file"
                x: 9; y: 9
                spacing: 3
                Repeater {
                    model: icon.kind === "text" ? 6 : 0
                    Rectangle { width: index % 3 === 2 ? 9 : 15; height: 1; color: "#000080" }
                }
            }
            // video: film strip
            Item {
                visible: icon.kind === "video"
                x: 9; y: 9; width: 15; height: 16
                Rectangle { anchors.fill: parent; color: "#000000" }
                Rectangle { x: 4; y: 3; width: 7; height: 10; color: "#4080c0" }
                Column {
                    x: 1; y: 1; spacing: 2
                    Repeater { model: 5; Rectangle { width: 2; height: 1; color: "#ffffff" } }
                }
                Column {
                    x: 12; y: 1; spacing: 2
                    Repeater { model: 5; Rectangle { width: 2; height: 1; color: "#ffffff" } }
                }
            }
            // archive: a zipper
            Column {
                visible: icon.kind === "archive"
                x: 15; y: 3
                Repeater {
                    model: 9
                    Rectangle { width: 3; height: 3; color: index % 2 ? "#808080" : "#404040" }
                }
            }
            // document: a word processor's blue title band over text
            Item {
                visible: icon.kind === "document"
                Rectangle { x: 7; y: 9; width: 19; height: 6; color: "#2050b0" }
                Rectangle { x: 9; y: 11; width: 9; height: 2; color: "#ffffff" }
                Column {
                    x: 9; y: 18; spacing: 3
                    Repeater { model: 3; Rectangle { width: index === 2 ? 9 : 15; height: 1; color: "#000000" } }
                }
            }
            // markdown: the "M down-arrow" mark
            Rectangle {
                visible: icon.kind === "markdown"
                x: 8; y: 12; width: 17; height: 11
                color: "#ffffff"
                border.color: "#000000"
                Rectangle { x: 2; y: 2; width: 2; height: 7; color: "#000000" }
                Rectangle { x: 4; y: 3; width: 1; height: 2; color: "#000000" }
                Rectangle { x: 5; y: 4; width: 1; height: 2; color: "#000000" }
                Rectangle { x: 6; y: 3; width: 1; height: 2; color: "#000000" }
                Rectangle { x: 7; y: 2; width: 2; height: 7; color: "#000000" }
                Rectangle { x: 12; y: 2; width: 1; height: 5; color: "#000000" }
                Rectangle { x: 10; y: 6; width: 5; height: 1; color: "#000000" }
                Rectangle { x: 11; y: 7; width: 3; height: 1; color: "#000000" }
            }
            // font: a serif A
            Text {
                visible: icon.kind === "font"
                x: 8; y: 7; width: 17
                horizontalAlignment: Text.AlignHCenter
                text: "A"
                color: "#000080"
                font.family: "serif"
                font.pixelSize: 20
                font.bold: true
            }
            // pdf: red band
            Rectangle {
                visible: icon.kind === "pdf"
                x: 7; y: 13; width: 19; height: 8
                color: "#c00000"
                Text {
                    anchors.centerIn: parent
                    text: "PDF"
                    color: "white"
                    font.pixelSize: 7
                    font.bold: true
                }
            }
        }

        // shortcut arrow overlay, bottom-left
        Rectangle {
            visible: icon.symlink
            x: 0; y: 20; width: 11; height: 11
            color: "#ffffff"
            border.color: "#000000"
            Text {
                anchors.centerIn: parent
                text: "↗"
                color: "#000000"
                font.pixelSize: 10
                font.bold: true
            }
        }
    }

    // Icon95's glyphs on the page (drawn at the icon's own size, so they
    // stay sharp in 16px lists): pictures, music, the web, code, tables,
    // charts
    Icon95 {
        readonly property var glyphs: ({ image: "picture", audio: "music", web: "globe", script: "code",
                                         spreadsheet: "table", presentation: "chart" })
        visible: name !== "" && icon.skinArt === ""
        name: glyphs[icon.kind] || ""
        size: Math.round(icon.size / 2)
        x: Math.round(icon.size * 8 / 32)
        y: Math.round(icon.size * 11 / 32)
    }

    // selected icons get a navy wash, like Win95's dithered highlight
    Rectangle {
        visible: icon.selected
        anchors.fill: parent
        color: icon.skinArt !== "" ? Theme.accentFill : "#000080"
        opacity: icon.skinArt !== "" ? 1 : 0.45
        radius: icon.skinArt !== "" ? Theme.selectionRadius : 0
    }
}
