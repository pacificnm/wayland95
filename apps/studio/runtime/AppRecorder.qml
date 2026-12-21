import QtQuick
import Win95Ui

// Recorder: records from a recording device (a PipeWire source: a USB
// interface, the microphone) into a WAV file: 44.1 kHz, 24-bit stereo,
// written as it records, so a crash loses nothing. On the form it's a
// pair of level meters, left and right, with peak hold, clip lights and a
// dBFS scale (Visible off: none, it still records).
//
// Source is the device's name, or part of it ("Scarlett"); blank, the
// computer's default. A device with more than two inputs (a Scarlett's Pro
// Audio profile) records its inputs 1 and 2 as left and right.
//
//   rec1.start("~/Music/side-a.wav")   pause()  resume()  stop()     rec1.start("") records nowhere (just the numbers)
//   rec1.isRecording  isPaused  status ("stopped", "recording", "paused")  elapsed (ms)  path  errorString
//   rec1.levelLeft  levelRight  level (0 to 1)  dbLeft  dbRight (dBFS now)
//   rec1.peakLeft  peakRight  peak  rmsLeft  rmsRight (dBFS, the take)  correlation (1: left and right the same)
//   rec1.clipped (samples at full scale)  clipLeft  clipRight (one in the last 2 s)
//   rec1.levels  peaks (the spectrum: a Visualizer shows it)  waveform (the take, 10 points a second, 0 to 1)
//   rec1.sources ([{ name, description, channels, isDefault }], kept up to date)  device (the one recording)
//   rec1.available (the Source is plugged in now)  failure ("noDevice", "unplugged", "noSound", "format", "file")
//
// A device that isn't there: start() is false, failure "noDevice". Pulled out
// while it records: it stops, the WAV so far kept and finished, then failed
// with failure "unplugged".
//
// Its silence event: SilenceSeconds under SilenceLevel dBFS, once it has
// recorded SilenceAfter ms: the run-out groove, to stop by itself.
AppElement {
    id: rec

    property string source: ""
    property string ballistics: "Peak"
    property int silenceLevel: -45
    property int silenceSeconds: 10
    property int silenceAfter: 0
    property int bands: 20
    property bool showScale: true
    property string borderStyle: "Sunken"

    signal started()
    signal paused()
    signal stopped()
    signal silence()
    signal failed()

    defaultBack: "#000000"
    activeFocusOnTab: false

    // (what the Visualizer shows: rec1 as its Player)
    readonly property alias analyzer: core
    readonly property string status: core.state
    readonly property bool isRecording: core.recording
    readonly property bool isPaused: core.paused
    readonly property real elapsed: core.elapsed
    readonly property string path: core.path
    readonly property string errorString: core.errorString
    readonly property string failure: core.failure
    readonly property bool available: core.available
    readonly property string device: core.device
    readonly property var sources: core.sources
    readonly property bool proAudio: core.proAudio
    readonly property int inputChannels: core.inputChannels
    readonly property real level: core.level
    readonly property real levelLeft: core.levelLeft
    readonly property real levelRight: core.levelRight
    readonly property real dbLeft: core.dbLeft
    readonly property real dbRight: core.dbRight
    readonly property real peak: core.peak
    readonly property real peakLeft: core.peakLeft
    readonly property real peakRight: core.peakRight
    readonly property real rmsLeft: core.rmsLeft
    readonly property real rmsRight: core.rmsRight
    readonly property real correlation: core.correlation
    readonly property int clipped: core.clipped
    readonly property bool clipLeft: core.clipLeft
    readonly property bool clipRight: core.clipRight
    readonly property var levels: core.levels
    readonly property var peaks: core.peaks
    readonly property var waveform: core.waveform
    readonly property real quietFor: core.quietFor
    readonly property bool fromFile: core.fromFile

    function start(file) {
        var p = file === undefined || file === null ? "" : String(file);
        if (p.charAt(0) === "~")
            p = Win95Fs.homePath() + p.substring(1);
        core.source = rec.source;
        return core.start(p);
    }
    function pause() { core.pause(); }
    function resume() { core.resume(); }
    function stop() { core.stop(); }
    function reset() { core.reset(); }
    // milliseconds as a time: "12:05"
    function clock(ms) {
        var s = Math.floor(Math.max(0, ms) / 1000), m = Math.floor(s / 60);
        s = s % 60;
        return m + ":" + (s < 10 ? "0" : "") + s;
    }

    AudioRecorder {
        id: core
        source: rec.source
        ballistics: rec.ballistics
        silenceLevel: rec.silenceLevel
        silenceSeconds: rec.silenceSeconds
        silenceAfter: rec.silenceAfter
        bands: rec.bands
        onStarted: rec.started()
        onPausedNow: rec.paused()
        onStopped: rec.stopped()
        onSilence: rec.silence()
        onFailed: {
            // (a test looks at its failed event instead)
            if (rec.form && !(rec.form.app && rec.form.app.testing))
                console.warn(rec.form.formName + ", " + rec.objectName + ": " + core.errorString);
            rec.failed();
        }
    }
    Component.onDestruction: core.stop()

    Rectangle {
        anchors.fill: parent
        color: rec.fillColor
        border.width: rec.borderStyle === "Single" ? 1 : 0
        border.color: Theme.text
    }
    Bevel {
        anchors.fill: parent
        visible: rec.borderStyle === "Sunken"
        style: "sunken"
        face: "transparent"
    }

    // the meters: L above R, -60 dBFS at the left to 0 at the right
    Item {
        id: area
        anchors.fill: parent
        anchors.margins: rec.borderStyle === "None" ? 2 : 4
        readonly property int labelW: 10
        readonly property int lightW: 22
        readonly property int scaleH: rec.showScale ? 11 : 0
        readonly property real meterW: Math.max(4, width - labelW - lightW - 4)
        readonly property real barH: Math.max(2, (height - scaleH - 2) / 2)

        Repeater {
            model: 2
            delegate: Item {
                id: row
                required property int index
                readonly property real value: rec.designMode ? (index === 0 ? 0.78 : 0.71) : (index === 0 ? core.levelLeft : core.levelRight)
                readonly property real hold: rec.designMode ? (index === 0 ? 0.86 : 0.8) : (index === 0 ? core.holdLeft : core.holdRight)
                readonly property bool clip: !rec.designMode && (index === 0 ? core.clipLeft : core.clipRight)
                x: 0
                y: index * (area.barH + 2)
                width: area.width
                height: area.barH
                Text {
                    width: area.labelW
                    height: parent.height
                    text: row.index === 0 ? "L" : "R"
                    color: rec.foreColor !== "" ? rec.foreColor : "#c0c0c0"
                    font.family: rec.family
                    font.pixelSize: Math.min(11, Math.max(7, parent.height))
                    verticalAlignment: Text.AlignVCenter
                }
                Rectangle {
                    id: track
                    x: area.labelW
                    width: area.meterW
                    height: parent.height
                    color: "#202020"
                    Item {
                        width: Math.round(track.width * Math.max(0, Math.min(1, row.value)))
                        height: parent.height
                        clip: true
                        Rectangle {
                            width: track.width
                            height: parent.height
                            gradient: meterAcross
                        }
                    }
                    Rectangle {
                        visible: row.hold > 0.01
                        x: Math.min(track.width - 2, Math.round(track.width * row.hold))
                        width: 2
                        height: parent.height
                        color: "#e0e0e0"
                    }
                }
                // the clip light
                Rectangle {
                    x: area.labelW + area.meterW + 4
                    width: area.lightW
                    height: parent.height
                    color: row.clip ? "#ff2000" : "#401000"
                    border.color: "#808080"
                    border.width: 1
                    Text {
                        anchors.centerIn: parent
                        text: "CLIP"
                        visible: parent.height >= 7
                        color: row.clip ? "#ffffff" : "#a06050"
                        font.family: rec.family
                        font.pixelSize: Math.min(9, Math.max(6, parent.height - 2))
                    }
                }
            }
        }
        // the scale, in dBFS
        Item {
            visible: rec.showScale
            x: area.labelW
            y: area.height - area.scaleH
            width: area.meterW
            height: area.scaleH
            Repeater {
                model: [-60, -40, -20, -12, -6, -3, 0]
                delegate: Item {
                    required property var modelData
                    x: area.meterW * (modelData + 60) / 60
                    Rectangle { width: 1; height: 3; color: "#a0a0a0" }
                    Text {
                        y: 2
                        x: modelData === 0 ? -width : modelData === -60 ? 0 : -width / 2
                        text: String(modelData)
                        color: rec.foreColor !== "" ? rec.foreColor : "#c0c0c0"
                        font.family: rec.family
                        font.pixelSize: 8
                    }
                }
            }
        }
    }

    Gradient {
        id: meterAcross
        orientation: Gradient.Horizontal
        // (-60 to 0 dBFS: green to -12, yellow to -6, red above -3)
        GradientStop { position: 0.0; color: "#008000" }
        GradientStop { position: 0.78; color: "#00e000" }
        GradientStop { position: 0.82; color: "#ffd000" }
        GradientStop { position: 0.93; color: "#ffa000" }
        GradientStop { position: 0.96; color: "#ff2000" }
        GradientStop { position: 1.0; color: "#ff2000" }
    }
}
