#!/bin/bash
# Tests Wayland Studio's runtime without a screen: the ORM and its
# validation (AppDatabase, every Validation Rule), the compiler (a project into QML, what's wrong
# with a broken one), a made program running its form's code, and Claude's
# tools (win95studio-mcp, an MCP server: mcp.py), and the Assistant (a model
# in Ollama with those tools: win95studio --assistant against mockollama.py).
# (The Studio's own windows are tests/run.sh's `studio` suite.)
#
#   tests/studio/run.sh
#   STUDIO_MYSQL="name=test user=me [host=... port=... password=...]" tests/studio/run.sh
#   STUDIO_POSTGRES="name=test ..." tests/studio/run.sh
#       the ORM's checks again in a MySQL/MariaDB or PostgreSQL database
#       you name: one you can throw away (its Companies and Contacts
#       tables are dropped first)
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=${BUILD:-$HERE/../../build}
RUN=$BUILD/win95apprun
STUDIO=$BUILD/win95studio
[ -x "$RUN" ] || { echo "Missing $RUN: build first" >&2; exit 2; }
export QT_QPA_PLATFORM=offscreen
# (nothing the tests run shows on the desktop's sound menu)
export W95APP_NO_MPRIS=1
WORK=$(mktemp -d "${TMPDIR:-/tmp}/wayland95-studio.XXXXXX")
# Windows 95's look, whatever this desktop's own settings (skin, colors) are
export XDG_CONFIG_HOME=$WORK/config
# ${secret:...} from a file of the tests' own, never the desktop's keyring
export W95APP_SECRETS_FILE=$WORK/secrets.json
pass=0 fail=0
ok() { echo "PASS  $1"; pass=$((pass + 1)); }
bad() { echo "FAIL  $1"; [ -n "${2:-}" ] && echo "$2" | sed 's/^/      /'; fail=$((fail + 1)); }
expect_true() { if [ "$1" -eq 0 ]; then ok "$2"; else bad "$2" "${3:-}"; fi; }
cleanup() { if [ "$fail" -eq 0 ] && [ -z "${KEEP:-}" ]; then rm -rf "$WORK"; else echo "Left in $WORK"; fi; }
trap cleanup EXIT

# the ORM's checks (orm.js) against a database: orm DIR WHAT
orm() {
    local out
    out=$(cd "$1" && "$RUN" --eval "$HERE/orm.js" contacts.w95proj 2>"$1/orm.err")
    if [ "$out" = "$(sed "s/^driver: .*/driver: \"$3\"/" "$HERE/orm.expected")" ]; then ok "$2"
    else bad "$2" "$(diff <(sed "s/^driver: .*/driver: \"$3\"/" "$HERE/orm.expected") <(echo "$out") | head -20; head -5 "$1/orm.err")"; fi
}

echo "== The manual"
out=$(python3 "$HERE/../../docs/studio-manual/make-reference.py" --check 2>&1)
expect_true $? "its Reference chapter is up to date with the elements and what code can use" "$out"
out=$(python3 "$HERE/manual-links.py" "$HERE/../../docs/studio-manual" 2>&1)
expect_true $? "its links all lead somewhere: pages, pictures and headings" "$out"

echo "== The ORM (SQLite)"
mkdir "$WORK/orm"; cp "$HERE/contacts.w95proj" "$WORK/orm/"
orm "$WORK/orm" "every rule, read and write as orm.expected has them" sqlite
[ -s "$WORK/orm/contacts.db" ]; expect_true $? "the SQLite file is made beside the project"

echo "== Validation Rules"
# every rule on the Data Designer's list, with values each has to take and
# refuse, its message, and what's wrong with a rule that's set up wrong
out=$(cd "$WORK/orm" && "$RUN" --eval "$HERE/rules.js" contacts.w95proj 2>&1)
case "$out" in "ok "*) ok "every Validation Rule takes and refuses what it should (${out#ok })" ;;
               *) bad "every Validation Rule takes and refuses what it should" "$(echo "$out" | head -20)" ;; esac

echo "== A DataGrid's sorting, filters and column widths"
# grid-tools.js: a click on a heading sorts (again: the other way), the filter boxes
# (ShowFilters), grid.where and rowFilter, dragging a heading's edge, fitting a column
mkdir -p "$WORK/gridtools"; cp "$HERE/contacts.w95proj" "$WORK/gridtools/"
out=$(cd "$WORK/gridtools" && timeout 60 "$RUN" --test "$HERE/grid-tools.js" contacts.w95proj 2>&1)
echo "$out" | grep -q "36 passed, 0 failed, 0 errors"
expect_true $? "a DataGrid sorted by its headings, filtered (boxes, where, rowFilter), its columns dragged wider and fitted" "$(echo "$out" | grep -v '^\[pass\]')"

mkdir -p "$WORK/gridpages"; cp "$HERE/contacts.w95proj" "$WORK/gridpages/"
out=$(cd "$WORK/gridpages" && timeout 60 "$RUN" --test "$HERE/grid-pages.js" contacts.w95proj 2>&1)
echo "$out" | grep -q "19 passed, 0 failed, 0 errors"
expect_true $? "a DataGrid a page at a time (RowsPerPage): paging, the chosen record's page through a sort and filter, the form's record's page" "$(echo "$out" | grep -v '^\[pass\]')"

mkdir -p "$WORK/gridselect"; cp "$HERE/contacts.w95proj" "$WORK/gridselect/"
out=$(cd "$WORK/gridselect" && timeout 60 "$RUN" --test "$HERE/grid-select.js" contacts.w95proj 2>&1)
echo "$out" | grep -q "22 passed, 0 failed, 0 errors"
expect_true $? "a DataGrid's rows chosen (MultiSelect: Ctrl+click, Shift+click, across pages) and its right-click menu" "$(echo "$out" | grep -v '^\[pass\]')"

mkdir -p "$WORK/gridformats"; cp "$HERE/contacts.w95proj" "$WORK/gridformats/"
out=$(cd "$WORK/gridformats" && timeout 60 "$RUN" --test "$HERE/grid-formats.js" contacts.w95proj 2>&1)
echo "$out" | grep -q "24 passed, 0 failed, 0 errors"
expect_true $? "a DataGrid's column formats (money, number, percent), red negatives, rowStyle/cellStyle, the summary row, calculated columns" "$(echo "$out" | grep -v '^\[pass\]')"

mkdir -p "$WORK/gridpictures"; cp "$HERE/contacts.w95proj" "$WORK/gridpictures/"
out=$(cd "$WORK/gridpictures" && timeout 60 "$RUN" --test "$HERE/grid-pictures.js" contacts.w95proj 2>&1)
echo "$out" | grep -q "11 passed, 0 failed, 0 errors"
expect_true $? "a DataGrid's pictures and icons: image and icon columns, an icon by rule, RowHeight" "$(echo "$out" | grep -v '^\[pass\]')"

echo "== Date and time defaults"
# today+7, now+2h; set by the database when the record is made, or whenever it's saved
out=$(cd "$WORK/orm" && "$RUN" --eval "$HERE/dates.js" contacts.w95proj 2>&1)
case "$out" in "ok "*) ok "relative defaults, and the dates the database sets itself (${out#ok } checks)" ;;
               *) bad "date and time defaults" "$(echo "$out" | head -20)" ;; esac

echo "== App.system"
# system.js: a test run's made-up computer, changed by Test.systemInfo
out=$(cd "$WORK/orm" && timeout 60 "$RUN" --test "$HERE/system.js" --no-start contacts.w95proj 2>&1)
echo "$out" | grep -q "10 passed, 0 failed, 0 errors"
expect_true $? "App.system.info in a test: libraries, sound devices, drives, paths; Test.systemInfo changes them" "$(echo "$out" | grep -v '^\[pass\]')"

echo "== Recorder, Waveform, App.audio"
# make-side.py: prepared record sides (stereo, mono, clipping); recorder.js records them
# (Test.recordFrom, 8 times as fast), draws them, and finds their gaps
mkdir -p "$WORK/rec/out"
python3 "$HERE/make-side.py" "$WORK/rec/side.wav" && python3 "$HERE/make-side.py" "$WORK/rec/mono.wav" --mono \
    && python3 "$HERE/make-side.py" "$WORK/rec/clip.wav" --clip && python3 "$HERE/recorder-project.py" "$WORK/rec"
{ echo "var SIDE = \"$WORK/rec/side.wav\", MONO = \"$WORK/rec/mono.wav\", CLIP = \"$WORK/rec/clip.wav\", OUT = \"$WORK/rec/out/side-a.wav\";"
  cat "$HERE/recorder.js"; } >"$WORK/rec/recorder.js"
