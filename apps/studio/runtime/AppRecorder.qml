import QtQuick
import Win95Ui

// Recorder: sound from a recording device (a USB interface such as a
// Scarlett, a microphone) into a WAV file: 24-bit stereo, written as it
// comes, so a crash loses nothing. Like a Timer, it's only seen in the
// Studio; a Visualizer whose Player is it shows its meters and spectrum,
// and a Waveform whose Recorder is it draws the sound as it comes in.
//
//   rec1.listen()                 the meters move, nothing is written (setting the gain)
//   rec1.start("~/Music/side-a.wav")   rec1.pause()  rec1.resume()  rec1.stop()
//   rec1.recording  paused  listening  elapsed (ms)  path  errorString
//   rec1.level  levelLeft  levelRight  peakLeft  peakRight    0 to 1 (-60 dBFS to 0)
//   rec1.peakDb  peakLeftDb  peakRightDb  clipped             the loudest since start, samples at full scale
//   rec1.rmsLeftDb  rmsRightDb  correlation                   since start (1: the same both sides, mono)
//   rec1.levels  peaks  waveform                              a spectrum and the wave (as a MediaPlayer's)
//   rec1.devices                  the recording devices' names; Device picks one by (part of) its name
//   rec1.resetPeaks()  rec1.clock(ms) ("3:05")
//
// Its silence event: quieter than SilenceDb for SilenceSeconds while recording
// (the run-out groove at the end of a side): stop it there, say.
AppElement {
    id: rec

    property string device: ""
    property int sampleRate: 44100
    property string ballistics: "Peak"
    property real silenceDb: -50
    property real silenceSeconds: 10
    property bool monitor: false
    signal started()
    signal stopped()
    signal failed()
    signal silence(real seconds)

    readonly property alias analyzer: engine
    readonly property bool recording: engine.recording
    readonly property bool paused: engine.paused
    readonly property bool listening: engine.listening
    readonly property string path: engine.path
    readonly property string errorString: engine.errorString
    readonly property string deviceName: engine.deviceName
    readonly property var devices: engine.devices
    readonly property real elapsed: engine.elapsed
    readonly property real level: engine.level
    readonly property real levelLeft: engine.levelLeft
    readonly property real levelRight: engine.levelRight
    readonly property real peakLeft: engine.peakLeft
    readonly property real peakRight: engine.peakRight
    readonly property real peakDb: engine.peakDb
    readonly property real peakLeftDb: engine.peakLeftDb
    readonly property real peakRightDb: engine.peakRightDb
    readonly property real clipped: engine.clipped
    readonly property real rmsLeftDb: engine.rmsLeftDb
    readonly property real rmsRightDb: engine.rmsRightDb
    readonly property real correlation: engine.correlation
    readonly property var levels: engine.levels
    readonly property var peaks: engine.peaks
    readonly property var waveform: engine.waveform

    function listen() { return designMode ? false : engine.listen(); }
    function start(file) { return designMode ? false : engine.start(String(file)); }
    function pause() { engine.pause(); }
    function resume() { engine.resume(); }
    function stop() { engine.stop(false); }
    function resetPeaks() { engine.resetPeaks(); }
    function clock(ms) {
        var s = Math.floor((Number(ms) || 0) / 1000), h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60;
        s = s % 60;
        return (h > 0 ? h + ":" + (m < 10 ? "0" : "") : "") + m + ":" + (s < 10 ? "0" : "") + s;
    }

    visible: designMode
    activeFocusOnTab: false

    AudioRecorder {
        id: engine
        device: rec.device
        sampleRate: rec.sampleRate
        ballistics: rec.ballistics
        silenceDb: rec.silenceDb
        silenceSeconds: rec.silenceSeconds
        monitor: rec.monitor
        onStarted: rec.started()
        onStopped: rec.stopped()
        onFailed: rec.failed()
        onSilence: function (seconds) { rec.silence(seconds); }
    }
    Component.onDestruction: engine.stop(false)

    // (the Studio's: a raised button with a microphone's red dot)
    Bevel {
        anchors.fill: parent
        visible: rec.designMode
        style: "raised"
        face: Theme.face
    }
    Rectangle {
        anchors.centerIn: parent
        visible: rec.designMode
        width: 12
        height: 12
        radius: 6
        color: rec.enabled ? "#d00000" : Theme.disabledText
        border.color: "#600000"
    }
}
