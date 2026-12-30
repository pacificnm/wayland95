.pragma library

// The code window's completion: what can be typed at the cursor, from what
// the code can reach (form, App, Db, the form's elements, the (General)
// code's functions and properties, the event's own variables) and what's
// before the cursor:
//
//   form.            the form's functions and properties
//   nameBox.         that element's (its type's) members
//   form.record.     the fields of the form's DataTable
//   Db.select("      the project's tables;  App.openForm("  its forms
//   form.setField("  the DataTable's fields; menu1.setEnabled("  its items
//   na               every name that starts so, and the keywords
//
// complete(before, project) -> { start, prefix, items: [{ name, kind, args, hint }] }
// `before` is the text up to the cursor (the event's code, after the
// (General) code if it's another event's); `project` is
// { elements: [{ name, type }], table, fields: { Table: [names] }, tables,
//   forms, general, registry, codeEvent }.
// (tests/studio/assist.js runs it through win95apprun --eval.)

var KEYWORDS = ["var", "let", "const", "function", "return", "if", "else", "for", "while", "do", "break",
                "continue", "switch", "case", "default", "new", "delete", "typeof", "instanceof", "in", "of",
                "try", "catch", "finally", "throw", "this", "true", "false", "null", "undefined"];

function fn(name, args, hint) { return { name: name, kind: "function", args: args, hint: hint }; }
function prop(name, hint) { return { name: name, kind: "property", hint: hint }; }