out=$(cd "$WORK/rec" && "$RUN" --check recorder.w95proj 2>&1)
expect_true $? "a Recorder, Waveforms of it and of a file, a Visualizer of the Recorder: they compile" "$out"
out=$(cd "$WORK/rec" && timeout 90 "$RUN" --test recorder.js --timeout 60 recorder.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "recording a side (meters, pause, clipping, auto-stop on the run-out), its WAV, its Waveform and markers, its gaps ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
# --record-from: the same for a run, without a test script
out=$(cd "$WORK/rec" && "$RUN" --record-from "$WORK/rec/side.wav" --eval /dev/null recorder.w95proj 2>&1)
expect_true $? "win95apprun --record-from WAV is taken" "$out"

echo "== Test sound and tests kept with the project"
# sides.js: Test.makeSide's sides (byte for byte make-side.py's), what App.audio finds in
# them, Test.folder; then --test-all on a project with tests in NAME.tests/ and NAME.test.js
mkdir -p "$WORK/sides"
for v in "side" "mono --mono" "clip --clip" "quiet --quiet"; do set -- $v; python3 "$HERE/make-side.py" "$WORK/sides/py-$1.wav" ${2:-}; done
{ echo "var OUTSIDE = \"$WORK/sides/outside-made\";"; cat "$HERE/sides.js"; } >"$WORK/sides/sides.js"
out=$(cd "$WORK/sides" && W95APP_KEEP_TEST_FOLDER=1 timeout 60 "$RUN" --test sides.js --no-start --data "$WORK/sides" "$HERE/contacts.w95proj" 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "Test.makeSide and Test.folder: sides, options, refusals, App.audio.analyze's gaps, floor, lead-in, run-out ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
kept=$(echo "$out" | sed -n 's/^Test.folder kept: //p')
same=1
for n in side mono clip quiet; do cmp -s "$WORK/sides/py-$n.wav" "$kept/$n.wav" || same=0; done
expect_true $([ "$same" = 1 ] && [ -n "$kept" ]; echo $?) "Test.makeSide's four sides are make-side.py's, byte for byte" "kept: $kept"
expect_true $([ ! -e "$WORK/sides/outside-made" ]; echo $?) "makeFolder outside Test.folder made nothing" ""
[ -n "$kept" ] && rm -rf "$kept"
# encode.js: PLAN 11b/11c of Vinyl Ripper: levelReport (hum, rumble, DC, LUFS), the processing
# (fades, the limiter, balance, the rumble and hum filters), MP3s (CBR, VBR, ABR) and FLACs, ID3
# tags written and read back, a download answered by a mock and fitted, removeFile, cancel,
# Db.open(path)
mkdir -p "$WORK/encode"; cp "$HERE/contacts.w95proj" "$WORK/encode/"
{ echo "var PNG = \"$HERE/../../docs/studio-manual/images/data-designer.png\";"; cat "$HERE/encode.js"; } >"$WORK/encode/encode.js"
out=$(cd "$WORK/encode" && timeout 90 "$RUN" --test encode.js --no-start --data "$WORK/encode" contacts.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "App.audio's levelReport, encodeMp3, render, info for MP3s and FLACs; writeTags, downloadFile, image.fit, removeFile; Db.open ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
# stereo.js: PLAN 11e of Vinyl Ripper: a MediaPlayer's left and right meters (a Stereo Meter
# Visualizer), and the Waveform drawing MP3s and FLACs (its envelope kept in the cache folder)
mkdir -p "$WORK/stereo/cache"; python3 "$HERE/stereo-project.py" "$WORK/stereo"
cp "$HERE/stereo.js" "$WORK/stereo/"
out=$(cd "$WORK/stereo" && XDG_CACHE_HOME="$WORK/stereo/cache" timeout 90 "$RUN" --test stereo.js --timeout 80 stereo.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "a MediaPlayer's left and right meters; the Waveform of an MP3 and a FLAC ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
ls "$WORK/stereo/cache/wayland95/peaks/"*.peaks >/dev/null 2>&1
expect_true $? "an MP3's and a FLAC's envelopes are kept in the cache folder" "$(ls -R "$WORK/stereo/cache")"
# drives.js: PLAN 11d of Vinyl Ripper: App.drives on made-up sticks (Test.fakeDrive): list, watch,
# copyFiles (copied, skipped, changed, no room, FAT's 4 GB and names, cancel), mount, unmount,
# format, eject; writeTextFile/readTextFile, removeFile and removeEmptyFolders on a drive
mkdir -p "$WORK/drives"; cp "$HERE/contacts.w95proj" "$HERE/drives.js" "$WORK/drives/"
out=$(cd "$WORK/drives" && timeout 90 "$RUN" --test drives.js --no-start --data "$WORK/drives" contacts.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "App.drives on fake drives: list, watch, copyFiles, cancel, format, eject; writeTextFile, readTextFile, removeEmptyFolders ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
# cd.js: App.cd on made-up CD drives (Test.fakeCd): drives, watch, read, rip, cancel, eject;
# cd-real.js: the same off a real music CD, if you ask for it (W95_CD_REAL=1, a CD in the drive): minutes
mkdir -p "$WORK/cd"; cp "$HERE/contacts.w95proj" "$WORK/cd/"
out=$(cd "$WORK/cd" && env -u W95_CD_REAL timeout 60 "$RUN" --test "$HERE/cd.js" --timeout 50 --no-start --data "$WORK/cd" contacts.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "App.cd on made-up CDs: drives, watch, read, rip, bad spots, cancel, eject ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
if [ -n "${W95_CD_REAL:-}" ]; then
    out=$(cd "$WORK/cd" && timeout 320 "$RUN" --test "$HERE/cd-real.js" --timeout 300 --no-start --data "$WORK/cd" contacts.w95proj 2>&1)
    echo "$out" | grep -q " 0 failed, 0 errors"
    expect_true $? "App.cd on a real CD: read, its shortest track ripped twice, the same both times ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
else
    echo "SKIP  App.cd on a real CD (W95_CD_REAL=1 with a music CD in the drive)"
fi
# tabs-readinfo.js: App.tabs.readInfo and readInfoMany on the same little song in every format
# (tests/studio/fixtures, made by its make-fixtures.py), files that aren't tabs, a cancel, 1,000 files
mkdir -p "$WORK/tabs"; cp "$HERE/contacts.w95proj" "$HERE/tabs-readinfo.js" "$HERE"/fixtures/riff.* "$HERE/fixtures/piano.xml" "$WORK/tabs/"
echo "just some words" >"$WORK/tabs/words.gp"; echo "<html><body/></html>" >"$WORK/tabs/page.xml"
mkdir -p "$WORK/tabs/many"
for i in $(seq 500); do cp "$HERE/fixtures/riff.gp5" "$WORK/tabs/many/$i.gp5"; cp "$HERE/fixtures/riff.gp" "$WORK/tabs/many/$i.gp"; done
sed "s|^var DIR = .*|var DIR = \"$WORK/tabs\";|" "$HERE/tabs-readinfo.js" >"$WORK/tabs/tabs-readinfo.js"
out=$(cd "$WORK/tabs" && timeout 90 "$RUN" --test tabs-readinfo.js --no-start --data "$WORK/tabs" contacts.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "App.tabs on GP3, GP4, GP5, GPX, GP8, MusicXML and .mxl files: readInfo, readInfoMany, cancel ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
rm -rf "$WORK/tabs/many"
# tabplayer.js: the TabPlayer element on the same song: loading, the cursor round the repeat, clicks,
# selection, views and tracks, files that can't be opened, every format
python3 "$HERE/tabplayer-project.py" "$WORK/tabs" "$WORK/tabs/riff.gp"
sed "s|^var DIR = .*|var DIR = \"$WORK/tabs\";|" "$HERE/tabplayer.js" >"$WORK/tabs/tabplayer.js"
out=$(cd "$WORK/tabs" && timeout 90 "$RUN" --test tabplayer.js --timeout 60 tabplayer.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "a TabPlayer: loading, the cursor, clicks, selection, views, tracks, failures, every format ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
# tabplayer-play.js: the same playing (silent, on the test's own clock)
sed "s|^var DIR = .*|var DIR = \"$WORK/tabs\";|" "$HERE/tabplayer-play.js" >"$WORK/tabs/tabplayer-play.js"
out=$(cd "$WORK/tabs" && timeout 90 "$RUN" --test tabplayer-play.js --timeout 60 tabplayer.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "a TabPlayer plays: speed, the loop, count-in, the mixer, its events ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
# tabplayer-export.js: its pages (PDF, print, printChords), MIDI and sound files; cancelled, and refused
sed "s|^var DIR = .*|var DIR = \"$WORK/tabs\";|" "$HERE/tabplayer-export.js" >"$WORK/tabs/tabplayer-export.js"
out=$(cd "$WORK/tabs" && timeout 90 "$RUN" --test tabplayer-export.js --timeout 60 tabplayer.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "a TabPlayer's print, printToPdf, printChords, exportMidi, renderAudio ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
# tuner.js: the Tuner on steady tones, a target, samples, and a device pulled out
mkdir -p "$WORK/tuner"; cp "$HERE/tuner.js" "$WORK/tuner/"; python3 "$HERE/tuner-project.py" "$WORK/tuner"
out=$(cd "$WORK/tuner" && timeout 60 "$RUN" --test tuner.js --timeout 30 tuner.w95proj 2>&1)
echo "$out" | grep -q " 0 failed, 0 errors"
expect_true $? "a Tuner: the notes it hears, cents, a target, its events, unplugged ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
# tabengine's own tests (tests/studio/tabengine): the readers, the playing order, the layout, damaged files
if cmake --build "$BUILD" --target tabengine-tests >"$WORK/tabengine.log" 2>&1; then
    for t in gpfile midifile tablayout readers player export; do
        out=$("$BUILD/tests/tst_$t" 2>&1)
        expect_true $? "tabengine: tst_$t ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -A4 '^FAIL')"
    done
elif grep -q "tabengine-tests" "$WORK/tabengine.log" && grep -qi "no rule\|unknown target" "$WORK/tabengine.log"; then
    echo "SKIP  tabengine's own tests: no Qt Test"
else
    bad "tabengine's own tests" "$(tail -20 "$WORK/tabengine.log")"
fi
# drives-real.js: the same on a real FAT32 filesystem, a disk image UDisks2 sets up as a loop
# device (no password for your own); skipped where that isn't allowed or mkfs.vfat isn't there
MKFS=$(command -v mkfs.vfat || ls /sbin/mkfs.vfat /usr/sbin/mkfs.vfat 2>/dev/null | head -1)
if [ -n "$MKFS" ] && command -v udisksctl >/dev/null; then
    truncate -s 64M "$WORK/drives/fat32.img" && "$MKFS" -F 32 -n W95TEST "$WORK/drives/fat32.img" >/dev/null 2>&1
    DEV=$(timeout 20 udisksctl loop-setup --no-user-interaction -f "$WORK/drives/fat32.img" 2>/dev/null | sed -n 's/.* as \(\/dev\/loop[0-9]*\)\.$/\1/p')
    truncate -s 40M "$WORK/drives/blank.img"
    BLANK=$(timeout 20 udisksctl loop-setup --no-user-interaction -f "$WORK/drives/blank.img" 2>/dev/null | sed -n 's/.* as \(\/dev\/loop[0-9]*\)\.$/\1/p')
    if [ -n "$DEV" ] && [ -n "$BLANK" ]; then
        { echo "var DEV = \"$DEV\", BLANK = \"$BLANK\";"; cat "$HERE/drives-real.js"; } >"$WORK/drives/real.js"
        out=$(cd "$WORK/drives" && W95_DRIVES_LOOP=1 timeout 90 "$RUN" --test real.js --no-start --data "$WORK/drives" contacts.w95proj 2>&1)
        for d in "$DEV" "$BLANK"; do
            udisksctl unmount --no-user-interaction -b "$d" >/dev/null 2>&1
            udisksctl loop-delete --no-user-interaction -b "$d" >/dev/null 2>&1
        done
        echo "$out" | grep -q " 0 failed, 0 errors"
        expect_true $? "App.drives on a real FAT32 image (UDisks2): mount, copyFiles, skipped again, writeTextFile, format, eject; a blank one formatted ($(echo "$out" | grep -o '[0-9]* passed'))" "$(echo "$out" | grep -v '^\[pass\]')"
    else
        for d in $DEV $BLANK; do udisksctl loop-delete --no-user-interaction -b "$d" >/dev/null 2>&1; done
        echo "SKIP  App.drives on a real FAT32 image: udisksctl loop-setup isn't allowed here"
    fi
else
    echo "SKIP  App.drives on a real FAT32 image: no mkfs.vfat or udisksctl"
fi
# --test-all: two tests in NAME.tests/ (one fails), NAME.test.js beside it
mkdir -p "$WORK/all/contacts.tests"; cp "$HERE/contacts.w95proj" "$WORK/all/"
echo 'Test.check(Test.folder !== "", "a folder"); Test.check(App.form("Main") === null, "no form open first"); Db.insert("Contacts", { Name: "Kept?" }); Test.equal(Db.count("Contacts", { Name: "Kept?" }), 1, "its own database");' >"$WORK/all/contacts.tests/a-passes.js"
echo 'Test.makeSide("s.wav"); Test.equal(1, 2, "one is two");' >"$WORK/all/contacts.tests/b-fails.js"
echo 'Db.insert("Contacts", { Name: "Kept?" }); Test.equal(Db.count("Contacts", { Name: "Kept?" }), 1, "a fresh copy of the database each time");' >"$WORK/all/contacts.test.js"
out=$(cd "$WORK/all" && timeout 200 "$RUN" --test-all contacts.w95proj 2>&1); rc=$?
echo "$out" | grep -q "^PASS  a-passes (3 passed" && echo "$out" | grep -q "^FAIL  b-fails (0 passed, 1 failed" \
    && echo "$out" | grep -q "^      \[FAIL\] one is two: got 1, wanted 2" && echo "$out" | grep -q "^      Test.folder kept: " \
    && echo "$out" | grep -q "^PASS  contacts.test (1 passed" && echo "$out" | grep -q "^2 passed, 1 failed" && [ $rc = 1 ]
expect_true $? "win95apprun --test-all: a PASS or FAIL line each (what failed, its folder kept), NAME.test.js too, exit 1" "$out (exit $rc)"
rm -rf $(echo "$out" | sed -n 's/^      Test.folder kept: //p')
out=$(cd "$WORK/all" && timeout 60 "$RUN" --test-all --only a-passes contacts.w95proj 2>&1); rc=$?
[ $rc = 0 ] && [ "$(echo "$out" | grep -c '^PASS')" = 1 ]
expect_true $? "--only NAME: one test" "$out"
out=$(cd "$WORK/all" && "$RUN" --test-all contacts.w95proj --only nope 2>&1)
echo "$out" | grep -q "There's no test nope (the tests: a-passes, b-fails, contacts.test)"
expect_true $? "--only names a test that's there" "$out"

echo "== A database that was there already"
# import.js makes one (its own keys, a typed-in key, foreign keys, a name with a space,
# a table with no key), reads it into project tables, and reads and writes through them
mkdir "$WORK/import"; cp "$HERE/import.w95proj" "$WORK/import/"
out=$(cd "$WORK/import" && "$RUN" --eval "$HERE/import.js" import.w95proj 2>&1)
case "$out" in "ok "*) ok "SQLite: its tables read into the project, and read and written through it (${out#ok } checks)" ;;
               *) bad "importing a SQLite database's tables" "$(echo "$out" | head -20)" ;; esac

echo "== Web APIs as tables"
# mockapi.py: a resource under each kind of sign-in, CRUD, OAuth 2.0 (a token that lasts 2 seconds);
# api.js reads an endpoint as a table and reads and writes it as one, through each sign-in
if command -v python3 >/dev/null && command -v curl >/dev/null; then
    mkdir "$WORK/api"
    python3 "$HERE/mockapi.py" "$WORK/api/port" 2>"$WORK/api/mock.err" &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/api/port" ] && break; sleep 0.1; done
    python3 "$HERE/api-project.py" "$(cat "$WORK/api/port")" "$WORK/api/api.w95proj"
    # (the authorization code's "browser": curl, following the server back to the program)
    out=$(cd "$WORK/api" && TEST_API_KEY=k1 W95_OAUTH_BROWSER="curl -s -L -o /dev/null" XDG_DATA_HOME="$WORK/api/data" \
          W95APP_SECRETS_FILE="$WORK/api/secrets.json" timeout 90 "$RUN" --eval "$HERE/api.js" api.w95proj 2>&1)
    case "$out" in "ok "*) ok "an endpoint as a table: read, added, changed, deleted; API key, Basic, Bearer, OAuth 2.0 (3 grants, refreshed) (${out#ok } checks)" ;;
                   *) bad "web APIs as tables" "$(echo "$out" | head -20; tail -5 "$WORK/api/mock.err")" ;; esac
    # OAuth's tokens: in the keyring (here its stand-in file), one secret for each API, with the address it's for
    [ "$(python3 -c "import json, sys; d = json.load(open(sys.argv[1]))['apitest']; print(sorted(k for k in d if k.startswith('oauth.')), all(json.loads(d[k])['for'].startswith(k[6:] + ' http') for k in d if k.startswith('oauth.')))" "$WORK/api/secrets.json" 2>&1)" = "['oauth.cc', 'oauth.code', 'oauth.pw'] True" ] \
        && [ ! -e "$WORK/api/data/win95apprun/api-tokens.json" ]
    expect_true $? "OAuth's tokens are kept in the keyring, not a file" "$(cat "$WORK/api/secrets.json" 2>&1 | head -c 600)"
    # tokens.js: the next run uses them (no browser), and Db.signOut forgets one
    out=$(cd "$WORK/api" && XDG_DATA_HOME="$WORK/api/data" W95_OAUTH_BROWSER=false \
          W95APP_SECRETS_FILE="$WORK/api/secrets.json" timeout 60 "$RUN" --eval "$HERE/tokens.js" api.w95proj 2>&1)
    [ "$out" = ok ] && ! grep -q '"oauth.pw"' "$WORK/api/secrets.json"
    expect_true $? "the next run signs in with the kept token (no browser); Db.signOut forgets it" "$out $(head -c 400 "$WORK/api/secrets.json")"
    kill $mock 2>/dev/null
else
    echo "SKIP  web APIs (no python3 or curl)"
fi

echo "== Requests that don't wait"
# http.js: Db.callApiAsync and App.http against a fresh mockapi.py: Promises and functions,
# bodies (JSON, a form, text), timeouts, trying again (429's Retry-After, 503), two at once
if command -v python3 >/dev/null; then
    mkdir "$WORK/http"
    python3 "$HERE/mockapi.py" "$WORK/http/port" 2>"$WORK/http/mock.err" &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/http/port" ] && break; sleep 0.1; done
    python3 "$HERE/api-project.py" "$(cat "$WORK/http/port")" "$WORK/http/api.w95proj"
    { echo "var BASE = \"http://127.0.0.1:$(cat "$WORK/http/port")\";"; cat "$HERE/http.js"; } >"$WORK/http/http.js"
    out=$(cd "$WORK/http" && timeout 90 "$RUN" --eval "$WORK/http/http.js" api.w95proj 2>&1)
    case "$out" in "ok "*) ok "Db.callApiAsync and App.http answer later, the window going on meanwhile (${out#ok } checks)" ;;
                   *) bad "requests that don't wait" "$(echo "$out" | head -20; tail -5 "$WORK/http/mock.err")" ;; esac
    # secrets.js: ${secret:...} in an API's sign-in, App.secret, setSecret, forgetSecret; what's
    # logged for the Network window (W95APP_NETLOG) has them hidden
    echo '{"apitest": {"shop_key": "k1"}}' >"$WORK/secrets.json"
    { echo "var BASE = \"http://127.0.0.1:$(cat "$WORK/http/port")\";"; cat "$HERE/secrets.js"; } >"$WORK/http/secrets.js"
    out=$(cd "$WORK/http" && W95_SECRET_EXTRA=from-env W95APP_NETLOG=1 timeout 60 "$RUN" --eval "$WORK/http/secrets.js" api.w95proj 2>"$WORK/http/net.log")
    case "$out" in "ok "*) ok "\${secret:...}: from the keyring or the environment, in an API's key; App.secret, setSecret, forgetSecret (${out#ok } checks)" ;;
                   *) bad "secrets" "$(echo "$out" | head -20; head -5 "$WORK/http/net.log")" ;; esac
    [ "$(grep -c '^@@w95net ' "$WORK/http/net.log")" -ge 2 ] && ! grep -q 's3cr3t-value-123\|"k1"' "$WORK/http/net.log" \
        && grep -q '"X-Api-Key":"••••••"' "$WORK/http/net.log"
    expect_true $? "requests are logged for the Network window with their secrets hidden" "$(head -c 600 "$WORK/http/net.log")"
    grep -q '"shop_key": "k1"' "$WORK/secrets.json" && ! grep -q token2 "$WORK/secrets.json"
    expect_true $? "setSecret kept it, forgetSecret took it away again" "$(cat "$WORK/secrets.json")"
    # secrets-test.js: a test run with no secrets file and no keyring to reach (D-Bus pointed
    # nowhere): setSecret still answered, kept in the run only; forgetSecret
    python3 "$HERE/api-project.py" 1 "$WORK/http/sec.w95proj" grid
    out=$(cd "$WORK/http" && env -u W95APP_SECRETS_FILE DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent W95_SECRET_EXTRA=x W95_SECRET_SHOP_KEY=x \
              timeout 60 "$RUN" --test "$HERE/secrets-test.js" --no-start sec.w95proj 2>&1)
    echo "$out" | grep -q "3 passed, 0 failed, 0 errors"
    expect_true $? "a test run's secrets: setSecret answered (a bad name too), kept in the run only; forgetSecret" "$(echo "$out" | grep -v '^\[pass\]')"
    # calendar.js: App.calendar in a test run (a calendar of its own, the person's untouched)
    out=$(cd "$WORK/http" && env -u W95_CALENDAR_FILE DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent XDG_DATA_HOME="$WORK/http/xdg" \
              W95_SECRET_EXTRA=x W95_SECRET_SHOP_KEY=x timeout 60 "$RUN" --test "$HERE/calendar.js" --no-start sec.w95proj 2>&1)
    echo "$out" | grep -q "12 passed, 0 failed, 0 errors" && [ ! -e "$WORK/http/xdg/wayland95/calendar.json" ]
    expect_true $? "App.calendar: a bill's due date added (again by its key: changed), paid, listed by day, removed; in a test run's own calendar" \
        "$(echo "$out" | grep -v '^\[pass\]')"
    # paging.js: API tables a page at a time (page numbers, offset, a cursor, a next address, Link
    # headers), and what the API is asked to search, sort and filter itself
    out=$(cd "$WORK/http" && timeout 60 "$RUN" --eval "$HERE/paging.js" api.w95proj 2>&1)
    case "$out" in "ok "*) ok "API tables a page at a time, five ways; searched, sorted and filtered by the API (${out#ok } checks)" ;;
                   *) bad "API tables a page at a time" "$(echo "$out" | head -20; tail -5 "$WORK/http/mock.err")" ;; esac
    # openapi.js: Project > Import API Description (OpenAPI 3 in YAML, Swagger 2 in JSON)
    { echo "var HERE = \"$HERE\";"; cat "$HERE/openapi.js"; } >"$WORK/http/openapi.js"
    out=$(cd "$WORK/http" && timeout 60 "$RUN" --eval "$WORK/http/openapi.js" api.w95proj 2>&1)
    case "$out" in "ok "*) ok "an OpenAPI or Swagger description, and a Postman collection, read into an API, its secrets and its tables (${out#ok } checks)" ;;
                   *) bad "OpenAPI import" "$(echo "$out" | head -30)" ;; esac
    # imports.js: HAL and JSON:API lists, from a description and from answers; an OpenAPI's servers
    { echo "var HERE = \"$HERE\"; var BASE = \"http://127.0.0.1:$(cat "$WORK/http/port")\";"; cat "$HERE/imports.js"; } >"$WORK/http/imports.js"
    out=$(cd "$WORK/http" && timeout 60 "$RUN" --eval "$WORK/http/imports.js" api.w95proj 2>&1)
    case "$out" in "ok "*) ok "HAL and JSON:API lists (pages from their links, JSON:API's writes), and an OpenAPI's servers to choose from (${out#ok } checks)" ;;
                   *) bad "HAL and JSON:API" "$(echo "$out" | head -30)" ;; esac
    # graphql.js: a GraphQL API's schema (its language, and introspection of mockgraphql.py) read
    # into tables, and those tables used through the queries and mutations it wrote
    python3 "$HERE/mockgraphql.py" "$WORK/http/gqlport" 2>"$WORK/http/gql.err" &
    gqlmock=$!
    for _ in $(seq 40); do [ -s "$WORK/http/gqlport" ] && break; sleep 0.1; done
    { echo "var HERE = \"$HERE\", BASE = \"http://127.0.0.1:$(cat "$WORK/http/gqlport")\";"; cat "$HERE/graphql.js"; } >"$WORK/http/graphql.js"
    out=$(cd "$WORK/http" && timeout 60 "$RUN" --eval "$WORK/http/graphql.js" api.w95proj 2>&1)
    kill $gqlmock 2>/dev/null
    case "$out" in "ok "*) ok "a GraphQL schema read into tables that list, search, add, change and delete through its queries and mutations; Db.graphql (${out#ok } checks)" ;;
                   *) bad "GraphQL import" "$(echo "$out" | head -30; tail -5 "$WORK/http/gql.err")" ;; esac
    # proxy.js: the proxy requests go through (an address, its password, noProxy, none, the computer's)
    python3 "$HERE/mockproxy.py" "$WORK/http/proxyport" &
    proxymock=$!
    for _ in $(seq 40); do [ -s "$WORK/http/proxyport" ] && break; sleep 0.1; done
    proxy="http://127.0.0.1:$(cat "$WORK/http/proxyport")"
    { echo "var PROXY = \"$proxy\", ENV = \"\";"; cat "$HERE/proxy.js"; } >"$WORK/http/proxy.js"
    { echo "var PROXY = \"$proxy\", ENV = \"env\";"; cat "$HERE/proxy.js"; } >"$WORK/http/proxy-env.js"
    out=$(cd "$WORK/http" && env -u http_proxy -u https_proxy -u all_proxy -u HTTP_PROXY -u HTTPS_PROXY -u ALL_PROXY -u no_proxy -u NO_PROXY \
          timeout 60 "$RUN" --eval "$WORK/http/proxy.js" api.w95proj 2>&1)
    out2=$(cd "$WORK/http" && env -u https_proxy -u all_proxy -u no_proxy -u NO_PROXY http_proxy="$proxy" \
          timeout 60 "$RUN" --eval "$WORK/http/proxy-env.js" api.w95proj 2>&1)
    kill $proxymock 2>/dev/null
    case "$out $out2" in "ok "*" ok "*) ok "requests through a proxy: an address, its password, noProxy, none, the computer's (http_proxy)" ;;
                         *) bad "the proxy" "$out $out2" ;; esac
    python3 "$HERE/api-project.py" "$(cat "$WORK/http/port")" "$WORK/http/grid.w95proj" grid
    out=$(cd "$WORK/http" && timeout 60 "$RUN" --test "$HERE/paging-grid.js" grid.w95proj 2>/dev/null)
    echo "$out" | grep -q "7 passed, 0 failed, 0 errors"
    expect_true $? "a DataGrid of it, loaded without waiting (Loading...): a page, More... for the next, a search from the first page again" "$(echo "$out" | grep -v '^\[pass\]')"
    # mocks.js: a test's own answers for the APIs and App.http (Test.mockApi, mockHttp, calls), no server at all
    python3 "$HERE/api-project.py" 1 "$WORK/http/nomock.w95proj" grid
    out=$(cd "$WORK/http" && timeout 60 "$RUN" --test "$HERE/mocks.js" --no-start nomock.w95proj 2>/dev/null)
    echo "$out" | grep -q "7 passed, 0 failed, 0 errors"
    expect_true $? "a test's own answers for the APIs: Test.mockApi, mockHttp, calls (no sign-in, a 501 for what has none)" "$(echo "$out" | grep -v '^\[pass\]')"
    # recorded: the grid's run against the server, its requests (W95APP_NETLOG, as the Studio's
    # Network window has them) made into Test.mockApi lines (netmocks.js: Copy as Test Mocks),
    # and the same test run on them with no server at all
    (cd "$WORK/http" && W95APP_NETLOG=1 timeout 60 "$RUN" --test "$HERE/paging-grid.js" grid.w95proj 2>"$WORK/http/net.log" >/dev/null)
    { echo "var entries = ["; sed -n 's/^@@w95net \(.*\)$/\1,/p' "$WORK/http/net.log"; echo "];";
      cat "$HERE/../../apps/studio/netmocks.js"; echo 'Test.out(mocksText(entries, "apitest", "now").text);'; } >"$WORK/http/record.js"
    (cd "$WORK/http" && timeout 60 "$RUN" --eval "$WORK/http/record.js" nomock.w95proj 2>&1) >"$WORK/http/recorded.js"
    { echo 'Test.open("Main");'; cat "$HERE/paging-grid.js"; } >>"$WORK/http/recorded.js"
    out=$(cd "$WORK/http" && timeout 60 "$RUN" --test "$WORK/http/recorded.js" --no-start nomock.w95proj 2>/dev/null)
    echo "$out" | grep -q "7 passed, 0 failed, 0 errors" && [ "$(grep -c '^Test.mockApi("open", "GET /paged/page?page=[123]&per_page=10"' "$WORK/http/recorded.js")" = 3 ]
    expect_true $? "a run's answers recorded as Test.mockApi lines (by page), and the test passing on them with no server" "$(echo "$out" | grep -v '^\[pass\]'; head -c 600 "$WORK/http/recorded.js")"
    kill $mock 2>/dev/null
