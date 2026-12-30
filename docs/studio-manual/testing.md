[Contents](index.md) | Previous: [Reference](reference.md)

# Testing Your App

A test is a short script that uses the app as a person would: it opens
a form, types into the boxes, clicks the buttons, answers the message
boxes, and checks that what happened is what should. Run it after every
change and you know at once if something that worked has stopped
working.

The app runs off the screen, with no sound. When the Assistant or Claude
runs a test, it runs on a **copy** of the database: it can add and
delete records without touching the data you've typed in.

## A test

This one is for the Book Club sample (**Help > Open the Book Club
Sample**). It adds a book without an author, sees Save refuse it, adds
the author, and deletes the book again:

```
var f = Test.form("BooksForm");
Test.click(f, "newButton");
Test.type(f, "titleBox", "Middlemarch");
Test.click(f, "saveButton");
Test.equal(Object.keys(f.errors), ["Author"], "an author is needed");
Test.type(f, "authorBox", "George Eliot");
Test.click(f, "saveButton");
Test.check(!f.isNew, "saved");
Test.equal(Db.count("Books", { Title: "Middlemarch" }), 1, "one Middlemarch");
Test.answer("Yes");
Test.click(f, "deleteButton");
Test.wait(200, function () {
    Test.equal(Test.lastMessage(), "Delete this record?", "it asked first");
    Test.equal(Db.count("Books", { Title: "Middlemarch" }), 0, "and it's gone");
});
```

What it says:

```
Test run: BooksForm open
[message warning] "Book Club": Author is required.  (OK) -> OK
[pass] an author is needed: ["Author"]
[pass] saved
[pass] one Middlemarch: 1
[message question] "Delete": Delete this record?  (Yes / No) -> Yes
[pass] it asked first: Delete this record?
[pass] and it's gone: 0
Finished in 0.5 s: 5 passed, 0 failed, 0 errors.
```

Each check is `[pass]` or `[FAIL]` (with what it got, and what it
wanted). Every message box is listed with the button it was answered
with. A mistake in the app's code is an `[error]`, named by form,
element, event and line, as in the Output window.

## Writing one

The start form is open when the test starts (`Test.form("BooksForm")`
gives it to you); open others with `Test.open("MembersForm")`. Elements
are named by their **Name**, as in code. A test can use everything the
app's code can, `App` and `Db` included, and `Test`:

