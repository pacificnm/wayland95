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
| `Test.click(form, name)` | Click a Button, CheckBox, OptionButton, Label or Image. A Menu's or ToolBar's item: `Test.click(f, "menu1", "fileSave")`; a DataGrid's row: `Test.click(f, "grid", 0)`. |
| `Test.doubleClick(form, name, row)` | A DataGrid's or ListBox's row, double-clicked. |
| `Test.type(form, name, text, enter)` | Type into a TextBox: what was there is replaced. `true` last presses Enter after it. |
| `Test.pick(form, name, what)` | Choose a ComboBox's or ListBox's item, by its text or its index (from 0); set a Slider. |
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

A request with no answer gets a `501`. **View > Network** shows what a
real run sent and got; its **Copy as Test Mocks** gives you those answers
as `Test.mockApi` lines. See [Apps That Use the Web](web.md#testing-without-the-server).

## Recording in a test

A test run has no recording device: a **Recorder** records a prepared WAV
instead, played into it as if it came from the device (after the WAV's
end, silence, so a run-out groove's auto-stop still comes).

```
Test.recordFrom("/home/me/tests/side.wav", 8);   // 8 times as fast as it plays
var f = Test.open("RecordForm");
Test.click(f, "recordButton");
Test.wait(3000, function () {
    var rec = Test.element(f, "recorder1");
    Test.check(rec.elapsed > 20000, "24 seconds of the side recorded in 3");
    Test.equal(rec.clipped, 0, "nothing clipped");
    Test.check(rec.correlation < 0.98, "left and right differ");
});
```

`Test.recordFrom(wav, speed)` takes any PCM WAV (16 or 24-bit, mono or
stereo; it's taken as 44.1 kHz); `speed` (1) plays it faster, so a long side
takes a few seconds. Each `start()` plays it from its beginning. Give it
before the Recorder starts; call it again to change it. Without it, a
Recorder's `start()` is false, and says to use it.

`Test.click(form, "waveform1", 3000)` clicks a **Waveform** 3 seconds in:
the playhead goes there, its Player is told, and its **clicked** event runs.

The same from a Terminal, with no test script: `win95apprun --record-from
side.wav PROJECT` runs the app with its Recorders recording that WAV
(`--record-speed 4` four times as fast); a made program does it with
`W95APP_RECORD_FROM=side.wav`.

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
| `win95apprun --record-from WAV PROJECT` | Run it with its Recorders recording a prepared WAV instead of a device (`--record-speed N`: faster). |
| `win95apprun --eval SCRIPT PROJECT` | A script with the project's database as `Db`, and `Test.out(text)` to print: for looking at or fixing the data. |

And the Studio itself:

| | |
|---|---|
| `win95studio PROJECT` | Open the Studio with a project. |
| `win95studio --make-installer PROJECT -o FILE.deb` | **Make Installer**, with the settings it was last given. |
| `win95studio --assistant PROJECT REQUEST...` | The Assistant, without the window (see [The Assistant](assistant.md#from-a-terminal)). |

[Contents](index.md) | Previous: [Reference](reference.md)
