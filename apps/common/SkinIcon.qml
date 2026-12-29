import QtQuick
import QtQuick.Window

// An icon of the skin's (skins/README.md, "Icons"): `source` is what
// Theme.icon() found, "" for none (then this draws nothing, and the
// component it's in draws Windows 95's own). Rendered at the display's own
// pixels, so it's sharp on a scaled one.
//
//   readonly property string art: Theme.icon(["web-" + kind, kind], size)
//   SkinIcon { anchors.fill: parent; source: icon.art; dim: !icon.enabled }
Image {
    property bool dim: false // disabled

    visible: source.toString() !== ""
    opacity: dim ? 0.38 : 1
    fillMode: Image.PreserveAspectFit
    sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
}