var FORM = [
    prop("record", "The record showing: field -> value. form.record.Name"),
    prop("errors", "What validation refused, by field: form.errors.Name"),
    prop("recordId", "The id of the record showing (null for a new one)."),
    prop("isNew", "True while the record is a new one, not saved yet."),
    prop("dirty", "True when the record was changed since it was loaded or saved."),
    prop("table", "The form's DataTable."),
    prop("title", "The text in the window's title bar."),
    prop("args", "What App.openForm(\"Name\", args) was given."),
    prop("width", "The form's width."), prop("height", "The form's height."),
    fn("save", "()", "Insert or update the record; false if validation refused it (form.errors says why)."),
    fn("newRecord", "()", "An empty record: the fields' defaults."),
    fn("reset", "()", "The form as it opened: a new record of the defaults, and the elements without a DataField as they were designed."),
    fn("loadRecord", "(id)", "Show the record with this id; false if there's none."),
    fn("deleteRecord", "()", "Delete the record that's showing."),
    fn("first", "()", "To the first record."), fn("previous", "()", "To the record before."),
    fn("next", "()", "To the next record."), fn("last", "()", "To the last record."),
    fn("setField", "(name, value)", "Change one field of the record: form.setField(\"Name\", \"Ada\")"),
    fn("fieldInfo", "(name)", "A field's description: { name, type, label, required, ... }"),
    fn("msgBox", "(text, title, icon, buttons, callback)",
       "A message box: form.msgBox(\"Sure?\", \"Delete\", \"question\", [\"Yes\", \"No\"], function (answer) { ... })"),
    fn("printReport", "(options, function (r) { })", "The Print window for a table's records, with no DataGrid: { title, table, where, orderBy, columns: [\"Payee:200\", \"Amount:90:money\"], groupBy, summary: { Amount: \"sum\" } }, or rows: [...] of your own."),
    fn("reportToPdf", "(path, options, function (r) { })", "The same into a PDF file: r { ok, error, pages }."),
    fn("fillFromText", "(text, function (r) { })", "Claude fills the record's fields from text (an e-mail, a signature): { ok, filled, error }; not saved."),
    fn("runAction", "(action, form)", "What a menu item's Action does: \"openForm\", \"save\", \"quit\"..."),
    fn("close", "()", "Close the form."),
];
var APP = [
    prop("shared", "The Shared Code's functions and properties (forms' code has them by name too)."),
    fn("openForm", "(name, args)", "Open a form: App.openForm(\"Orders\", { customer: 3 }). It gets args as form.args."),
    fn("showForm", "(name, args)", "Bring an open form to the front, or open it."),
    fn("form", "(name)", "An open form, or null."),
    fn("msgBox", "(text, title, icon, buttons, callback)", "A message box (icon: info, question, warning, error)."),
    fn("quit", "()", "End the program."),
    fn("showHelp", "(page)", "The app's help in the Markdown Reader (F1 does it too): App.showHelp() the first page, App.showHelp(\"paying-a-bill\") another. False if it has none."),
    fn("helpPages", "()", "The help's pages: [{ file, title }]."),
    fn("chooseFile", "(options, function (path) { })", "The Open box: App.chooseFile({ title: \"Open\", folder: \"~/Music\", filters: [\"Music (*.mp3 *.flac)\"] }, function (path) { }). \"\" if it was cancelled."),
    fn("chooseFiles", "(options, function (paths) { })", "The Open box, several files at once (Ctrl and Shift): a list, [] if it was cancelled."),
    fn("chooseFolder", "(options, function (path) { })", "Select Folder: App.chooseFolder({ folder: \"~/Music\" }, function (path) { })."),
    fn("chooseSaveFile", "(options, function (path) { })", "Save As (asks before replacing): options name, suffix (\"m3u\"), folder, filters."),
    fn("listFiles", "(folder, patterns, recursive)", "The files in a folder that match: App.listFiles(\"~/Music\", \"*.mp3 *.flac\", true), in order."),
    fn("listFolders", "(folder)", "The folders in a folder, in order (not hidden ones): [{ name, path }]."),
    fn("fileInfo", "(path)", "{ exists, isFile, isDir, path, name, baseName, suffix, folder, size, modified }"),
    fn("readTags", "(path, function (tags) { })", "A sound's own tags, without playing it: { ok, title, artist, album, albumArtist, genre, trackNumber, trackTotal, discNumber, discTotal, year, label, comment, duration, coverArt, error } (an MP3's ID3v2 frames exactly as written)"),
    fn("writeTags", "(mp3, tags, options, function (r) { })", "An MP3's tags, without waiting (and a Promise): tags { title, artist, albumArtist, album, year, genre, track, trackTotal, disc, discTotal (left out with one disc), label, comment, cover (a JPEG or PNG file) }; options version \"2.3\" (or \"2.4\"), encoding \"UTF-16\", id3v1 (false), replace (true: only these frames). Written to a copy renamed over the file. r { ok, error, path }"),
    fn("downloadFile", "(url, path, options, function (r) { })", "A web address saved to a file, without waiting (and a Promise): options headers, timeout (ms), retries; to PATH.part, renamed when it's all there; redirects followed, a 429 waited out. r { ok, error, status, path, bytes, contentType }"),
    fn("removeFile", "(path)", "Delete one file the app made: { ok, error }. Never a folder, and only in your home folder, the app's data folder or on a mounted USB stick (in a test, only in Test.folder)."),
    fn("removeEmptyFolders", "(path)", "The folders under path with nothing left in them removed, deepest first (path stays): { ok, error, removed }. Where removeFile may delete."),
    fn("writeTextFile", "(path, text, { encoding, bom })", "A small text file (a playlist), written to PATH.part and renamed, its folders made: { ok, error, path, bytes }. encoding \"utf-8\" (or \"utf-16\", \"latin1\": ? for what it can't hold); bom (false). Where removeFile may delete."),
    fn("readTextFile", "(path, { encoding })", "A text file read: { ok, error, path, text }. A BOM says its encoding; else UTF-8, or Latin-1 if it isn't UTF-8. 16 MB at most."),
    fn("secret", "(name)", "A secret's value: the keyring's (Project > Secrets), \"\" if it isn't set. ${secret:name} in an API's sign-in."),
    fn("setSecret", "(name, value, function (ok, error) { })", "Keep a value in the keyring, for this program."),
    fn("forgetSecret", "(name)", "Take a secret out of the keyring."),
    prop("http", "Requests of any web address, without waiting: App.http.get(url, options).then(function (r) { })"),
    prop("clipboard", "The clipboard's text (and set it): App.clipboard = text"),
    prop("calendar", "The desktop's Calendar: App.calendar.add({ key, title, start: \"2027-01-01\", reminder, repeat }) -> { ok, id, error }"),
    prop("startAtLogin", "Whether the program starts as the person signs in (and set it): App.startAtLogin = true"),
    prop("atLogin", "True when it was started as the person signed in: stay in the tray, say."),
    prop("updateUrl", "Where its newer versions are said (Make Installer's Updates from)."),
    fn("checkForUpdate", "(function (r) { })", "Whether there's a newer version: { ok, newer, version, current, url, notes, error }"),
    prop("ws", "WebSockets: var ws = App.ws.connect(url, { onOpen, onMessage: function (m) { m.data }, onClose }); ws.send({ ... })"),
    prop("ai", "Ask Claude from code, no chat needed: App.ai.ask(prompt, { schema: { name: \"string\" } }).then(function (r) { r.data })"),
    fn("notify", "(title, text, options, function (action) { })", "A notification in the corner: options actions ([\"Open\"]), icon, urgent, seconds. The function gets the button's text, \"\" for the notification, null if closed."),
    prop("audio", "Sound files: App.audio.analyze(\"~/Music/side-a.wav\", function (r) { r.gaps, r.noiseFloor, r.envelope })"),
    prop("image", "Pictures: App.image.fit(src, out, { size: 500, maxBytes: 200000 }, function (r) { }): a cover for a car stereo"),
    prop("drives", "USB sticks and memory cards: App.drives.list(), watch(fn), mount(id), unmount(id), eject(id), format(id, { type, label }), copyFiles(jobs, options, progress)"),
    prop("cd", "Music CDs: App.cd.drives(), watch(fn), read(id), rip(id, track, path, { careful }, progress), cancel(), eject(id)"),
    prop("tabs", "Guitar Pro and MusicXML files: App.tabs.readInfo(path, fn), readInfoMany(paths, progressFn, doneFn), cancel(), isTabFile(path), formats, patterns"),
    prop("system", "What the computer has, for a System Check: App.system.info({ libraries: [\"mp3lame\"], paths: [\"~/Music\"] }, function (info) { })"),
    prop("tray", "An icon in the taskbar's tray: App.tray.show({ icon, toolTip, menu: [\"Open\", \"-\", \"Quit\"] }, function (what) { }); App.tray.hide()"),
    fn("onUrl", "(function (url) { })", "The program's own addresses (Project > Properties > Address: myapp://...) as they're opened, the one it started with too."),
    prop("url", "The address of its own it was started with (\"\" if none)."),
    prop("hasHelp", "True if it has help pages (the Project window's Help)."),
    prop("testing", "True in a test run (run_test): message and file boxes are answered by the test."),
    prop("name", "The program's name."), prop("title", "The program's title."),
    prop("version", "The program's version."), prop("formNames", "Every form's name."),
];
var HTTP = [
    fn("get", "(url, options, function (r) { })", "GET, without waiting: App.http.get(url, { query: { page: 2 }, headers: { ... } }).then(function (r) { }) -> { ok, status, data, text, headers, error }"),
    fn("post", "(url, body, options, function (r) { })", "POST: an object body goes as JSON, a string as text; options.form as a web form."),
    fn("put", "(url, body, options, function (r) { })", "PUT."), fn("patch", "(url, body, options, function (r) { })", "PATCH."),
    fn("delete", "(url, options, function (r) { })", "DELETE."), fn("head", "(url, options, function (r) { })", "HEAD."),
    fn("request", "({ method, url, headers, query, body, form, timeout, retries }, function (r) { })", "Any method."),
    fn("events", "(url, { headers, onOpen, onError }, function (e) { })", "Server-sent events, as they come: e { event, data, text, id }; .on(\"kind\", fn), .close(). Connects again by itself."),
];
var WS = [
    fn("connect", "(url, { headers, protocols, reconnect, onOpen, onMessage, onClose, onError })", "A WebSocket: onMessage(m) m { data, text, binary }; .send(text or an object, as JSON), .close(), .open. Connects again by itself after a drop."),
];
var CALENDAR = [
    fn("add", "({ key, title, start, end, allDay, notes, reminder, repeat, color })", "An event on the desktop's Calendar: { ok, id, error }. The same key again changes that event."),
    fn("update", "(key, { title, start, color, reminder... })", "Change one of the program's events, by its key (or id): { ok, error }"),
    fn("remove", "(key)", "Take one of the program's events off the Calendar."),
    fn("get", "(key)", "One of the program's events, {} if there's none."),
    fn("list", "(from, to, { all })", "The program's events on those days, one for each day they're on (all: everyone's)."),
    fn("removeAll", "()", "Every event the program added: how many."),
];
var TRAY = [
    fn("show", "(options, function (what) { })", "Show the tray icon: options icon, toolTip, menu ([\"Open\", \"-\", \"Quit\"]), keepRunning (true). what: \"click\", \"middle\" or a menu item's text."),
    fn("hide", "()", "Take the tray icon away."),
    prop("visible", "Whether the tray icon is shown."),
];
var SYSTEM = [
    fn("info", "({ libraries, paths }, function (info) { })", "What the computer has: info.qt, libraries (mp3lame, tag, avcodec: { found, version, file }), multimedia { backend, decodes, mp3Encoder }, sound { running, server, pulse, inputs, outputs, defaultInput, defaultOutput }, drives { available, removable }, paths (each { exists, writable, free, total, fsType })."),
    fn("sound", "()", "info.sound, now (PipeWire's list once it has answered; read it again before recording, the device may have been pulled out): { running, server, pulse, inputs, outputs, defaultInput, defaultOutput }."),
    fn("watch", "(function (sound) { })", "Called with info.sound whenever a recording or playback device is plugged in or pulled out, or the default changes: refill a device list. .stop() on what it returns."),
    fn("setInputVolume", "(id, volume, muted)", "A recording device's volume (0 to 1) and mute, by its id from info.sound.inputs."),
    fn("makeFolder", "(path)", "Make a folder and the ones it's in (~ for home): true if it's there afterwards."),
];
var AUDIO = [
    fn("analyze", "(path, { minGap, margin }, function (r) { })", "A recorded side's gaps, without waiting (and a Promise): r { ok, error, duration, peak, windowMs, envelope (dBFS each 50 ms), noiseFloor, threshold, leadIn, runOut, gaps: [{ time, start, end, length, depth, score }] }. minGap: ms (800); margin: dB over the floor (6)."),
    fn("info", "(path)", "A WAV's, MP3's or FLAC's { ok, format (\"WAV\", \"MP3\", \"FLAC\"), sampleRate, channels, bits, frames, duration (ms), bitrate (kbps, the average for VBR), mode (an MP3's \"CBR\", \"VBR\" or \"ABR\"), tags: { id3v2 (\"2.3\", \"2.4\" or \"\"), id3v1 }, error }."),
    fn("levelReport", "(path, { start, end, mains }, function (r) { })", "A WAV measured, without waiting (and a Promise): r { ok, error, peak, truePeak, rms, clipped, dc, noiseFloor (each { left, right }), correlation, lufs, lra, hum: { freq, db, harmonics }, rumble, rumbleLevel, tone: { bass, mid, treble } }. start, end: ms; mains 50 or 60 (0: whichever is stronger)."),
    fn("encodeMp3", "(wav, mp3, options, function (fraction) { }, function (r) { })", "A stretch of a WAV processed into an MP3, queued (and a Promise): options start, end (ms), fadeIn, fadeOut (15 ms), gain, balance (dB), highpass (20: the rumble filter), notch (50 or 60: the hum filter), limit (true), mode \"CBR\" | \"VBR\" | \"ABR\", bitrate (320; VBR: the V level 0 to 9), quality (2). r { ok, error, path, bytes, duration, bitrate, mode, peak, clipped, limited }"),
    fn("render", "(wav, out, options, function (r) { })", "The same processing into a WAV (bits 16 or 24) or a FLAC (out ending .flac), queued (and a Promise): r { ok, error, path, bytes, duration, peak, clipped, limited }"),
    fn("cancel", "(path)", "Stop the encode or render writing this file: its answer says error \"cancelled\", and no file is left. True if there was one."),
    fn("cancelAll", "()", "Stop every encode and render: how many."),
    fn("pending", "()", "How many encodes and renders are waiting or going."),
];
var IMAGE = [
    fn("fit", "(src, out, { size, format, quality, maxBytes }, function (r) { })", "A picture made to fit, without waiting (and a Promise): inside size x size (500; never bigger), a JPEG (format \"jpg\", or \"png\") at quality (90), lowered until it's under maxBytes (200000). Reads JPEG, PNG, GIF, BMP. r { ok, error, path, width, height, bytes, quality }"),
];
var TABS = [
    prop("formats", "What it reads, by the end of the name: [\"gp3\", \"gp4\", \"gp5\", \"gpx\", \"gp\", \"musicxml\", \"xml\", \"mxl\"]"),
    prop("patterns", "The same as \"*.gp *.gpx *.gp5 ...\", for App.listFiles(folder, App.tabs.patterns, true) and App.chooseFiles"),
    fn("isTabFile", "(path)", "True if the end of its name is one of App.tabs.formats."),
    fn("readInfo", "(path, function (r) { })", "What's in a tab file, read without waiting (and a Promise): r { ok, error, path, format (\"GP3\" \"GP4\" \"GP5\" \"GPX\" \"GP7\" \"GP8\" \"MusicXML\"), title, subtitle, artist, album, words, music, tabber, copyright, tempo, timeSignature (\"4/4\", the first bar's), bars, sections: [{ bar (from 1), letter, text }], tracks: [{ index, name, shortName, family (\"Guitar\" \"Bass\" \"Drums\" \"Keys\" \"Vocals\" \"Strings\" \"Winds\" \"Other\"), strings, tuning (MIDI notes, lowest string first), tuningName (\"E A D G B E\"), tuningLabel (\"Standard\", \"Drop D\"; \"\" for one without a name), capo, program, percussion }], instruments (\"Guitar, Bass, Drums\"), embeddedAudio, embeddedSyncPoints, size, modified }. Only ok, error, path, format, size and modified when ok is false."),
    fn("readInfoMany", "(paths, function (p) { }, function (r) { })", "readInfo of many files, in turn (and a Promise): p { index, count, path, info } as each is read, info being readInfo's r; r { ok, read, failed: [{ path, error }], cancelled } at the end. A file it can't read is in failed and the rest go on; ok is false only when it was cancelled."),
    fn("cancel", "()", "Stop readInfoMany after the current file. True if there was one going on."),
];
var DRIVES = [
    fn("list", "()", "The removable drives, at once: [{ id, name, device, label, uuid, fsType (\"vfat\", \"exfat\", \"ntfs\", \"ext4\"; \"\" unformatted), size, free (null unmounted), mounted, mountPath, readOnly, vendor, model, connection (\"usb\", \"sd\") }]"),
    fn("watch", "(function (drives) { })", "Called with the new list whenever one is plugged in, pulled out, mounted or unmounted. .stop() on what it returns."),
    fn("mount", "(id, function (r) { })", "Mount it as the person, where the desktop does (/media/YOU/LABEL), and a Promise: r { ok, error, mountPath }"),
    fn("unmount", "(id, function (r) { })", "What was written synced, then unmounted (and a Promise): r { ok, error } (\"busy: ...\" while a file's open on it)."),
    fn("eject", "(id, function (r) { })", "Unmounted and switched off, safe to pull out; it leaves the list (and a Promise): r { ok, error }"),
    fn("format", "(id, { type, label }, function (r) { })", "Erase it and make one filesystem, unmounted first (and a Promise): type \"vfat\" (FAT32, the default), \"exfat\", \"ntfs\", \"ext4\"; a FAT label 11 capitals at most. r { ok, error }. Ask the person first."),
    fn("copyFiles", "(jobs, { skipSame, keepTimes, checkRoom }, function (p) { })", "Copy [{ from, to }] to a mounted drive, in order, each to TO.part, synced and renamed (and a Promise). p { index, count, file, bytes, totalBytes }. r { ok, error, copied, skipped, bytes, cancelled, failed: [{ to, error }] }. On FAT, 4 GB files and names with \" * : < > ? \\ | refused before anything's copied."),
    fn("cancel", "()", "Stop the copy going on: the file being written is removed, the ones done stay. True if there was one."),
];
var CD = [
    fn("drives", "()", "The CD drives, at once: [{ id (\"sr0\"), device, vendor, model, state (\"empty\", \"open\", \"loading\", \"audio\", \"data\", \"mixed\": music and data), problem (\"\", or why it can't be used) }]"),
    fn("watch", "(function (drives) { })", "Called with the new list when a drive or a CD comes or goes. .stop() on what it returns."),
    fn("read", "(id, function (r) { })", "What's on the CD (and a Promise): r { ok, error, discId (MusicBrainz's), toc (\"1 12 <lead-out> <offset>...\", to look it up by), mcn (its barcode or \"\"), cdText ({ title, artist, tracks: [{ title, artist }] } or null), tracks: [{ number, audio, start, sectors, duration (ms) }] }"),
    fn("rip", "(id, track, path, { careful }, function (p) { }, function (r) { })", "One track into a 44.1 kHz 16-bit stereo WAV: path.part, renamed when it's whole (and a Promise). careful (true): read twice and compared, with retries; false: once. p { fraction, speed (times as fast as it plays), rereads }. r { ok, error, cancelled, path, bytes, duration, crc, badSectors, rereads }"),
    fn("cancel", "()", "Stop the rip going on; nothing of that track is left. True if there was one."),
    fn("eject", "(id, function (r) { })", "Open the drive (and a Promise): r { ok, error }"),
];
var AI = [
    fn("ask", "(prompt, options, function (r) { })", "A question for Claude, without waiting: options system, model, maxTokens, temperature, schema (the answer's shape: { name: \"string\", price: \"number\", tags: [\"string\"] } or a JSON schema) -> { ok, text, data, error, stopReason, usage }"),
    fn("stream", "(prompt, options, function (piece, soFar) { })", "ask, its text coming as it's written; then the whole answer: .then(function (r) { })"),
    fn("check", "(value, schema)", "Whether a value fits a schema: { ok, errors }"),
];
var DB = [
    prop("databaseFile", "The SQLite file in use (\"\" for a server's database)."),
    prop("defaultDatabaseFile", "The file the app opens when none has been chosen."),
    prop("missingDatabaseFile", "The chosen file that wasn't there when the program started (\"\" if it was): say \"Can't find the database\" and choose again."),
    fn("open", "(path, { create, copy, remember })", "Another SQLite file instead (Settings > Database file): { ok, error, path }. Its tables are made; create (true): a new file if there's none; copy (false): the one in use copied there first, never over a file; remember (true): opened again when the program next starts."),
    fn("forgetDatabaseFile", "(now)", "Back to the default file the next time it starts (now: at once)."),
    fn("select", "(table, options)", "Records: Db.select(\"Contacts\", { where: { Age: { op: \">=\", value: 18 } }, orderBy: \"Name\", limit: 10 })"),
    fn("get", "(table, id)", "One record by its id ({} if there's none)."),
    fn("count", "(table, where)", "How many records (that match `where`)."),
    fn("insert", "(table, record)", "Validate, then add: { ok, id, errors, messages }"),
    fn("update", "(table, id, record)", "Validate, then change those fields: { ok, errors, messages }"),
    fn("remove", "(table, id)", "Delete a record: { ok, error }"),
    fn("validate", "(table, record)", "Check a record against the table's rules without writing it: { ok, errors }"),
    fn("defaults", "(table)", "A new record of the fields' defaults."),
    fn("lookupChoices", "(table)", "[{ id, label }] for a Lookup's list."),
    fn("lookupLabel", "(table, id)", "What a Lookup shows for this id."),
    fn("tableInfo", "(table)", "The table's description: { name, fields: [...] }"),
    fn("fieldInfo", "(table, field)", "A field's description."),
    prop("tables", "The tables: [{ name, fields }]"), prop("lastError", "What went wrong last."),
    fn("callApi", "(api, method, path, body)", "A request of one of the project's APIs, signed in: Db.callApi(\"shop\", \"GET\", \"/me\") -> { ok, status, data, error }"),
    fn("callApiAsync", "(api, method, path, body, query, function (r) { })", "callApi without waiting: the answer comes to the function, and the Promise it gives back (.then)."),
    fn("offlineState", "(table)", "An API table that works offline: { offline (showing its copy), since, queued (changes waiting) }"),
    fn("queued", "()", "The changes made offline, waiting to be sent: [{ table, method, path, body, at }]"),
    fn("sendQueued", "()", "Send the changes made offline now (Db.queueSent.connect(function (r) { r.sent, r.waiting, r.refused }))."),
    fn("selectAsync", "(table, { where, search, orderBy, limit }, function (r) { })", "select without waiting: { ok, rows, more, error } to the function and the Promise it gives back."),
    fn("graphql", "(api, query, variables)", "A GraphQL API's query or mutation: { ok, data, errors, error }."),
    fn("hasMore", "(table)", "An API table's last select() had a limit, and there are more after."),
    fn("signIn", "(api)", "Sign in to an API now (OAuth: the browser, for the user's own)."),
    fn("signOut", "(api)", "Forget an API's sign-in (the next request signs in again)."),
];
var DATES = [
    fn("display", "(value, mode, dateFormat, timeFormat, zone)", "A kept date or time as it shows: AppDates.display(\"2030-01-01\", \"Date\", \"dd/MM/yyyy\", \"\")"),
    fn("read", "(text, mode, dateFormat, timeFormat, zone)", "Typed text as it's kept (\"\" if it can't be read)."),
    fn("stored", "(value, mode)", "Anything that's a date (\"today+7\", a Date) as it's kept: mode \"Date\", \"Time\" or \"Date and Time\"."),
    fn("toZone", "(value, mode, zone)", "A kept date and time as the time in a zone (\"Europe/London\")."),
    fn("fromZone", "(value, mode, zone)", "A zone's time as this computer's."),
    fn("timeZones", "()", "Every zone's name."),
];
var CONSOLE = [fn("log", "(value, ...)", "Print to the Output window."), fn("warn", "(value, ...)", "Print a warning.")];
var MATH = [
    fn("round", "(x)", "To the nearest whole number."), fn("floor", "(x)", "Down to a whole number."),
    fn("ceil", "(x)", "Up to a whole number."), fn("abs", "(x)", "Without its sign."),
    fn("min", "(a, b, ...)", "The smallest."), fn("max", "(a, b, ...)", "The largest."),
    fn("random", "()", "A number from 0 up to 1."), fn("sqrt", "(x)", "Square root."),
    fn("pow", "(x, y)", "x to the power y."), prop("PI", "3.14159..."),
];
var JSON_ = [fn("stringify", "(value)", "As JSON text."), fn("parse", "(text)", "JSON text into a value.")];
var STRING = [
    prop("length", "How many characters."),
    fn("toUpperCase", "()", "In capitals."), fn("toLowerCase", "()", "In small letters."),
    fn("trim", "()", "Without spaces at the ends."), fn("indexOf", "(text)", "Where it is (-1: not there)."),
    fn("includes", "(text)", "Whether it's in there."), fn("startsWith", "(text)", "Whether it starts so."),
    fn("endsWith", "(text)", "Whether it ends so."), fn("substring", "(start, end)", "A piece of it."),
    fn("replace", "(find, with)", "With the first `find` replaced."), fn("split", "(separator)", "Into a list."),
    fn("padStart", "(length, with)", "Made longer at the start."),
];
var ARRAY = [
    prop("length", "How many items."),
    fn("push", "(item)", "Add to the end."), fn("pop", "()", "Take the last one off."),
    fn("indexOf", "(item)", "Where it is (-1: not there)."), fn("includes", "(item)", "Whether it's in there."),
    fn("join", "(separator)", "As text."), fn("map", "(function (item) { })", "Each item turned into something."),
    fn("filter", "(function (item) { })", "The items the function says yes to."),
    fn("forEach", "(function (item) { })", "Do something with each item."),
    fn("find", "(function (item) { })", "The first item the function says yes to."),
    fn("sort", "(function (a, b) { })", "In order."), fn("slice", "(start, end)", "A piece of it."),
];
var GLOBALS = [
    { name: "form", kind: "object", hint: "This form: its record, save(), msgBox()..." },
    { name: "App", kind: "object", hint: "The program: openForm(), msgBox(), chooseFile(), listFiles(), quit()..." },
    { name: "Db", kind: "object", hint: "The database: select(), get(), insert(), update()..." },
    { name: "console", kind: "object", hint: "console.log() prints to the Output window." },
    { name: "AppDates", kind: "object", hint: "Dates and times: AppDates.display(), read(), toZone()..." },
    { name: "Math", kind: "object", hint: "Math.round(), Math.max()..." },
    { name: "JSON", kind: "object", hint: "JSON.stringify(), JSON.parse()" },
    { name: "Date", kind: "object", hint: "new Date(): now." },
    fn("parseInt", "(text)", "A whole number from text."), fn("parseFloat", "(text)", "A number from text."),
    fn("String", "(value)", "As text."), fn("Number", "(value)", "As a number."),
    fn("isNaN", "(value)", "Whether it isn't a number."),
];

