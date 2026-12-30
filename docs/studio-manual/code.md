[Contents](index.md) | Previous: [Forms and Elements](forms.md) | Next: [An AI Chat in Your App](ai-chat.md)

# Writing Code

Code is JavaScript, and it runs when something happens: a button is
clicked, a form opens, a record is saved. Each element's events, and the
form's, have code of their own. Much of an app needs none (a form for a
table, menus that open forms and save records); code is for what's
particular to yours.

## The code window

**F7** (or **View > Code**, or double-click an element) opens it.

![The code window](images/code-window.png)

- **Object**: *Form*, or one of its elements.
- **Procedure**: that object's events. The ones with code have a `✓`.
  The form's **(General)** holds its own functions and properties, which
  every event's code can use.
- Above the code, in grey, what it's the body of:
  `function saveButton_clicked() {`.
- Under it: what the event is for, and what code can reach.

The code is kept when you change the event or the object, save, or run.
**Tab** puts in four spaces; **Enter** starts the next line where this
one starts (and one step in after `{`).

### Colours

Keywords are bold dark blue (`function`, `if`, `return`), `true`,
`false` and `null` blue, comments green, strings red, numbers teal, and
what the code can reach (`form`, `App`, `Db`, `AppDates`, the form's
elements) purple.

### What can come next

As you type, a list offers what can go there:

![After form.](images/code-complete.png)

- after `form.`, `App.`, `Db.` or `AppDates.`, their functions and
  properties; after an element's name and a dot, that element's;
- after `form.record.`, the fields of the form's table;
- inside the quotes of `Db.select("`, `Db.insert("`... the tables; of
  `App.openForm("`, the forms; of `form.setField("`, the fields; of
  `menu1.setEnabled("`, the menu's items;
- after two letters of a name: your (General) functions and properties,
  the event's variables, the elements, and the keywords.

**Up** and **Down** choose, **Enter** or **Tab** puts it in (a function
with its parentheses, the cursor between them), **Escape** closes the
list, and **Ctrl+Space** opens it any time. The line under the code says
what the chosen one takes and does.

### Shared Code

A function that several forms need goes in the project's **Shared Code**
once, not in each form's (General): **Project > Shared Code**, *Shared
Code* in the Project window (once it has some), or *(Shared Code)* at the end of the code
window's **Object** list. It's written like (General):

```
property string lastFolder: "~"
function clock(ms) {
    var s = Math.round(ms / 1000);
    return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
}
```

and every form's code calls it by its name: `timeLabel.text = clock(player1.position);`.

- There's one of it for the whole app: when one form sets `lastFolder`,
  the others see it.
- `App`, `Db` and `AppDates` are there, but no `form` and no elements,
  as it belongs to no form. Give a function what it needs:
  `function warn(form, text) { form.msgBox(text, "Careful", "warning"); }`,
  called as `warn(form, "It's full.")`.
- A form's own function (or element) of the same name comes first there.
- A test, or code anywhere, can also say `App.shared.clock(65000)`.

To tidy up copies: put one in the Shared Code, delete the forms', and
leave the calls as they are.

## What code can use

Everything on the form is in reach by its name, and so are:

### form

The form the code is on.

| | |
|---|---|
| `form.record` | The record showing: `form.record.Title`. |
| `form.errors` | What validation refused, by field: `form.errors.Title`. |
| `form.recordId` | The id of the record showing (`null` for a new one). |
| `form.isNew` | True while the record is a new one, not saved yet. |
| `form.dirty` | True when the record was changed since it was loaded or saved. |
| `form.table` | The form's DataTable. |
| `form.title` | The text in its title bar. |
| `form.args` | What `App.openForm("Name", args)` gave it. |
| `form.save()` | Insert or update the record; `false` if validation refused it. |
| `form.newRecord()` | An empty record: the fields' defaults. |
| `form.reset()` | The form as it opened: a new record of the defaults, no errors marked, and the elements without a DataField as the Properties window set them. |
| `form.loadRecord(id)` | Show the record with this id; `false` if there's none. |
| `form.deleteRecord()` | Delete the record showing. |
| `form.first()`, `previous()`, `next()`, `last()` | Move through the records. |
| `form.setField("Name", value)` | Change one field of the record. |
| `form.fieldInfo("Name")` | A field's description: `{ name, type, label, required... }`. |
| `form.msgBox(text, title, icon, buttons, callback)` | A message box (below). |
| `form.runAction("openForm", "MembersForm")` | What a menu item's Action does. |
| `form.close()` | Close the form. |

### App

The program.

