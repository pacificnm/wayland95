# Building apps in Wayland Studio

Wayland Studio (win95studio) makes Windows 95-style desktop apps for
Wayland 95, the way Visual Basic did: **tables** (an ORM over SQLite,
MySQL or PostgreSQL, each field with its own validation) and **forms**
(windows laid out in pixels, with JavaScript event code). A project is
one JSON file, `NAME.w95proj`. These tools edit that file; a Studio
window that has it open reloads it, so the user sees each change.

## How to work

1. `new_project` (or `get_project` for an existing one).
2. `put_table` for each table the app keeps.
3. `put_form` for each window (or `put_element` one element at a time),
   then `set_code` for what the elements and the form do.
4. `check_project`: compiles everything, the code too. Fix what it says.
5. `show_form`: look at each form as it opens. Fix the layout until it
   looks right: aligned, nothing cut off, nothing overlapping.
6. `run_test`: drive it as a person would (click, type, pick, answer the
   message boxes) and check what it does, on a copy of its database. Run
   one for what each form's code is for; fix what it finds. For example:

   ```
   Test.type("BooksForm", "titleBox", "Dune");
   Test.click("BooksForm", "menu1", "fileSave");
   Test.equal(Db.count("Books"), 1, "Save adds the book");
   Test.answer("Yes");                      // the next message box
   Test.mockApi("shop", "GET /books", [{ id: 1, title: "Dune" }]);  // an API's answer, no server
   Test.click("BooksForm", "deleteButton");
   Test.wait(200, function () { Test.equal(Db.count("Books"), 0, "Delete, Yes: it's gone"); });
   ```
7. `run_app` starts it on the user's desktop for them to try;
   `build_program` makes a program file (no Studio needed to run it).
8. When the user ran it from the Studio and says it crashed, failed or
   showed an error, read `studio_output` first: the Output window (what
   it printed, its code's mistakes by form, event and line, "The app
   crashed: ..." and how it ended) and, with pane `network`, each
   request it made (`request`: one in full). Fix the cause it shows.

Every write is checked first and refused, with why, if it's wrong (an
unknown property, a bad name, a value of the wrong kind). After a write
the result lists what the compiler found wrong in the whole project.

Read the other topics before writing a lot: `studio_reference` with
topic `elements` (each element's properties and events; with `element`
for one), `fields` (data types, field settings, Validation Rules).
`studio_manual` has the user's manual: `code.md` is the full API for
event code, `forms.md` and `data-designer.md` say what everything does.

## The project

```json
{
  "format": 1,
  "app": { "name": "bookclub", "title": "Book Club", "version": "1.0", "startForm": "BooksForm" },
  "database": { "driver": "sqlite", "file": "bookclub.db" },
  "tables": [ ... ],
  "forms": [ ... ]
}
```

- `app.name`: the program's name (its data folder, its window class):
  small letters, no spaces. `app.title`: what people read.
  `app.startForm`: the form that opens first.
- `database`: SQLite keeps a file beside the project (`file`). For
  MySQL/MariaDB or PostgreSQL: `{ "driver": "mysql" | "postgresql",
  "host", "port", "name", "user", "password" }`. The tables are made
  (and new fields added) when the app runs.
- A project may also have `apis` (web APIs used as tables) and `ai`
  (the key for AIChat elements). Leave them as they are unless asked.

## A table

```json
{
  "name": "Books",
  "label": "Books",
  "fields": [
    { "name": "Title", "type": "text", "required": true, "maxLength": 80 },
    { "name": "Genre", "type": "choice", "choices": ["Fiction", "Poetry"], "default": "Fiction" },
    { "name": "Reader", "type": "lookup", "lookupTable": "Members" },
    { "name": "Pages", "type": "integer", "min": 1 },
    { "name": "Added", "type": "datetime", "auto": "created" }
  ]
}
```

- Names start with a letter: letters, digits and `_`. Code reads a field
  as `form.record.Title`.