// what every element has, then each type's own (its properties come from
// elements.json too)
var ELEMENT = [
    prop("visible", "Whether it's shown."), prop("enabled", "Whether it can be used."),
    prop("toolTip", "What it says when the pointer rests on it."),
    prop("x", "From the form's left edge."), prop("y", "From the form's top edge."),
    prop("width", "Its width."), prop("height", "Its height."),
    prop("error", "What validation refused for its DataField (\"\" if nothing)."),
    fn("forceActiveFocus", "()", "Give it the keyboard."),
];
var TYPES = {
    Label: [prop("shown", "What it shows (its DataField's value, or its Caption).")],
    TextBox: [fn("selectAll", "()", "Select everything in it.")],
    CheckBox: [fn("toggle", "()", "Tick or clear it, as a click does.")],
    OptionButton: [fn("choose", "()", "Choose it, as a click does.")],
    ComboBox: [prop("text", "The item chosen, as it shows."), prop("value", "The value chosen (a Lookup's: the record's id)."),
               fn("choose", "(index)", "Choose the item at index (from 0)."), fn("openList", "()", "Drop the list down.")],
    NumberBox: [prop("value", "The number in it."), prop("blank", "True when it's empty (one with a DataField can be)."),
                prop("min", "The least it can be."), prop("max", "The most it can be."), prop("step", "How far an arrow moves it."),
                prop("text", "The number as it shows: \"12,500\" (to read)."), fn("selectAll", "()", "Select what's in it.")],
    StatusBar: [prop("text", "What the first panel says."), fn("setText", "(panel, text)", "What a panel says (0 is the first): statusBar1.setText(1, \"12 songs\")."),
                fn("textOf", "(panel)", "What a panel says now."), prop("panel", "The panel clicked last (in clicked)."),
                prop("panels", "The panels the form opens with (\"0 songs:120\")."), prop("count", "How many panels it has.")],
    TreeView: [prop("nodes", "What's in it, from code: [{ text: \"Queen\", icon: \"people\", children: [{ text: \"Jazz\" }] }]. A node can hold anything else you give it."),
               prop("selected", "The chosen node, with all it was given (null: none)."), prop("text", "The chosen node's text."),
               prop("path", "The texts down to the chosen node: [\"Queen\", \"Jazz\"]."), prop("record", "The chosen node's record, with a DataTable (null: a group)."),
               fn("select", "(what)", "Choose a node, by its path ([\"Queen\", \"Jazz\"]), its text or itself; null for none. False if there isn't one."),
               fn("expand", "(what)", "Open a node."), fn("collapse", "(what)", "Close a node."), fn("expandAll", "()", "Open them all."), fn("collapseAll", "()", "Close them all."),
               fn("setChildren", "(node, nodes)", "Give a node what's in it (a lazy one, in opening)."), prop("openedNode", "The node that's opening (in opening)."),
               fn("find", "(fn)", "The first node the function you give says yes to: { node, key }, or null."),
               fn("refresh", "()", "Show changes made inside nodes; read the DataTable again.")],
    ListBox: [prop("text", "The item chosen, as it shows."), prop("value", "The value chosen."),
              fn("choose", "(index)", "Choose the item at index (from 0).")],
    DataGrid: [prop("rows", "The records it lists (with RowsPerPage: the page's)."), prop("currentIndex", "The row chosen (-1 none)."),
               prop("currentRow", "The record chosen (null if none)."), prop("currentId", "Its id."),
               fn("refresh", "()", "Read the records again."), fn("select", "(index, activate)", "Choose a row."),
               fn("indexOfId", "(id)", "The row of a record."),
               fn("print", "(options, function (r) { })", "The Print window for its rows: { title, subtitle, groupBy: \"Kind\", columns, labels, paper, landscape }."),
               fn("printToPdf", "(path, options, function (r) { })", "Its rows into a PDF: r { ok, error, pages }."),
               prop("hasMore", "An API's table read a page at a time: there are more after the rows it shows."),
               fn("loadMore", "()", "The next page of an API's table (what More... at its end does)."),
               prop("search", "Only records with this text in a text field."),
               prop("orderBy", "The field the rows are sorted by (\"\": the order they were made in)."),
               prop("descending", "Sorted the other way: Z to A, largest first."),
               fn("sortBy", "(field, descending)", "Sort by a field, as a click on its heading does (sorted runs)."),
               prop("sortable", "A click on a heading sorts by it (AllowSort)."),
               prop("where", "Only the records that match, asked of the database: { Kind: \"Friend\", Age: { op: \">=\", value: 18 } } (Db.select's where)."),
               prop("showFilters", "A filter box under each heading (ShowFilters)."),
               prop("filters", "The filter boxes' text, by field: { Name: \"smith\", Age: \">= 18\" }."),
               fn("setFilter", "(field, text)", "A column's filter: \"smith\" (shows it), \"= x\", \"<> x\", \"< x\", \"<= x\", \"> x\", \">= x\", \"=\" (empty), \"<>\" (not empty); \"\" none."),
               fn("filterText", "(field)", "A column's filter, as text (\"\" none)."),
               fn("clearFilters", "()", "No filters in the boxes."),
               prop("rowFilter", "A function of the record: only the rows it says true for are shown (null: all)."),
               fn("refilter", "()", "The filters again, on the rows read (after what rowFilter reads changes)."),
               prop("allRows", "The records read, before the filter boxes and rowFilter (rows: those shown; matching: those that get through, on every page)."),
               prop("resizeColumns", "A heading's right edge can be dragged to resize its column (ResizeColumns)."),
               fn("columnWidth", "(field)", "A column's width now, in pixels."),
               fn("setColumnWidth", "(field, pixels)", "Make a column so wide (columnResized runs)."),
               fn("fitColumn", "(field)", "A column as wide as its heading and the widest of what it shows (what a double-click on the edge does)."),
               fn("resetColumnWidths", "()", "The widths back as Columns gives them."),
               prop("userWidths", "The widths dragged or set, by field: { Title: 180 }. Set it to put saved widths back."),
               prop("resizedColumn", "In columnResized: the column's field."),
               prop("rowsPerPage", "So many rows to a page, with a bar at the foot to page through them (0: all on one page)."),
               prop("page", "The page shown, from 1 (set it to go to another)."),
               prop("pageCount", "How many pages there are."),
               fn("goToPage", "(n)", "Show page n (from 1)."),
               fn("nextPage", "()", "The next page."), fn("previousPage", "()", "The page before."),
               fn("firstPage", "()", "The first page."), fn("lastPage", "()", "The last page."),
               prop("matching", "The records that get through the filters, on every page (rows: the page's)."),
               prop("multiSelect", "Ctrl+click, Shift+click, Shift+arrows and Ctrl+A choose several rows (MultiSelect)."),
               prop("selectedIds", "The ids of the rows chosen (on any page)."),
               prop("selectedRows", "The records chosen, in the grid's order."),
               prop("selectionCount", "How many rows are chosen."),
               fn("isSelected", "(id)", "Whether a record's row is chosen."),
               fn("selectIds", "(ids)", "Choose these records' rows (only the first without MultiSelect)."),
               fn("setSelected", "(id, on)", "Choose a record's row, or let it go."),
               fn("selectAll", "()", "Choose all the rows that match (MultiSelect)."),
               fn("clearSelection", "()", "No rows chosen."),
               fn("clickRow", "(index, keys)", "A click on a row of the page, with keys held: \"ctrl\", \"shift\" or \"ctrl shift\"."),
               prop("menuItems", "The right-click menu: [\"&Edit\", \"&View\", \"-\", \"&Delete\"] (\"-\" a line), or { text, name, enabled }."),
               prop("menuItem", "In menuItemClicked: the item chosen (its name, else its text without &: \"Delete\")."),
               fn("setMenuEnabled", "(item, on)", "Turn a menu item off or on (in menuOpening, by what's chosen)."),
               fn("openMenu", "(x, y)", "Open the right-click menu there, in the grid."),
               fn("chooseMenuItem", "(item)", "Run an item, as choosing it from the menu does."),
               prop("formats", "Each column's format, by field: { Balance: \"money\", Rate: \"percent\", Day: \"number\" } (money, money0, number, number2, percent, percent1, text; icon: an icon's name, image: a picture's path or address; and red, bold). Columns can say it too: \"Balance:96:money\"."),
               prop("negativeColor", "The colour of negative numbers in every number column (\"#c00000\"; \"\": the text's)."),
               prop("currencySymbol", "money's symbol (\"$\")."),
               prop("rowStyle", "A function of the record: { foreColor, backColor, fontBold, fontItalic } for its row (null: none)."),
               prop("cellStyle", "A function (field, value, record): { foreColor, backColor, fontBold, fontItalic, icon } for a cell; over rowStyle (icon: one of Wayland 95's icons before the text)."),
               fn("cellText", "(value, column)", "A value as a column shows it, by its format: grid.cellText(-12.5, grid.shownFields[1])."),
               prop("summary", "A row pinned under the rows that totals columns: { Balance: \"sum\", Name: \"count\" } (sum, count, average, min, max), of every row that gets through the filters."),
               prop("summaryValues", "The summary's values, by field: { Balance: 7772.48 }."),
               fn("summaryValue", "(field)", "A column's total (null: none)."),
               prop("summaryLabel", "What the summary row says in its first column when that column has no total (\"Total\")."),
               prop("summaryBold", "The summary row in bold (true)."),
               prop("computed", "Calculated columns: { Balance: function (row) { return ...; } }, shown as \"=Balance\" in Columns; they can be sorted, filtered and totalled."),
               prop("refreshOn", "Other tables whose changes read the rows again: [\"Transactions\"] (a calculated column's sources)."),
               prop("rowHeight", "The rows' height in pixels (RowHeight; 0: a line of text's): taller for pictures and big icons."),
               fn("pictureUrl", "(value)", "A picture cell's value as an address: a path (\"~/a.jpg\"), a web address, a data: URL or plain base64.")],
    DateTimePicker: [prop("value", "The date or time as it's kept: \"2030-01-01\", \"14:30:00\", \"2030-01-01T14:30:00\" (\"\": none). Can be set to \"today+7\"."),
                     prop("text", "What it shows, in its DateFormat and TimeFormat."),
                     prop("date", "The value as a JavaScript Date (null for none)."),
                     fn("clear", "()", "No date or time."), fn("setToday", "()", "Today, or now."),
                     fn("step", "(n, minutes)", "On n days (or n MinuteSteps with minutes true; a time: always)."),
                     fn("openCalendar", "()", "Drop the calendar down.")],
    MediaPlayer: [fn("play", "()", "Start playing (or go on after a pause)."), fn("pause", "()", "Pause."),
                  fn("stop", "()", "Stop, back to the start."), fn("toggle", "()", "Play or pause."),
                  fn("seek", "(ms)", "Go to a place, in milliseconds: player1.seek(60000) is a minute in."),
                  prop("source", "What it plays: a file (\"/home/me/song.mp3\") or a web address."),
                  prop("isPlaying", "True while it plays."), prop("isPaused", "True while it's paused."),
                  prop("position", "Where it is, in milliseconds."), prop("duration", "How long it is, in milliseconds."),
                  prop("volume", "How loud, 0 to 100."), prop("muted", "No sound."), prop("loop", "Start again at the end."),
                  prop("hasVideo", "True for a video."), prop("hasAudio", "True if it has sound."),
                  prop("title", "Its title (or its file's name)."), prop("errorString", "What went wrong (\"\" if nothing)."),
                  fn("clock", "(ms)", "Milliseconds as a time: \"3:05\"."),
                  prop("artist", "The file's artist (its tags; \"\" if it hasn't one)."), prop("album", "The file's album."),
                  prop("albumArtist", "The album's artist."), prop("genre", "The file's genre."),
                  prop("trackNumber", "Its number on the album (0: none)."), prop("year", "Its year (0: none)."),
                  prop("levels", "What the sound's doing: each band, low to high, 0 to 1 (a Visualizer draws them)."),
                  prop("peaks", "Where each band last reached, falling slowly."), prop("level", "How loud it is now, 0 to 1."),
                  prop("waveform", "The wave now: 64 points, -1 to 1."),
                  prop("levelLeft", "The left meter now, 0 to 1 (-60 dBFS to 0), as a Recorder's."), prop("levelRight", "The right meter now, 0 to 1."),
                  prop("holdLeft", "The left meter's peak line (held 1.5 s, then falling)."), prop("holdRight", "The right meter's peak line."),
                  prop("dbLeft", "The left channel's peak now, dBFS (-140: nothing)."), prop("dbRight", "The right channel's peak now, dBFS."),
                  prop("clipLeft", "A sample at full scale on the left in the last 2 s."), prop("clipRight", "One on the right in the last 2 s."),
                  prop("coverArt", "The file's own picture, as a file:// URL (\"\" if it hasn't one): coverImage.picture = player1.coverArt"),
                  prop("mediaKeys", "Whether the media keys and the sound menu control it."),
                  prop("equalizer", "Whether its sound goes through the equalizer."),
                  prop("eqGains", "The equalizer's ten bands in dB (-12 to +12), from 31 Hz up: player1.eqGains = [4, 3, 0, 0, 0, 0, 0, 2, 3, 4]"),
                  prop("eqPreamp", "The equalizer's preamp in dB."), prop("eqFrequencies", "The bands: 31, 62, 125... 16000 Hz."),
                  prop("eqPresets", "The presets' names."), prop("eqPresetNow", "The preset the bands are (\"Custom\" if none)."),
                  fn("setEqGain", "(band, dB)", "One band: player1.setEqGain(0, 6) (31 Hz up 6 dB)."),
                  fn("applyEqPreset", "(name)", "A preset's bands: player1.applyEqPreset(\"Rock\").")],
    Equalizer: [prop("player", "The MediaPlayer's Name."), prop("target", "The MediaPlayer itself (its eqGains, eqPreamp, equalizer).")],
    Visualizer: [prop("player", "The MediaPlayer's (or Recorder's) Name."), prop("style", "Spectrum, Oscilloscope, Meter or Stereo Meter (left and right)."),
                 prop("bars", "How many bars Spectrum has.")],
    Recorder: [fn("start", "(path)", "Start recording into a WAV (44.1 kHz, 24-bit stereo, written as it goes): recorder1.start(\"~/Music/side-a.wav\"). \"\" records nowhere: just the meters and the take's numbers. False if it can't (errorString says why)."),
               fn("pause", "()", "Pause (the meters go on)."), fn("resume", "()", "Go on after a pause."),
               fn("stop", "()", "Stop: the WAV is finished, and its peaks file written beside it."),
               fn("reset", "()", "The meters and the take's numbers back to nothing."),
               fn("clock", "(ms)", "Milliseconds as a time: \"12:05\"."),
               prop("status", "\"stopped\", \"recording\" or \"paused\"."), prop("isRecording", "True while it records."), prop("isPaused", "True while it's paused."),
               prop("elapsed", "How much it has recorded, in ms."), prop("path", "The WAV it's recording into."),
               prop("errorString", "What went wrong (\"\" if nothing)."), prop("device", "The device it's recording from."),
               prop("sources", "The recording devices: [{ name, description, channels, isDefault }], kept up to date as they're plugged in and pulled out."),
               prop("available", "Whether its Source (blank: a default) is plugged in now."),
               prop("failure", "What went wrong, for code to tell apart: \"noDevice\" (start() with no such device), \"unplugged\" (pulled out while recording: the WAV so far is kept), \"noSound\", \"format\", \"file\"; \"\" if nothing."),
               prop("levelLeft", "The left meter now, 0 to 1 (-60 dBFS to 0)."), prop("levelRight", "The right meter now, 0 to 1."), prop("level", "The louder of the two."),
               prop("dbLeft", "The left channel's peak now, dBFS."), prop("dbRight", "The right channel's peak now, dBFS."),
               prop("peak", "The loudest sample of the take, dBFS."), prop("peakLeft", "The left channel's loudest, dBFS."), prop("peakRight", "The right channel's loudest, dBFS."),
               prop("rmsLeft", "The take's average loudness, left, dBFS."), prop("rmsRight", "The take's average loudness, right, dBFS."),
               prop("correlation", "How alike left and right are: 1 the same (mono), near 0 different, below 0 out of phase."),
               prop("clipped", "Samples at full scale in the take."), prop("clipLeft", "A clip on the left in the last 2 s."), prop("clipRight", "A clip on the right in the last 2 s."),
               prop("levels", "The spectrum: each band, low to high, 0 to 1 (a Visualizer draws them)."), prop("waveform", "The take so far: 10 points a second, 0 to 1."),
               prop("quietFor", "How long it has been under SilenceLevel, in ms."), prop("proAudio", "True when the device has more than two inputs (its 1 and 2 are left and right).")],
    Waveform: [prop("file", "The sound it draws, a WAV, an MP3 or a FLAC: waveform1.file = \"~/Music/side-a.wav\"."),
               prop("markers", "The markers, in time order: [{ time, label, color }]. waveform1.markers = [{ time: 185000, label: \"A2\" }]"),
               fn("addMarker", "(ms, label, color)", "Add a marker: its index."), fn("removeMarker", "(i)", "Take a marker away."),
               fn("moveMarker", "(i, ms)", "Move a marker."), fn("setMarkerLabel", "(i, label)", "Change a marker's label."), fn("clearMarkers", "()", "No markers."),
               fn("select", "(fromMs, toMs)", "Select a stretch."), fn("clearSelection", "()", "No selection."),
               prop("selectionStart", "Where the selection starts, ms (-1: none)."), prop("selectionEnd", "Where it ends, ms."),
               prop("position", "The playhead, ms (the Player's position; -1: none)."), fn("seek", "(ms)", "The playhead there, and the Player plays from there."),
               prop("clickedTime", "Where it was clicked, ms (in clicked)."),
               fn("zoomIn", "()", "Show half as much."), fn("zoomOut", "()", "Show twice as much."), fn("showAll", "()", "Show all of it."),
               fn("zoomTo", "(fromMs, toMs)", "Show just that stretch."), fn("scrollTo", "(ms)", "Show from there."),
               prop("viewStart", "Where what's shown starts, ms."), prop("viewLength", "How much is shown, ms."),
               prop("duration", "The timeline's length, ms (its Length, or the sound's if that's longer)."), prop("soundLength", "The sound's own length, ms."),
               prop("loading", "True while the file's envelope is worked out."), prop("ready", "True once it's drawn."), prop("errorString", "Why the file can't be drawn."),
               fn("timeAt", "(x)", "The time at a point across it, ms."), fn("xAt", "(ms)", "Where a time is across it."),
               fn("peakAt", "(ms, channel)", "How loud it is there, 0 to 1: the louder channel, or channel \"left\" or \"right\"."), fn("quietestNear", "(ms, range)", "The quietest point within range ms (1000) of a time: to snap a split to.")],
    TabPlayer: [prop("source", "The tab file it shows, Guitar Pro 3 to 8 or MusicXML: tabs1.source = \"~/Music/Tabs/riff.gp\". Then its loaded or failed event."),
                fn("load", "(path)", "As setting source, but the same file is read again."),
                prop("loaded", "True once the file is read."), prop("loading", "True while it's being read."), prop("error", "Why the file can't be opened, or played (\"\" if nothing's wrong)."),
                prop("info", "The song: { title, subtitle, artist, album, words, music, tabber, copyright, notices, format, tempo, timeSignature, bars, durationMs, instruments }."),
                prop("trackList", "The file's tracks: [{ index, name, shortName, family, strings, tuning, tuningName, tuningLabel, capo, program, percussion, hasLyrics }]."),
                prop("tracks", "The tracks shown, by index: tabs1.tracks = [0, 1]. [0] when a file is loaded."),
                prop("sections", "The song's sections: [{ bar, letter, text }] (bar from 1)."), prop("barCount", "How many bars it has."),
                prop("duration", "How long it is with its repeats, ms, at the speed set."),
                prop("viewMode", "\"Tab\", \"Score\" or \"Tab + Score\"."), prop("layout", "\"Page\" (lines that fill the width) or \"Horizontal\" (one long line)."),
                prop("zoom", "50 to 200 percent."), prop("theme", "\"Light\" or \"Dark\"."),
                fn("zoomIn", "()", "The next larger zoom: 50, 75, 90, 100, 110, 125, 150, 200."), fn("zoomOut", "()", "The next smaller one."), fn("zoomReset", "()", "100."),
                prop("position", "Where the cursor is: { bar, beat, ms, tick } (bar and beat from 1)."), prop("tempo", "The tempo there, in quarter notes a minute."),
                fn("seekBar", "(bar)", "The cursor to a bar (from 1)."), fn("seekMs", "(ms)", "The cursor to a time."),
                fn("nextBeat", "()", "The cursor a beat on, round the repeats as they're played."), fn("prevBeat", "()", "A beat back."),
                fn("nextLine", "()", "The cursor a line down."), fn("prevLine", "()", "A line up."),
                fn("toStart", "()", "The cursor to the loop's start, or the beginning."),
                fn("play", "()", "Play from the cursor (from the loop's start, if it's looping and the cursor is outside it; after a bar of clicks with countIn)."),
                fn("pause", "()", "Pause: the cursor stays."), fn("toggle", "()", "Play or pause."), fn("stop", "()", "Stop, and the cursor to the loop's start, or the beginning."),
                prop("isPlaying", "True while it plays."), prop("speed", "25 to 200 percent; the pitch stays."),
                prop("transpose", "-12 to 12 semitones, as it sounds (not drums)."), prop("transposeNotation", "True: the written notes move by transpose too."),
                prop("countIn", "A bar of clicks before it plays."), prop("metronome", "A click on each beat."), prop("metronomeVolume", "0 to 100."), prop("volume", "0 to 100, of all of it."),
                prop("scrollMode", "How it follows the cursor as it plays: \"Smart\" (when the next bar isn't in view), \"Continuous\" or \"Off\"."),
                prop("autoSwitch", "When the track shown rests for a bar, show another of the same family that plays (its trackSwitched event)."),
                fn("setLoop", "(start, end)", "Loop these bars (from 1, both included)."), fn("loopBar", "()", "Loop the bars selected, or the cursor's."),
                fn("extendLoop", "(n)", "The loop's end n bars later (-1: earlier; it's never less than a bar)."), fn("clearLoop", "()", "No loop."),
                prop("loop", "The loop: { start, end } or null."), prop("looping", "Whether it goes round the loop: false plays on, and the loop is kept."), prop("loopCount", "Times round the loop since it started playing."),
                fn("setTrackVolume", "(index, volume)", "A track's volume, 0 to 100."), fn("setTrackMute", "(index, on)", "Mute a track."),
                fn("setTrackSolo", "(index, on)", "Solo a track: with any soloed, only those are heard."), fn("resetMix", "()", "Every track at 100, none muted or soloed."),
                prop("mix", "The mixer: [{ index, volume, mute, solo }]."),
                prop("soundFont", "The .sf2 or .sf3 file it plays with (\"\": the one installed)."), prop("soundFontName", "The one in use, its file's name."),
                prop("soundFontError", "Why the soundFont asked for isn't the one in use (\"\" if it is)."),
                fn("playNote", "(midi, ms)", "Sound one note, 60 is middle C (several at once: a chord)."),
                fn("scrollToCursor", "()", "Bring the cursor into view."),
                prop("selection", "The bars selected: { start, end } (from 1, both included), or null."),
                fn("selectBarRange", "(start, end)", "Select bars."), fn("clearSelection", "()", "No bars selected."),
                fn("print", "(options, done)", "The Print dialog, for the tracks shown as they're shown, black on white in pages. options { tracks, viewMode, paper, landscape, zoom }; done(r): { ok, cancelled, error, pages, printer, path } (without it, what goes wrong is shown in a message box)."),
                fn("printChords", "(options, done)", "The Print dialog, for the chords' diagrams and the words with the chords over them."),
                fn("printToPdf", "(path, options, done)", "The pages into a PDF: options as print's, and { chords: true } for the chords and words, from and to (pages); done(r): { ok, error, path, bytes, pages, allPages }."),
                fn("exportMidi", "(path, options, done)", "A MIDI file, a track for each of the song's: options { tracks, onlyPlaying (not the muted ones), speed, transpose }; done(r): { ok, error, path, bytes, tracks }."),
                fn("renderAudio", "(path, options, progress, done)", "The song as a WAV (16-bit stereo), through the SoundFont: options { speed, transpose, mix, volume, sampleRate (44100) }; progress(fraction); done(r): { ok, error, path, bytes, duration (ms) }."),
                prop("exporting", "True while any of those is being written."), fn("cancelExports", "()", "Stop them: their r.error is \"cancelled\", and no file is left.")],
    Tuner: [fn("start", "()", "Listen (as listening = true): false if it can't (error says why)."), fn("stop", "()", "Stop listening."),
            prop("listening", "Whether it's listening. It stops as its form closes."),
            prop("device", "The recording device, its id or name from App.system.sound().inputs (\"\": the default)."), prop("deviceName", "The one it's listening to."),
            prop("note", "The nearest note, or the target: \"A\", \"C#\" (\"\": none heard)."), prop("octave", "Its octave: 2 for A2."), prop("midi", "Its MIDI number (-1: none)."),
            prop("cents", "How far from it: -50 (flat) to 50 (sharp)."), prop("frequency", "What it hears, in Hz (0: no clear note)."),
            prop("inTune", "Whether it's within inTuneCents."), prop("inTuneCents", "How near is in tune: 5."),
            prop("confidence", "How clear the note is, 0 to 1."), prop("level", "How loud, 0 to 1."),
            prop("target", "The MIDI note to measure against (a string's: tabs1.trackList[0].tuning[0]), or -1 for the nearest."),
            prop("a4", "What A4 is, 430 to 450 Hz."), prop("smoothing", "How many readings are averaged, 0 to 10."),
            fn("noteName", "(midi)", "A note's name: tuner1.noteName(40) is \"E2\"."), fn("frequencyOf", "(midi)", "Its Hz, at the a4 set."),
            prop("error", "Why it can't listen (\"\" if it can)."), prop("failure", "\"noDevice\", \"unplugged\", \"noSound\" or \"format\", for code to tell apart.")],
    Slider: [prop("value", "Where it is, from min to max."), prop("min", "The value at the left (or bottom)."),
             prop("max", "The value at the right (or top).")],
    ProgressBar: [prop("value", "How far along it is, from min to max."), prop("min", "Where it starts: 0."),
                  prop("max", "Where it's done: 100, or how many there are to do."), prop("percent", "How far along, 0 to 100 (to read)."),
                  prop("busy", "True while how far along isn't known: blocks sweep across."), prop("showPercent", "Whether the percentage is beside it.")],
    TabControl: [prop("currentPage", "The page showing (0 is the first): set it to show another."), prop("page", "Its title (to read)."),
                 prop("pages", "The pages' titles, a list."), fn("pageNumber", "(title)", "A page's number by its title: -1 if there's none.")],
    Timer: [prop("interval", "Milliseconds between its timer events."), prop("enabled", "Whether it's running (false stops it)."),
            fn("start", "()", "Start it (count from 0)."), fn("stop", "()", "Stop it."), fn("restart", "()", "Wait a whole Interval from now."),
            prop("running", "True while it's going."), prop("count", "How many times it's gone off since it started.")],
    Graph: [fn("refresh", "()", "Read its table again (it does when the table changes)."),
            fn("setData", "(labels, series)", "Its data from code: graph1.setData([\"Jan\", \"Feb\"], [{ name: \"Sales\", values: [3, 5] }]) (or one list of numbers)."),
            fn("itemAt", "(x, y)", "What's drawn there: { label, value, name, series, index } or null (a stock graph's bar: and open, high, low, close, volume, change)."),
            fn("tick", "(label, price, volume)", "A stock graph's trade as it happens: graph1.tick(\"10:31\", 101.25, 300). The same label as the last bar: that bar; a new one: a new bar."),
            fn("addBar", "(label, open, high, low, close, volume)", "A whole bar on a stock graph (the same label as the last: that bar again)."),
            fn("indicator", "(name)", "What an indicator works out to, a value for each label: graph1.indicator(\"RSI 14\"), \"SMA 20\", \"EMA 50\", \"VWAP\" (a list); \"Bollinger 20 2\" { upper, middle, lower }; \"MACD\" { MACD, signal, histogram }; \"Stochastic 14 3\" { K, D }."),
            prop("labels", "The labels across (or a pie's slices)."), prop("series", "The values: [{ name, values }]."),
            prop("graphType", "Column, Bar, Line, Area, Pie, Doughnut, Scatter; or a stock graph: Candlestick, Heikin-Ashi, OHLC, HLC, Price."), prop("title", "Its title."),
            prop("overlays", "A stock graph's lines over the prices: [\"SMA 20\", \"EMA 50\", \"Bollinger 20 2\", \"VWAP\"]."),
            prop("studies", "A stock graph's panes under the prices: [\"Volume\", \"RSI 14\", \"MACD 12 26 9\", \"Stochastic 14 3\"]."),
            prop("maxBars", "How many bars tick() and addBar() keep (0: all of them)."),
            prop("legend", "None, Right, Bottom or Top."), prop("stacked", "Columns, bars or areas on top of each other."),
            prop("showValues", "Each value written on the graph."),
            prop("clickedLabel", "The label of what was clicked (in clicked)."), prop("clickedValue", "Its value."),
            prop("clickedSeries", "Its series' name."), prop("clickedIndex", "Which label it is (from 0; -1: not a bar, point or slice)."),
            prop("clickedItem", "All of what was clicked (a stock graph's bar: open, high, low, close, volume, change), or null.")],
    AIChat: [fn("send", "(text)", "Send a message, as if the person typed it (false if Claude is still answering)."),
             fn("clear", "()", "Start a new conversation."), fn("cancel", "()", "Stop the answer under way."),
             fn("addTool", "(name, description, inputs, function (input) { })",
                "A tool of the app's own for Claude: chat1.addTool(\"get_stock\", \"How many of a product are in stock.\", { product: { type: \"string\" } }, function (input) { return 7; })"),
             fn("removeTool", "(name)", "Take a tool of the app's away."),
             prop("busy", "True while Claude is answering."), prop("lastReply", "The text of Claude's last answer."),
             prop("lastTool", "The last tool Claude used: { name, input, result, isError }."),
             prop("errorString", "What went wrong last (\"\" if nothing)."), prop("hasKey", "Whether the app has an Anthropic API key (Project > Properties)."),
             prop("messages", "The conversation as Anthropic's API has it: [{ role, content }]."),
             prop("usage", "Tokens so far: { input, output }.")],
    Menu: [prop("item", "The Name of the item chosen last (in itemClicked)."),
           fn("setEnabled", "(name, on)", "Enable or disable an item: menu1.setEnabled(\"fileSave\", false)"),
           fn("setChecked", "(name, on)", "Put a check by an item, or take it off."),
           fn("setText", "(name, text)", "Change an item's Caption."), fn("itemNamed", "(name)", "An item: { text, name, enabled... }")],
    ToolBar: [prop("item", "The Name of the button pressed last (in itemClicked)."),
              fn("setEnabled", "(name, on)", "Enable or disable a button."),
              fn("setChecked", "(name, on)", "Push a button in, or let it out."),
              fn("setText", "(name, text)", "Change a button's Caption."), fn("itemNamed", "(name)", "A button: { text, name, ... }")],
};
// what an element property holds, for what comes after it
var STRINGY = ["text", "toolTip", "item", "shown", "error", "title", "table", "lastReply", "errorString", "clickedLabel", "graphType"];