else
    echo "SKIP  requests that don't wait (no python3)"
fi

echo "== Starting at login, updates, the installer"
# updates.js: App.startAtLogin / atLogin (autostart entries in folders of its own) and
# App.checkForUpdate; then win95studio --make-installer: its autostart entry, update address
# and tray icon in the package
if command -v python3 >/dev/null; then
    mkdir -p "$WORK/upd/home" "$WORK/upd/sys/autostart"
    python3 "$HERE/mockapi.py" "$WORK/upd/port" 2>/dev/null &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/upd/port" ] && break; sleep 0.1; done
    base="http://127.0.0.1:$(cat "$WORK/upd/port")"
    python3 - "$WORK/upd/upd.w95proj" "$base" "$HERE" <<'PY'
import json, shutil, sys
out, base, here = sys.argv[1:4]
json.dump({"format": 1, "app": {"name": "updtest", "title": "Update Test", "version": "1.9", "startForm": "Main",
                                "updateUrl": base + "/latest?version=2.0"},
           "database": {"driver": "sqlite", "file": "upd.db"}, "tables": [],
           "forms": [{"name": "Main", "width": 200, "height": 100, "props": {"title": "Main"}, "controls": []}],
           "installer": {"folder": "Accessories", "publisher": "Test Person", "startAtLogin": True,
                         "updateUrl": "https://example.com/updtest/latest.json", "icon": "icon.png"}}, open(out, "w"))
PY
    cp "$HERE/../../docs/studio-manual/images/tray-menu.png" "$WORK/upd/icon.png" 2>/dev/null
    runupd() {  # runupd AT_LOGIN [--at-login]
        { echo "var BASE = \"$base\"; var CONFIG = \"$WORK/upd/home\"; var SYSTEM = \"$WORK/upd/sys\"; var AT_LOGIN = $1;"
          cat "$HERE/updates.js"; } >"$WORK/upd/updates.js"
        (cd "$WORK/upd" && XDG_CONFIG_HOME="$WORK/upd/home" XDG_CONFIG_DIRS="$WORK/upd/sys" \
             timeout 60 "$RUN" --eval "$WORK/upd/updates.js" ${2:-} upd.w95proj 2>&1)
    }
    out1=$(runupd false)
    out2=$(runupd true --at-login)
    # an installer's entry for everyone: on; turned off by this user only
    printf '[Desktop Entry]\nType=Application\nName=Update Test\nExec=/usr/lib/updtest/updtest --at-login\n' >"$WORK/upd/sys/autostart/updtest.desktop"
    printf 'Test.out([App.startAtLogin, (App.startAtLogin = false, App.startAtLogin), App.fileInfo("%s").exists].join(" "))\n' \
        "$WORK/upd/home/autostart/updtest.desktop" >"$WORK/upd/sys.js"
    out3=$(cd "$WORK/upd" && XDG_CONFIG_HOME="$WORK/upd/home" XDG_CONFIG_DIRS="$WORK/upd/sys" timeout 60 "$RUN" --eval "$WORK/upd/sys.js" upd.w95proj 2>&1)
    kill $mock 2>/dev/null
    case "$out1$out2" in "ok "*"ok "*) [ "$out3" = "true false true" ] && grep -q '^Hidden=true' "$WORK/upd/home/autostart/updtest.desktop" ;; *) false ;; esac
    expect_true $? "App.startAtLogin (its own entry; the installer's turned off for this user), App.atLogin, App.checkForUpdate" \
        "$(printf '%s\n%s\n%s\n' "$out1" "$out2" "$out3")"
    if command -v dpkg-deb >/dev/null; then
        made=$(cd "$WORK/upd" && timeout 120 "$STUDIO" --make-installer upd.w95proj -o "$WORK/upd/updtest.deb" 2>&1)
        mkdir -p "$WORK/upd/x" && dpkg-deb -x "$WORK/upd/updtest.deb" "$WORK/upd/x" 2>/dev/null
        grep -q '^Exec=/usr/lib/updtest/updtest --at-login$' "$WORK/upd/x/etc/xdg/autostart/updtest.desktop" 2>/dev/null \
            && grep -q '"updateUrl": "https://example.com/updtest/latest.json"' "$WORK/upd/x/usr/lib/updtest/installed.json" 2>/dev/null \
            && [ -s "$WORK/upd/x/usr/lib/updtest/icon.png" ] && [ -x "$WORK/upd/x/usr/lib/updtest/updtest" ]
        expect_true $? "win95studio --make-installer: the program, its autostart entry, where its updates are, its tray icon" \
            "$made $(cd "$WORK/upd/x" 2>/dev/null && find . -type f | head -20)"
    fi
fi

echo "== Offline"
# offline.js: an API table kept on disk, read from there with the API gone, its changes
# queued and sent when another one answers at the address (three runs)
if command -v python3 >/dev/null; then
    mkdir -p "$WORK/offline"
    phase() {  # phase NAME PORT
        python3 "$HERE/api-project.py" "$2" "$WORK/offline/off.w95proj" offline
        { echo "var PHASE = \"$1\";"; cat "$HERE/offline.js"; } >"$WORK/offline/$1.js"
        (cd "$WORK/offline" && W95APP_OFFLINE_DIR="$WORK/offline/kept" timeout 60 "$RUN" --eval "$WORK/offline/$1.js" off.w95proj 2>&1)
    }
    python3 "$HERE/mockapi.py" "$WORK/offline/port1" 2>/dev/null &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/offline/port1" ] && break; sleep 0.1; done
    port=$(cat "$WORK/offline/port1")
    out1=$(phase online "$port")
    kill $mock; wait $mock 2>/dev/null
    out2=$(phase offline "$port")
    python3 "$HERE/mockapi.py" "$WORK/offline/port2" 2>/dev/null &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/offline/port2" ] && break; sleep 0.1; done
    out3=$(phase back "$(cat "$WORK/offline/port2")")
    kill $mock 2>/dev/null
    case "$out1$out2$out3" in "ok "*"ok "*"ok "*) ok "an API table offline: its copy read, changes queued and shown, then sent in order" ;;
        *) bad "an API table offline" "$(printf '%s\n%s\n%s\n' "$out1" "$out2" "$out3" | head -30)" ;; esac
    [ -f "$WORK/offline/kept/People.json" ] && [ ! -f "$WORK/offline/kept/queue.json" ] && [ "$(stat -c %a "$WORK/offline/kept/People.json")" = 600 ]
    expect_true $? "(the copy on disk, for its owner only; the queue gone once sent)"