- Every table gets a key `id`, numbered by the database (`record.id`).
  Don't add an `id` field.
- A `lookup` field holds the id of a record of `lookupTable`; a ComboBox
  bound to it lists that table's records by their first text field.
- `required`, `unique`, lengths, ranges, `pattern` and a Validation Rule
  (`validator`, `validatorArg`, `message`) are checked on every save, in
  the app and in code (`Db.insert`). Topic `fields` lists them all.

## A form

```json
{
  "name": "BooksForm",
  "width": 644,
  "height": 382,
  "props": { "title": "Book Club", "table": "Books" },
  "code": {
    "general": "function stars(n) { return \"*\".repeat(n); }",
    "current": "statusLabel.text = form.isNew ? \"A new book\" : form.record.Title;"
  },
  "controls": [ ... elements ... ]
}
```

- `width` and `height`: the inside of the window in pixels (the title
  bar and borders are extra).
- `props.table` makes it a data form: it shows one record of that table
  at a time, and elements whose `props.field` names a field show and
  edit it. Menu/ToolBar actions and code move through the records and
  save them; validation errors mark the elements of the fields that
  failed.
- `code`: the form's events (`load`, `current`, `saved`,
  `validationFailed`, `unload`) and `general`: functions and variables
  that the form's other code can use.

## An element

```json
{ "type": "TextBox", "name": "titleBox", "x": 108, "y": 64, "width": 180, "height": 21,
  "props": { "field": "Title" },
  "events": { "changed": "statusLabel.text = \"Edited\";" } }
```

- `name`: starts with a small letter (letters, digits, `_`), unique on
  its form. Code uses it: `titleBox.text`.
- `props`: only the ones that differ from the default. Each type's are
  in topic `elements`.
- Menu and ToolBar sit across the top of the form: their x, y and width
  are set for them (a Menu first, 20 high; ToolBars below it, 28 high).
  Start the other elements below them.
- Frame and Shape are drawn behind the other elements; put the elements
  that are "in" a Frame inside its rectangle (there is no nesting).
- A Timer is only seen in the Studio (28x28; put it in a corner): its
  `timer` event runs every `interval` ms while it's `enabled`.
- A Visualizer's and an Equalizer's `player` is the Name of a MediaPlayer
  on the same form. The equalizer is the MediaPlayer's (`equalizer`,
  `eqPreset`, `eqPreamp`; code: `eqGains`, `setEqGain`, `applyEqPreset`);
  an Equalizer (392x152) shows and changes it.
