import QtQuick
import Win95Ui

// Tuner: hears one note at a time from a recording device (a guitar on a USB
// interface, a microphone) and says which it is and how far from in tune.
//
//   tuner1.start()  stop()  listening = true      it hears nothing until then, and stops as its form closes
//   tuner1.device = "alsa_input.usb-..."          a recording device's id or name ("": the default)
//   tuner1.frequency (Hz, 0: no clear note)  note ("C#")  octave (4)  midi (61)  cents (-50 to 50)
//   tuner1.inTune  inTuneCents (5)  confidence (0 to 1)  level (0 to 1)  error
//   tuner1.target = 40     measure against this note (a string's), not the nearest: -1 is the nearest
//   tuner1.a4 = 442        what A4 is, 430 to 450 Hz     smoothing (0 to 10)
//   tuner1.noteName(40) ("E2")   frequencyOf(40) (82.41)
//
// ShowNeedle draws the note, a needle over its scale, and the Hz; without it
// nothing is drawn, for a form that shows it its own way.
AppElement {
    id: tuner

    property string device: ""
    property bool listening: false
    property real a4: 440
    property int target: -1
    property bool showNeedle: true
    property int smoothing: 4
    property int inTuneCents: 5
    property string borderStyle: "Sunken"

    readonly property real frequency: core.frequency
    readonly property string note: core.note
    readonly property int octave: core.octave
    readonly property int midi: core.midi
    readonly property real cents: core.cents
    readonly property real confidence: core.confidence
    readonly property bool inTune: core.inTune
    readonly property real level: core.level
    readonly property string deviceName: core.deviceName
    readonly property string error: core.error
    readonly property string failure: core.failure

    signal pitchRead()
    signal inTuneTurned()
    signal failed()

    defaultBack: "#ffffff"
    activeFocusOnTab: false

    function start() { listening = true; return listening; }
    function stop() { listening = false; }
    function noteName(midi) { return core.noteName(Math.round(Number(midi))); }
    function frequencyOf(midi) { return Math.round(core.frequencyOf(Number(midi)) * 100) / 100; }
    // (Test.tunerFeed)
    function testFeed(sound, ms) {
        if (typeof sound === "number")
            core.feedTone(sound, ms);
        else
            core.feed(sound);
    }

    property bool made: false
    onListeningChanged: follow()
    function follow() {
        if (designMode || !made)
            return;
        if (listening && !core.listening)
            core.start();
        else if (!listening)
            core.stop();
    }
    Component.onCompleted: Qt.callLater(function () { tuner.made = true; tuner.follow(); })
    Component.onDestruction: core.stop()

    TunerEngine {
        id: core
        testing: !!(tuner.form && tuner.form.app && tuner.form.app.testing)
        device: tuner.device
        a4: tuner.a4
        target: tuner.target
        smoothing: tuner.smoothing
        inTuneCents: tuner.inTuneCents
        onPitchRead: tuner.pitchRead()
        onInTuneTurned: tuner.inTuneTurned()
        onFailed: {
            tuner.listening = false;
            tuner.failed();
        }
    }

    Item {
        id: dial
        anchors.fill: parent
        visible: tuner.showNeedle || tuner.designMode
        opacity: tuner.showNeedle ? 1 : 0.35
        // (at design time: an A a little flat)
        readonly property bool heard: tuner.designMode || core.frequency > 0
        readonly property real cents: tuner.designMode ? -8 : core.cents
        readonly property bool good: !tuner.designMode && core.inTune
        readonly property color ink: tuner.foreColor !== "" ? tuner.foreColor : "#000000"
        readonly property color mark: good ? "#008000" : "#c00000"

        Rectangle {
            anchors.fill: parent
            color: tuner.fillColor
            border.width: tuner.borderStyle === "Single" ? 1 : 0
            border.color: Theme.text
        }

        // the note, its octave small beside it
        Item {
            id: name
            width: parent.width
            height: parent.height * 0.46
            Text {
                id: letter
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                text: tuner.designMode ? "A" : core.note !== "" ? core.note : "–"
                color: !dial.heard ? "#a0a0a0" : dial.good ? dial.mark : dial.ink
                font.family: tuner.family
                font.bold: true
                font.pixelSize: Math.max(8, Math.min(parent.height * 0.86, tuner.width / 4))
            }
            Text {
                anchors.left: letter.right
                anchors.leftMargin: 2
                anchors.baseline: letter.baseline
                visible: tuner.designMode || core.midi >= 0
                text: tuner.designMode ? "2" : String(core.octave)
                color: letter.color
                font.family: tuner.family
                font.pixelSize: Math.max(7, letter.font.pixelSize * 0.4)
            }
        }

        // the scale, -50 to +50 cents, green in the middle
        Item {
            id: ruler
            x: Math.max(14, parent.width * 0.06)
            y: name.height + 4
            width: parent.width - 2 * x
            height: Math.max(10, parent.height * 0.26)
            function at(cents) { return width * (cents + 50) / 100; }
            Rectangle {
                x: ruler.at(-tuner.inTuneCents)
                width: ruler.at(tuner.inTuneCents) - x
                height: parent.height
                color: "#c0e8c0"
            }
            Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: dial.ink }
            Repeater {
                model: 11
                delegate: Rectangle {
                    required property int index
                    readonly property bool big: index % 5 === 0
                    x: Math.round(ruler.at(index * 10 - 50)) - (index === 10 ? 1 : 0)
                    y: parent.height - height
                    width: 1
                    height: parent.height * (big ? 0.6 : 0.3)
                    color: dial.ink
                }
            }
            Rectangle {
                visible: dial.heard
                x: Math.round(ruler.at(Math.max(-50, Math.min(50, dial.cents)))) - 1
                width: 3
                height: parent.height
                color: dial.mark
                Behavior on x { NumberAnimation { duration: 60 } }
            }
        }

        // the ends of the scale, and the Hz (or why it hears nothing)
        Item {
            id: foot
            y: ruler.y + ruler.height + 2
            width: parent.width
            height: parent.height - y
            component Small: Text {
                color: dial.ink
                font.family: tuner.family
                font.pixelSize: Math.max(8, Math.min(12, foot.height * 0.6))
            }
            Small { x: ruler.x - width / 2 + 4; text: "-50" }
            Small { x: ruler.x + ruler.width - width / 2 - 4; text: "+50" }
            Small {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, ruler.width - 50)
                elide: Text.ElideRight
                text: tuner.designMode ? "109.5 Hz" : core.error !== "" ? core.error : !core.listening ? "Off"
                    : core.frequency > 0 ? core.frequency.toFixed(1) + " Hz" : "Play a note"
            }
        }
    }
    Bevel {
        anchors.fill: parent
        visible: dial.visible && tuner.borderStyle === "Sunken"
        style: "sunken"
        face: "transparent"
    }
}
