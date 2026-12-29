import QtQuick
import Win95Ui as Ui

// The classic Win95 3D border, two pixels deep: highlight on the top+left
// and shadow on the bottom+right when raised, the reverse when sunken. The
// shared controls' (Ui.Bevel), which also draws what a flat skin has
// instead (`role`, `active`).
Ui.Bevel {
    property bool raised: true
    property int thickness: Theme.bevelThickness // kept for compatibility; always 2

    style: raised ? "raised" : "sunken"
}