function elementMembers(type, registry) {
    var out = ELEMENT.slice();
    var seen = {};
    out.forEach(function (m) { seen[m.name] = true; });
    (TYPES[type] || []).forEach(function (m) {
        if (!seen[m.name]) {
            out.push(m);
            seen[m.name] = true;
        }
    });
    var info = null;
    (registry && registry.elements || []).forEach(function (e) { if (e.type === type) info = e; });
    if (info) {
        info.props.forEach(function (p) {
            if (!seen[p.name]) {
                out.push(prop(p.name, (p.label || p.name) + " in the Properties window."));
                seen[p.name] = true;
            }
        });
    }
    return out;
}

function elementType(name, project) {
    var els = project.elements || [];
    for (var i = 0; i < els.length; ++i) {
        if (els[i].name === name)
            return els[i].type;
    }
    return "";
}
function named(list) { return (list || []).map(function (n) { return { name: n, kind: "value" }; }); }

// "code", "string" or "comment" at the end of `text`
function contextAt(text) {
    var state = "code", quote = "";
    for (var i = 0; i < text.length; ++i) {
        var c = text.charAt(i), next = text.charAt(i + 1);
        if (state === "code") {
            if (c === "/" && next === "/") { state = "line"; ++i; }
            else if (c === "/" && next === "*") { state = "block"; ++i; }
            else if (c === "\"" || c === "'" || c === "`") { state = "string"; quote = c; }
        } else if (state === "line") {
            if (c === "\n")
                state = "code";
        } else if (state === "block") {
            if (c === "*" && next === "/") { state = "code"; ++i; }
        } else {
            if (c === "\\")
                ++i;
            else if (c === quote || (c === "\n" && quote !== "`"))
                state = "code";
        }
    }
    return state === "string" ? "string" : state === "code" ? "code" : "comment";
}