fi

echo "== Live connections"
# live.js: App.http.events (server-sent events) and App.ws.connect against mocklive.py
if command -v python3 >/dev/null; then
    mkdir -p "$WORK/live"
    python3 "$HERE/mocklive.py" "$WORK/live/port" 2>"$WORK/live/mock.err" &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/live/port" ] && break; sleep 0.1; done
    python3 "$HERE/api-project.py" "$(cat "$WORK/live/port")" "$WORK/live/live.w95proj" grid
    { echo "var BASE = \"http://127.0.0.1:$(cat "$WORK/live/port")\";"; cat "$HERE/live.js"; } >"$WORK/live/live.js"
    out=$(cd "$WORK/live" && W95_SECRET_EXTRA=x timeout 60 "$RUN" --test "$WORK/live/live.js" --no-start live.w95proj 2>/dev/null)
    echo "$out" | grep -q "14 passed, 0 failed, 0 errors"
    expect_true $? "server-sent events and WebSockets: JSON both ways, a kind of event of its own, connected again after a drop" "$(echo "$out" | grep -v '^\[pass\]'; tail -5 "$WORK/live/mock.err")"
    kill $mock 2>/dev/null
fi

echo "== AI chat"
# mockclaude.py: Anthropic's Messages API, streamed, from a script; aichat.w95proj's load event
# sends one message after another to its AIChat: tools (the app's records and forms, its own),
# Stop part way through a turn, a tool's input that isn't JSON or doesn't fit, a fallback part way, a refusal, a 529 retried,
# max_tokens, an error mid-stream (aichat.expected: what it logs); then a wrong key, and none.
# aichat-requests.py checks what was sent.
if command -v python3 >/dev/null; then
    mkdir "$WORK/chat"; cp "$HERE/aichat.w95proj" "$WORK/chat/"
    python3 "$HERE/mockclaude.py" "$WORK/chat/port" "$WORK/chat/requests.log" 2>"$WORK/chat/mock.err" &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/chat/port" ] && break; sleep 0.1; done
    ( cd "$WORK/chat" && env -u ANTHROPIC_API_KEY ANTHROPIC_BASE_URL="http://127.0.0.1:$(cat port)" TEST_CLAUDE_KEY=test-key \
          XDG_DATA_HOME="$WORK/chat/data" timeout 90 "$RUN" aichat.w95proj >run.out 2>&1 )
    kill $mock 2>/dev/null
    got=$(sed -n 's/^qml: T //p' "$WORK/chat/run.out")
    [ "$got" = "$(cat "$HERE/aichat.expected")" ]
    expect_true $? "a conversation with Claude: answers streamed, tools run (records, the form, the app's own), errors told back, refusals and failures" \
        "$(diff "$HERE/aichat.expected" <(echo "$got"); grep -v '^qml: T ' "$WORK/chat/run.out" | head -5; tail -5 "$WORK/chat/mock.err")"
    [ -z "$(grep -v '^qml: T ' "$WORK/chat/run.out")" ]; expect_true $? "and no QML warnings" "$(grep -v '^qml: T ' "$WORK/chat/run.out" | head -5)"
    out=$(python3 "$HERE/aichat-requests.py" "$WORK/chat/requests.log" 2>&1)
    case "$out" in "ok "*) ok "what was sent is the Messages API's: headers, fields, thinking sent back signed, each tool call answered (${out#ok } checks)" ;;
                   *) bad "what the chat sent" "$(echo "$out" | head -20)" ;; esac
    # the project's key (Project > Properties: "ai"), wrong, then none at all: told, and nothing sent
    for kind in wrong none; do
        python3 - "$HERE/aichat.w95proj" "$WORK/chat/$kind.w95proj" "$kind" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
f = p["forms"][0]
f["code"]["general"] = f["code"]["general"].replace(f["code"]["general"].split("property var steps: ")[1].split("\n")[0], '["hello"]')
if sys.argv[3] == "wrong":
    p["ai"] = {"apiKey": "wrong"}
else:
    del p["ai"]
json.dump(p, open(sys.argv[2], "w"))
PY
        before=$(wc -l <"$WORK/chat/requests.log")
        python3 "$HERE/mockclaude.py" "$WORK/chat/port2" "$WORK/chat/requests.log" 2>>"$WORK/chat/mock.err" &
        mock=$!
        for _ in $(seq 40); do [ -s "$WORK/chat/port2" ] && break; sleep 0.1; done
        ( cd "$WORK/chat" && env -u ANTHROPIC_API_KEY ANTHROPIC_BASE_URL="http://127.0.0.1:$(cat port2)" \
              timeout 60 "$RUN" "$kind.w95proj" >"$kind.out" 2>&1 )
        kill $mock 2>/dev/null; rm -f "$WORK/chat/port2"
        sent=$(( $(wc -l <"$WORK/chat/requests.log") - before ))
        if [ "$kind" = wrong ]; then
            grep -q "^qml: T failed The API key wasn't accepted" "$WORK/chat/$kind.out" && [ "$sent" = 1 ]
            expect_true $? "a wrong key in the project's properties: the chat says it wasn't accepted" "$(cat "$WORK/chat/$kind.out") ($sent sent)"
        else
            grep -q "^qml: T failed This app has no Anthropic API key: it's set in Wayland Studio's Project > Properties" "$WORK/chat/$kind.out" && [ "$sent" = 0 ]
            expect_true $? "no key at all: the chat says where it's set, and sends nothing (it never asks for one)" "$(cat "$WORK/chat/$kind.out") ($sent sent)"
        fi
    done
    # ai.js: App.ai.ask (text, answers fitting a schema, asked again when they don't), App.ai.check
    python3 "$HERE/mockclaude.py" "$WORK/chat/port3" "$WORK/chat/ask.log" 2>>"$WORK/chat/mock.err" &
    mock=$!
    for _ in $(seq 40); do [ -s "$WORK/chat/port3" ] && break; sleep 0.1; done
    out=$(cd "$WORK/chat" && env ANTHROPIC_BASE_URL="http://127.0.0.1:$(cat port3)" ANTHROPIC_API_KEY=test-key \
              timeout 60 "$RUN" --eval "$HERE/ai.js" aichat.w95proj 2>&1)
    kill $mock 2>/dev/null
    # (the form opened for fillFromText runs the chat's own script too: its lines aren't these)
    res=$(echo "$out" | grep -E '^(ok [0-9]+|[0-9]+ problems)$' | tail -1)
    case "$res" in "ok "*) ok "App.ai.ask: an answer as text, or as data fitting a schema (asked again once when it doesn't); App.ai.check; App.ai.stream; a form filled from text (${res#ok } checks)" ;;
                   *) bad "App.ai.ask" "$(echo "$out" | grep -v '^qml: T' | head -20)" ;; esac
else
    echo "SKIP  AI chat (no python3)"
fi

echo "== On the desktop: notifications, the tray, addresses"
# desktop.js (--test): App.notify, App.tray, App.onUrl as a test run says them; the address it was started with
mkdir -p "$WORK/desk" && cp "$HERE/desktop.w95proj" "$WORK/desk/"
out=$(cd "$WORK/desk" && timeout 60 "$RUN" --test "$HERE/desktop.js" --url deskapp://start/1 desktop.w95proj 2>&1)
echo "$out" | grep -q "9 passed, 0 failed, 0 errors" && echo "$out" | grep -q '^\[notification\] Backup done: 12 files copied.  (Open / Later)$' \
    && echo "$out" | grep -q '^\[tray\] Desk App is running (menu: Open / - / Quit)$'
expect_true $? "notifications and their buttons, a tray icon and its menu, the app's own addresses (in a test run)" "$(echo "$out" | grep -v '^\[pass\]' | head -20)"

echo "== The code window's completion"
# apps/studio/codeassist.js (without its .pragma line) and assist.js's checks, in the runner's engine
{ tail -n +2 "$HERE/../../apps/studio/codeassist.js"; cat "$HERE/assist.js"; } >"$WORK/assist.js"
out=$(cd "$WORK/orm" && "$RUN" --eval "$WORK/assist.js" contacts.w95proj 2>&1)
case "$out" in "ok "*) ok "what's offered after form., Db.select(\", an element's name., a few letters... (${out#ok } checks)" ;;
               *) bad "what the code window offers to complete" "$(echo "$out" | head -20)" ;; esac

echo "== A table that grows"
# the same project with a field and a table more: the database is brought
# up to it, and what was there stays
mkdir "$WORK/grow"
python3 - "$HERE/contacts.w95proj" "$WORK/grow" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
json.dump(p, open(sys.argv[2] + "/v1.w95proj", "w"))
p["tables"][0]["fields"].append({"name": "City", "type": "text", "default": "Springfield"})
p["tables"].append({"name": "Notes", "fields": [{"name": "Body", "type": "memo", "required": True}]})
del p["tables"][1]["fields"][2]   # Phone: gone from the project
json.dump(p, open(sys.argv[2] + "/v2.w95proj", "w"))
PY
cat >"$WORK/grow/one.js" <<'JS'
Test.out(Db.insert("Companies", { Name: "Acme" }).ok);
Test.out(Db.insert("Contacts", { Name: "Ada", Phone: "555 0100" }).ok);
JS
cat >"$WORK/grow/two.js" <<'JS'
Test.out(JSON.stringify(Db.schemaPlan().actions));
var row = Db.get("Companies", 1);
Test.out(row.Name + " " + row.City);
Test.out(Db.insert("Companies", { Name: "Bolt" }).ok + " " + Db.get("Companies", 2).City);
Test.out(Db.insert("Notes", { Body: "" }).errors.Body);
Test.out(Db.insert("Notes", { Body: "kept" }).ok);
Test.out(Db.get("Contacts", 1).Name + " " + Db.get("Contacts", 1).Phone);
Test.out(JSON.stringify(Db.schemaPlan().notes));
JS
( cd "$WORK/grow" && cp v1.w95proj contacts.w95proj && "$RUN" --eval one.js contacts.w95proj >one.out 2>&1
  cp v2.w95proj contacts.w95proj && "$RUN" --eval two.js contacts.w95proj >two.out 2>&1 )