| | |
|---|---|
| `App.openForm("Name", args)` | Open a form. It gets `args` as `form.args`. |
| `App.showForm("Name")` | Bring an open form to the front, or open it. |
| `App.form("Name")` | An open form (`null` if it isn't open). |
| `App.msgBox(text, title, icon, buttons, callback)` | A message box. |
| `App.quit()` | End the program. |
| `App.showHelp(page)` | The app's help in the Markdown Reader (F1 does it too): no page, the first; `"paying-a-bill"` another. `false` if it has none. `App.hasHelp`, `App.helpPages()`: whether it has help, and its pages. See [Help for Your App](help-pages.md). |
| `App.http.get(url, options)`, `post(url, body, options)`... | A request of any web address, without waiting ([Apps That Use the Web](web.md)). |
| `App.http.events(url, options, function (e) { })` | Server-sent events, each as it comes ([Live updates](web.md#live-updates)). |
| `App.ws.connect(url, options)` | A WebSocket: `onMessage`, `send`, `close` ([Live updates](web.md#live-updates)). |
| `App.ai.stream(prompt, options, function (piece, soFar) { })` | `ask`, its text coming as it's written ([As it's written](ai-chat.md#as-its-written)). |
| `form.printReport(options, function (r) { })`, `form.reportToPdf(path, options, function (r) { })` | A table's records, or rows of your own, on paper or into a PDF ([Printing a DataGrid](forms.md#printing-a-datagrid)). |
| `form.fillFromText(text, function (r) { })` | Claude fills the record's fields from text ([Filling a form from text](ai-chat.md#filling-a-form-from-text)). |
| `App.clipboard` | The clipboard's text (and set it). |
| `App.ai.ask(prompt, { schema }, function (r) { })` | A question for Claude, without waiting; with a schema, `r.data` is the answer as an object ([Asking from code](ai-chat.md#asking-from-code-appai)). |
| `App.notify(title, text, options, function (action) { })` | A notification in the corner of the screen ([On the desktop](#on-the-desktop-notifications-the-tray-addresses)). |
| `App.tray.show(options, function (what) { })`, `App.tray.hide()` | An icon in the taskbar's tray. |
| `App.calendar.add({ key, title, start, reminder, repeat })` | An event on the desktop's Calendar: a bill's due date, say ([The Calendar](#the-calendar)). |
| `App.system.info(options, function (info) { })` | What the computer has, for a System Check screen: the libraries it can load, the sound server and its recording and playback devices, the drives service, and room in folders ([Checking the computer](#checking-the-computer-appsystem)). |
| `App.audio.analyze(path, options, function (r) { })` | A recorded side's loudness, noise floor and the gaps between its tracks, worked out without waiting ([Recording and sound files](#recording-and-sound-files-recorder-waveform-appaudio)). |
| `App.audio.levelReport`, `App.audio.encodeMp3`, `App.audio.render` | A recording measured (hum, rumble, loudness...); a stretch of it made into an MP3, a WAV or a FLAC, faded, its level and balance set, filtered ([Making sound files](#making-sound-files-encodemp3-and-render)). |
| `App.drives.list()`, `App.drives.copyFiles(jobs, options, function (p) { })` | The USB sticks and memory cards plugged in; files copied to one with progress, then ejected; formatted ([USB sticks and memory cards](#usb-sticks-and-memory-cards-appdrives)). |
| `App.tabs.readInfo(path, function (r) { })`, `App.tabs.readInfoMany(paths, ...)` | What's in Guitar Pro and MusicXML files: the title, the artist, the tracks and their tunings ([Guitar tabs](#guitar-tabs-apptabs)). |
| `App.writeTextFile(path, text)`, `App.readTextFile(path)` | A small text file, such as a playlist, written safely and read back ([Text files](#text-files)). |
| `App.startAtLogin`, `App.atLogin` | Whether it starts as the person signs in (and set it); whether it was started that way ([Make Installer](running.md#make-installer)). |
| `App.checkForUpdate(function (r) { })` | Whether there's a newer version, from the installer's **Updates from**: `{ ok, newer, version, url, notes }`. |
| `App.onUrl(function (url) { })`, `App.url` | The program's own web addresses (`myapp://...`) opened on the computer. |
| `App.name`, `App.title`, `App.version`, `App.formNames` | The program's own. |
| `App.testing` | True while a test runs it (Claude's `run_test`): its message boxes and file boxes are answered by the test, and its MediaPlayers make no sound. |

### Checking the computer: App.system

An app that records or encodes needs things the computer may not have. `App.system.info`
says what's there; the app decides what's good enough and says how to fix the rest.

```
App.system.info({ libraries: ["mp3lame", "tag"], paths: ["~/Music/Ripped"] }, function (info) {
    if (!info.libraries.mp3lame.found)
        statusLabel.text = "Install libmp3lame0 to make MP3s.";
    var mic = info.sound.defaultInput;            // { id, description, channels, volume, muted, rate44100, bits24... }
    if (mic.muted)
        App.system.setInputVolume(mic.id, 1.0, false);
    if (!info.paths["~/Music/Ripped"].exists)
        App.system.makeFolder("~/Music/Ripped");
});
```

| | |
|---|---|
| `info.qt` | Qt's version. |
| `info.libraries.NAME` | `{ found, version, file }` for `mp3lame` (LAME), `tag` (TagLib), `avcodec` (FFmpeg), `cdio_paranoia` (what `App.cd` rips with); another name is looked for as `libNAME.so`. |
| `info.multimedia` | `{ backend ("ffmpeg"), decodes (["MP3", "Wave"...]), mp3Encoder }`. |
| `info.sound` | `{ running, server ("PipeWire"), pulse, inputs, outputs, defaultInput, defaultOutput }`; each device `{ id, description, nodeName, channels, audioPosition ("FL,FR"), volume (0 to 1), muted, isDefault, minRate, maxRate, formats, rate44100, bits24 }`. |
| `info.drives` | `{ available (UDisks2 answers), removable: [{ name, fsType, uuid, mounted, mountPath, size }] }`. |
| `info.paths[path]` | `{ exists, writable, free, total, fsType }` (a folder not made yet: the disk it would be on). |
| `App.system.sound()` | `info.sound`, at once: the devices as they are now. |
| `App.system.watch(function (sound) { })` | Called with `info.sound` whenever a recording or playback device is plugged in or pulled out, or the default one changes; `.stop()` on what it gives back stops it. |
| `App.system.setInputVolume(id, volume, muted)` | A recording device's volume and mute. |
| `App.system.makeFolder(path)` | Make a folder, and the ones it's in. |

The device lists are the sound server's (PipeWire's) as they are when you
ask: a list read when the window opened is out of date as soon as someone
pulls the USB cable. Read it again before you record (`App.system.sound()`),
or keep a list filled with `App.system.watch`:

```
var devices = App.system.watch(function (sound) {
    inputCombo.items = sound.inputs.map(function (d) { return d.description; });
    recordButton.enabled = recorder1.available;   // the Recorder's Source is plugged in
});
// devices.stop() when the form closes
```

A Recorder checks for itself too: `start()` on a device that isn't there is
false (**failed**, `failure` `"noDevice"`), and one pulled out while it
records stops it, keeping what it had recorded ([Recorder](forms.md#recorder)).

In a test, `info` is a made-up healthy computer; `Test.systemInfo({ ... })`
changes it, and `Test.unplugInput("Scarlett")` pulls its USB interface out
([Testing Your App](testing.md#recording-in-a-test)).

### Recording and sound files: Recorder, Waveform, App.audio

A **Recorder** element records from a recording device (a USB interface, the
microphone) into a WAV: 44.1 kHz, 24-bit stereo, written as it records, so a
crash loses nothing. On the form it's a pair of level meters with peak hold,
clip lights and a dBFS scale. Its **Source** is the device's name or part of it
(`"Scarlett"`); blank, the computer's default. A device with more than two
inputs (a Scarlett in its Pro Audio profile) records inputs 1 and 2 as left and
right.

```
recordButton clicked:
    recorder1.silenceAfter = side.length_ms;      // then stop on SilenceSeconds of quiet
    recorder1.start(album.folder + "/sides/A.wav");
recorder1 silence:
    recorder1.stop();
recorder1 stopped:
    statusLabel.text = "Peak " + recorder1.peak.toFixed(1) + " dBFS, " + recorder1.clipped + " clipped";
```

`recorder1.start("")` records nowhere: the meters and the take's numbers only (a
test recording). While it runs: `elapsed` (ms), `levelLeft`, `levelRight`
(0 to 1), `clipLeft`, `clipRight`, `levels` (the spectrum); for the take: `peak`,
`peakLeft`, `peakRight`, `rmsLeft`, `rmsRight` (dBFS), `clipped` and
`correlation` (1: left and right the same, a mono input). A Visualizer with the
Recorder as its **Player** shows what it hears.

A **Waveform** element draws a WAV (its **File**, or the file its DataField
holds), left channel above the middle and right below; or, with a **Recorder**,
the recording as it grows (**Length**: the timeline's length, a side's expected
one, so it draws in from the left). The envelope is worked out once and kept
beside the WAV (`A.wav.peaks`). With a **Player**, its playhead follows that
MediaPlayer and a click plays from there. Markers (`waveform1.markers =
[{ time: 185000, label: "A2" }]`) are added with a double-click, dragged, and
taken away with a right-click (its `markersChanged` event); dragging across the
sound selects a stretch; the wheel zooms.

`App.audio.analyze(path, options, function (r) { })` looks through a recorded
side off the main thread (a 20-minute side takes a second or two) and gives its
answer to the function, and as a Promise: `App.audio.analyze(path).then(function
(r) { })`. Both `options` and the function can be left out. It never fails with
an exception: a file it can't read gives `r.ok` false and `r.error`.

Its options:
| `window` | Milliseconds in each loudness step (50). |
| `minGap` | The shortest quiet stretch that counts as a gap between tracks, ms (800). |
| `margin` | How far above the noise floor still counts as quiet, dB (6). |
| `bridge` | A click or pop shorter than this, ms, doesn't end a gap (100). |

What it gives (times in milliseconds from the start, loudness in dBFS, where 0
is the loudest a WAV holds and -60 is a quiet run-out groove):
| `r.ok`, `r.error` | Whether it could read the file; why not. |
| `r.duration` | The recording's length, ms. |
| `r.sampleRate`, `r.channels`, `r.bits` | The WAV's format (44100, 2, 24). |
| `r.peak` | The loudest sample, dBFS. |
| `r.windowMs`, `r.envelope` | The step (50), and each step's loudness, dBFS (RMS of both channels): a list of numbers, one for each `windowMs`. |
| `r.noiseFloor` | The surface noise, dBFS: the lead-in groove's when there is one, else the quietest 2 % of the side. |
| `r.threshold` | `noiseFloor` plus `margin`: quieter than this is quiet. |
| `r.leadIn` | Where the music starts, ms (0: no lead-in). |
| `r.runOut` | Where the music ends and the run-out groove starts, ms (`duration`: none). |
| `r.gaps` | The gaps between tracks, in order: `[{ time, start, end, length, depth, score }]`. |

Each gap: `start` and `end` (ms) are where the quiet begins and ends, `length`
is `end - start`; `time` is its quietest point, where to cut; `depth` is how
much quieter it is than the music within 2 seconds either side (dB); `score`,
0 to 1, is how sure it is a gap between tracks and not a quiet moment in one (a
long, deep gap scores near 1; half of it from the length, up to 2.5 s, half
from the depth, up to 30 dB). The lead-in and the run-out aren't gaps.

The tracks of a side from its gaps, keeping the surest when there are more gaps
than the tracklist has songs:

```
App.audio.analyze("~/Music/Rips/sides/A.wav", { minGap: 1000 }, function (r) {
    if (!r.ok) { statusLabel.text = r.error; return; }
    var gaps = r.gaps.slice().sort(function (a, b) { return b.score - a.score; })
                     .slice(0, tracks.length - 1)
                     .sort(function (a, b) { return a.time - b.time; });
    var cuts = [r.leadIn].concat(gaps.map(function (g) { return g.time; })).concat([r.runOut]);
    for (var i = 0; i + 1 < cuts.length; i++)
        console.log(tracks[i] + ": " + (cuts[i] / 1000).toFixed(1) + " s to " + (cuts[i + 1] / 1000).toFixed(1) + " s");
    waveform1.markers = gaps.map(function (g, i) { return { time: g.time, label: "A" + (i + 2) }; });
});
```

`App.audio.info(path)` reads a WAV's, an MP3's or a FLAC's format at once
(no function): `{ ok, error, format ("WAV", "MP3", "FLAC"), sampleRate,
channels, bits, float, frames, duration, bitrate, mode, tags }`
(`duration` in ms; `float` for a 32-bit float WAV; `bitrate` in kbps, the
average for a VBR MP3; `mode` an MP3's `"CBR"`, `"VBR"` or `"ABR"`, from the
header LAME writes; `tags` `{ id3v2: "2.3" | "2.4" | "", id3v1: true | false }`).
An MP3's length leaves out the silence the encoder adds at each end, so a
track cut to 6000 ms says 6000.
```
var w = App.audio.info("~/Music/Rips/sides/A.wav");
if (w.ok && w.bits < 24) statusLabel.text = "Recorded at " + w.bits + "-bit";
```

#### Measuring a recording: levelReport

`App.audio.levelReport(path, { start, end, mains }, function (r) { })`
(and a Promise) reads a WAV, or `start` to `end` (ms) of one, without
waiting, and measures what a Check Levels screen needs:

| | |
|---|---|
| `peak`, `truePeak`, `rms` | `{ left, right }`, dBFS; the true peak 4 times oversampled (dBTP) |
| `clipped` | `{ left, right }`: samples at full scale |
| `dc` | `{ left, right }`: a DC offset, a fraction of full scale (over 0.005 is worth fixing) |
| `noiseFloor` | `{ left, right }`: the quietest 5% of its 50 ms stretches, dBFS |
| `correlation` | -1 to 1: 1 is mono, 0 two different sounds, below 0 out of phase |
| `lufs`, `lra` | Its loudness (ITU-R BS.1770, gated, as streaming services measure it) and loudness range (LU) |
| `hum` | `{ freq, db, harmonics: [2x, 3x, 4x], quietParts }`: mains hum at 50 or 60 Hz (`mains`; 0: whichever is stronger), dB above the noise around it, measured where it's quiet so a bass note isn't taken for hum |
| `rumble`, `rumbleLevel` | The sound under 20 Hz against the music (20 Hz up), dB; and its own level, dBFS |
| `tone` | `{ bass, mid, treble }`: 20-250 Hz, 250 Hz-4 kHz, 4-16 kHz, dBFS |

```
App.audio.levelReport("~/Music/Rips/levels.wav").then(function (r) {
    if (r.hum.db > 10) findings.push("There's " + r.hum.freq + " Hz hum: connect the turntable's ground wire");
    if (r.rumble > -20) findings.push("Rumble below 20 Hz: turn on the rumble filter");
    loudLabel.text = r.lufs.toFixed(1) + " LUFS";
});
```

#### Making sound files: encodeMp3 and render

`App.audio.encodeMp3(wav, mp3, options, function (fraction) { }, function (r) { })`
makes an MP3 of a stretch of a WAV, and `App.audio.render(wav, out, options,
function (r) { })` the same into a WAV (`bits` 16 or 24, 24 by default) or a
FLAC (`out` ending in `.flac`). Both give a Promise too, and neither waits:
they're queued, as many at once as the computer has cores, less one. The
sound is processed on its way, in this order:

| Option | | |
|---|---|---|
| `start`, `end` | the whole file | The stretch, ms |
| `fadeIn`, `fadeOut` | 15, 15 | Fades at the cut points, ms (0: none), half a cosine, so a cut never clicks |
| `gain` | 0 | dB, both channels |
| `balance` | 0 | dB: + raises the right by half and lowers the left by half |
| `highpass` | 0 (off) | Hz: 20 is the rumble filter (24 dB an octave) |
| `notch` | 0 (off) | Hz: 50 or 60 is the hum filter, with notches at twice and three times it too |
| `limit` | true | A limiter at -0.3 dBFS, so raising a quiet side never clips; `false` clips instead |
| `dither` | true | When 24 bits become 16 (`render` with `bits: 16`) |

And for an MP3: `mode` `"CBR"` (the default), `"VBR"` or `"ABR"`; `bitrate`
320 (kbps for CBR and ABR; for VBR the V level, 0 the best, about 245 kbps,
to 9, about 65); `quality` 2 (LAME's `-q`, 0 the slowest to 9). It's
44.1 kHz joint stereo, with the header players read its length from. MP3s
need LAME and FLACs libFLAC (the libmp3lame0 and libflac14 packages:
`App.system.info` says whether it has them).

The file is written as `NAME.part` and renamed when it's finished (its
folder is made if it isn't there), so a half-made track never looks done.
The function after the options is told how far it's got, 0 to 1, a few
times a second. The answer: `{ ok, error, path, bytes, duration, peak,
clipped, limited }` (and an MP3's `bitrate` and `mode`): `peak` the
processed stretch's, dBFS; `clipped` how many samples were clipped (only
with `limit: false`); `limited` how many the limiter turned down.
`App.audio.cancel(path)` stops one (its answer says `error: "cancelled"`,
and nothing is left behind), `App.audio.cancelAll()` all of them, and
`App.audio.pending()` says how many are waiting or going. None of them throws:
`{ ok: false, error }` says what went wrong ("can't write ...: no room left").

```
App.audio.encodeMp3("~/Music/Rips/sides/A.wav", "~/Music/MP3/Album/01 - Song.mp3",
        { start: 2000, end: 185400, gain: side.gain_db, balance: side.balance_db, highpass: 20, mode: "CBR", bitrate: 320 },
        function (f) { bar1.value = f * 100; })
    .then(function (r) {
        if (!r.ok) return statusLabel.text = r.error;
        return App.writeTags(r.path, { title: "Song", artist: "Band", album: "Album", track: 1, trackTotal: 9,
                                       cover: "~/Music/Rips/cover.jpg", comment: "Ripped from vinyl" });
    });
```
`win95apprun --record-from side.wav PROJECT` does the same for a run
([Testing Your App](testing.md#recording-in-a-test)). Every property, event
and function of the Recorder and the Waveform, with examples, is in
[Forms and Elements](forms.md#recorder).

### Files and folders

The Win95 **Open**, **Select Folder** and **Save As** boxes, and what's in
a folder. Like a message box, a box doesn't wait: what to do with the
answer goes in its function.

| | |
|---|---|
| `App.chooseFile(options, function (path) { })` | The Open box: one file (`""` if it was cancelled). |
| `App.chooseFiles(options, function (paths) { })` | The Open box: several, with **Ctrl** and **Shift** (`[]` if cancelled). |
| `App.chooseFolder(options, function (path) { })` | Select Folder. |
| `App.chooseSaveFile(options, function (path) { })` | Save As (it asks before replacing a file). |
| `App.listFiles(folder, patterns, recursive)` | The paths of the files in a folder that match (`"*.mp3 *.flac"`), and in its folders too with `recursive` true; in order, the way people count (`2` before `10`); 20000 at most. |
| `App.listFolders(folder)` | The folders in a folder, in order (not the hidden ones): `[{ name, path }]`. For a [TreeView](forms.md#treeview) of folders. |
| `App.fileInfo(path)` | `{ exists, isFile, isDir, path, name, baseName, suffix, folder, size, modified }`. |
| `App.readTags(path, function (tags) { })` | A sound's or video's own tags, without playing it: `{ ok, title, artist, album, albumArtist, genre, trackNumber, trackTotal, discNumber, discTotal, year, label, comment, duration, hasVideo, coverArt, error }` (`duration` in milliseconds; `coverArt` the picture inside it, as a file an Image shows). An MP3's ID3v2 tags are read exactly as written. Several wait their turn. |
| `App.writeTags(mp3, tags, options, function (r) { })` | An MP3's tags written, without waiting (and a Promise): see [Tags, pictures and deleting](#tags-pictures-and-deleting). |
| `App.downloadFile(url, path, options, function (r) { })` | A web address saved to a file. |
| `App.image.fit(src, out, options, function (r) { })` | A picture made small enough for a car stereo. |
| `App.removeFile(path)` | One file deleted: `{ ok, error }`. |
| `App.removeEmptyFolders(path)` | The folders under `path` with nothing left in them removed: `{ ok, error, removed }`. |
| `App.writeTextFile(path, text, options)` | A small text file written safely (a playlist, a list of what's on a stick): see [Text files](#text-files). |
| `App.readTextFile(path)` | A text file read: `{ ok, error, text }`. |
| `App.cd` | Music CDs: the drives, what's on a CD, its tracks read into WAVs: see [Music CDs](#music-cds-appcd). |
| `App.drives` | USB sticks and memory cards: list, watch, mount, eject, format, and copy files to them with progress: see [USB sticks and memory cards](#usb-sticks-and-memory-cards-appdrives). |
| `App.tabs` | Guitar Pro and MusicXML files: read what's in one, or in a whole folder of them: see [Guitar tabs](#guitar-tabs-apptabs). |

The options, all of them optional: `title` (the box's), `folder` (where
it starts: `~/Music`; blank, the home folder), `filters` (the **Files of
type** list: `["Music (*.mp3 *.flac)", "All Files (*.*)"]`), and for Save
As, `name` (a name to start with) and `suffix` (added if none is typed:
`"m3u"`). A path can start with `~`.

```
App.chooseFolder({ title: "Add a Folder", folder: "~/Music" }, function (folder) {
    if (folder === "")
        return;
    App.listFiles(folder, "*.mp3 *.flac *.ogg", true).forEach(function (path) {
        App.readTags(path, function (t) {
            Db.insert("Songs", { File: path, Title: t.title || App.fileInfo(path).baseName, Artist: t.artist });
        });
    });
});
```

#### Tags, pictures and deleting

`App.writeTags(mp3, tags, options, function (r) { })` writes an MP3's ID3
tags (`r`: `{ ok, error, path }`; a Promise too). The tags, each left out
when it isn't given:

| Tag | Frame | |
|---|---|---|
| `title`, `artist`, `album`, `genre`, `label` | TIT2, TPE1, TALB, TCON, TPUB | text |
| `albumArtist` | TPE2 | the same on every track of an album |
| `year` | TYER (2.4: TDRC) | a number |
| `track`, `trackTotal` | TRCK | written `3/9` |
| `disc`, `discTotal` | TPOS | written `2/2`; left out with one disc |
| `comment` | COMM | in English, with no description |
| `cover` | APIC | a JPEG or PNG file, the front cover, put inside the MP3 |

Options: `version` `"2.3"` (the default: car stereos read it best) or
`"2.4"`; `encoding` `"UTF-16"` (2.3's; 2.4 uses UTF-8); `id3v1` (false: an
ID3v1 tag too, each field cut to 30 characters, for very old players);
`replace` (true: the file's other frames go, so its tags are exactly
these). It writes a copy and renames it over the file, so a failed write
never spoils the MP3. `App.readTags` reads them back.

`App.downloadFile(url, path, { headers, timeout, retries }, function (r) { })`
saves what's at a web address to a file (a Promise too): written to
`PATH.part` and renamed when it's all there, redirects followed, and a 429
or 503 waited out and tried again, as [App.http](web.md) does. `r`: `{ ok,
error, status, path, bytes, contentType }`.

`App.image.fit(src, out, { size, format, quality, maxBytes }, function (r) { })`
makes a picture fit where it's going: inside `size` x `size` (500; never
made bigger), a JPEG (`format` `"jpg"`, or `"png"`) at `quality` (90),
lowered step by step until it's under `maxBytes` (200000). It reads JPEG,
PNG, GIF (the first frame) and BMP. `r`: `{ ok, error, path, width, height,
bytes, quality }`.

```
App.downloadFile(album.cover_url, folder + "/cover-original", { headers: { "User-Agent": "VinylRipper/1.0" } })
    .then(function (d) { return d.ok ? App.image.fit(d.path, folder + "/cover.jpg") : d; })
    .then(function (p) { if (p.ok) Db.update("Albums", album.id, { cover_file: p.path }); });
```

`App.removeFile(path)` deletes one file and says `{ ok, error }`. It won't
delete a folder, the app's database, or anything outside the person's home
folder, the app's data folder and a mounted USB stick or memory card; in a
test, only what's in `Test.folder` (and its fake drives). (`App.fileInfo(path).size`
says how big a file is first.)

`App.removeEmptyFolders(path)` removes the folders under `path` that have
nothing left in them, deepest first, so an artist's folder whose albums
were all removed goes too. `path` itself stays. It's allowed where
`removeFile` is: `{ ok, error, removed: [the folders' paths] }`.

#### Text files

`App.writeTextFile(path, text, options)` writes a small text file, such as
an M3U playlist or a list of what the app put on a stick, and says `{ ok,
error, path, bytes }`. It writes `PATH.part`, makes sure it's on the disk,
then renames it over the old one, so a stick pulled out halfway never
leaves half a playlist. The folders it's in are made. It writes where
`removeFile` may delete (home, the app's data folder, a mounted stick; in a
test, `Test.folder`). The options:

| Option | Default | |
|---|---|---|
| `encoding` | `"utf-8"` | `"utf-8"`; `"utf-16"` (with its byte-order mark); `"latin1"`, one byte a letter, where a letter it can't hold becomes `?` (for an old player's `.m3u`) |
| `bom` | false | UTF-8's byte-order mark first, for a player that wants one |

Lines are what the text has: join them with `"\r\n"` for a car stereo or a
Windows program.

`App.readTextFile(path, { encoding })` reads one back: `{ ok, error, path,
text }`. A byte-order mark says what it's in (and isn't part of the text);
otherwise it's read as UTF-8, or as Latin-1 if it isn't valid UTF-8 (or
`encoding: "latin1"` says so). 16 MB at most.

```
var lines = ["#EXTM3U"];
tracks.forEach(function (t) {
    lines.push("#EXTINF:" + Math.round(t.length_ms / 1000) + "," + t.artist + " - " + t.title);
    lines.push(t.file_name);
});
var r = App.writeTextFile(albumFolder + "/" + album.title + ".m3u", lines.join("\r\n") + "\r\n");
if (!r.ok) App.msgBox(r.error, "Sync", "warning");
```

### USB sticks and memory cards: App.drives

An app that copies files to a stick (a car's music, photos for a picture
frame) finds the drives plugged in, mounts one, copies to it with a
progress bar, and ejects it, through `App.drives`. It uses the same drive
service (UDisks2) as the taskbar's drives tray, so a stick mounts where the
desktop mounts it (`/media/<you>/<label>`) and no password is asked.
Nothing here touches a drive that isn't removable, or the disk the system
runs from.

Everything that takes a while answers to a function and a Promise, and
never throws: `{ ok: false, error }` says what went wrong, in words to show
the person ("not enough room on CAR USB: needs 1.2 GB, has 800 MB", "the
drive was unplugged", "busy: ..."). The function, when there is one, goes
last.

| | |
|---|---|
| `App.drives.list()` | The removable drives, at once (see below). |
| `App.drives.watch(function (drives) { })` | Called with the new list whenever one is plugged in, pulled out, mounted or unmounted (and when the list is first read, a moment after the app starts). `.stop()` on what it returns stops it. |
| `App.drives.mount(id)` | `{ ok, error, mountPath }`. One already mounted answers its `mountPath`; one that isn't formatted (`fsType` `""`) can't be: format it first. |
| `App.drives.unmount(id)` | `{ ok, error }`. What was written reaches the drive first; `"busy: ..."` while a program has a file open on it. |
| `App.drives.eject(id)` | `{ ok, error }`: unmounted, then switched off, as the drives tray's **Safe to remove**. It's gone from the list. |
| `App.drives.format(id, { type, label })` | `{ ok, error }`: erases the drive and makes one new filesystem. Left unmounted. |
| `App.drives.copyFiles(jobs, options, function (p) { })` | Copies files to a mounted drive, with progress (below). |
| `App.drives.cancel()` | Stops the copy going on (true if there was one). |

Each drive in the list:

| | |
|---|---|
| `id` | What the other functions take. |
| `name` | What to call it: its label, or "USB Drive (32 GB)". |
| `device` | `"/dev/sdb1"` |
| `label`, `uuid` | The filesystem's. The `uuid` stays the same until it's formatted: an app remembers "the car's stick" by it. |
| `fsType` | `"vfat"` (FAT32), `"exfat"`, `"ntfs"`, `"ext4"`...; `""` for a stick that isn't formatted |
| `size`, `free` | In bytes; `free` is `null` when it isn't mounted. |
| `mounted`, `mountPath` | Whether it's mounted, and where (`""` when it isn't). |
| `readOnly` | A memory card with its lock switch on. |
| `vendor`, `model` | The stick's maker and model. |
| `connection` | `"usb"`, `"sd"` (a card reader) |

```
function showDrives(drives) {
    comboDrive.items = drives.map(function (d) { return d.name + " (" + d.fsType + ")"; });
    form.drives = drives;
    var car = drives.filter(function (d) { return d.uuid === Settings.car_drive_uuid; })[0];
    if (car && !car.mounted) App.drives.mount(car.id);
}
showDrives(App.drives.list());
form.watcher = App.drives.watch(showDrives);   // form.watcher.stop() when the form closes
```

#### Copying to a drive

`App.drives.copyFiles(jobs, options, function (p) { })` copies files in the
order given (so each album's tracks reach the stick in track order: some
car stereos play them in the order they were written). `jobs` is a list of
`{ from, to }`, where `to` is a whole path on a mounted drive; the folders
it's in are made. Each file is written to `to + ".part"`, made sure of, then
renamed, so a stick pulled out halfway never has half a song under the
song's name.

| Option | Default | |
|---|---|---|
| `skipSame` | true | A `to` that's there with the same size and modified time is skipped |
| `keepTimes` | true | The copy keeps the original's modified time (FAT keeps times to 2 seconds, which `skipSame` allows for) |
| `checkRoom` | true | Refuses at the start if the drive hasn't room for all of it (less what's skipped) |

`p`, a few times a second: `{ index, count, file, bytes, totalBytes }`:
the job being copied (from 0), how many jobs, its `to`, the bytes copied so
far and the bytes there are to copy (what's skipped isn't counted). The last
one has `bytes` equal to `totalBytes`.

The answer: `{ ok, error, copied, skipped, bytes, cancelled, failed: [{ to,
error }] }`. A file that can't be copied is in `failed` and the rest go on;
if the drive is pulled out it stops ("the drive was unplugged").

On a FAT drive (`fsType` `"vfat"`) it refuses, before anything is copied, a
file of 4 GB or more (FAT32 can't hold one) and a name FAT can't hold (one
with `" * : < > ? \ |` in it, or that ends in a dot or a space): change
`AC/DC: Live` to `AC_DC - Live` first.

`App.drives.cancel()` stops it: the file being written is removed (its
`.part`), the ones already copied stay, and the answer has `cancelled` true
(and `error` `"cancelled"`).

```
labelStatus.caption = "Copying...";
App.drives.copyFiles(jobs, { skipSame: true }, function (p) {
    progressBar.value = p.totalBytes ? Math.round(100 * p.bytes / p.totalBytes) : 100;
    labelStatus.caption = "Copying " + (p.index + 1) + " of " + p.count;
}).then(function (r) {
    if (!r.ok) { App.msgBox(r.error, "Sync", "warning"); return; }
    labelStatus.caption = r.copied + " copied, " + r.skipped + " already there";
    return App.drives.eject(driveId).then(function (e) {
        labelStatus.caption = e.ok ? "It's safe to remove the stick." : e.error;
    });
});
```

#### Formatting

`App.drives.format(id, { type: "vfat", label: "BMW MUSIC" })` erases the
drive and makes one new filesystem, after unmounting it (`"busy: ..."` if a
program has a file open on it). `type` is `"vfat"` (FAT32 on a stick of 512
MB or more: what car stereos read; the default), `"exfat"`, `"ntfs"` or
`"ext4"`. A FAT label is 11 letters at most, in capitals (it's made
capitals), without `" * + , . / : ; < = > ? [ \ ] |`. If the computer wants
an administrator's password for it, the desktop asks. **It erases
everything on the drive**, so ask first:

```
App.msgBox("This erases everything on " + d.name + ". Format it for the car?", "Format", "warning", ["Format", "Cancel"], function (b) {
    if (b !== "Format") return;
    App.drives.format(d.id, { type: "vfat", label: "BMW MUSIC" }).then(function (r) {
        if (r.ok) App.drives.mount(d.id); else App.msgBox(r.error, "Format", "warning");
    });
});
```

In a test, the computer's own drives aren't listed: `Test.fakeDrive()` makes
one ([Testing](testing.md#usb-sticks-in-a-test)).

### Music CDs: App.cd

An app that turns CDs into files finds the CD drives, reads what's on the CD
in one, and rips its tracks into WAVs through `App.cd`. As with the drives,
what takes a while answers to a function and a Promise, and never throws:
`{ ok: false, error }` says what went wrong, in words to show the person
("there's no CD in the drive", "the CD was taken out").

| | |
|---|---|
| `App.cd.drives()` | The CD drives: `[{ id, device, vendor, model, state, problem }]`. `state` is `"empty"`, `"open"`, `"loading"`, `"audio"`, `"data"` or `"mixed"` (music and a data track). `problem` is why one can't be used (you aren't in the cdrom group, say), or `""`. |
| `App.cd.watch(function (drives) { })` | Called with the new list when a drive or a CD comes or goes. `.stop()` on what it returns stops it. |
| `App.cd.read(id)` | What's on the CD (below). |
| `App.cd.rip(id, track, path, { careful }, function (p) { })` | One track into a WAV (below). |
| `App.cd.cancel()` | Stops the rip going on (true if there was one). |
| `App.cd.eject(id)` | `{ ok, error }`: opens the drive. |

`read` gives:

| | |
|---|---|
| `tracks` | `[{ number, audio, start, sectors, duration }]`: `duration` in ms; `audio` false for a data track. A sector is 1/75 of a second. |
| `discId`, `toc` | What MusicBrainz knows the CD by, and its table of contents to look it up by when it doesn't know the ID. |
| `mcn` | The barcode on the disc, if it has one (many haven't), else `""`. |
| `cdText` | The names on the disc itself, `{ title, artist, tracks: [{ title, artist }] }`, or null: most CDs have none. |

`rip` reads one track into a 44.1 kHz, 16-bit stereo WAV: exactly what's on
the CD. It writes `path.part` and renames it when it's whole, so a rip that
failed or was cancelled leaves nothing, and a file already there stays. A
drive rips one track at a time: start the next when the Promise answers.

- `careful: true` (how it is without it) reads everything twice, compares,
  and tries bad places again; `false` reads once, about twice as fast.
- `p` is `{ fraction, speed, rereads }`: 0 to 1, how many times as fast as
  it plays, and how many times something had to be put right.
- It answers `{ ok, error, cancelled, path, bytes, duration, crc,
  badSectors, rereads }`. `badSectors` couldn't be read, and may click. `crc`
  is the sound's CRC-32: two good rips of a track have the same one.

```
var d = App.cd.drives().filter(function (x) { return x.state === "audio" || x.state === "mixed"; })[0];
App.cd.read(d.id).then(function (cd) {
    var list = cd.tracks.filter(function (t) { return t.audio; });
    function next() {
        var t = list.shift();
        if (!t) { App.cd.eject(d.id); return; }
        App.cd.rip(d.id, t.number, "~/Music/Rips/" + t.number + ".wav", { careful: true }, function (p) {
            labelStatus.text = "Track " + t.number + ": " + Math.round(p.fraction * 100) + "%";
        }).then(function (r) { if (r.ok) next(); else labelStatus.text = r.error; });
    }
    if (cd.ok) next(); else labelStatus.text = cd.error;
});
```

In a test, the computer's own drives aren't listed: `Test.fakeCd()` makes one
([Testing](testing.md#music-cds-in-a-test)).

### Guitar tabs: App.tabs

An app that keeps a library of songs reads what's in each tab file through
`App.tabs`: Guitar Pro 3, 4 and 5 (`.gp3`, `.gp4`, `.gp5`), 6 (`.gpx`), 7
and 8 (`.gp`), and MusicXML (`.musicxml`, `.xml`, and `.mxl`, its
compressed kind). Files are read in the background, so the window never
stops, and nothing here throws: `{ ok: false, error }` says what's wrong
with a file, in words to show the person.

| | |
|---|---|
| `App.tabs.formats` | What it reads: `["gp3", "gp4", "gp5", "gpx", "gp", "musicxml", "xml", "mxl"]` |
| `App.tabs.patterns` | The same as `"*.gp *.gpx *.gp5 ..."`, for `App.listFiles` and `App.chooseFiles` |
| `App.tabs.isTabFile(path)` | True if the end of its name is one of them (it doesn't look inside) |
| `App.tabs.readInfo(path, function (r) { })` | What's in a file (below), and a Promise |
| `App.tabs.readInfoMany(paths, function (p) { }, function (r) { })` | Many files in turn, telling you each as it's read, and a Promise |
| `App.tabs.cancel()` | Stops `readInfoMany` after the current file (true if there was one going on) |

What `readInfo` says about a file:

| | |
|---|---|
| `ok`, `error` | Whether it could be read, and why not. When `ok` is false there's only these, `path`, `format`, `size` and `modified`. |
| `path`, `size`, `modified` | The file, its size in bytes and when it was changed (`"2026-12-21T09:30:00"`) |
| `format` | `"GP3"`, `"GP4"`, `"GP5"`, `"GPX"`, `"GP7"`, `"GP8"`, `"MusicXML"`: what it really is, whatever its name says; `""` for a file that's something else |
| `title`, `subtitle`, `artist`, `album`, `words`, `music`, `tabber`, `copyright` | As typed in the file; `""` where nothing was |
| `tempo`, `timeSignature`, `bars` | The tempo it starts at (quarter notes a minute), the first bar's time (`"4/4"`), and how many bars are written |
| `sections` | `[{ bar, letter, text }]`: the rehearsal marks; `bar` counts from 1 |
| `tracks` | A list (below) |
| `instruments` | The tracks' families, each once: `"Guitar, Bass, Drums"` |
| `embeddedAudio`, `embeddedSyncPoints` | Whether a Guitar Pro 8 file has its own recording in it, and how many places tie it to the bars |

Each of `tracks`:

| | |
|---|---|
| `index`, `name`, `shortName` | Its place in the file (from 0) and its names |
| `family` | `"Guitar"`, `"Bass"`, `"Drums"`, `"Keys"`, `"Vocals"`, `"Strings"`, `"Winds"` or `"Other"`, from its sound and its name |
| `strings`, `tuning` | How many strings, and their MIDI notes, the lowest string first (`[40, 45, 50, 55, 59, 64]`); 0 and `[]` for drums |
| `tuningName`, `tuningLabel` | The tuning's notes (`"D A D G B E"`) and what it's called (`"Drop D"`; `""` for one without a name) |
| `capo`, `program`, `percussion` | The capo's fret (0: none), the General MIDI sound (0 to 127, -1 when the file doesn't say), and whether it's drums |

```
App.tabs.readInfo("~/Tabs/song.gp5", function (r) {
    if (!r.ok) { App.msgBox(r.error, "Open", "warning"); return; }
    var guitar = r.tracks.filter(function (t) { return t.family === "Guitar"; })[0];
    labelTitle.caption = r.artist + " - " + r.title;
    labelTuning.caption = guitar ? guitar.tuningLabel || guitar.tuningName : "";
});
```

A folder of them, with a progress bar and a **Cancel** button (its code is
`App.tabs.cancel();`):

```
var files = App.listFiles(folder, App.tabs.patterns, true);
App.tabs.readInfoMany(files, function (p) {
    progressBar.value = Math.round(100 * (p.index + 1) / p.count);
    if (p.info.ok)
        Db.insert("Songs", { title: p.info.title || App.fileInfo(p.path).baseName, bars: p.info.bars, file: p.path });
}, function (r) {
    labelStatus.caption = r.read + " added, " + r.failed.length + " couldn't be read" + (r.cancelled ? " (stopped)" : "");
});
```

`p` is `{ index, count, path, info }`: the file's place in the list (from
0), how many there are, and what `readInfo` says about it. The answer at
the end is `{ ok, read, failed: [{ path, error }], cancelled }`. A file
that can't be read is in `failed` and the rest go on; `ok` is false only
when it was cancelled. An `.xml` file is often something else altogether:
one with `format` `""` isn't music, so leave it out quietly.

A file over 50 MB is refused.

### Db

The database. Every write goes through the table's rules.

| | |
|---|---|
| `Db.select("Books", options)` | Records, as a list. |
| `Db.get("Books", id)` | One record (`{}` if there's none). |
| `Db.count("Books", where)` | How many (that match). |
| `Db.insert("Books", record)` | Validate, then add: `{ ok, id, errors, messages }`. |
| `Db.update("Books", id, record)` | Validate, then change those fields. |
| `Db.remove("Books", id)` | Delete (refused while a Lookup elsewhere points at it). |
| `Db.validate("Books", record)` | Check a record without writing it: `{ ok, errors }`. |
| `Db.defaults("Books")` | A new record of the fields' defaults. |
| `Db.lookupChoices("Members")` | `[{ id, label }]`, as a Lookup lists them. |
| `Db.tableInfo("Books")`, `Db.fieldInfo("Books", "Title")` | Descriptions. |
| `Db.callApi("shop", "GET", "/me", body)` | A request of one of the project's APIs, signed in: `{ ok, status, data, error }`. It waits for the answer. |
| `Db.callApiAsync("shop", "GET", "/me", body, query, function (r) { })` | The same, without waiting: the answer comes to the function, and to the Promise it gives back ([Apps That Use the Web](web.md)). |
| `Db.offlineState(table)`, `Db.queued()`, `Db.sendQueued()` | An API table that works offline: whether it's showing its copy, the changes waiting ([Working offline](data-designer.md#working-offline)). |
| `Db.selectAsync("Products", options, function (r) { })` | `Db.select` without waiting (an API's table's pages come meanwhile): `{ ok, rows, more, error }` to the function and the Promise it gives back. |
| `Db.graphql("shop", "query { me { name } }", variables)` | A GraphQL API's query or mutation: `{ ok, data, errors, error }` ([GraphQL](web.md#graphql)). |
| `Db.signIn("shop")`, `Db.signOut("shop")` | Sign in to an API now (OAuth), or forget its sign-in. |
| `Db.databaseFile`, `Db.defaultDatabaseFile` | The SQLite file in use; the one the app opens when none has been chosen. |
| `Db.open(path, { create, copy, remember })` | Another SQLite file instead (a Settings screen's **Database file**): `{ ok, error, path }`. Its tables are made if they aren't there; `create` (true) makes a new file if there's none; `copy` (false) copies the one in use there first (never over a file); `remember` (true) opens it again when the program next starts. The choice is kept outside the database (`~/.config/NAME/database.json`), never in a test. |
| `Db.missingDatabaseFile`, `Db.forgetDatabaseFile(now)` | The chosen file when it wasn't there as the program started (it opened the default instead; `""` if it was): the moment to say "Can't find the database" and choose again. `forgetDatabaseFile` goes back to the default (at the next start; at once with `now`). |

`select`'s options:

```
Db.select("Books", {
    where: { Genre: "Fiction", Pages: { op: ">=", value: 300 } },
    search: "le guin",          // text in any text field
    orderBy: "Title",
    descending: false,
    limit: 10,
    offset: 0
});
```

`where`'s tests: a value (equal to it), `null` (empty), or `{ op, value }`
with `op` one of `=`, `<>`, `<`, `<=`, `>`, `>=`, `like` (`%` for any
text: `{ op: "like", value: "The%" }`).

### AppDates

Dates and times. They're kept as `2026-11-17`, `14:30:00` and
`2026-11-17T14:30:00`.

| | |
|---|---|
| `AppDates.stored("today+7", "Date")` | Anything that's a date as it's kept (mode: `"Date"`, `"Time"`, `"Date and Time"`). |
| `AppDates.display(value, mode, dateFormat, timeFormat)` | As it shows: `AppDates.display("2026-11-17", "Date", "MMMM d, yyyy", "")`. |
| `AppDates.read(text, mode, dateFormat, timeFormat)` | Typed text as it's kept (`""` if it can't be read). |
| `AppDates.toZone(value, mode, "Europe/London")`, `fromZone(...)` | The time in another zone, and back. |

### The elements

Each element's properties (the names the Properties window uses, in
code-style: `text`, `enabled`, `visible`, `backColor`...) can be read and
set, and some have more:

| Element | In code |
|---|---|
| any | `visible`, `enabled`, `toolTip`, `x`, `y`, `width`, `height`, `error` (what validation refused for its field), `forceActiveFocus()` |
| TextBox | `text`, `selectAll()` |
| Label | `text`, `shown` (what it shows) |
| CheckBox | `checked`, `toggle()` |
| OptionButton | `checked`, `choose()` |
| ComboBox, ListBox | `items`, `currentIndex`, `text`, `value`, `choose(index)`; ComboBox `openList()` |
| DataGrid | `rows`, `currentIndex`, `currentRow`, `currentId`, `refresh()`, `select(index)`, `search`; an API's table read a page at a time: `hasMore`, `loadMore()`; sorting: `orderBy`, `descending`, `sortBy(field, descending)`; filtering: `setFilter(field, text)`, `filters`, `filterText(field)`, `clearFilters()`, `where`, `rowFilter`, `refilter()`, `allRows`; widths: `columnWidth(field)`, `setColumnWidth(field, px)`, `fitColumn(field)`, `resetColumnWidths()`, `userWidths`, `resizedColumn`; pages: `rowsPerPage`, `page`, `pageCount`, `goToPage(n)`, `nextPage()`, `previousPage()`, `firstPage()`, `lastPage()`, `matching`; choosing rows: `multiSelect`, `selectedRows`, `selectedIds`, `selectionCount`, `isSelected(id)`, `selectIds(ids)`, `setSelected(id, on)`, `selectAll()`, `clearSelection()`; the right-click menu: `menuItems`, `menuItem`, `setMenuEnabled(item, on)`, `openMenu(x, y)`, `chooseMenuItem(item)`; formats and styles: `formats`, `negativeColor`, `currencySymbol`, `rowStyle`, `cellStyle`, `cellText(value, column)`; pictures and icons: `rowHeight`, `pictureUrl(value)`; the summary row: `summary`, `summaryValues`, `summaryValue(field)`, `summaryLabel`, `summaryBold`; calculated columns: `computed`, `refreshOn` ([DataGrid](forms.md#datagrid)) |
| Menu, ToolBar | `item`, `setEnabled(name, on)`, `setChecked(name, on)`, `setText(name, text)`, `itemNamed(name)` |
| DateTimePicker | `value`, `text`, `date`, `clear()`, `setToday()`, `step(n)`, `openCalendar()` |
| Graph | `refresh()`, `setData(labels, series)`, `itemAt(x, y)`, `labels`, `series`, `graphType`, `title`, `legend`, `stacked`, `showValues`, `plotColor`; stock graphs: `tick(label, price, volume)`, `addBar(label, open, high, low, close, volume)`, `indicator(name)`, `maxBars`, `overlays`, `studies` ([Stock graphs](forms.md#stock-graphs)); in clicked: `clickedLabel`, `clickedValue`, `clickedSeries`, `clickedIndex`, `clickedItem` |
| AIChat | `send(text)`, `clear()`, `cancel()`, `addTool(name, description, inputs, function)`, `removeTool(name)`, `busy`, `lastReply`, `lastTool`, `errorString`, `messages`, `usage` ([An AI Chat in Your App](ai-chat.md)) |
| MediaPlayer | `play()`, `pause()`, `stop()`, `toggle()`, `seek(ms)`, `source`, `isPlaying`, `position` and `duration` (milliseconds), `volume`, `muted`, `loop`, `hasVideo`, `title`, `errorString`, `clock(ms)` (`"3:05"`); its tags `artist`, `album`, `albumArtist`, `genre`, `trackNumber`, `year`, `coverArt`; what the sound's doing `levels`, `peaks`, `level`, `waveform`; `mediaKeys`; the equalizer `equalizer`, `eqGains`, `eqPreamp`, `eqFrequencies`, `eqPresets`, `eqPresetNow`, `setEqGain(band, dB)`, `applyEqPreset(name)` |
| Equalizer | `player`, `target` (the MediaPlayer) |
| Visualizer | `player`, `style`, `bars`, `analyzer` |
| Slider | `value`, `min`, `max` |
| ProgressBar | `value`, `min`, `max`, `percent`, `busy`, `showPercent` |
| NumberBox | `value`, `blank`, `min`, `max`, `step`, `text` |
| StatusBar | `text` (its first panel), `setText(panel, text)`, `textOf(panel)`, `panel` (the one clicked) |
| TreeView | `nodes`, `selected`, `path`, `record`, `select(what)`, `expand(what)`, `collapse(what)`, `setChildren(node, nodes)`, `refresh()` |
| TabControl | `currentPage`, `page` (its title), `pages`, `pageNumber(title)` |
| Timer | `interval`, `enabled`, `start()`, `stop()`, `restart()`, `running`, `count` |

### Message boxes

```
form.msgBox("Delete this book?", "Delete", "question", ["Yes", "No"], function (answer) {
    if (answer === 0)          // the first button
        form.deleteRecord();
});
```

The icon is `"info"`, `"question"`, `"warning"` or `"error"`. The code
after `msgBox` doesn't wait for the answer: what to do with it goes in
the function, which gets the number of the button pressed.

### On the desktop: notifications, the tray, addresses

**Notifications** pop up in the corner of the screen, over whatever the
person is doing, and stay in the bell's list in the tray:

```
App.notify("Backup done", "12 files copied.", { actions: ["Open folder"] }, function (action) {
    if (action === "Open folder")
        App.showForm("Backups");
});
```

Options: `actions` (buttons on it), `icon` (one of the app's pictures,
or an icon's name), `urgent` (it stays until it's closed), `seconds`
(how long it shows). The function gets the button's text, `""` when the
notification itself was clicked, or `null` when it was closed without
either. `App.notify` gives back the notification's number.

**The tray**: a program that works in the background (a timer that checks
for new orders, say) can keep an icon in the taskbar's tray, and keep
running when its window is closed:

```
// the start form's load event
App.tray.show({ icon: "logo.png", toolTip: "Orders: watching", menu: ["Open", "-", "Quit"] }, function (what) {
    if (what === "click" || what === "Open")
        App.showForm("Main");
    else if (what === "Quit")
        App.quit();
});
```

![A program's tray icon, and its menu](images/tray-menu.png)

`what` is `"click"` (the icon clicked), `"middle"` (its middle button) or
a menu item's text (`"-"` is a line between them). With no `icon`, an
installed program's is its installer's **Icon**. Without a function, a
click opens the start form and **Quit** quits. `keepRunning: false`
ends the program with its last window as usual. `App.tray.hide()` takes
it away; `App.tray.visible` says whether it's there.

### The Calendar

`App.calendar` puts events on the desktop's own Calendar (Start >
Programs > Calendar): a bill's due date, an appointment, a delivery. They
remind the person as the Calendar's own do.

```
// a bill saved: on the Calendar, a day's reminder before it's due
App.calendar.add({ key: "bill-" + form.record.id, title: form.record.Payee + " due",
                   start: form.record.DueDate, reminder: 1440, color: "red" });

// paid: the same event, changed
App.calendar.update("bill-" + form.record.id, { title: form.record.Payee + " (paid)", color: "green", reminder: -1 });
```

- **key** is the program's own name for the event (`"bill-7"`). Adding
  the same key again changes that event instead of adding another, so a
  program can simply add each bill whenever it's saved. `update`,
  `remove` and `get` take the key (or the id `add` gave back).
- An event: `title`, `start` (`"2027-01-01"` a whole day,
  `"2027-01-01T09:30"` a time, or a Date), `end`, `allDay`, `notes`,
  `location`, `link`, `color` (`red`, `green`, `blue`... or `#rrggbb`),
  `reminder` (minutes before; `-1` none), `repeat` (`none`, `daily`,
  `weekly`, `monthly`, `yearly`) with `interval`, `weekdays`, `until` or
  `count`.
- `add` and `update` answer `{ ok, id, error }`; one with no title or
  start is refused, saying why.
- `App.calendar.list(from, to)` is the program's events on those days,
  one for each day it's on (`date`, `title`, `start`...); `{ all: true }`
  for everyone's. `App.calendar.removeAll()` takes off every event the
  program added.
- A test run has a calendar of its own, empty when it starts: the
  person's own Calendar is left as it is.

**Addresses of its own**: in **Project > Properties**, **Address**
(`orders`) makes `orders://...` addresses the program's: a link to one
on a web page, in an e-mail or in a document opens the program (when
it's installed with its installer), and its code gets the address:

```
// the start form's load event
App.onUrl(function (url) {          // orders://order/1042
    var id = url.split("/").pop();
    form.goTo(Number(id));
});
```

`App.onUrl`'s function gets the address the program was started with
(also `App.url`), and every one opened while it runs: a second start
hands its address to the program that's running and ends, so there's
only ever one. To try it from the Studio: `win95apprun --url
orders://order/1042 project.w95proj`, or `App.receiveUrl(url)` in code.

In a test (`run_test`), notifications and the tray icon are said in the
test's output instead of shown: `Test.notificationAction("Open folder")`
clicks the last notification's button (`""` the notification, `null`
closes it), `Test.trayChoose("Quit")` chooses from the tray icon's menu
(`"click"`, the default, clicks it).

## Examples

**Total the pages read**, in a button's clicked code:

```
var books = Db.select("Books", { where: { Finished: { op: "<>", value: null } } });
var pages = 0;
books.forEach(function (b) { pages += b.Pages || 0; });
form.msgBox(books.length + " books finished, " + pages + " pages.", "So far");
```

**Search as you type**: a TextBox `searchBox`, in its changed code:

```
grid.search = searchBox.text;
```

**Show only what's overdue**: a CheckBox `overdueBox`, in its clicked code:

```
grid.rowFilter = overdueBox.checked
    ? function (r) { return r.Due < AppDates.stored("today", "Date") && !r.Paid; }
    : null;
```

**Sort by a ComboBox**: `sortBox`'s items are the fields' names, in its changed code:

```
grid.sortBy(sortBox.text, descendingBox.checked);
```

**Open a form on a record**: in a grid's rowActivated code,
`App.openForm("BookForm", { id: grid.currentId });`, and in BookForm's
load code:

```
if (form.args.id)
    form.loadRecord(form.args.id);
```

**Fill in a field before saving**: in a Save button's clicked code:

```
if (form.isNew && !form.record.Started)
    form.setField("Started", AppDates.stored("today", "Date"));
form.save();
```

**Say what's wrong your way**: in the form's validationFailed code:

```
var first = Object.keys(form.errors)[0];
statusLabel.text = form.errors[first];
```

**Play a sound when a record is saved**: a MediaPlayer `chime` (Visible
False, its Source a short sound), and in the form's saved code:
`chime.play();`. A song from a field: `player1.source = form.record.File;
player1.play();`.

**A clock**: a Timer `clock` (Interval 1000), and in its timer code:

```
timeLabel.text = new Date().toLocaleTimeString();
```

**Ask an API for something that isn't a table**:

```
var r = Db.callApi("shop", "POST", "/orders/" + form.record.id + "/ship", { carrier: "post" });
if (!r.ok)
    form.msgBox(r.error, "Shipping", "warning");
else
    statusLabel.text = "Tracking number " + r.data.tracking;
```

The same without waiting, so the window goes on while the API thinks:

```
statusLabel.text = "Shipping...";
Db.callApiAsync("shop", "POST", "/orders/" + form.record.id + "/ship", { carrier: "post" }, function (r) {
    statusLabel.text = r.ok ? "Tracking number " + r.data.tracking : r.error;
});
```

**A form that remembers**: in (General), `property int visits: 0`, and
in load, `visits += 1;`.

## The JavaScript

Code is JavaScript as Qt runs it: `var`, `let` and `const`, arrow
functions (`rows.map(r => r.Title)`), template strings, classes, `Map`
and `Set`, and Promises (`.then`). `async` and `await` aren't there yet:
what comes after a request that doesn't wait goes in its function, or in
`.then`.

## When code goes wrong

A mistake in code is said in the Output window when it runs, named by
form, event and line: `BooksForm, saveButton.clicked, line 2: ...`. Run
**Check for Problems** to find the ones that stop a form from opening at
all, before you start it.

### Breakpoints: pausing to look

When code runs but does the wrong thing, pause it and look at what it has.
Click in the gray strip beside a line of code (or press **F9** with the
cursor on it): a red dot, a **breakpoint**. A click on the dot takes it off.
Beside a comment or an empty line it goes to the next line with code.

Now **Start** the app and do what runs that code. Just before the line runs,
the app stops where it is, and the Studio comes forward with the line marked
in yellow. Beside Output are the code's variables, with what each holds; the
**+** beside a list or an object opens it. The app's window doesn't answer
until it goes on:

| Button | Key | What it does |
|---|---|---|
| Continue | F5 | On, to the next breakpoint or the end. |
| Step Into | F8 | One line; into a function of yours that it calls. |
| Step Over | Shift+F8 | One line, with all it calls. |
| Step Out | Ctrl+Shift+F8 | To what comes after this function's call. |
| Pause | | While it runs: stops at the next line of your code. |

- **Look at** works out any JavaScript there (`list.length`,
  `form.record.Name`, `Db.count("Books")`) and keeps it at the top of the
  list, worked out again at each pause. **×** takes it off. It really runs:
  `form.save()` there saves.
- The list over the variables says which code called this: choose one to see
  its line and its variables.
- **Run > Pause on Errors** stops at a line that goes wrong, breakpoint or
  not, with the variables that made it.
- **Run > Clear All Breakpoints** takes them all off. They're the Studio's,
  not the project's: they aren't saved, and a finished program has none.
- Breakpoints work in an app that was started with at least one (or with Pause
  on Errors); then more can be set while it runs. If it was started with none,
  End it and Start it again.
- Changed code runs after the next Start, as always: while it's paused, the
  line marked is the one from when it started.
- In a statement written over several lines, put it on the first.

[Contents](index.md) | Previous: [Forms and Elements](forms.md) | Next: [An AI Chat in Your App](ai-chat.md)