// the (General) code's functions and properties, and the variables and
// functions in this event's code
function declared(text) {
    var out = [], seen = {}, m;
    var add = function (name, kind, args, hint) {
        if (!seen[name]) {
            seen[name] = true;
            out.push({ name: name, kind: kind, args: args, hint: hint });
        }
    };
    var fnRe = /function\s+([A-Za-z_$][\w$]*)\s*(\([^)]*\))/g;
    while ((m = fnRe.exec(text)) !== null)
        add(m[1], "function", m[2], "Your function " + m[1] + m[2] + ".");
    var propRe = /(?:^|\n)\s*(?:readonly\s+)?property\s+[\w<>]+\s+([A-Za-z_$][\w$]*)/g;
    while ((m = propRe.exec(text)) !== null)
        add(m[1], "property", undefined, "The form's property " + m[1] + " (in (General)).");
    var varRe = /\b(?:var|let|const)\s+([A-Za-z_$][\w$]*)/g;
    while ((m = varRe.exec(text)) !== null)
        add(m[1], "variable", undefined, "A variable.");
    var argRe = /function\s*[\w$]*\s*\(([^)]*)\)/g;
    while ((m = argRe.exec(text)) !== null) {
        m[1].split(",").forEach(function (a) {
            a = a.trim();
            if (/^[A-Za-z_$][\w$]*$/.test(a))
                add(a, "variable", undefined, "A function's argument.");
        });
    }
    return out;
}