- A DataGrid's `columns` can give widths: `["Title:180", "Artist",
  "Length:48"]` (the ones without share what's left). A click on a heading
  sorts by it, a second click the other way (`sortable`, AllowSort;
  `orderBy` and `descending` the order it opens in); `showFilters` puts a
  filter box under each heading ("smith", ">= 18", "<> Yes", "=" for
  empty); a heading's right edge drags to resize its column, and a
  double-click on it fits it (`resizeColumns`). In code:
  `grid.sortBy(field, descending)`, `grid.setFilter(field, text)`,
  `grid.where` (Db.select's, asked of the database), `grid.rowFilter =
  function (r) { return ... }`, `grid.setColumnWidth(field, px)`,
  `grid.fitColumn(field)`. `rowsPerPage` (0: all) shows them a page at a
  time with a pager bar at the foot: `grid.page`, `grid.pageCount`,
  `grid.goToPage(n)`, `nextPage()`, `previousPage()`; `grid.rows` is the
  page's, `grid.matching` every page's. `multiSelect`: Ctrl+click,
  Shift+click choose several; `grid.selectedRows`, `selectedIds`,
  `selectIds(ids)`, `selectAll()`, `clearSelection()`. `menuItems`
  (`["&Edit", "&View", "-", "&Delete"]`) is a right-click menu on the
  rows: in `menuItemClicked`, `grid.menuItem` ("Delete") and
  `grid.selectedRows`; in `menuOpening`, `grid.setMenuEnabled(item, on)`.
  A column's format after its width: `"Balance:96:money"` (money,
  money0, number, number2, percent, percent1, text; `red` for red
  negatives, `bold`), or `grid.formats = { Rate: "percent" }`;
  `negativeColor` for every number column; `grid.rowStyle = function (r)`
  and `grid.cellStyle = function (field, value, r)` return `{ foreColor,
  backColor, fontBold, fontItalic }`. `summary` (`["Balance: sum"]`, or
  `{ Balance: "sum" }`; sum, count, average, min, max) is a bold totals
  row under the rows, of every row that gets through the filters.
  `"=Balance:96:money"` in Columns is a calculated column: `grid.computed
  = { Balance: function (r) { return ...; } }`, and `refreshOn:
  ["Transactions"]` reads the rows again when that table changes.
  Events `sorted`, `filtered`, `columnResized`, `pageChanged`,
  `selectionChanged`, `menuOpening`, `menuItemClicked`.

### Laying out a form the Windows 95 way

- Margins of 8 to 12 pixels; elements on an 8-pixel grid where it fits.
- Labels 17 high, left of their box, the label's top 2 pixels lower than
  the box's; text boxes and combo boxes 21 high; buttons 75 to 80 wide
  and 23 to 24 high, in a row at the bottom or down the right side.
- Line labels up in one column and their boxes in the next.
- The form only as big as what's on it, plus the margin.
- `show_form` after every few changes: what looks wrong usually is.

## Menus and toolbars

```json
{ "type": "Menu", "name": "menu1", "height": 20, "props": { "menus": [
  { "text": "&File", "name": "fileMenu", "items": [
    { "text": "&New", "name": "fileNew", "shortcut": "Ctrl+N", "action": "newRecord" },
    { "text": "&Save", "name": "fileSave", "shortcut": "Ctrl+S", "action": "save" },
    { "separator": true },
    { "text": "E&xit", "name": "fileExit", "action": "quit" } ] } ] } }
```

```json
{ "type": "ToolBar", "name": "toolBar1", "height": 28, "props": { "buttons": [
  { "text": "Save", "name": "saveTool", "icon": "save", "toolTip": "Save the book", "action": "save" },
  { "text": "", "name": "nextTool", "icon": "next", "toolTip": "The next book", "action": "next" },
  { "separator": true } ] } }