[ "$(cat "$WORK/grow/one.out")" = "true
true" ]; expect_true $? "records go into the first version" "$(cat "$WORK/grow/one.out")"
want='[]
Acme null
true Springfield
Body is required.
true
Ada undefined
["Contacts.Phone is in the database but not in the project (left as it is)."]'
[ "$(cat "$WORK/grow/two.out")" = "$want" ]
expect_true $? "a new field and a new table are added when the app starts, old records stay, a dropped field is left alone" "$(cat "$WORK/grow/two.out")"
sqlite3 "$WORK/grow/contacts.db" "select Phone from Contacts" 2>/dev/null | grep -q "555 0100"
expect_true $? "(the dropped field's data is still in the database)" "$(sqlite3 "$WORK/grow/contacts.db" .schema 2>&1 | head -5)"

echo "== The compiler"
out=$("$RUN" --check "$HERE/contacts.w95proj" 2>&1); expect_true $? "the sample project has no problems" "$out"
out=$("$RUN" --qml "$HERE/contacts.w95proj" About 2>&1)
echo "$out" | grep -q '^AppForm {' && echo "$out" | grep -q 'title: "About Contacts"' && echo "$out" | grep -q 'backColor: "#008080"' \
    && echo "$out" | grep -q 'id: okButton' && echo "$out" | grep -q 'onClicked: {' && echo "$out" | grep -q '        form.close();' \
    && echo "$out" | grep -q 'fontSize: 13' && echo "$out" | grep -q 'text: "Contacts 1.0\\nMade in Wayland Studio"'
expect_true $? "a form compiles to an AppForm: its properties, its elements, their code as handlers" "$out"
echo "$out" | grep -q 'visible: true\|enabled: true\|wordWrap: false'; [ $? -ne 0 ]
expect_true $? "(properties left at their defaults aren't written)" "$out"

# what's wrong with a broken project, by form, element and the event's own line
python3 - "$HERE/contacts.w95proj" "$WORK/bad.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
main = p["forms"][0]
for c in main["controls"]:
    if c["name"] == "newButton":
        c["events"]["clicked"] = "form.newRecord();\nif (x {\n  y();"
    if c["name"] == "aboutButton":
        c["name"] = "About Button"
main["controls"].append({"type": "Gauge", "name": "gauge1", "x": 0, "y": 0, "width": 10, "height": 10})
main["controls"].append({"type": "Label", "name": "label1", "x": 0, "y": 0, "width": 10, "height": 10})
main["controls"].append({"type": "Label", "name": "Total", "x": 0, "y": 0, "width": 10, "height": 10})
main["controls"].append({"type": "Image", "name": "pic", "x": 0, "y": 0, "width": 10, "height": 10, "props": {"picture": "missing.png"}})
p["app"]["startForm"] = "Nowhere"
json.dump(p, open(sys.argv[2], "w"))
PY
out=$("$RUN" --check "$WORK/bad.w95proj" 2>&1); [ $? -eq 1 ]; expect_true $? "a broken project fails the check" "$out"
for want in "Main, About Button: Names start with a letter" "Main, gauge1: there is no element called Gauge" \
            "Main, label1: two elements have this name" "Main, Total: An element's name starts with a small letter" \
            "Main, pic: the picture missing.png can't be read" "The startup form, Nowhere, isn't in the project." \
            "Main, newButton.clicked, line 2: "; do
    echo "$out" | grep -qF "$want"; expect_true $? "it says: $want..." "$out"
done
"$RUN" --build "$WORK/bad.w95proj" -o "$WORK/bad" >/dev/null 2>&1; [ $? -ne 0 ] && [ ! -e "$WORK/bad" ]
expect_true $? "and no program is made from it"

# one of every element, every property set and every event with code
python3 - "$HERE/../../apps/studio/runtime/elements.json" "$WORK/all.w95proj" <<'PY'
import json, sys
reg = json.load(open(sys.argv[1]))
def value(p):
    t = p["type"]
    if t == "bool": return not p["default"]
    if t in ("int", "real"): return 3
    if t == "color": return "#336699"
    if t == "font": return "DejaVu Sans"
    if t == "enum": return p["values"][-1]
    if t == "list": return ["one", "two \"quoted\""]
    if t == "field": return "Name"
    if t == "table": return "Things"
    if t == "image": return ""
    if t == "timezone": return "Europe/London"
    if t == "media": return "https://example.com/song.mp3"
    if t == "icon": return "save"
    # (another element: the one of that type this form has)
    if t == "element": return [e["prefix"] + "1" for e in reg["elements"] if e["type"] in p["of"].split("|")][0]
    if t == "graph": return {"type": "Pie", "title": "it's \"quoted\"", "table": "Things", "labelField": "Name",
                             "series": [{"field": "", "aggregate": "count"}], "sort": "valueDesc", "limit": 3}
    if t == "menu": return [{"text": "&File \"x\"", "name": "fileMenu", "items": [
        {"text": "&Open", "name": "fileOpen", "shortcut": "Ctrl+O", "action": "openForm", "form": "Everything"},
        {"separator": True}, {"text": "E&xit", "name": "fileExit", "action": "quit", "checked": True, "enabled": False}]}]
    if t == "toolbar": return [{"text": "Save", "name": "saveButton", "glyph": "✔", "icon": "save", "toolTip": "it's \"saved\"", "action": "save"},
                               {"separator": True}, {"text": "Next", "name": "nextButton", "action": "next"}]
    return "text with \"quotes\"\nand a line"
controls = []
for i, e in enumerate(reg["elements"]):
    props = e["props"] + sum((reg[s] for s in e["sets"]), []) + reg["common"]
    controls.append({"type": e["type"], "name": e["prefix"] + "1", "x": 8, "y": 8 + i * 30, "width": e["size"][0], "height": e["size"][1],
                     "props": {p["name"]: 1 if p["name"] == "tabPage" else value(p) for p in props
                               if not (p["name"] in ("tabControl", "tabPage") and (e.get("dock") or e["type"] == "TabControl"))},
                     "events": {ev["name"]: "console.log(\"%s\");" % ev["name"] for ev in e["events"]}})
form = {"name": "Everything", "width": 400, "height": 400,
        "props": {p["name"]: value(p) for p in reg["form"]["props"]},
        "code": {ev["name"]: "console.log(\"%s\");" % ev["name"] for ev in reg["form"]["events"]},
        "controls": controls}
form["code"]["general"] = "property int count: 0\nfunction bump() { count += 1; }"
json.dump({"format": 1, "app": {"name": "everything", "startForm": "Everything"},
           "database": {"driver": "sqlite", "file": "all.db"},
           "tables": [{"name": "Things", "fields": [{"name": "Name", "type": "text"}]}], "forms": [form]}, open(sys.argv[2], "w"))
print(len(controls))
PY
out=$("$RUN" --check "$WORK/all.w95proj" 2>&1)
expect_true $? "one of every element in elements.json, every property set and every event with code, compiles" "$out"

echo "== Date and time pickers"
# pickers.w95proj: its load event sets, steps, reads and saves three DateTimePickers
mkdir "$WORK/pickers"; cp "$HERE/pickers.w95proj" "$WORK/pickers/"
( cd "$WORK/pickers" && timeout 30 "$RUN" pickers.w95proj >run.out 2>&1 )
got=$(sed -n 's/^qml: T //p' "$WORK/pickers/run.out")
want='formats  | 9:00 AM
set 2025-03-04 04/03/2025 field 2025-03-04 changed 1
today true
read 2025-03-04 2025-03-04 |
earliest 2025-01-01 allowed false true
latest time 17:00:00 5:00 PM
earliest time 09:00:00
step 12:15:00
zone true true back true
calendar kept 2025-06-01T12:00:00
date true 12
save true ["2025-03-04","09:15:00","2025-06-01T12:00:00"]
new record: blank "" default true
cleared "" null
two-digit years 2026-10-08 1999-01-02
what shows is not read again 2026-10-08'
[ "$got" = "$want" ]
expect_true $? "DateTimePickers: formats, a field's value both ways, EarliestDate/LatestTime, MinuteStep, typed text, a TimeZone, saved" \
    "$(diff <(echo "$want") <(echo "$got"); grep -v '^qml: T ' "$WORK/pickers/run.out" | head -5)"
[ -z "$(grep -v '^qml: T ' "$WORK/pickers/run.out")" ]; expect_true $? "and no QML warnings" "$(grep -v '^qml: T ' "$WORK/pickers/run.out" | head -5)"

echo "== form.reset()"
# reset.w95proj: everything changed and a save refused, then reset(); and a form without a table
mkdir "$WORK/reset"; cp "$HERE/reset.w95proj" "$WORK/reset/"
( cd "$WORK/reset" && timeout 30 "$RUN" reset.w95proj >run.out 2>&1 )
got=$(sed -n 's/^qml: T //p' "$WORK/reset/run.out")
start='{"name":"","qty":"1","note":"hello","check":true,"done":false,"opt":[false,true],"combo":1,"list":-1,"day":"2030-01-01","record":{"Name":null,"Qty":1,"Done":false},"isNew":true,"errors":0}'
want="start $start
save false
changed {\"name\":\"Widget\",\"qty\":\"0\",\"note\":\"changed\",\"check\":false,\"done\":true,\"opt\":[true,false],\"combo\":2,\"list\":0,\"day\":\"2031-05-05\",\"record\":{\"Name\":\"Widget\",\"Qty\":\"0\",\"Done\":true},\"isNew\":true,\"errors\":1}
reset $start
save again true 1
after a saved one $start
no table [\"start\",false,false]"
[ "$got" = "$want" ]
expect_true $? "form.reset(): a new record of the defaults, no errors, the other elements as designed (with a table or without)" \
    "$(diff <(echo "$want") <(echo "$got"); grep -v '^qml: T ' "$WORK/reset/run.out" | head -5)"

echo "== Graphs"
# graphs.w95proj: a Sales table and a graph of each type and kind of data (grouped and summed,
# counted, dates by month, a filter, sorted and cut to the first two, from code, nothing at all),
# read again when the table changes; then what's drawn where (graphs.expected), and pictures
mkdir "$WORK/graphs"; cp "$HERE/graphs.w95proj" "$WORK/graphs/"
( cd "$WORK/graphs" && timeout 30 "$RUN" graphs.w95proj >run.out 2>&1 )
got=$(sed -n 's/^qml: T //p' "$WORK/graphs/run.out")
[ "$got" = "$(cat "$HERE/graphs.expected")" ]
expect_true $? "Graphs: a table's records grouped, summed, counted, by month, filtered, sorted, the first two; from code; read again on a change" \
    "$(diff "$HERE/graphs.expected" <(echo "$got"); grep -v '^qml: T ' "$WORK/graphs/run.out" | head -5)"
[ -z "$(grep -v '^qml: T ' "$WORK/graphs/run.out")" ]; expect_true $? "and no QML warnings" "$(grep -v '^qml: T ' "$WORK/graphs/run.out" | head -5)"
px() { magick "$WORK/graphs/$1" -format "%[hex:p{$2,$3}]" info: 2>/dev/null | cut -c1-6; }
[ "$(px byRegion.png 45 200)" = 000080 ] && [ "$(px top2.png 175 95)" = 9999FF ] && [ "$(px top2.png 120 150)" = 993366 ]
expect_true $? "drawn: the first bar where itemAt says (navy, Bright), the pie's two slices (Windows colors)" \
    "$(px byRegion.png 45 200) $(px top2.png 175 95) $(px top2.png 120 150)"
# no BackColor or PlotColor: the desktop's (a dialog's grey around it, a list's white behind the bars)
[ "$(px byRegion.png 2 2)" = C0C0C0 ] && [ "$(px byRegion.png 200 30)" = FFFFFF ]
expect_true $? "drawn in the desktop's colors: grey around it, white behind the bars" \
    "corner $(px byRegion.png 2 2), plot $(px byRegion.png 200 30)"
python3 - "$HERE/graphs.w95proj" "$WORK/graphs/broken.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
c = p["forms"][0]["controls"]
c[0]["props"]["graph"]["table"] = "Nope"
c[1]["props"]["graph"]["labelField"] = "Area"
c[1]["props"]["graph"]["series"] = [{"field": "Price", "aggregate": "sum"}]
json.dump(p, open(sys.argv[2], "w"))
PY
out=$("$RUN" --check "$WORK/graphs/broken.w95proj" 2>&1)
echo "$out" | grep -q "byRegion: its graph reads Nope, which isn't in the project" \
    && echo "$out" | grep -q "top2: its graph uses Area, which isn't a field of Sales" \
    && echo "$out" | grep -q "top2: its graph uses Price, which isn't a field of Sales"
expect_true $? "Check for Problems: a graph of a table, or a field, that isn't there" "$out"

echo "== Stock graphs"
# stocks.w95proj: trades (put in out of order, two symbols) made into a candle a minute, daily
# bars made into weeks with an SMA, a bar for each record, no Close field; from code, trades as
# they happen (the same minute: the same bar) and whole bars, keeping the last two; then what's
# drawn: the first candle went down (black), the second up (white)
mkdir "$WORK/stocks"; cp "$HERE/stocks.w95proj" "$WORK/stocks/"
( cd "$WORK/stocks" && timeout 30 "$RUN" stocks.w95proj >run.out 2>&1 )
got=$(sed -n 's/^qml: T //p' "$WORK/stocks/run.out")
[ "$got" = "$(cat "$HERE/stocks.expected")" ]
expect_true $? "Stock graphs: trades into minute candles, days into weeks, an SMA, a bar a record, ticks and bars from code" \
    "$(diff "$HERE/stocks.expected" <(echo "$got"); grep -v '^qml: T ' "$WORK/stocks/run.out" | head -5)"
[ -z "$(grep -v '^qml: T ' "$WORK/stocks/run.out")" ]; expect_true $? "and no QML warnings" "$(grep -v '^qml: T ' "$WORK/stocks/run.out" | head -5)"
# (how many of a color down a candle's body, inside the prices' pane)
column() { magick "$WORK/stocks/byMinute.png" -crop "1x130+$1+20" +repage -format %c histogram:info:- 2>/dev/null \
               | grep -i "#$2" | awk '{print $1}' | tr -d :; }
read -r m1 m2 _ <<<"$(sed -n 's/^qml: T middles //p' "$WORK/stocks/run.out")"
down=$(column $((m1 - 10)) 000000FF); up=$(column $((m2 - 10)) FFFFFFFF)
[ "${down:-0}" -ge 20 ] && [ "${up:-0}" -ge 20 ] && [ -z "$(column $((m1 - 10)) FFFFFFFF)" ]
expect_true $? "drawn: the candle that went down is black, the one that went up white" "down $down up $up"
[ "$(column $((m1 - 10)) C0C0C0FF)" -ge 5 ] && [ -z "$(column $((m1 - 10)) FFFFFFFF)" ]
expect_true $? "its PlotColor (#c0c0c0) behind the candles" "grey $(column $((m1 - 10)) C0C0C0FF)"
python3 - "$HERE/stocks.w95proj" "$WORK/stocks/broken.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["forms"][0]["controls"][1]["props"]["graph"]["highField"] = "Peak"
json.dump(p, open(sys.argv[2], "w"))
PY
out=$("$RUN" --check "$WORK/stocks/broken.w95proj" 2>&1)
echo "$out" | grep -q "weekly: its graph uses Peak, which isn't a field of Bars"
expect_true $? "Check for Problems: a stock graph's field that isn't there" "$out"

echo "== Graph95's stock graphs"
# tst_graph95_stock.qml: Graph95 on its own (qmltestrunner): the indicators' numbers, a bar's
# tip, tick() and addBar(), the wheel, dragging, a double-click, every stock type drawn
QMLTEST=$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)
if [ -x "$QMLTEST" ]; then
    mkdir -p "$WORK/g95/Win95Ui"
    ln -s "$HERE/../../apps/common/Graph95.qml" "$WORK/g95/Win95Ui/Graph95.qml"
    printf 'module Win95Ui\nGraph95 1.0 Graph95.qml\n' >"$WORK/g95/Win95Ui/qmldir"
    out=$("$QMLTEST" -import "$WORK/g95" -input "$HERE/tst_graph95_stock.qml" 2>&1)
    echo "$out" | grep -q "^Totals: 3 passed, 0 failed"
    expect_true $? "SMA, EMA, Bollinger, RSI, MACD, Stochastic, Volume; a bar's tip; ticks into bars, keeping maxBars; zoom, scroll, back to the latest" \
        "$(echo "$out" | grep -E 'FAIL|Actual|Expected|Loc' | head -8)"
else
    echo "SKIP  no qmltestrunner"
fi

echo "== Sound and video"
# media.w95proj: a MediaPlayer for each kind of file (tests/studio/make-media.sh makes them),
# each played to its end in turn, then a file that can't be played; from the project, then
# as a program away from it (its files inside it, unpacked to its cache)
if command -v ffmpeg >/dev/null; then
    mkdir "$WORK/media"; cp "$HERE/media.w95proj" "$WORK/media/"
    "$HERE/make-media.sh" "$WORK/media/media"
    want='mp3Player started video false audio true length true
mp3Player finished
wavPlayer started video false audio true length true
wavPlayer finished
flacPlayer started video false audio true length true
flacPlayer finished
oggPlayer started video false audio true length true
oggPlayer finished
m4aPlayer started video false audio true length true
m4aPlayer finished
mp4Player started video true audio true length true
mp4Player finished
webmPlayer started video true audio true length true
webmPlayer finished
badPlayer failed true
urls true true embedded true
cleared ""'
    ( cd "$WORK/media" && XDG_CACHE_HOME="$WORK/media/cache" timeout 60 "$RUN" media.w95proj >run.out 2>&1 )
    got=$(sed -n 's/^qml: T //p' "$WORK/media/run.out")
    [ "$got" = "$want" ]
    expect_true $? "MediaPlayer: MP3, WAV, FLAC, OGG, M4A, MP4 (H.264), WebM (VP9) play to the end; a broken file says so" \
        "$(diff <(echo "$want") <(echo "$got"); grep -iv '^qml: T \|ffmpeg\|vdpau\|mp3' "$WORK/media/run.out" | head -5)"
    "$RUN" --build "$WORK/media/media.w95proj" -o "$WORK/media/program" >/dev/null 2>&1
    ( cd / && XDG_CACHE_HOME="$WORK/media/away/cache" W95APP_DATA_DIR="$WORK/media/data" timeout 60 "$WORK/media/program" >"$WORK/media/program.out" 2>&1 )
    [ "$(sed -n 's/^qml: T //p' "$WORK/media/program.out")" = "$want" ] && [ -s "$WORK/media/away/cache/mediatest/media/tone.flac" ]
    expect_true $? "and as a program away from its project: the files inside it, unpacked to its cache" \
        "$(sed -n 's/^qml: T //p' "$WORK/media/program.out" | head -5; ls -R "$WORK/media/away/cache" 2>&1 | head)"
else
    echo "SKIP  sound and video (no ffmpeg to make them)"
fi

echo "== The ProgressBar"
mkdir "$WORK/progress"
python3 "$HERE/progress.py" "$WORK/progress"
out=$(cd "$WORK/progress" && timeout 60 "$RUN" progress.w95proj 2>&1 | sed -n 's/^qml: T //p')
want='starts 40 0 0
3 of 12 25
past the end 100
before the start 0
fraction 25.5
bound 70
reset 0 10 true'
[ "$out" = "$want" ]; expect_true $? "its percent from Min, Max and Value, a DataField, form.reset()" "$(diff <(echo "$want") <(echo "$out"))"

echo "== Anchors"
mkdir "$WORK/anchors"
python3 "$HERE/anchors.py" "$WORK/anchors"
out=$(cd "$WORK/anchors" && timeout 60 "$RUN" anchors.w95proj 2>&1 | sed -n 's/^qml: T //p')
want='bigger: menu1 0,0,600,20 | still 8,28,80,17 | middle 260,28,80,17 | leftList 8,52,286,300 | rightList 306,52,286,300 | okButton 512,368,80,24
back: menu1 0,0,400,20 | still 8,28,80,17 | middle 160,28,80,17 | leftList 8,52,188,200 | rightList 204,52,188,200 | okButton 312,268,80,24
moved by code: menu1 0,0,500,20 | still 8,28,80,17 | middle 210,28,80,17 | leftList 8,52,237,200 | rightList 255,52,237,200 | okButton 402,268,80,24
smaller: menu1 0,0,300,20 | still 8,28,80,17 | middle 110,28,80,17 | leftList 8,52,139,200 | rightList 153,52,139,200 | okButton 302,268,80,24'
[ "$out" = "$want" ]; expect_true $? "each anchor as the form is resized, back to where it was, and after code moved one" "$(diff <(echo "$want") <(echo "$out"))"

echo "== Shared Code"
mkdir "$WORK/shared"
python3 "$HERE/shared.py" "$WORK/shared"
out=$(cd "$WORK/shared" && timeout 60 "$RUN" shared.w95proj 2>&1 | sed -n 's/^qml: T //p; /ReferenceError/p')
want='first 1:05 Hello shared
second Hello its own
visits 2 First,Second 2 0:05
set 10
Shared Code, line 6: ReferenceError: nothingHere is not defined'
[ "$out" = "$want" ]; expect_true $? "every form's code calls it by name and shares its properties; a form's own comes first; its errors say where" "$(diff <(echo "$want") <(echo "$out"))"
out=$("$RUN" --check "$WORK/shared/broken.w95proj" 2>&1)
code=$?; echo "$out" | grep -q '^Shared Code, line 2: ' && [ $code -ne 0 ]; expect_true $? "a mistake in it is found by Check for Problems, once" "$out"

echo "== The TabControl"
mkdir "$WORK/tabcontrol"
python3 "$HERE/tabcontrol.py" "$WORK/tabcontrol"
out=$(cd "$WORK/tabcontrol" && timeout 60 "$RUN" --test tabcontrol.test.js tabcontrol.w95proj 2>&1); code=$?
expect_true $code "pages, a page in a page, option buttons, anchors, what's wrong shown, form.reset()" "$(grep -v "^\[pass" <<<"$out")"
got=$(sed -n 's/.*T \(changed\|deep\)/\1/p' <<<"$out" | tr '\n' ',')
[ "$got" = "changed to 1 Colors,deep clicked," ]; expect_true $? "changed when a person chooses a page, not when code does" "$got"
sed 's/"tabPage": 1/"tabPage": 5/' "$WORK/tabcontrol/tabcontrol.w95proj" | python3 -c 'import json, sys
p = json.load(sys.stdin); p["forms"][0]["controls"][0]["props"]["tabControl"] = "nobody"; json.dump(p, sys.stdout)' >"$WORK/tabcontrol/bad.w95proj"
out=$(timeout 60 "$RUN" --check "$WORK/tabcontrol/bad.w95proj" 2>&1)
grep -q "TabPage is 5, but tabs1 has pages 0 to 1" <<<"$out" && grep -q "TabControl nobody isn't an element" <<<"$out"
expect_true $? "--check finds a page and a TabControl that aren't there" "$out"

echo "== The TreeView, the NumberBox and the StatusBar"
mkdir "$WORK/morelements"
python3 "$HERE/morelements.py" "$WORK/morelements"
out=$(cd "$WORK/morelements" && timeout 60 "$RUN" --test morelements.test.js morelements.w95proj 2>&1); code=$?
expect_true $code "trees of a table, of code's nodes and of typed ones; numbers stepped, typed and empty; a status bar's panels" "$(grep -v "^\[pass" <<<"$out")"
got=$(sed -n 's/.*T \(chose\|opening\|rate\|panel\)/\1/p' <<<"$out" | tr '\n' ',')
[ "$got" = "chose Queen > Jazz > Bicycle Race #2,chose Queen,opening Home,rate 288,rate 32,rate 320,panel 2," ]
expect_true $? "their events" "$got"

echo "== Printing: a DataGrid, and reports"
mkdir "$WORK/reports"
python3 "$HERE/reports.py" "$WORK/reports"
out=$(cd "$WORK/reports" && timeout 60 "$RUN" --test reports.test.js reports.w95proj 2>&1); code=$?
expect_true $code "a DataGrid's rows and a table's into PDFs, in groups, a page of one, Print from a menu, and what can't be" "$(grep -v "^\[pass" <<<"$out")"
[ ! -e "$WORK/reports/none.pdf" ]; expect_true $? "no file for a page there isn't"
if command -v pdftotext >/dev/null; then
    page() { (cd "$WORK/reports" && pdftotext -layout "$@" - | tr -d '\f' | tr -s ' ' | sed 's/^ //'); }
    all=$(page register.pdf); last=$(page -f 3 -l 3 register.pdf)
    [ "$(grep -c "^2026-" <<<"$all")" = 120 ] && [ "$(grep -c "^Day Payee Kind Amount Notes" <<<"$all")" = 3 ] && grep -q '^Total 120 \$10,811.00' <<<"$last" \
        && grep -q "Page 3 of 3" <<<"$last"
    expect_true $? "every row, the headings on each page, the summary and the pages' numbers" "$(head -5 <<<"$all"; tail -8 <<<"$last")"
    got=$(page groups.pdf | grep -E "^(Rent|Food|Car|40|120) ?" | tr '\n' ',')
    [ "$(grep -o "[A-Z][a-z]*,40" <<<"$got" | wc -l)" = 3 ] && [ "$(page groups.pdf | grep -cE "^40 ")" = 3 ] && [ "$(page groups.pdf | grep -cE "^(Rent|Food|Car)$")" = 3 ]
    expect_true $? "in groups: each one's name, and its totals" "$got"
    page rows.pdf | grep -q "^Total 13.5"; expect_true $? "code's own rows, with their total" "$(page rows.pdf)"
else
    echo "SKIP  what's in the PDFs (no pdftotext)"
fi

echo "== Files, timers, sliders, song tags, the visualizer, column widths"
# newelements.py: App's file boxes (answered by code), listFiles, fileInfo, readTags; a Timer;
# Sliders; a MediaPlayer's tags and its loaded and positionChanged events; a Visualizer of
# it (muted); a DataGrid's column widths. (Some come in any order: compared sorted.)
if command -v ffmpeg >/dev/null; then
    mkdir "$WORK/newel"
    ffmpeg -hide_banner -loglevel error -y -f lavfi -i "sine=frequency=1000:duration=6" -metadata title="Test Tone" \
        -metadata artist="The Testers" -metadata album="Tones" -metadata track=3 -metadata genre=Noise -c:a libmp3lame "$WORK/newel/tone.mp3"
    python3 "$HERE/newelements.py" "$WORK/newel" "$WORK/newel/tone.mp3"
    want='bound slider 70
box Add Songs | open multiple true filters [{"label":"Music (*.mp3 *.flac)","patterns":["*.mp3","*.flac"]},{"label":"All Files (*.*)","patterns":["*"]}]
chose ["a/2.mp3","a/10.mp3"]
fallen true
files ["a/2.mp3","a/10.mp3","b/1.flac"]
files flat 2 none 0
folder []
grid [200,126,50]
info true true 10.mp3 10 mp3 home true
loaded Test Tone 6
one b/1.flac
player tags The Testers|Tones|3|Noise
position moves
save list.m3u
slider 40 vslider 7
stopped false
tags missing false There'"'"'s no such file.
tags text false true
tags true Test Tone|The Testers|Tones|3|Noise|6
timer 3 running true
vis 16 moving true wave 64 playing true'
    ( cd "$WORK/newel" && XDG_CACHE_HOME="$WORK/newel/cache" timeout 60 "$RUN" newelements.w95proj >run.out 2>&1 )
    got=$(sed -n 's/^qml: T //p' "$WORK/newel/run.out" | LC_ALL=C sort)
    [ "$got" = "$(echo "$want" | LC_ALL=C sort)" ]
    expect_true $? "the file boxes, listFiles, fileInfo, readTags, a Timer, Sliders, a MediaPlayer's tags and events, a Visualizer, column widths" \
        "$(diff <(echo "$want" | LC_ALL=C sort) <(echo "$got"); grep -iv '^qml: T \|ffmpeg\|vdpau\|mp3' "$WORK/newel/run.out" | head -5)"
    ! grep -q 'Binding loop\|TypeError\|ReferenceError' "$WORK/newel/run.out"
    expect_true $? "and no QML warnings" "$(grep 'Binding loop\|TypeError\|ReferenceError' "$WORK/newel/run.out" | head -3)"
else
    echo "SKIP  files, timers, sliders, tags, the visualizer (no ffmpeg to make a sound)"
fi

echo "== The equalizer"
# equalizer.js through --test: a 1 kHz tone; +12/-12 dB on its band, a bass preset, the preamp
if command -v ffmpeg >/dev/null; then
    mkdir "$WORK/eq"
    ffmpeg -hide_banner -loglevel error -y -f lavfi -i "sine=frequency=1000:duration=30" -ac 2 -c:a libmp3lame "$WORK/eq/tone1k.mp3"
    python3 - "$WORK/eq" <<'PY'
import json, sys
d = sys.argv[1]
json.dump({"format": 1, "app": {"name": "eqtest", "title": "EQ", "version": "1", "startForm": "Main"},
           "database": {"driver": "sqlite", "file": "e.db"}, "tables": [],
           "forms": [{"name": "Main", "width": 420, "height": 240, "props": {"title": "EQ"}, "code": {},
                      "controls": [{"type": "MediaPlayer", "name": "player1", "x": 8, "y": 8, "width": 300, "height": 26,
                                    "props": {"source": d + "/tone1k.mp3", "embed": False}},
                                   {"type": "Equalizer", "name": "eq1", "x": 8, "y": 40, "width": 392, "height": 152,
                                    "props": {"player": "player1"}}]}]}, open(d + "/e.w95proj", "w"))
PY
    out=$("$RUN" --test "$HERE/equalizer.js" "$WORK/eq/e.w95proj" --timeout 30 2>/dev/null)
    case "$out" in *"Finished in"*": 12 passed, 0 failed, 0 errors."*) ok "the equalizer: a band +12 and -12 dB, a preset, the preamp, off; the Equalizer element (12 checks)" ;;
                   *) bad "the equalizer" "$(echo "$out" | grep -v '^\[pass\]' | head -12)" ;; esac
else
    echo "SKIP  the equalizer (no ffmpeg to make a sound)"
fi

echo "== Menus and tool bars"
# menus.w95proj: its load event chooses menu items and tool buttons
mkdir "$WORK/menus"; cp "$HERE/menus.w95proj" "$WORK/menus/"
( cd "$WORK/menus" && timeout 30 "$RUN" menus.w95proj >run.out 2>&1 )
expect_true $? "a form with a Menu and a ToolBar runs, and Exit (Action: quit) ends it" "$(tail -5 "$WORK/menus/run.out")"
got=$(sed -n 's/^qml: T //p' "$WORK/menus/run.out")
want='docked true 0 20 true
orders opened
open true item fileOrders clicks 1
again the same one true clicks 2
disabled: clicks 2 enabled false
checked true &Grid Lines
no action, its code: viewGrid
saved 1 id 1 item tb:saveButton
new true title ""
disabled button 1 item tb:newButton'
[ "$got" = "$want" ]
expect_true $? "items run their Actions (open a form, or bring it forward; save; new record), then itemClicked; code changes items" \
    "$(diff <(echo "$want") <(echo "$got"); grep -v '^qml: T ' "$WORK/menus/run.out" | head -5)"
[ -z "$(grep -v '^qml: T ' "$WORK/menus/run.out")" ]; expect_true $? "and nothing else is said (no QML warnings)" "$(grep -v '^qml: T ' "$WORK/menus/run.out" | head -5)"
python3 - "$HERE/menus.w95proj" "$WORK/menus/bad.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["forms"][0]["controls"][0]["props"]["menus"][0]["items"][0]["form"] = "Nowhere"
p["forms"][0]["controls"][1]["props"]["buttons"][3]["form"] = ""
json.dump(p, open(sys.argv[2], "w"))
PY
out=$("$RUN" --check "$WORK/menus/bad.w95proj" 2>&1)
echo "$out" | grep -qF "Main, menu1: File > Orders... opens Nowhere, which isn't in the project" \
    && echo "$out" | grep -qF "Main, toolBar1: Orders opens a form, but which isn't chosen"
expect_true $? "an item that opens a form that isn't there is a problem the compiler names" "$out"

# an app's help: pages beside the project (help.help/), in a test run and in a program
mkdir -p "$WORK/help/help.help"
python3 - "$WORK/help/help.w95proj" <<'PY'
import json, sys
menus = [{"text": "&File", "name": "fileMenu", "items": [{"text": "E&xit", "name": "fileExit", "action": "quit"}]},
         {"text": "&Help", "name": "helpMenu", "items": [{"text": "&Contents", "name": "helpContents", "action": "showHelp"}]}]
p = {"format": 1, "app": {"name": "helptest", "title": "Help Test", "version": "1.0", "startForm": "Main"},
     "database": {"driver": "sqlite", "file": "help.db"}, "tables": [],
     "forms": [{"name": "Main", "width": 400, "height": 200, "props": {"title": "Help Test"},
                "code": {"load": "if (!App.testing) { console.log('T help', App.hasHelp, App.helpPages().length, App.showHelp('paying-a-bill')); App.quit(); }"},
                "controls": [{"type": "Menu", "name": "menu1", "x": 0, "y": 0, "width": 400, "height": 20, "props": {"menus": menus}}]}]}
json.dump(p, open(sys.argv[1], "w"))
PY
printf '# Help Test Help\n\n- [Paying a Bill](paying-a-bill.md)\n' >"$WORK/help/help.help/index.md"
printf '# Paying a Bill\n\n![](shot.png)\n' >"$WORK/help/help.help/paying-a-bill.md"
printf 'PNGDATA' >"$WORK/help/help.help/shot.png"
echo 'not help' >"$WORK/help/help.help/notes.txt"
out=$(cd "$WORK/help" && timeout 60 "$RUN" --test "$HERE/help-test.js" help.w95proj 2>&1)
echo "$out" | grep -q "5 passed, 0 failed, 0 errors"
expect_true $? "App.showHelp in a test run: its pages and their titles, Help > Contents (Action: showHelp), a page by title" "$(echo "$out" | grep -v '^\[pass\]')"
mkdir "$WORK/help/prog"
"$RUN" --build "$WORK/help/help.w95proj" -o "$WORK/help/prog/helptest" >"$WORK/help/build.out" 2>&1
# (the Markdown Reader beside the program: a stand-in that says what it was given)
cat >"$WORK/help/prog/win95markdown" <<SH
#!/bin/sh
{ echo "\$@"; ls "\$(dirname "\$2")"; cat "\$2"; } >"$WORK/help/reader.out"
SH
chmod +x "$WORK/help/prog/win95markdown"
( cd / && W95APP_DATA_DIR="$WORK/help/data" XDG_CACHE_HOME="$WORK/help/cache" timeout 30 "$WORK/help/prog/helptest" >"$WORK/help/run.out" 2>&1 )
for _ in $(seq 20); do [ -s "$WORK/help/reader.out" ] && break; sleep 0.1; done
grep -q '^qml: T help true 2 true' "$WORK/help/run.out" \
    && grep -qF -- "--reader $WORK/help/cache/" "$WORK/help/reader.out" && grep -qF "paying-a-bill.md --title Help Test Help" "$WORK/help/reader.out" \
    && grep -qx "shot.png" "$WORK/help/reader.out" && grep -qx "index.md" "$WORK/help/reader.out" && ! grep -q notes.txt "$WORK/help/reader.out" \
    && grep -qx "# Paying a Bill" "$WORK/help/reader.out"
expect_true $? "a program carries its help (pages and pictures, nothing else) and shows it in the Markdown Reader, titled for the app" \
    "$(cat "$WORK/help/build.out" "$WORK/help/run.out" "$WORK/help/reader.out" 2>&1)"

echo "== The Files list (plans and specs in the project's folder)"
F=$WORK/files
mkdir -p "$F/p/notes" "$F/p/p.chats" "$F/p/p.help" "$F/outside"
echo '{"format":1,"app":{"name":"p"},"database":{"driver":"sqlite","file":"p.db"},"tables":[],"forms":[]}' >"$F/p/p.w95proj"
touch "$F/p/p.db" "$F/p/p.db-wal" "$F/p/.hidden" "$F/p/PLAN.md" "$F/p/notes/a.txt"
ln -s "$F/outside" "$F/p/notes/out"
files() { (cd "$F/p" && HOME=$F XDG_DATA_HOME=$F/share "$STUDIO" --project-files p.w95proj "$@" 2>&1); }
out=$(files list)
echo "$out" | python3 -c '
import json, sys
names = [e["name"] for e in json.load(sys.stdin)[0]]
sys.exit(0 if names == ["notes", "p.help", "PLAN.md"] else 1)'
expect_true $? "the folder's files: folders first; not the project, its database, its chats or hidden files" "$out"
out=$(files list notes)
[ "$out" = "$(printf '[[{"file":"notes/a.txt"')$(echo "$out" | cut -c24-)" ] && ! echo "$out" | grep -q '"out"'
expect_true $? "a folder's files, as paths in the project's folder; a link that leads outside it left out" "$out"
out=$(files new "" "Vinyl Ripper Plan" plan)
grep -qx '# Vinyl Ripper Plan' "$F/p/vinyl-ripper-plan.md" && grep -qx '## Steps' "$F/p/vinyl-ripper-plan.md" \
    && grep -qx -- '- \[ \] The first step' "$F/p/vinyl-ripper-plan.md" && echo "$out" | grep -q '"file":"vinyl-ripper-plan.md"'
expect_true $? "New Plan: named after its title, started with Goal, Steps (a check list) and Open questions" "$out $(cat "$F/p/vinyl-ripper-plan.md")"
out=$(files new specs "Library" spec)
grep -qx '## Forms' "$F/p/specs/library.md" && echo "$out" | grep -q '"file":"specs/library.md"'
expect_true $? "New Spec in a folder (made), with its headings" "$out"
out=$(files new "" "vinyl ripper plan" plan; files new .. "Escape" plan; files new notes/out "Escape" plan)
[ "$(echo "$out" | grep -c '"ok":false')" = 3 ] && [ ! -e "$F/escape.md" ] && [ ! -e "$F/outside/escape.md" ]
expect_true $? "not over a file that's there, and not outside the project's folder (a link followed)" "$out"
out=$(files rename PLAN.md p.db; files rename notes/a.txt ../a.txt; files delete p.w95proj; files delete p.db; files delete ..)
[ "$(echo "$out" | grep -c 'ok":false\|"\(The\|\.\.\| \)')" -ge 5 ] && [ -e "$F/p/p.w95proj" ] && [ -e "$F/p/p.db" ] && [ -e "$F/p/PLAN.md" ] && [ -e "$F/p/notes/a.txt" ]
expect_true $? "the project and its database aren't renamed or deleted, and nothing goes outside" "$out"
out=$(files rename PLAN.md plan.md; files mkdir ideas/later; files delete notes)
[ -e "$F/p/plan.md" ] && [ -d "$F/p/ideas/later" ] && [ ! -e "$F/p/notes" ] && ls "$F/share/Trash/files" | grep -q '^notes'
expect_true $? "rename, a new folder, and Delete moves to the Trash (a folder with what's in it)" "$out $(ls -R "$F/share" 2>&1)"

echo "== A program"
mkdir "$WORK/program"
"$RUN" --build "$HERE/selftest.w95proj" -o "$WORK/program/selftest" >"$WORK/program/build.out" 2>&1
expect_true $? "--build makes one" "$(cat "$WORK/program/build.out")"
[ -x "$WORK/program/selftest" ] && [ "$(head -c 4 "$WORK/program/selftest" | tail -c 3)" = ELF ] \
    && [ "$(tail -c 8 "$WORK/program/selftest")" = W95APP01 ]
expect_true $? "it's a program file: the runner with the app on its end" "$(ls -la "$WORK/program")"
# its form's load event saves through validation, moves between records and quits (selftest.w95proj)
( cd / && W95APP_DATA_DIR="$WORK/program/data" timeout 30 "$WORK/program/selftest" >"$WORK/program/run.out" 2>&1 )
expect_true $? "it runs, away from its project, and ends when its code says App.quit()" "$(tail -5 "$WORK/program/run.out")"
got=$(sed -n 's/^qml: T //p' "$WORK/program/run.out")
want='new true kind Part option true
save1 false {"Name":"Name is required.","Qty":"Quantity must be 1 or more."}
marked Name is required. | Quantity must be 1 or more.
cleared {} dirty true
save2 true id 1 qty 3 number kind Tool done true tool true
grid 1 current 1 label Widget
save3 false {"Name":"There is already a record with this Name."}
save4 true id 2
first true Widget box Widget check true
next true Gadget check false
grid row Widget
update true 9
delete true left 1 new true
seen new,1,new,2,1,2,1,1,new
app selftest Self Test Main args {}'
[ "$got" = "$want" ]
expect_true $? "a form: defaults, what validation refuses marked on its elements, save, the grid following, moving, update, delete" \
    "$(diff <(echo "$want") <(echo "$got"))"
[ -s "$WORK/program/data/selftest.db" ]; expect_true $? "its database is in its data folder" "$(ls -la "$WORK/program" "$WORK/program/data" 2>&1)"
# a second run finds the first one's records
# a second run finds what the first one left (Gadget; it deleted Widget)
( cd / && W95APP_DATA_DIR="$WORK/program/data" timeout 30 "$WORK/program/selftest" 2>&1 | grep -q 'save4 false' )
expect_true $? "and its records are still there the next time"
# an error in code that only shows when it runs: named by form, event and line
python3 - "$HERE/selftest.w95proj" "$WORK/program/oops.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["forms"][0]["code"]["load"] = "log(\"before\");\nnoSuchThing.go();\nApp.quit();"
p["forms"][0]["code"]["unload"] = ""
json.dump(p, open(sys.argv[2], "w"))
PY
out=$(cd "$WORK/program" && timeout 5 "$RUN" oops.w95proj 2>&1)
echo "$out" | grep -q "Main, form.load, line 2: ReferenceError: noSuchThing is not defined"
expect_true $? "an error while running is reported as Main, form.load, line 2" "$out"

# --- the same ORM checks in a server's database, if one was named ----------------
SELFTEST_WANT=$want
withdb() { # FROM.w95proj TO.w95proj KIND "name=... user=...": the project, kept in that database
    python3 - "$1" "$2" "$3" $4 <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
db = {"driver": sys.argv[3]}
for pair in sys.argv[4:]:
    key, _, value = pair.partition("=")
    db[key] = int(value) if key == "port" else value
p["database"] = db
json.dump(p, open(sys.argv[2], "w"))
PY
}
server() { # KIND(mysql|postgresql) "name=... user=..."
    local kind=$1 spec=$2 dir=$WORK/$1 out
    mkdir "$dir"
    withdb "$HERE/contacts.w95proj" "$dir/contacts.w95proj" "$kind" "$spec"
    # from nothing: the tables go, and the next start makes them again
    echo 'Test.out(Db.dropTable("Contacts").ok + " " + Db.dropTable("Companies").ok);' >"$dir/reset.js"
    out=$(cd "$dir" && "$RUN" --eval reset.js contacts.w95proj 2>&1)
    [ "$out" = "true true" ]; expect_true $? "$kind: connects, makes the tables, drops them" "$out"
    orm "$dir" "$kind: every rule, read and write as in SQLite ($spec)" "$kind"

    # a field and a table more (as "A table that grows" above)
    ( cd "$dir" && "$RUN" --eval reset.js contacts.w95proj >/dev/null 2>&1
      withdb "$WORK/grow/v1.w95proj" contacts.w95proj "$kind" "$spec" && "$RUN" --eval "$WORK/grow/one.js" contacts.w95proj >one.out 2>&1
      withdb "$WORK/grow/v2.w95proj" contacts.w95proj "$kind" "$spec" && "$RUN" --eval "$WORK/grow/two.js" contacts.w95proj >two.out 2>&1
      echo 'Test.out(Db.dropTable("Notes").ok + " " + Db.dropTable("Contacts").ok + " " + Db.dropTable("Companies").ok);' >drop.js
      "$RUN" --eval drop.js contacts.w95proj >drop.out 2>&1 )
    [ "$(cat "$dir/two.out")" = "$(cat "$WORK/grow/two.out")" ] && [ "$(cat "$dir/drop.out")" = "true true true" ]
    expect_true $? "$kind: a new field and a new table are added to what's there" "$(cat "$dir/one.out" "$dir/two.out" "$dir/drop.out")"

    # a form over it: selftest.w95proj's, as "A program" above
    withdb "$HERE/selftest.w95proj" "$dir/selftest.w95proj" "$kind" "$spec"
    echo 'Test.out(Db.dropTable("Items").ok);' >"$dir/items.js"
    ( cd "$dir" && "$RUN" --eval items.js selftest.w95proj >/dev/null 2>&1; timeout 30 "$RUN" selftest.w95proj >selftest.out 2>&1 )
    out=$(sed -n 's/^qml: T //p' "$dir/selftest.out")
    [ "$out" = "$SELFTEST_WANT" ]
    expect_true $? "$kind: a form saves through validation, moves between records, updates and deletes" \
        "$(diff <(echo "$SELFTEST_WANT") <(echo "$out"); tail -3 "$dir/selftest.out")"
    ( cd "$dir" && "$RUN" --eval items.js selftest.w95proj >/dev/null 2>&1 )

    # a database that was there already (as "A database that was there already" above)
    withdb "$HERE/import.w95proj" "$dir/import.w95proj" "$kind" "$spec"
    out=$(cd "$dir" && "$RUN" --eval "$HERE/import.js" import.w95proj 2>&1)
    case "$out" in "ok "*) ok "$kind: its tables read into the project, and read and written through it (${out#ok } checks)" ;;
                   *) bad "$kind: importing the database's tables" "$(echo "$out" | head -20)" ;; esac
}
echo "== Icons (Icon95, icons.json)"
# every icon on a ToolBar (and on one that's disabled), drawn off the screen
mkdir "$WORK/icons"
python3 - "$HERE/../../apps/common/icons.json" "$HERE/../../apps/common/Icon95.qml" "$WORK/icons" <<'PY'
import json, re, sys
names = [i["name"] for i in json.load(open(sys.argv[1]))["icons"]]
qml = open(sys.argv[2]).read()
known = re.findall(r'"([a-z]+)"', qml[qml.index("readonly property var names"):qml.index("]", qml.index("readonly property var names"))])
cases = set(re.findall(r'case "([a-z]+)":', qml))
open(sys.argv[3] + "/names", "w").write(" ".join(n for n in names if n not in known or n not in cases))
bars, per = [], 20
for k in range(0, len(names), per):
    bars.append({"type": "ToolBar", "name": "bar%d" % len(bars), "x": 0, "y": 28 * len(bars), "width": 600, "height": 28,
                 "props": {"showCaptions": False, "buttons": [{"text": n, "name": n + "T", "icon": n} for n in names[k:k + per]]}})
off = {"type": "ToolBar", "name": "off", "x": 0, "y": 28 * len(bars), "width": 600, "height": 28,
       "props": {"enabled": False, "showCaptions": False, "buttons": [{"text": n, "name": n + "D", "icon": n} for n in names[:per]]}}
form = {"name": "Main", "width": 600, "height": 28 * (len(bars) + 1), "props": {"title": "Icons"}, "code": {}, "controls": bars + [off]}
json.dump({"format": 1, "app": {"name": "icons", "title": "Icons", "version": "1.0", "startForm": "Main"},
           "database": {"driver": "sqlite", "file": "icons.db"}, "tables": [], "forms": [form]}, open(sys.argv[3] + "/icons.w95proj", "w"))
open(sys.argv[3] + "/count", "w").write("%d %d" % (len(names), len(bars)))
PY
[ -z "$(cat "$WORK/icons/names")" ]
expect_true $? "every icon in icons.json is one Icon95 knows and draws" "not: $(cat "$WORK/icons/names")"
"$RUN" --shot "$WORK/icons/icons.w95proj" -o "$WORK/icons/icons.png" 2>"$WORK/icons/shot.err"
read -r nicons nbars <"$WORK/icons/count"
# (a button is 28 wide, a pixel apart, from x 2; its inside clear of the bevel)
inside() { magick "$WORK/icons/icons.png" -crop "20x18+$((2 + 29 * $1 + 4))+$((28 * $2 + 4))" +repage -format %c histogram:info:- 2>/dev/null; }
blank=""
for i in $(seq 0 $((nicons - 1))); do
    drawn=$(inside $((i % 20)) $((i / 20)) | grep -v -i '#C0C0C0' | awk '{n += $1} END {print n + 0}')
    [ "$drawn" -ge 8 ] || blank="$blank $i"
done
[ -s "$WORK/icons/icons.png" ] && [ -z "$blank" ]
expect_true $? "each of the $nicons icons draws something on its ToolBar button" "blank: $blank $(head -3 "$WORK/icons/shot.err")"
# (greys only, edges smoothed: no color; the grey and the white both there)
colors=$(for i in $(seq 0 19); do inside "$i" "$nbars"; done | grep -o '#[0-9A-F]\{6\}' | sort -u)
hued=$(echo "$colors" | awk '{ if (substr($1, 2, 2) != substr($1, 4, 2) || substr($1, 2, 2) != substr($1, 6, 2)) print }')
[ -z "$hued" ] && echo "$colors" | grep -q '#808080' && echo "$colors" | grep -q '#FFFFFF'
expect_true $? "on a disabled ToolBar they're grey with a white shadow (no color)" "colors: $(echo "$hued" | head -5 | tr '\n' ' ')"
python3 - "$WORK/icons/icons.w95proj" "$WORK/icons/wrong.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["forms"][0]["controls"][0]["props"]["buttons"][0]["icon"] = "sparkle"
p["forms"][0]["controls"].append({"type": "Button", "name": "go", "x": 8, "y": 200, "width": 80, "height": 24, "props": {"icon": "nope"}})
json.dump(p, open(sys.argv[2], "w"))
PY
out=$("$RUN" --check "$WORK/icons/wrong.w95proj" 2>&1)
case "$out" in *'icon "sparkle" isn'"'"'t one of Wayland 95'"'"'s icons'*'Icon "nope" isn'"'"'t one of'*) ok "an icon that isn't one: Check for Problems says so (a ToolBar button's, a Button's)" ;;
                *) bad "an icon that isn't one: Check for Problems says so (a ToolBar button's, a Button's)" "$out" ;; esac