// the members of what an expression is ("form.record", "nameBox", ...);
// null if it isn't known
function membersOf(expr, project) {
    var parts = expr.split(".");
    var head = parts[0], rest = parts.slice(1);
    var fields = function (table) { return (project.fields || {})[table] || []; };
    var fieldItems = function (table, hint) {
        return fields(table).map(function (f) { return { name: f, kind: "field", hint: hint || ("A field of " + table + ".") }; });
    };
    var list = null, type = "";
    if (head === "form" || head === "this") {
        list = FORM;
        type = "form";
    } else if (head === "App") {
        list = APP;
    } else if (head === "Db") {
        list = DB;
    } else if (head === "console") {
        list = CONSOLE;
    } else if (head === "AppDates") {
        list = DATES;
    } else if (head === "Math") {
        list = MATH;
    } else if (head === "JSON") {
        list = JSON_;
    } else if (head === "record" || head === "errors") {
        // (inside the form: record and errors are the form's)
        if (rest.length === 0)
            return fieldItems(project.table);
        return rest.length === 1 && head === "record" ? STRING : null;
    } else if (elementType(head, project) !== "") {
        type = elementType(head, project);
        list = elementMembers(type, project.registry);
    } else {
        return null;
    }
    if (rest.length === 0)
        return list;
    // one step on: form.record. / form.errors. / grid.currentRow. / nameBox.text.
    var step = rest[0];
    if (rest.length === 1) {
        if (type === "form" && (step === "record" || step === "errors"))
            return fieldItems(project.table);
        if (type === "form" && step === "args")
            return [];
        if (head === "App" && step === "http")
            return HTTP;
        if (head === "App" && step === "ai")
            return AI;
        if (head === "App" && step === "ws")
            return WS;
        if (head === "App" && step === "tray")
            return TRAY;
        if (head === "App" && step === "calendar")
            return CALENDAR;
        if (head === "App" && step === "system")
            return SYSTEM;
        if (head === "App" && step === "audio")
            return AUDIO;
        if (head === "App" && step === "image")
            return IMAGE;
        if (head === "App" && step === "drives")
            return DRIVES;
        if (head === "App" && step === "cd")
            return CD;
        if (head === "App" && step === "tabs")
            return TABS;
        if (type === "DataGrid" && step === "currentRow")
            return fieldItems(project.gridTables && project.gridTables[head] || project.table);
        if (type === "DataGrid" && step === "rows")
            return ARRAY;
        if (STRINGY.indexOf(step) >= 0 || (head === "App" && (step === "name" || step === "title" || step === "version")))
            return STRING;
        if (step === "items" || step === "formNames" || step === "tables")
            return ARRAY;
    }
    if (rest.length === 2 && type === "form" && step === "record")
        return STRING;
    return null;
}