| | |
|---|---|
| `Test.click(form, name)` | Click a Button, CheckBox, OptionButton, Label or Image. A Menu's or ToolBar's item: `Test.click(f, "menu1", "fileSave")`; a DataGrid's row: `Test.click(f, "grid", 0)`; its heading, by the field's name (it sorts): `Test.click(f, "grid", "Title")`. A row with keys held (MultiSelect): `Test.click(f, "grid", 3, "ctrl")`, `"shift"`, `"ctrl shift"`. |
| `Test.rightClick(form, name, row, item)` | Right-click a DataGrid's row (its **menuOpening** runs) and choose an item of its menu, by its text or name: `Test.rightClick(f, "grid", 0, "Delete")`. It fails if the item is turned off. |
| `Test.doubleClick(form, name, row)` | A DataGrid's or ListBox's row, double-clicked. A DataGrid heading's edge, by the field's name: `Test.doubleClick(f, "grid", "Title")` (the column fitted). |
| `Test.filter(form, name, field, text)` | Type into a DataGrid's filter box, under the field's heading (ShowFilters). |
| `Test.dragColumn(form, name, field, pixels)` | Drag a DataGrid heading's right edge so many pixels right (less than 0: left). |
| `Test.type(form, name, text, enter)` | Type into a TextBox: what was there is replaced. `true` last presses Enter after it. |
| `Test.pick(form, name, what)` | Choose a ComboBox's or ListBox's item, or a TabControl's page, by its text or its index (from 0), or a TreeView's node, by its text or its path (`["Queen", "Jazz"]`); set a Slider or a NumberBox. |
| `Test.tick(form, name)` | A Timer goes off now. |
| `Test.answer(button)` | How to answer the next message box: a button's text or index. Without it, its first button. |
| `Test.choose(path)` | How to answer the next file box: a path, or a list of them. Without it, it's cancelled. |
| `Test.check(ok, what)` | Passes if `ok` is true. |
| `Test.equal(got, want, what)` | Passes if the two are the same (lists and records too). |
| `Test.wait(ms, function () { })` | Wait, then go on. Message boxes answer after the code that showed them goes on, and requests take time: wait before checking what they did. |
| `Test.messages()`, `Test.lastMessage()` | The message boxes' text so far. |
| `Test.log(...)` | A line of your own in what it says. |
| `Test.done()` | The end (it also ends by itself when there's nothing left to wait for). |

The [Reference](reference.md#test-in-a-test) has them all, notifications,
the tray and help included.

A test can't click something the person couldn't: an element that isn't
**Visible** or **Enabled** is an error, as is one that isn't on the form.

## Without the web: mocks

An app that uses an API or `App.http` can be tested without its server
(and without signing in): the test gives the answers.

```
Test.mockApi("shop", "GET /products/*", { id: 7, name: "Kettle", price: 24 });
Test.mockApi("shop", "POST /orders", { id: 1 }, { status: 201 });
Test.mockHttp("GET https://api.example.com/rates", { EUR: 0.92 }, { delay: 300 });
...
Test.equal(Test.calls().length, 2, "two requests");
```

`App.downloadFile` is answered by `Test.mockHttp` too, and `{ file: path }`
as the data answers with a file's bytes (a picture standing in for a cover
on the web): `Test.mockHttp("GET https://i.discogs.com/*", { file: "/path/cover.jpg" })`.

A request with no answer gets a `501`. **View > Network** shows what a
real run sent and got; its **Copy as Test Mocks** gives you those answers
as `Test.mockApi` lines. See [Apps That Use the Web](web.md#testing-without-the-server).

## A test's own folder: Test.folder

Each test run has a folder of its own, `Test.folder`: a real, empty folder
made as the test starts and deleted when it passes. When it fails, the
folder is kept, and the last line of what the test says is where it is
(`Test.folder kept: /tmp/w95test-...`), to look at what it made.

Inside `Test.folder` the app's code really makes folders:
`App.system.makeFolder(Test.folder + "/album/sides")` makes them, and
`App.system.info` says what's really there. Anywhere else a test only
pretends (`makeFolder` is true and nothing is made), so a test can't change
your folders. Point the app at a folder inside it and the app's own "make
the folder" code is tested for real:

```
var album = Db.insert("Albums", { title: "Test", folder: Test.folder + "/album" });
Test.open("RecordSideForm", { album: album.id });   // it makes album/sides/ itself
```

## Recording in a test

A test run has no recording device: a **Recorder** records a WAV instead,
played into it as if it came from the device (after the WAV's end,
silence, so a run-out groove's auto-stop still comes).
`Test.makeSide(name, options)` makes the WAV: a made-up side of a record,
written into `Test.folder`, and gives back its path.

```
var side = Test.makeSide("side.wav");             // the side below, 26 seconds
Test.recordFrom(side, 8);                         // 8 times as fast as it plays
var f = Test.open("RecordForm");
Test.click(f, "recordButton");
Test.wait(3000, function () {
    var rec = Test.element(f, "recorder1");
    Test.check(rec.elapsed > 20000, "24 seconds of the side recorded in 3");
    Test.equal(rec.clipped, 0, "nothing clipped");
    Test.check(rec.correlation < 0.98, "left and right differ");
});
```

The side sounds like a record: surface noise (the lead-in groove, the gaps
and the run-out), three tracks of tone, a quiet moment inside the second
that's too short to be a gap, the needle going down, and a pop in the first
gap. With no options:

| Time | |
|---|---|
| 0 to 2 s | the lead-in groove: surface noise, the needle going down at 0.1 s |
| 2 to 8 s | track 1 (left 440 Hz, right 660 Hz: left and right differ), peaks at -6 dBFS |
| 8 to 10 s | a gap, with a pop at 9 s |
| 10 to 16 s | track 2, quiet for 0.4 s at 13 s |
| 16 to 17.2 s | a gap |
| 17.2 to 22 s | track 3 |
| 22 to 26 s | the run-out groove |

`App.audio.analyze` finds its two gaps (one in 8 to 10 s, one in 16 to
17.2 s), a noise floor of about -60 dBFS, the music starting at 2 s and
ending at 22 s, and a peak of -6 dBFS.

Its options (times in ms):

| Option | Default | |
|---|---|---|
| `length` | 26000 | How long. |
| `rate` | 44100 | Samples a second. |
| `bits` | 16 | 16 or 24. |
| `tracks` | `[[2000, 8000], [10000, 16000], [17200, 22000]]` | The music: `[start, end]` each. The rest is surface noise. |
| `dips` | `[[13000, 13400]]` | Quiet moments inside a track (noise only, too short for a gap). |
| `peak` | -6 | The music's peak, dBFS. |
| `noise` | -60 | The surface noise, dBFS. |
| `clicks` | `[100, 9000]` | Clicks (the needle going down, a pop), 1 ms long; the first 4 ms. |
| `mono` | false | Left and right the same, the noise too (a mono input). |
| `clip` | `[]` | Tracks (by index, from 0) played too loud, clipped at full scale. |
| `gain` | 0 | dB on the music and the clicks, not the noise: -40 is a gain set far too low. |
| `seed` | 95 | The noise's seed. |
| `hum` | none | `{ freq: 60, db: -50 }`: mains hum at 50 or 60 Hz, its level dBFS (RMS), on both channels. |
| `rumble` | none | `-30`: a 10 Hz tone at that level (dBFS RMS), the rumble a turntable makes. |
| `dc` | none | `0.02`: a DC offset, a fraction of full scale. |

The same options always make the same file, byte for byte. Four that test
an input check:

```
var SIDE  = Test.makeSide("side.wav");
var MONO  = Test.makeSide("mono.wav",  { mono: true });
var CLIP  = Test.makeSide("clip.wav",  { clip: [1] });
var QUIET = Test.makeSide("quiet.wav", { gain: -40 });
```

`name` is a file's name (`"side.wav"`), not a path: it goes in
`Test.folder`. A wrong option, or a name with a folder in it, stops the
test with what's wrong.

`Test.recordFrom(wav, speed)` takes any PCM WAV (16 or 24-bit, mono or
stereo; it's taken as 44.1 kHz), Test.makeSide's or one of your own;
`speed` (1) plays it faster, so a long side
takes a few seconds. Each `start()` plays it from its beginning. Give it
before the Recorder starts; call it again to change it. Without it, a
Recorder's `start()` is false, and says to use it.

A test run's recording devices are made up: "Scarlett 2i2 USB Analog
Stereo" (the default) and "Built-in Audio Analog Stereo", in a Recorder's
`sources` and in `App.system.info`. `Test.unplugInput("Scarlett")` pulls
the Scarlett out, at once: a Recorder recording from it stops (the WAV so
far kept; **stopped**, then **failed** with `failure` `"unplugged"`), a
Recorder's `start()` on it is false (`failure` `"noDevice"`), it leaves
both lists (the default moves to the built-in one), and
`App.system.watch`'s functions are called. `Test.plugInput("Scarlett")`
plugs it back in.

```
Test.recordFrom(Test.makeSide("side.wav"), 8);
var f = Test.open("RecordForm"), rec = Test.element(f, "recorder1");
Test.click(f, "recordButton");
Test.wait(1000, function () {
    Test.unplugInput("Scarlett");
    Test.equal(rec.failure, "unplugged", "pulled out: it stops");
    Test.check(App.audio.info(rec.path).duration > 5000, "what was recorded is kept");
    Test.click(f, "recordButton");
    Test.equal(rec.status, "stopped", "Record does nothing with no Scarlett");
    Test.done();
});
```

`Test.click(form, "waveform1", 3000)` clicks a **Waveform** 3 seconds in:
the playhead goes there, its Player is told, and its **clicked** event runs.
`Test.click(form, "tabs1", 12)` clicks bar 12 of a **TabPlayer** (once its
file is loaded): the cursor goes there, and its **beatClicked** event runs;
`Test.doubleClick(form, "tabs1", 12)` plays from there. A test makes no
sound, and a TabPlayer's time stands still until the test moves it:
`Test.tabsAdvance(form, "tabs1", 5000)` plays 5 seconds at once, with all
the events on the way. Nothing is printed either: `Test.choose(path)`
before the code calls `print()` or `printChords()` puts the pages in that
PDF (with no answer, the Print dialog is cancelled).

A **Tuner** hears only what the test gives it, once it's listening:
`Test.tunerFeed(form, "tuner1", 82.41, 500)` is half a second of a low E,
`0` in place of the Hz is silence, and an array is samples of your own (-1
to 1, 44,100 a second). With `Test.recordFrom(path)` it hears that WAV, as
a Recorder does.

The same from a Terminal, with no test script: `win95apprun --record-from
side.wav PROJECT` runs the app with its Recorders recording that WAV
(`--record-speed 4` four times as fast); a made program does it with
`W95APP_RECORD_FROM=side.wav`.

## USB sticks in a test

A test run never sees the computer's own drives: `App.drives.list()` lists
only made-up ones, so a test can't copy to (or format) a real stick.
`Test.fakeDrive(options)` makes one and gives its id: a folder in
`Test.folder` (`Test.folder/media/CAR USB`) that the app sees as a mounted
USB stick. `mount`, `unmount`, `eject` (it leaves the list), `format` (it's
emptied and its label set) and `copyFiles` work on it as on a real one;
copying writes real files there, FAT's rules kept (no file of 4 GB or more,
no `:` in a name), and its `free` is its size less what's in its folder.

| Option | Default | |
|---|---|---|
| `label` | `"CAR USB"` | |
| `uuid` | made up, FAT-style (`"1A2B-3C4D"`) | the same one each run: give one to match a remembered stick |
| `fsType` | `"vfat"` | `"exfat"`, `"ntfs"`, `"ext4"`, `""` (unformatted) |
| `size` | 1 GB | give a small one to see "not enough room" |
| `mounted` | true | false: the app has to mount it |
| `speed` | as fast as it can | bytes a second it's written at: a slow stick, to try **Cancel** |
| `vendor`, `model`, `connection` | `"SanDisk"`, `"Cruzer Blade"`, `"usb"` | |

`Test.unplug(id)` pulls it out and `Test.plug(id)` plugs it back in, and
`App.drives.watch`'s functions are called each time. `Test.makeFile(name,
bytes)` makes a file of that size in `Test.folder` to copy (`name` may have
folders; it's zeros, and takes no room on the disk, so a 5 GB one is fine;
make it again with another size and it has changed).

```
var stick = Test.fakeDrive({ uuid: "1234-ABCD" });
Db.update("Settings", 1, { car_drive_uuid: "1234-ABCD" });
var mp3 = Test.makeFile("album/01 - Song.mp3", 8000000);
Test.open("SyncForm");
Test.click("SyncForm", "buttonSync");
Test.wait(2000, function () {
    var m = App.drives.list()[0].mountPath;
    Test.check(App.fileInfo(m + "/Music/Band/2024 - Album/01 - Song.mp3").exists, "the song is on the stick");
    Test.check(App.readTextFile(m + "/Music/Band/2024 - Album/Album.m3u").ok, "and its playlist");
});
```

## Music CDs in a test

A test run never sees the computer's CD drives. `Test.fakeCd(options)` makes
one with a CD in it, and gives `{ id, insert(cd), remove() }`: `remove()`
takes the CD out, `insert(cd)` puts another in (the same options), and
`App.cd.watch`'s functions are called. Ripping writes a real WAV, a tone, in
`Test.folder`.

| Option | |
|---|---|
| `tracks` | The tracks' lengths, ms: `[4000, 5000]`. None: the drive's empty. |
| `data` | true: a data track after them |
| `cdText`, `mcn` | As `App.cd.read` gives them |
| `badSectors` | `{ 2: 3 }`: track 2 has 3 |
| `unreadable` | `[3]`: track 3 fails |
| `speed` | Times as fast as it plays, to try **Cancel**; as fast as it can without it |
| `vendor`, `model` | |

```
var cd = Test.fakeCd({ tracks: [2000, 3000], badSectors: { 2: 1 } });
App.cd.rip(cd.id, 2, Test.folder + "/02.wav").then(function (r) {
    Test.equal([r.ok, r.badSectors], [true, 1], "ripped, with a bad spot");
    Test.done();
});
```

## Tests kept with the project

The tests you keep go in a folder beside the project named after it:
`VinylRipper.w95proj`'s in `VinylRipper.tests/`, one script a file
(`record-side.js`, `split-side.js`...), the way its help pages are in
`VinylRipper.help/`. An older `VinylRipper.test.js` beside the project is
one more test.

**Run > Run Tests** runs them all, one after another, and says in the
Output window which passed and which failed, with what failed:

```
--- Running 4 tests ---
PASS  input-test (18 passed, 0 failed, 0 errors)
FAIL  record-side (16 passed, 1 failed, 0 errors)
      [FAIL] into the album's sides/A.wav: got "", wanted ".../album/sides/A.wav"
      Test.folder kept: /tmp/w95test-record-side-Xc81QZ
PASS  split-side (7 passed, 0 failed, 0 errors)
PASS  system-check (9 passed, 0 failed, 0 errors)
3 passed, 1 failed
```

Each test runs on its own:

- on a **fresh copy of the database** (the project's own isn't changed, and
  what one test adds isn't there for the next);
- with **no form open** first: the test opens what it needs with
  `Test.open` (so mocks can be given before anything asks);
- for at most **60 seconds**;
- with nothing given to it: it makes what it needs itself (`Test.folder`,
  `Test.makeSide`, records with `Db.insert`).

The Assistant and Claude keep tests there with their **test_scripts**
tool and run them with **run_tests**: "write a test for Record Side and
keep it" is enough.

From a Terminal, `win95apprun --test-all PROJECT` does the same: a PASS or
FAIL line for each test, and exit 1 if any failed (for a script or a
build); `--only record-side` runs one.

## Running a test

**Ask the Assistant or Claude.** "Write a test that adds a book and
deletes it, and run it" is enough: they use the Studio's **run_test**
tool, read what it says, and fix the app (or the test) until it passes.
They test what they build on their own, too.

**From a Terminal**, with the runner that comes with the Studio:

```
win95apprun --test books-test.js bookclub.w95proj
```

This one uses the project's own database. To keep that as it is, copy
the database to a folder of its own and give the test that folder:

```
mkdir -p /tmp/books && cp bookclub.db /tmp/books/
win95apprun --test books-test.js bookclub.w95proj --data /tmp/books
```

It exits with 0 when everything passed, and 1 when a check failed, the
code went wrong or it ran out of time: a script or a build can run your
tests and stop when one fails. Its options:

| | |
|---|---|
| `--data FOLDER` | The folder the SQLite database it uses is in (a copy). Without it, the project's own. |
| `--timeout SECONDS` | How long before it's stopped (20). |
| `--no-start` | Don't open the start form first (to set up mocks before `Test.open`). |
| `--record-from WAV` | Its Recorders record this WAV instead of a device (as `Test.recordFrom`); `--record-speed N` plays it N times as fast. |

In a test, `App.testing` is `true`, notifications and the tray are only
pretended, nothing is put on the desktop's Calendar (a test has a
calendar of its own), and secrets are kept for the run only.

## The runner's other commands

`win95apprun` runs an app's project as it is, as **Start** does, and
does the Studio's other work too:

| | |
|---|---|
| `win95apprun PROJECT` | Run it (the Studio's **Start**). |
| `win95apprun --check PROJECT` | What's wrong with it, one problem a line (**Check for Problems**); exit 1 if anything is. |
| `win95apprun --build PROJECT -o FILE` | Make the program (**Make Program**). |
| `win95apprun --qml PROJECT FORM` | What a form compiles to (**View > QML Source**). |
| `win95apprun --shot PROJECT FORM -o FILE.png` | A picture of a form as it opens, its load event run. |
| `win95apprun --test SCRIPT PROJECT` | A test, as above. |
| `win95apprun --test-all PROJECT` | Every test kept with the project (**Run > Run Tests**); `--only NAME` one of them. |
| `win95apprun --record-from WAV PROJECT` | Run it with its Recorders recording a prepared WAV instead of a device (`--record-speed N`: faster). |
| `win95apprun --eval SCRIPT PROJECT` | A script with the project's database as `Db`, and `Test.out(text)` to print: for looking at or fixing the data. |

And the Studio itself:

| | |
|---|---|
| `win95studio PROJECT` | Open the Studio with a project. |
| `win95studio --make-installer PROJECT -o FILE.deb` | **Make Installer**, with the settings it was last given. |
| `win95studio --assistant PROJECT REQUEST...` | The Assistant, without the window (see [The Assistant](assistant.md#from-a-terminal)). |

[Contents](index.md) | Previous: [Reference](reference.md)