```

- A tool button shows an `icon`: one of Wayland 95's own (`new`, `save`,
  `delete`, `first`, `previous`, `next`, `last`, `print`, `find`,
  `people`...; studio_reference topic `elements`, element `Icons`, lists
  them all). Use them rather than a `glyph` (a character, the old way) or
  a `picture` file. With `showCaptions` (true by default) the text shows
  beside the icon; a button with an empty text shows just its icon.
- A Button can have an `icon` too (`props.icon`), left of its text.

- `&` marks the access key (only in menu items: a Label or Button shows
  it as it is). Item names are unique on the form.
- `action`: `openForm` (with `"form": "OtherForm"`), `closeForm`, `quit`,
  `newRecord`, `save`, `deleteRecord` (asks first), `first`,
  `previous`, `next`, `last`.
- An item with no action runs the element's `itemClicked` event, where
  `menu1.item` is the item's name.

## Code

Event code is JavaScript, run with the form's elements by name and:

- `form`: `form.record`, `form.save()`, `form.newRecord()`,
  `form.loadRecord(id)`, `form.msgBox(text, title, icon, buttons, fn)`...
- `App`: `App.openForm("Name", args)`, `App.msgBox(...)`, `App.quit()`.
- `Db`: `Db.select("Books", { where: { Genre: "Fiction" }, orderBy: "Title" })`,
  `Db.get`, `Db.insert`, `Db.update`, `Db.remove`, `Db.count`.
- `AppDates`: dates as they're kept (`2026-11-17`, `14:30:00`).
- Files: `App.chooseFile`, `chooseFiles`, `chooseFolder`, `chooseSaveFile`
  (the Win95 boxes; `(options, function (answer) { })`, options `title`,
  `folder`, `filters: ["Music (*.mp3)"]`, `name`, `suffix`),
  `App.listFiles(folder, "*.mp3 *.flac", recursive)`, `App.fileInfo(path)`,
  `App.readTags(path, function (tags) { })` (a media file's title,
  artist, album... without playing it).
- The web: `Db.callApi(api, method, path, body)` waits for an API's
  answer; `Db.callApiAsync(api, method, path, body, query, fn)` and
  `App.http.get(url, options)` / `post(url, body, options)` don't (a
  Promise, or the function last; the answer `{ ok, status, data, error }`,
  never a rejection). No `async`/`await`: use `.then`. Page `web.md`.
  An API table with `offline: true` keeps its pages on disk and shows them
  when the API can't be reached; changes then are queued (`queued: true`)
  and sent when it answers: `Db.offlineState(t)`, `Db.queued()`,
  `Db.sendQueued()`, `Db.queueSent`.
  Live: `App.http.events(url, { headers }, function (e) { e.event, e.data })`
  (server-sent events; `.on("kind", fn)`, `.close()`) and
  `App.ws.connect(url, { onOpen, onMessage: function (m) { m.data }, onClose })`
  (`.send(obj)`, `.close()`): both connect again by themselves after a drop.
  A GraphQL API: `Db.graphql(api, "query ($id: ID!) { order(id: $id) { total } }",
  { id: 7 })` -> `{ ok, data, errors, error }`. Project > Import API
  Description reads OpenAPI/Swagger (HAL and JSON:API answers understood:
  a JSON:API table has `jsonApi: "<type>"`), Postman collections and GraphQL schemas
  (an API table of a GraphQL API has `graphql: { list, get, create, update,
  delete }`, the operations it POSTs).
  In run_test, answer for an API instead of its server: `Test.mockApi(api,
  "GET /path/*", data, { status, headers, delay })`, `Test.mockHttp("GET
  https://...", data)`, `Test.calls()` (what was asked); no sign-in, a 501
  for a request with no answer. Give them before what asks (--no-start).
  A path can say its query: "GET /items?page=2" (?page=* any). The Studio's
  View > Network has Copy as Test Mocks: a real run's answers as these lines.
  The proxy: set_app `proxy` ("" the computer's, "none", "http://host:3128")
  and `noProxy`; `Db.setProxy(proxy, noProxy)` from code.
- Claude from code, without an AIChat: `App.ai.ask(prompt, { system,
  maxTokens, schema }, fn)` (a Promise too) answers `{ ok, text, data,
  error }`; with `schema` (a JSON schema, or the short way `{ name:
  "string", price: "number", tags: ["string"], kind: ["a", "b"] }`) `data`
  is the answer as an object that fits it. `App.ai.check(value, schema)`.
  `App.ai.stream(prompt, options, function (piece, soFar) { })` the same,
  its text as it comes. `form.fillFromText(text, fn)` fills the form's
  record from text (`{ ok, filled, error }`; not saved); the Action
  `fillFromClipboard` does it with `App.clipboard`.
  Uses the project's AI key. Page `ai-chat.md`.
- The desktop's Calendar: `App.calendar.add({ key, title, start
  ("2027-01-01" or "2027-01-01T09:30" or a Date), end, allDay, notes,
  reminder (minutes; -1 none), repeat (none/daily/weekly/monthly/yearly),
  color })` -> `{ ok, id, error }` (the same key again changes it),
  `update(key, changes)`, `remove(key)`, `get(key)`, `list(from, to, { all })`,
  `removeAll()`. A test run has a calendar of its own. Page `code.md`.
- Other files in the project's folder (a plan, notes, sample data,
  pictures): the project_files tool lists, reads, writes and deletes
  them, and makes folders (only inside that folder).
- The app's help (the help_pages tool writes it, NAME.help/ beside the
  project): F1 shows index.md; a menu item's or tool button's action
  `showHelp` (the first page);
  `App.showHelp("paying-a-bill")` -> false if there's no such page;
  `App.hasHelp`, `App.helpPages()` -> `[{ file, title }]`. In a test run
  `App.testHelpShown()` lists what it showed. Page `help-pages.md`.
- Starting with the session: `App.startAtLogin` (get/set: an XDG autostart
  entry), `App.atLogin` (started that way); the installer's "Start when
  signing in". `App.checkForUpdate(fn)` -> `{ ok, newer, version, url, notes }`
  from the installer's "Updates from" (`App.updateUrl`; JSON `{ version, url, notes }`),
  also checked once a day by an installed program, with a notification.
- The desktop: `App.notify(title, text, { actions: ["Open"] }, fn(action))`;
  `App.tray.show({ icon, toolTip, menu: ["Open", "-", "Quit"] }, fn(what))`
  (what: "click" or the menu item; keeps running with no window open);
  `App.onUrl(fn(url))` for the app's own addresses (Project > Properties >
  Address, `app.urlScheme`: myapp://...). In run_test they're said in the
  output; `Test.notificationAction("Open")`, `Test.trayChoose("Quit")`,
  `App.receiveUrl(url)`. Page `code.md`.
- Keys: write `${secret:name}` (not the key itself) in an API's sign-in,
  the AI key or the database password; the person keeps the value in
  Project > Secrets, and a made program asks for it on its first run.
  `App.secret("name")` in code.

- Recording sound: a **Recorder** element (`recorder1.start("~/Music/side.wav")`,
  `pause()`, `resume()`, `stop()`; its Source a device's name or part of it,
  like "Scarlett"; a Pro Audio device's inputs 1 and 2 are left and right;
  `peak`, `clipped`, `correlation`, `elapsed`; events started, paused,
  stopped, silence, failed) records a 24-bit stereo WAV. `start()` on a
  device that isn't plugged in is false (failed, `failure` "noDevice");
  pulled out while recording, it stops, keeps the WAV so far, and fails
  with `failure` "unplugged". `available` (its Source is plugged in now)
  and `sources` are kept up to date; `App.system.sound()` reads the
  devices now and `App.system.watch(function (sound) { })` is called when
  one is plugged in or pulled out (don't keep a list read once). A **Waveform**
  draws a WAV, an MP3 or a FLAC (`file`; an MP3's times are its player's,
  so a track's own MP3 lines up) or a Recorder as it records (`recorder`),
  with a MediaPlayer's playhead (`player`) and `markers` [{ time, label }]
  (event markersChanged); `peakAt(ms, "left"|"right")`. A **MediaPlayer**
  has a Recorder's stereo meters for what it plays: `levelLeft`,
  `levelRight` (0 to 1, -60 dBFS to 0), `holdLeft`, `holdRight`, `dbLeft`,
  `dbRight`, `clipLeft`, `clipRight`; a Visualizer's Style "Stereo Meter"
  draws them (for a MediaPlayer or a Recorder). `App.audio.analyze(wav, { minGap, margin }, fn)` (a
  Promise too) -> `{ ok, error, duration, noiseFloor, leadIn, runOut,
  gaps: [{ time, start, end, length, depth, score }] ... }` (ms and dBFS);
  `App.audio.info(path)` (WAV, MP3, FLAC: format, duration, bitrate, an
  MP3's mode and tags). `App.audio.levelReport(wav, { start, end, mains },
  fn)` -> peak, truePeak, rms, clipped, dc, noiseFloor ({ left, right }),
  correlation, lufs, lra, hum { freq, db, harmonics }, rumble, tone.
  `App.audio.encodeMp3(wav, mp3, { start, end, fadeIn, fadeOut, gain,
  balance, highpass: 20, notch: 60, limit, mode: "CBR"|"VBR"|"ABR", bitrate,
  quality }, progressFn, doneFn)` and `App.audio.render(wav, out.wav|.flac,
  options, fn)` (queued; `App.audio.cancel(path)`, `cancelAll()`) -> { ok,
  error, path, bytes, duration, peak, clipped, limited }.
  `App.writeTags(mp3, { title, artist, albumArtist, album, year, genre,
  track, trackTotal, disc, discTotal, label, comment, cover }, { version:
  "2.3", id3v1 }, fn)`; `App.downloadFile(url, path, { headers }, fn)`;
  `App.image.fit(src, out, { size: 500, maxBytes: 200000 }, fn)`;
  `App.removeFile(path)` (one file, home, the app's folder or a mounted
  stick only); `App.removeEmptyFolders(path)`.
  `Db.databaseFile`, `Db.open(path, { copy, remember })`,
  `Db.missingDatabaseFile`. In run_test `Test.makeSide("side.wav", options)`
  makes a record side (a WAV in `Test.folder`, the test's own real folder)
  and `Test.recordFrom(path, speed)` stands in for the device;
  `Test.unplugInput("Scarlett")` / `Test.plugInput("Scarlett")` pull the
  made-up device out and plug it back in.

- USB sticks and text files: `App.drives.list()` -> [{ id, name, device,
  label, uuid, fsType ("vfat" is FAT32), size, free, mounted, mountPath,
  readOnly, vendor, model, connection }]; `App.drives.watch(fn)` (`.stop()`);
  `mount(id)` -> { ok, error, mountPath }, `unmount(id)`, `eject(id)`,
  `format(id, { type: "vfat", label: "BMW MUSIC" })` (erases it: ask first),
  all Promises (a function last too) that never throw: { ok: false, error }.
  `App.drives.copyFiles([{ from, to }], { skipSame, keepTimes, checkRoom },
  progressFn)` copies in order to a mounted drive (TO.part, synced,
  renamed; p { index, count, file, bytes, totalBytes }) -> { ok, error,
  copied, skipped, bytes, cancelled, failed }; on FAT, 4 GB files and names
  with `" * : < > ? \ |` are refused up front; `App.drives.cancel()`.
  `App.writeTextFile(path, text, { encoding: "utf-8" | "utf-16" | "latin1",
  bom })` (a .part renamed: playlists, a manifest) and
  `App.readTextFile(path)` -> { ok, error, text }. In run_test
  `Test.fakeDrive({ label, uuid, fsType, size, mounted, speed })` makes a
  stick (its id; a folder in Test.folder), `Test.unplug(id)`,
  `Test.plug(id)`, and `Test.makeFile("a/01.mp3", bytes)` files to copy.