// the calls whose first argument is a table, a form, a field or an item
function stringChoices(callee, project) {
    var parts = callee.split(".");
    if (parts[0] === "Db" && /^(callApi|callApiAsync|graphql|signIn|signOut)$/.test(parts[1] || ""))
        return named(project.apis).map(function (a) { a.kind = "api"; a.hint = "An API of the project."; return a; });
    if (parts[0] === "Db" && parts.length === 2)
        return named(project.tables).map(function (t) { t.kind = "table"; t.hint = "A table."; return t; });
    if (parts[0] === "App" && /^(openForm|showForm|form)$/.test(parts[1] || ""))
        return named(project.forms).map(function (f) { f.kind = "form"; f.hint = "A form."; return f; });
    if ((parts[0] === "form" || parts[0] === "this") && /^(setField|fieldInfo)$/.test(parts[1] || ""))
        return named((project.fields || {})[project.table]).map(function (f) { f.kind = "field"; f.hint = "A field of " + project.table + "."; return f; });
    if (parts[0] === "form" && parts[1] === "runAction")
        return named(["openForm", "closeForm", "newRecord", "save", "deleteRecord", "first", "previous", "next", "last", "quit", "print", "fillFromClipboard", "showHelp"]);
    var type = elementType(parts[0], project);
    if ((type === "Menu" || type === "ToolBar") && /^(setEnabled|setChecked|setText|itemNamed)$/.test(parts[1] || "")) {
        var items = (project.items || {})[parts[0]] || [];
        return named(items).map(function (i) { i.kind = "item"; i.hint = "An item of " + parts[0] + "."; return i; });
    }
    return null;
}