echo "== Claude's tools (win95studio-mcp)"
# the MCP server as Claude Code uses it: JSON-RPC on its stdin and stdout
if [ -x "$BUILD/win95studio-mcp" ] && command -v python3 >/dev/null; then
    mkdir "$WORK/mcp"
    while IFS= read -r line; do
        case "$line" in
            "PASS  "*) ok "${line#PASS  }" ;;
            "FAIL  "*) bad "${line#FAIL  }" ;;
            "      "*) echo "$line" ;;
            *) bad "mcp.py" "$line" ;;
        esac
    done < <(python3 "$HERE/mcp.py" "$BUILD" "$WORK/mcp" 2>&1)
else
    bad "win95studio-mcp" "not built (or no python3)"
fi

echo "== The Assistant (a model in Ollama, with win95studio-mcp's tools)"
# win95studio --assistant against mockollama.py: what's offered, the path always the open project's,
# arguments fitted to the schema, a tool that isn't there, the Studio checking what it changed and
# sending the problems back, a picture to a model that sees, the same mistake again and again, the
# steps running out, and Ollama's errors
if [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95studio-mcp" ] && command -v python3 >/dev/null; then
    A=$WORK/assistant; mkdir -p "$A"
    python3 "$HERE/mockollama.py" "$A/port" "$A/requests.log" 2>"$A/mock.err" &
    MOCK=$!
    for _ in $(seq 50); do [ -s "$A/port" ] && break; sleep 0.1; done
    cat > "$A/fresh.w95proj" <<'J'
{"format":1,"app":{"name":"fresh","title":"Fresh","version":"1.0","startForm":"Form1"},"database":{"driver":"sqlite","file":"fresh.db"},"tables":[],"forms":[{"name":"Form1","width":400,"height":296,"props":{"title":"Fresh"},"code":{},"controls":[]}]}
J
    # assist MODEL REQUEST [STEPS]: the transcript's lines
    assist() { (cd "$A" && timeout 120 env HOME="$A" XDG_CONFIG_HOME="$A/config" "$BUILD/win95studio" --assistant fresh.w95proj \
                    --url "http://127.0.0.1:$(cat "$A/port")" --model "$1" --steps "${3:-8}" "please $2" 2>>"$A/studio.err"); }
    has() { grep -qF -- "$2" <<<"$1"; }

    out=$(assist mock-plain hello)
    has "$out" '{"kind":"assistant","text":"Hi there."}' && has "$out" '"kind":"done"'
    expect_true $? "an answer streamed in pieces, put together" "$out"
    python3 - "$A/requests.log" <<'P'
import json, sys
r = json.loads(open(sys.argv[1]).readline())
names = [t["function"]["name"] for t in r["tools"]]
assert r["stream"] is True and r["options"]["num_ctx"] == 16384, r.get("options")
assert names and not {"new_project", "build_program", "run_app"} & set(names), names
assert not any("path" in t["function"]["parameters"]["properties"] or "path" in t["function"]["parameters"]["required"] for t in r["tools"])
assert r["messages"][0]["role"] == "system" and "Wayland Studio" in r["messages"][0]["content"]
first = r["messages"][1]["content"]
assert '"Form1"' in first and first.rstrip().endswith("please hello"), first[-200:]
assert "think" not in r   # (the model doesn't think)
P
    expect_true $? "the tools offered without a path or new_project/build_program/run_app; the reference and the project go first" "$(tail -3 "$A/studio.err")"

    # --chat: kept with the project (fresh.chats/), as the Studio keeps the pane's; gone on
    # with later, the model sent the conversation so far
    out=$(cd "$A" && timeout 120 env HOME="$A" XDG_CONFIG_HOME="$A/config" "$BUILD/win95studio" --assistant fresh.w95proj \
              --url "http://127.0.0.1:$(cat "$A/port")" --model mock-plain --chat new "please hello" 2>>"$A/studio.err")
    chat=$(sed -n 's/^{"id":"\([^"]*\)","kind":"chat"}$/\1/p; s/^{"kind":"chat","id":"\([^"]*\)"}$/\1/p' <<<"$out")
    : >"$A/requests.log"
    out2=$(cd "$A" && timeout 120 env HOME="$A" XDG_CONFIG_HOME="$A/config" "$BUILD/win95studio" --assistant fresh.w95proj \
              --url "http://127.0.0.1:$(cat "$A/port")" --model mock-plain --chat "$chat" "please hello" 2>>"$A/studio.err")
    [ -n "$chat" ] && [ -f "$A/fresh.chats/$chat.json" ] && grep -q '^\*\*You:\*\* please hello' "$A/fresh.chats/$chat.md" \
        && grep -q '"id":"'"$chat"'"' <<<"$out2" \
        && python3 - "$A/requests.log" "$A/fresh.chats/$chat.json" <<'P'
import json, sys
r = json.loads(open(sys.argv[1]).readline())
said = [m["content"] for m in r["messages"] if m["role"] == "user"]
assert len(said) == 2 and said[1].rstrip().endswith("please hello"), said
assert any(m["role"] == "assistant" and "Hi there." in m.get("content", "") for m in r["messages"])
c = json.load(open(sys.argv[2]))
assert c["title"] == "please hello" and c["provider"] == "ollama" and [e["kind"] for e in c["transcript"]].count("user") == 2, c["title"]
P
    expect_true $? "a chat kept with the project (JSON, and Markdown to read); gone on with, the model sent what was said before" "$out $out2 $(ls "$A"/fresh.chats 2>&1)"

    out=$(assist mock-plain addtable)
    has "$out" '"tool":"put_table Books"' && has "$out" '"ok":true' && has "$out" 'check_project (by the Studio)' \
        && python3 -c "import json,sys; p=json.load(open(sys.argv[1])); assert p['tables'][0]['name']=='Books'" "$A/fresh.w95proj" \
        && [ ! -e /nowhere/wrong.w95proj ]
    expect_true $? "a table sent as a JSON string, with a wrong path: put in the open project, then checked by the Studio" "$out"

    out=$(assist mock-plain badcode)
    has "$out" '"ok":false,"text":"Problems:' && has "$out" '"text":"Fixed it."' \
        && [ "$(grep -c 'check_project (by the Studio)' <<<"$out")" -eq 2 ] \
        && python3 -c "import json,sys; p=json.load(open(sys.argv[1])); assert p['forms'][0]['code']['load']=='var x = 1;'" "$A/fresh.w95proj"
    expect_true $? "it stopped with code that doesn't compile: the problems sent back, fixed, checked again" "$out"

    out=$(assist mock-plain nosuch)
    has "$out" "There's no tool \\\"make_coffee\\\". The tools: assistant_chats, check_project" && has "$out" '"text":"Sorry."'
    expect_true $? "a tool that isn't there: told the tools there are" "$out"
    out=$(assist mock-plain missing)
    has "$out" '"text":"Missing: table (it got no arguments). Nothing was done'
    expect_true $? "an argument it has to give, missing: told, nothing run" "$out"

    out=$(assist mock-plain flat)
    has "$out" '"tool":"put_table Authors"' && has "$out" '"ok":true' \
        && python3 -c "import json,sys; p=json.load(open(sys.argv[1])); assert 'Authors' in [t['name'] for t in p['tables']]" "$A/fresh.w95proj"
    expect_true $? "a table's own keys sent where \"table\" goes: put inside it, and made" "$out"
    out=$(assist mock-plain named)
    has "$out" '"tool":"put_table Publishers"' && has "$out" '"ok":true' \
        && python3 -c "import json,sys; p=json.load(open(sys.argv[1])); t=[t for t in p['tables'] if t['name']=='Publishers']; assert t and t[0]['fields'][0]['name']=='name'" "$A/fresh.w95proj"
    expect_true $? "a table given as its name, its fields beside it: put together, and made" "$out"

    out=$(assist mock-vision look)
    has "$out" '"kind":"image"' && has "$out" '"text":"I can see it."'
    expect_true $? "show_form's picture in the transcript, and sent to a model that sees" "$out"
    out=$(assist mock-plain look)
    has "$out" '"kind":"image"' && has "$out" '"text":"I can'"'"'t see it."'
    expect_true $? "a model that can't see pictures isn't sent one" "$out"

    # --attach: copied into the project's attachments/, named after what's asked; a picture
    # sent along to a model that sees, only named to one that doesn't
    python3 -c "
import struct, zlib, sys
raw = b''.join(b'\\x00' + b'\\x00\\xa0\\x00' * 8 for _ in range(6))
c = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
open(sys.argv[1], 'wb').write(b'\\x89PNG\\r\\n\\x1a\\n' + c(b'IHDR', struct.pack('>IIBBBBB', 8, 6, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(raw)) + c(b'IEND', b''))" "$WORK/shot.png"
    echo "a plan" >"$WORK/plan.txt"
    : >"$A/requests.log"
    out=$(cd "$A" && timeout 120 env HOME="$A" XDG_CONFIG_HOME="$A/config" "$BUILD/win95studio" --assistant fresh.w95proj \
              --url "http://127.0.0.1:$(cat "$A/port")" --model mock-vision --attach "$WORK/shot.png" --attach "$WORK/plan.txt" "please hello" 2>>"$A/studio.err")
    has "$out" '"text":"Hi there."' && has "$out" '"path":"attachments/shot.png"' && cmp -s "$WORK/shot.png" "$A/attachments/shot.png" \
        && cmp -s "$WORK/plan.txt" "$A/attachments/plan.txt" && python3 - "$A/requests.log" <<'P'
import json, sys
r = json.loads(open(sys.argv[1]).readline())
m = r["messages"][1]
assert "please hello\n\n(Attached, saved in the project's folder" in m["content"], m["content"][-300:]
assert "- attachments/shot.png (a picture: it's with this message)" in m["content"] and "- attachments/plan.txt" in m["content"]
assert len(m["images"]) == 1 and m["images"][0].startswith("iVBORw0KGgo"), m.get("images")
P
    expect_true $? "files attached: copied into attachments/, named with what's asked, the picture sent to a model that sees" "$out $(tail -c 300 "$A/requests.log")"
    : >"$A/requests.log"
    out=$(cd "$A" && timeout 120 env HOME="$A" XDG_CONFIG_HOME="$A/config" "$BUILD/win95studio" --assistant fresh.w95proj \
              --url "http://127.0.0.1:$(cat "$A/port")" --model mock-plain --attach "$WORK/shot.png" "please hello" 2>>"$A/studio.err")
    [ -f "$A/attachments/shot-2.png" ] && python3 - "$A/requests.log" <<'P'
import json, sys
m = json.loads(open(sys.argv[1]).readline())["messages"][1]
assert "images" not in m and "- attachments/shot-2.png (a picture)" in m["content"], m
P
    expect_true $? "a picture attached again: its own name; to a model that can't see, only named" "$out $(ls "$A/attachments")"

    out=$(assist mock-plain loop)
    [ "$(grep -c '"tool":"put_element Form1 x"' <<<"$out")" -eq 4 ] && has "$out" 'same call 4 times with the same result'
    expect_true $? "the same failing call four times: stopped" "$out"
    out=$(assist mock-plain cycle 20)
    [ "$(grep -c '"tool":"set_code Form1 load"' <<<"$out")" -eq 4 ] && [ "$(grep -c '"tool":"check_project"' <<<"$out")" -eq 3 ] \
        && has "$out" 'same call 4 times with the same result' \
        && grep -q "You made this same call before" "$A/requests.log"
    expect_true $? "round and round (set_code, check_project, the same each time): told the second time, stopped the fourth" "$out"
    # (the round and round above left code that doesn't compile)
    python3 -c "import json,sys; p=json.load(open(sys.argv[1])); p['forms'][0]['code']={}; json.dump(p,open(sys.argv[1],'w'))" "$A/fresh.w95proj"
    out=$(assist mock-plain emptytest)
    has "$out" '"text":"Tested, and told it checked nothing."'
    expect_true $? "a test with no checks in it: told it shows nothing" "$out"
    out=$(assist mock-plain reader)
    [ "$(grep -c '"tool":"studio_reference' <<<"$out")" -eq 5 ] && has "$out" '"text":"Making it."'
    expect_true $? "reading the reference over and over: told the fifth time to make the change" "$out"
    out=$(assist mock-plain forever 3)
    [ "$(grep -c '"tool":"get_project"' <<<"$out")" -eq 3 ] && has "$out" 'Stopped after 3 steps'
    expect_true $? "the steps run out: stopped, and says how to carry on" "$out"

    out=$(assist mock-plain fail)
    [ "$(grep -c 'something broke in the model Asking again' <<<"$out")" -eq 2 ] \
        && has "$out" '"kind":"error","text":"Ollama said: something broke in the model"' \
        && grep -q "Make smaller tool calls" "$A/requests.log"
    expect_true $? "an error part way through Ollama's stream: asked again (smaller calls) twice, then said" "$out"
    out=$(assist absent hello)
    has "$out" "Ollama doesn't have the model absent. Install it in a Terminal with: ollama pull absent"
    expect_true $? "a model Ollama doesn't have: how to get it" "$out"
    out=$(cd "$A" && timeout 30 env HOME="$A" XDG_CONFIG_HOME="$A/config" "$BUILD/win95studio" --assistant fresh.w95proj --url http://127.0.0.1:9 --model x hi 2>/dev/null)
    has "$out" "Ollama isn't answering at http://127.0.0.1:9"
    expect_true $? "no Ollama: said where it looked" "$out"
    [ ! -e "$A/config/win95-wayland/win95studio.conf" ] || ! grep -q '^\[assistant\]' "$A/config/win95-wayland/win95studio.conf"
    expect_true $? "--assistant leaves the Studio's own settings alone" "$(cat "$A/config/win95-wayland/win95studio.conf" 2>/dev/null)"
    kill "$MOCK" 2>/dev/null
else
    bad "the Assistant" "not built (or no python3)"
fi

if [ -n "${STUDIO_MYSQL:-}" ]; then
    echo "== The ORM (MySQL)"
    server mysql "$STUDIO_MYSQL"
fi
if [ -n "${STUDIO_POSTGRES:-}" ]; then
    echo "== The ORM (PostgreSQL)"
    server postgresql "$STUDIO_POSTGRES"
fi

echo
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