- Guitar Pro (.gp3 .gp4 .gp5 .gpx .gp) and MusicXML files:
  `App.tabs.readInfo(path, fn)` (and a Promise) -> { ok, error, path,
  format, title, subtitle, artist, album, words, music, tabber, copyright,
  tempo, timeSignature, bars, sections: [{ bar, letter, text }], tracks:
  [{ index, name, shortName, family ("Guitar", "Bass", "Drums", "Keys",
  "Vocals", "Strings", "Winds", "Other"), strings, tuning, tuningName
  ("E A D G B E"), tuningLabel ("Standard", "Drop D", "" if it has no
  name), capo, program, percussion }], instruments ("Guitar, Bass"),
  embeddedAudio, embeddedSyncPoints, size, modified }. A whole folder:
  `App.tabs.readInfoMany(App.listFiles(folder, App.tabs.patterns, true),
  function (p) { p.index, p.count, p.path, p.info }, function (r) { r.read,
  r.failed: [{ path, error }], r.cancelled })`; `App.tabs.cancel()` stops
  it. Nothing throws. An .xml that isn't music fails with format "".
  `App.tabs.isTabFile(path)`, `App.tabs.formats`.
- A **TabPlayer** element shows such a file as tab and notation, and
  plays it through a SoundFont. There is no backing track, print or export
  (MIDI, WAV, PDF) yet, so don't write code that calls them.
  `source` (or `load(path)`), then its event loaded (`info`, `trackList`,
  `sections`, `barCount`, `duration`) or failed (`error`); `tracks` = [0, 1]
  the tracks shown (by index; [0] at first); `viewMode` "Tab", "Score" or
  "Tab + Score"; `layout` "Page" or "Horizontal"; `zoom` 50 to 200
  (`zoomIn()`, `zoomOut()`, `zoomReset()`); `theme` "Light" or "Dark";
  `showChordDiagrams`, `showLyrics`. The cursor: `position` { bar, beat, ms,
  tick } (from 1), `tempo`, `seekBar(bar)`, `seekMs(ms)`, `nextBeat()`,
  `prevBeat()`, `nextLine()`, `prevLine()`, `toStart()`, `scrollToCursor()`;
  events positionChanged (about 20 times a second as it plays: keep its code
  small), barChanged, beatClicked. Playing: `play()`, `pause()`, `toggle()`,
  `stop()`, `isPlaying`; `speed` 25 to 200 (percent; the pitch stays, and
  `duration` and position.ms follow it); `transpose` -12 to 12,
  `transposeNotation`; `countIn`, `metronome`, `metronomeVolume`, `volume`;
  `scrollMode` "Smart", "Continuous" or "Off"; `autoSwitch`; events started,
  paused, stopped, finished, trackSwitched. The loop: `setLoop(start, end)`,
  `loopBar()` (the selection, or the cursor's bar), `extendLoop(n)`,
  `clearLoop()`, `loop` { start, end } or null, `looping` (settable),
  `loopCount`, event loopPassed. The mixer: `setTrackVolume(i, 0 to 100)`,
  `setTrackMute(i, on)`, `setTrackSolo(i, on)`, `resetMix()`, `mix` [{ index,
  volume, mute, solo }] (opening another file resets the loop and the mix).
  `soundFont` a .sf2 or .sf3 ("": the installed one), `soundFontName`,
  `soundFontError`, event soundFontLoaded; `playNote(midi, ms)`. It does Space,
  the arrows, Home, End, Backspace, Shift+Left/Right (the loop's end) and
  Ctrl+=/-/0 itself, and a double-click plays from there. In a test there's no
  sound and no time passes: `Test.tabsAdvance(form, "tabs1", ms)` plays on by
  ms. Bars dragged across:
  `selection` { start, end } or null (event selectionChanged),
  `selectBarRange(start, end)`, `clearSelection()`. In a test,
  `Test.click(form, "tabs1", 12)` clicks bar 12. A file is read without
  waiting: use it in loaded, not on the line after setting `source`.
- Tests to keep: `test_scripts` puts them in NAME.tests/ beside the project;
  `run_tests` runs them all (Run > Run Tests), each on a fresh copy of the
  database, no form open first, 60 s at most, nothing given to it.
- Other files in the project's folder: `project_files` lists, reads,
  writes and deletes them and makes folders (never the .w95proj or its
  database).
- Plans and specs: Markdown files in the project's folder (`PLAN.md`,
  `specs/library.md`). The user lists them in the Studio's Project
  window (Files), makes them with Project > New Plan / New Spec, and
  edits them in the Markdown Editor, which reads a file again when
  `project_files` writes it. Read the file before changing it (the user
  may have edited it), write it whole, and keep the Markdown plain:
  headings, lists, check lists (`- [ ]`, `- [x]` when a step is done),
  tables, code blocks. "About PLAN.md: ..." or "Write the plan in
  PLAN.md: ..." (what the Files list's menu starts a question with)
  names the file meant. Page `plans.md`. Pages `forms.md` (Recorder, Waveform, TabPlayer),
  `code.md`
  (App.audio, App.drives, App.tabs, text files), `testing.md` (fake drives).

Every function and property code can use, with its arguments:
`studio_reference` topic `code` (`element: "App.audio"` for one part), and
topic `elements` with `element` for one type's.
`studio_manual` page `code.md` has all of it, with examples. A message
box doesn't wait: what to do with the answer goes in its function.