function filtered(items, prefix) {
    var p = prefix.toLowerCase(), seen = {};
    var out = items.filter(function (it) {
        if (seen[it.name] || it.name.toLowerCase().indexOf(p) !== 0 || it.name === prefix)
            return false;
        seen[it.name] = true;
        return true;
    });
    // the ones that start exactly as typed first, then in order
    out.sort(function (a, b) {
        var ea = a.name.indexOf(prefix) === 0 ? 0 : 1, eb = b.name.indexOf(prefix) === 0 ? 0 : 1;
        if (ea !== eb)
            return ea - eb;
        return a.name.toLowerCase() < b.name.toLowerCase() ? -1 : a.name.toLowerCase() > b.name.toLowerCase() ? 1 : 0;
    });
    return out;
}

function complete(before, project, force) {
    var none = { start: before.length, prefix: "", items: [] };
    var where = contextAt(before);
    if (where === "comment")
        return none;
    if (where === "string") {
        // Db.select("Con|  App.openForm('Ord|
        var s = before.match(/([A-Za-z_$][\w$]*(?:\.[A-Za-z_$][\w$]*)*)\(\s*(["'`])([^"'`\n]*)$/);
        if (!s)
            return none;
        var choices = stringChoices(s[1], project);
        if (!choices)
            return none;
        return { start: before.length - s[3].length, prefix: s[3], items: filtered(choices, s[3]), inString: true };
    }
    // something.mem|
    var m = before.match(/([A-Za-z_$][\w$]*(?:\.[A-Za-z_$][\w$]*)*)\.([A-Za-z_$][\w$]*)?$/);
    if (m) {
        var members = membersOf(m[1], project);
        var prefix = m[2] || "";
        return { start: before.length - prefix.length, prefix: prefix, items: members ? filtered(members, prefix) : [] };
    }
    // a name
    var w = before.match(/[A-Za-z_$][\w$]*$/);
    var word = w ? w[0] : "";
    if (!force && word.length < 2)
        return { start: before.length - word.length, prefix: word, items: [] };
    // (not right after a number: 1e5)
    if (word !== "" && /[0-9.]$/.test(before.substring(0, before.length - word.length)))
        return none;
    var all = declared((project.general || "") + "\n" + before)
        .concat((project.elements || []).map(function (e) { return { name: e.name, kind: "element", hint: "The " + e.type + " " + e.name + "." }; }))
        .concat(GLOBALS)
        .concat(KEYWORDS.map(function (k) { return { name: k, kind: "keyword" }; }));
    return { start: before.length - word.length, prefix: word, items: filtered(all, word) };
}

// what to put in for an item, and where the cursor goes in it
function insertion(item, after) {
    if (item.kind !== "function" || !item.args)
        return { text: item.name, cursor: item.name.length };
    // (already followed by a "(": just the name)
    if (/^\s*\(/.test(after || ""))
        return { text: item.name, cursor: item.name.length };
    var empty = item.args === "()";
    return { text: item.name + "()", cursor: item.name.length + (empty ? 2 : 1) };
}
