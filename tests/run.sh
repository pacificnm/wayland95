#!/bin/bash
# Wayland 95's automated tests (docs/testing.md): the wlroots compositor runs
# headless (pixman, no screen), real programs connect to it, and the tests
# drive them with the virtual pointer and keyboard (w95input) and the window
# list (w95query), then check what the programs received (their own event
# logs) and what's drawn (grim screenshots).
#
#   tests/run.sh [SUITE...]        all suites, or some of: input (Chromium) firefox
#                                  windows popups x11 clipboard qt frames snap places alttab
#                                  settings shell taskbar startitems dialogs notifications clipboardtray session screensaver power
#                                  capture accessibility windowkeys shellstart timezone network
#                                  games files filemove find repos markdown markdownscroll startup dbusview drives backup machines calc email web dbservices nginx samba logon loginscreen studio monitors screen
#                                  classic vscode
#   LOOK_DIR=folder tests/run.sh look  (and lookprograms, lookcontrol, lookschemes) pictures to compare with another build's (tests/look-compare.sh)
#   COMPOSITOR=path tests/run.sh   test another build (tests/selftest.sh)
#   KEEP=1 tests/run.sh            keep the logs and screenshots even if all pass
#
# Each suite starts a fresh compositor. Exit status 0 only if every check passed.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/.." && pwd)
BUILD=${BUILD:-$REPO/build}
COMPOSITOR=${COMPOSITOR:-$BUILD/wayland95-compositor}
W95INPUT=$BUILD/tests/w95input
W95QUERY=$BUILD/tests/w95query
PROBE=$BUILD/tests/w95probe-gtk
PROBE_QT=$BUILD/tests/w95probe-qt
XFLIP=$BUILD/tests/w95xflip
SHELL_BIN=$BUILD/win95shell
PAGE="file://$REPO/tests/nested/clicktest.html"
WORK=$(mktemp -d "${TMPDIR:-/tmp}/wayland95-tests.XXXXXX")
# desktops started by the tests never register with the system's polkit or
# NetworkManager (they'd answer for your real session)
export WAYLAND95_NO_SYSTEM_AGENTS=1
# and never suspend, power off, restart or end the session (they log what
# they would have done instead: the Shut Down tests check that)
export WAYLAND95_NO_POWER_ACTIONS=1
# the same programs, fonts and look wherever the tests run, a Wayland 95
# session included (its fonts.conf makes web pages' sans-serif Liberation
# Sans, which moves what the web tests click)
unset FONTCONFIG_FILE GTK_OVERLAY_SCROLLING GTK_THEME
PIDS=()
COMP_EXTRA=()   # more arguments for the next compositor (fresh)
pass=0
fail=0
SUITE=""
RUN=0

for tool in "$COMPOSITOR" "$W95INPUT" "$W95QUERY" "$PROBE" "$PROBE_QT" "$XFLIP"; do
    [ -x "$tool" ] || { echo "Missing $tool: build first (cmake --build $BUILD)" >&2; exit 2; }
done
for tool in grim chromium firefox magick; do
    command -v $tool >/dev/null || { echo "Missing $tool" >&2; exit 2; }
done

stop_all() {
    for p in "${PIDS[@]}"; do kill "$p" 2>/dev/null; done
    sleep 0.3
    for p in "${PIDS[@]}"; do kill -9 "$p" 2>/dev/null; done
    PIDS=()
    # and whatever was started on the test desktops, by programs or the
    # shell (they'd be left running otherwise), and their sockets
    local p d
    for p in $(pgrep -u "$(id -u)"); do
        d=$(tr '\0' '\n' 2>/dev/null <"/proc/$p/environ" | sed -n 's/^WAYLAND_DISPLAY=//p')
        case "$d" in "w95test-$$-"*|"w95inner-$$") kill -9 "$p" 2>/dev/null ;; esac
    done
    rm -f "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"/w95test-$$-* "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"/w95inner-$$* \
        "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"/wayland95-displays-w95test-$$-*
}
cleanup() {
    stop_all
    if [ "$fail" -eq 0 ] && [ -z "${KEEP:-}" ]; then rm -rf "$WORK"; else echo "Logs and screenshots: $WORK"; fi
}
trap cleanup EXIT

say() { printf '\n== %s\n' "$*"; }
ok() { echo "PASS  [$SUITE] $1"; pass=$((pass + 1)); }
bad() { echo "FAIL  [$SUITE] $1"; [ -n "${2:-}" ] && echo "      $2"; fail=$((fail + 1)); }

# --- the compositor ---------------------------------------------------------
# a fresh one for each suite: nothing left over from the last
fresh() { # [WIDTHxHEIGHT]
    stop_all
    start_compositor "$@"
}
start_compositor() { # [WIDTHxHEIGHT]  (COMP_EXTRA: more arguments)
    local size=${1:-1280x800}
    RUN=$((RUN + 1))
    SOCKET="w95test-$$-$RUN"
    CLOG=$WORK/$SUITE-compositor.log
    # its own settings (settings.ini), not the user's
    CONFIG=$WORK/config-$RUN; mkdir -p "$CONFIG/wayland95"
    # where windows were (windows.tsv), as from a session before
    [ -n "${SEED_PLACES:-}" ] && cp "$SEED_PLACES" "$CONFIG/wayland95/windows.tsv"
    # any suite with another skin, to look at its pictures (clicks land where
    # they should only if the skin's sizes are Windows 95's)
    [ -n "${TEST_SKIN:-}" ] && printf '[Appearance]\nSkin=%s\n' "$TEST_SKIN" >"$CONFIG/wayland95/settings.ini"
    XDG_CONFIG_HOME=$CONFIG "$COMPOSITOR" --socket "$SOCKET" --headless "$size" "${COMP_EXTRA[@]}" >"$CLOG" 2>&1 &
    COMP_PID=$!
    PIDS+=($!)
    for _ in $(seq 50); do
        grep -q "WAYLAND_DISPLAY=$SOCKET" "$CLOG" 2>/dev/null && break
        sleep 0.1
    done
    grep -q "WAYLAND_DISPLAY=$SOCKET" "$CLOG" || { echo "The compositor didn't start:" >&2; tail -20 "$CLOG" >&2; exit 1; }
    XDISPLAY=$(sed -n 's/.* DISPLAY=\(:[0-9]*\).*/\1/p' "$CLOG" | head -1)
}
in_compositor() { WAYLAND_DISPLAY=$SOCKET "$@"; }
pointer() { in_compositor "$W95INPUT" "$@" wait:0.5; }
query() { in_compositor "$W95QUERY" "$@"; }
shot() { in_compositor grim "$WORK/$SUITE-$1.png"; }
# the colour of one pixel of a screenshot, as rrggbb
pixel() { magick "$WORK/$SUITE-$1.png" -format "%[hex:p{$2,$3}]" info: 2>/dev/null | cut -c1-6 | tr 'A-F' 'a-f'; }
expect_pixel() { # NAME SHOT X Y RRGGBB | !RRGGBB (anything but)
    local got; got=$(pixel "$2" "$3" "$4")
    case "$5" in
        !*) [ -n "$got" ] && [ "$got" != "${5#!}" ] && { ok "$1"; return; } ;;
        *) [ "$got" = "$5" ] && { ok "$1"; return; } ;;
    esac
    bad "$1" "pixel $3,$4 in $SUITE-$2.png is ${got:-unreadable}, expected $5"
}
# whether two colours (rrggbb) are within TOL of each other in each channel
color_near() { # RRGGBB RRGGBB TOL
    local a=$1 b=$2 i
    [ ${#a} -eq 6 ] || return 1
    for i in 0 2 4; do
        near $((16#${a:$i:2})) $((16#${b:$i:2})) "$3" || return 1
    done
}
expect_color() { # NAME SHOT X Y RRGGBB (within 8 per channel: gradients)
    local got; got=$(pixel "$2" "$3" "$4")
    if color_near "$got" "$5" 8; then ok "$1"; else bad "$1" "pixel $3,$4 in $SUITE-$2.png is ${got:-unreadable}, expected about $5"; fi
}
# the last command's status, passed as $? first: bash runs any $(...) in the
# other arguments before the function starts, and that would reset $? (a bug
# that let checks pass whatever happened, until tests/selftest.sh caught it)
expect_true() { # STATUS NAME WHAT-HAPPENED   e.g.  [ "$x" = 1 ]; expect_true $? "x is 1" "x is $x"
    if [ "$1" -eq 0 ]; then ok "$2"; else bad "$2" "$3"; fi
}

# --- probes: GTK windows that log what they get ------------------------------
# start_probe NAME wayland|headerbar|x11|qt|qtx11 RRGGBB: GTK on Wayland (headerbar:
# with its own title bar, as GNOME programs have) or X11, or Qt (on Wayland or X11); its log is $WORK/SUITE-NAME.log, commands go to $WORK/SUITE-NAME.in
start_probe() {
    local name=$1 backend=$2 color=$3 fifo=$WORK/$SUITE-$1.in
    # GTK's settings are its defaults (Adwaita), never the desktop's own
    # (Wayland 95's session gives GTK its theme); a test can pass its own
    local gsettings=${GSETTINGS_BACKEND:-memory}
    rm -f "$fifo"; mkfifo "$fifo"
    sleep 100000 >"$fifo" &
    PIDS+=($!)
    if [ "$backend" = qt ]; then
        WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland "$PROBE_QT" --title "$name" --color "$color" \
            <"$fifo" >"$WORK/$SUITE-$name.log" 2>"$WORK/$SUITE-$name.err" &
    elif [ "$backend" = qtx11 ]; then
        env -u WAYLAND_DISPLAY QT_QPA_PLATFORM=xcb DISPLAY="$XDISPLAY" "$PROBE_QT" --title "$name" --color "$color" \
            <"$fifo" >"$WORK/$SUITE-$name.log" 2>"$WORK/$SUITE-$name.err" &
    elif [ "$backend" = headerbar ]; then
        WAYLAND_DISPLAY=$SOCKET GDK_BACKEND=wayland GSETTINGS_BACKEND=$gsettings "$PROBE" --title "$name" --color "$color" --headerbar \
            <"$fifo" >"$WORK/$SUITE-$name.log" 2>"$WORK/$SUITE-$name.err" &
    elif [ "$backend" = x11 ] || [ "$backend" = x11stripes ]; then
        env -u WAYLAND_DISPLAY GDK_BACKEND=x11 GSETTINGS_BACKEND=$gsettings DISPLAY="$XDISPLAY" "$PROBE" --title "$name" --color "$color" \
            $([ "$backend" = x11stripes ] && echo --stripes) \
            <"$fifo" >"$WORK/$SUITE-$name.log" 2>"$WORK/$SUITE-$name.err" &
    else
        WAYLAND_DISPLAY=$SOCKET GDK_BACKEND=wayland GSETTINGS_BACKEND=$gsettings "$PROBE" --title "$name" --color "$color" \
            <"$fifo" >"$WORK/$SUITE-$name.log" 2>"$WORK/$SUITE-$name.err" &
    fi
    PIDS+=($!)
    eval "PID_$name=$!"
    for _ in $(seq 100); do
        grep -q "EVT ready" "$WORK/$SUITE-$name.log" 2>/dev/null && { sleep 0.3; return 0; }
        sleep 0.1
    done
    bad "start $name ($backend)" "it didn't show its window: $(tail -3 "$WORK/$SUITE-$name.err")"
    return 1
}
probe_cmd() { printf '%s\n' "$2" >"$WORK/$SUITE-$1.in"; sleep 0.4; }
pmark() { grep -c "^EVT" "$WORK/$SUITE-$1.log"; }
pevents() { grep "^EVT" "$WORK/$SUITE-$1.log" | tail -n +$(($2 + 1)) | sed 's/^EVT //' | tr '\n' '|'; }
pexpect() { # NAME PROBE MARK REGEX
    local got; got=$(pevents "$2" "$3")
    if echo "$got" | grep -qE "$4"; then ok "$1"; else bad "$1" "$2 expected /$4/, got: $got"; fi
}
pexpect_not() { # NAME PROBE MARK REGEX
    local got; got=$(pevents "$2" "$3")
    if echo "$got" | grep -qE "$4"; then bad "$1" "$2 got /$4/: $got"; else ok "$1"; fi
}
# where a probe's drawing area is on screen: a click at X,Y, and where the
# probe says it landed. Sets PX, PY.
locate_probe() {
    local n line
    n=$(pmark "$1"); pointer click:"$2","$3"
    line=$(pevents "$1" "$n" | tr '|' '\n' | grep "^press 1" | tail -1)
    [ -n "$line" ] || { bad "find $1" "a click at $2,$3 didn't reach it: $(pevents "$1" "$n")"; return 1; }
    PX=$(($2 - $(echo "$line" | awk '{print $3}')))
    PY=$(($3 - $(echo "$line" | awk '{print $4}')))
}
# a drag in small steps, as a hand moves a mouse: drag X1 Y1 X2 Y2
drag() {
    local steps=20 i args=("move:$1,$2" "down:left")
    for i in $(seq 1 $steps); do
        args+=("move:$(($1 + ($3 - $1) * i / steps)),$(($2 + ($4 - $2) * i / steps))")
    done
    args+=("up:left")
    pointer "${args[@]}"
}
near() { [ $(($1 - $2)) -le "$3" ] && [ $(($2 - $1)) -le "$3" ]; } # A B TOLERANCE
last_size() { grep "^EVT size" "$WORK/$SUITE-$1.log" | tail -1 | awk '{print $3"x"$4}'; }

# --- browsers: the test page logs every event it gets ---------------------------
BROWSER=chromium
start_browser() {
    BLOG=$WORK/$BROWSER.log
    if [ "$BROWSER" = firefox ]; then
        mkdir -p "$WORK/firefox-profile"
        cat >"$WORK/firefox-profile/user.js" <<'PREFS'
user_pref("devtools.console.stdout.content", true);
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("browser.aboutwelcome.enabled", false);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("toolkit.telemetry.reportingpolicy.firstRun", false);
user_pref("general.smoothScroll", false);
user_pref("browser.sessionstore.resume_from_crash", false);
PREFS
        WAYLAND_DISPLAY=$SOCKET MOZ_ENABLE_WAYLAND=1 firefox --no-remote --profile "$WORK/firefox-profile" \
            "$PAGE" >"$BLOG" 2>&1 &
    else
        in_compositor chromium --ozone-platform=wayland --user-data-dir="$WORK/chromium-profile" \
            --no-first-run --no-default-browser-check --disable-gpu --enable-logging=stderr --v=0 \
            "$PAGE" >"$BLOG" 2>&1 &
    fi
    PIDS+=($!)
    for _ in $(seq 300); do
        events 0 | grep -q "EVT rect link3" && return 0
        sleep 0.1
    done
    echo "$BROWSER didn't load the test page:" >&2; tail -5 "$BLOG" >&2; exit 1
}
# the page's log lines, the same for both browsers: "EVT mousedown 120 80 link1 buttons=1"
normalize() {
    if [ "$BROWSER" = firefox ]; then sed 's/^console\.log: //; s/"//g'
    else sed 's/.*CONSOLE[^"]*"//; s/", source.*//'; fi
}
mark() { grep -ac "EVT" "$BLOG"; }
events() { grep -a "EVT" "$BLOG" | tail -n +$(($1 + 1)) | normalize | tr '\n' '|'; }
expect() { # NAME MARK REGEX
    local got; got=$(events "$2")
    if echo "$got" | grep -qE "$3"; then ok "$1"; else bad "$1" "expected /$3/, got: $got"; fi
}
locate_page() {
    local n line cx cy rects
    # the page reports its layout before the window is first shown: try
    # until a click arrives
    for _ in $(seq 20); do
        n=$(mark); pointer click:900,600
        line=$(events "$n" | tr '|' '\n' | grep mousedown | head -1)
        [ -n "$line" ] && break
        sleep 0.5
    done
    cx=$(echo "$line" | awk '{print $3}'); cy=$(echo "$line" | awk '{print $4}')
    [ -n "$cx" ] || { bad "find the page" "no click arrived: $(events "$n")"; return 1; }
    OX=$((900 - cx)); OY=$((600 - cy))
    rects=$(events 0 | tr '|' '\n' | grep "EVT rect")
    read -r _ _ _ L1x L1y _ _ <<<"$(echo "$rects" | grep "rect link1" | tail -1)"
    read -r _ _ _ L2x L2y _ _ <<<"$(echo "$rects" | grep "rect link2" | tail -1)"
    read -r _ _ _ L3x L3y _ _ <<<"$(echo "$rects" | grep "rect link3" | tail -1)"
    read -r _ _ _ Sx Sy Sr Sb <<<"$(echo "$rects" | grep "rect sel" | tail -1)"
}
at() { echo "$((OX + $1)),$((OY + $2))"; } # page point -> screen

# --- suites -------------------------------------------------------------------
# The same scenarios in each browser. What differs: where their drop-down
# list rows and the menu's Back are (measured from screenshots), and how far
# a wheel notch scrolls.
browser_suite() {
    local ROW1 ROWSTEP BACKX BACKY WHEEL_DOWN WHEEL_UP
    if [ "$BROWSER" = firefox ]; then
        ROW1=25; ROWSTEP=38; BACKX=28; BACKY=23
        WHEEL_DOWN="wheel [0-9.]+ [0-9].*wheel.*wheel.*scrolled [1-9][0-9]*"; WHEEL_UP="wheel -[0-9.]+.*scrolled 0"
    else
        ROW1=16; ROWSTEP=31; BACKX=63; BACKY=29
        WHEEL_DOWN="wheel 120.*wheel 120.*wheel 120.*scrolled 360"; WHEEL_UP="wheel -120.*scrolled 0"
    fi
    fresh
    start_browser
    locate_page || return
    local n L1 L2 L3 SEL EMPTY
    L1=$(at $((L1x + 100)) $((L1y + 60))); L2=$(at $((L2x + 100)) $((L2y + 60)))
    L3=$(at $((L3x + 100)) $((L3y + 60))); SEL=$(at $(((Sx + Sr) / 2)) $(((Sy + Sb) / 2)))
    EMPTY=$(at 700 120)

    shot page
    expect_pixel "screen: the page is drawn where it receives clicks" page $((OX + L1x + 200)) $((OY + L1y + 60)) 99ccff

    n=$(mark); pointer click:$L1
    expect "click on a link" "$n" "mousedown [0-9]+ [0-9]+ link1 buttons=1\|.*click [0-9]+ [0-9]+ link1.*navigated #one"

    n=$(mark); pointer move:$EMPTY wheel:3 wait:0.5
    expect "wheel down scrolls the page" "$n" "$WHEEL_DOWN"
    n=$(mark); pointer wheel:-3 wait:0.5
    expect "wheel up scrolls back" "$n" "$WHEEL_UP"

    local x=$((OX + L1x + 100)) y=$((OY + L1y + 60))
    pointer move:$x,$y down:left move:$((x + 4)),$((y + 3)) move:$((x + 10)),$((y + 6)) move:$((x + 18)),$((y + 10)) up:left
    n=$(mark); pointer click:$L2
    expect "a link works after a shaky click (link drag)" "$n" "click [0-9]+ [0-9]+ link2"

    # the drop-down list opens right under its box
    local sx=$((OX + Sx + 10)) row=$((OY + Sb + ROW1))
    n=$(mark); pointer click:$SEL wait:0.5; shot dropdown; pointer click:$sx,$((row + 2 * ROWSTEP))
    expect "drop-down list: click the third option" "$n" "selected three"
    expect_pixel "screen: the list is drawn under the drop-down box" dropdown $((OX + Sx + 60)) $row '!ffffff'
    n=$(mark); pointer click:$SEL wait:0.5 move:$sx,$((row + ROWSTEP)) wait:0.4 down:left up:left
    expect "drop-down list: hover, then click the second option" "$n" "selected two"
    n=$(mark); pointer click:$SEL wait:0.5 key:Down wait:0.2 key:Return
    expect "drop-down list: by keyboard" "$n" "selected three"
    n=$(mark); pointer click:$L1
    expect "a link works after the drop-down list" "$n" "mousedown [0-9]+ [0-9]+ link1 buttons=1.*click"

    # the page's menu opens at the pointer
    local ex=$((OX + 700)) ey=$((OY + 120))
    pointer click:$L2
    n=$(mark); pointer click:$ex,$ey,right wait:0.5; shot menu; pointer click:$((ex + BACKX)),$((ey + BACKY))
    expect "menu: Back (goes back one page)" "$n" "navigated #one"
    pointer click:$ex,$ey,right wait:0.5 click:$((ex + 100)),$((ey + 2))
    n=$(mark); pointer click:$ex,$ey,right wait:0.3 key:Escape
    expect "no stuck button after clicking a menu's edge" "$n" "contextmenu [0-9]+ [0-9]+ BODY buttons=2"
    n=$(mark); pointer click:$ex,$ey,right wait:0.4 click:$((OX + 600)),$((OY + 600)) wait:0.3 click:$L2
    expect "a link works after dismissing a menu on the page" "$n" "mousedown [0-9]+ [0-9]+ link2 buttons=1.*click [0-9]+ [0-9]+ link2"
    n=$(mark); pointer click:$ex,$ey,right wait:0.4 key:Escape wait:0.3 click:$L3
    expect "Escape closes the menu; the next click works" "$n" "click [0-9]+ [0-9]+ link3"

    n=$(mark); pointer move:$L2 wait:2 click:$L3
    expect "a link works while a tooltip shows" "$n" "click [0-9]+ [0-9]+ link3"

    n=$(mark); pointer type:w95
    expect "typing reaches the page" "$n" "key w.*key 9.*key 5"
}
suite_input() { say "input: Chromium"; BROWSER=chromium; browser_suite; }
suite_firefox() { say "input: Firefox"; BROWSER=firefox; browser_suite; }

suite_windows() {
    say "windows: two GTK windows (with header bars: their own title bars)"
    fresh
    start_probe A headerbar cc0000 || return
    local n m a_size
    a_size=$(last_size A)
    locate_probe A 240 228 || return
    local AX=$PX AY=$PY
    ok "a window opens where it's placed (drawing area at $AX,$AY)"

    n=$(pmark A); start_probe B headerbar 0000cc || return
    pexpect "a new window gets the keyboard" B 0 "focus in"
    pexpect "the window before loses it" A "$n" "focus out"
    query list | grep -q "^B|.*activated" && ! query list | grep -q "^A|.*activated"
    expect_true $? "the window list shows the new window active" "$(query list | tr '\n' ' ')"

    # A's left edge is still visible next to B: clicking there brings it up
    n=$(pmark A); m=$(pmark B); pointer click:$((AX + 10)),$((AY + 150))
    pexpect "clicking a window behind gives it the keyboard" A "$n" "focus in"
    shot raised
    expect_pixel "and brings it to the front" raised $((AX + 200)) $((AY + 200)) cc0000
    n=$(pmark A); m=$(pmark B); pointer type:k
    pexpect "keys go to the active window" A "$n" "key k"
    pexpect_not "and not to the other" B "$m" "key"

    n=$(pmark A); query maximize A; sleep 0.8
    pexpect "maximize (from the window list)" A "$n" "state maximized"
    [ "$(last_size A)" = "1280x800" ]; expect_true $? "maximized fills the screen" "size is $(last_size A)"
    shot maximized
    expect_pixel "and is drawn over all of it" maximized 1270 790 cc0000
    n=$(pmark A); query unmaximize A; sleep 0.8
    [ "$(last_size A)" = "$a_size" ]; expect_true $? "restore gives back its size" "size is $(last_size A), was $a_size"

    # B alone covers its bottom right corner
    local bx=$((AX + 30 + 395)) by=$((AY + 30 + 295))
    shot before-minimize
    expect_pixel "(B's corner shows)" before-minimize $bx $by 0000cc
    query minimize B; sleep 0.5
    shot minimized
    expect_pixel "minimize hides the window" minimized $bx $by 000000
    query list | grep -q "^B|.*minimized"; expect_true $? "and the list says minimized" "$(query list | tr '\n' ' ')"
    m=$(pmark B); query unminimize B; sleep 0.5
    shot restored
    expect_pixel "restoring shows it again" restored $bx $by 0000cc
    pexpect "and gives it the keyboard" B "$m" "focus in"

    # moving: drag B's title bar (GTK draws it, and asks us to move)
    locate_probe B $((AX + 200)) $((AY + 200)) || return
    local bx0=$PX by0=$PY
    # (the window follows from where GTK starts the move, a few pixels in:
    # its drag threshold)
    drag $((bx0 + 150)) $((by0 - 25)) $((bx0 + 250)) $((by0 + 25))
    locate_probe B $((bx0 + 200)) $((by0 + 200)) || return
    near "$PX" $((bx0 + 100)) 12 && near "$PY" $((by0 + 50)) 12
    expect_true $? "dragging the title bar moves the window" "moved to $PX,$PY, expected about $((bx0 + 100)),$((by0 + 50))"

    # resizing: drag the bottom right corner (GTK's resize border is just outside)
    local size0 w0 h0 size1
    size0=$(last_size B); w0=${size0%x*}; h0=${size0#*x}
    local cx=$((PX + 400 + 4)) cy=$((PY + 300 + 4))
    drag $cx $cy $((cx + 100)) $((cy + 50)); sleep 0.3
    size1=$(last_size B)
    near "${size1%x*}" $((w0 + 100)) 12 && near "${size1#*x}" $((h0 + 50)) 12
    expect_true $? "dragging the corner resizes" "size $size0 -> $size1, expected about +100,+50"

    query close A; sleep 0.8
    ! kill -0 "$PID_A" 2>/dev/null; expect_true $? "close (from the window list) closes the program" "A still runs"
    ! query list | grep -q "^A|"; expect_true $? "and it leaves the list" "$(query list | tr '\n' ' ')"
}

suite_popups() {
    say "popups: GTK menus"
    fresh
    start_probe A wayland cc0000 || return
    local n
    # the menu opens at the pointer; items are 25 pixels apart from 18 down
    n=$(pmark A); pointer click:200,200,right wait:0.5 click:250,243
    pexpect "a menu item by mouse" A "$n" "menu Second"
    n=$(pmark A); pointer click:200,200,right wait:0.5 key:Down key:Down key:Down key:Return
    pexpect "a menu by keyboard" A "$n" "menu Third"
    n=$(pmark A); pointer type:z
    pexpect "the keyboard goes back to the window" A "$n" "key z"
    n=$(pmark A); pointer click:200,200,right wait:0.5 key:Escape wait:0.3 click:300,300
    pexpect "Escape closes a menu" A "$n" "press 1 .*release 1"
    n=$(pmark A); pointer click:200,200,right wait:0.5 click:1000,600 wait:0.3 click:300,300
    pexpect "clicking outside closes a menu" A "$n" "press 1 .*release 1"

    # at the screen's corner the menu must open the other way, all on screen
    query maximize A; sleep 0.8
    n=$(pmark A); pointer click:1270,790,right wait:0.6; shot corner
    expect_pixel "a menu at the corner opens inward (drawn up and left)" corner 1220 720 '!cc0000'
    pointer key:Down key:Return
    pexpect "and it works" A "$n" "menu First"
}

suite_x11() {
    say "x11: an X11 GTK window (Xwayland)"
    fresh
    [ -n "$XDISPLAY" ] || { bad "Xwayland" "the compositor has no X11 display"; return; }
    start_probe X x11 00aa00 || return
    ok "an X11 program starts (Xwayland on $XDISPLAY)"
    query list | grep -q "^X|"; expect_true $? "it's in the window list" "$(query list | tr '\n' ' ')"
    locate_probe X 240 228 || return
    local XX=$PX XY=$PY n
    n=$(pmark X); pointer click:$((XX + 100)),$((XY + 50))
    pexpect "clicks land where they're drawn" X "$n" "press 1 100 50.*release 1 100 50"
    away; shot x11   # (the pointer out of the picture: its tip is over that very pixel)
    expect_pixel "it's drawn where it gets clicks" x11 $((XX + 100)) $((XY + 50)) 00aa00
    n=$(pmark X); pointer move:$((XX + 100)),$((XY + 50)) wheel:2
    pexpect "the wheel" X "$n" "scroll (down|0\.0 1\.0)"
    n=$(pmark X); pointer type:xy
    pexpect "typing" X "$n" "key x.*key y"
    n=$(pmark X); pointer click:$((XX + 100)),$((XY + 50)),right wait:0.6 key:Down key:Down key:Return
    pexpect "its menu, by keyboard" X "$n" "menu Second"

    # an X11 program changing its class (WM_CLASS) once its window is up, as
    # LibreOffice does: the window list follows (this once ended the desktop)
    DISPLAY=$XDISPLAY python3 - <<'PY' 2>"$WORK/$SUITE-class.log"
import subprocess, sys
wid = None
for line in subprocess.run(["xprop", "-root", "_NET_CLIENT_LIST"], capture_output=True, text=True).stdout.split("#")[-1].split(","):
    w = line.strip()
    if w and "= \"X\"" in subprocess.run(["xprop", "-id", w, "WM_NAME"], capture_output=True, text=True).stdout:
        wid = w
if not wid:
    sys.exit("no X11 window titled X")
sys.exit(subprocess.run(["xprop", "-id", wid, "-f", "WM_CLASS", "8s", "-set", "WM_CLASS", "renamed95"]).returncode)
PY
    sleep 0.6
    kill -0 "$COMP_PID" 2>/dev/null; expect_true $? "an X11 window changing its class: the desktop keeps running" "the compositor ended: $(cat "$WORK/$SUITE-class.log")"
    query list | grep -q "^X|renamed95|"; expect_true $? "and the window list has the new class" "$(query list | tr '\n' ' ') $(cat "$WORK/$SUITE-class.log")"

    # an X11 window made a menu (override-redirect) before it shows, as
    # ImageMagick's display does, and a menu made a window (raising the first
    # as a window once ended the desktop: a wlroots assertion)
    env -u WAYLAND_DISPLAY DISPLAY="$XDISPLAY" "$XFLIP" >"$WORK/$SUITE-xflip.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 25); do grep -q shown "$WORK/$SUITE-xflip.log" && break; sleep 0.2; done
    sleep 0.6
    kill -0 "$COMP_PID" 2>/dev/null; expect_true $? "X11 windows becoming menus and back: the desktop keeps running" "the compositor ended: $(grep -i "assert\|crashed" "$CLOG" | head -2)"
    away; shot xflip
    expect_pixel "the window made a menu shows where it put itself, with no frame" xflip 360 330 00aa00
    query list | grep -q "^XFLIP|"; expect_true $? "the menu made a window is a window (in the window list)" "$(query list | tr '\n' ' ')"
    kill "${PIDS[-1]}" 2>/dev/null; sleep 0.3   # (out of the way of the clicks below)

    start_probe W headerbar 0000cc || return   # (it takes the keyboard as it opens)
    n=$(pmark X); pointer click:$((XX + 5)),$((XY + 100))
    pexpect "clicking the X11 window takes the keyboard from Wayland" X "$n" "focus in"
    # the Wayland window is 30 pixels further down and right (and X11 GTK has
    # no title bar), so its bottom right corner is its own
    n=$(pmark X); m=$(pmark W); pointer click:$((XX + 415)),$((XY + 350))
    pexpect "clicking a Wayland window takes it from X11" X "$n" "focus out"
    pexpect "(the Wayland window got the click)" W "$m" "press 1"
    n=$(pmark X); pointer click:$((XX + 5)),$((XY + 100))
    pointer type:q
    pexpect "and back again, with the keys" X "$n" "focus in.*key q"

    # xterm: what's typed in it reaches its program (here: a line it writes
    # to a file)
    local typed=$WORK/xterm-typed
    env -u WAYLAND_DISPLAY DISPLAY="$XDISPLAY" xterm -e sh -c "read line; echo \"\$line\" > $typed" \
        >"$WORK/xterm.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 50); do query list | grep -q "xterm\|XTerm" && break; sleep 0.2; done
    sleep 1
    pointer type:"hello xterm" key:Return wait:0.5
    [ "$(cat "$typed" 2>/dev/null)" = "hello xterm" ]
    expect_true $? "xterm: typing reaches the program in it" "it got: $(cat "$typed" 2>/dev/null)"
}

suite_clipboard() {
    say "clipboard: Wayland and X11"
    fresh
    start_probe A wayland cc0000 || return
    start_probe B wayland 0000cc || return
    start_probe X x11 00aa00 || return
    local n
    # As people do it: bring the window forward (as from the taskbar), press
    # a key in it (the clipboard needs a recent input), then copy or paste.
    use() { query activate "$1"; sleep 0.3; pointer type:c; }
    use A; probe_cmd A "copy from-a"
    use B; n=$(pmark B); probe_cmd B paste
    pexpect "copy and paste between Wayland programs" B "$n" "clipboard from-a"
    use X; n=$(pmark X); probe_cmd X paste
    pexpect "from Wayland to X11" X "$n" "clipboard from-a"
    use X; probe_cmd X "copy from-x"
    use B; n=$(pmark B); probe_cmd B paste
    pexpect "from X11 to Wayland" B "$n" "clipboard from-x"
    use A; probe_cmd A "select prim-a"
    use B; n=$(pmark B); probe_cmd B paste-primary
    pexpect "the primary selection (middle-click paste)" B "$n" "primary prim-a"
    use X; n=$(pmark X); probe_cmd X paste-primary
    pexpect "the primary selection, Wayland to X11" X "$n" "primary prim-a"
}

suite_qt() {
    say "qt: a Qt window (the toolkit of Wayland 95's own apps)"
    fresh
    start_probe Q qt cc0000 || return
    locate_probe Q 240 228 || return
    local QX=$PX QY=$PY n
    n=$(pmark Q); pointer click:$((QX + 100)),$((QY + 50))
    pexpect "clicks land where they're drawn" Q "$n" "press 1 100 50.*release 1 100 50"
    n=$(pmark Q); pointer move:$((QX + 100)),$((QY + 50)) wheel:2
    pexpect "the wheel" Q "$n" "scroll down.*scroll down"
    n=$(pmark Q); pointer type:qt
    pexpect "typing" Q "$n" "key q.*key t"
    # its menu opens at the pointer; items 25 pixels apart from 13 down
    local mx=$((QX + 150)) my=$((QY + 100))
    n=$(pmark Q); pointer click:$mx,$my,right wait:0.5 click:$((mx + 50)),$((my + 38))
    pexpect "a menu item by mouse" Q "$n" "menu Second"
    n=$(pmark Q); pointer click:$mx,$my,right wait:0.5 key:Down key:Down key:Return
    pexpect "a menu by keyboard" Q "$n" "menu Second"
    n=$(pmark Q); pointer type:k
    pexpect "the keyboard goes back to the window" Q "$n" "key k"

    start_probe G wayland 0000cc || return
    use() { query activate "$1"; sleep 0.3; pointer type:c; }
    use Q; probe_cmd Q "copy from-qt"
    use G; n=$(pmark G); probe_cmd G paste
    pexpect "clipboard: Qt to GTK" G "$n" "clipboard from-qt"
    use G; probe_cmd G "copy from-gtk"
    use Q; n=$(pmark Q); probe_cmd Q paste
    pexpect "clipboard: GTK to Qt" Q "$n" "clipboard from-gtk"
    use Q; probe_cmd Q "select prim-qt"
    use G; n=$(pmark G); probe_cmd G paste-primary
    pexpect "primary selection: Qt to GTK" G "$n" "primary prim-qt"
}

# whether a region (W H X Y) differs between two screenshots
differs() { # SHOT1 SHOT2 W H X Y
    local a=$WORK/$SUITE-$1-crop.png b=$WORK/$SUITE-$2-crop.png d
    magick "$WORK/$SUITE-$1.png" -crop "$3x$4+$5+$6" +repage "$a" && magick "$WORK/$SUITE-$2.png" -crop "$3x$4+$5+$6" +repage "$b" || return 1
    d=$(magick compare -metric AE "$a" "$b" null: 2>&1 | cut -d' ' -f1)
    [ "${d%.*}" -gt 500 ] 2>/dev/null
}

suite_vscode() {
    say "vscode: VS Code (Electron)"
    command -v code >/dev/null || { bad "VS Code" "not installed"; return; }
    fresh
    local file=$WORK/note.txt
    seq 1 300 | sed 's/^/line /' >"$file"
    WAYLAND_DISPLAY=$SOCKET code --ozone-platform=wayland --user-data-dir="$WORK/vscode-data" \
        --extensions-dir="$WORK/vscode-ext" --disable-workspace-trust --skip-welcome --skip-release-notes \
        --disable-gpu --new-window "$file" >"$WORK/vscode.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 60); do query list | grep -q "note.txt" && break; sleep 0.5; done
    query list | grep -q "note.txt"; expect_true $? "VS Code opens a window with the file" "$(query list | tr '\n' ' ')"
    sleep 3
    # scrolling the editor
    shot before-wheel
    pointer move:500,400 wheel:5 wait:0.8
    shot after-wheel
    differs before-wheel after-wheel 300 500 80 100   # the line numbers and text
    expect_true $? "the wheel scrolls the editor" "the editor didn't change"
    pointer wheel:-5 wait:0.8
    # typing and Ctrl+S save
    pointer key:ctrl+Home type:"hello code" key:Return key:ctrl+s wait:1.5
    head -1 "$file" | grep -q "^hello code$"
    expect_true $? "typing, and Ctrl+S saves" "the file starts: $(head -1 "$file")"
    # stop its helper processes along with it
    pkill -f -- "--user-data-dir=$WORK/vscode-data" 2>/dev/null
}


# --- window frames (compositor/decoration.c) -------------------------------------
# A Win95 frame around a window whose drawing area is at X,Y and W x H: the
# border is 3 pixels, the title bar 22 (from 25 above the drawing area to 3
# above), its buttons 16x14 at the right end.
title_y() { echo $(($1 - 11)); }               # Y -> the title bar's middle
close_x() { echo $(($1 + $2 - 11)); }          # X W -> the close button's middle
max_x() { echo $(($1 + $2 - 29)); }
min_x() { echo $(($1 + $2 - 47)); }
size_of() { last_size "$1"; }
away() { pointer move:1275,795; }              # the pointer out of the screenshots

suite_frames() {
    say "frames: Win95 window frames"
    fresh
    start_probe A qt cc0000 || return
    locate_probe A 300 250 || return
    local AX=$PX AY=$PY size W H n
    size=$(size_of A); W=${size%x*}; H=${size#*x}
    start_probe B qt 0000cc || return
    locate_probe B $((AX + 200)) $((AY + 200)) || return
    local BX=$PX BY=$PY
    away; shot two

    # the look: Bevel.qml's colours, the title gradients of the standard scheme
    expect_pixel "the frame's outer corner is white" two $((BX - 3)) $((BY - 25)) ffffff
    expect_pixel "then light grey" two $((BX - 2)) $((BY - 24)) dfdfdf
    expect_pixel "then the face" two $((BX - 1)) $((BY - 23)) c0c0c0
    expect_pixel "the bottom right edge is black" two $((BX + W + 2)) $((BY + H + 2)) 000000
    expect_pixel "inside it dark grey" two $((BX + W + 1)) $((BY + H + 1)) 808080
    expect_color "the active window's title starts navy" two $BX $((BY - 12)) 000080
    expect_color "and fades to blue (right of the close button)" two $((BX + W - 2)) $((BY - 12)) 1084d0
    expect_color "the inactive window's title is grey" two $AX $((AY - 12)) 808080
    expect_pixel "the close button is drawn (its face)" two $(($(close_x $BX $W) - 6)) $(($(title_y $BY) - 4)) c0c0c0
    expect_pixel "with its X" two $(($(close_x $BX $W) - 4)) $(($(title_y $BY) - 4)) 000000

    # a click on the frame activates its window
    n=$(pmark A); pointer click:$((AX + 30)),$(title_y $AY); away
    pexpect "clicking a title bar activates the window" A "$n" "focus in"
    shot activated
    expect_color "its title turns navy" activated $AX $((AY - 12)) 000080
    expect_color "and the other's grey (its right end shows)" activated $((BX + W - 2)) $((BY - 12)) b5b5b5

    # moving by the title bar: exactly with the pointer (no threshold)
    drag $((AX + 60)) $(title_y $AY) $((AX + 60 + 150)) $(($(title_y $AY) + 80))
    locate_probe A $((AX + 150 + 50)) $((AY + 80 + 50)) || return
    [ "$PX" -eq $((AX + 150)) ] && [ "$PY" -eq $((AY + 80)) ]
    expect_true $? "dragging the title bar moves the window" "moved to $PX,$PY, expected $((AX + 150)),$((AY + 80))"
    AX=$PX; AY=$PY

    # resizing from the frame's edges, and from just outside them
    drag $((AX + W + 1)) $((AY + H + 1)) $((AX + W + 61)) $((AY + H + 41)); sleep 0.3
    [ "$(size_of A)" = "$((W + 60))x$((H + 40))" ]
    expect_true $? "dragging the bottom right corner resizes" "size $(size_of A), expected $((W + 60))x$((H + 40))"
    W=$((W + 60)); H=$((H + 40))
    drag $((AX - 2)) $((AY + 100)) $((AX - 42)) $((AY + 100)); sleep 0.3
    [ "$(size_of A)" = "$((W + 40))x$H" ]
    expect_true $? "dragging the left edge resizes" "size $(size_of A), expected $((W + 40))x$H"
    locate_probe A $((AX + 20)) $((AY + 100)) || return
    [ "$PX" -eq $((AX - 40)) ] && [ "$PY" -eq "$AY" ]
    expect_true $? "and the right edge stays put" "drawing area at $PX,$PY, expected $((AX - 40)),$AY"
    AX=$PX; W=$((W + 40))
    drag $((AX + W + 5)) $((AY + 100)) $((AX + W + 35)) $((AY + 100)); sleep 0.3
    [ "$(size_of A)" = "$((W + 30))x$H" ]
    expect_true $? "the grab zone just outside the border resizes too" "size $(size_of A), expected $((W + 30))x$H"
    W=$((W + 30))

    # the buttons
    n=$(pmark A); pointer click:$(max_x $AX $W),$(title_y $AY) wait:0.5; away
    pexpect "the maximize button maximizes" A "$n" "state maximized"
    [ "$(size_of A)" = "1280x778" ]; expect_true $? "the window fills the screen below its title bar" "size $(size_of A)"
    shot maximized
    expect_color "the title bar is at the top of the screen" maximized 2 11 000080
    expect_pixel "and the window's drawing fills the rest" maximized 640 790 cc0000
    drag 400 11 600 200; sleep 0.3
    grep "^EVT state" "$WORK/$SUITE-A.log" | tail -1 | grep -q maximized
    expect_true $? "a maximized window doesn't move by its title bar (as Win95)" "it was restored"
    n=$(pmark A); pointer click:$(max_x 0 1280),$(title_y 22) wait:0.5
    [ "$(size_of A)" = "${W}x$H" ]; expect_true $? "the same button restores it" "size $(size_of A), expected ${W}x$H"
    locate_probe A $((AX + 20)) $((AY + 100)) || return
    [ "$PX" -eq "$AX" ] && [ "$PY" -eq "$AY" ]; expect_true $? "to where it was" "at $PX,$PY, expected $AX,$AY"

    n=$(pmark A); pointer click:$((AX + 100)),$(title_y $AY) click:$((AX + 100)),$(title_y $AY) wait:0.5
    pexpect "double-clicking the title bar maximizes" A "$n" "state maximized"
    pointer click:640,11 click:640,11 wait:0.5
    [ "$(size_of A)" = "${W}x$H" ]; expect_true $? "and double-clicking again restores" "size $(size_of A)"

    pointer click:$(min_x $AX $W),$(title_y $AY) wait:0.5; away
    query list | grep -q "^A|.*minimized"; expect_true $? "the minimize button minimizes" "$(query list | tr '\n' ' ')"
    shot minimized
    expect_pixel "and the window is gone from the screen" minimized $((AX + W - 10)) $((AY + H - 10)) 000000
    query unminimize A; sleep 0.5

    # a button only acts if let go over it
    pointer move:$(close_x $AX $W),$(title_y $AY) down:left move:$((AX + 100)),$((AY + 100)) up:left wait:0.5
    kill -0 "$PID_A" 2>/dev/null; expect_true $? "pressing close and moving off doesn't close" "A closed"
    pointer move:$(close_x $AX $W),$(title_y $AY) down:left wait:0.3; shot pressed; pointer up:left wait:0.8
    expect_pixel "a held button looks pressed (grey outer top left)" pressed $(($(close_x $AX $W) - 8)) $(($(title_y $AY) - 7)) 808080
    expect_pixel "(black inside it)" pressed $(($(close_x $AX $W) - 7)) $(($(title_y $AY) - 6)) 000000
    ! kill -0 "$PID_A" 2>/dev/null; expect_true $? "the close button closes the program" "A still runs"

    # who gets a frame: not programs that draw their own (a GTK header bar)...
    start_probe G headerbar 00cc00 || return
    locate_probe G 300 250 || return
    away; shot gtk
    local c; c=$(pixel gtk $((PX + 5)) $((PY - 11)))
    [ -n "$c" ] && [ $((16#${c:0:2})) -gt 192 ]
    expect_true $? "a GTK window with a header bar keeps it (no Win95 frame)" "pixel above it is $c"
    pointer key:alt+F4 wait:0.6
    # ...but a plain GTK window asks for one (KDE's server-decoration)
    start_probe P wayland 00cc00 || return
    locate_probe P 300 250 || return
    away; shot gtk-plain
    expect_color "a plain GTK window gets the Win95 frame" gtk-plain $PX $((PY - 12)) 000080
    expect_pixel "(its border too)" gtk-plain $((PX - 3)) $((PY - 25)) ffffff
    size=$(size_of P)
    pointer click:$(close_x $PX ${size%x*}),$(title_y $PY) wait:1
    ! kill -0 "$PID_P" 2>/dev/null; expect_true $? "its close button closes it" "P still runs"
    # ...but X11 programs do
    start_probe X x11 cc6600 || return
    locate_probe X 300 250 || return   # (the newest window, on top)
    away; shot x11
    expect_color "an X11 window gets the Win95 frame" x11 $PX $((PY - 12)) 000080
    size=$(size_of X)
    pointer click:$(close_x $PX ${size%x*}),$(title_y $PY) wait:1
    ! kill -0 "$PID_X" 2>/dev/null; expect_true $? "its close button closes it" "X still runs"
}

# --- snapping a window to half the screen ---------------------------------------
# a drag in small steps that keeps the button down at the end: drag_hold X1 Y1 X2 Y2
drag_hold() {
    local steps=20 i args=("move:$1,$2" "down:left")
    for i in $(seq 1 $steps); do
        args+=("move:$(($1 + ($3 - $1) * i / steps)),$(($2 + ($4 - $2) * i / steps))")
    done
    pointer "${args[@]}" wait:0.3
}
suite_snap() {
    say "snap: dragging a window to the screen's left or right edge"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    start_shell || return   # (the taskbar: the usable area is 1280x766)
    start_probe A qt cc0000 || return
    locate_probe A 300 250 || return
    local AX=$PX AY=$PY size W H n fx
    size=$(size_of A); W=${size%x*}; H=${size#*x}
    # the halves, less the frame: 3-pixel borders, 22-pixel title bar
    local SW=634 SH=738 LX=3 RX=643 SY=25

    # to the left edge: an outline shows the half while the button is held
    drag_hold $((AX + 60)) $(title_y $AY) 0 $(title_y $AY)
    shot left-held
    expect_pixel "at the left edge, the outline shows (black...)" left-held 2 400 000000
    expect_pixel "(...and white: the Win95 halftone)" left-held 3 400 ffffff
    expect_pixel "its right side is at the screen's middle" left-held 638 400 000000
    expect_pixel "(and inside it)" left-held 637 401 000000
    expect_pixel "its bottom is above the taskbar" left-held 300 764 000000
    expect_pixel "and the taskbar isn't covered" left-held 300 780 c0c0c0
    pointer up:left wait:0.6
    [ "$(size_of A)" = "${SW}x$SH" ]; expect_true $? "let go there: the window takes the left half" "size $(size_of A), expected ${SW}x$SH"
    locate_probe A 300 300 || return
    [ "$PX" -eq $LX ] && [ "$PY" -eq $SY ]; expect_true $? "in the top left corner" "at $PX,$PY, expected $LX,$SY"
    away; shot left
    expect_pixel "the outline is gone" left 1 400 dfdfdf
    expect_pixel "and the frame fits the half (its right edge)" left 639 400 000000
    expect_pixel "the desktop shows right of it" left 641 400 008080

    # a click on its title bar leaves it be
    pointer click:300,$(title_y $SY) wait:0.6
    [ "$(size_of A)" = "${SW}x$SH" ]; expect_true $? "a click on a snapped window's title bar doesn't restore it" "size $(size_of A)"

    # dragging it off: its size from before, under the pointer
    fx=$(( (300 - LX) * W / SW ))
    drag 300 $(title_y $SY) 700 300; sleep 0.5
    [ "$(size_of A)" = "${W}x$H" ]; expect_true $? "dragged off the edge, it gets its size back" "size $(size_of A), expected ${W}x$H"
    locate_probe A 700 $((300 + 30)) || return
    near "$PX" $((700 - fx)) 2 && [ "$PY" -eq $((300 + SY - $(title_y $SY))) ]
    expect_true $? "with the pointer still on its title bar, as far across" "at $PX,$PY, expected about $((700 - fx)),$((300 + SY - $(title_y $SY)))"
    AX=$PX; AY=$PY

    # to an edge and away again before letting go: no snap
    drag_hold $((AX + 60)) $(title_y $AY) 0 $(title_y $AY)
    pointer move:100,$(title_y $AY) move:300,$(title_y $AY) wait:0.3
    shot left-away
    expect_pixel "moving away from the edge takes the outline away" left-away 2 700 '!000000'
    expect_pixel "(all of it)" left-away 3 700 '!ffffff'
    pointer up:left wait:0.6
    [ "$(size_of A)" = "${W}x$H" ]; expect_true $? "and letting go there doesn't snap" "size $(size_of A), expected ${W}x$H"
    locate_probe A 300 $(($(title_y $AY) + 30)) || return
    AX=$PX; AY=$PY

    # the right edge
    drag_hold $((AX + 60)) $(title_y $AY) 1279 $(title_y $AY)
    shot right-held
    expect_pixel "at the right edge, the outline shows the right half" right-held 1278 400 000000
    expect_pixel "(its left side at the middle)" right-held 641 400 ffffff
    pointer up:left wait:0.6
    [ "$(size_of A)" = "${SW}x$SH" ]; expect_true $? "let go: the window takes the right half" "size $(size_of A), expected ${SW}x$SH"
    locate_probe A 900 300 || return
    [ "$PX" -eq $RX ] && [ "$PY" -eq $SY ]; expect_true $? "next to the middle, at the top" "at $PX,$PY, expected $RX,$SY"

    # maximized and restored: back to the half
    pointer click:900,$(title_y $SY) click:900,$(title_y $SY) wait:0.6
    [ "$(size_of A)" = "1280x744" ]; expect_true $? "a snapped window maximizes" "size $(size_of A)"
    pointer click:640,11 click:640,11 wait:0.6
    [ "$(size_of A)" = "${SW}x$SH" ]; expect_true $? "and restores to its half" "size $(size_of A), expected ${SW}x$SH"
    drag 900 $(title_y $SY) 700 400; sleep 0.5
    [ "$(size_of A)" = "${W}x$H" ]; expect_true $? "then dragged off, to its size from before snapping" "size $(size_of A), expected ${W}x$H"

    # an X11 window
    [ -n "$XDISPLAY" ] || { bad "Xwayland" "the compositor has no X11 display"; return; }
    start_probe X x11 00aa00 || return
    locate_probe X 400 300 || return
    local XX=$PX XY=$PY xw xh
    size=$(size_of X); xw=${size%x*}; xh=${size#*x}
    drag $((XX + 60)) $(title_y $XY) 0 $(title_y $XY); sleep 0.5
    [ "$(size_of X)" = "${SW}x$SH" ]; expect_true $? "X11: dragged to the left edge, it takes the left half" "size $(size_of X), expected ${SW}x$SH"
    locate_probe X 300 300 || return
    [ "$PX" -eq $LX ] && [ "$PY" -eq $SY ]; expect_true $? "X11: in the top left corner" "at $PX,$PY, expected $LX,$SY"
    drag 300 $(title_y $SY) 500 400; sleep 0.5
    [ "$(size_of X)" = "${xw}x$xh" ]; expect_true $? "X11: dragged off, it gets its size back" "size $(size_of X), expected ${xw}x$xh"
    locate_probe X 500 $((400 + 30)) || return
    [ "$PY" -eq $((400 + SY - $(title_y $SY))) ]; expect_true $? "X11: under the pointer" "at $PX,$PY"
    drag $((PX + 60)) $(title_y $PY) 1279 $(title_y $PY); sleep 0.5
    locate_probe X 900 300 || return
    [ "$(size_of X)" = "${SW}x$SH" ] && [ "$PX" -eq $RX ] && [ "$PY" -eq $SY ]
    expect_true $? "X11: and to the right half" "size $(size_of X) at $PX,$PY"

    # a window that draws its own title bar (a GTK header bar) moves itself
    # by asking: it snaps the same, with no frame around it
    start_probe G headerbar 0000cc || return
    locate_probe G 300 300 || return
    local gsize; gsize=$(size_of G)
    drag $((PX + 60)) $((PY - 15)) 0 $((PY - 15)); sleep 0.6
    away; shot gtk-left
    locate_probe G 300 400 || return
    [ "$PX" -eq 0 ]; expect_true $? "a GTK window snaps to the left half too" "drawing area at $PX,$PY"
    expect_pixel "(to the middle)" gtk-left 638 400 0000cc
    expect_pixel "and no further" gtk-left 642 400 '!0000cc'
    drag 300 $((PY - 15)) 500 400; sleep 0.6
    [ "$(size_of G)" = "$gsize" ]; expect_true $? "dragged off, it gets its size back" "size $(size_of G), expected $gsize"
}

# --- windows open where they were (places.c) -----------------------------------
# the line windows.tsv has for a window: STATE X Y W H (or nothing)
place_of() { # APP TITLE
    awk -F '\t' -v a="$1" -v t="$2" '$6 == a && $7 == t { print $1, $2, $3, $4, $5; exit }' "$CONFIG/wayland95/windows.tsv" 2>/dev/null
}
app_of() { query list | awk -F '|' -v t="$1" '$1 == t { print $2; exit }'; }
gone() { # PROBE: closed, and the window gone from the list
    eval "kill \$PID_$1" 2>/dev/null
    for _ in $(seq 20); do query list | grep -q "^$1|" || break; sleep 0.1; done
}
suite_places() {
    say "places: windows open where they were last"
    fresh
    start_probe A qt cc0000 || return
    local app size W H MX MY BW BH XX XY xsize
    app=$(app_of A)
    locate_probe A 300 250 || return
    size=$(size_of A); W=${size%x*}; H=${size#*x}
    # moved, and made bigger from its bottom right corner
    drag $((PX + 60)) $(title_y $PY) $((PX + 260)) $(($(title_y $PY) + 150)); sleep 0.5
    locate_probe A $((PX + 300)) $((PY + 200)) || return
    MX=$PX; MY=$PY
    drag $((MX + W + 1)) $((MY + H + 1)) $((MX + W + 81)) $((MY + H + 61)); sleep 0.6
    BW=$((W + 80)); BH=$((H + 60))
    [ "$(size_of A)" = "${BW}x$BH" ]; expect_true $? "(moved and resized)" "size $(size_of A), expected ${BW}x$BH"
    sleep 2
    [ "$(place_of "$app" A)" = "normal $MX $MY $BW $BH" ]
    expect_true $? "a moment later its place and size are in windows.tsv" "$(place_of "$app" A), expected normal $MX $MY $BW $BH"

    gone A
    start_probe A qt cc0000 || return
    locate_probe A $((MX + 40)) $((MY + 40)) || return
    [ "$PX" -eq "$MX" ] && [ "$PY" -eq "$MY" ] && [ "$(size_of A)" = "${BW}x$BH" ]
    expect_true $? "opened again, it's where it was, as big" "at $PX,$PY $(size_of A), expected $MX,$MY ${BW}x$BH"

    # another window of the program: cascaded from it, not on top of it
    start_probe A2 qt 00cc00 || return
    locate_probe A2 $((MX + 70)) $((MY + 70)) || return
    [ "$PX" -eq $((MX + 30)) ] && [ "$PY" -eq $((MY + 30)) ]
    expect_true $? "a second window of the program is cascaded from the first" "at $PX,$PY, expected $((MX + 30)),$((MY + 30))"
    gone A2

    # maximized
    pointer click:$((MX + 60)),$(title_y $MY) click:$((MX + 60)),$(title_y $MY) wait:0.6
    query list | grep -q "^A|.*maximized"; expect_true $? "(maximized)" "$(query list | tr '\n' ' ')"
    sleep 2; gone A
    start_probe A qt cc0000 || return
    query list | grep -q "^A|.*maximized" && [ "$(size_of A)" = "1280x778" ]
    expect_true $? "maximized when it closed, it opens maximized" "$(query list | grep "^A|") $(size_of A)"
    query unmaximize A; sleep 0.6
    [ "$(size_of A)" = "${BW}x$BH" ]; expect_true $? "and restores to its size from before" "size $(size_of A), expected ${BW}x$BH"

    # snapped to the left half, then the desktop ends (a logout) and starts
    # again: a snapped window comes back snapped
    locate_probe A $((MX + 40)) $((MY + 40)) || return
    drag $((PX + 60)) $(title_y $PY) 0 $(title_y $PY); sleep 0.6
    [ "$(size_of A)" = "634x772" ]; expect_true $? "(snapped to the left half)" "size $(size_of A)"
    if [ -n "$XDISPLAY" ] && start_probe X qtx11 0000cc; then
        locate_probe X 400 300 || return
        drag $((PX + 60)) $(title_y $PY) $((PX + 360)) $(($(title_y $PY) + 100)); sleep 0.5
        locate_probe X $((PX + 340)) $((PY + 130)) || return
        XX=$PX; XY=$PY; xsize=$(size_of X)
    fi
    stop_all   # (SIGTERM: what's waiting is written as it stops)
    place_of "$app" A | grep -qE "^left -?[0-9]+ -?[0-9]+ $BW $BH$"
    expect_true $? "written as the desktop stops (snapped, and its size from before)" "$(place_of "$app" A)"
    local seed=$WORK/places-seed.tsv
    cp "$CONFIG/wayland95/windows.tsv" "$seed"
    SEED_PLACES=$seed fresh
    start_probe A qt cc0000 || return
    locate_probe A 300 300 || return
    [ "$(size_of A)" = "634x772" ] && [ "$PX" -eq 3 ] && [ "$PY" -eq 25 ]
    expect_true $? "after logging in again, it's back on the left half" "at $PX,$PY $(size_of A)"
    if [ -n "$XX" ] && start_probe X qtx11 0000cc; then
        locate_probe X $((XX + 40)) $((XY + 40)) || return
        [ "$PX" -eq "$XX" ] && [ "$PY" -eq "$XY" ] && [ "$(size_of X)" = "$xsize" ]
        expect_true $? "an X11 window too, where it was" "at $PX,$PY $(size_of X), expected $XX,$XY $xsize"
    fi

    # a smaller screen: on it, and no bigger than it
    printf 'normal\t1100\t700\t900\t700\t%s\tA\n' "$app" >"$seed"
    SEED_PLACES=$seed fresh 800x600
    start_probe A qt cc0000 || return
    locate_probe A 300 300 || return
    [ "$PX" -eq 3 ] && [ "$PY" -eq 25 ] && [ "$(size_of A)" = "794x572" ]
    expect_true $? "on a smaller screen, it's moved and shrunk to fit" "at $PX,$PY $(size_of A), expected 3,25 794x572"
}

# --- Alt+Tab, Alt+F4 ----------------------------------------------------------------
active() { query list | sed -n 's/^\([^|]*\)|.*activated.*/\1/p'; }
expect_active() { # NAME WINDOW
    local a; a=$(active)
    [ "$a" = "$2" ]; expect_true $? "$1" "active: ${a:-nothing}, expected $2"
}
suite_alttab() {
    say "alttab: switching windows by keyboard"
    fresh
    start_probe A qt cc0000 || return
    start_probe B qt 00cc00 || return
    start_probe C qt 0000cc || return
    expect_active "(the newest window is active)" C
    local n; n=$(pmark C)
    pointer keydown:alt key:Tab keyup:alt
    expect_active "Alt+Tab goes to the window used before" B
    pexpect_not "the program doesn't get the Tab" C "$n" "key $(printf '\t')"
    pointer keydown:alt key:Tab key:Tab keyup:alt
    expect_active "Tab twice with Alt held goes two back" A
    pointer keydown:alt key:shift+Tab keyup:alt
    expect_active "Alt+Shift+Tab goes the other way" C
    pointer keydown:alt key:Tab key:Escape keyup:alt
    expect_active "Escape while switching stays put" C
    query minimize B; sleep 0.4
    pointer keydown:alt key:Tab key:Tab keyup:alt
    expect_active "a minimized window can be picked" B
    ! query list | grep -q "^B|.*minimized"; expect_true $? "and it's restored" "$(query list | tr '\n' ' ')"
    n=$(pmark B); pointer type:x
    pexpect "the keyboard works after switching" B "$n" "key x"
    pointer key:alt+F4 wait:0.8
    ! kill -0 "$PID_B" 2>/dev/null; expect_true $? "Alt+F4 closes the active window" "B still runs"
    kill -0 "$PID_A" 2>/dev/null && kill -0 "$PID_C" 2>/dev/null; expect_true $? "and only that one" "another closed too"
}

# --- settings.ini (Control Panel) ---------------------------------------------------
settings_write() { # INI-TEXT: written the way QSettings does (new file, moved into place)
    printf '%s\n' "$1" >"$CONFIG/wayland95/settings.ini.tmp"
    mv "$CONFIG/wayland95/settings.ini.tmp" "$CONFIG/wayland95/settings.ini"
    sleep 0.5
}
suite_settings() {
    say "settings: Control Panel changes apply at once"
    fresh
    start_probe A qt cc0000 || return
    locate_probe A 300 250 || return
    local AX=$PX AY=$PY n
    settings_write "[Appearance]
activeTitle=#800000
activeTitle2=#800000
face=#d5ccbb"
    away; shot scheme
    expect_pixel "a new title colour shows at once" scheme $AX $((AY - 12)) 800000
    expect_pixel "and a new face colour" scheme $((AX - 1)) $((AY - 23)) d5ccbb
    grep -q "settings.ini changed" "$CLOG"; expect_true $? "(the compositor saw the change)" "nothing in its log"
    printf '[Appearance]\nactiveTitle=#008000\nactiveTitle2=#008000\n' >"$CONFIG/wayland95/settings.ini"; sleep 0.5
    away; shot edited
    expect_pixel "a file edited in place counts too" edited $AX $((AY - 12)) 008000

    settings_write "[Mouse]
DoubleClickInterval=150"
    n=$(pmark A); pointer click:$((AX + 100)),$((AY - 11)) wait:0.4 click:$((AX + 100)),$((AY - 11)) wait:0.5
    pexpect_not "a slow double-click doesn't count with a short interval" A "$n" "state maximized"
    settings_write "[Mouse]
DoubleClickInterval=900"
    n=$(pmark A); pointer click:$((AX + 100)),$((AY - 11)) wait:0.4 click:$((AX + 100)),$((AY - 11)) wait:0.5
    pexpect "but does with a long one" A "$n" "state maximized"

    settings_write "[Keyboard]
Layout=nosuchlayout"
    grep -q 'unknown keyboard layout "nosuchlayout"' "$CLOG"
    expect_true $? "an unknown keyboard layout is reported" "nothing in the log"
    n=$(pmark A); pointer type:k
    pexpect "and the keyboard still works" A "$n" "key k"
}


# --- the shell (win95shell: desktop, taskbar, Start menu) --------------------------
# It runs as it will in the session, but with a throwaway home, settings and
# D-Bus session: your files, notifications and tray stay out of it.
# The shell's surroundings: a D-Bus session of its own, the system's
# stand-ins, and $SHELL_WRAPPER, which runs the shell in them (appending to
# $WORK/$SUITE-shell.log). What depends on the compositor (its socket, its
# Xwayland, its process, its settings folder) comes from whoever starts the
# wrapper: start_shell, or the compositor itself (--shell).
shell_prepare() {
    local home=$WORK/home-$SUITE
    mkdir -p "$home"
    # never without the guards: Shut Down must only say what it would do
    [ "${WAYLAND95_NO_POWER_ACTIONS:-}" = 1 ] && [ "${WAYLAND95_NO_SYSTEM_AGENTS:-}" = 1 ] \
        || { echo "refusing to start a shell without WAYLAND95_NO_POWER_ACTIONS" >&2; exit 2; }
    # a D-Bus session of its own, which the tests reach too (in_bus): its
    # notification server, and its password agents (on this bus, not the
    # system's: WAYLAND95_TEST_AGENTS_ON_SESSION_BUS)
    local addr=$WORK/$SUITE-bus.address
    rm -f "$addr"
    dbus-daemon --session --nofork --nopidfile --print-address=3 3>"$addr" >/dev/null 2>&1 &
    PIDS+=($!)
    for _ in $(seq 50); do [ -s "$addr" ] && break; sleep 0.1; done
    SHELL_BUS=$(head -1 "$addr")
    [ -n "$SHELL_BUS" ] || { bad "the shell's D-Bus starts" "no address"; return 1; }
    # the system's stand-ins (tests/fakes): sound, polkit's password check,
    # and PackageKit (only where a suite asks for it)
    FAKE_LOG=$WORK/$SUITE-fakes.log; : >"$FAKE_LOG"
    # (no battery, unless a suite gives one: this computer's own mustn't
    # pop up "battery low" in the middle of a test)
    mkdir -p "$WORK/no-power-supply"
    # (nor this computer's autostart programs: only the test's own)
    mkdir -p "$WORK/no-config-dirs"
    if [ -n "${WITH_LOGIND:-}" ]; then
        DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS python3 -I "$HERE/fakes/logind.py" "$FAKE_LOG" &
        PIDS+=($!)
        for _ in $(seq 50); do grep -q "logind: ready" "$FAKE_LOG" && break; sleep 0.1; done
    fi
    if [ -n "${WITH_TIMEDATE:-}" ]; then
        DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS python3 -I "$HERE/fakes/timedate.py" "$FAKE_LOG" America/New_York &
        PIDS+=($!)
        for _ in $(seq 50); do grep -q "timedate: ready" "$FAKE_LOG" && break; sleep 0.1; done
    fi
    if [ -n "${WITH_UDISKS:-}" ]; then
        mkdir -p "$WORK/media"
        DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS W95_FAKE_MEDIA=$WORK/media python3 -I "$HERE/fakes/udisks.py" "$FAKE_LOG" &
        PIDS+=($!)
        for _ in $(seq 50); do grep -q "udisks: ready" "$FAKE_LOG" && break; sleep 0.1; done
    fi
    if [ -n "${WITH_PACKAGEKIT:-}" ]; then
        DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS python3 -I "$HERE/fakes/packagekit.py" "$FAKE_LOG" &
        PIDS+=($!)
        for _ in $(seq 50); do grep -q "packagekit: ready" "$FAKE_LOG" && break; sleep 0.1; done
    fi
    : >"$WORK/$SUITE-shell.log"
    SHELL_WRAPPER=$WORK/$SUITE-shell.sh
    cat >"$SHELL_WRAPPER" <<WRAPPER
#!/bin/sh
exec env HOME='$home' XDG_DATA_HOME='$home/.local/share' XDG_STATE_HOME='$home/.local/state' \\
    XDG_CACHE_HOME='$home/.cache' QT_NO_XDG_DESKTOP_PORTAL=1 DBUS_SESSION_BUS_ADDRESS='$SHELL_BUS' \\
    PATH='$HERE/fakes:$PATH' W95_FAKE_LOG='$FAKE_LOG' WAYLAND95_TEST_AGENTS_ON_SESSION_BUS=1 \\
    W95_FAKE_NETWORK='${FAKE_NETWORK:-}' XDG_CONFIG_DIRS='$WORK/no-config-dirs' \\
    W95_FAKE_MEDIA='$WORK/media' FAKE_CRON='$WORK/crontab' \\
    WAYLAND95_NO_SYSTEM_AGENTS=1 WAYLAND95_NO_POWER_ACTIONS=1 \\
    WAYLAND95_TEST_POLKIT_HELPER='$HERE/fakes/polkit-agent-helper-1' WAYLAND95_TEST_CHKPWD='$HERE/fakes/unix_chkpwd' \\
    WAYLAND95_TEST_MINUTE_MS='${MINUTE_MS:-}' WAYLAND95_TEST_POWER_SUPPLY='${POWER_SUPPLY:-$WORK/no-power-supply}' \\
    '$SHELL_BIN' "\$@" >>'$WORK/$SUITE-shell.log' 2>&1
WRAPPER
    chmod +x "$SHELL_WRAPPER"
}
wait_shell_ready() { # [COUNT]: until the shell has said it's ready COUNT times
    local want=${1:-1}
    for _ in $(seq 100); do
        [ "$(grep -c "win95shell: ready" "$WORK/$SUITE-shell.log" 2>/dev/null)" -ge "$want" ] && break
        sleep 0.1
    done
    sleep 1.5
    [ "$(grep -c "win95shell: ready" "$WORK/$SUITE-shell.log")" -ge "$want" ]
}
start_shell() { # [ARGS...]  (--desktop-session: as the login session's desktop)
    shell_prepare || return 1
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET DISPLAY=$XDISPLAY WAYLAND95_COMPOSITOR_PID=$COMP_PID \
        "$SHELL_WRAPPER" "$@" &
    SHELL_PID=$!
    PIDS+=($!)
    wait_shell_ready || { bad "the shell starts" "$(tail -5 "$WORK/$SUITE-shell.log")"; return 1; }
}
in_bus() { DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS "$@"; }
TASKBAR_Y=783                 # the middle of the 34-pixel taskbar at the bottom
START_X=35
task_button() { echo $((77 + 154 * $1 + 75)); }  # the middle of the Nth (0, 1...) window's button (150 wide, 4 apart)
windows_of() { query list | grep -c "|$1|"; }

suite_taskbar() {
    say "taskbar: many windows' buttons share the room, clear of the notification area and the clock"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    export WAYLAND95_SKINS_DIR=$REPO/skins
    fresh; settings_write "[Taskbar]
ShowClock=true"
    start_shell || return
    local skin n=1 k off
    many() { # SKIN SHOT
        settings_write "[Appearance]
Skin=$1
[Taskbar]
ShowClock=true"
        sleep 0.6; pointer move:640,300 wait:0.3; shot "$2"
    }
    start_probe W1 qt cc0000 || return
    away; shot one
    expect_pixel "one window: its button is 150 pixels wide" one 226 783 ffffff
    while [ $n -lt 45 ]; do n=$((n + 1)); start_probe W$n qt cc0000 || return; [ $n = 9 ] && { away; shot nine; }; done
    expect_pixel "nine: narrower ones, the first's right edge" nine 188 783 000000
    # With 45, then with one: the notification area and the clock are the same.
    # (All in one minute, or the clock itself is another.)
    k=$(date +%-S); [ "$k" -lt 20 ] || sleep $((61 - k))
    for skin in windows95 home-panel nextstep solaris-11; do many $skin $skin-45; done
    k=$(date +%H:%M)
    pointer move:1100,$TASKBAR_Y wait:1.2; shot tip
    expect_color "and pointing at it shows its title above it" tip 1093 755 ffffbf
    pointer click:1107,$TASKBAR_Y wait:0.5
    query list | grep -q "^W45|.*minimized"; expect_true $? "with 45, a click on the last one's narrow button minimizes it" "$(query list | grep W45)"
    query activate W1; for n in $(seq 2 45); do query close W$n; done; sleep 0.8
    for skin in windows95 home-panel nextstep solaris-11; do many $skin $skin-1; done
    [ "$k" = "$(date +%H:%M)" ] || say "(the clock turned meanwhile)"
    for skin in windows95 home-panel nextstep solaris-11; do
        off=$(magick compare -fuzz 1% -metric AE "$WORK/$SUITE-$skin-45.png[153x30+1127+769]" "$WORK/$SUITE-$skin-1.png[153x30+1127+769]" null: 2>&1 | cut -d' ' -f1)
        [ "$off" = 0 ]; expect_true $? "$skin: with 45 windows open none of their buttons is over the notification area or the clock" "$off pixels differ: $SUITE-$skin-45.png, $SUITE-$skin-1.png"
    done
    away; shot last
    expect_color "with the others closed, the one left has its 150 pixels back" last 205 783 6c7280
}

# Buttons that stick out of their window or panel, lie over each other or are
# narrower than their words: every program and Control Panel page in each skin,
# all their tabs and dialogs, and the taskbar's pop-ups (tests/tools/w95layout.cpp).
# (win95keyring has no window: its questions are win95shell's)
LAYOUT_PROGRAMS="archive athenaeum calc calendar disks email files imagewriter machines markdown mines netmanager notepad photos repos solitaire studio sysmon terminal tradinglab volume"
LAYOUT_APPLETS="accessibility programs backup bluetooth datetime dbus display firewall fonts hardware keyboard mouse network passwords power printers problems regional services sounds taskbar system"
layout_one() { # SKIN PROGRAM [APPLET]: until the checker has been everywhere
    local d=$WORK/layout/$1-$2${3:-} p; mkdir -p "$d/config/wayland95" "$d/home"
    printf '[Appearance]\nSkin=%s\n' "$1" >"$d/config/wayland95/settings.ini"
    (cd "$d/home" && HOME=$d/home XDG_CONFIG_HOME=$d/config XDG_DATA_HOME=$d/home/data XDG_CACHE_HOME=$d/home/cache \
        QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent \
        LD_PRELOAD=$BUILD/tests/libw95layout.so W95_LAYOUT_ALL=1 W95_LAYOUT_LOG=$d/found \
        exec "$BUILD/win95$2" ${3:+--applet "$3"} >"$d/out" 2>&1) &
    p=$!
    for _ in $(seq 160); do grep -qs '|done|' "$d/found" && break; kill -0 $p 2>/dev/null || break; sleep 0.25; done
    kill $p 2>/dev/null; wait $p 2>/dev/null
}
suite_layout() {
    say "layout: no button sticks out of its window or panel, in any program or skin"
    [ -e "$BUILD/tests/libw95layout.so" ] || { bad "the layout checker" "not built"; return; }
    export WAYLAND95_SKINS_DIR=$REPO/skins BUILD WORK
    export -f layout_one
    local skin n found
    n=$(echo $LAYOUT_PROGRAMS $LAYOUT_APPLETS | wc -w)
    for skin in windows95 home-panel nextstep solaris-11; do
        { printf "$skin %s\n" $LAYOUT_PROGRAMS; printf "$skin control %s\n" $LAYOUT_APPLETS; }
    done | xargs -P 4 -L1 bash -c 'layout_one "$@"' _
    for skin in windows95 home-panel nextstep solaris-11; do
        found=$(cat "$WORK/layout/$skin"-*/found | grep -c '|done|')
        [ "$found" = "$n" ]; expect_true $? "$skin: all $n programs and Control Panel pages were looked at" "$found: missing $(grep -Ls '|done|' "$WORK/layout/$skin"-*/found | tr '\n' ' ')"
        found=$(cat "$WORK/layout/$skin"-*/found | grep -v '|done|' | sort -u)
        [ -z "$found" ]; expect_true $? "$skin: their buttons fit, on every tab and in every dialog" "$found"
    done
}
suite_traylayout() {
    say "traylayout: nor out of the taskbar's pop-ups; the battery's opens Control Panel > Power"
    [ -e "$BUILD/tests/libw95layout.so" ] || { bad "the layout checker" "not built"; return; }
    export WAYLAND95_SKINS_DIR=$REPO/skins
    local skin n found
    local POWER_SUPPLY=$WORK/layout/power # (with a battery)
    mkdir -p "$POWER_SUPPLY/AC" "$POWER_SUPPLY/BAT0"
    echo Mains >"$POWER_SUPPLY/AC/type"; echo Battery >"$POWER_SUPPLY/BAT0/type"; battery 0 Discharging 91
    for skin in windows95 home-panel nextstep solaris-11; do
        fresh; settings_write "[Appearance]
Skin=$skin
[Taskbar]
ShowClock=true"
        found=$WORK/layout/$skin-shell; : >"$found"
        LD_PRELOAD=$BUILD/tests/libw95layout.so W95_LAYOUT_ALL=1 W95_LAYOUT_LOG=$found start_shell || return
        for _ in $(seq 160); do grep -q '|done|' "$found" && break; sleep 0.25; done
        n=$(sed -n 's/^win95shell|done|\([0-9]*\) .*/\1/p' "$found")
        [ "${n:-0}" -ge 4 ]; expect_true $? "$skin: the taskbar's pop-ups were opened" "${n:-none}"
        found=$(grep -v '|done|' "$found" | sort -u)
        [ -z "$found" ]; expect_true $? "$skin: their buttons fit" "$found"
        pointer click:1240,$TASKBAR_Y wait:0.8; shot $skin-calendar
        pointer key:Escape wait:0.3
        pointer click:1177,$TASKBAR_Y wait:0.8; shot $skin-battery
        n=745; [ $skin = home-panel ] && n=728
        query list | grep -q "^Power Properties|"; expect_true $((! $?)) "(Power isn't open yet)" "$(query list)"
        pointer click:1216,$n
        for _ in $(seq 40); do query list | grep -q "^Power Properties|" && break; sleep 0.25; done
        query list | grep -q "^Power Properties|"; expect_true $? "$skin: the battery's Power Settings button opens Power in Control Panel" "$(query list)"
    done
}

suite_shell() {
    say "shell: the desktop, taskbar and Start menu (win95shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    start_shell || return
    away; shot empty
    expect_pixel "the desktop is drawn (its colour)" empty 640 400 008080
    expect_pixel "the taskbar is drawn along the bottom" empty 640 790 c0c0c0
    expect_pixel "with its top edge highlighted" empty 640 766 ffffff

    # the desktop icons (first: windows open over them, at the top left)
    pointer move:40,35 click:40,35 click:40,35
    for _ in $(seq 20); do [ "$(windows_of win95files)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95files)" -ge 1 ]; expect_true $? "double-clicking My Computer opens it" "$(query list | tr '\n' ' ')"
    query list | sed -n 's/^\([^|]*\)|win95files|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.8
    [ "$(windows_of win95files)" -eq 0 ]; expect_true $? "(and it closes from the window list)" "$(query list | tr '\n' ' ')"

    # the Recycle Bin's own menu (right-click): Empty Recycle Bin. (The
    # test shell's bin: its own home folder's, never yours)
    local trash=$WORK/home-$SUITE/.local/share/Trash
    case "$trash" in "$WORK"/*) ;; *) bad "the test's Recycle Bin" "not in the test's folder: $trash"; return ;; esac
    pointer click:40,195,right wait:0.6; away; shot bin-menu-empty
    pointer key:Escape wait:0.4
    mkdir -p "$trash/files/folder" "$trash/info"
    echo one >"$trash/files/a.txt"; echo two >"$trash/files/folder/b.txt"; echo info >"$trash/info/a.txt.trashinfo"
    sleep 1
    pointer click:40,195,right wait:0.6; away; shot bin-menu
    expect_pixel "right-clicking the Recycle Bin opens its menu" bin-menu 120 205 c0c0c0
    pointer key:b wait:0.8; away; shot bin-confirm
    [ -e "$trash/files/a.txt" ] && [ "$(pixel bin-confirm 640 400)" = c0c0c0 ]
    expect_true $? "Empty Recycle Bin asks first (nothing is deleted yet)" "a.txt: $(ls "$trash/files" | tr '\n' ' '); the box: $(pixel bin-confirm 640 400)"
    pointer key:Return wait:1.2
    [ -z "$(ls -A "$trash/files" "$trash/info" 2>/dev/null | grep -v ':$')" ] && grep -q "trash-empty" "$FAKE_LOG"
    expect_true $? "Yes: the bin is emptied (files, folders and their notes), with its sound" \
        "left: $(ls -A "$trash/files" "$trash/info" | tr '\n' ' '); $(grep -c trash-empty "$FAKE_LOG") sounds"
    pointer click:40,195,right wait:0.6 key:b wait:0.6; away; shot bin-nothing
    expect_pixel "empty, its Empty Recycle Bin does nothing (greyed)" bin-nothing 640 400 008080
    pointer key:Escape wait:0.4

    # My Computer's menu: About Wayland 95 (with the version), Properties
    local version; version=$(dpkg-parsechangelog -l "$REPO/debian/changelog" -S Version)
    pointer click:40,35,right wait:0.6 key:a wait:0.8; away; shot about
    [ "$(pixel about 640 330)" = c0c0c0 ] && shell_said "About Wayland 95, version $version"
    expect_true $? "My Computer's menu: About Wayland 95 shows the version ($version)" \
        "the box: $(pixel about 640 330); $(grep "About Wayland" "$WORK/$SUITE-shell.log" | tail -1)"
    pointer key:Return wait:0.5
    pointer click:40,35,right wait:0.6 key:r
    for _ in $(seq 20); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95control)" -ge 1 ]; expect_true $? "its Properties opens Control Panel > System" "$(query list | tr '\n' ' ')"
    query list | sed -n 's/^\([^|]*\)|win95control|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.8

    start_probe A qt cc0000 || return
    start_probe B qt 0000cc || return
    local n
    n=$(pmark A); query maximize A; sleep 0.8
    [ "$(last_size A)" = "1280x744" ]; expect_true $? "a maximized window stops above the taskbar" "size $(last_size A), expected 1280x744 (800 - taskbar 34 - title 22)"
    query unmaximize A; sleep 0.5
    query activate B; sleep 0.4

    away; shot buttons
    # (a button's top left corner: white sticking out, grey pressed in)
    expect_pixel "a button for each window: the other's sticks out" buttons $(($(task_button 0) - 74)) 769 ffffff
    expect_pixel "the active window's button is pressed in" buttons $(($(task_button 1) - 74)) 769 808080
    # each button starts with its program's icon (here the plain window: the
    # probes have no .desktop file), its navy title bar at the left
    local navy; navy=$(magick "$WORK/$SUITE-buttons.png" -crop 18x18+$(($(task_button 0) - 72))+774 +repage txt:- 2>/dev/null \
        | awk -F'[,: ()]+' 'NR > 1 { if ($5 > 90 && $3 < 40 && $4 < 40) n++ } END { print n + 0 }')
    [ "$navy" -ge 4 ]; expect_true $? "a window's button shows its program's icon" "$navy navy pixels where the icon goes"

    pointer click:$(task_button 0),$TASKBAR_Y wait:0.4
    expect_active "clicking a window's button activates it" A
    pointer click:$(task_button 0),$TASKBAR_Y wait:0.4
    query list | grep -q "^A|.*minimized"; expect_true $? "clicking the active window's button minimizes it" "$(query list | tr '\n' ' ')"
    pointer click:$(task_button 0),$TASKBAR_Y wait:0.4
    ! query list | grep -q "^A|.*minimized" && [ "$(active)" = A ]
    expect_true $? "and clicking again brings it back, active" "$(query list | tr '\n' ' ')"
    n=$(pmark A); pointer type:k
    pexpect "the keyboard goes to it" A "$n" "key k"

    # a program asking to come forward (xdg-activation) from the background,
    # on its own: no (B has had a key, so it has a serial to ask with)
    query activate B; sleep 0.4; pointer type:q wait:0.2; query activate A; sleep 0.4
    probe_cmd B raise; sleep 0.6
    expect_active "a program in the background can't bring its own window forward" A

    # the taskbar's window menu
    pointer click:$(task_button 1),$TASKBAR_Y,right wait:0.5; away; shot window-menu
    expect_pixel "a button's menu opens where it was clicked" window-menu $(($(task_button 1) + 75)) 700 c0c0c0
    pointer key:x wait:0.6
    query list | grep -q "^B|.*maximized"; expect_true $? "a button's menu: Maximize (by its key)" "$(query list | tr '\n' ' ')"
    pointer click:$(task_button 1),$TASKBAR_Y,right wait:0.5 key:c wait:0.8
    ! kill -0 "$PID_B" 2>/dev/null; expect_true $? "a button's menu: Close" "B still runs"
    ! query list | grep -q "^B|"; expect_true $? "and its button goes" "$(query list | tr '\n' ' ')"

    # full screen (a video, a game): the whole screen, over the taskbar,
    # no frame; another window made active comes in front with the taskbar
    query fullscreen A; sleep 0.8; pointer move:900,400; shot fullscreen
    [ "$(pixel fullscreen 640 790)" = cc0000 ] && [ "$(pixel fullscreen 640 3)" = cc0000 ] && [ "$(pixel fullscreen 3 400)" = cc0000 ]
    expect_true $? "a full screen window covers the whole screen, the taskbar too" "taskbar $(pixel fullscreen 640 790), top $(pixel fullscreen 640 3), left $(pixel fullscreen 3 400)"
    query unfullscreen A; sleep 0.8; away; shot unfullscreen
    expect_pixel "leaving full screen: the taskbar is back" unfullscreen 640 790 c0c0c0

    # the Start menu
    pointer click:$START_X,$TASKBAR_Y wait:0.6; away; shot start
    expect_pixel "the Start button opens the Start menu" start 120 600 c0c0c0
    pointer key:Escape wait:0.5; away; shot start-closed
    expect_pixel "Escape closes it" start-closed 120 600 008080
    n=$(pmark A); pointer type:j
    pexpect "and the keyboard is back with the window" A "$n" "key j"
    pointer click:$START_X,$TASKBAR_Y wait:0.6 click:900,300 wait:0.5; away; shot start-outside
    expect_pixel "a click outside closes it" start-outside 120 600 008080
    pointer click:$START_X,$TASKBAR_Y wait:0.6 key:d wait:0.6; away; shot documents
    expect_pixel "a submenu opens by its letter (Documents)" documents 400 520 000080
    pointer key:h
    for _ in $(seq 20); do [ "$(windows_of win95files)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95files)" -ge 1 ]; expect_true $? "an entry starts its program (Documents > Home: the file manager)" "$(query list | tr '\n' ' ')"
    grep -q 'Launcher: started ".*/win95files"' "$WORK/$SUITE-shell.log"
    expect_true $? "(the shell's log says so)" "$(grep Launcher "$WORK/$SUITE-shell.log")"

    # its size (Control Panel > Taskbar): medium unless set; large and small
    # (270,720 is in the large menu only; 215,600 not in the small one)
    pointer click:900,500 wait:0.3 click:$START_X,$TASKBAR_Y wait:0.6; away; shot start-medium
    printf '\n[StartMenu]\nSize=2\n' >>"$CONFIG/wayland95/settings.ini"; sleep 0.8; shot start-large
    [ "$(pixel start-medium 270 720)" = 008080 ] && [ "$(pixel start-large 270 720)" = c0c0c0 ]
    expect_true $? "Start menu size: Large makes it bigger, at once" "medium $(pixel start-medium 270 720), large $(pixel start-large 270 720)"
    sed -i 's/^Size=2$/Size=0/' "$CONFIG/wayland95/settings.ini"; sleep 0.8; shot start-small
    [ "$(pixel start-medium 215 600)" = c0c0c0 ] && [ "$(pixel start-small 215 600)" = 008080 ] && [ "$(pixel start-small 120 600)" = c0c0c0 ]
    expect_true $? "and Small is Windows 95's own size" "medium $(pixel start-medium 215 600), small $(pixel start-small 215 600) and $(pixel start-small 120 600)"
    sed -i '/^\[StartMenu\]$/d; /^Size=0$/d' "$CONFIG/wayland95/settings.ini"; sleep 0.6
    pointer key:Escape wait:0.4


    # tooltips: shown, and in a layer that takes no clicks
    pointer move:1243,$TASKBAR_Y wait:1.2; shot tooltip
    local tips; tips=$(magick "$WORK/$SUITE-tooltip.png" -crop 300x80+980+680 +repage -fill black +opaque "#ffffe1" -format "%[fx:mean*w*h]" info: 2>/dev/null)
    [ "${tips%.*}" -gt 100 ] 2>/dev/null; expect_true $? "the clock's tooltip shows, above it" "${tips:-no} tooltip-coloured pixels above the clock"
    pointer move:1246,$((TASKBAR_Y + 2)) wait:0.6; shot tooltip-moved
    tips=$(magick "$WORK/$SUITE-tooltip-moved.png" -crop 300x80+980+680 +repage -fill black +opaque "#ffffe1" -format "%[fx:mean*w*h]" info: 2>/dev/null)
    [ "${tips%.*}" -gt 100 ] 2>/dev/null; expect_true $? "and stays as the pointer moves (the tooltip layer takes no pointer)" "${tips:-no} tooltip pixels after moving"
    pointer move:640,400 wait:0.8; shot tooltip-gone
    tips=$(magick "$WORK/$SUITE-tooltip-gone.png" -crop 300x80+980+680 +repage -fill black +opaque "#ffffe1" -format "%[fx:mean*w*h]" info: 2>/dev/null)
    [ "${tips%.*}" -eq 0 ] 2>/dev/null; expect_true $? "and goes when the pointer leaves" "${tips:-?} tooltip pixels left"
}



# --- the clipboard icon (win95shell, ClipboardHistory): history, copy again, clear --
# its board's brown, leftmost x in the notification area ("" if not there)
clip_icon_x() { magick "$WORK/$SUITE-$1.png" -crop 500x20+780+774 +repage txt:- 2>/dev/null | grep -i "#A06428" | head -1 | cut -d, -f1 | awk '{ if ($1 != "") print $1 + 780 + 5 }'; }
# with its pop-up open: the list's white box, from the column at X (sets LTOP
# LRIGHT). Its top is just under the sunken box's black inner edge (the
# pop-up's own top edge above it is white too)
clip_list_box() { # SHOT X
    LTOP=$(magick "$WORK/$SUITE-$1.png" -crop 1x700+$2+60 +repage txt:- 2>/dev/null | grep -i "#000000" | head -1 | cut -d, -f2 | cut -d: -f1)
    [ -n "$LTOP" ] || return 1
    LTOP=$((LTOP + 60 + 1))
    LRIGHT=$(magick "$WORK/$SUITE-$1.png" -crop 1280x1+0+$((LTOP + 3)) +repage txt:- 2>/dev/null | grep -i "#FFFFFF" | tail -1 | cut -d, -f1)
    [ -n "$LRIGHT" ]
}
suite_clipboardtray() {
    say "clipboardtray: the clipboard icon: what's been copied (text and pictures), copied again, cleared (win95shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    start_shell || return
    start_probe A qt cc0000 || return
    start_probe B qt 0000cc || return
    shell_said "clipboard: watching it"; expect_true $? "the shell watches the clipboard (data-control)" "$(grep clipboard "$WORK/$SUITE-shell.log")"
    local n kept
    use() { query activate "$1"; sleep 0.3; pointer type:c; }
    kept() { grep -c "clipboard: .* kept" "$WORK/$SUITE-shell.log"; }
    use A; probe_cmd A "copy first-copy"; sleep 0.6
    use A; probe_cmd A "copy second-copy"; sleep 0.6
    [ "$(kept)" -eq 2 ]; expect_true $? "two things copied: both kept" "$(grep clipboard "$WORK/$SUITE-shell.log" | tr '\n' ' ')"
    ! grep -q "first-copy\|second-copy" "$WORK/$SUITE-shell.log"; expect_true $? "(what was copied isn't logged)" "it was"
    use A; probe_cmd A "copy second-copy"; sleep 0.6
    [ "$(kept)" -eq 2 ]; expect_true $? "the same again isn't kept twice" "$(kept) kept"

    away; shot icon
    local ix; ix=$(clip_icon_x icon)
    [ -n "$ix" ]; expect_true $? "the clipboard icon is in the notification area" "no clipboard brown in the tray"
    [ -n "$ix" ] || return
    pointer move:$ix,$TASKBAR_Y wait:1.2; shot tip
    pointer click:$ix,$TASKBAR_Y wait:0.8; away; shot open
    clip_list_box open $ix; expect_true $? "clicking it opens its list" "no list box above x=$ix"
    [ -n "$LTOP" ] || return
    # rows newest first, about 34 high (text) or 44 (a picture): the second's at +52
    pointer click:$((LRIGHT - 100)),$((LTOP + 52)) wait:0.8
    use B; n=$(pmark B); probe_cmd B paste
    pexpect "clicking an earlier one puts it back on the clipboard" B "$n" "clipboard first-copy"
    shell_said "an earlier text put back"; expect_true $? "(the shell says so)" "$(grep clipboard "$WORK/$SUITE-shell.log" | tail -2)"
    away; shot after-pick
    [ "$(pixel after-pick $((LRIGHT - 100)) $((LTOP + 52)))" != ffffff ]; expect_true $? "and the list closes" "still open"

    # a picture
    use A; probe_cmd A "copy-image 40x30 cc0000"; sleep 1
    shell_said "a picture kept (40x30"; expect_true $? "a picture copied is kept" "$(grep clipboard "$WORK/$SUITE-shell.log" | tail -2)"
    use B; n=$(pmark B); probe_cmd B paste-image
    pexpect "(it's still the program's on the clipboard)" B "$n" "image 40x30 cc0000"
    use A; probe_cmd A "copy after-picture"; sleep 0.6
    pointer click:$ix,$TASKBAR_Y wait:0.8; away; shot pictures
    local thumb; thumb=$(magick "$WORK/$SUITE-pictures.png" -crop 60x44+$((LRIGHT - 270))+$((LTOP + 34)) +repage txt:- 2>/dev/null | grep -ci "#CC0000")
    [ "${thumb:-0}" -gt 100 ]; expect_true $? "the list shows the picture" "${thumb:-0} red pixels where its thumbnail goes"
    pointer click:$((LRIGHT - 100)),$((LTOP + 52)) wait:0.8
    use B; n=$(pmark B); probe_cmd B paste-image
    pexpect "clicking it puts the picture back on the clipboard" B "$n" "image 40x30 cc0000"

    # Clear All: the clipboard and the list emptied
    pointer click:$ix,$TASKBAR_Y wait:0.8; away; shot before-clear
    clip_list_box before-clear $ix
    pointer click:$((LRIGHT - 36)),$((LTOP + 284 - 30 + 21)) wait:0.8
    shell_said "clipboard: cleared"; expect_true $? "Clear All clears it" "$(grep clipboard "$WORK/$SUITE-shell.log" | tail -2)"
    away; shot cleared
    local rows; rows=$(magick "$WORK/$SUITE-cleared.png" -crop 200x200+$((LRIGHT - 220))+$((LTOP + 2)) +repage txt:- 2>/dev/null | grep -ci "#000080\|#000000")
    [ "${rows:-0}" -lt 400 ]; expect_true $? "and the list is empty" "${rows:-0} dark pixels in it"
    pointer click:$ix,$TASKBAR_Y wait:0.5
    use B; n=$(pmark B); probe_cmd B paste
    pexpect "a program pasting finds the clipboard empty" B "$n" "clipboard \(empty\)"

    # Control Panel > Taskbar: Clipboard off
    settings_write $'[Taskbar]\nShowClipboard=false'; sleep 0.5
    away; shot hidden
    [ -z "$(clip_icon_x hidden)" ]; expect_true $? "Taskbar settings: Clipboard off takes the icon away" "still there"
}

# --- a program's menu in the Start menu (right-click, the Menu key) -----------
suite_startitems() {
    say "startitems: a program's menu in the Start menu: Open, Open as Admin (Root), Add Shortcut to Desktop, Uninstall..."
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    # one installed program, Zeta Test (in Accessories, after Wayland 95's
    # own: the last there), that logs how it was started; the fake
    # PackageKit says package "zeta" owns it
    local home=$WORK/home-$SUITE data=$WORK/data-$SUITE ran=$WORK/$SUITE-zeta.log
    mkdir -p "$data/applications"
    cat >"$WORK/zeta.sh" <<ZETA
#!/bin/sh
echo "ran \$* on \$WAYLAND_DISPLAY" >>'$ran'
ZETA
    chmod +x "$WORK/zeta.sh"
    printf '[Desktop Entry]\nType=Application\nName=Zeta Test\nExec=%s hello\nCategories=Utility;\n' "$WORK/zeta.sh" \
        >"$data/applications/zeta.desktop"
    : >"$ran"
    XDG_DATA_DIRS=$data WITH_PACKAGEKIT=1 start_shell || return
    # Start > Programs > Accessories, Zeta Test highlighted (Up from the
    # first wraps to the last), then its menu
    zeta_menu() { start_menu key:p wait:0.5 key:a wait:0.5 key:Up wait:0.3 "$@"; }

    zeta_menu key:Menu; away; shot item-menu
    expect_pixel "the Menu key opens a program's menu (the Start menu stays)" item-menu 120 600 c0c0c0
    pointer key:o wait:1
    grep -q "ran hello on $SOCKET\$" "$ran"; expect_true $? "Open starts it" "$(cat "$ran")"
    away; shot after-open
    expect_pixel "and closes the Start menu" after-open 120 600 008080

    : >"$ran"
    zeta_menu key:Menu wait:0.3 key:a wait:1.5
    grep -q "pkexec .*/wayland95-run-as-admin ${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/$SOCKET $XDISPLAY .*/zeta.sh hello" "$FAKE_LOG"
    expect_true $? "Open as Admin (Root): through pkexec and wayland95-run-as-admin, with the display's full path" \
        "$(grep pkexec "$FAKE_LOG" | tail -2)"
    grep -q "ran hello on /.*/$SOCKET\$" "$ran"; expect_true $? "(and the program gets that display)" "$(cat "$ran")"

    zeta_menu key:Menu wait:0.3 key:s wait:1.2
    cmp -s "$data/applications/zeta.desktop" "$home/Desktop/zeta.desktop"
    expect_true $? "Add Shortcut to Desktop copies its .desktop file to ~/Desktop" "$(ls -l "$home/Desktop" 2>&1)"
    away; shot shortcut
    # (the fifth icon down: under My Computer, Network, Recycle Bin, Terminal)
    expect_pixel "and the desktop shows it, under the others" shortcut 40 345 !008080
    zeta_menu key:Menu wait:0.3 key:s wait:1.2
    [ "$(ls "$home/Desktop" | wc -l)" -eq 1 ]; expect_true $? "adding it again doesn't make a second" "$(ls "$home/Desktop" | tr '\n' ' ')"

    # one of Wayland 95's own (Calculator: the third in Accessories, after
    # Archive Manager and Athenaeum): its
    # shortcut runs it by name, with its drawn icon; it can't be uninstalled
    start_menu key:p wait:0.5 key:a wait:0.5 key:Down key:Down wait:0.3 key:Menu wait:0.3 key:u wait:0.8; away; shot own-uninstall
    expect_pixel "Uninstall is greyed for Wayland 95's own programs (the menu stays)" own-uninstall 120 600 c0c0c0
    pointer key:s wait:1.2
    grep -q '^Exec=win95calc$' "$home/Desktop/wayland95-calculator.desktop" \
        && grep -q '^X-Wayland95-Icon=calc$' "$home/Desktop/wayland95-calculator.desktop"
    expect_true $? "Wayland 95's own: a shortcut that runs it, with its drawn icon" "$(cat "$home/Desktop/"wayland95-* 2>&1)"
    [ "$(windows_of win95control)" -eq 0 ]; expect_true $? "(and Uninstall did nothing)" "$(query list | tr '\n' ' ')"

    # the shortcut on the desktop: double-click opens it; its menu has Open
    # as Admin and Delete (into the Recycle Bin)
    : >"$ran"
    away; shot two-shortcuts
    # (Calculator fifth, Zeta Test sixth)
    local cy=345 zy=425
    [ "$(pixel two-shortcuts 40 $cy)" != 008080 ] && [ "$(pixel two-shortcuts 40 $zy)" != 008080 ]
    expect_true $? "two shortcuts, in name order" "pixels at 40,$cy and 40,$zy: $(pixel two-shortcuts 40 $cy) $(pixel two-shortcuts 40 $zy)"
    pointer move:40,$zy click:40,$zy click:40,$zy wait:1
    grep -q "ran hello on $SOCKET\$" "$ran"; expect_true $? "double-clicking a shortcut starts its program" "$(cat "$ran")"
    pointer click:40,$zy,right wait:0.6 key:a wait:1.5
    grep -q "ran hello on /.*/$SOCKET\$" "$ran"; expect_true $? "a shortcut's menu: Open as Admin (Root)" "$(cat "$ran")"
    pointer click:40,$zy,right wait:0.6; away; shot shortcut-menu
    pointer key:d wait:1.2
    [ ! -e "$home/Desktop/zeta.desktop" ] && [ -e "$home/.local/share/Trash/files/zeta.desktop" ]
    expect_true $? "a shortcut's menu: Delete puts it in the Recycle Bin" "Desktop: $(ls "$home/Desktop" | tr '\n' ' '); bin: $(ls "$home/.local/share/Trash/files" 2>&1 | tr '\n' ' ')"

    # with the pointer: right-click the entry itself (Programs, Accessories
    # and Zeta Test are where the medium-sized menu puts them)
    pointer click:$START_X,$TASKBAR_Y wait:0.6 move:140,496 wait:0.6 move:330,490 wait:0.6 \
        move:490,574 wait:0.3 move:490,714 wait:0.6 click:490,714,right wait:0.6; away; shot right-click
    expect_pixel "right-clicking a program in the Start menu opens its menu there" right-click 645 650 c0c0c0
    pointer key:Escape wait:0.4; away; shot right-click-esc
    expect_pixel "Escape closes just that menu" right-click-esc 645 650 008080
    expect_pixel "(the Start menu stays open, Zeta Test still highlighted)" right-click-esc 585 714 000080
    pointer key:Escape wait:0.3 key:Escape wait:0.3 key:Escape wait:0.3

    # Uninstall...: Add/Remove Programs finds the package and asks first
    zeta_menu key:Menu wait:0.3 key:u
    for _ in $(seq 30); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95control)" -ge 1 ]; expect_true $? "Uninstall... opens Add/Remove Programs" "$(query list | tr '\n' ' ')"
    for _ in $(seq 30); do grep -q "packagekit: RemovePackages (4," "$FAKE_LOG" && break; sleep 0.5; done
    sleep 1; away; shot uninstall-ask
    grep -q "packagekit: RemovePackages (4, \['zeta;1.0;amd64;installed'\]" "$FAKE_LOG" && ! grep -q "packagekit: RemovePackages (0," "$FAKE_LOG"
    expect_true $? "it works out what goes (package zeta) and asks before removing anything" "$(grep RemovePackages "$FAKE_LOG")"
    pointer key:Return wait:2
    grep -q "packagekit: RemovePackages (0, \['zeta;1.0;amd64;installed'\]" "$FAKE_LOG"
    expect_true $? "Yes: it's removed" "$(grep RemovePackages "$FAKE_LOG")"
    query list | sed -n 's/^\([^|]*\)|win95control|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.5
}


# --- the Start menu's dialogs: Run, Help, Shut Down ----------------------------------
start_menu() { pointer click:$START_X,$TASKBAR_Y wait:0.6 "$@" wait:0.8; }
shell_said() { grep -q "$1" "$WORK/$SUITE-shell.log"; }
suite_dialogs() {
    say "dialogs: Run, Help and Shut Down (win95shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    start_shell || return
    away; shot empty

    # Run: a program by name
    start_menu key:r; away; shot run
    expect_pixel "Start > Run opens the Run dialog (centred)" run 500 440 c0c0c0
    pointer type:win95notepad key:Return
    for _ in $(seq 20); do [ "$(windows_of win95notepad)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95notepad)" -ge 1 ]; expect_true $? "typing a program's name and Enter starts it" "$(query list | tr '\n' ' ')"
    away; shot run-done
    expect_pixel "and the dialog closes" run-done 700 440 008080
    query close "$(query list | sed -n 's/^\([^|]*\)|win95notepad|.*/\1/p' | head -1)"; sleep 0.8

    # a Run error: a message over the dialog, with the keyboard
    start_menu key:r; pointer type:nosuchprogram key:Return wait:0.8; away; shot run-error
    differs run run-error 400 60 440 360; expect_true $? "a program that doesn't exist: a message over the dialog" "nothing changed"
    shell_said 'program not found: "nosuchprogram"'; expect_true $? "(the shell's log says why)" "$(tail -3 "$WORK/$SUITE-shell.log")"
    pointer key:Return wait:0.5; away; shot run-again
    expect_pixel "Enter closes the message (it has the keyboard), the dialog stays" run-again 500 440 c0c0c0
    pointer key:Escape wait:0.5; away; shot run-escaped
    expect_pixel "and Escape closes the dialog (the keyboard is back with it)" run-escaped 500 440 008080

    # Help
    start_menu key:h; away; shot help
    differs empty help 300 60 490 370; expect_true $? "Start > Help shows a message" "nothing changed"
    pointer key:Return wait:0.5; away; shot help-closed
    ! differs empty help-closed 300 60 490 370; expect_true $? "and Enter closes it" "it's still there"

    # Shut Down (the guards make power choices only log what they'd do)
    start_menu key:u key:u key:Return; away; shot shutdown
    expect_color "Start > Shut Down darkens the screen" shutdown 100 300 004646
    pointer key:Escape wait:0.5; away; shot shutdown-cancel
    expect_pixel "Escape cancels it" shutdown-cancel 100 300 008080
    start_menu key:u key:u key:Return; pointer key:s key:Return wait:0.8
    shell_said "Power: would PowerOff"; expect_true $? "Shut down the computer: asks the system to power off" "$(grep Power "$WORK/$SUITE-shell.log")"
    start_menu key:u key:u key:Return; pointer key:r key:Return wait:0.8
    shell_said "Power: would Reboot"; expect_true $? "Restart: asks the system to restart" "$(grep Power "$WORK/$SUITE-shell.log")"
    kill -0 "$COMP_PID" 2>/dev/null; expect_true $? "(the desktop is still running: nothing really happened)" "it stopped"
    start_menu key:u key:u key:Return; pointer key:c key:Return
    for _ in $(seq 20); do kill -0 "$COMP_PID" 2>/dev/null || break; sleep 0.25; done
    ! kill -0 "$COMP_PID" 2>/dev/null; expect_true $? "Close all programs and exit: the desktop ends" "the compositor still runs"
    local st; wait "$COMP_PID" 2>/dev/null; st=$?
    [ "$st" -eq 0 ] && grep -q "signal 15: stopping" "$CLOG" && ! grep -q "Assertion" "$CLOG"
    expect_true $? "(cleanly: it stopped on its signal, exit status 0, no failed assertion)" "exit status $st: $(tail -2 "$CLOG")"
}

# --- notifications, the volume/brightness keys, problem reports -------------
# The notification pop-ups sit at the bottom right, 8 pixels clear of the
# screen's edge and the taskbar (whose top is at 766): right edge 1272,
# bottom 758, 300 wide.
NOTE_X=975                    # the left end of every pop-up's title bar (navy, where its gradient starts)
note_shown() { [ "$(pixel "$1" 1100 754)" = c0c0c0 ]; }   # the lowest pop-up's face
note_rows() { # SHOT: the rows of the column that are title bar (navy, give or take)
    magick "$WORK/$SUITE-$1.png" -crop 1x758+$NOTE_X+0 +repage -fuzz 3% -fill "#ff00ff" -opaque "#000080" \
        txt:- 2>/dev/null | awk -F'[,:]' 'NR > 1 && /#FF00FF/ { print $2 }'
}
note_titles() { # SHOT: how many pop-ups (separate title bars down the column)
    note_rows "$1" | awk 'NR == 1 || $1 != last + 1 { n++ } { last = $1 } END { print n + 0 }'
}
note_title_y() { note_rows "$1" | tail -1; }   # SHOT: the lowest pop-up's title bar's bottom row
notify() { in_bus "$BUILD/win95notify" "$@"; }
close_notes() { # every notification there is (the server numbers them from 1)
    local i; for i in $(seq 1 40); do
        in_bus gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications \
            --method org.freedesktop.Notifications.CloseNotification $i >/dev/null 2>&1
    done
    sleep 0.6
}
# the level display: 240x54, centred, 80 above the taskbar (bottom at 686)
osd_shown() { [ "$(pixel "$1" 530 680)" = c0c0c0 ]; }
osd_blocks() { # SHOT: how many blocks the level bar has filled (20 is all)
    magick "$WORK/$SUITE-$1.png" -crop 174x1+572+659 +repage -fuzz 3% -fill "#ff00ff" -opaque "#000080" txt:- 2>/dev/null \
        | awk -F'[,:]' 'NR > 1 { blue = /#FF00FF/; if (blue && !was) n++; was = blue } END { print n + 0 }'
}

suite_notifications() {
    say "notifications: pop-ups, the volume and brightness keys, problem reports (win95shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    # without a shell, the volume keys are any program's
    start_probe A qt cc0000 || return
    local n; n=$(pmark A)
    pointer key:XF86AudioRaiseVolume wait:0.3
    pexpect "with no shell, the volume key goes to the program" A "$n" "key (XF86AudioRaiseVolume|Volume Up)"
    # a crash from before the desktop started (Notepad's, a minute ago),
    # and an autostart entry, which must not start (not the session)
    local home=$WORK/home-$SUITE crashes
    crashes=$home/.local/state/wayland95/crashes; mkdir -p "$crashes" "$CONFIG/autostart"
    printf 'Wayland 95 problem report\nProgram: win95notepad\nVersion: test\nTime: %s\nSignal: 11 SIGSEGV (invalid memory access)\n\n== Backtrace\n' \
        "$(($(date +%s) - 60))" >"$crashes/win95notepad-1-1.crash"
    printf '[Desktop Entry]\nType=Application\nName=Autostarted\nExec=%s\n' "$BUILD/win95notepad" >"$CONFIG/autostart/w95test.desktop"
    start_shell || return
    query activate A; sleep 0.5

    # the earlier crash: one notice, a few seconds after starting
    for _ in $(seq 20); do shell_said "notice from Wayland 95: Notepad crashed" && break; sleep 0.25; done
    shell_said "notice from Wayland 95: Notepad crashed"; expect_true $? "a crash from before: a notice says Notepad crashed" "$(grep Notifications "$WORK/$SUITE-shell.log" | tail -3)"
    away; shot crash
    note_shown crash; expect_true $? "the notice pops up at the bottom right, above the taskbar" "$(pixel crash 1100 754) at 1100,754"
    [ "$(pixel crash 1273 754)" = 008080 ] && [ "$(pixel crash 1100 760)" = 008080 ]
    expect_true $? "(8 pixels clear of the screen's edge and the taskbar)" "$(pixel crash 1273 754) right of it, $(pixel crash 1100 760) below"
    [ "$(note_titles crash)" = 1 ]; expect_true $? "(one notice for it)" "$(note_titles crash) pop-ups"
    grep -q "win95notepad-1-1.crash" "$crashes/.seen" 2>/dev/null; expect_true $? "and the report is marked as seen" "$(cat "$crashes/.seen" 2>/dev/null)"
    n=$(pmark A)
    pointer type:k wait:0.3
    pexpect "the active window keeps the keyboard" A "$n" "key k"
    pointer click:1100,$(($(note_title_y crash) + 30)) wait:1
    for _ in $(seq 20); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95control)" -ge 1 ]; expect_true $? "clicking it opens Control Panel's Problem Reports" "$(query list | tr '\n' ' ')"
    away; shot crash-clicked
    ! note_shown crash-clicked; expect_true $? "and the notice goes" "it's still there"
    query list | sed -n 's/^\([^|]*\)|win95control|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.5
    # a crash while the desktop runs
    printf 'Wayland 95 problem report\nProgram: win95files\nTime: %s\nSignal: 6 SIGABRT (aborted)\n\n' "$(date +%s)" >"$crashes/win95files-2-2.crash"
    for _ in $(seq 20); do shell_said "notice from Wayland 95: File Manager crashed" && break; sleep 0.25; done
    shell_said "notice from Wayland 95: File Manager crashed"; expect_true $? "a crash now: its notice comes at once" "$(grep Notifications "$WORK/$SUITE-shell.log" | tail -3)"
    close_notes
    [ "$(windows_of win95notepad)" -eq 0 ]; expect_true $? "(autostart doesn't run: this shell isn't the session's)" "$(query list | tr '\n' ' ')"

    # a program's notification (win95notify is our notify-send)
    query activate A; sleep 0.3
    local sounds; sounds=$(grep -c "^sound:" "$FAKE_LOG")
    notify -A default=Open --wait "Test" "Clicking this says default" >"$WORK/$SUITE-click.out" 2>&1 &
    sleep 1; away; shot note
    note_shown note; expect_true $? "a program's notification pops up" "$(pixel note 1100 754)"
    grep -q "Notifications: [0-9]* from win95notify shown" "$WORK/$SUITE-shell.log"; expect_true $? "(the log names the program, not what it says)" "$(grep Notifications "$WORK/$SUITE-shell.log" | tail -2)"
    ! grep -q "Clicking this" "$WORK/$SUITE-shell.log"; expect_true $? "(what it says isn't logged)" "it was"
    [ "$(grep -c "^sound:" "$FAKE_LOG")" -gt "$sounds" ]; expect_true $? "(with its sound)" "$(grep sound: "$FAKE_LOG")"
    pointer click:1100,$(($(note_title_y note) + 30)) wait:0.8
    [ "$(cat "$WORK/$SUITE-click.out")" = default ]; expect_true $? "clicking it runs its default action" "the program heard: $(cat "$WORK/$SUITE-click.out")"
    away; shot note-clicked
    ! note_shown note-clicked; expect_true $? "and it goes" "still there"
    # the close box
    notify --wait "Close me" "with the X" >"$WORK/$SUITE-close.out" 2>&1 &
    sleep 1; away; shot close
    local ty; ty=$(note_title_y close)
    pointer click:1259,$((ty - 8)) wait:0.8
    [ "$(cat "$WORK/$SUITE-close.out")" = closed ]; expect_true $? "its close box closes it (the program is told)" "the program heard: $(cat "$WORK/$SUITE-close.out")"
    away; shot closed
    ! note_shown closed; expect_true $? "(and it's gone)" "still there"
    # by itself, after its time
    local t0=$SECONDS
    notify -t 1500 --wait "Brief" "1.5 seconds" >"$WORK/$SUITE-brief.out" 2>&1
    local st=$? took=$((SECONDS - t0))
    [ "$(cat "$WORK/$SUITE-brief.out")" = closed ] && [ "$st" -eq 1 ] && [ "$took" -le 4 ]
    expect_true $? "a notification goes by itself after its time (and the program is told it expired)" "said $(cat "$WORK/$SUITE-brief.out"), status $st, after ${took}s"
    # several: at most four at once, newest at the bottom
    local i; for i in 1 2 3 4 5; do notify -t 20000 "Number $i" "one of five"; sleep 0.2; done
    sleep 0.8; away; shot five
    [ "$(note_titles five)" = 4 ]; expect_true $? "five notifications: four shown at once" "$(note_titles five) shown"
    close_notes; away; shot none
    ! note_shown none && [ "$(note_titles none)" = 0 ]; expect_true $? "closed by the program, they go" "$(note_titles none) still shown"
    # Do Not Disturb: kept in the tray's list, not shown (critical ones are)
    settings_write $'[Notifications]\nDoNotDisturb=true'; sleep 1
    notify "Quiet" "not shown"; sleep 0.8; away; shot dnd
    ! note_shown dnd && shell_said "from win95notify kept (do not disturb)"
    expect_true $? "Do Not Disturb (settings.ini): a notification is kept, not shown" "$(grep Notifications "$WORK/$SUITE-shell.log" | tail -1)"
    notify -u critical "Urgent" "shown anyway"; sleep 0.8; away; shot dnd-critical
    note_shown dnd-critical; expect_true $? "but a critical one still shows" "$(pixel dnd-critical 1100 754)"
    settings_write $'[Notifications]\nDoNotDisturb=false'; sleep 0.5
    close_notes

    # the volume keys: the shell's now (the sound is tests/fakes' stand-in).
    # The level shows for 1.5 seconds: screenshots straight after the key
    # (the pointer's out of the way already, at the notifications' corner)
    query activate A; sleep 0.3
    n=$(pmark A)
    pointer key:XF86AudioRaiseVolume; shot vol-up
    grep -q "^wpctl set-volume 42 0.550" "$FAKE_LOG"; expect_true $? "Volume Up: the volume goes from 50% to 55%" "$(cat "$FAKE_LOG")"
    osd_shown vol-up; expect_true $? "and the level shows, centred above the taskbar" "$(pixel vol-up 530 680) at 530,680"
    pexpect_not "(the key doesn't reach the program)" A "$n" "key (XF86Audio|Volume)"
    [ "$(osd_blocks vol-up)" = 11 ]; expect_true $? "(its bar shows 55%: 11 blocks of 20)" "$(osd_blocks vol-up) blocks"
    pointer key:XF86AudioLowerVolume; shot vol-down
    grep -q "^wpctl set-volume 42 0.500" "$FAKE_LOG"; expect_true $? "Volume Down: back to 50%" "$(cat "$FAKE_LOG")"
    [ "$(osd_blocks vol-down)" = 10 ]; expect_true $? "(its bar shows 50%: 10 blocks)" "$(osd_blocks vol-down) blocks"
    pointer key:XF86AudioMute wait:0.5
    grep -q "^wpctl set-mute 42 1" "$FAKE_LOG"; expect_true $? "Mute mutes" "$(tail -2 "$FAKE_LOG")"
    local before; before=$(grep -c "set-volume" "$FAKE_LOG")
    pointer keydown:XF86AudioRaiseVolume wait:1.2 keyup:XF86AudioRaiseVolume wait:0.3
    [ $(($(grep -c "set-volume" "$FAKE_LOG") - before)) -ge 4 ]; expect_true $? "holding Volume Up repeats it" "$(($(grep -c "set-volume" "$FAKE_LOG") - before)) changes"
    sleep 2.5; away; shot vol-gone
    ! osd_shown vol-gone; expect_true $? "the level goes by itself" "$(pixel vol-gone 530 680)"
    pexpect_not "(nor did any of them reach the program)" A "$n" "key (XF86Audio|Volume)"
    # the media keys: the shell's too (to the program that's playing, through MPRIS: studioplayer)
    pointer key:XF86AudioPlay wait:0.3 key:XF86AudioNext wait:0.3
    pexpect_not "the media keys (Play, Next) don't reach the focused program either" A "$n" "key (XF86AudioPlay|XF86AudioNext|Media)"
    if [ -n "$(ls /sys/class/backlight 2>/dev/null)" ]; then
        pointer key:XF86MonBrightnessUp; shot bright
        shell_said "Power: would set the brightness to"; expect_true $? "Brightness Up asks for a brighter screen (only logged)" "$(grep Power "$WORK/$SUITE-shell.log")"
        osd_shown bright; expect_true $? "(and shows the level)" "$(pixel bright 530 680)"
    fi
    # not the session's desktop: the power button is logind's business
    pointer key:XF86PowerOff wait:0.6; away; shot power
    [ "$(pixel power 1200 500)" = 008080 ] && ! shell_said "win95shell: power:"
    expect_true $? "(not the session's desktop: the power button does nothing here)" "$(pixel power 1200 500): $(grep "power:" "$WORK/$SUITE-shell.log")"
}

# --- the login session's desktop: passwords, updates, autostart -------------
# win95shell --desktop-session, with the system's stand-ins (tests/fakes) on its own
# D-Bus: polkit and NetworkManager are the tests calling its agents, and
# PackageKit is tests/fakes/packagekit.py.
agent() { in_bus gdbus call --session --timeout 60 --dest "$AGENT" "$@"; }
dialog_shown() { [ "$(pixel "$1" "$2" "$3")" = c0c0c0 ]; }
suite_session() {
    say "session: password prompts, the update check, autostart (win95shell --desktop-session)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    mkdir -p "$CONFIG/autostart"
    printf '[Desktop Entry]\nType=Application\nName=Auto\nExec=%s\n' "$BUILD/win95notepad" >"$CONFIG/autostart/w95-yes.desktop"
    printf '[Desktop Entry]\nType=Application\nName=Off\nExec=%s\nHidden=true\n' "$BUILD/win95files" >"$CONFIG/autostart/w95-hidden.desktop"
    printf '[Desktop Entry]\nType=Application\nName=Other\nExec=%s\nOnlyShowIn=GNOME;\n' "$BUILD/win95sysmon" >"$CONFIG/autostart/w95-gnome.desktop"
    printf '[Desktop Entry]\nType=Application\nName=Off GNOME way\nExec=%s\nX-GNOME-Autostart-enabled=false\n' "$BUILD/win95volume" >"$CONFIG/autostart/w95-gnome-off.desktop"
    start_probe A qt cc0000 || return
    WITH_PACKAGEKIT=1 start_shell --desktop-session || return
    AGENT=$(in_bus gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
        --method org.freedesktop.DBus.GetNameOwner org.freedesktop.Notifications | sed "s/^('\(.*\)',)$/\1/")

    # autostart
    for _ in $(seq 20); do [ "$(windows_of win95notepad)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95notepad)" -ge 1 ]; expect_true $? "autostart: the session starts its programs" "$(query list | tr '\n' ' ')"
    [ "$(windows_of win95files)" -eq 0 ] && [ "$(windows_of win95sysmon)" -eq 0 ] && [ "$(windows_of win95volume)" -eq 0 ]
    expect_true $? "(not one turned off, by Hidden or GNOME's X-GNOME-Autostart-enabled, nor one only for another desktop)" "$(query list | tr '\n' ' ')"
    shell_said "Session: would tell systemd and D-Bus WAYLAND_DISPLAY=$SOCKET"
    expect_true $? "it would tell systemd where the display is (only logged: the tests run inside your session)" "$(grep Session: "$WORK/$SUITE-shell.log")"
    # ...before the shell starts anything on D-Bus: its own start-up starts
    # xdg-desktop-portal, and a portal that doesn't know the display opens
    # folders with no display (the File Manager crashed on Chromium's
    # "Show in folder")
    local told on
    told=$(grep -n "Session: would tell systemd and D-Bus WAYLAND_DISPLAY=" "$WORK/$SUITE-shell.log" | head -1 | cut -d: -f1)
    on=$(grep -n "win95shell: on WAYLAND_DISPLAY=" "$WORK/$SUITE-shell.log" | head -1 | cut -d: -f1)
    [ -n "$told" ] && [ -n "$on" ] && [ "$told" -lt "$on" ]
    expect_true $? "(first thing, before the shell is even a Wayland program: portals it starts know the display)" "$(grep -n "Session:\|win95shell: on" "$WORK/$SUITE-shell.log")"
    query list | sed -n 's/^\([^|]*\)|win95notepad|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.5

    # the update check (PackageKit's stand-in finds two updates)
    for _ in $(seq 20); do shell_said "notice from Wayland 95 Update: Updates are ready to install" && break; sleep 0.25; done
    shell_said "notice from Wayland 95 Update: Updates are ready to install"
    expect_true $? "the update check: a notice that updates are ready" "$(grep -i "update\|packagekit" "$WORK/$SUITE-shell.log" "$FAKE_LOG" | tail -4)"
    grep -q "RefreshCache" "$FAKE_LOG" && grep -q "GetUpdates" "$FAKE_LOG" && grep -q "interactive=false" "$FAKE_LOG"
    expect_true $? "(it refreshed the lists, then asked for updates, never interactively)" "$(cat "$FAKE_LOG")"
    close_notes
    query activate A; sleep 0.4; away; shot empty

    # a program asks polkit, polkit asks us
    local uid; uid=$(id -u)
    local ask=(--object-path /org/wayland95/PolicyKit1/AuthenticationAgent
               --method org.freedesktop.PolicyKit1.AuthenticationAgent.BeginAuthentication
               org.test.action "Testing wants a password" "" "@a{ss} {}" cookie-1
               "[('unix-user', {'uid': <uint32 $uid>})]")
    agent "${ask[@]}" >"$WORK/$SUITE-polkit.out" 2>&1 &
    local asker=$!
    sleep 1; away; shot polkit
    dialog_shown polkit 450 470; expect_true $? "a password prompt: Enter Password shows, centred" "$(pixel polkit 450 470) at 450,470"
    local n; n=$(pmark A)
    pointer type:wrong key:Return wait:0.8; away; shot polkit-wrong
    grep -q "polkit helper: user $(id -un), cookie cookie-1" "$FAKE_LOG" && grep -q "wrong password" "$FAKE_LOG"
    expect_true $? "the password goes to polkit's helper (for you, with polkit's cookie)" "$(cat "$FAKE_LOG")"
    pexpect_not "(typing went to the prompt, not the window)" A "$n" "key"
    dialog_shown polkit-wrong 450 470 && kill -0 $asker 2>/dev/null
    expect_true $? "a wrong password: it stays, and the program still waits" "$(cat "$WORK/$SUITE-polkit.out")"
    pointer type:right-password key:Return wait:0.8
    wait $asker; local st=$?
    [ "$st" -eq 0 ] && grep -q "^()$" "$WORK/$SUITE-polkit.out"; expect_true $? "the right one: the program gets its yes" "status $st: $(cat "$WORK/$SUITE-polkit.out")"
    away; shot polkit-done
    ! dialog_shown polkit-done 450 470; expect_true $? "(and the prompt goes)" "still there"
    ask[8]=cookie-2
    agent "${ask[@]}" >"$WORK/$SUITE-polkit2.out" 2>&1 &
    asker=$!
    sleep 1; pointer key:Escape wait:0.8
    wait $asker
    grep -q "Cancelled" "$WORK/$SUITE-polkit2.out"; expect_true $? "Escape: the program is told no" "$(cat "$WORK/$SUITE-polkit2.out")"
    n=$(pmark A); pointer type:z wait:0.3
    pexpect "(and the keyboard is back with the window)" A "$n" "key z"

    # NetworkManager needs a Wi-Fi password
    local wifi=(--object-path /org/freedesktop/NetworkManager/SecretAgent
                --method org.freedesktop.NetworkManager.SecretAgent.GetSecrets
                "{'connection': {'id': <'TestNet'>, 'uuid': <'test-uuid'>}, '802-11-wireless': {'ssid': <@ay [0x54, 0x65, 0x73, 0x74, 0x4e, 0x65, 0x74]>}, '802-11-wireless-security': {'key-mgmt': <'wpa-psk'>}}"
                /org/freedesktop/NetworkManager/Settings/1 802-11-wireless-security "@as []" 1)
    agent "${wifi[@]}" >"$WORK/$SUITE-wifi.out" 2>&1 &
    asker=$!
    sleep 1; away; shot wifi
    differs empty wifi 380 150 450 330; expect_true $? "a network's password: Enter Network Password shows" "nothing changed"
    pointer type:hunter22 key:Return wait:0.8
    wait $asker
    grep -q "'psk': <'hunter22'>" "$WORK/$SUITE-wifi.out"; expect_true $? "the password goes to NetworkManager" "$(cat "$WORK/$SUITE-wifi.out")"
    shell_said "would save the password in connection test-uuid"; expect_true $? "(and would be saved in its profile: only logged)" "$(grep "Network passwords" "$WORK/$SUITE-shell.log")"
    away; shot wifi-done
    ! differs empty wifi-done 380 150 450 330; expect_true $? "(and the prompt goes)" "still there"
    agent "${wifi[@]}" >"$WORK/$SUITE-wifi2.out" 2>&1 &
    asker=$!
    sleep 1; pointer key:Escape wait:0.8
    wait $asker
    grep -q "UserCanceled" "$WORK/$SUITE-wifi2.out"; expect_true $? "Escape: NetworkManager is told it was canceled" "$(cat "$WORK/$SUITE-wifi2.out")"

    # only one shell: a second one is refused the desktop's keys
    HOME=$WORK/home-$SUITE XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        PATH="$HERE/fakes:$PATH" W95_FAKE_LOG=$FAKE_LOG timeout 10 "$SHELL_BIN" >"$WORK/$SUITE-second.log" 2>&1
    grep -q "error 0: another shell has wayland95_shell_v1" "$WORK/$SUITE-second.log"; expect_true $? "a second shell on the same desktop is refused" "$(tail -3 "$WORK/$SUITE-second.log")"
    kill -0 "$SHELL_PID" 2>/dev/null; expect_true $? "(and the first carries on)" "it stopped"
}

# --- the screen saver and the lock -------------------------------------------
# Its wait is in minutes; here a minute is 2 seconds (MINUTE_MS), and the
# blank screen saver makes "is it showing" one pixel.
saver_on() { [ "$(pixel "$1" 640 400)" = 000000 ] && [ "$(pixel "$1" 640 790)" = 000000 ]; }
holder() { # hold the screen saver off over D-Bus, as a video player does, until killed
    DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS python3 -I -c '
import time
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
bus.call_sync("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver",
              "Inhibit", GLib.Variant("(ss)", ("w95test", "playing a video")), None, 0, -1, None)
print("holding", flush=True)
time.sleep(600)' >"$WORK/$SUITE-holder.log" 2>&1 &
    HOLDER=$!
    PIDS+=($HOLDER)
    for _ in $(seq 30); do grep -q holding "$WORK/$SUITE-holder.log" && break; sleep 0.1; done
}
suite_screensaver() {
    say "screensaver: the screen saver, its password and the session lock (win95shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    printf '[ScreenSaver]\nName=blank\nWait=1\nPassword=false\n' >"$CONFIG/wayland95/settings.ini"
    start_probe A qt cc0000 || return
    MINUTE_MS=2000 start_shell || return
    query activate A; sleep 0.3
    locate_probe A 200 200 || return
    away; sleep 3.5; shot idle
    saver_on idle; expect_true $? "after its wait without input, the screen saver covers everything (the taskbar too)" "$(pixel idle 640 400), $(pixel idle 640 790)"
    local n; n=$(pmark A)
    pointer key:a wait:0.3; shot key
    ! saver_on key; expect_true $? "a key ends it" "still showing"
    pexpect_not "(and the key doesn't reach the program)" A "$n" "key a"
    pointer type:b wait:0.2
    pexpect "(the program has the keyboard again)" A "$n" "key b"

    sleep 3.5; shot idle2
    saver_on idle2; expect_true $? "(and it comes back after the wait)" "$(pixel idle2 640 400)"
    pointer move:1272,795 wait:0.2 move:1275,795 wait:0.3; shot nudge
    saver_on nudge; expect_true $? "a nudge of the mouse doesn't end it" "it ended"
    pointer move:900,500 wait:0.3; shot moved
    ! saver_on moved; expect_true $? "a real move does" "still showing"
    sleep 3.5; n=$(pmark A)
    pointer click:$((PX + 40)),$((PY + 40)) wait:0.4; shot clicked
    ! saver_on clicked; expect_true $? "a click ends it" "still showing"
    pexpect_not "(and the program under the pointer gets no click)" A "$n" "press|release"

    # Control Panel > Display's Preview: the mouse is still moving from the click
    in_bus gdbus call --session --dest org.wayland95.ScreenSaver --object-path /org/wayland95/ScreenSaver \
        --method org.wayland95.ScreenSaver.Preview >/dev/null
    pointer move:700,500 wait:0.1 move:760,540 wait:0.3; shot preview
    saver_on preview; expect_true $? "Preview shows it, and the mouse moving just after doesn't end it" "$(pixel preview 640 400)"
    sleep 1.5; pointer move:300,300 wait:0.1 move:500,500 wait:0.3; shot preview-end
    ! saver_on preview-end; expect_true $? "(a move after that does)" "still showing"

    # the Matrix saver (digital rain): chosen in the settings, it's what shows
    printf '[ScreenSaver]\nName=matrix\nWait=1\nPassword=false\n' >"$CONFIG/wayland95/settings.ini"; sleep 0.6
    in_bus gdbus call --session --dest org.wayland95.ScreenSaver --object-path /org/wayland95/ScreenSaver \
        --method org.wayland95.ScreenSaver.Preview >/dev/null
    sleep 4; shot matrix
    local rain dark
    rain=$(magick "$WORK/$SUITE-matrix.png" -fill black +opaque "#00ff41" -fill white -opaque "#00ff41" -format "%[fx:int(mean*w*h)]" info: 2>/dev/null)
    dark=$(magick "$WORK/$SUITE-matrix.png" -crop 1280x12+0+788 +repage -fill white +opaque black -format "%[fx:int(100*mean)]" info: 2>/dev/null)
    [ "${rain:-0}" -gt 300 ] && [ "$(magick "$WORK/$SUITE-matrix.png" -format "%[fx:int(100*mean)]" info:)" -lt 25 ] && [ "${dark:-100}" -lt 60 ]
    expect_true $? "the Matrix saver: green rain on black, over the taskbar too" "green pixels: $rain; the taskbar's strip $dark% not black"
    sleep 1.5; shot matrix2
    [ "$(magick compare -metric AE "$WORK/$SUITE-matrix.png" "$WORK/$SUITE-matrix2.png" null: 2>&1 | cut -d' ' -f1)" -gt 500 ]
    expect_true $? "and it moves" "two pictures 1.5 s apart are the same"
    pointer move:300,300 wait:0.1 move:520,480 wait:0.3; shot matrix-end
    [ "$(pixel matrix-end 640 790)" != 000000 ] || [ "$(pixel matrix-end 100 600)" = 008080 ]
    expect_true $? "(a move ends it)" "still showing"
    printf '[ScreenSaver]\nName=blank\nWait=1\nPassword=false\n' >"$CONFIG/wayland95/settings.ini"; sleep 0.6

    # held off over D-Bus (browsers, video players)
    holder
    away; sleep 3.5; shot held
    ! saver_on held && shell_said "Screen saver: held off by w95test (playing a video)"
    expect_true $? "a program holding it off over D-Bus keeps it away" "$(pixel held 640 400): $(grep "Screen saver" "$WORK/$SUITE-shell.log" | tail -2)"
    kill "$HOLDER"; sleep 1; shot let-go
    saver_on let-go && shell_said "a program that held it off went away"
    expect_true $? "when that program goes (even without saying so), it starts" "$(pixel let-go 640 400): $(grep "Screen saver" "$WORK/$SUITE-shell.log" | tail -1)"
    pointer key:Escape wait:0.3

    # password protected: the session is locked
    settings_write $'[ScreenSaver]\nName=blank\nWait=1\nPassword=true'
    query activate A; sleep 0.3; away; sleep 3.5; shot locked
    saver_on locked && grep -q "\] locked$" "$CLOG"
    expect_true $? "password protected: it locks the session (the compositor says so)" "$(pixel locked 640 400): $(grep -i lock "$CLOG" | tail -2)"
    n=$(pmark A)
    pointer key:a wait:0.6; shot ask
    [ "$(pixel ask 480 460)" = c0c0c0 ] && [ "$(pixel ask 300 300)" = 000000 ]
    expect_true $? "a key asks for the password, over the screen saver" "$(pixel ask 480 460) at the box, $(pixel ask 300 300) around"
    pointer type:wrong key:Return wait:2.5; shot wrong
    grep -q "unix_chkpwd: wrong password for $(id -un)" "$FAKE_LOG" && [ "$(pixel wrong 480 460)" = c0c0c0 ] && ! grep -q "\] unlocked$" "$CLOG"
    expect_true $? "a wrong password: still locked, it asks again" "$(tail -2 "$FAKE_LOG"): $(grep -i lock "$CLOG" | tail -1)"
    pexpect_not "(nothing typed reached the program)" A "$n" "key"
    pointer key:Escape wait:0.6; shot cancelled
    saver_on cancelled && [ "$(pixel cancelled 480 460)" = 000000 ]
    expect_true $? "Escape: the password box goes, the screen saver (and the lock) stays" "$(pixel cancelled 480 460)"
    # the desktop's own keys while locked: Ctrl+Esc must not open the Start
    # menu behind the lock (it would take the keyboard: R, a command, Enter)
    # (a path w95input can type: no capitals. What's typed goes to the
    # lock screen's password box instead: a wrong password)
    local escaped=/tmp/w95-lock-escaped-$$
    rm -f "$escaped"
    pointer key:ctrl+Escape wait:0.8 key:r wait:0.8 type:"touch $escaped" key:Return wait:3
    pointer key:ctrl+shift+Escape wait:0.8
    [ ! -e "$escaped" ] && ! grep -q 'Launcher: started.*\(touch\|win95sysmon\)' "$WORK/$SUITE-shell.log"
    expect_true $? "locked: Ctrl+Esc (then R, a command) and Ctrl+Shift+Esc start nothing" "$(ls "$escaped" 2>&1 | tail -1); $(grep 'Launcher: started' "$WORK/$SUITE-shell.log" | tail -2)"
    rm -f "$escaped"
    # (back to the screen saver alone, whatever those keys left)
    for _ in 1 2 3; do
        shot lockkeys
        [ "$(pixel lockkeys 480 460)" = c0c0c0 ] || break
        pointer key:Escape wait:0.8
    done
    pointer key:a wait:0.6 type:right-password key:Return wait:1; shot unlocked
    ! saver_on unlocked && grep -q "\] unlocked$" "$CLOG"
    expect_true $? "the right password unlocks it" "$(pixel unlocked 640 400): $(grep -i lock "$CLOG" | tail -1)"
    pointer type:c wait:0.3
    pexpect "(and the program has the keyboard again)" A "$n" "key c"
    # Preview never locks
    in_bus gdbus call --session --dest org.wayland95.ScreenSaver --object-path /org/wayland95/ScreenSaver \
        --method org.wayland95.ScreenSaver.Preview >/dev/null
    sleep 1.8; pointer key:a wait:0.5; shot preview-pw
    ! saver_on preview-pw && [ "$(grep -c "\] locked$" "$CLOG")" = 1 ]; expect_true $? "Preview doesn't lock: a key ends it" "$(pixel preview-pw 640 400)"

    # the shell dies while locked: the screen stays locked
    away; sleep 3.5
    grep -q "\] locked$" <(tail -3 "$CLOG"); expect_true $? "(locked again)" "$(tail -2 "$CLOG")"
    { kill -9 "$SHELL_PID"; wait "$SHELL_PID"; } 2>/dev/null; sleep 1; shot dead
    [ "$(pixel dead 640 400)" = 000000 ] && [ "$(pixel dead 640 790)" = 000000 ] && grep -q "staying locked" "$CLOG"
    expect_true $? "if the shell dies while locked, the screen stays locked" "$(pixel dead 640 400): $(tail -1 "$CLOG")"
    n=$(pmark A)
    pointer type:x wait:0.3
    pexpect_not "(and no program gets the keyboard)" A "$n" "key"
}

# --- the power policy ---------------------------------------------------------
# win95shell --desktop-session with tests/fakes/logind.py (a laptop; the test opens
# and closes its lid) and a pretend battery (POWER_SUPPLY). A minute is 2
# seconds here. Power actions are only logged ("Power: would ...").
battery() { # ONLINE STATUS PERCENT
    echo "$1" >"$POWER_SUPPLY/AC/online"; echo "$2" >"$POWER_SUPPLY/BAT0/status"; echo "$3" >"$POWER_SUPPLY/BAT0/capacity"
}
lid() { in_bus gdbus call --session --dest org.freedesktop.login1 --object-path /org/freedesktop/login1 \
    --method org.freedesktop.login1.Manager.SetLid "$1" >/dev/null; }
display_turned() { grep -c "output HEADLESS-1 turned $1" "$CLOG"; }
suite_power() {
    say "power: display off, sleep, the lid, the power buttons, a low battery (win95shell --desktop-session)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    local POWER_SUPPLY=$WORK/power-$RUN
    mkdir -p "$POWER_SUPPLY/AC" "$POWER_SUPPLY/BAT0"
    echo Mains >"$POWER_SUPPLY/AC/type"; echo Battery >"$POWER_SUPPLY/BAT0/type"
    battery 1 Charging 80
    printf '[ScreenSaver]\nName=none\n[Power]\ndisplayOffAC=1\nsleepAC=2\ndisplayOffBattery=1\nsleepBattery=0\nlidAction=display\npowerButton=ask\nsleepButton=sleep\ncriticalBattery=hibernate\n' \
        >"$CONFIG/wayland95/settings.ini"
    start_probe A qt cc0000 || return
    WITH_LOGIND=1 MINUTE_MS=2000 start_shell --desktop-session || return
    grep -q "logind: Inhibit ('handle-power-key:handle-suspend-key:handle-hibernate-key:handle-lid-switch'" "$FAKE_LOG"
    expect_true $? "as the session, the power keys and the lid are the desktop's (logind is told)" "$(grep logind: "$FAKE_LOG")"
    query activate A; sleep 0.3

    # idle: the display goes off after a "minute", input turns it on
    local off on
    away; sleep 2.8
    [ "$(display_turned off)" -ge 1 ]; expect_true $? "idle for its time: the display turns off" "$(grep -i "turned\|display" "$CLOG" "$WORK/$SUITE-shell.log" | tail -3)"
    local n; n=$(pmark A)
    pointer key:Shift_L wait:0.5
    [ "$(display_turned on)" -ge 1 ]; expect_true $? "a key turns it on again" "$(grep turned "$CLOG" | tail -2)"
    # and sleep after two
    off=$(display_turned off)
    away; sleep 4.8
    shell_said "Power: would Suspend"; expect_true $? "idle for longer: the computer goes to sleep (only logged)" "$(grep Power: "$WORK/$SUITE-shell.log" | tail -2)"
    pointer key:Shift_L wait:0.5

    # held off by a program
    holder
    off=$(display_turned off)
    away; sleep 2.8
    [ "$(display_turned off)" = "$off" ]; expect_true $? "a program holding the screen saver off keeps the display on" "it went off"
    kill "$HOLDER"; pointer key:Shift_L wait:0.3

    # the lid (lidAction=display)
    off=$(display_turned off); on=$(display_turned on)
    lid true; sleep 0.6
    [ "$(display_turned off)" -gt "$off" ]; expect_true $? "closing the lid: its action (the display off)" "$(grep "turned\|power:" "$CLOG" "$WORK/$SUITE-shell.log" | tail -2)"
    lid false; sleep 0.6
    [ "$(display_turned on)" -gt "$on" ]; expect_true $? "opening it: the display comes on" "$(grep turned "$CLOG" | tail -2)"

    # the buttons (the compositor passes them to the shell)
    n=$(pmark A)
    pointer key:XF86PowerOff wait:0.6; away; shot power
    expect_color "the power button: Shut Down asks what to do (powerButton=ask)" power 1200 500 004646
    pointer key:Escape wait:0.5
    pexpect_not "(the program never saw the button)" A "$n" "key"
    local sleeps; sleeps=$(grep -c "Power: would Suspend" "$WORK/$SUITE-shell.log")
    pointer key:XF86Sleep wait:0.5
    [ "$(grep -c "Power: would Suspend" "$WORK/$SUITE-shell.log")" -gt "$sleeps" ]; expect_true $? "the sleep button sleeps" "$(grep power: "$WORK/$SUITE-shell.log" | tail -2)"

    # a critically low battery: a warning, then a minute later its action
    battery 0 Discharging 4
    for _ in $(seq 20); do shell_said "notice from Power: Battery critically low" && break; sleep 0.25; done
    shell_said "notice from Power: Battery critically low"; expect_true $? "unplugged at 4%: a warning that it will hibernate in a minute" "$(grep -i "notice\|battery" "$WORK/$SUITE-shell.log" | tail -3)"
    for _ in $(seq 16); do shell_said "Power: would Hibernate" && break; sleep 0.25; done
    shell_said "Power: would Hibernate"; expect_true $? "and then it hibernates (only logged)" "$(grep Power: "$WORK/$SUITE-shell.log" | tail -2)"
}

# --- Print Screen and the screen capture tool ---------------------------------
# The tool's toolbar (Ctrl+Shift+5) along the bottom: Entire Screen, Window,
# Selection, then Options and Capture.
newest() { ls -t "$1"/Screenshot*.png 2>/dev/null | head -1; }
img_size() { magick "$1" -format "%wx%h" info: 2>/dev/null; }
img_pixel() { magick "$1" -format "%[hex:p{$2,$3}]" info: 2>/dev/null | cut -c1-6 | tr 'A-F' 'a-f'; }
suite_capture() {
    say "capture: Print Screen and the screen capture tool (win95shell, screencopy)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    start_probe A qt cc0000 || return
    start_shell || return
    query activate A; sleep 0.3
    locate_probe A 240 228 || return
    local home=$WORK/home-$SUITE f n
    n=$(pmark A)
    pointer key:Print wait:1
    f=$(newest "$home")
    [ -n "$f" ] && [ "$(img_size "$f")" = 1280x800 ]; expect_true $? "Print Screen: a picture of the whole screen in the home folder (no Pictures folder)" "${f:-no file}: $(img_size "$f")"
    [ "$(img_pixel "$f" 1200 400)" = 008080 ] && [ "$(img_pixel "$f" $((PX + 40)) $((PY + 40)))" = cc0000 ] && [ "$(img_pixel "$f" 640 790)" = c0c0c0 ]
    expect_true $? "(what's on the screen: the desktop, the window, the taskbar)" "$(img_pixel "$f" 1200 400) $(img_pixel "$f" $((PX + 40)) $((PY + 40))) $(img_pixel "$f" 640 790)"
    shell_said "notice from Wayland 95: Screenshot saved"; expect_true $? "(a notice says where)" "$(grep -i "screen" "$WORK/$SUITE-shell.log" | tail -2)"
    pexpect_not "(the program didn't get the key)" A "$n" "key"
    in_bus gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications \
        --method org.freedesktop.Notifications.CloseNotification 1 >/dev/null 2>&1; sleep 0.5

    away; shot empty
    pointer key:ctrl+shift+5 wait:0.6; away; shot tool
    differs empty tool 440 60 420 680; expect_true $? "Ctrl+Shift+5 opens the capture tool (its toolbar along the bottom)" "nothing changed"
    pointer key:Escape wait:0.5; away; shot tool-closed
    ! differs empty tool-closed 440 60 420 680; expect_true $? "Escape closes it" "it's still there"

    # a selection (the middle of the screen at first), Return to take it
    pointer key:ctrl+shift+5 wait:0.6 key:Return wait:1.2
    f=$(newest "$home/Pictures")
    [ -n "$f" ] && [ "$(img_size "$f")" = 640x400 ]; expect_true $? "Selection: Return takes the selected part, saved in Pictures" "${f:-no file}: $(img_size "$f")"
    [ "$(img_pixel "$f" 600 380)" = 008080 ]; expect_true $? "(the picture has none of the tool in it: not dimmed)" "$(img_pixel "$f" 600 380)"
    away; shot thumb
    differs empty thumb 200 146 1064 604 && [ "$(pixel thumb 1100 746)" != 008080 ] && [ "$(pixel thumb 1100 752)" = 008080 ] \
        && [ "$(pixel thumb 1100 600)" = 008080 ] && [ "$(pixel thumb 1062 700)" = 008080 ]
    expect_true $? "its thumbnail shows at the bottom right, 16 pixels clear of the edge and the taskbar" \
        "$(pixel thumb 1100 746) at its bottom, $(pixel thumb 1100 752) below, $(pixel thumb 1100 600) above, $(pixel thumb 1062 700) left"
    n=$(pmark A)
    pointer click:$((PX + 30)),$((PY + 30)) wait:0.3
    pexpect "(the desktop works meanwhile: a click reaches the window)" A "$n" "press 1"
    sleep 5; away; shot thumb-gone
    ! differs empty thumb-gone 200 146 1064 604; expect_true $? "(and goes after a few seconds)" "it's still there"

    # a window: its frame and all
    local size; size=$(last_size A)
    pointer key:ctrl+shift+5 wait:0.6 click:542,716 wait:0.5 move:$((PX + 50)),$((PY + 50)) wait:0.3 click:$((PX + 50)),$((PY + 50)) wait:1.2
    f=$(newest "$home/Pictures")
    local w=${size%x*} h=${size#*x}
    [ "$(img_size "$f")" = "$((w + 6))x$((h + 28))" ]; expect_true $? "Window: a click on a window takes it, frame and all" "$(img_size "$f"), the window is $size"
    [ "$(img_pixel "$f" 40 60)" = cc0000 ] && [ "$(img_pixel "$f" 0 0)" != 008080 ]
    expect_true $? "(its picture: the window, from the frame's corner)" "$(img_pixel "$f" 40 60) inside, $(img_pixel "$f" 0 0) at the corner"

    # the entire screen: a click anywhere
    pointer key:ctrl+shift+5 wait:0.6 click:464,716 wait:0.5 click:900,300 wait:1.2
    f=$(newest "$home/Pictures")
    [ "$(img_size "$f")" = 1280x800 ] && [ "$(img_pixel "$f" 640 716)" = 008080 ] && [ "$(img_pixel "$f" 1200 400)" = 008080 ]
    expect_true $? "Entire Screen: a click takes all of it, without the tool" "$(img_size "$f"): $(img_pixel "$f" 640 716) where the toolbar was"
}

# --- Accessibility Options (the compositor's keys, the shell's sounds) ---------
access_write() { settings_write "[Accessibility]"$'\n'"$1"; sleep 0.3; }
tone_played() { grep -c "^sound: .*tones/$1.wav" "$FAKE_LOG"; }
setting_is() { grep -q "^$1=$2" "$CONFIG/wayland95/settings.ini"; }
suite_accessibility() {
    say "accessibility: StickyKeys, FilterKeys, ToggleKeys, MouseKeys, their shortcuts, SoundSentry (compositor and win95shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    start_probe A qt cc0000 || return
    MINUTE_MS=2000 start_shell || return
    query activate A; sleep 0.3
    locate_probe A 240 228 || return
    local n t

    # StickyKeys. A keyboard's held keys go with it, and each w95input is a
    # keyboard of its own: each sequence is typed by one, as a person types
    # on one keyboard
    access_write "stickyKeys=true"
    away; shot sticky-before
    n=$(pmark A); t=$(tone_played click)
    ( sleep 0.7; shot sticky-held ) &
    pointer key:Shift_L wait:1.2 type:a wait:0.2 type:b wait:0.3
    wait $!
    [ "$(tone_played click)" -gt "$t" ]; expect_true $? "StickyKeys: Shift pressed and let go clicks" "$(grep sound: "$FAKE_LOG" | tail -2)"
    differs sticky-before sticky-held 300 40 490 690; expect_true $? "(and says it's holding Shift, above the taskbar)" "nothing shown"
    [ "$(pevents A "$n" | tr '|' '\n' | grep "^key [aAbB]" | tr '\n' ' ')" = "key A key b " ]
    expect_true $? "the next key gets it (A), the one after doesn't (b)" "$(pevents A "$n")"
    away; shot sticky-used
    ! differs sticky-before sticky-used 300 40 490 690; expect_true $? "(then nothing's shown)" "still shown"
    n=$(pmark A); t=$(tone_played high); local lo; lo=$(tone_played low)
    pointer key:Shift_L wait:0.2 key:Shift_L wait:0.3 type:c wait:0.2 type:d wait:0.3 key:Shift_L wait:0.3 type:e wait:0.3
    [ "$(tone_played high)" -gt "$t" ]; expect_true $? "Shift twice locks it (a high tone)" "$(grep sound: "$FAKE_LOG" | tail -3)"
    [ "$(tone_played low)" -gt "$lo" ]; expect_true $? "once more unlocks it (a low tone)" "$(grep sound: "$FAKE_LOG" | tail -3)"
    [ "$(pevents A "$n" | tr '|' '\n' | grep "^key [cCdDeE]" | tr '\n' ' ')" = "key C key D key e " ]
    expect_true $? "(every key gets it while locked: C, D; then e)" "$(pevents A "$n")"
    n=$(pmark A)
    pointer key:shift+f wait:0.2 type:g wait:0.3
    [ "$(pevents A "$n" | tr '|' '\n' | grep "^key [fFgG]" | tr '\n' ' ')" = "key F key g " ]
    expect_true $? "Shift held with a key works as ever (F), and isn't kept (g)" "$(pevents A "$n")"
    n=$(pmark A)
    pointer key:Shift_L wait:0.3 click:$((PX + 30)),$((PY + 30)) wait:0.3 type:h wait:0.3
    pexpect "a click uses it too (the key after is h)" A "$n" "key h"
    n=$(pmark A)
    ( sleep 0.6; access_write "stickyKeys=false" ) &
    pointer key:Shift_L wait:1.5 type:i wait:0.3
    wait $!
    pexpect "turned off while it holds Shift, Shift is let go (i)" A "$n" "key i"

    # FilterKeys
    access_write $'filterKeys=true\nfilterSlowMs=500\nfilterBounceMs=0'
    n=$(pmark A); t=$(tone_played click)
    pointer key:j wait:0.3 keydown:k wait:0.8 keyup:k wait:0.3
    pexpect_not "FilterKeys (slow keys): a quick tap is ignored" A "$n" "key j"
    pexpect "(a key held long enough counts, with a click)" A "$n" "key k"
    [ "$(tone_played click)" -gt "$t" ]; expect_true $? "(the click)" "$(grep sound: "$FAKE_LOG" | tail -1)"
    access_write $'filterKeys=true\nfilterSlowMs=0\nfilterBounceMs=500'
    n=$(pmark A)
    pointer type:m wait:0.1 type:m wait:0.7 type:m wait:0.3
    [ "$(pevents A "$n" | tr '|' '\n' | grep -c "^key m")" = 2 ]
    expect_true $? "(bounce keys: pressed again at once is ignored, after a moment counts)" "$(pevents A "$n")"
    access_write "filterKeys=false"
    n=$(pmark A); pointer type:o wait:0.3
    pexpect "(turned off, keys are keys again)" A "$n" "key o"

    # ToggleKeys
    access_write "toggleKeys=true"
    t=$(tone_played high); lo=$(tone_played low)
    pointer key:Caps_Lock wait:0.4 key:Caps_Lock wait:0.4
    [ "$(tone_played high)" -gt "$t" ]; expect_true $? "ToggleKeys: Caps Lock on, a high tone" "$(grep sound: "$FAKE_LOG" | tail -2)"
    [ "$(tone_played low)" -gt "$lo" ]; expect_true $? "(off, a low one)" "$(grep sound: "$FAKE_LOG" | tail -2)"
    access_write "toggleKeys=false"

    # MouseKeys (with Num Lock on, the digits move the pointer)
    access_write $'mouseKeys=true\nmouseKeysNumLockOn=true\nmouseKeysSpeed=5'
    n=$(pmark A)
    pointer move:$((PX + 30)),$((PY + 60)) wait:0.2 key:Num_Lock wait:0.2 keydown:KP_Right wait:0.6 keyup:KP_Right wait:0.2 \
        key:KP_Begin wait:0.4 key:KP_Subtract wait:0.1 key:KP_Begin wait:0.4 key:KP_Divide wait:0.2 key:Num_Lock wait:0.2
    local line x
    line=$(pevents A "$n" | tr '|' '\n' | grep "^press 1" | tail -1); x=$(echo "$line" | awk '{print $3}')
    [ -n "$x" ] && [ "$x" -gt 60 ]; expect_true $? "MouseKeys: 6 on the number pad moves the pointer right, 5 clicks" "$(pevents A "$n")"
    pexpect "(- chooses the right button)" A "$n" "press 3"
    pexpect_not "(the number pad's keys don't reach the program)" A "$n" "key [^N]"
    access_write "mouseKeys=false"

    # the shortcuts: the shell turns the feature on (settings.ini) and says so
    access_write ""
    pointer key:Shift_L key:Shift_L key:Shift_L key:Shift_L key:Shift_L wait:1
    setting_is stickyKeys true && shell_said "accessibility shortcut: stickyKeys on" && shell_said "notice from Accessibility Options: StickyKeys is on"
    expect_true $? "Shift five times turns StickyKeys on (and says so)" "$(grep -i accessib "$WORK/$SUITE-shell.log" | tail -2)"
    pointer key:Shift_L key:Shift_L key:Shift_L key:Shift_L key:Shift_L wait:1
    setting_is stickyKeys false; expect_true $? "(five more turn it off)" "$(grep stickyKeys "$CONFIG/wayland95/settings.ini")"
    pointer key:Shift_L wait:0.2
    pointer keydown:Alt_L keydown:Shift_L key:Num_Lock keyup:Shift_L keyup:Alt_L wait:1
    setting_is mouseKeys true; expect_true $? "Left Alt + Left Shift + Num Lock: MouseKeys" "$(grep -i accessib "$WORK/$SUITE-shell.log" | tail -1)"
    pointer key:Num_Lock wait:0.2
    pointer keydown:Num_Lock wait:5.5 keyup:Num_Lock wait:0.5
    setting_is toggleKeys true; expect_true $? "Num Lock held five seconds: ToggleKeys" "$(grep -i accessib "$WORK/$SUITE-shell.log" | tail -1)"
    pointer keydown:Shift_R wait:8.5 keyup:Shift_R wait:0.5
    setting_is filterKeys true; expect_true $? "right Shift held eight seconds: FilterKeys" "$(grep -i accessib "$WORK/$SUITE-shell.log" | tail -1)"
    access_write $'highContrastShortcut=true'
    pointer keydown:Alt_L keydown:Shift_L key:Print keyup:Shift_L keyup:Alt_L wait:1
    shell_said "accessibility shortcut: highContrast on"; expect_true $? "Left Alt + Left Shift + Print Screen: High Contrast" "$(grep -i accessib "$WORK/$SUITE-shell.log" | tail -1)"
    access_write $'stickyShortcut=false'
    pointer key:Shift_L key:Shift_L key:Shift_L key:Shift_L key:Shift_L wait:1
    ! setting_is stickyKeys true; expect_true $? "(a shortcut that's turned off does nothing)" "$(grep stickyKeys "$CONFIG/wayland95/settings.ini")"

    # SoundSentry and ShowSounds: a program's sound, seen
    access_write $'soundSentry=true\nsoundSentryFlash=desktop\nshowSounds=true'
    away; shot quiet
    in_bus gdbus call --session --dest org.wayland95.Accessibility --object-path /org/wayland95/Accessibility \
        --method org.wayland95.Accessibility.SoundPlayed notification >/dev/null; shot flash
    local p; p=$(pixel flash 1200 400)
    [ "$p" != 008080 ] && [ "$((16#${p:0:2}))" -gt 128 ]; expect_true $? "SoundSentry: the screen flashes when a sound plays" "$p at 1200,400"
    sleep 0.5; shot caption
    differs quiet caption 300 40 490 690; expect_true $? "ShowSounds: a caption names it" "nothing shown"

    # Automatic reset: after a while without input (a minute is 2 seconds here)
    access_write $'stickyKeys=true\nautoReset=true\nautoResetMinutes=1'
    away; sleep 3
    setting_is stickyKeys false && shell_said "automatic reset: stickyKeys"
    expect_true $? "Automatic reset turns them off after its time without input" "$(grep -i "reset" "$WORK/$SUITE-shell.log" | tail -1)"
}

# --- Alt+Tab's box, the desktop's keys, the window menu, End Task -------------
windowkeys_menu_shown() { [ "$(pixel "$1" "$2" "$3")" = c0c0c0 ]; }   # SHOT X Y: a menu's face there
suite_windowkeys() {
    say "windowkeys: the Alt+Tab box, Ctrl+Esc, the window menu, End Task (win95shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    # (the shell first: the taskbar's buttons are then A, B, C in order)
    start_shell || return
    start_probe A qt cc0000 || return
    start_probe B qt 00cc00 || return
    start_probe C qt 0000cc || return
    query activate C; sleep 0.4; away; shot before
    local n

    # Alt+Tab: the shell draws the box; the windows stay where they are
    ( sleep 0.8; shot box ) &
    pointer keydown:alt key:Tab wait:1.4 keyup:alt
    wait $!
    differs before box 200 120 540 340; expect_true $? "Alt+Tab shows the box in the middle of the screen" "nothing there"
    ! differs before box 400 260 0 0; expect_true $? "(the windows stay as they are while it shows)" "they moved"
    expect_active "letting go of Alt picks the window used before" B
    away; shot box-gone
    ! differs before box-gone 200 120 540 340; expect_true $? "(and the box goes)" "still there"
    ( sleep 0.8; shot box2 ) &
    pointer keydown:alt key:Tab key:Tab wait:1.4 key:Escape keyup:alt
    wait $!
    differs before box2 200 120 540 340; expect_true $? "(with two Tabs too)" "nothing there"
    expect_active "Escape: no change" B

    # Ctrl+Esc and Ctrl+Shift+Esc
    n=$(pmark B)
    pointer key:ctrl+Escape wait:0.7; away; shot start
    expect_pixel "Ctrl+Esc opens the Start menu" start 120 600 c0c0c0
    pointer key:Escape wait:0.5
    pexpect_not "(the program doesn't get the Escape)" B "$n" "key Escape"
    pointer key:ctrl+shift+Escape wait:0.5
    for _ in $(seq 20); do [ "$(windows_of win95sysmon)" -ge 1 ] && break; sleep 0.5; done
    [ "$(windows_of win95sysmon)" -ge 1 ]; expect_true $? "Ctrl+Shift+Esc opens the System Monitor" "$(query list | tr '\n' ' ')"
    query list | sed -n 's/^\([^|]*\)|win95sysmon|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.8

    # the window menu: right-click on the title bar
    query activate B; sleep 0.4
    locate_probe B 400 360 || return
    local tx=$((PX + 40)) ty; ty=$(title_y "$PY")
    pointer click:$tx,$ty,right wait:0.6; shot menu
    windowkeys_menu_shown menu $((tx + 125)) $((ty + 25)); expect_true $? "a right-click on a title bar opens the window menu there" "$(pixel menu $((tx + 125)) $((ty + 25)))"
    pointer key:n wait:0.6
    query list | grep -q "^B|.*minimized"; expect_true $? "its Minimize minimizes it" "$(query list | tr '\n' ' ')"
    query activate B; sleep 0.5
    pointer key:alt+space wait:0.6; shot altspace
    windowkeys_menu_shown altspace $((PX + 125)) $((PY + 25)); expect_true $? "Alt+Space opens it at the window's corner" "$(pixel altspace $((PX + 125)) $((PY + 25)))"
    pointer key:x wait:0.8
    query list | grep -q "^B|.*maximized"; expect_true $? "Maximize" "$(query list | tr '\n' ' ')"
    pointer key:alt+space wait:0.6 key:r wait:0.8
    ! query list | grep -q "^B|.*maximized"; expect_true $? "Restore" "$(query list | tr '\n' ' ')"
    # Move: the window follows the pointer until a click
    local size; size=$(last_size B)
    local w=${size%x*} h=${size#*x} ox=$PX oy=$PY
    # (Move puts the pointer in the middle of the title bar)
    local mx=$((ox + w / 2 + 100)) my=$((oy - 11 + 60))
    pointer key:alt+space wait:0.6 key:m wait:0.4 move:$((mx - 50)),$((my - 30)) wait:0.2 move:$mx,$my wait:0.3 click:$mx,$my wait:0.4
    locate_probe B $((ox + 100 + 40)) $((oy + 60 + 40)) || return
    near "$PX" $((ox + 100)) 3 && near "$PY" $((oy + 60)) 3; expect_true $? "Move: the window follows the pointer, and a click puts it down" "from $ox,$oy to $PX,$PY"
    # Size: the bottom right corner follows
    # (Size puts it on the bottom right corner)
    local cx=$((PX + w + 60)) cy=$((PY + h + 40))
    pointer key:alt+space wait:0.6 key:s wait:0.4 move:$((cx - 30)),$((cy - 20)) wait:0.2 move:$cx,$cy wait:0.3 click:$cx,$cy wait:0.6
    local nw nh; nw=$(last_size B); nh=${nw#*x}; nw=${nw%x*}
    near "$nw" $((w + 60)) 1 && near "$nh" $((h + 40)) 1; expect_true $? "Size: the corner follows the pointer" "$(last_size B), was $size"
    pointer key:alt+space wait:0.6 key:c wait:0.8
    ! kill -0 "$PID_B" 2>/dev/null; expect_true $? "Close closes it" "B still runs"

    # a program drawing its own title bar (a GTK header bar) asks for the
    # menu itself
    start_probe G headerbar 00cccc || return
    locate_probe G 300 300 || return
    pointer click:$((PX + 60)),$((PY - 20)),right wait:0.6; shot gtk-menu
    windowkeys_menu_shown gtk-menu $((PX + 185)) $((PY + 5)); expect_true $? "GTK's own title bar: a right-click opens the same menu" "$(pixel gtk-menu $((PX + 185)) $((PY + 5)))"
    pointer key:Escape wait:0.4

    # End Task, from a taskbar button's menu: the program's process ends
    query activate A; sleep 0.3
    pointer click:$(task_button 0),$TASKBAR_Y,right wait:0.6 key:e wait:0.6 key:Return wait:1
    # (a killed process stays a zombie until the test reaps it: its window
    # and its state say it's gone)
    gone() { ! query list | grep -q "^$1|" && ! ps -o stat= -p "$2" 2>/dev/null | grep -qv Z; }
    sleep 0.5
    gone A "$PID_A" && grep -q "End Task: ending process $PID_A" "$CLOG"
    expect_true $? "End Task (taskbar button's menu, then yes): the program's process is ended" "$(grep "End Task" "$CLOG")"
    query list | grep -q "^C|" && kill -0 "$SHELL_PID" 2>/dev/null && kill -0 "$COMP_PID" 2>/dev/null
    expect_true $? "(nothing else: the other programs, the shell and the desktop carry on)" "something else ended"
    start_probe X x11 cccc00 || return
    # (the buttons now: C, G, X)
    pointer click:$(task_button 2),$TASKBAR_Y,right wait:0.6 key:e wait:0.6 key:Return wait:1.5
    gone X "$PID_X"; expect_true $? "End Task on an X11 program ends it too" "$(grep "End Task" "$CLOG" | tail -1)"
}

# --- the compositor starts the shell (--shell), and starts it again -----------
suite_shellstart() {
    say "shellstart: the compositor starts the shell, privately, and again if it goes (wayland95-compositor --shell)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    stop_all
    shell_prepare || return
    local home=$WORK/home-$SUITE
    # an autostart program: it must start once, not again with the shell
    COMP_EXTRA=(--shell "$SHELL_WRAPPER" --session)
    start_compositor
    COMP_EXTRA=()
    mkdir -p "$CONFIG/autostart"
    wait_shell_ready; expect_true $? "the compositor starts the shell" "$(tail -3 "$WORK/$SUITE-shell.log"; grep -i shell "$CLOG" | tail -2)"
    away; shot started
    expect_pixel "(its taskbar is there)" started 640 790 c0c0c0
    grep -q "win95shell: ready (the session's desktop)" "$WORK/$SUITE-shell.log"; expect_true $? "(as the session's: the compositor's --session gives the shell --desktop-session)" "$(grep ready "$WORK/$SUITE-shell.log")"
    grep -q "the compositor sends the desktop's keys here" "$WORK/$SUITE-shell.log"; expect_true $? "(and it has the desktop's keys)" "$(tail -3 "$WORK/$SUITE-shell.log")"
    local shell_pid; shell_pid=$(sed -n 's/.*started the shell .* (pid \([0-9]*\)).*/\1/p' "$CLOG" | tail -1)

    # nothing else can take the shell's part: the protocol is the shell's alone
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET timeout 8 "$SHELL_BIN" >"$WORK/$SUITE-other.log" 2>&1 &
    local other=$!
    sleep 4
    ! grep -q "sends the desktop's keys here\|another shell" "$WORK/$SUITE-other.log"
    expect_true $? "another program doesn't even see the shell's protocol" "$(tail -3 "$WORK/$SUITE-other.log")"
    kill "$other" 2>/dev/null; wait "$other" 2>/dev/null

    # the shell dies: it's started again, without the start-up's sound or autostart
    local sounds; sounds=$(grep -c "service-login" "$FAKE_LOG")
    start_probe Kept qt cc0000 || return   # a window open across it
    kill -9 "$shell_pid"
    wait_shell_ready 2; expect_true $? "the shell dies: the compositor starts it again" "$(grep -i shell "$CLOG" | tail -3)"
    grep -q "win95shell: ready (the session's desktop) (started again)" "$WORK/$SUITE-shell.log"
    expect_true $? "(saying so: --restarted)" "$(grep ready "$WORK/$SUITE-shell.log")"
    away; shot restarted
    expect_pixel "(the taskbar is back)" restarted 640 790 c0c0c0
    expect_pixel "(with a button for the window that stayed open)" restarted $(($(task_button 0) - 74)) 769 '!c0c0c0'
    kill "$PID_Kept"; sleep 1; away; shot kept-closed
    expect_pixel "the window closes after the shell came back: its button goes" kept-closed $(($(task_button 0) - 74)) 769 c0c0c0
    [ "$(grep -c "service-login" "$FAKE_LOG")" = "$sounds" ]; expect_true $? "(no start-up sound again)" "$(grep sound: "$FAKE_LOG")"
    [ "$(grep -c "Session: would tell systemd and D-Bus WAYLAND_DISPLAY" "$WORK/$SUITE-shell.log")" = 1 ]; expect_true $? "(nor the session's start-up again)" "$(grep Session: "$WORK/$SUITE-shell.log")"
    pointer key:ctrl+Escape wait:0.7; away; shot start
    expect_pixel "(and it has the desktop's keys again: Ctrl+Esc)" start 120 600 c0c0c0
    pointer key:Escape wait:0.4

    # dying over and over: after five times in a minute, it's left
    local i
    for i in 1 2 3 4 5 6; do
        shell_pid=$(sed -n 's/.*started the shell .* (pid \([0-9]*\)).*/\1/p' "$CLOG" | tail -1)
        kill -9 "$shell_pid" 2>/dev/null
        for _ in $(seq 40); do
            grep -q "not starting it again" "$CLOG" && break
            [ "$(sed -n 's/.*started the shell .* (pid \([0-9]*\)).*/\1/p' "$CLOG" | tail -1)" != "$shell_pid" ] && break
            sleep 0.1
        done
        grep -q "not starting it again" "$CLOG" && break
    done
    grep -q "keeps going away (five times in a minute): not starting it again" "$CLOG"
    expect_true $? "a shell that keeps dying is left after five times in a minute" "$(grep -i shell "$CLOG" | tail -3)"
    kill -0 "$COMP_PID" 2>/dev/null; expect_true $? "(the desktop itself carries on)" "it stopped"
    # the compositor stops: no shell started again, a clean exit
    kill "$COMP_PID"; local st; wait "$COMP_PID" 2>/dev/null; st=$?
    [ "$st" -eq 0 ] && ! grep -q "Assertion" "$CLOG"; expect_true $? "(and stops cleanly)" "status $st: $(tail -2 "$CLOG")"
}

# --- Control Panel > Date/Time: the time zone ---------------------------------------
# timedated is tests/fakes/timedate.py (America/New_York to start), on the
# test's bus: this computer's time zone is never touched.
suite_timezone() {
    say "timezone: Control Panel > Date/Time changes the time zone; the taskbar clock follows"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    WITH_TIMEDATE=1 start_shell || return
    away; shot tz-before
    magick "$WORK/$SUITE-tz-before.png" -crop 70x20+1205+773 +repage "$WORK/$SUITE-clock-before.png"
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        WAYLAND95_NO_SYSTEM_AGENTS=1 WAYLAND95_TEST_AGENTS_ON_SESSION_BUS=1 \
        "$BUILD/win95control" --applet datetime --tab 1 >"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5; away; shot tz-tab
    # the current zone is the one chosen in the list (selected: navy)
    expect_pixel "the Time Zone tab: the current zone selected in the list" tz-tab 380 338 000080
    # Region: UTC (its one zone is chosen), Apply
    pointer click:190,122 wait:0.6 click:150,320 wait:0.6 click:404,464 wait:1.5
    grep -q "timedate: SetTimezone ('UTC', True)" "$FAKE_LOG"
    expect_true $? "choosing UTC and Apply asks timedated to set it (interactively: a password if needed)" "$(grep timedate "$FAKE_LOG" | tail -2)"
    shell_said "Time zone: UTC"; expect_true $? "the desktop hears of it at once" "$(grep -i 'time zone' "$WORK/$SUITE-shell.log" | tail -1)"
    away; shot tz-after
    magick "$WORK/$SUITE-tz-after.png" -crop 70x20+1205+773 +repage "$WORK/$SUITE-clock-after.png"
    [ "$(magick compare -metric AE "$WORK/$SUITE-clock-before.png" "$WORK/$SUITE-clock-after.png" null: 2>&1 | cut -d' ' -f1)" -gt 20 ]
    expect_true $? "the taskbar clock shows the new time at once (UTC, five hours on from New York)" "the clock looks the same"
    grep -q "Time zone: UTC" "$WORK/$SUITE-control.log"; expect_true $? "(the Control Panel's own time follows too)" "$(tail -2 "$WORK/$SUITE-control.log")"
}

# --- the games: Solitaire and Mines --------------------------------------------
# Each game deals the same game for the same --seed (W95_GAMES_SEED), and
# with W95_GAMES_DEBUG says where its presses landed and what's where, so
# these know what to click. Their options and best times go in $CONFIG.
start_game() { # NAME SEED
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_GAMES_SEED=$2 W95_GAMES_DEBUG=1 "$BUILD/win95$1" >"$WORK/$SUITE-$1.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of "win95$1")" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    [ "$(windows_of "win95$1")" -ge 1 ]
}
game_said() { grep -q "$2" "$WORK/$SUITE-$1.log"; } # GAME TEXT
# where the game's window is: a click at X,Y and where the game says it
# landed. Sets GX, GY (the window's top left on screen).
locate_game() { # GAME X Y
    pointer click:"$2","$3"
    local line; line=$(grep "$1: press" "$WORK/$SUITE-$1.log" | tail -1)
    [ -n "$line" ] || return 1
    GX=$(($2 - $(echo "$line" | awk '{print $(NF-1)}')))
    GY=$(($3 - $(echo "$line" | awk '{print $NF}')))
}
# Solitaire's piles as it last told them: pile NAME COUNT TOP X Y FACEUP
spile() { grep "solitaire: pile $1 " "$WORK/$SUITE-solitaire.log" | tail -1 | awk -v f="$2" '{ print $(f + 5) }'; } # NAME FIELD(1 count, 2 top, 3 x, 4 y)
sat() { echo "$((GX + $(spile "$1" 3))),$((GY + $(spile "$1" 4)))"; } # NAME: the middle of its top card, on screen
suite_games() {
    say "games: Start > Programs > Games: Solitaire and Mines"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    [ -x "$BUILD/win95solitaire" ] && [ -x "$BUILD/win95mines" ] || { bad "games" "not built"; return; }
    fresh
    start_shell || return

    # the Start menu: Programs > Games has both
    pointer click:30,787 wait:0.6 click:60,496 wait:0.6 move:300,520 wait:0.8
    shot start-games
    pointer click:480,548 wait:0.5
    for _ in $(seq 20); do [ "$(windows_of win95solitaire)" -ge 1 ] && break; sleep 0.25; done
    [ "$(windows_of win95solitaire)" -ge 1 ]; expect_true $? "Start > Programs > Games > Solitaire starts it" "$(query list | tr '\n' ' ')"
    query close "Solitaire"; sleep 0.8

    # --- Solitaire (seed 5: the Ace of diamonds is on column 5, 2S can go on 3H) ---
    start_game solitaire 5; expect_true $? "Solitaire opens" "$(tail -3 "$WORK/$SUITE-solitaire.log")"
    locate_game solitaire 340 430; expect_true $? "(found its window)" "$(tail -3 "$WORK/$SUITE-solitaire.log")"
    away; shot solitaire-dealt
    [ "$(spile stock 1)" = 24 ] && [ "$(spile tab6 1)" = 7 ] && [ "$(spile tab4 2)" = AD ]
    expect_true $? "it deals 7 columns (1 to 7 cards) and 24 in the stock" "stock $(spile stock 1), tab6 $(spile tab6 1), tab4 top $(spile tab4 2)"
    pointer click:"$(sat stock)" wait:0.5
    [ "$(spile stock 1)" = 23 ] && [ "$(spile waste 1)" = 1 ]
    expect_true $? "clicking the stock turns a card over onto the waste" "stock $(spile stock 1), waste $(spile waste 1)"
    pointer move:"$(sat tab4)" click:"$(sat tab4)" click:"$(sat tab4)" wait:0.6
    [ "$(spile found0 2)" = AD ] && [ "$(spile tab4 1)" = 4 ]
    expect_true $? "double-clicking an Ace sends it to a foundation (and the card under it turns over)" "found0 $(spile found0 2), tab4 $(spile tab4 1)"
    local from to; from=$(sat tab1); to=$(sat tab5)
    drag "${from%,*}" "${from#*,}" "${to%,*}" "$((${to#*,} + 10))"; sleep 0.6
    [ "$(spile tab5 2)" = 2S ] && [ "$(spile tab5 1)" = 7 ]
    expect_true $? "dragging the 2 of spades onto the 3 of hearts moves it" "tab5: $(spile tab5 2) ($(spile tab5 1) cards)"
    away; shot solitaire-moved
    from=$(sat tab3); to=$(sat tab0)
    drag "${from%,*}" "${from#*,}" "${to%,*}" "$((${to#*,} + 10))"; sleep 0.6
    game_said solitaire "refused" && [ "$(spile tab3 2)" = 7S ]
    expect_true $? "a card dropped where it can't go goes back" "tab3 top $(spile tab3 2)"
    in_compositor "$W95INPUT" key:ctrl+z >/dev/null 2>&1; sleep 0.6
    [ "$(spile tab5 2)" = 3H ] && [ "$(spile tab1 2)" = 2S ]
    expect_true $? "Ctrl+Z undoes the last move" "tab5 $(spile tab5 2), tab1 $(spile tab1 2)"
    query close "Solitaire"; sleep 0.8

    # --- Mines (seed 3) ---
    start_game mines 3; expect_true $? "Mines opens" "$(tail -3 "$WORK/$SUITE-mines.log")"
    # the first click: never a mine
    locate_game mines 110 170; expect_true $? "(found its window)" "$(tail -3 "$WORK/$SUITE-mines.log")"
    game_said mines "opened" && ! game_said mines "lost"
    expect_true $? "the first cell opened is never a mine" "$(grep 'mines:' "$WORK/$SUITE-mines.log" | tail -3)"
    away; shot mines-first
    local mines cellx celly
    mines=$(grep "mines: mines " "$WORK/$SUITE-mines.log" | tail -1 | awk '{print $NF}')
    # cells: the board is 11,74 in the window, 16 pixels a cell, 9 across
    cellx() { echo $((GX + 11 + ($1 % 9) * 16 + 8)); }
    celly() { echo $((GY + 74 + ($1 / 9) * 16 + 8)); }
    local m0=${mines%%,*}
    pointer click:"$(cellx "$m0")","$(celly "$m0")",right
    game_said mines "mark $m0 1"; expect_true $? "right-click puts a flag on a cell" "$(grep 'mines:' "$WORK/$SUITE-mines.log" | tail -2)"
    away; shot mines-flag
    # open every cell without a mine
    local args=() i
    for i in $(seq 0 80); do
        case ",$mines," in *",$i,"*) continue ;; esac
        args+=("click:$(cellx "$i"),$(celly "$i")")
    done
    pointer "${args[@]}"; sleep 0.6
    game_said mines "won"; expect_true $? "opening every cell without a mine wins" "$(grep 'mines:' "$WORK/$SUITE-mines.log" | tail -2)"
    sleep 0.8; away; shot mines-won
    # (the clicks went on after the last cell: on Mines, behind its dialog)
    query list | grep -q "^New Best Time|win95mines|activated"
    expect_true $? "its dialog stays in front of Mines, with the keyboard, when Mines is clicked" "$(query list | tr '\n' ' ')"
    in_compositor "$W95INPUT" type:tester key:Return >/dev/null 2>&1; sleep 0.8
    grep -q "name=tester" "$CONFIG/win95-wayland/win95mines.conf" 2>/dev/null
    expect_true $? "a best time asks for a name and keeps it" "$(cat "$CONFIG/win95-wayland/win95mines.conf" 2>/dev/null | tr '\n' ' ')"
    away; shot mines-best
    grep -q "mines: best tester" "$WORK/$SUITE-mines.log"
    expect_true $? "Best Times shows the new name" "$(grep 'mines: best' "$WORK/$SUITE-mines.log" | tail -1)"
    in_compositor "$W95INPUT" key:Return >/dev/null 2>&1; sleep 0.3
    # F2: a new game; then a mine loses it
    in_compositor "$W95INPUT" key:F2 >/dev/null 2>&1; sleep 0.4
    pointer click:"$(cellx 40)","$(celly 40)"
    mines=$(grep "mines: mines " "$WORK/$SUITE-mines.log" | tail -1 | awk '{print $NF}')
    m0=${mines%%,*}
    pointer click:"$(cellx "$m0")","$(celly "$m0")"
    game_said mines "lost"; expect_true $? "F2 starts again, and opening a mine loses" "$(grep 'mines:' "$WORK/$SUITE-mines.log" | tail -2)"
    away; shot mines-lost
}

# --- Find: All Files (Start > Find > Files or Folders...) ---------------------------
# In a made-up home folder, never this computer's files. win95files says
# how each search ended ("Find: N found", and each path with W95_FIND_DEBUG).
find_said() { # COUNT: the last search found this many
    local i
    for i in $(seq 30); do
        [ "$(grep -c '^Find: [0-9]* found' "$WORK/$SUITE-shell.log")" -gt "${FIND_SEARCHES:-0}" ] && break
        sleep 0.2
    done
    FIND_SEARCHES=$(grep -c '^Find: [0-9]* found' "$WORK/$SUITE-shell.log")
    grep '^Find: [0-9]* found' "$WORK/$SUITE-shell.log" | tail -1 | grep -q "^Find: $1 found"
}
find_last() { grep '^Find: [0-9]* found' "$WORK/$SUITE-shell.log" | tail -1; }
find_paths() { # the paths of the last search (the lines after its count)
    awk '/^Find: [0-9]+ found/ { n = 0; delete p; next } /^Find: found / { p[n++] = $3 } END { for (i = 0; i < n; i++) print p[i] }' "$WORK/$SUITE-shell.log"
}
# --- the file manager (win95files): renaming --------------------------------------
# In a made-up home folder, never yours (W95_FILES_DEBUG: what My Computer shows).
files_start() { # PATH [ARGS...]
    HOME=$FHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_FILES_DEBUG=1 "$BUILD/win95files" "$@" >>"$WORK/$SUITE-files.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95files)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
}
files_close() {
    query list | sed -n 's/^\([^|]*\)|win95files|.*/\1/p' | while read -r t; do query close "$t"; done
    for _ in $(seq 20); do [ "$(windows_of win95files)" -eq 0 ] && break; sleep 0.25; done
}
suite_files() {
    say "files: the file manager (win95files): renaming folders"
    [ -x "$BUILD/win95files" ] || { bad "win95files" "not built"; return; }
    fresh
    start_shell || return
    FHOME=$WORK/home-$SUITE
    rm -rf "$FHOME"; mkdir -p "$FHOME/Alpha" "$FHOME/Beta" "$FHOME/Gamma"; echo hi >"$FHOME/note.txt"

    # F2 on a folder, in the folder itself
    files_start "$FHOME" --select Alpha
    pointer key:F2 wait:0.4 key:ctrl+a type:apple key:Return wait:0.8
    [ -d "$FHOME/apple" ] && [ ! -e "$FHOME/Alpha" ]
    expect_true $? "F2 renames a folder" "$(ls "$FHOME" | tr '\n' ' ') $(tail -3 "$WORK/$SUITE-files.log")"
    files_close

    # File > Rename, by mouse (maximized: the menu bar is at the top left)
    files_start "$FHOME" --select Beta
    query maximize home-$SUITE; sleep 0.8
    pointer click:18,33 wait:0.5
    away; shot file-menu
    # Open, Open With..., Open Terminal Here, -, New Folder, -, Delete, Rename (18 a row, 8 a line)
    pointer click:40,160 wait:0.5 key:ctrl+a type:banana key:Return wait:0.8
    [ -d "$FHOME/banana" ] && [ ! -e "$FHOME/Beta" ]
    expect_true $? "File > Rename renames a folder" "$(ls "$FHOME" | tr '\n' ' ') $(tail -3 "$WORK/$SUITE-files.log")"

    # in the Details view (its own rename box), a file: the name is
    # selected without its extension, so typing keeps ".txt"
    pointer click:340,59 wait:0.5 key:n wait:0.3 key:F2 wait:0.4 type:memo key:Return wait:0.8
    away; shot details-renamed
    [ -f "$FHOME/memo.txt" ] && [ ! -e "$FHOME/note.txt" ]
    expect_true $? "in the Details view, F2 renames (and keeps the extension)" "$(ls "$FHOME" | tr '\n' ' ') $(tail -3 "$WORK/$SUITE-files.log")"
    files_close

    # from My Computer: open Home, then the right-click menu (the Menu key): Rename
    files_start "My Computer"
    away; shot computer
    pointer key:h wait:0.3 key:Return wait:1 key:g wait:0.3 key:Menu wait:0.5
    away; shot item-menu
    # (from the bottom: Up starts at Properties, then Rename)
    pointer key:Up key:Up key:Return wait:0.5
    away; shot renaming
    pointer key:ctrl+a type:grape key:Return wait:0.8
    away; shot renamed
    [ -d "$FHOME/grape" ] && [ ! -e "$FHOME/Gamma" ]
    expect_true $? "from My Computer > Home, the right-click menu's Rename renames a folder" "$(ls "$FHOME" | tr '\n' ' ') $(tail -3 "$WORK/$SUITE-files.log")"
    files_close
}

# --- the file manager: moving and copying by dragging, and Move/Copy To Folder ---
# a drag as drag() does, with Ctrl pressed on the way (one w95input: its
# keyboard's keys are let go when it ends)
ctrl_drag() { # X1 Y1 X2 Y2
    local steps=20 i args=("move:$1,$2" "down:left")
    for i in $(seq 1 $steps); do
        args+=("move:$(($1 + ($3 - $1) * i / steps)),$(($2 + ($4 - $2) * i / steps))")
        [ "$i" = 5 ] && args+=("keydown:ctrl")
    done
    args+=("wait:0.3" "up:left" "wait:0.2" "keyup:ctrl")
    pointer "${args[@]}"
}
fm_list() { (cd "$FHOME" && find . -mindepth 1 -not -path './.*' | sort | tr '\n' ' '); }
suite_filemove() {
    say "filemove: the file manager (win95files): drag onto folders, Move To Folder... and Copy To Folder..."
    [ -x "$BUILD/win95files" ] || { bad "win95files" "not built"; return; }
    fresh
    start_shell || return
    FHOME=$WORK/home-$SUITE
    rm -rf "$FHOME"; mkdir -p "$FHOME/Dest" "$FHOME/Other"
    echo a >"$FHOME/a.txt"; echo b >"$FHOME/b.txt"; echo c >"$FHOME/c.txt"

    # maximized: Dest, Other, a.txt, b.txt, c.txt in a row of large icons
    # (78 apart, their icons at y 126)
    files_start "$FHOME" --select a.txt
    query maximize home-$SUITE; sleep 0.8
    away; shot start

    # a.txt dragged onto Dest: moved into it, Dest lit while it's over it
    local args=("move:201,126" "down:left") i
    for i in $(seq 1 20); do args+=("move:$((201 - 156 * i / 20)),$((126 + (i % 2)))"); done
    pointer "${args[@]}" wait:0.4
    shot drag-over
    pointer up:left wait:1.2
    [ -f "$FHOME/Dest/a.txt" ] && [ ! -e "$FHOME/a.txt" ]
    expect_true $? "dragging a file onto a folder moves it there" "$(fm_list) $(tail -3 "$WORK/$SUITE-files.log")"
    expect_pixel "(the folder under the pointer is drawn selected while the drag is over it)" drag-over 56 152 000080

    # now Dest, Other, b.txt, c.txt: b.txt with Ctrl onto Other: a copy
    pointer click:201,126 wait:0.3
    ctrl_drag 201 126 123 126; sleep 1.2
    [ -f "$FHOME/Other/b.txt" ] && [ -f "$FHOME/b.txt" ]
    expect_true $? "with Ctrl held, the drop copies instead" "$(fm_list) $(tail -3 "$WORK/$SUITE-files.log")"

    # a folder onto itself, and a file onto the empty space of its own folder: nothing
    drag 45 126 52 140; sleep 0.5
    drag 279 126 600 400; sleep 0.8
    [ -d "$FHOME/Dest" ] && [ -f "$FHOME/c.txt" ] && [ "$(fm_list | wc -w)" = 6 ]
    expect_true $? "dropping a folder on itself, or a file where it already is, changes nothing" "$(fm_list)"
    away; shot after-drags

    # Details view: c.txt (the 4th row, at y 184) onto Dest (the 1st, 130)
    pointer click:340,59 wait:0.6
    drag 30 184 30 130; sleep 1.2
    away; shot details
    [ -f "$FHOME/Dest/c.txt" ] && [ ! -e "$FHOME/c.txt" ]
    expect_true $? "in the Details view, dragging a file onto a folder moves it" "$(fm_list) $(tail -3 "$WORK/$SUITE-files.log")"

    # the right-click menu: Move To Folder... (V) on b.txt; the Browse for
    # Folder box opens at this folder (home); O picks Other, Enter moves:
    # Other has a b.txt, so this one is "Copy of b.txt" there
    pointer click:340,59 wait:0.6 key:b wait:0.3 key:Menu wait:0.5
    away; shot item-menu
    pointer key:v wait:1
    away; shot browse
    [ "$(windows_of win95files)" -ge 2 ]; expect_true $? "Move To Folder... opens the Browse for Folder box" "$(query list | tr '\n' ' ')"
    pointer key:o wait:0.4 key:Return wait:1.5
    [ -f "$FHOME/Other/b.txt" ] && [ -f "$FHOME/Other/Copy of b.txt" ] && [ ! -e "$FHOME/b.txt" ]
    expect_true $? "choosing Other and Move moves it there (a name taken there: Copy of)" "$(fm_list) $(tail -3 "$WORK/$SUITE-files.log")"

    # Copy To Folder... (Y) on Other: into Dest, by a new folder made there
    # (Make New Folder, named "Saved" in place)
    pointer key:o wait:0.3 key:Menu wait:0.5 key:y wait:1
    pointer key:d wait:0.4
    away; shot browse-dest
    pointer key:alt+m wait:0.5 type:saved key:Return wait:0.5
    away; shot browse-new-folder
    pointer key:Return wait:1.5
    [ -f "$FHOME/Dest/saved/Other/b.txt" ] && [ -f "$FHOME/Other/b.txt" ]
    expect_true $? "Copy To Folder... into a folder made with Make New Folder copies it there" "$(fm_list) $(tail -3 "$WORK/$SUITE-files.log")"
    files_close

    # another window (another win95files): c.txt in Dest, dragged out to this folder's empty space
    files_start "$FHOME"
    query maximize home-$SUITE; sleep 0.8
    files_start "$FHOME/Dest"
    query unmaximize Dest; sleep 0.8
    away; shot two-windows
    # (Dest's window at the top left: saved, a.txt, c.txt at y 160, x 88 166 244)
    pointer click:244,160 wait:0.3
    drag 244 160 900 400; sleep 1.5
    away; shot dropped-across
    [ -f "$FHOME/c.txt" ] && [ ! -e "$FHOME/Dest/c.txt" ]
    expect_true $? "a file dragged from another window onto this one's empty space moves here" "$(fm_list) $(tail -3 "$WORK/$SUITE-files.log")"
    files_close
}

suite_find() {
    say "find: Start > Find > Files or Folders... (win95files --find)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    local home=$WORK/home-$SUITE
    rm -rf "$home"; mkdir -p "$home/Documents" "$home/Pictures" "$home/old" "$home/.secret"
    printf 'This year'"'"'s Budget, in short\n' >"$home/Documents/report-2024.txt"
    printf 'nothing to see\n' >"$home/Documents/notes.txt"
    printf '\x89PNG\r\n\x1a\n\0\0budget' >"$home/Pictures/report.png"
    printf 'budget\n' >"$home/old/report-old.txt"; touch -d '30 days ago' "$home/old/report-old.txt"
    printf 'budget\n' >"$home/.secret/report-secret.txt"
    FIND_SEARCHES=0
    W95_FIND_DEBUG=1 start_shell || return

    # the Start menu: Find (f), Files or Folders... (f)
    pointer key:ctrl+Escape wait:0.6 key:f wait:0.5 key:f
    for _ in $(seq 30); do [ "$(windows_of win95find)" -ge 1 ] && break; sleep 0.25; done
    [ "$(windows_of win95find)" -ge 1 ]; expect_true $? "Start > Find > Files or Folders... opens Find" "$(query list | tr '\n' ' ')"
    sleep 1; away; shot opened
    expect_pixel "(Find: its Named box, ready)" opened 300 137 ffffff

    # by name: anywhere in the name, any case, not hidden ones
    pointer type:report key:Return
    find_said 3 && [ "$(find_paths | grep -c 'report-2024.txt\|report.png\|report-old.txt')" = 3 ]
    expect_true $? "Named: report finds the 3 with it in their names (in subfolders, not hidden ones)" "$(find_last): $(find_paths | tr '\n' ' ')"
    away; shot named
    local dark; dark=$(magick "$WORK/$SUITE-named.png" -crop 300x48+60+277 +repage -threshold 30% -negate -format "%[fx:int(mean*w*h)]" info: 2>/dev/null)
    [ "$(pixel opened 300 400)" = 008080 ] && [ "${dark:-0}" -gt 150 ] && [ "$(pixel named 300 483)" = c0c0c0 ]
    expect_true $? "and the list opens below with them, and a status bar" "dark text pixels in the rows: $dark; status bar $(pixel named 300 483)"

    # Advanced: Containing text (any case), only text files
    pointer click:269,91 wait:0.4 click:300,137 type:budget key:Return
    find_said 2 && find_paths | grep -q 'Documents/report-2024.txt' && find_paths | grep -q 'old/report-old.txt'
    expect_true $? "Containing text: budget finds the text files with it (not the picture)" "$(find_last): $(find_paths | tr '\n' ' ')"
    # and hidden ones, when asked
    pointer click:176,169 wait:0.3 click:300,137 key:Return
    find_said 3 && find_paths | grep -q '.secret/report-secret.txt'
    expect_true $? "Include hidden files finds the hidden one too" "$(find_last): $(find_paths | tr '\n' ' ')"

    # Date Modified: the previous 7 days leaves out the old one
    pointer click:195,91 wait:0.4 click:77,165 wait:0.3 click:627,112
    find_said 2 && ! find_paths | grep -q 'report-old'
    expect_true $? "Date Modified: the previous 7 days leaves out a file from 30 days ago" "$(find_last): $(find_paths | tr '\n' ' ')"
    away; shot dated

    # a result: double-click opens it (a text file: Notepad)
    pointer click:120,285 click:120,285 wait:0.3
    for _ in $(seq 30); do [ "$(windows_of win95notepad)" -ge 1 ] && break; sleep 0.25; done
    [ "$(windows_of win95notepad)" -ge 1 ]; expect_true $? "double-clicking a result opens it (a text file: in Notepad)" "$(query list | tr '\n' ' ')"
    query list | sed -n 's/^\([^|]*\)|win95notepad|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.6
    query activate "$(query list | sed -n 's/^\([^|]*\)|win95find|.*/\1/p' | head -1)"; sleep 0.4
    # right-click: Open Containing Folder
    pointer click:120,285,right wait:0.5 key:Down key:Down key:Return
    for _ in $(seq 30); do [ "$(windows_of win95files)" -ge 1 ] && break; sleep 0.25; done
    [ "$(windows_of win95files)" -ge 1 ]; expect_true $? "right-click > Open Containing Folder shows its folder" "$(query list | tr '\n' ' ')"
    sleep 1; away; shot folder
}

# --- Repositories (win95repos): GitHub through a stand-in gh -------------------------
# tests/fakes-gh/gh keeps made-up repositories in $FAKE_GH, never GitHub's;
# their "GitHub" copies are bare repositories there, which git reaches as
# https://github.com/... through url.insteadOf in a git config of the test's own.
repos_setup() {
    FAKE_GH=$WORK/gh; RHOME=$WORK/home-$SUITE
    rm -rf "$FAKE_GH" "$RHOME"; mkdir -p "$FAKE_GH/remotes" "$RHOME"
    export GIT_CONFIG_GLOBAL=$WORK/gitconfig GIT_CONFIG_NOSYSTEM=1
    printf '[user]\n\tname = Tester\n\temail = tester@example.com\n[init]\n\tdefaultBranch = main\n[url "file://%s/remotes/"]\n\tinsteadOf = https://github.com/\n' "$FAKE_GH" >"$GIT_CONFIG_GLOBAL"
    cat >"$FAKE_GH/state.json" <<JSON
{"user": "tester", "orgs": ["acme"], "repos": [], "issues": {
  "tester/alpha": [{"number": 7, "title": "Crash on start", "author": {"login": "sam"}, "updatedAt": "2026-11-15T10:00:00Z", "labels": [{"name": "bug"}], "url": "https://github.com/tester/alpha/issues/7", "comments": [], "state": "open"},
                   {"number": 9, "title": "Add dark mode", "author": {"login": "lee"}, "updatedAt": "2026-11-14T10:00:00Z", "labels": [], "url": "https://github.com/tester/alpha/issues/9", "comments": [], "state": "open"}]},
 "pulls": {"tester/alpha": [{"number": 8, "title": "Fix the crash", "author": {"login": "sam"}, "updatedAt": "2026-11-15T11:00:00Z", "headRefName": "fix-crash", "isDraft": false, "url": "https://github.com/tester/alpha/pull/8", "state": "open"}]}}
JSON
    python3 - "$FAKE_GH" <<'PY'
import json, os, subprocess, sys
home = sys.argv[1]
sys.argv = ["gh"]
state = json.load(open(home + "/state.json"))
def repo(owner, name, private, desc, lang):
    slug = owner + "/" + name
    state["repos"].append({"name": name, "nameWithOwner": slug, "owner": {"login": owner}, "description": desc,
        "visibility": "PRIVATE" if private else "PUBLIC", "isFork": False, "isArchived": False,
        "pushedAt": "2026-11-12T09:30:00Z", "url": "https://github.com/" + slug, "defaultBranchRef": {"name": "main"},
        "stargazerCount": 3, "forkCount": 1, "primaryLanguage": {"name": lang} if lang else None, "parent": None})
    subprocess.run(["git", "init", "-q", "--bare", "-b", "main", home + "/remotes/" + slug + ".git"], check=True)
repo("tester", "alpha", False, "The alpha project", "C++")
repo("tester", "beta", True, "Private notes", "")
repo("acme", "gamma", False, "Acme's shared tools", "Python")
json.dump(state, open(home + "/state.json", "w"), indent=1)
PY
    local w=$WORK/seed
    rm -rf "$w"; git init -q "$w" && printf 'hello\n' >"$w/hello.txt" && git -C "$w" add . && git -C "$w" commit -qm "First commit" \
        && printf 'hello\nworld\n' >"$w/hello.txt" && git -C "$w" commit -qam "Say world" \
        && git -C "$w" push -q https://github.com/tester/alpha.git HEAD:main
    git -C "$w" push -q https://github.com/tester/beta.git HEAD:main
    git -C "$w" push -q https://github.com/acme/gamma.git HEAD:main
    # a clone of alpha with two changes; a repository only here
    mkdir -p "$RHOME/src"
    git clone -q https://github.com/tester/alpha.git "$RHOME/src/alpha"
    printf 'hello\nworld\nagain\n' >"$RHOME/src/alpha/hello.txt"; printf 'new file\n' >"$RHOME/src/alpha/notes.md"
    git init -q "$RHOME/scratch" && printf 'x\n' >"$RHOME/scratch/x.txt" && git -C "$RHOME/scratch" add . && git -C "$RHOME/scratch" commit -qm "Scratch"
}
start_repos() {
    HOME=$RHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        PATH=$REPO/tests/fakes-gh:$PATH FAKE_GH=$FAKE_GH W95_REPOS_DEBUG=1 "$BUILD/win95repos" >"$WORK/$SUITE-repos.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95repos)" -ge 1 ] && break; sleep 0.25; done
    for _ in $(seq 40); do grep -q "repos: list .*tester/alpha" "$WORK/$SUITE-repos.log" && grep -q "repos: list .*scratch" "$WORK/$SUITE-repos.log" && break; sleep 0.25; done
}
rsaid() { grep -q "repos: $1" "$WORK/$SUITE-repos.log"; }
rwait() { local i; for i in $(seq 40); do rsaid "$1" && return 0; sleep 0.25; done; return 1; } # TEXT (a regex)
rlast() { grep "repos: $1" "$WORK/$SUITE-repos.log" | tail -1; }
ghlog() { grep -q "$1" "$FAKE_GH/log"; }

suite_repos() {
    say "repos: Repositories (win95repos) with a stand-in gh: list, changes, commit, push, clone, new, manage"
    [ -x "$BUILD/win95repos" ] || { bad "win95repos" "not built"; return; }
    fresh
    start_shell || return
    repos_setup
    start_repos
    [ "$(windows_of win95repos)" -ge 1 ]; expect_true $? "Repositories opens" "$(tail -3 "$WORK/$SUITE-repos.log")"
    rwait "list tester/alpha\*,tester/beta,acme/gamma,scratch\*"
    expect_true $? "it lists yours, your organisations' and the ones only on this computer, with the clones marked" "$(rlast list)"
    away; shot list

    # alpha: its clone's changes
    pointer click:150,184 wait:0.8
    rwait "status tester/alpha main upstream=origin/main ahead=0 behind=0 files=modified:hello.txt,new:notes.md"
    expect_true $? "choosing a clone reads its branch and changed files" "$(rlast status)"
    pointer click:427,155 wait:0.5 click:420,215 wait:0.8; away; shot changes
    local green; green=$(magick "$WORK/$SUITE-changes.png" -crop 360x120+598+185 +repage -fx "g - r > 0.25 && g - b > 0.25 ? 1 : 0" -format "%[fx:int(mean*w*h)]" info: 2>/dev/null)
    [ "${green:-0}" -gt 20 ]; expect_true $? "Changes: a file's diff, added lines green" "green pixels: $green"

    # commit only hello.txt (notes.md's box off), then push
    pointer click:352,236 wait:0.3 click:465,572 type:more\ hello key:Return wait:1.2
    [ "$(git -C "$RHOME/src/alpha" log -1 --format=%s)" = "more hello" ] && git -C "$RHOME/src/alpha" status --porcelain | grep -q "^?? notes.md"
    expect_true $? "Commit commits the files ticked (not the one left out)" "$(git -C "$RHOME/src/alpha" log -1 --format=%s) / $(git -C "$RHOME/src/alpha" status --porcelain | tr '\n' ' ')"
    rwait "status tester/alpha main upstream=origin/main ahead=1 "
    expect_true $? "and it has one to push" "$(rlast status)"
    pointer click:304,87 wait:1.5
    [ "$(git --git-dir="$FAKE_GH/remotes/tester/alpha.git" log -1 --format=%s main)" = "more hello" ]
    expect_true $? "Push sends it to GitHub" "GitHub's newest: $(git --git-dir="$FAKE_GH/remotes/tester/alpha.git" log -1 --format=%s main)"

    # pull: a commit made elsewhere comes down
    local w=$WORK/other; rm -rf "$w"; git clone -q https://github.com/tester/alpha.git "$w"
    printf 'from elsewhere\n' >"$w/other.txt"; git -C "$w" add . && git -C "$w" commit -qm "Elsewhere" && git -C "$w" push -q
    pointer click:231,87 wait:1.2
    rwait "status tester/alpha main upstream=origin/main ahead=0 behind=1"; expect_true $? "Fetch sees one to pull" "$(rlast status)"
    pointer click:268,87 wait:1.2
    [ -f "$RHOME/src/alpha/other.txt" ]; expect_true $? "Pull brings it down" "$(git -C "$RHOME/src/alpha" log -1 --format=%s)"
    pointer click:490,155 wait:1; away; shot history
    rsaid "say Pulled tester/alpha"; expect_true $? "(and says so)" "$(rlast say)"

    # issues and pull requests (through gh)
    pointer click:539,155 wait:1.5
    rwait "issues tester/alpha 2" && rwait "pulls tester/alpha 1"; expect_true $? "Issues and Pull Requests list them" "$(rlast issues) $(rlast pulls)"
    away; shot issues

    # clone beta into the clone folder (home)
    pointer click:150,204 wait:0.6 click:132,87 wait:0.6 key:Return
    rwait "list tester/alpha\*,tester/beta\*"; expect_true $? "Clone clones it, and it's marked as on this computer" "$(rlast list)"
    [ "$(git -C "$RHOME/beta" config --get remote.origin.url)" = https://github.com/tester/beta.git ] && [ -f "$RHOME/beta/hello.txt" ]
    expect_true $? "(into the clone folder: the home folder unless set)" "$(ls "$RHOME")"

    # a new repository (private, with a README, cloned)
    pointer click:180,87 wait:0.6 type:delta key:Return
    for _ in $(seq 40); do [ -d "$RHOME/delta/.git" ] && break; sleep 0.25; done
    ghlog $'repo\tcreate\tdelta\t--private\t--add-readme' && [ -f "$RHOME/delta/README.md" ]
    expect_true $? "New: creates it on GitHub (private, with a README) and clones it" "$(grep create "$FAKE_GH/log") / $(ls "$RHOME")"
    rwait "list .*tester/delta\*"; expect_true $? "(and lists it)" "$(rlast list)"

    # publish the repository that's only here
    pointer click:150,304,right wait:0.6 key:b wait:0.5 key:Return
    for _ in $(seq 30); do ghlog $'repo\tcreate\tscratch' && break; sleep 0.25; done
    [ "$(git --git-dir="$FAKE_GH/remotes/tester/scratch.git" log -1 --format=%s main 2>/dev/null)" = Scratch ]
    expect_true $? "Publish to GitHub: makes the repository and pushes this one to it" "$(grep scratch "$FAKE_GH/log")"

    # managing one: rename, visibility, archive, delete (gamma, acme's; the
    # list is now alpha, beta, delta, scratch, then acme's)
    rwait "list tester/alpha\*,tester/beta\*,tester/delta\*,tester/scratch\*,acme/gamma"
    pointer click:150,284 wait:0.6
    rwait "chose acme/gamma"
    pointer click:150,284,right wait:0.5 key:r wait:0.5 key:ctrl+a type:gamma2 key:Return wait:1.2
    ghlog $'repo\trename\tgamma2\t-R\tacme/gamma\t--yes'; expect_true $? "Rename renames it on GitHub" "$(tail -3 "$FAKE_GH/log")"
    rwait "list .*acme/gamma2"; expect_true $? "(and the list follows)" "$(rlast list)"
    touch "$FAKE_GH/old-gh"   # (Debian 13's gh 2.46: no --accept-visibility-change-consequences)
    pointer click:150,284,right wait:0.5 key:i wait:0.5 key:Return wait:1.2
    rm -f "$FAKE_GH/old-gh"
    grep -q '"nameWithOwner": "acme/gamma2"' "$FAKE_GH/state.json" && python3 -c "import json,sys; r=[r for r in json.load(open('$FAKE_GH/state.json'))['repos'] if r['nameWithOwner']=='acme/gamma2'][0]; sys.exit(r['visibility']!='PRIVATE')"
    expect_true $? "Make Private asks, then makes it private (with an older gh too)" "$(tail -2 "$FAKE_GH/log")"
    pointer click:150,284,right wait:0.5 key:a wait:0.5 key:Return wait:1.2
    ghlog $'repo\tarchive\tacme/gamma2\t--yes'; expect_true $? "Archive asks, then archives it" "$(tail -2 "$FAKE_GH/log")"
    # delete: without the right, it says how to get it
    touch "$FAKE_GH/no-delete-scope"
    pointer click:150,284,right wait:0.5 key:d wait:0.5 type:acme key:slash type:gamma2 key:Return wait:1.2; away; shot no-scope
    ghlog $'repo\tdelete\tacme/gamma2' && grep -q '"acme/gamma2"' "$FAKE_GH/state.json" && ! rsaid "say Deleted"
    expect_true $? "without the right to delete, it isn't deleted (and it says how to allow it)" "$(tail -1 "$FAKE_GH/log")"
    pointer key:Tab key:Return wait:0.4   # (No: no terminal for gh auth refresh)
    rm -f "$FAKE_GH/no-delete-scope"
    local before; before=$(grep -c $'repo\tdelete' "$FAKE_GH/log")
    pointer click:150,284,right wait:0.5 key:d wait:0.5 type:acme key:slash type:gamma key:Return wait:0.6
    [ "$(grep -c $'repo\tdelete' "$FAKE_GH/log")" = "$before" ]; expect_true $? "Delete needs its full name typed (a wrong one does nothing)" "$(tail -2 "$FAKE_GH/log")"
    pointer type:2 key:Return wait:1.2
    rwait "say Deleted acme/gamma2"; expect_true $? "typed right, it's deleted" "$(rlast say)"
    ! grep -q '"acme/gamma2"' "$FAKE_GH/state.json"; expect_true $? "(gone from GitHub)" "still there"
    away; shot end
}

# --- the taskbar's network icon: the connection, its addresses, WireGuard ----------
# A made-up connection (tests/fakes/nmcli with FAKE_NETWORK), not this
# computer's: Wi-Fi "TestNet", its addresses, and a WireGuard tunnel.
net_write() { # FILE CONTENT: one of the stand-in's answers
    printf '%s\n' "$2" >"$FAKE_NETWORK/$1.tmp"; mv "$FAKE_NETWORK/$1.tmp" "$FAKE_NETWORK/$1"
}
net_tunnel() { # up|down
    if [ "$1" = up ]; then
        net_write device $'wifi:connected:TestNet:wlan0\nwireguard:connected (externally):wg0:wg0\nloopback:connected (externally):lo:lo'
    else
        net_write device $'wifi:connected:TestNet:wlan0\nloopback:connected (externally):lo:lo'
    fi
}
suite_network() {
    say "network: the taskbar's network icon and its pop-up (addresses, WireGuard)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    FAKE_NETWORK=$WORK/network; mkdir -p "$FAKE_NETWORK"
    net_write general 'connected:full:enabled'
    net_tunnel down
    net_write wifi $'*:72\n :40'
    net_write show-wlan0 $'GENERAL.DEVICE:wlan0\nGENERAL.HWADDR:02\\:00\\:00\\:AA\\:BB\\:CC\nIP4.ADDRESS[1]:192.168.77.20/24\nIP4.GATEWAY:192.168.77.1\nIP4.DNS[1]:192.168.77.1\nIP6.ADDRESS[1]:2001\\:db8\\:\\:20/64\nIP6.ADDRESS[2]:fe80\\:\\:1/64\nIP6.GATEWAY:'
    net_write show-wg0 $'GENERAL.DEVICE:wg0\nGENERAL.HWADDR:\nIP4.ADDRESS[1]:10.200.200.11/32\nIP4.GATEWAY:\nIP6.GATEWAY:'
    start_shell || return
    away; sleep 1; shot net
    # (the icon is drawn a little scaled: colours are found approximately)
    # x of the leftmost green (the Wi-Fi bars) in the tray
    local ix; ix=$(magick "$WORK/$SUITE-net.png" -crop 160x30+1110+768 +repage txt:- 2>/dev/null | awk -F'[,: ()]+' \
        'NR > 1 { r = $3; g = $4; b = $5; if (g > 80 && r < 40 && b < 40 && (min == "" || $1 < min)) min = $1 } END { print min }')
    [ -n "$ix" ]; expect_true $? "the network icon shows Wi-Fi bars" "no green bars in the tray"
    ix=$((1110 + ${ix:-0}))
    gold() { # SHOT: gold pixels in the icon's bottom left (the padlock)
        magick "$WORK/$SUITE-$1.png" -crop 10x10+$((ix - 4))+$((783))  +repage txt:- 2>/dev/null | awk -F'[,: ()]+' \
            'NR > 1 { r = $3; g = $4; b = $5; if (r > 180 && g > 140 && b < 60) n++ } END { print n + 0 }'
    }
    [ "$(gold net)" -eq 0 ]; expect_true $? "(no padlock: no tunnel is up)" "$(gold net) gold pixels"

    # the tunnel comes up: the padlock
    net_tunnel up; sleep 1.5; away; shot net-vpn
    [ "$(gold net-vpn)" -ge 6 ]; expect_true $? "a WireGuard tunnel up: a padlock on the icon" "$(gold net-vpn) gold pixels"

    # the pop-up: the connection, its addresses and the tunnel
    pointer click:$((ix + 4)),783 wait:0.8; away; shot net-popup
    magick "$WORK/$SUITE-net-popup.png" -crop 330x290+950+470 +repage "$WORK/$SUITE-popup-crop.png"
    local words; words=$(command -v tesseract >/dev/null && tesseract "$WORK/$SUITE-popup-crop.png" - 2>/dev/null | tr '\n' ' ')
    [ "$(pixel net-popup 1200 700)" = c0c0c0 ] && ! grep -q "No notifications" <<<"$words"
    expect_true $? "clicking it opens its pop-up" "$(pixel net-popup 1200 700); $words"
    if [ -n "$words" ]; then
        grep -q "TestNet" <<<"$words" && grep -q "192.168.77.20" <<<"$words" && grep -q "192.168.77.1" <<<"$words" \
            && grep -q "10.200.200.11" <<<"$words" && grep -qi "wg0" <<<"$words" && ! grep -qi "fe80" <<<"$words"
        expect_true $? "it shows the network, the IP address, gateway, and the tunnel with its address (not link-local IPv6)" "$words"
    fi
    pointer key:Escape wait:0.4
    net_tunnel down; sleep 1.5; away; shot net-down
    [ "$(gold net-down)" -eq 0 ]; expect_true $? "the tunnel down: the padlock goes" "$(gold net-down) gold pixels"
    FAKE_NETWORK=
}

# --- two displays, and Control Panel > Display's settings ------------------------
# HEADLESS-1 (1280x800) and, to its right, HEADLESS-2 (1024x768); a
# screenshot is of both, side by side.
displays_write() { # INI-TEXT: displays.ini, written as QSettings does
    printf '%s\n' "$1" >"$CONFIG/wayland95/displays.ini.tmp"
    mv "$CONFIG/wayland95/displays.ini.tmp" "$CONFIG/wayland95/displays.ini"
    sleep 1.5
}
dstate() { # DISPLAY KEY: from what the compositor says the displays are
    awk -v g="[$1]" -v k="$2" -F= '$0 == g { on = 1; next } /^\[/ { on = 0 } on && $1 == k { gsub(/"/, "", $2); print $2 }' \
        "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/wayland95-displays-$SOCKET.ini" 2>/dev/null
}
suite_monitors() {
    say "monitors: two displays, the main display, and their settings (displays.ini)"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    stop_all
    COMP_EXTRA=(--headless 1024x768)
    start_compositor
    COMP_EXTRA=()
    printf '[ScreenSaver]\nName=none\n' >"$CONFIG/wayland95/settings.ini"
    MINUTE_MS=6000 start_shell || return
    export W95INPUT_EXTENT=2304x800 # (the pointer's positions are in both displays' area)
    [ "$(dstate HEADLESS-1 Width)" = 1280 ] && [ "$(dstate HEADLESS-2 Width)" = 1024 ] && [ "$(dstate HEADLESS-2 X)" = 1280 ] \
        && [ "$(dstate HEADLESS-1 Primary)" = true ]
    expect_true $? "two displays: the second to the right of the first, the first the main one" \
        "1: $(dstate HEADLESS-1 Width) wide, main $(dstate HEADLESS-1 Primary); 2: $(dstate HEADLESS-2 Width) wide at $(dstate HEADLESS-2 X)"
    pointer move:600,400; shot two
    [ "$(pixel two 640 790)" = c0c0c0 ] && [ "$(pixel two 1780 400)" = 008080 ] && [ "$(pixel two 1780 760)" = 008080 ]
    expect_true $? "the taskbar is on the main display; the other has the backdrop, to its bottom edge" \
        "main's bottom $(pixel two 640 790), other $(pixel two 1780 400), its bottom $(pixel two 1780 760)"

    # Control Panel > Display > Settings: the second made the main display,
    # Apply; not answering "Keep these settings?" puts the old ones back
    pointer move:600,400 wait:0.2
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland "$BUILD/win95control" --applet display --tab 3 \
        >"$WORK/$SUITE-control.log" 2>&1 &
    local control=$!; PIDS+=($control)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # (the second display in the picture, "Main display", Apply)
    pointer click:312,147 wait:0.4 click:243,267 wait:0.4 click:403,466 wait:1.2; shot keep
    [ "$(dstate HEADLESS-2 Primary)" = true ] && grep -q "Primary=true" "$CONFIG/wayland95/displays.ini"
    expect_true $? "Control Panel > Display: the second made the main display, Apply: it is" \
        "state $(dstate HEADLESS-2 Primary); $(tr '\n' ' ' <"$CONFIG/wayland95/displays.ini" 2>&1 | cut -c1-120)"
    sleep 17
    [ "$(dstate HEADLESS-1 Primary)" = true ] && grep -q "not kept" "$WORK/$SUITE-control.log"
    expect_true $? "\"Keep these settings?\" not answered in 15 seconds: the settings before are back" \
        "the first is main: $(dstate HEADLESS-1 Primary); $(grep -i "display settings" "$WORK/$SUITE-control.log" | tail -1)"
    pointer click:243,267 wait:0.4 click:403,466 wait:1.2 click:205,310 wait:0.5
    sleep 17
    [ "$(dstate HEADLESS-2 Primary)" = true ] && grep -q "Display settings: kept" "$WORK/$SUITE-control.log"
    expect_true $? "applied again and answered Yes: they stay" \
        "state $(dstate HEADLESS-2 Primary); $(grep -i "display settings" "$WORK/$SUITE-control.log" | tail -1)"
    kill "$control" 2>/dev/null
    displays_write ''
    [ "$(dstate HEADLESS-1 Primary)" = true ]; expect_true $? "(the settings cleared: the first is the main one again)" "$(dstate HEADLESS-1 Primary)"

    # windows: where the pointer is; maximized, on their own display
    pointer move:1800,300 wait:0.3
    start_probe M qt cc0000 || return
    locate_probe M 1500 200; expect_true $? "a new window opens on the display the pointer is on" "not at 1500,200"
    query maximize M; sleep 0.8; pointer move:1800,300; shot max2
    [ "$(pixel max2 1300 760)" = cc0000 ] && [ "$(pixel max2 2290 400)" = cc0000 ] && [ "$(pixel max2 1270 400)" != cc0000 ]
    expect_true $? "maximized there, it fills that display (all of it: no taskbar) and no more" \
        "bottom left $(pixel max2 1300 760), right $(pixel max2 2290 400), on the other $(pixel max2 1270 400)"
    query unmaximize M; sleep 0.6
    pointer move:600,300 wait:0.3
    # (GTK: another program. A second Qt one would open where the first
    # was, on the other display: windows remember their places)
    start_probe N gtk 0000cc || return
    query maximize N; sleep 0.8; pointer move:600,300; shot max1
    [ "$(pixel max1 640 750)" = 0000cc ] && [ "$(pixel max1 640 790)" = c0c0c0 ] && [ "$(pixel max1 1290 400)" != 0000cc ]
    expect_true $? "one maximized on the main display stops above the taskbar, and at the display's edge" \
        "$(pixel max1 640 750), taskbar $(pixel max1 640 790), on the other $(pixel max1 1290 400)"
    query unmaximize N; sleep 0.6

    # the screen saver covers both (its wait: a "minute" of 6 seconds)
    settings_write $'[ScreenSaver]\nName=blank\nWait=1\nPassword=false'
    pointer move:600,300; sleep 7.5; shot saver
    [ "$(pixel saver 640 400)" = 000000 ] && [ "$(pixel saver 640 790)" = 000000 ] && [ "$(pixel saver 1780 400)" = 000000 ]
    expect_true $? "the screen saver covers both displays" "$(pixel saver 640 400), $(pixel saver 1780 400)"
    pointer move:1700,500 wait:0.2 move:1800,600 wait:0.5; shot saver-end
    [ "$(pixel saver-end 1780 700)" != 000000 ] && [ "$(pixel saver-end 640 790)" = c0c0c0 ]
    expect_true $? "moving the mouse on the other display ends it" "$(pixel saver-end 1780 700), $(pixel saver-end 640 790)"
    printf '[ScreenSaver]\nName=none\n' >"$CONFIG/wayland95/settings.ini.tmp"; mv "$CONFIG/wayland95/settings.ini.tmp" "$CONFIG/wayland95/settings.ini"; sleep 0.5

    # Control Panel > Display: the main display
    displays_write $'[HEADLESS-2]\nPrimary=true'
    sleep 1; pointer move:600,300; shot main2
    [ "$(dstate HEADLESS-2 Primary)" = true ] && [ "$(pixel main2 1780 760)" = c0c0c0 ] && [ "$(pixel main2 640 790)" != c0c0c0 ]
    expect_true $? "the other display made the main one: the taskbar moves there" \
        "state $(dstate HEADLESS-2 Primary); its bottom $(pixel main2 1780 760), the first's $(pixel main2 640 790)"
    query maximize M; sleep 0.8; pointer move:600,300; shot main2-max
    [ "$(pixel main2-max 1780 700)" = cc0000 ] && [ "$(pixel main2-max 1780 760)" = c0c0c0 ]
    expect_true $? "(and a window maximized there now stops above it)" "$(pixel main2-max 1780 700), $(pixel main2-max 1780 760)"
    query unmaximize M; sleep 0.6

    # scale, resolution, place
    displays_write $'[HEADLESS-1]\nScale=2\nPrimary=true'
    [ "$(dstate HEADLESS-1 Scale)" = 2.00 ] && [ "$(dstate HEADLESS-1 LogicalWidth)" = 640 ] && [ "$(dstate HEADLESS-2 X)" = 640 ]
    expect_true $? "scale 200%: the display is half as many points wide, the next one follows it" \
        "scale $(dstate HEADLESS-1 Scale), $(dstate HEADLESS-1 LogicalWidth) wide, the other at $(dstate HEADLESS-2 X)"
    displays_write $'[HEADLESS-1]\nPrimary=true\n[HEADLESS-2]\nMode=800x600@60000\nX=0\nY=800'
    [ "$(dstate HEADLESS-2 Width)" = 800 ] && [ "$(dstate HEADLESS-2 Height)" = 600 ] && [ "$(dstate HEADLESS-2 Y)" = 800 ] && [ "$(dstate HEADLESS-1 Scale)" = 1.00 ]
    expect_true $? "a resolution and a place (under the first)" \
        "$(dstate HEADLESS-2 Width)x$(dstate HEADLESS-2 Height) at $(dstate HEADLESS-2 X),$(dstate HEADLESS-2 Y); the first's scale $(dstate HEADLESS-1 Scale)"
    displays_write $'[HEADLESS-2]\nTransform=90'
    [ "$(dstate HEADLESS-2 Transform)" = 90 ] && [ "$(dstate HEADLESS-2 LogicalWidth)" = 600 ] && [ "$(dstate HEADLESS-2 LogicalHeight)" = 800 ]
    expect_true $? "turned on its side: tall" "$(dstate HEADLESS-2 Transform) degrees, $(dstate HEADLESS-2 LogicalWidth)x$(dstate HEADLESS-2 LogicalHeight)"

    # a display turned off: its windows come to the one that's left
    displays_write $'[HEADLESS-2]\nMode=1024x768@60000'
    pointer move:1800,300 wait:0.3
    start_probe P qt cc6600 || return   # (opens on the second: the pointer is there)
    displays_write $'[HEADLESS-2]\nEnabled=false'
    export W95INPUT_EXTENT=1280x800
    sleep 1; pointer move:600,700; shot off
    [ "$(dstate HEADLESS-2 Enabled)" = false ] && [ "$(magick "$WORK/$SUITE-off.png" -format %w info:)" = 1280 ] \
        && [ "$(pixel off 640 790)" = c0c0c0 ]
    expect_true $? "a display turned off: the desktop is the other one alone" \
        "state $(dstate HEADLESS-2 Enabled), the picture $(magick "$WORK/$SUITE-off.png" -format %wx%h info:)"
    local where; where=$(magick "$WORK/$SUITE-off.png" -fuzz 2% -fill black +opaque "#cc6600" -fill white -opaque "#cc6600" -trim -format "%w %X" info: 2>/dev/null)
    [ "${where%% *}" -gt 50 ] 2>/dev/null
    expect_true $? "(the window that was on it is on the one that's left)" "its colour: ${where:-not found}"
    displays_write $'[HEADLESS-1]\nEnabled=false\n[HEADLESS-2]\nEnabled=false'
    grep -q "every display is turned off in the settings" "$CLOG" && [ "$(dstate HEADLESS-1 Enabled)" = true ]
    expect_true $? "both turned off in the settings: one stays on" "$(grep -c "every display" "$CLOG") times; $(dstate HEADLESS-1 Enabled)"
    displays_write ''
    export W95INPUT_EXTENT=2304x800
    sleep 1; pointer move:600,700; shot back
    [ "$(dstate HEADLESS-2 Enabled)" = true ] && [ "$(pixel back 1780 400)" = 008080 ] && [ "$(pixel back 640 790)" = c0c0c0 ]
    expect_true $? "the settings cleared: both on again, the backdrop on the second" "$(dstate HEADLESS-2 Enabled), $(pixel back 1780 400)"
    kill -0 "$COMP_PID" 2>/dev/null && kill -0 "$SHELL_PID" 2>/dev/null; expect_true $? "(the desktop and the taskbar carried on through it all)" "one of them stopped"
    unset W95INPUT_EXTENT
}

# --- the new desktop next to today's (the Qt compositor's) --------------------
# The same scenes on both, compared pixel by pixel: the Qt compositor runs
# as a window here (its 1280x800 at 43,55), the new desktop on its own. The
# clock is left out (the minute can turn in between). Side by side pictures
# and the differences are in $WORK/screen-report.
screen_scenes() { # PREFIX X Y BUS DISPLAY: the scenes, offset by X,Y; pictures as PREFIX-SCENE
    local pre=$1 X=$2 Y=$3 bus=$4 out=$WORK/screen-report
    mkdir -p "$out"
    grab() { shot "$pre-$1"; magick "$WORK/$SUITE-$pre-$1.png" -crop 1280x800+$X+$Y +repage \
        -fill black -draw "rectangle 1180,766 1279,799" "$out/$pre-$1.png"; }
    pointer move:$((X + 1000)),$((Y + 300)) wait:0.3; grab desktop
    pointer click:$((X + 35)),$((Y + 783)) wait:0.7 move:$((X + 1000)),$((Y + 300)) wait:0.3; grab start
    pointer key:Escape wait:0.4 click:$((X + 35)),$((Y + 783)) wait:0.7 key:r wait:0.8 move:$((X + 1000)),$((Y + 300)) wait:0.3; grab run
    pointer key:Escape wait:0.5 click:$((X + 35)),$((Y + 783)) wait:0.7 key:u key:u key:Return wait:1 move:$((X + 1000)),$((Y + 300)) wait:0.3; grab shutdown
    pointer key:Escape wait:0.6
    DBUS_SESSION_BUS_ADDRESS=$bus "$BUILD/win95notify" -t 30000 -a "Screen test" "A notification" "The same on both desktops." >/dev/null 2>&1
    sleep 1; grab notification
    DBUS_SESSION_BUS_ADDRESS=$bus gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications \
        --method org.freedesktop.Notifications.CloseNotification 1 >/dev/null 2>&1
    sleep 0.6
    pointer key:XF86AudioRaiseVolume; grab osd
    sleep 2
    # a window's frame (drawn by QML on the one, cairo on the other): the
    # window found by its colour, the frame around it compared
    local fifo=$WORK/$SUITE-$pre-probe.in
    rm -f "$fifo"; mkfifo "$fifo"; sleep 100000 >"$fifo" &
    PIDS+=($!)
    WAYLAND_DISPLAY=$5 QT_QPA_PLATFORM=wayland "$PROBE_QT" --title "Frame" --color cc0000 <"$fifo" >"$WORK/$SUITE-$pre-probe.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 50); do grep -q "EVT ready" "$WORK/$SUITE-$pre-probe.log" 2>/dev/null && break; sleep 0.1; done
    sleep 0.8
    pointer move:$((X + 1000)),$((Y + 600)) wait:0.3
    shot "$pre-window"
    local box; box=$(magick "$WORK/$SUITE-$pre-window.png" -crop 1280x800+$X+$Y +repage -fuzz 2% -fill black +opaque "#cc0000" \
        -fill white -opaque "#cc0000" -trim -format "%w %h %X %Y" info: 2>/dev/null)
    local w h x y; read -r w h x y <<<"$box"; x=${x#+}; y=${y#+}
    magick "$WORK/$SUITE-$pre-window.png" -crop 1280x800+$X+$Y +repage -crop $((w + 6))x$((h + 28))+$((x - 3))+$((y - 25)) +repage \
        "$out/$pre-window.png"
    echo "$w $h $x $y" >"$out/$pre-window.box"
}
screen_compare() { # SCENE: how much differs (percent of the picture, colours more than 10% apart)
    local out=$WORK/screen-report a b
    a=$out/classic-$1.png; b=$out/new-$1.png
    [ "$(magick "$a" -format %wx%h info:)" = "$(magick "$b" -format %wx%h info:)" ] || { echo 100; return; }
    magick compare -metric AE -fuzz 10% "$a" "$b" "$out/diff-$1.png" 2>&1 >/dev/null \
        | awk -v px="$(magick "$a" -format '%[fx:w*h]' info:)" '{printf "%.2f", $1 * 100 / px}'
    magick "$a" "$b" "$out/diff-$1.png" +append -resize 50% "$out/side-by-side-$1.png" 2>/dev/null
}
suite_screen() {
    say "screen: the new desktop against today's (scene by scene)"
    local OLD=$BUILD/win95compositor
    [ -x "$OLD" ] || { bad "win95compositor" "not built (cmake -DWAYLAND95_QT_COMPOSITOR=ON)"; return; }
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    # today's: the Qt compositor as a window, with the same stand-ins
    fresh 1400x900
    shell_prepare || return
    local classic_bus=$SHELL_BUS home=$WORK/home-$SUITE inner=w95inner-$$
    HOME=$home XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland QT_NO_XDG_DESKTOP_PORTAL=1 \
        XDG_DATA_HOME=$home/.local/share XDG_STATE_HOME=$home/.local/state XDG_CACHE_HOME=$home/.cache \
        PATH="$HERE/fakes:$PATH" W95_FAKE_LOG=$FAKE_LOG XDG_CONFIG_DIRS=$WORK/no-config-dirs \
        WAYLAND95_TEST_POWER_SUPPLY=$WORK/no-power-supply DBUS_SESSION_BUS_ADDRESS=$classic_bus \
        "$OLD" --wayland-socket-name "$inner" --no-xwayland >"$WORK/screen-classic.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 60); do query list | grep -q "^Wayland 95|" && break; sleep 0.25; done
    query list | grep -q "^Wayland 95|" || { bad "the Qt compositor starts" "$(tail -3 "$WORK/screen-classic.log")"; return; }
    sleep 3
    pointer click:700,400 wait:0.3   # (its window has the keyboard)
    screen_scenes classic 43 55 "$classic_bus" "$inner"
    # the new one
    fresh
    # (with a stand-in logind saying the computer can stand by and
    # hibernate, as the Qt one was told by the real one)
    WITH_LOGIND=1 start_shell || return
    screen_scenes new 0 0 "$SHELL_BUS" "$SOCKET"
    local scene pct
    for scene in desktop start run shutdown notification osd; do
        pct=$(screen_compare "$scene")
        awk -v p="$pct" 'BEGIN { exit !(p <= 0.5) }'
        expect_true $? "$scene: as on today's desktop (${pct}% differs)" "${pct}% differs: see $WORK/screen-report/side-by-side-$scene.png"
    done
    # The frame is drawn anew (cairo, not QML), as Win95's: a bevel all
    # round and the title bar inside it, where today's has its title bar
    # against the edge, a gap under it, and smaller button symbols. The
    # new look was chosen (2026-11-16); its pixels are checked by the
    # frames suite, so here only the same size and place.
    pct=$(screen_compare window)
    [ "$(cut -d' ' -f1,2 "$WORK/screen-report/classic-window.box")" = "$(cut -d' ' -f1,2 "$WORK/screen-report/new-window.box")" ] \
        && awk -v p="$pct" 'BEGIN { exit !(p <= 3.5) }'
    expect_true $? "a window's frame: the same size and place, drawn as Win95's (${pct}% differs: the title bar's bevel, gap and buttons)" \
        "${pct}% differs: see $WORK/screen-report/side-by-side-window.png"
}

# --- the Qt compositor's desktop, as a window in this one ---------------------------
# The taskbar, Start menu and tray QML is shared with win95shell; this checks
# a change to it didn't break the Qt compositor's desktop (still the session
# until the switch). Its 1280x800 output is a window here, drawing area at
# 43,55.
suite_classic() {
    say "classic: the Qt compositor's desktop (shared QML)"
    local OLD=$BUILD/win95compositor
    [ -x "$OLD" ] || { bad "win95compositor" "not built (cmake -DWAYLAND95_QT_COMPOSITOR=ON)"; return; }
    fresh 1400x900
    local home=$WORK/home-$SUITE inner=w95inner-$$
    mkdir -p "$home"
    HOME=$home XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland QT_NO_XDG_DESKTOP_PORTAL=1 \
        XDG_DATA_HOME=$home/.local/share XDG_STATE_HOME=$home/.local/state XDG_CACHE_HOME=$home/.cache \
        PATH="$HERE/fakes:$PATH" W95_FAKE_LOG=$WORK/classic-fakes.log XDG_CONFIG_DIRS=$WORK/no-config-dirs \
        dbus-run-session -- "$OLD" --wayland-socket-name "$inner" --no-xwayland >"$WORK/classic.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 60); do query list | grep -q "^Wayland 95|" && break; sleep 0.25; done
    query list | grep -q "^Wayland 95|"; expect_true $? "the Qt compositor starts (as a window)" "$(tail -3 "$WORK/classic.log")"
    sleep 2
    local X=43 Y=55 TB=$((55 + 800 - 17))
    WAYLAND_DISPLAY=$inner QT_QPA_PLATFORM=wayland "$PROBE_QT" --title Inner < <(sleep 60) >"$WORK/inner.log" 2>&1 &
    PIDS+=($!)
    sleep 2
    away; shot desktop
    expect_pixel "its desktop is drawn" desktop $((X + 640)) $((Y + 600)) 008080
    expect_pixel "and its taskbar" desktop $((X + 640)) $((TB + 7)) c0c0c0
    pointer click:$((X + 35)),$TB wait:0.7; away; shot start
    expect_pixel "its Start menu opens just above the taskbar" start $((X + 120)) $((Y + 600)) c0c0c0
    pointer key:Escape wait:0.4; away; shot start-closed
    expect_pixel "and closes" start-closed $((X + 120)) $((Y + 600)) 008080
    pointer move:600,400 wait:0.3 move:$((X + 1243)),$TB wait:1.3; shot tooltip
    local tips; tips=$(magick "$WORK/$SUITE-tooltip.png" -crop 300x80+$((X + 980))+$((Y + 680)) +repage -fill black +opaque "#ffffe1" -format "%[fx:mean*w*h]" info: 2>/dev/null)
    [ "${tips%.*}" -gt 100 ] 2>/dev/null; expect_true $? "the clock's tooltip shows above it" "${tips:-no} tooltip pixels there"
    pointer move:600,400 click:$((X + 152)),$TB,right wait:0.6; away; shot window-menu
    expect_pixel "a taskbar button's menu opens where it was clicked" window-menu $((X + 152 + 75)) $((Y + 700)) c0c0c0
    pointer key:Escape
}

# --- Markdown Editor (win95markdown): a WordPad-style page for .md files -----------------
# The window is the first one, so its inside starts at 43,55; its toolbar
# buttons are 23 wide from x 4 (toolbar y 39, format bar y 69).
start_markdown() { # [FILE]
    HOME=$MHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_MARKDOWN_DEBUG=1 W95_MARKDOWN_NO_OPEN=1 "$BUILD/win95markdown" "$@" >>"$WORK/$SUITE-markdown.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95markdown)" -ge 1 ] && break; sleep 0.25; done
    for _ in $(seq 40); do msaid "ready" && break; sleep 0.25; done
    sleep 0.5
}
msaid() { grep -q "markdown: $1" "$WORK/$SUITE-markdown.log"; }
mwait() { local i; for i in $(seq 40); do msaid "$1" && return 0; sleep 0.25; done; return 1; }
MX=43; MY=55
mbtn() { echo "$((MX + 4 + $1)),$((MY + $2))"; } # X-IN-BAR BAR-Y: a toolbar button's middle on screen
# the page and the Markdown view scroll: the wheel, the scroll bar, the keys
suite_markdownscroll() {
    say "markdownscroll: the Markdown Editor scrolls (wheel, scroll bar, keys)"
    [ -x "$BUILD/win95markdown" ] || { bad "win95markdown" "not built"; return; }
    fresh
    start_shell || return
    MHOME=$WORK/home-$SUITE
    rm -rf "$MHOME"; mkdir -p "$MHOME/Documents"
    { echo "# Long Document"; for i in $(seq 1 120); do printf '\nParagraph %d, some words to fill the line.\n' "$i"; done; } >"$MHOME/Documents/long.md"
    start_markdown "$MHOME/Documents/long.md"
    away; shot top
    local n
    n=$(grep -c "markdown: scrolled" "$WORK/$SUITE-markdown.log")
    pointer move:400,400 wheel:3 wait:0.5
    away; shot wheeled
    [ "$(grep -c "markdown: scrolled [1-9]" "$WORK/$SUITE-markdown.log")" -gt "$n" ]
    expect_true $? "the wheel scrolls the page" "$(grep "markdown: scrolled" "$WORK/$SUITE-markdown.log" | tail -3 | tr '\n' ' ')"

    # the scroll bar's down arrow (the bottom of the bar, right of the page)
    n=$(grep -c "markdown: scrolled" "$WORK/$SUITE-markdown.log")
    pointer click:793,580 wait:0.4
    [ "$(grep -c "markdown: scrolled" "$WORK/$SUITE-markdown.log")" -gt "$n" ]
    expect_true $? "the scroll bar's arrow scrolls the page" "$(grep "markdown: scrolled" "$WORK/$SUITE-markdown.log" | tail -3 | tr '\n' ' ')"

    # Page Down moves the cursor down a page, and the page follows it
    pointer click:400,300 wait:0.3
    n=$(grep -c "markdown: scrolled" "$WORK/$SUITE-markdown.log")
    pointer key:Next key:Next key:Next wait:0.4
    [ "$(grep -c "markdown: scrolled" "$WORK/$SUITE-markdown.log")" -gt "$n" ]
    expect_true $? "Page Down scrolls the page" "$(grep "markdown: scrolled" "$WORK/$SUITE-markdown.log" | tail -3 | tr '\n' ' ')"
    pointer key:Prior key:Prior key:Prior key:Prior key:Prior wait:0.4
    grep "markdown: scrolled" "$WORK/$SUITE-markdown.log" | tail -1 | grep -q "scrolled 0$"
    expect_true $? "and Page Up goes back to the top" "$(grep "markdown: scrolled" "$WORK/$SUITE-markdown.log" | tail -3 | tr '\n' ' ')"

    # the Markdown view (Ctrl+M): the wheel
    pointer key:ctrl+m wait:0.6 move:400,400 wheel:3 wait:0.5
    away; shot source-wheeled
    msaid "source scrolled [1-9]"
    expect_true $? "the wheel scrolls the Markdown view" "$(grep "markdown: source scrolled" "$WORK/$SUITE-markdown.log" | tail -3 | tr '\n' ' ')"
    pointer click:400,300 wait:0.3 key:ctrl+Home wait:0.3
    n=$(grep -c "markdown: source scrolled [1-9]" "$WORK/$SUITE-markdown.log")
    pointer key:Next key:Next wait:0.4
    [ "$(grep -c "markdown: source scrolled [1-9]" "$WORK/$SUITE-markdown.log")" -gt "$n" ]
    expect_true $? "Page Down scrolls the Markdown view" "$(grep "markdown: source scrolled" "$WORK/$SUITE-markdown.log" | tail -3 | tr '\n' ' ')"
}

suite_markdown() {
    say "markdown: the Markdown Editor (win95markdown): open, format, lists, links, tables, the Markdown view, save"
    [ -x "$BUILD/win95markdown" ] || { bad "win95markdown" "not built"; return; }
    fresh
    # (this computer's own programs aren't in the Start menu: another one
    # with M in Accessories would make M choose between them)
    mkdir -p "$WORK/data-$SUITE"; ln -sfn /usr/share/mime "$WORK/data-$SUITE/mime"
    XDG_DATA_DIRS=$WORK/data-$SUITE start_shell || return
    MHOME=$WORK/home-$SUITE
    rm -rf "$MHOME"; mkdir -p "$MHOME/Documents"
    magick -size 120x60 xc:'#3080ff' -fill '#ffd000' -draw 'circle 90,20 100,20' "$MHOME/Documents/sky.png"
    cat >"$MHOME/Documents/sample.md" <<'MD'
# Sample Document

Some **bold**, *italic*, ~~struck~~, <u>underlined</u> and `code` text, with a [link](https://example.com).

## Lists

- First item
- Second item
  - Nested item

1. One
2. Two

- [ ] Task to do
- [x] Task done

> A block quote.

```sh
echo "a code block"
```

| Name | Size |
| --- | ---: |
| sky.png | 1 KB |

---

![A sky](sky.png)
MD
    cp "$MHOME/Documents/sample.md" "$WORK/sample-original.md"
    start_markdown "$MHOME/Documents/sample.md"
    [ "$(windows_of win95markdown)" -ge 1 ]; expect_true $? "the Markdown Editor opens a file" "$(tail -3 "$WORK/$SUITE-markdown.log")"
    query list | grep -q "sample.md - Markdown Editor"; expect_true $? "its title is the file's name" "$(query list | tr '\n' ' ')"
    away; shot opened
    expect_pixel "the page is white" opened $((MX + 400)) $((MY + 500)) ffffff
    # the code block's gray bar, right of its text
    local cb; cb=$(grep -c "markdown: checkbox" "$WORK/$SUITE-markdown.log")
    [ "$cb" = 2 ]; expect_true $? "it shows the task list's two check boxes" "$cb check boxes"

    # Ctrl+click on a link opens it (here: logged)
    local lk; lk=$(grep "markdown: linkat 0 " "$WORK/$SUITE-markdown.log" | tail -1 | awk '{print $(NF-1)","$NF}')
    pointer keydown:Control_L click:$((MX + ${lk%,*})),$((MY + ${lk#*,})) keyup:Control_L wait:0.3
    mwait "link https://example.com"; expect_true $? "Ctrl+click on a link opens it" "$(tail -3 "$WORK/$SUITE-markdown.log")"
    pointer click:$((MX + ${lk%,*} + 2)),$((MY + ${lk#*,})) wait:0.3
    pointer move:$((MX + ${lk%,*} + 6)),$((MY + ${lk#*,})) wait:0.4; shot hover-link
    [ "$(grep -c "markdown: link https://example.com" "$WORK/$SUITE-markdown.log")" = 1 ]
    expect_true $? "(a plain click just puts the cursor there)" "$(grep -c "markdown: link " "$WORK/$SUITE-markdown.log") opened"

    # a check box ticks with a click, and Save keeps it
    local at; at=$(grep "markdown: checkbox 0 " "$WORK/$SUITE-markdown.log" | tail -1 | awk '{print $(NF-1)","$NF}')
    pointer click:$((MX + ${at%,*})),$((MY + ${at#*,})) wait:0.3
    mwait "check "; expect_true $? "clicking a check box ticks it" "$(tail -3 "$WORK/$SUITE-markdown.log")"
    query list | grep -q "\*sample.md\|sample.md - Markdown" ; true
    pointer key:ctrl+s wait:0.5
    mwait "saved .*sample.md"; expect_true $? "Ctrl+S saves it" "$(tail -3 "$WORK/$SUITE-markdown.log")"
    grep -qx -- "- \[x\] Task to do" "$MHOME/Documents/sample.md"; expect_true $? "the file has it ticked: - [x] Task to do" "$(grep Task "$MHOME/Documents/sample.md")"
    # and everything else as it was
    cp "$MHOME/Documents/sample.md" "$WORK/sample-saved.md"
    sed -i 's/- \[x\] Task to do/- [ ] Task to do/' "$WORK/sample-saved.md"
    diff -u "$WORK/sample-original.md" "$WORK/sample-saved.md" >"$WORK/$SUITE-sample.diff"
    expect_true $? "and the rest of the file the same (bold, italic, lists, quote, code, table, rule, picture)" "$(head -30 "$WORK/$SUITE-sample.diff")"

    # --- a new document, typed: a heading (Ctrl+1), bold (Ctrl+B), bullets (the format bar)
    pointer key:ctrl+n wait:0.5
    pointer "type:my title" key:ctrl+1 key:Return "type:some " key:ctrl+b type:bold key:ctrl+b "type: text" key:Return
    pointer click:"$(mbtn 275 69)" type:one key:Return type:two key:Return key:Return "type:the end" wait:0.3
    away; shot typed
    pointer key:ctrl+s wait:0.8 type:notes key:Return wait:0.5
    mwait "saved .*/notes.md"; expect_true $? "Save on a new document asks for a name (Save As) and saves it as .md" "$(tail -3 "$WORK/$SUITE-markdown.log")"
    printf '# my title\n\nsome **bold** text\n\n- one\n- two\n\nthe end\n' >"$WORK/notes-expected.md"
    diff -u "$WORK/notes-expected.md" "$MHOME/notes.md" >"$WORK/$SUITE-notes.diff"
    expect_true $? "what was typed is saved as Markdown: # heading, **bold**, - bullets (Enter twice ends the list)" "$(cat "$WORK/$SUITE-notes.diff")"
    query list | grep -q "notes.md - Markdown Editor"; expect_true $? "and the title follows the new name" "$(query list | tr '\n' ' ')"

    # --- View > Markdown (Ctrl+M): the Markdown itself, edited there and back on the page
    pointer key:ctrl+m wait:0.5
    mwait "view markdown"; expect_true $? "Ctrl+M shows the Markdown" "$(tail -2 "$WORK/$SUITE-markdown.log")"
    away; shot markdown-view
    pointer key:ctrl+End key:Return "type:added in markdown" key:ctrl+m wait:0.5
    mwait "view page"; expect_true $? "and Ctrl+M goes back to the page" "$(tail -2 "$WORK/$SUITE-markdown.log")"
    pointer key:ctrl+s wait:0.6
    [ "$(tail -1 "$MHOME/notes.md")" = "added in markdown" ]; expect_true $? "what was typed in the Markdown is on the page (and saved)" "$(tail -3 "$MHOME/notes.md")"

    # --- a link (Ctrl+K) over selected text
    pointer key:ctrl+End key:shift+Home key:ctrl+k wait:0.5 key:End type:example key:Return wait:0.4
    mwait "link set https://example"; expect_true $? "Ctrl+K puts a link on the selected text" "$(tail -2 "$WORK/$SUITE-markdown.log")"
    pointer key:ctrl+s wait:0.6
    [ "$(tail -1 "$MHOME/notes.md")" = "[added in markdown](https://example)" ]; expect_true $? "saved as [text](address)" "$(tail -2 "$MHOME/notes.md")"

    # --- Insert > Table (the format bar's button), Tab to the next cell
    pointer key:ctrl+End key:Return click:"$(mbtn 444 69)" wait:0.6
    away; shot table-dialog
    pointer key:Return wait:0.5
    mwait "table 3x3"; expect_true $? "the Table button asks for rows and columns and inserts it" "$(tail -2 "$WORK/$SUITE-markdown.log")"
    pointer type:name key:Tab type:size key:Tab type:x key:Tab type:alpha key:Tab type:1 wait:0.3
    away; shot table
    pointer key:ctrl+s wait:0.6
    grep -qx "| name | size | x |" "$MHOME/notes.md" && grep -qx "| alpha | 1 |  |" "$MHOME/notes.md" && grep -qx "| --- | --- | --- |" "$MHOME/notes.md"
    expect_true $? "Tab moves through the cells; it's saved as a Markdown table" "$(tail -6 "$MHOME/notes.md")"

    # --- Find (Ctrl+F)
    pointer key:ctrl+Home key:ctrl+f wait:0.4 type:two key:Return wait:0.3
    mwait "found "; expect_true $? "Find finds text on the page" "$(tail -2 "$WORK/$SUITE-markdown.log")"
    pointer key:Escape wait:0.3

    # --- Reading View: a click on a link opens it (here: logged)
    pointer click:$((MX + 86)),$((MY + 12)) wait:0.4 key:r wait:0.6
    mwait "view reading"; expect_true $? "View > Reading View" "$(tail -2 "$WORK/$SUITE-markdown.log")"
    local la; la=$(grep "markdown: linkat 0 " "$WORK/$SUITE-markdown.log" | tail -1 | awk '{print $(NF-1)","$NF}')
    pointer click:$((MX + ${la%,*})),$((MY + ${la#*,})) wait:0.4
    mwait "link https://example\$"; expect_true $? "in Reading View, clicking a link opens it" "$(tail -3 "$WORK/$SUITE-markdown.log")"
    query close "notes.md - Markdown Editor"; sleep 0.8

    # --- HTML in a file: the page can't keep it, so Save asks first
    printf '# Notes\n\n<details>\n<summary>More</summary>\n\nHidden text.\n\n</details>\n' >"$MHOME/html.md"
    cp "$MHOME/html.md" "$WORK/html-original.md"
    start_markdown "$MHOME/html.md"
    pointer key:ctrl+End "type: edited" key:ctrl+s wait:0.6
    mwait "html warning"; expect_true $? "saving a file with HTML in it from the page warns first" "$(tail -2 "$WORK/$SUITE-markdown.log")"
    away; shot html-warning
    pointer key:Escape wait:0.4
    cmp -s "$MHOME/html.md" "$WORK/html-original.md"; expect_true $? "and No leaves the file as it was" "$(cat "$MHOME/html.md")"
    # undone, the page is the file again: View > Markdown shows it as it is
    pointer key:ctrl+z wait:0.3 key:ctrl+m wait:0.4 key:ctrl+End "type:kept" key:ctrl+s wait:0.6
    grep -q "<details>" "$MHOME/html.md" && grep -q "kept" "$MHOME/html.md"
    expect_true $? "saved from View > Markdown, the HTML stays as typed" "$(cat "$MHOME/html.md")"
    cp "$MHOME/html.md" "$WORK/html-kept.md"
    pointer key:ctrl+m wait:0.4 key:ctrl+s wait:0.6
    cmp -s "$MHOME/html.md" "$WORK/html-kept.md" && [ "$(grep -c "markdown: html warning" "$WORK/$SUITE-markdown.log")" = 1 ]
    expect_true $? "unchanged on the page, Save writes the file back as it was (no warning)" "$(cat "$MHOME/html.md")"
    query close "html.md - Markdown Editor"; sleep 0.5
    for _ in $(seq 20); do [ "$(windows_of win95markdown)" -eq 0 ] && break; sleep 0.25; done

    # --- the Reader: a link to a heading on the page goes there (the Studio manual's "On this page")
    { printf '# Anchors\n\n[To the end](#the-end-of-it)\n\n'; for i in $(seq 80); do printf 'Line %s.\n\n' "$i"; done; printf '## The End, of It\n\nHere.\n'; } >"$MHOME/anchors.md"
    start_markdown --reader "$MHOME/anchors.md"
    local lz; lz=$(grep "markdown: linkat 0 " "$WORK/$SUITE-markdown.log" | tail -1 | awk '{print $(NF-1)","$NF}')
    pointer click:$((MX + ${lz%,*})),$((MY + ${lz#*,})) wait:0.6
    away; shot anchor
    mwait "anchor #the-end-of-it [1-9]"
    expect_true $? "in the Reader, a link to a heading (#the-end-of-it) scrolls to it" "$(grep 'markdown: anchor\|markdown: link' "$WORK/$SUITE-markdown.log" | tail -3)"
    query close "anchors.md - Markdown Reader"; sleep 0.5
    for _ in $(seq 20); do [ "$(windows_of win95markdown)" -eq 0 ] && break; sleep 0.25; done

    # --- the file manager opens .md files in it
    HOME=$MHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_MARKDOWN_DEBUG=1 W95_MARKDOWN_NO_OPEN=1 "$BUILD/win95files" "$MHOME/Documents" --select sample.md >>"$WORK/$SUITE-markdown.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95files)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    pointer key:Return
    for _ in $(seq 40); do [ "$(windows_of win95markdown)" -ge 1 ] && break; sleep 0.25; done
    [ "$(windows_of win95markdown)" -ge 1 ]; expect_true $? "the file manager opens a .md file in the Markdown Editor" "$(query list | tr '\n' ' ')"
    query list | sed -n 's/^\([^|]*\)|win95markdown|.*/\1/p' | while read -r t; do query close "$t"; done
    query list | sed -n 's/^\([^|]*\)|win95files|.*/\1/p' | while read -r t; do query close "$t"; done
    sleep 0.6

    # --- Start > Programs > Accessories > Markdown Editor
    pointer key:ctrl+Escape wait:0.6 key:p wait:0.5 key:a wait:0.5
    away; shot start-accessories
    pointer key:m
    for _ in $(seq 40); do [ "$(windows_of win95markdown)" -ge 1 ] && break; sleep 0.25; done
    [ "$(windows_of win95markdown)" -ge 1 ]; expect_true $? "Start > Programs > Accessories > Markdown Editor starts it" "$(query list | tr '\n' ' ')"
    query list | grep -q "Untitled - Markdown Editor"; expect_true $? "with an Untitled document" "$(query list | tr '\n' ' ')"
}

# --- Control Panel > Start Up: autostart programs and systemd services -----------------
# --- Control Panel > D-Bus: two buses of the test's own, with made-up
# services on them (tests/fakes/busthings.py), never this computer's.
# The applet says what's in its lists (W95_DBUS_DEBUG).
dbus_bus() { # NAME: starts a bus; sets BUS_ADDRESS and BUS_PID
    local d=$WORK/dbus-$1; mkdir -p "$d/services"
    cat >"$d/bus.conf" <<CONF
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <listen>unix:path=$d/socket</listen>
  <auth>EXTERNAL</auth>
  <servicedir>$d/services</servicedir>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/>
    <deny send_destination="org.wayland95.test.Locked"/>
  </policy>
</busconfig>
CONF
    # one that could be started: starting it leaves a file behind
    printf '[D-BUS Service]\nName=org.wayland95.test.Asleep\nExec=/bin/touch %s\n' "$d/started" >"$d/services/asleep.service"
    dbus-daemon --config-file="$d/bus.conf" --nofork --nopidfile >"$d/log" 2>&1 &
    BUS_PID=$!; PIDS+=($!)
    for _ in $(seq 50); do [ -S "$d/socket" ] && break; sleep 0.1; done
    BUS_ADDRESS=unix:path=$d/socket
}
bus_thing() { # ADDRESS KIND NAME...: sets THING_PID
    local bus=$1 kind=$2; shift 2
    DBUS_SESSION_BUS_ADDRESS=$bus python3 -I "$HERE/fakes/busthings.py" "$kind" "$WORK/dbus-calls" "$@" 2>>"$WORK/dbus-things.err" &
    THING_PID=$!; PIDS+=($!)
    for _ in $(seq 50); do grep -q "^$1: ready" "$WORK/dbus-calls" 2>/dev/null && break; sleep 0.1; done
}
# what's in a list now, and the details: the last time the applet said so
dlast() { awk -v s="$1" '$0 ~ s {t = ""; on = 1} on {t = t $0 "\n"} /^dbus: end/ {on = 0} END {printf "%s", t}' "$WORK/$SUITE-control.log"; }
dlist() { dlast '^dbus: [a-z]+ services '; }
dtree() { dlast '^dbus: tree of '; }
ddetails() { grep '^dbus: details' "$WORK/$SUITE-control.log" | tail -1; }
dwait() { local i; for i in $(seq 50); do "$1" | grep -qE -- "$2" && return 0; sleep 0.2; done; return 1; } # dlist|dtree|ddetails REGEX
dhas() { if dwait "$1" "$2"; then ok "$3"; else bad "$3" "$("$1" | tr '\n' '~' | cut -c1-900)"; fi; } # dlist|dtree|ddetails REGEX NAME
dhasnt() { local got; got=$("$1"); if echo "$got" | grep -qE -- "$2"; then bad "$3" "$(echo "$got" | tr '\n' '~' | cut -c1-900)"; else ok "$3"; fi; }
# rows are 18 high: a service's middle from 138 down, the tree's from 121 with its [+] 16 further right for each step in
drow() { "$1" | grep '^dbus:   ' | grep -nE -- "$2" | head -1 | cut -d: -f1; }
dservice() { local n; n=$(drow dlist "^dbus:   org.wayland95.test.$1\|"); pointer click:120,$((120 + 18 * ${n:-40})); }
dopen() { # REGEX: the [+] or [-] of the tree's row that has it
    local n d; n=$(drow dtree "$1"); d=$(dtree | grep '^dbus:   ' | sed -n "${n:-1}s/^dbus:   \([0-9]*\).*/\1/p")
    pointer click:$((412 + 16 * ${d:-0})),$((103 + 18 * ${n:-40}))
}
drowclick() { local n; n=$(drow dtree "$1"); pointer click:600,$((103 + 18 * ${n:-40})); }
suite_dbusview() {
    say "dbusview: Control Panel > D-Bus on two buses of its own with made-up services"
    [ -x "$BUILD/win95control" ] || { bad "win95control" "not built"; return; }
    fresh
    local session system session_pid shop
    dbus_bus session; session=$BUS_ADDRESS; session_pid=$BUS_PID
    dbus_bus system; system=$BUS_ADDRESS
    bus_thing "$session" shop org.wayland95.test.Shop org.wayland95.test.Alias; shop=$THING_PID
    bus_thing "$session" hidden org.wayland95.test.Hidden
    bus_thing "$session" hung org.wayland95.test.Hung
    bus_thing "$session" shop org.wayland95.test.Locked
    bus_thing "$system" shop org.wayland95.test.Machine
    XDG_CONFIG_HOME=$CONFIG DBUS_SESSION_BUS_ADDRESS=$session DBUS_SYSTEM_BUS_ADDRESS=$system W95_DBUS_DEBUG=1 \
        WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland "$BUILD/win95control" --applet dbus >"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    query list | grep -q "^D-Bus - Session Bus|win95control|"; expect_true $? "Control Panel > D-Bus opens on the session bus" "$(query list | tr '\n' ' ')"
    # --- the services
    dhas dlist "org.wayland95.test.Shop\|running\|busthings.py \(python3\)" "it lists a service, with the program it belongs to"
    dhas dlist "org.wayland95.test.Asleep\|stopped\|" "and one that isn't running but could be started, marked so"
    dhasnt dlist "\|:1\.|:1\.[0-9]*\|" "without the connections' unique names"
    dservice Shop
    dhas ddetails "org.wayland95.test.Shop~Connection: :1\.[0-9]+~Process: busthings.py \(python3\) \(PID $shop\)~User: $(id -un)~.*other names: org.wayland95.test.Alias" \
        "clicking one tells its connection, process, user and other names"
    # --- its objects
    dhas dtree "0\|object\|/\|" "its objects show, from /"
    dhas dtree "4\|object\|shop\|" "opened down to the first that has something"
    [ "$(dtree | sed -n 's/^dbus:   5|object|\([^|]*\)|.*/\1/p' | tr '\n' ' ')" = "shelf1 shelf2 shelf10 " ]
    expect_true $? "the objects below it in order (and none with a name that can't be)" "$(dtree | tr '\n' '~')"
    dhas dtree "3\|object\|attic\|" "(past two ways to go: the one its name says)"
    dhasnt dtree "\|property\|" "its interfaces closed"
    dhasnt dtree "interface\|org.freedesktop.DBus.Properties" "without the interfaces every object has"
    pointer click:129,66 key:s
    dhas dtree "5\|interface\|org.freedesktop.DBus.Properties" "View > Standard Interfaces shows them"
    pointer click:129,66 key:s
    dhasnt dtree "interface\|org.freedesktop.DBus.Properties" "(and hides them again)"
    dopen "interface.org.wayland95.test.Shop"
    dhas dtree 'property\|Title\|"Corner Shop"' "an interface opens: a property and its value"
    dhas dtree 'property\|Open\|true' "(true or false)"
    dhas dtree 'property\|Prices\|\{"tea": 2.5, "sizes": \[1, 2, 3\]\}' "(a dictionary with a list in it)"
    dhas dtree 'property\|Where\|\(1.5, -2.25, /org/wayland95/test/shop\)' "(a structure)"
    dhas dtree 'property\|Picture\|\[56000 bytes: c8 c9 ca ' "(bytes)"
    dhas dtree 'property\|Secret\|Access denied' "one that's refused says so, the others are still there"
    dhas dtree 'property\|Pin\|\(can only be written\)' "one that can only be written isn't read"
    dhas dtree 'method\|Buy\(s item, i count\) → b ok\|' "a method, with what it takes and returns"
    dhas dtree 'signal\|Sold\(s item\)\|' "a signal"
    away; shot shop
    drowclick 'property\|Prices'
    dhas ddetails 'org.wayland95.test.Shop.Prices~Object: /org/wayland95/test/shop~Property, can only be read~Type: a\{sv\}  -  dictionary of text to any type~\{"tea"' \
        "a property's details: where it is, its type in words, its value"
    drowclick 'property\|Picture'
    dhas ddetails 'Type: ay  -  bytes~\[56000 bytes: c8 c9 ca ' "bytes: how many, and the first of them"
    drowclick 'property\|Secret'
    dhas ddetails 'Access denied.*~org.freedesktop.DBus.Error.AccessDenied: Not for you' "a refused one's: the service's own words"
    drowclick 'method\|CloseUp'
    dhas ddetails 'Method~Takes and returns nothing~org.freedesktop.DBus.Deprecated = true' "a method's (and its notes)"
    # --- by keyboard: End is the last object, Right opens it, Right goes in
    pointer key:End key:Right wait:0.5 key:Right key:Right wait:0.5
    dhas dtree '7\|property\|Books\|\["Emma", "0"\]' "by keyboard: into the last object and its interface"
    pointer key:Left
    dhasnt dtree 'property\|Books' "Left closes it"
    # --- F5: read again, everything still open
    echo "Village Shop" >"$WORK/dbus-calls.title"
    pointer key:F5
    dhas dtree 'property\|Title\|"Village Shop"' "F5 reads the values again, with what was open still open"
    # --- not running: looking at it mustn't start it
    dservice Asleep
    dhas ddetails "Asleep~Not running" "one that isn't running: it says so"
    dhasnt dtree "\|object\|" "(and has no objects)"
    away; shot asleep
    # --- one that never answers, and the window meanwhile
    dservice Hung
    dhas dtree "note\|Reading" "one that never answers: it says it's reading"
    dservice Shop
    dhas dtree "tree of org.wayland95.test.Shop" "the window isn't held up by it"
    dhas dtree "4\|object\|shop\|" "(another service opens at once)"
    dservice Hung
    dhas dtree "note\|The service didn't answer within 5 seconds" "and it's given up on after 5 seconds"
    away; shot hung
    dservice Locked
    dhas dtree "note\|Access denied" "one the bus doesn't let you ask: access denied"
    dservice Hidden
    dhas dtree "0\|object\|/org/wayland95/test/Hidden\|" "one that says nothing about /: its object is found by its name"
    dhas dtree "1\|interface\|org.wayland95.test.Shop\|" "(with its interface)"
    # --- the choices
    pointer click:660,93 type:hUNg
    dhas dlist "services 6 running 1 stopped, 1 listed" "Find narrows the list"
    pointer key:Escape
    dhas dlist "services 6 running 1 stopped, 7 listed" "Escape shows them all again"
    pointer click:57,524
    dhas dlist "stopped, 6 listed" "without those that aren't running"
    dhasnt dlist "Asleep" "(the stopped one is gone)"
    pointer click:57,542
    dhas dlist ":1\.[0-9]+\|running\|busthings.py" "with the unique names"
    pointer click:57,542 click:57,524
    # --- as services come and go
    bus_thing "$session" shop org.wayland95.test.Late; local late=$THING_PID
    dhas dlist "test.Late\|running" "a service that starts appears by itself"
    dservice Late
    dhas dtree "4\|object\|shop\|" "(and can be looked at)"
    kill "$late"
    dwait dtree "tree of org.wayland95.test.Late" && for _ in $(seq 25); do dlist | grep -q "test.Late" || break; sleep 0.2; done
    dhasnt dlist "test.Late" "one that stops goes"
    dhasnt dtree "\|object\|" "and its objects with it"
    # --- the system bus
    pointer click:149,93
    dhas dlist "system services 2 running 1 stopped" "System bus: the other bus's services"
    dhas dlist "test.Machine\|running" "(its own)"
    query list | grep -q "^D-Bus - System Bus|"; expect_true $? "the title says which" "$(query list | tr '\n' ' ')"
    pointer click:57,93
    dhas dlist "session services 6 running" "and back"
    # --- it only looks
    [ -z "$(grep -vE ': ready$|: [^ ]+ org\.freedesktop\.DBus\.(Introspectable\.Introspect|Properties\.(Get|GetAll)) ' "$WORK/dbus-calls")" ] && grep -q Introspect "$WORK/dbus-calls"
    expect_true $? "no service was asked anything but what it has" "$(grep -vE 'Introspect|Properties.Get' "$WORK/dbus-calls" | head -5)"
    ! grep -q "may start it" "$WORK/dbus-calls"; expect_true $? "every call said not to start a service" "$(grep "may start it" "$WORK/dbus-calls" | head -3)"
    [ ! -e "$WORK/dbus-session/started" ] && [ ! -e "$WORK/dbus-system/started" ]; expect_true $? "and the stopped one wasn't started" "$(ls "$WORK"/dbus-*)"
    # --- the bus itself gone, then back
    kill "$session_pid"
    dhas dlist "0 running 0 stopped, 0 listed: The connection to the bus was lost" "the bus stops: it says so"
    away; shot lost
    rm -f "$WORK/dbus-session/socket"; dbus_bus session
    pointer click:785,93
    dhas dlist "session services 1 running 1 stopped" "Refresh connects again"
    query close "D-Bus - Session Bus"; sleep 0.6
    [ "$(windows_of win95control)" -eq 0 ]; expect_true $? "it closes" "$(query list | tr '\n' ' ')"
    ! grep -vE '^dbus: ' "$WORK/$SUITE-control.log" | grep -q .; expect_true $? "with nothing to complain about in its log" "$(grep -vE '^dbus: ' "$WORK/$SUITE-control.log" | head -5)"
}

# systemctl and systemd-analyze are stand-ins (tests/fakes-startup) with
# made-up services in $FAKE_SYSTEMD: nothing of this computer's is changed.
startup_setup() {
    FAKE_SYSTEMD=$WORK/systemd; SXDG=$WORK/xdg-$SUITE
    rm -rf "$FAKE_SYSTEMD" "$SXDG"; mkdir -p "$FAKE_SYSTEMD" "$SXDG/autostart" "$SXDG/data/applications" "$CONFIG/autostart"
    cat >"$FAKE_SYSTEMD/state.json" <<'JSON'
{"default": "graphical.target",
 "system": {
  "bluetooth.service": {"file": "disabled", "active": "inactive", "sub": "dead", "description": "Bluetooth service"},
  "broken.service": {"file": "enabled", "active": "failed", "sub": "failed", "description": "Broken Daemon"},
  "cups.service": {"file": "enabled", "active": "active", "sub": "running", "description": "CUPS Scheduler"},
  "dbus.service": {"file": "static", "active": "active", "sub": "running", "description": "D-Bus System Message Bus"},
  "fake-slow.service": {"file": "enabled", "active": "active", "sub": "exited", "description": "Slow Thing"},
  "NetworkManager.service": {"file": "enabled", "active": "active", "sub": "running", "description": "Network Manager"}},
 "user": {
  "pipewire.service": {"file": "enabled", "active": "active", "sub": "running", "description": "PipeWire Multimedia Service"},
  "syncthing.service": {"file": "disabled", "active": "inactive", "sub": "dead", "description": "Syncthing - Open Source Continuous File Synchronization"}}}
JSON
    printf '[Desktop Entry]\nType=Application\nName=Clipboard Helper\nExec=clip-helper --tray\n' >"$SXDG/autostart/clip.desktop"
    printf '[Desktop Entry]\nType=Application\nName=KDE Only Thing\nExec=kthing\nOnlyShowIn=KDE;\n' >"$SXDG/autostart/kthing.desktop"
    printf '[Desktop Entry]\nType=Application\nName=My Backup\nExec=backup --quiet\n' >"$CONFIG/autostart/backup.desktop"
    printf '[Desktop Entry]\nType=Application\nName=Test Calculator\nExec=testcalc %%U\nIcon=accessories-calculator\nCategories=Utility;\n' \
        >"$SXDG/data/applications/testcalc.desktop"
}
start_startup() { # [TAB]
    XDG_CONFIG_HOME=$CONFIG XDG_CONFIG_DIRS=$SXDG XDG_DATA_DIRS=$SXDG/data XDG_DATA_HOME=$SXDG/data-home \
        WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland PATH=$REPO/tests/fakes-startup:$PATH FAKE_SYSTEMD=$FAKE_SYSTEMD \
        "$BUILD/win95control" --applet startup --tab "${1:-0}" >>"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
}
syslog() { grep -q -- "$1" "$FAKE_SYSTEMD/log" 2>/dev/null; }
sywait() { local i; for i in $(seq 30); do syslog "$1" && return 0; sleep 0.2; done; return 1; }
unit_field() { python3 -c 'import json,sys; s=json.load(open(sys.argv[1])); print(s[sys.argv[2]][sys.argv[3]][sys.argv[4]])' "$FAKE_SYSTEMD/state.json" "$@"; }
BOOT_TEXT_X=80; BOOT_TEXT_Y=460 # (Boot: "A text console only")
suite_startup() {
    say "startup: Control Panel > Start Up with stand-in systemctl: programs at login, services, boot"
    [ -x "$BUILD/win95control" ] || { bad "win95control" "not built"; return; }
    fresh
    start_shell || return
    startup_setup
    start_startup 0
    [ "$(windows_of win95control)" -ge 1 ]; expect_true $? "Control Panel > Start Up opens" "$(tail -3 "$WORK/$SUITE-control.log")"
    away; shot programs
    local auto=$CONFIG/autostart
    # --- Programs: the list is Clipboard Helper (system), KDE Only Thing, My Backup (yours), 20 apart from y 144
    pointer click:69,144 wait:0.5
    grep -qx "Hidden=true" "$auto/clip.desktop" 2>/dev/null && grep -qx "Exec=clip-helper --tray" "$auto/clip.desktop"
    expect_true $? "unticking one of the system's turns it off just for you (a copy with Hidden=true)" "$(cat "$auto/clip.desktop" 2>&1)"
    [ -f "$SXDG/autostart/clip.desktop" ] && ! grep -q Hidden "$SXDG/autostart/clip.desktop"
    expect_true $? "(the system's file is left alone)" "$(cat "$SXDG/autostart/clip.desktop")"
    pointer click:69,144 wait:0.5
    grep -qx "Hidden=false" "$auto/clip.desktop"; expect_true $? "ticking it again turns it back on" "$(cat "$auto/clip.desktop")"
    pointer click:69,184 wait:0.5
    grep -qx "Hidden=true" "$auto/backup.desktop" && grep -qx "Exec=backup --quiet" "$auto/backup.desktop"
    expect_true $? "unticking your own keeps it, turned off" "$(cat "$auto/backup.desktop")"
    # Edit... (My Backup, still selected): a new name
    pointer click:200,184 click:518,473 wait:0.6 key:ctrl+a "type:nightly backup" key:Return wait:0.5
    grep -qx "Name=nightly backup" "$auto/backup.desktop" && grep -qx "Exec=backup --quiet" "$auto/backup.desktop"
    expect_true $? "Edit... renames it" "$(cat "$auto/backup.desktop")"
    # Add...: one of the installed programs (Test Calculator, the only one)
    pointer click:443,473 wait:0.8
    away; shot add
    pointer click:200,192 wait:0.3 key:Return wait:0.6
    grep -qx "Exec=testcalc %U" "$auto/testcalc.desktop" 2>/dev/null && grep -qx "Hidden=false" "$auto/testcalc.desktop"
    expect_true $? "Add... puts an installed program in, as the menu starts it" "$(cat "$auto/testcalc.desktop" 2>&1)"
    away; shot programs-added
    query close "Start Up Properties"; sleep 0.6

    # --- Services: Find leaves one row at y 148; Start 88, Stop 159, Restart 228, Properties 308 (y 473)
    start_startup 1
    sywait "list-units"; expect_true $? "the Services tab asks systemctl for the computer's services" "$(cat "$FAKE_SYSTEMD/log")"
    pointer click:430,103 type:bluetooth wait:0.4 click:69,148 wait:0.8
    sywait "enable -- bluetooth.service" && [ "$(unit_field system bluetooth.service file)" = enabled ]
    expect_true $? "ticking a service: systemctl enable (it starts with the computer)" "$(tail -3 "$FAKE_SYSTEMD/log")"
    ! grep -q "user" <(grep "enable -- bluetooth" "$FAKE_SYSTEMD/log"); expect_true $? "(the computer's, not --user)" "$(grep bluetooth "$FAKE_SYSTEMD/log")"
    pointer click:150,148 click:88,473 wait:0.8
    [ "$(unit_field system bluetooth.service active)" = active ]; expect_true $? "Start starts it" "$(tail -3 "$FAKE_SYSTEMD/log")"
    away; shot services-started
    pointer click:430,103 key:ctrl+a type:networkmanager wait:0.4 click:150,148 click:159,473 wait:0.6
    away; shot important
    ! syslog "stop -- NetworkManager.service"; expect_true $? "stopping something the desktop needs (NetworkManager) asks first" "$(tail -3 "$FAKE_SYSTEMD/log")"
    pointer key:Escape wait:0.4
    ! syslog "stop -- NetworkManager.service" && [ "$(unit_field system NetworkManager.service active)" = active ]
    expect_true $? "and No leaves it running" "$(tail -3 "$FAKE_SYSTEMD/log")"
    : >"$FAKE_SYSTEMD/deny"
    pointer click:430,103 key:ctrl+a type:cups wait:0.4 click:150,148 click:159,473 wait:0.8
    away; shot denied
    [ "$(unit_field system cups.service active)" = active ]; expect_true $? "a refused password: it stays running, and says why" "$(tail -3 "$FAKE_SYSTEMD/log")"
    pointer key:Return wait:0.4
    rm -f "$FAKE_SYSTEMD/deny"
    pointer click:150,148 click:308,473 wait:1
    for _ in $(seq 20); do query list | grep -q "cups Properties" && break; sleep 0.25; done
    query list | grep -q "cups Properties"; expect_true $? "Properties shows systemctl status in a window" "$(query list | tr '\n' ' ')"
    away; shot status
    query close "cups Properties"; sleep 0.5
    pointer click:430,103 key:ctrl+a type:bluetooth wait:0.4 click:150,148,right wait:0.4 key:n wait:0.8
    [ "$(unit_field system bluetooth.service file)" = masked ]; expect_true $? "right-click > Never Start masks it" "$(tail -2 "$FAKE_SYSTEMD/log")"
    query close "Start Up Properties"; sleep 0.6

    # --- My Services: systemctl --user, no password
    start_startup 2
    sywait "--user --no-pager -o json list-units"; expect_true $? "My Services asks systemctl --user" "$(tail -3 "$FAKE_SYSTEMD/log")"
    pointer click:430,103 type:syncthing wait:0.4 click:150,148 click:88,473 wait:0.8
    syslog "systemctl --user --no-pager start -- syncthing.service" && [ "$(unit_field user syncthing.service active)" = active ]
    expect_true $? "Start starts your own (systemctl --user start)" "$(tail -3 "$FAKE_SYSTEMD/log")"
    query close "Start Up Properties"; sleep 0.6

    # --- Boot
    start_startup 3
    sywait "systemd-analyze --no-pager blame"; expect_true $? "Boot shows how long starting took and what was slowest" "$(tail -3 "$FAKE_SYSTEMD/log")"
    away; shot boot
    pointer click:$BOOT_TEXT_X,$BOOT_TEXT_Y wait:0.5
    away; shot boot-warning
    pointer key:Return wait:0.4 click:610,514 wait:0.8
    [ "$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["default"])' "$FAKE_SYSTEMD/state.json")" = multi-user.target ]
    expect_true $? "a text console, confirmed and applied: systemctl set-default multi-user.target" "$(tail -3 "$FAKE_SYSTEMD/log")"
    query close "Start Up Properties"; sleep 0.6
}

# --- Drives: USB drives in My Computer, opened, ejected (a stand-in UDisks2) -------------
# tests/fakes/udisks.py on the test's own bus: a USB stick "STICK" whose
# "mount" is a folder under $WORK/media; the computer's own disks are never
# touched. Plug(label) plugs another one in.
start_files_at() { # ARGS...
    HOME=$WORK/home-$SUITE XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland \
        DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS WAYLAND95_TEST_AGENTS_ON_SESSION_BUS=1 W95_FILES_DEBUG=1 \
        "$BUILD/win95files" "$@" >>"$WORK/$SUITE-files.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95files)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
}
udisks_said() { grep -q "udisks: $1" "$FAKE_LOG"; }
suite_drives() {
    say "drives: a USB drive in My Computer (a stand-in UDisks2): opened, ejected, plugged in"
    fresh
    mkdir -p "$WORK/home-$SUITE"
    WITH_UDISKS=1 start_shell || return
    start_files_at --details --select STICK computer:
    [ "$(windows_of win95files)" -ge 1 ]; expect_true $? "My Computer opens" "$(tail -3 "$WORK/$SUITE-files.log")"
    away; shot computer
    pointer key:Return wait:1.2
    udisks_said "Mount /org/freedesktop/UDisks2/block_devices/stick1"; expect_true $? "opening the USB drive mounts it (UDisks2 Mount)" "$(tail -3 "$FAKE_LOG")"
    query list | grep -q "^STICK|win95files|"; expect_true $? "and shows what's on it" "$(query list | tr '\n' ' ')"
    away; shot opened

    # back in My Computer: Eject (S selects it; the Menu key is the right-click menu)
    pointer key:alt+Left wait:0.8 type:s wait:0.3 key:Menu wait:0.5
    away; shot menu
    : >"$WORK/busy"
    pointer key:e wait:1
    away; shot busy
    udisks_said "Unmount" && [ -d "$WORK/media/STICK" ]
    expect_true $? "Eject while something's open on it: it stays, and says why" "$(tail -3 "$FAKE_LOG")"
    pointer key:Return wait:0.5
    rm -f "$WORK/busy"
    pointer type:s wait:0.3 key:Menu wait:0.5 key:e wait:1.2
    away; shot ejected
    udisks_said "PowerOff /org/freedesktop/UDisks2/drives/STICK" && [ ! -d "$WORK/media/STICK" ]
    expect_true $? "Eject unmounts it and powers it off" "$(tail -3 "$FAKE_LOG")"
    pointer key:Return wait:0.8
    away; shot after-eject
    ! grep "files: computer:" "$WORK/$SUITE-files.log" | tail -1 | grep -q "STICK"
    expect_true $? "and it's gone from My Computer" "$(grep "files: computer:" "$WORK/$SUITE-files.log" | tail -1)"
    ! shell_said "removed without ejecting"; expect_true $? "(and no \"removed without ejecting\" warning for it)" "$(grep -i drives "$WORK/$SUITE-shell.log" | tail -3)"

    # another one plugged in: a notice, and My Computer shows it at once
    in_bus gdbus call --session --dest org.freedesktop.UDisks2 --object-path /org/freedesktop/UDisks2 \
        --method org.wayland95.Test.Plug PHOTOS >/dev/null
    for _ in $(seq 20); do shell_said "notice from Drives: PHOTOS was plugged in" && break; sleep 0.25; done
    shell_said "notice from Drives: PHOTOS was plugged in"; expect_true $? "plugging one in: a notice says so" "$(grep -i notice "$WORK/$SUITE-shell.log" | tail -3)"
    sleep 0.5; away; shot plugged
    grep "files: computer:" "$WORK/$SUITE-files.log" | tail -1 | grep -q "PHOTOS"
    expect_true $? "and My Computer shows it straight away" "$(grep "files: computer:" "$WORK/$SUITE-files.log" | tail -1)"
    pointer click:1100,$(($(note_title_y plugged) + 30)) wait:1.5
    for _ in $(seq 20); do query list | grep -q "^PHOTOS|win95files|" && break; sleep 0.25; done
    query list | grep -q "^PHOTOS|win95files|" && udisks_said "Mount /org/freedesktop/UDisks2/block_devices/photos1"
    expect_true $? "clicking the notice opens it in a folder window" "$(query list | tr '\n' ' '); $(tail -2 "$FAKE_LOG")"

    # pulled out while it's open: a warning to eject first next time
    in_bus gdbus call --session --dest org.freedesktop.UDisks2 --object-path /org/freedesktop/UDisks2 \
        --method org.wayland95.Test.Pull PHOTOS >/dev/null
    for _ in $(seq 20); do shell_said "PHOTOS was removed without ejecting it" && break; sleep 0.25; done
    shell_said "PHOTOS was removed without ejecting it"; expect_true $? "pulling one out while it's open warns to eject first" "$(grep -i drives "$WORK/$SUITE-shell.log" | tail -3)"

    # the tray: an icon for a drive plugged in; right-click: Open, Eject
    query list | sed -n 's/^\([^|]*\)|win95files|.*/\1/p' | while read -r t; do query close "$t"; done; sleep 0.6
    in_bus gdbus call --session --dest org.freedesktop.UDisks2 --object-path /org/freedesktop/UDisks2 \
        --method org.wayland95.Test.Plug CARD >/dev/null
    sleep 1.5; close_notes; away; shot tray
    local tx; tx=$(magick "$WORK/$SUITE-tray.png" -crop 500x20+780+774 +repage txt:- 2>/dev/null | grep -i "#2050B0" | head -1 | cut -d, -f1)
    [ -n "$tx" ]; expect_true $? "a drive plugged in: an icon for it in the notification area" "no drive icon in the tray"
    tx=$((780 + ${tx:-0} + 3))
    pointer move:$tx,$TASKBAR_Y wait:1.2; shot tray-tip
    pointer click:$tx,$TASKBAR_Y,right wait:0.6; away; shot tray-menu
    pointer key:o wait:1.5
    for _ in $(seq 20); do query list | grep -q "^CARD|win95files|" && break; sleep 0.25; done
    query list | grep -q "^CARD|win95files|" && udisks_said "Mount /org/freedesktop/UDisks2/block_devices/card1"
    expect_true $? "right-click > Open opens it in a folder window" "$(query list | tr '\n' ' '); $(tail -2 "$FAKE_LOG")"
    query close CARD; sleep 0.6
    pointer click:$tx,$TASKBAR_Y,right wait:0.6 key:e wait:1.5
    udisks_said "PowerOff /org/freedesktop/UDisks2/drives/CARD"; expect_true $? "right-click > Eject ejects it" "$(tail -3 "$FAKE_LOG")"
    for _ in $(seq 20); do shell_said "notice from Drives: CARD can now be safely removed" && break; sleep 0.25; done
    shell_said "notice from Drives: CARD can now be safely removed"; expect_true $? "and says it can be safely removed" "$(grep -i drives "$WORK/$SUITE-shell.log" | tail -2)"
    sleep 0.5; close_notes; away; shot tray-gone
    [ -z "$(magick "$WORK/$SUITE-tray-gone.png" -crop 500x20+780+774 +repage txt:- 2>/dev/null | grep -i "#2050B0" | head -1)" ]
    expect_true $? "and its icon goes" "still there"
}

# --- Control Panel > Backup: folders to a USB drive, with cron (all stand-ins) -------------
# The drive is tests/fakes/udisks.py's STICK (its folder under $WORK/media);
# crontab is tests/fakes/crontab ($WORK/crontab). The engine is the real
# session/wayland95-backup.
start_backup_applet() { # [TAB]
    BHOME=$WORK/home-$SUITE
    HOME=$BHOME XDG_CONFIG_HOME=$CONFIG XDG_STATE_HOME=$BHOME/.local/state WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland \
        DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS WAYLAND95_TEST_AGENTS_ON_SESSION_BUS=1 PATH=$REPO/tests/fakes:$PATH \
        W95_FAKE_MEDIA=$WORK/media FAKE_CRON=$WORK/crontab W95_FAKE_LOG=$FAKE_LOG \
        "$BUILD/win95control" --applet backup --tab "${1:-0}" >>"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.2
}
bsnapshots() { ls -1d "$WORK/media/STICK/Wayland 95 Backups/"*/20*_* 2>/dev/null | grep -v partial; }
SETUP_X=119; SETUP_Y=451; DEST_Y=304; WEEKLY_X=73; WEEKLY_Y=193; NEVER_X=73; NEVER_Y=121 # (Backup > Schedule; Apply is at 479,504)
suite_backup() {
    say "backup: Control Panel > Backup to a USB drive (stand-in UDisks2, crontab): Back Up Now, versions, schedule"
    [ -x "$BUILD/win95control" ] || { bad "win95control" "not built"; return; }
    fresh
    local home=$WORK/home-$SUITE
    rm -rf "$home"; mkdir -p "$home/Documents/letters" "$home/Pictures"
    echo "dear sam" >"$home/Documents/letters/sam.txt"; echo "notes" >"$home/Documents/notes.txt"; echo "px" >"$home/Pictures/cat.png"
    printf 'MAILTO=me\n5 4 * * * echo mine\n' >"$WORK/crontab"
    WITH_UDISKS=1 start_shell || return
    start_backup_applet 0
    [ "$(windows_of win95control)" -ge 1 ]; expect_true $? "Control Panel > Backup opens" "$(tail -3 "$WORK/$SUITE-control.log")"
    away; shot first

    # Back Up Now: the settings are saved (and the schedule: every day at 9 PM),
    # the drive opened, and a dated folder made on it
    pointer click:277,493 wait:0.5
    for _ in $(seq 40); do [ -n "$(bsnapshots)" ] && break; sleep 0.25; done
    sleep 1
    local first; first=$(bsnapshots | head -n 1)
    [ -n "$first" ] && [ "$(cat "$first$home/Documents/letters/sam.txt" 2>/dev/null)" = "dear sam" ] && [ -f "$first$home/Pictures/cat.png" ]
    expect_true $? "Back Up Now opens the drive and backs the folders up into a dated folder" "$(ls -R "$WORK/media" 2>&1 | head -20)"
    grep -q "Mount /org/freedesktop/UDisks2/block_devices/stick1" "$FAKE_LOG"; expect_true $? "(it opened the drive first, through UDisks2)" "$(grep udisks "$FAKE_LOG")"
    grep -qx "DRIVE_UUID=uuid-STICK" "$CONFIG/wayland95/backup.conf" && grep -qx "FOLDER=$home/Documents" "$CONFIG/wayland95/backup.conf"
    expect_true $? "the settings are saved (backup.conf: the drive by its UUID, the folders)" "$(cat "$CONFIG/wayland95/backup.conf" 2>&1)"
    grep -q "^0 21 \* \* \* '.*wayland95-backup' --scheduled # wayland95-backup$" "$WORK/crontab" \
        && grep -qx "5 4 \* \* \* echo mine" "$WORK/crontab" && grep -qx "MAILTO=me" "$WORK/crontab"
    expect_true $? "cron runs it every day at 9 PM (the rest of your crontab left alone)" "$(cat "$WORK/crontab")"
    away; shot done
    [ "$(pixel done 40 350)" != "a00000" ]; true

    # a second one: a new folder, unchanged files shared with the first
    sleep 1; echo "dear sam, again" >"$home/Documents/letters/sam.txt"
    pointer click:277,493 wait:0.5
    for _ in $(seq 40); do [ "$(bsnapshots | wc -l)" -ge 2 ] && break; sleep 0.25; done
    sleep 1
    local second; second=$(bsnapshots | tail -n 1)
    [ "$second" != "$first" ] && [ "$(cat "$second$home/Documents/letters/sam.txt")" = "dear sam, again" ] \
        && [ "$(stat -c %i "$first$home/Documents/notes.txt")" = "$(stat -c %i "$second$home/Documents/notes.txt")" ]
    expect_true $? "a second backup: its own folder, unchanged files shared (no extra space)" "$(bsnapshots)"

    # Open Backups: the latest, in the file manager
    pointer click:368,493 wait:1.5
    for _ in $(seq 20); do [ "$(windows_of win95files)" -ge 1 ] && break; sleep 0.25; done
    query list | grep -q "^$(basename "$second")|win95files|"; expect_true $? "Open Backups shows the latest in the file manager" "$(query list | tr '\n' ' ')"
    query list | sed -n 's/^\([^|]*\)|win95files|.*/\1/p' | while read -r t; do query close "$t"; done
    query close "Backup Properties"; sleep 0.6

    # Schedule: every week; Apply changes cron's line
    start_backup_applet 1
    away; shot schedule
    [ "$(pixel schedule 600 351)" != ffffff ] || true
    pointer click:$WEEKLY_X,$WEEKLY_Y wait:0.3 click:479,534 wait:0.6
    grep -q "^0 21 \* \* 0 '.*wayland95-backup' --scheduled # wayland95-backup$" "$WORK/crontab" && [ "$(grep -c wayland95-backup "$WORK/crontab")" = 1 ]
    expect_true $? "Every week on Sunday: cron's line changes (one line, not two)" "$(cat "$WORK/crontab")"
    pointer click:$NEVER_X,$NEVER_Y wait:0.3 click:479,534 wait:0.6
    ! grep -q wayland95-backup "$WORK/crontab" && grep -qx "5 4 \* \* \* echo mine" "$WORK/crontab"
    expect_true $? "Never: the line goes (yours stays)" "$(cat "$WORK/crontab")"
    pointer click:$WEEKLY_X,$WEEKLY_Y wait:0.3 click:479,534 wait:0.6
    query close "Backup Properties"; sleep 0.6

    # the drive plugged in with a backup due: the desktop backs up
    local n; n=$(bsnapshots | wc -l)
    sed -i 's/^last_ok=.*/last_ok=1/' "$home/.local/state/wayland95/backup.status"
    in_bus gdbus call --session --dest org.freedesktop.UDisks2 --object-path /org/freedesktop/UDisks2 \
        --method org.wayland95.Test.Plug PHOTOS >/dev/null
    for _ in $(seq 40); do [ "$(bsnapshots | wc -l)" -gt "$n" ] && break; sleep 0.25; done
    [ "$(bsnapshots | wc -l)" -gt "$n" ]; expect_true $? "a drive plugged in when a backup is due: it backs up" "$(tail -3 "$home/.local/state/wayland95/backup.log" 2>&1)"

    # a drive that belongs to root (formatted on Linux): it can't write, and
    # Set Up Drive makes just its backups folder yours (pkexec), then backs up
    rm -rf "$WORK/media/STICK/Wayland 95 Backups"; chmod 555 "$WORK/media/STICK"
    start_backup_applet 0
    pointer click:277,493 wait:2
    away; shot not-writable
    grep -q "^fix=$WORK/media/STICK/Wayland 95 Backups$" "$home/.local/state/wayland95/backup.status"
    expect_true $? "a drive it can't write to: failed, naming the one folder to set up" "$(cat "$home/.local/state/wayland95/backup.status")"
    pointer key:Return wait:0.5
    away; shot set-up-button
    pointer click:$SETUP_X,$SETUP_Y wait:0.6 key:Return wait:2.5
    grep -q "pkexec /usr/bin/install -d -m 0755 -o $(id -u) -g $(id -g) -- $WORK/media/STICK/Wayland 95 Backups" "$FAKE_LOG"
    expect_true $? "Set Up Drive: pkexec makes only that folder, yours" "$(grep pkexec "$FAKE_LOG")"
    [ "$(stat -c %u "$WORK/media/STICK/Wayland 95 Backups")" = "$(id -u)" ] && [ -n "$(bsnapshots)" ] \
        && grep -q "^result=ok" "$home/.local/state/wayland95/backup.status"
    expect_true $? "and then backs up" "$(cat "$home/.local/state/wayland95/backup.status")"
    chmod 755 "$WORK/media/STICK"
    away; shot set-up-done
    query close "Backup Properties"; sleep 0.6

    # a backup cron or the desktop started (a slow one): the applet shows it
    # running, and Stop stops it
    sed -i 's/^last_ok=.*/last_ok=1/' "$home/.local/state/wayland95/backup.status"
    HOME=$home XDG_CONFIG_HOME=$CONFIG XDG_STATE_HOME=$home/.local/state PATH=$REPO/tests/backup/slow:$REPO/tests/fakes:$PATH \
        W95_FAKE_MEDIA=$WORK/media W95_FAKE_LOG=$FAKE_LOG DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$REPO/session/wayland95-backup" --due >/dev/null 2>&1 &
    for _ in $(seq 50); do grep -q "^result=running" "$home/.local/state/wayland95/backup.status" && break; sleep 0.1; done
    start_backup_applet 0
    away; shot background
    pointer click:277,493 wait:1.5
    grep -q "^message=Stopped before it finished.$" "$home/.local/state/wayland95/backup.status"
    expect_true $? "a backup started elsewhere shows running here, and Stop stops it" "$(cat "$home/.local/state/wayland95/backup.status")"
    away; shot stopped

    # a folder of your own choosing on the drive
    pointer click:200,$DEST_Y key:ctrl+a "type:my backups" wait:0.3 click:277,493 wait:0.5
    for _ in $(seq 40); do ls -d "$WORK/media/STICK/my backups/"20*_* >/dev/null 2>&1 && break; sleep 0.25; done
    ls -d "$WORK/media/STICK/my backups/"20*_* >/dev/null 2>&1 && grep -qx "DEST_DIR=my backups" "$CONFIG/wayland95/backup.conf"
    expect_true $? "Folder: backs up into the folder typed (made on the drive)" "$(ls "$WORK/media/STICK"); $(grep DEST "$CONFIG/wayland95/backup.conf")"
    away; shot own-folder
}

# --- Calculator (win95calc): the buttons, the keyboard, Copy/Paste, Scientific -----------
# Standard's keys: 40 apart from x 28 (MC) and y 115 (the 7 row), inside a
# window whose inside starts at 43,55.
# --- machines: Virtual Machines, with a stand-in for QEMU (tests/fakes/qemu.py)
start_machines() { # [ARGS...]
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        HOME=$VMHOME XDG_DATA_HOME=$VMHOME/data XDG_RUNTIME_DIR=$VMHOME/run W95_MACHINES_QEMU=$VMHOME/qemu W95_FAKE_QEMU_LOG=$VMHOME/log \
        W95_MACHINES_DEBUG=1 "$BUILD/win95machines" "$@" >>"$WORK/$SUITE-machines.log" 2>&1
}
vsaid() { grep -qF -- "machines: $1" "$WORK/$SUITE-machines.log"; }
vwait() { local i; for i in $(seq 40); do vsaid "$1" && return 0; sleep 0.25; done; return 1; }
vlast() { grep "^machines: " "$WORK/$SUITE-machines.log" | tail -3 | tr '\n' '~'; }
qlog() { grep -qE -- "$1" "$VMHOME/log"; }
vcheck() { vwait "$1"; expect_true $? "$2" "$(vlast)"; } # TEXT NAME
suite_machines() {
    say "machines: Virtual Machines (win95machines): the wizard, start, pause, discs, snapshots, stop, a machine that fails, delete"
    [ -x "$BUILD/win95machines" ] || { bad "win95machines" "not built"; return; }
    fresh
    start_shell || return
    VMHOME=$WORK/vm; mkdir -p "$VMHOME/qemu" "$VMHOME/run" "$VMHOME/data"; chmod 700 "$VMHOME/run"; : >"$VMHOME/log"
    # (the program's own runtime folder is the test's, so its window needs the socket there)
    ln -sf "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/$SOCKET" "$VMHOME/run/$SOCKET"
    local t; for t in qemu-img qemu-system-i386 qemu-system-sparc; do ln -sf "$HERE/fakes/qemu.py" "$VMHOME/qemu/$t"; done
    local M=$VMHOME/data/wayland95/machines/dos-freedos
    start_machines & PIDS+=($!)
    vwait ready; expect_true $? "Virtual Machines opens" "$(tail -3 "$WORK/$SUITE-machines.log")"
    sleep 1; away; shot empty

    # New: DOS is the 12th system; its name, size and files as they're offered
    pointer key:ctrl+n wait:0.5 key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down wait:0.3
    shot wizard
    pointer key:Return wait:0.4 key:Return wait:0.4 key:Return wait:0.5
    vcheck "dos-freedos is ready" "the New Machine wizard makes a DOS machine"
    qlog "^qemu-img create -q -f qcow2 $M/disk.qcow2 500M$"; expect_true $? "with a 500 MB disk" "$(tail -2 "$VMHOME/log")"

    # Start: the PC asked for
    pointer click:193,95
    vcheck "dos-freedos is running" "Start runs it"
    qlog "^qemu-system-i386 .*-accel tcg -cpu 486 -m 32 .*-boot order=cad "; expect_true $? "as a 486 with 32 MB, from the disk, floppy or CD" "$(grep system "$VMHOME/log")"
    away; shot running
    pointer click:249,95
    vcheck "dos-freedos is paused" "Pause"
    pointer click:249,95 wait:0.6
    qlog "^qmp cont$"; expect_true $? "Continue" "$(tail -2 "$VMHOME/log")"

    # a floppy while it runs: Machine > Floppy > Insert Image
    truncate -s 1440K "$VMHOME/disk 2.img"
    pointer click:70,64 wait:0.4 key:Down key:Down key:Down key:Down key:Down key:Down key:Right wait:0.3 key:Return wait:0.5
    pointer key:ctrl+a "type:$VMHOME/disk 2.img" key:Return wait:0.5
    vcheck "dos-freedos has $VMHOME/disk 2.img in its floppy" "Machine > Floppy puts an image in while it runs"
    qlog "^qmp blockdev-change-medium $VMHOME/disk 2.img True raw floppy read-only$"; expect_true $? "(QEMU was told, read-only)" "$(tail -2 "$VMHOME/log")"

    # a snapshot of it running, then back to it
    pointer click:375,95 wait:0.5 key:ctrl+a type:Before key:Return
    vcheck "dos-freedos has the snapshot Before (running)" "a snapshot while it runs"
    pointer wait:0.3 click:204,390 wait:0.4 key:Return
    vcheck "dos-freedos went back to Before" "and going back to it"
    [ "$(grep -oE '(savevm|loadvm) snap-[0-9]+' "$VMHOME/log" | cut -d' ' -f2 | sort -u | wc -l)" = 1 ]
    expect_true $? "(the same one, by QEMU's log)" "$(grep vm "$VMHOME/log" | tail -2)"

    # another window finds it running; a second one isn't opened
    start_machines --list >/dev/null
    grep -q "^dos-freedos.running.DOS, FreeDOS$" "$WORK/$SUITE-machines.log"; expect_true $? "win95machines --list says it's running" "$(tail -2 "$WORK/$SUITE-machines.log")"
    start_machines; sleep 0.5
    [ "$(windows_of win95machines)" = 1 ]; expect_true $? "starting the program again shows the window there is" "$(windows_of win95machines) windows"

    # Stop: it asks first
    pointer click:306,95 wait:0.5; shot stop
    ! qlog "^qmp quit"; expect_true $? "Stop asks first" "it was turned off"
    pointer key:Return
    vcheck "dos-freedos is off" "then turns it off"
    ! vsaid "dos-freedos failed"; expect_true $? "(which isn't a failure)" "$(vlast)"

    # Settings, with Escape after a tab was clicked, then a change
    pointer click:130,95 wait:0.5 click:355,140 wait:0.3; shot settings
    pointer key:Escape wait:0.4 click:130,95 wait:0.5 click:355,140 wait:0.3 type:-fake-crash key:Return wait:0.5
    grep -q '"extra": "-fake-crash"' "$M/machine.json"; expect_true $? "Settings > Advanced: more QEMU options are kept" "$(grep extra "$M/machine.json")"
    pointer click:193,95
    vcheck "dos-freedos failed: The machine stopped unexpectedly.  the made-up error" "a QEMU that ends by itself: its error is shown"
    away; shot failed
    pointer key:Return wait:0.3

    # Delete: to the Recycle Bin, never without asking
    pointer click:150,140 wait:0.2 key:Delete wait:0.5
    [ -d "$M" ]; expect_true $? "Delete asks first" "it's gone"
    pointer key:Return
    vcheck "dos-freedos was deleted" "then deletes it"
    [ ! -e "$M" ] && [ -e "$VMHOME/data/Trash/files/dos-freedos/disk.qcow2" ]; expect_true $? "to the Recycle Bin" "$(ls -R "$VMHOME/data" | tr '\n' ' ' | cut -c1-300)"
}
cbtn() { echo "$((43 + 28 + 40 * $1)),$((55 + 115 + 33 * $2))"; } # COLUMN ROW
cshows() { grep "calc: " "$WORK/$SUITE-calc.log" | tail -1 | sed 's/.*calc: //'; }
suite_calc() {
    say "calc: Calculator (win95calc): buttons, keyboard, memory, Copy/Paste, Scientific"
    [ -x "$BUILD/win95calc" ] || { bad "win95calc" "not built"; return; }
    fresh
    start_shell || return
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_CALC_DEBUG=1 "$BUILD/win95calc" >>"$WORK/$SUITE-calc.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95calc)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    [ "$(windows_of win95calc)" -ge 1 ]; expect_true $? "Calculator opens" "$(tail -3 "$WORK/$SUITE-calc.log")"
    away; shot standard
    pointer click:$(cbtn 1 2) click:$(cbtn 2 2) click:$(cbtn 4 3) click:$(cbtn 3 2) click:$(cbtn 5 3) wait:0.3
    [ "$(cshows)" = 15 ]; expect_true $? "clicking 1 2 + 3 = shows 15" "it shows $(cshows)"
    away; shot fifteen
    pointer key:Escape type:7 key:KP_Multiply type:6 key:Return wait:0.3
    [ "$(cshows)" = 42 ]; expect_true $? "the keyboard: Esc 7 * 6 Enter shows 42" "it shows $(cshows)"
    pointer key:ctrl+m key:Escape type:8 key:KP_Add key:ctrl+r key:Return wait:0.3
    [ "$(cshows)" = 50 ]; expect_true $? "memory: Ctrl+M stores 42, Ctrl+R recalls it: 8 + 42 = 50" "it shows $(cshows)"
    pointer key:ctrl+c key:Escape key:ctrl+v wait:0.3
    [ "$(cshows)" = 50 ]; expect_true $? "Ctrl+C, then Esc and Ctrl+V: 50 again" "it shows $(cshows)"
    pointer type:9 key:KP_Divide type:0 key:Return wait:0.3
    [ "$(cshows)" = "Cannot divide by zero." ]; expect_true $? "9 / 0 says so" "it shows $(cshows)"
    away; shot divide-by-zero

    # View > Scientific: a bigger window, the usual order, brackets, Hex
    pointer click:$((43 + 52)),$((55 + 12)) wait:0.4 key:s wait:0.8
    away; shot scientific
    pointer key:Escape type:2 key:KP_Add type:3 key:KP_Multiply type:4 key:Return wait:0.3
    [ "$(cshows)" = 14 ]; expect_true $? "Scientific: 2 + 3 * 4 = 14 (the usual order)" "it shows $(cshows)"
    pointer key:shift+9 type:2 key:KP_Add type:3 key:shift+0 key:KP_Multiply type:4 key:Return wait:0.3
    [ "$(cshows)" = 20 ]; expect_true $? "( 2 + 3 ) * 4 = 20" "it shows $(cshows)"
    [ "$(pixel scientific 500 200)" = c0c0c0 ]; expect_true $? "(the window grows for Scientific)" "$(pixel scientific 500 200) at 500,200"
    pointer click:67,94 wait:0.3 key:Escape type:ff key:KP_Add type:1 key:Return wait:0.3
    [ "$(cshows)" = 100 ]; expect_true $? "Hex: ff + 1 = 100" "it shows $(cshows)"
    away; shot hex
}

# --- Email (win95email): a stand-in mail server and keyring (never a real account) -------
# tests/fakes/mailserver.py: IMAP and SMTP on 127.0.0.1 with a made-up
# mailbox (tester@example.test, password "secret"); tests/fakes/secrets.py:
# the keyring, on the test's own bus.
email_setup() {
    MAILDIR=$WORK/mail-$SUITE; rm -rf "$MAILDIR"; mkdir -p "$MAILDIR"
    IMAP_PORT=$((20000 + $$ % 20000)); SMTP_PORT=$((IMAP_PORT + 1))
    # a certificate of its own for its SSL port (throwaway, self-signed)
    openssl req -x509 -newkey rsa:2048 -nodes -keyout "$MAILDIR/key.pem" -out "$MAILDIR/cert.pem" -days 2 \
        -subj "/CN=127.0.0.1" -addext "subjectAltName=IP:127.0.0.1" >/dev/null 2>&1
    python3 -I "$HERE/fakes/mailserver.py" "$MAILDIR" $IMAP_PORT $SMTP_PORT tester@example.test secret &
    PIDS+=($!)
    DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS python3 -I "$HERE/fakes/secrets.py" "$MAILDIR/secrets.log" "$MAILDIR/keyring.json" &
    PIDS+=($!)
    for _ in $(seq 50); do grep -q "mailserver: ready" "$MAILDIR/log" 2>/dev/null && grep -q "secrets: ready" "$MAILDIR/secrets.log" 2>/dev/null && break; sleep 0.1; done
    mkdir -p "$CONFIG/wayland95"
    cat >"$CONFIG/wayland95/email.json" <<JSON
{"accounts": [{"id": "t1", "name": "Test Mail", "displayName": "Tester", "email": "tester@example.test",
  "imapHost": "127.0.0.1", "imapPort": $IMAP_PORT, "imapSecurity": "none",
  "smtpHost": "127.0.0.1", "smtpPort": $SMTP_PORT, "smtpSecurity": "none", "user": "tester@example.test"}],
 "checkMinutes": 0}
JSON
}
start_email() {
    XDG_CONFIG_HOME=$CONFIG XDG_CACHE_HOME=$WORK/cache-$SUITE HOME=$WORK/home-$SUITE WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland \
        DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS W95_EMAIL_DEBUG=1 "$BUILD/win95email" >>"$WORK/$SUITE-email.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95email)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
}
esaid() { grep -q "email: $1" "$WORK/$SUITE-email.log"; }
ewait() { local i; for i in $(seq 40); do esaid "$1" && return 0; sleep 0.25; done; return 1; }
elast() { grep "email: $1" "$WORK/$SUITE-email.log" | tail -1 | sed 's/.*email: //'; }
mlog() { grep -qF -- "$1" "$MAILDIR/log"; } # (plain text, not a pattern)
ADD_X=610; ADD_Y=278
suite_email() {
    say "email: Email (win95email) with a stand-in mail server and keyring"
    [ -x "$BUILD/win95email" ] || { bad "win95email" "not built"; return; }
    fresh
    start_shell || return
    email_setup
    start_email
    [ "$(windows_of win95email)" -ge 1 ]; expect_true $? "Email opens" "$(tail -3 "$WORK/$SUITE-email.log")"
    away; shot password
    # a wrong one first: asked again, and not kept
    pointer type:wrong key:Return wait:1
    ewait "password asked again"; expect_true $? "a wrong password: it asks again" "$(grep email: "$WORK/$SUITE-email.log" | tail -3)"
    away; shot wrong-password
    pointer type:secret key:Return wait:0.5
    ewait "messages 3"; expect_true $? "the password typed: it logs in and lists the Inbox's 3 messages" "$(grep email: "$WORK/$SUITE-email.log" | tail -4)"
    for _ in $(seq 20); do grep -q '"secret": "secret"' "$MAILDIR/keyring.json" && break; sleep 0.25; done
    grep -q '"secret": "secret"' "$MAILDIR/keyring.json" && grep -q '"account": "t1"' "$MAILDIR/keyring.json" && ! grep -q wrong "$MAILDIR/keyring.json"
    expect_true $? "Remember it: the right one is in the keyring once the server took it (never the wrong one; not a file of Email's)" "$(cat "$MAILDIR/keyring.json")"
    ! grep -rq secret "$CONFIG/wayland95/email.json"; expect_true $? "(and not in Email's settings)" "$(cat "$CONFIG/wayland95/email.json")"
    ewait "folders .*Inbox(2)"; expect_true $? "the folders, with the Inbox's 2 unread" "$(elast folders)"
    elast folders | grep -q "Drafts.*Sent.*Trash.*Junk.*Projects.*Old"; expect_true $? "(Inbox, Drafts, Sent, Trash, Junk, then the rest, Old under Projects)" "$(elast folders)"
    sleep 0.5; away; shot inbox

    # reading: the newest (The report, with an attachment)
    pointer key:Home wait:1
    ewait "shown The report"; expect_true $? "Home opens the newest message" "$(elast shown)"
    mlog "imap: UID FETCH 3 (BODY.PEEK[])" && mlog 'imap: UID STORE 3 +FLAGS.SILENT (\Seen)'
    expect_true $? "(fetched, and marked read on the server)" "$(tail -4 "$MAILDIR/log")"
    away; shot report
    pointer key:Down wait:1
    ewait "shown Spring sale ☀"; expect_true $? "Down: the next (its subject's encoded word decoded)" "$(elast shown)"
    away; shot html

    # Reply (Ctrl+R): To and Subject filled in, the original quoted; Ctrl+Enter sends
    pointer key:ctrl+r wait:1.5
    for _ in $(seq 20); do query list | grep -q "^Re: Spring sale ☀|win95email|" && break; sleep 0.25; done
    query list | grep -q "^Re: Spring sale ☀|win95email|"; expect_true $? "Ctrl+R opens a reply: Re: Spring sale ☀" "$(query list | tr '\n' ' ')"
    away; shot reply
    pointer "type:thanks i will look" key:ctrl+Return wait:1.5
    for _ in $(seq 40); do [ -f "$MAILDIR/sent/1.eml" ] && break; sleep 0.25; done
    grep -q '"to": \["news@shop.example.test"\]' "$MAILDIR/sent/1.json" 2>/dev/null && grep -q "^In-Reply-To: <" "$MAILDIR/sent/1.eml" \
        && grep -q "^thanks i will look" "$MAILDIR/sent/1.eml" && grep -q "^> Hello Tester" "$MAILDIR/sent/1.eml" \
        && grep -q "^Subject: =?UTF-8?B?" "$MAILDIR/sent/1.eml"
    expect_true $? "sent by SMTP: to the sender, In-Reply-To, the text, the original quoted, the subject encoded" "$(cat "$MAILDIR/sent/1.eml" 2>&1 | head -20)"
    for _ in $(seq 20); do mlog "imap: appended to Sent" && break; sleep 0.25; done
    mlog "imap: appended to Sent" && mlog 'imap: UID STORE 2 +FLAGS.SILENT (\Answered)'
    expect_true $? "a copy goes in Sent, and the message is marked answered" "$(tail -4 "$MAILDIR/log")"
    [ "$(windows_of win95email)" = 1 ]; expect_true $? "(and the reply's window closes)" "$(query list | tr '\n' ' ')"

    # a new message (Ctrl+N), with no subject: it asks first
    pointer key:ctrl+n wait:1.5 type:sam key:shift+2 type:example key:period type:test key:ctrl+Return wait:0.6
    away; shot no-subject
    pointer key:Return wait:1.5
    for _ in $(seq 40); do [ -f "$MAILDIR/sent/2.json" ] && break; sleep 0.25; done
    grep -q '"to": \["sam@example.test"\]' "$MAILDIR/sent/2.json" 2>/dev/null && grep -q "^From: Tester <tester@example.test>" "$MAILDIR/sent/2.eml"
    expect_true $? "Ctrl+N, To, Ctrl+Enter: no subject asks first; Yes sends it, from your name and address" "$(cat "$MAILDIR/sent/2.json" 2>&1)"

    # Delete: to Trash
    sleep 0.5
    pointer key:Delete wait:1
    for _ in $(seq 20); do mlog 'imap: UID MOVE 2 "Trash"' && break; sleep 0.25; done
    mlog 'imap: UID MOVE 2 "Trash"' && [ "$(elast messages)" = "messages 2" ]
    expect_true $? "Delete moves it to Trash (MOVE), and it leaves the list" "$(tail -3 "$MAILDIR/log"); $(elast messages)"

    # new mail: Send/Recv (F5) finds it
    printf 'From: Ann <ann@example.test>\r\nTo: tester@example.test\r\nSubject: Hello again\r\nDate: %s\r\n\r\nNew!\r\n' "$(date -R)" >"$MAILDIR/new/1.eml"
    for _ in $(seq 20); do mlog "imap: delivered" && break; sleep 0.25; done
    pointer key:F5 wait:2
    ewait "messages 3"; expect_true $? "F5 (Send/Recv): the new message is listed" "$(elast messages)"
    grep -q "Notifications.*Email\|win95email" "$WORK/$SUITE-shell.log"; expect_true $? "and a notification says new mail came" "$(grep -i notif "$WORK/$SUITE-shell.log" | tail -3)"
    away; shot new-mail

    # Tools > Accounts > Add: an address fills in its provider's servers
    pointer click:166,65 wait:0.4 key:a wait:0.6
    away; shot accounts
    pointer click:$ADD_X,$ADD_Y wait:0.6 click:515,211 "type:someone" key:shift+2 type:gmail key:period type:com wait:0.4
    away; shot add-account
    ewait "servers imap.gmail.com:993 smtp.gmail.com:465"; expect_true $? "Add: a Gmail address fills in Gmail's servers (and says to use an app password)" "$(elast servers)"
    pointer key:Escape wait:0.4 key:Escape wait:0.4

    # IMAP over SSL: a certificate it can't trust is refused; the test's
    # own authority trusted (W95_EMAIL_TEST_CA), it connects
    query close "Inbox - Email"; sleep 1
    python3 -c 'import json,sys; p=sys.argv[1]; c=json.load(open(p)); a=c["accounts"][0]; a["imapPort"]=int(sys.argv[2]); a["imapSecurity"]="ssl"; json.dump(c, open(p, "w"))' "$CONFIG/wayland95/email.json" $((IMAP_PORT + 2))
    grep -q '"imapSecurity": "ssl"' "$CONFIG/wayland95/email.json" || bad "(the account changed to SSL)" "$(cat "$CONFIG/wayland95/email.json")"
    : >"$WORK/$SUITE-email.log"
    start_email
    ewait "status .*certificate"; expect_true $? "SSL to a server whose certificate isn't trusted: refused, and it says why" "$(grep email: "$WORK/$SUITE-email.log" | tail -3)"
    ! mlog "imaps: LOGIN"; expect_true $? "(the password never sent)" "$(grep imaps "$MAILDIR/log" | head -3)"
    away; shot untrusted
    query close "Inbox - Email"; sleep 1
    : >"$WORK/$SUITE-email.log"
    W95_EMAIL_TEST_CA=$MAILDIR/cert.pem start_email
    ewait "messages 3"; mlog "imaps: LOGIN"
    expect_true $? "trusted: it logs in over SSL (the password from the keyring) and lists the Inbox" "$(grep email: "$WORK/$SUITE-email.log" | tail -3); $(grep imaps "$MAILDIR/log" | head -3)"
}

# --- run -------------------------------------------------------------------
# --------------------------------------------------------------- web
web_setup() {
    WEBDIR=$WORK/web-$SUITE; rm -rf "$WEBDIR"; mkdir -p "$WEBDIR"
    WEB_PORT=$((21000 + $$ % 20000))
    python3 -I "$HERE/fakes/webserver.py" "$WEBDIR" $WEB_PORT &
    PIDS+=($!)
    # (and the keyring's stand-in, for saved passwords)
    DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS python3 -I "$HERE/fakes/secrets.py" "$WEBDIR/secrets.log" "$WEBDIR/keyring.json" &
    PIDS+=($!)
    for _ in $(seq 50); do grep -q "web: ready" "$WEBDIR/log" 2>/dev/null && grep -q "secrets: ready" "$WEBDIR/secrets.log" 2>/dev/null && break; sleep 0.1; done
    HOME_URL=http://127.0.0.1:$WEB_PORT/
    mkdir -p "$CONFIG/wayland95" "$WORK/home-$SUITE"
    cat >"$CONFIG/wayland95/web.json" <<JSON
{"homePage": "$HOME_URL", "searchEngine": "duckduckgo", "searchUrl": "${HOME_URL}search?q=%s"}
JSON
}
start_web() { # [URL...]
    XDG_CONFIG_HOME=$CONFIG XDG_CACHE_HOME=$WORK/cache-$SUITE XDG_DATA_HOME=$WORK/data-$SUITE HOME=$WORK/home-$SUITE \
        WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS W95_WEB_DEBUG=1 \
        "$BUILD/win95web" "$@" >>"$WORK/$SUITE-web.log" 2>&1 &
    PIDS+=($!)
}
wsaid() { grep -q "web: $1" "$WORK/$SUITE-web.log"; }
wwait() { local i; for i in $(seq ${2:-40}); do wsaid "$1" && return 0; sleep 0.25; done; return 1; }
wlast() { grep "web: $1" "$WORK/$SUITE-web.log" | tail -1 | sed 's/.*web: //'; }
slog() { grep -qF -- "web: $1" "$WEBDIR/log"; } # (the server's log)
# (the page's top left on the screen: the window's client area at 43,55,
# the page 2,72 into it; the test page's things, from there)
PX=45; PY=127
wclick() { pointer click:$((PX + $1)),$((PY + $2)) wait:${3:-1}; }
suite_web() {
    say "web: Web Browser (win95web, Chromium) with a stand-in web server"
    [ -x "$BUILD/win95web" ] || { bad "win95web" "not built"; return; }
    fresh
    start_shell || return
    web_setup
    start_web
    for _ in $(seq 60); do [ "$(windows_of win95web)" -ge 1 ] && break; sleep 0.25; done
    wwait "loaded $HOME_URL Test Home"; expect_true $? "Web Browser opens its home page (Chromium draws it)" "$(tail -5 "$WORK/$SUITE-web.log")"
    query list | grep -q "^Test Home - Web Browser|win95web|"; expect_true $? "(its title is the page's)" "$(query list | tr '\n' ' ')"
    sleep 1; away; shot home

    # a link, then Back (Alt+Left). (Chromium may not take clicks for a
    # moment after its first page, on a busy machine: tried again then)
    for _ in 1 2 3; do
        wclick 60 153 1.5
        wsaid "loaded ${HOME_URL}two.html Page Two" && break
    done
    wwait "loaded ${HOME_URL}two.html Page Two"; expect_true $? "a link: Page Two" "$(wlast loaded)"
    pointer key:alt+Left wait:1
    [ "$(wlast loaded)" = "loaded $HOME_URL Test Home" ]; expect_true $? "Alt+Left goes back" "$(wlast loaded)"

    # a link that opens a new tab (target=_blank); Ctrl+W closes it
    wclick 60 191 1.5
    wwait "tabs 2" && wwait "loaded ${HOME_URL}two.html?from=newtab Page Two"
    expect_true $? "a target=_blank link opens in a new tab" "$(grep web: "$WORK/$SUITE-web.log" | tail -3)"
    away; shot new-tab
    pointer key:ctrl+w wait:1
    [ "$(wlast tabs)" = "tabs 1" ]; expect_true $? "Ctrl+W closes the tab" "$(wlast tabs)"

    # the page's alert(), confirm() and prompt(): the desktop's message boxes
    wclick 24 229
    wwait "alert Hello from the page"; expect_true $? "alert(): a message box" "$(wlast alert)"
    away; shot alert
    pointer key:Return wait:0.6
    wclick 88 229
    wwait "confirm Are you sure"; pointer key:Return wait:0.8
    wwait "title confirmed"; expect_true $? "confirm(): OK answers true" "$(wlast title)"
    wclick 88 229; pointer key:Escape wait:0.8
    wwait "title not confirmed"; expect_true $? "(and Escape, Cancel: false)" "$(wlast title)"
    wclick 163 229
    wwait "prompt Your name"; away; shot prompt
    pointer type:sam key:Return wait:0.8
    wwait "title name: sam"; expect_true $? "prompt(): its text box, with what's typed given back" "$(wlast title)"

    # a site asking to show notifications: asked; Allow, and they're the desktop's
    wclick 230 229
    wwait "permission http://127.0.0.1:$WEB_PORT show notifications"; expect_true $? "a site wanting notifications is asked about" "$(wlast permission)"
    away; shot permission
    pointer key:Return wait:1.5
    wwait "title permission granted"; expect_true $? "Allow grants it" "$(wlast title)"
    for _ in $(seq 20); do grep -q "Notifications: 1 from Web Browser shown" "$WORK/$SUITE-shell.log" && break; sleep 0.25; done
    grep -q "Notifications: 1 from Web Browser shown" "$WORK/$SUITE-shell.log"; expect_true $? "and the page's notification shows on the desktop" "$(grep -i notif "$WORK/$SUITE-shell.log" | tail -3)"
    away; shot notification

    # the address bar: words are a search; a name is a site
    pointer key:ctrl+l "type:hello world" key:Return wait:1.5
    slog "search hello world" && wwait "loaded ${HOME_URL}search?q=hello world Search: hello world"
    expect_true $? "words in the address bar search (with the chosen search engine)" "$(tail -2 "$WEBDIR/log"); $(wlast loaded)"
    away; shot search
    pointer key:ctrl+l type:127 key:period type:0 key:period type:0 key:period type:1 key:shift+semicolon type:$WEB_PORT key:slash type:two key:period type:html key:Return wait:1.5
    wwait "loaded http://127.0.0.1:$WEB_PORT/two.html Page Two"; expect_true $? "127.0.0.1:PORT/two.html: the site (http, being local)" "$(wlast loaded)"

    # find on the page (Ctrl+F)
    pointer key:ctrl+f type:needle wait:1
    wwait "find 3"; expect_true $? "Ctrl+F finds the 3 needles" "$(wlast find)"
    away; shot find
    pointer key:Escape wait:0.5

    # favorites (Ctrl+D) and history
    pointer key:ctrl+d wait:0.6
    away; shot add-favorite
    pointer key:Return wait:0.5
    for _ in $(seq 20); do grep -q '"url": "http://127.0.0.1:'$WEB_PORT'/two.html"' "$CONFIG/wayland95/web.json" && break; sleep 0.25; done
    grep -q '"title": "Page Two"' "$CONFIG/wayland95/web.json"; expect_true $? "Ctrl+D adds it to Favorites" "$(cat "$CONFIG/wayland95/web.json")"
    pointer click:205,65 wait:0.6
    away; shot favorites-menu
    pointer key:Escape wait:0.4
    grep -q '"title":"Test Home"' "$WORK/data-$SUITE/wayland95/web-history.json" 2>/dev/null && grep -q "search?q=hello" "$WORK/data-$SUITE/wayland95/web-history.json"
    expect_true $? "the pages visited are in History" "$(head -c 400 "$WORK/data-$SUITE/wayland95/web-history.json" 2>&1)"
    pointer key:ctrl+h wait:0.8
    away; shot history
    pointer key:Escape wait:0.4

    # the address bar suggests from history while typing
    pointer key:ctrl+l type:two wait:0.8
    away; shot suggestions
    pointer key:Escape wait:0.4

    # a download: to Downloads, with the Downloads window
    pointer key:alt+Home wait:1.5
    wclick 56 431 2
    for _ in $(seq 40); do [ -s "$WORK/home-$SUITE/Downloads/notes.txt" ] && break; sleep 0.25; done
    [ "$(wc -c <"$WORK/home-$SUITE/Downloads/notes.txt" 2>/dev/null)" = 2800 ]; expect_true $? "a download is saved in Downloads" "$(ls -la "$WORK/home-$SUITE/Downloads" 2>&1)"
    query list | grep -q "^Downloads|win95web|"; expect_true $? "and the Downloads window shows it" "$(query list | tr '\n' ' ')"
    sleep 0.5; away; shot downloads
    pointer key:Escape wait:0.6

    # a page that wants a user name and password
    pointer click:600,40 wait:0.4
    wclick 183 431 1.5
    wwait "loaded ${HOME_URL}secret/" 4 ; slog "auth asked"; expect_true $? "a private page: the site asks for a name and password" "$(tail -2 "$WEBDIR/log")"
    away; shot password
    pointer type:tester key:Return type:opensesame wait:0.3
    away; shot password-typed
    pointer key:Return wait:1.5
    wwait "loaded ${HOME_URL}secret/ Private Page"; slog "auth ok"
    expect_true $? "they're sent, and the page opens" "$(tail -2 "$WEBDIR/log"); $(wlast loaded)"

    # the context menu on a link
    pointer key:alt+Home wait:1.5
    pointer click:$((PX + 60)),$((PY + 153)),right wait:0.6
    away; shot link-menu
    pointer key:t wait:1.5
    wwait "link in new tab ${HOME_URL}two.html" && [ "$(wlast tabs)" = "tabs 2" ]
    expect_true $? "a link's menu: Open Link in New Tab (behind this one)" "$(wlast link); $(wlast tabs)"
    pointer key:ctrl+Tab wait:0.6 key:ctrl+w wait:0.6
    [ "$(wlast tabs)" = "tabs 1" ] && query list | grep -q "^Test Home - Web Browser|"
    expect_true $? "Ctrl+Tab goes to it; Ctrl+W closes it, back to the first" "$(wlast tabs); $(query list | tr '\n' ' ')"

    # zoom
    pointer key:ctrl+equal wait:0.5 key:ctrl+equal wait:0.5
    [ "$(wlast zoom)" = "zoom 120" ]; expect_true $? "Ctrl+= zooms in (120%)" "$(wlast zoom)"
    away; shot zoom
    pointer key:ctrl+0 wait:0.5

    # `win95web URL` again: a new tab here (one browser at a time)
    start_web "${HOME_URL}two.html?again"
    wwait "opened from outside ${HOME_URL}two.html?again" && wwait "loaded ${HOME_URL}two.html?again Page Two"
    expect_true $? "another win95web URL opens in this browser's window" "$(grep web: "$WORK/$SUITE-web.log" | tail -3)"
    sleep 1
    [ "$(pgrep -fc "$BUILD/win95web")" = 1 ] && [ "$(windows_of win95web)" = 1 ]
    expect_true $? "(and the second one goes: one browser)" "$(pgrep -fa "$BUILD/win95web"; query list | tr '\n' ' ')"
    away; shot again

    # Clear Browsing Data: history and the cache now; cookies at the next start
    STORE=$WORK/data-$SUITE/win95-wayland/win95web/QtWebEngine/win95web
    grep -q visited "$STORE/Cookies"; expect_true $? "(the site's cookie is kept)" "$(ls "$STORE" 2>&1 | tr '\n' ' ')"
    pointer click:255,65 wait:0.5 key:c wait:0.8
    away; shot clear
    pointer click:$CLEAR_COOKIES wait:0.3 click:$CLEAR_BUTTON wait:0.8
    wwait "cleared history cache cookies"; expect_true $? "Clear Browsing Data: history, cache and cookies" "$(wlast cleared)"
    away; shot cleared
    grep -q '"forgetCookies"' "$CONFIG/wayland95/web.json" && [ "$(tr -d ' \n' <"$WORK/data-$SUITE/wayland95/web-history.json")" = "[]" ]
    expect_true $? "(history emptied; the cookies to go next time)" "$(cat "$CONFIG/wayland95/web.json")"
    pointer key:Return wait:0.4 key:alt+F4 wait:2
    for _ in $(seq 20); do pgrep -f "$BUILD/win95web" >/dev/null || break; sleep 0.25; done
    start_web about:blank
    for _ in $(seq 40); do [ "$(windows_of win95web)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    ! grep -qs visited "$STORE/Cookies" && ! grep -q '"forgetCookies"' "$CONFIG/wayland95/web.json"
    expect_true $? "started again: the cookies are gone" "$(ls "$STORE" 2>&1 | tr '\n' ' '); $(cat "$CONFIG/wayland95/web.json")"

    web_passwords
    web_private
}
# typing a web address (w95input types letters, digits and spaces only)
wtype_url() {
    local s=$1 out=() c i
    for ((i = 0; i < ${#s}; i++)); do
        c=${s:i:1}
        case $c in
        [a-z0-9]) out+=("type:$c") ;;
        .) out+=(key:period) ;; :) out+=(key:shift+semicolon) ;; /) out+=(key:slash) ;;
        \?) out+=(key:shift+slash) ;; =) out+=(key:equal) ;; -) out+=(key:minus) ;;
        esac
    done
    pointer key:ctrl+l "${out[@]}" key:Return wait:1.5
}
# (the login page's fields, in wclick's terms: the page's top is 56 below PY)
LOGIN_USER="120 91"; LOGIN_PASS="120 141"; LOGIN_SIGNIN="120 191"
OFFER_SAVE=733,273; OFFER_NEVER=839,273; OFFER_LATER=945,273
web_passwords() {
    local origin=http://127.0.0.1:$WEB_PORT n
    # a login sent: offered for saving; Save keeps it in the keyring
    start_web "${HOME_URL}login.html"
    wwait "loaded ${HOME_URL}login.html Sign In"; sleep 1
    ! wsaid "title Sign In (browser visible)"; expect_true $? "(the page's own scripts can't see the password script or its way to the browser)" "$(wlast "title Sign")"
    wclick $LOGIN_USER 0.4; pointer type:tester key:Tab type:opensesame key:Return wait:1.5
    wwait "login sent $origin tester new" && slog "POST /login tester ok"
    expect_true $? "a login sent: Save the password? is offered" "$(wlast "login sent"); $(tail -1 "$WEBDIR/log")"
    away; shot save-offer
    pointer click:$OFFER_SAVE wait:0.8
    for _ in $(seq 20); do grep -q opensesame "$WEBDIR/keyring.json" && break; sleep 0.25; done
    grep -q '"secret": "opensesame"' "$WEBDIR/keyring.json" && grep -q "\"origin\": \"$origin\"" "$WEBDIR/keyring.json" \
        && grep -q '"application": "wayland95-web"' "$WEBDIR/keyring.json"
    expect_true $? "Save: the password is in the keyring, for this site and user name" "$(cat "$WEBDIR/keyring.json")"
    LOGINS=$WORK/data-$SUITE/wayland95/web-logins.json
    grep -q "$origin" "$LOGINS" && grep -q '"tester"' "$LOGINS" && ! grep -rq opensesame "$WORK/data-$SUITE/wayland95" "$CONFIG/wayland95"
    expect_true $? "(the browser's own files have the site and user name, never the password)" "$(cat "$LOGINS" 2>&1)"

    # back on the page: clicking the user name fills both in
    start_web "${HOME_URL}login.html"
    wwait "tabs 2"; sleep 1.5
    wclick $LOGIN_USER 1
    wwait "filled $origin tester"; expect_true $? "clicking the login field fills in the saved login" "$(wlast filled)"
    away; shot filled
    wclick $LOGIN_SIGNIN 1.5
    [ "$(grep -c "POST /login tester ok" "$WEBDIR/log")" = 2 ] && wwait "login sent $origin tester same"
    expect_true $? "and it signs in (not offered again: it's the same)" "$(tail -2 "$WEBDIR/log"); $(wlast "login sent")"

    # another site (localhost is not 127.0.0.1): nothing filled; Never for This Site
    wtype_url "localhost:$WEB_PORT/login.html"
    wwait "loaded http://localhost:$WEB_PORT/login.html Sign In"; sleep 0.5
    n=$(grep -c "web: filled" "$WORK/$SUITE-web.log")
    wclick $LOGIN_USER 1.2
    [ "$(grep -c "web: filled" "$WORK/$SUITE-web.log")" = "$n" ]; expect_true $? "another site's login field: nothing filled (logins stay with their site)" "$(wlast filled)"
    pointer type:tester key:Tab type:other key:Return wait:1.5
    wwait "login sent http://localhost:$WEB_PORT tester new"; expect_true $? "(its login is offered)" "$(wlast "login sent")"
    pointer click:$OFFER_NEVER wait:0.6
    grep -q "\"http://localhost:$WEB_PORT\"" "$CONFIG/wayland95/web.json" && ! grep -q '"secret": "other"' "$WEBDIR/keyring.json"
    expect_true $? "Never for This Site: not saved, and remembered" "$(cat "$CONFIG/wayland95/web.json")"
    pointer key:alt+Left wait:1.5
    wclick $LOGIN_USER 0.4; pointer type:tester key:Tab type:other key:Return wait:1.5
    [ "$(grep -c "login sent http://localhost" "$WORK/$SUITE-web.log")" = 1 ]; expect_true $? "(so it isn't offered again)" "$(grep "login sent" "$WORK/$SUITE-web.log")"

    # Tools > Saved Passwords: listed; Show; Delete
    pointer click:255,65 wait:0.5 key:p wait:0.8
    away; shot saved-passwords
    pointer click:$PW_SHOW wait:0.8
    away; shot saved-shown
    pointer click:$PW_DELETE wait:0.8
    for _ in $(seq 20); do grep -q opensesame "$WEBDIR/keyring.json" || break; sleep 0.25; done
    ! grep -q opensesame "$WEBDIR/keyring.json" && ! grep -q tester "$LOGINS"
    expect_true $? "Saved Passwords: Delete takes it out of the keyring and the list" "$(cat "$WEBDIR/keyring.json"); $(cat "$LOGINS")"
    pointer key:Escape wait:0.4
}
PW_SHOW=709,315; PW_DELETE=709,373
web_private() {
    local origin=http://127.0.0.1:$WEB_PORT
    # a normal window's cookie first
    wtype_url "127.0.0.1:$WEB_PORT/cookies"
    wtype_url "127.0.0.1:$WEB_PORT/cookies"
    wwait "title cookies: seen=yes"; expect_true $? "(a normal window keeps a site's cookie)" "$(wlast "title cookies")"
    # Ctrl+Shift+N: a private window
    pointer key:ctrl+shift+n wait:2
    for _ in $(seq 20); do query list | grep -q "Web Browser (Private)|win95web|" && break; sleep 0.25; done
    query list | grep -q "^Test Home - Web Browser (Private)|win95web|" && wsaid "ready private"
    expect_true $? "Ctrl+Shift+N opens a private window (it says so)" "$(query list | tr '\n' ' ')"
    away; shot private
    wtype_url "127.0.0.1:$WEB_PORT/cookies?private"
    wwait "title cookies: visited=yes"; expect_true $? "a private window has cookies of its own (not the normal window's)" "$(wlast "title cookies")"
    ! grep -q "private" "$WORK/data-$SUITE/wayland95/web-history.json"; expect_true $? "and what it visits isn't in History" "$(head -c 300 "$WORK/data-$SUITE/wayland95/web-history.json")"
    # a login sent in a private window: not offered for saving
    n=$(grep -c "login sent" "$WORK/$SUITE-web.log"); m=$(grep -c "POST /login tester ok" "$WEBDIR/log")
    wtype_url "127.0.0.1:$WEB_PORT/login.html"
    # (30,30 on from the first there's no room: the private window is put
    # back at the top left, 10 left of the first and level with it)
    PX=$((PX - 10)) wclick $LOGIN_USER 0.4
    pointer type:tester key:Tab type:opensesame key:Return wait:1.5
    [ "$(grep -c "POST /login tester ok" "$WEBDIR/log")" = $((m + 1)) ] && [ "$(grep -c "login sent" "$WORK/$SUITE-web.log")" = "$n" ] \
        && ! grep -q opensesame "$WEBDIR/keyring.json"
    expect_true $? "a login in a private window isn't offered for saving" "$(grep "login sent" "$WORK/$SUITE-web.log" | tail -2)"
    # closed, and opened again: a new session (its cookies gone)
    pointer key:alt+F4 wait:1.5
    for _ in $(seq 20); do [ "$(windows_of win95web)" = 1 ] && break; sleep 0.25; done
    pointer key:ctrl+shift+n wait:2
    wtype_url "127.0.0.1:$WEB_PORT/cookies?again"
    wwait "title cookies: visited=yes" && [ "$(grep -c "title cookies: visited=yes" "$WORK/$SUITE-web.log")" = 2 ]
    # (the private home page set visited=yes again, but seen=yes from before is gone)
    ! wsaid "title cookies: visited=yes; seen=yes"
    expect_true $? "closed and opened again: its cookies from before are gone" "$(grep "title cookies" "$WORK/$SUITE-web.log")"
}
CLEAR_COOKIES=378,436; CLEAR_BUTTON=561,460

# --- Control Panel > Services: MySQL (MariaDB) and SQLite ------------------------------
# Stand-ins (tests/fakes-services): dpkg-query says what's installed,
# systemctl what runs, pkexec records what the root helper would be asked
# (and never runs it: tests/services/run.sh tests the helper itself), and
# mariadb plays the server for the user's own queries. SQLite's files are
# real, in the test's home.
start_services_applet() {
    FS=$WORK/services-$SUITE; rm -rf "$FS"; mkdir -p "$FS"
    printf '%s\n' mariadb-server sqlite3 nginx >"$FS/installed"; printf '%s\n' mariadb.service nginx.service >"$FS/active"
    PATH=$HERE/fakes-services:$PATH W95_FAKE_SERVICES=$FS HOME=$WORK/home-$SUITE XDG_DATA_HOME=$WORK/data-$SUITE \
        XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_SERVICES_DEBUG=1 "$BUILD/win95control" --applet services >>"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
}
svsaid() { grep -qF -- "services: $1" "$WORK/$SUITE-control.log"; }
svwait() { local i; for i in $(seq 40); do svsaid "$1" && return 0; sleep 0.25; done; return 1; }
fslog() { grep -qF -- "$1" "$FS/log"; }
# (the property sheets open at 73,85; their tabs, buttons and lists)
SV_ROW_MYSQL=150,206; SV_ROW_NGINX=150,226; SV_ROW_SAMBA=150,246; SV_ROW_SQLITE=150,326; SV_TAB1=108,103; SV_TAB2=170,103; SV_APPLY=433,496; SV_CANCEL=352,496
MY_ALL=111,234; MY_CREATE=217,237; MY_ROW2=200,174; MY_NEW=228,342; MY_DELETE=309,342; MY_PASSWORD=167,374
SQ_ROW1=200,162; SQ_ROW2=200,182; SQ_NEW=194,357; SQ_TRASH=403,357
suite_dbservices() {
    say "dbservices: Control Panel > Services: MySQL (MariaDB) and SQLite, with stand-ins"
    local me shopsum db=$WORK/home-$SUITE/Databases
    me=$(id -un)
    fresh
    start_shell || return
    mkdir -p "$db"
    python3 -I "$HERE/fakes-services/make-shop-db.py" "$db/shop.db"
    : >"$db/empty.db"; echo hello >"$db/notes.txt"
    shopsum=$(md5sum <"$db/shop.db")
    start_services_applet
    svwait "mysql Running" && svwait "sqlite Installed"
    expect_true $? "Services lists MySQL (MariaDB) and SQLite (installed, running)" "$(grep services: "$WORK/$SUITE-control.log" | tail -7)"
    away; shot list

    # MySQL: General
    pointer click:$SV_ROW_MYSQL wait:0.4 key:Return wait:2
    query list | grep -q "^MySQL Properties|win95control|"; expect_true $? "its Settings: MySQL Properties" "$(query list | tr '\n' ' ')"
    away; shot mysql-general
    pointer click:$MY_ALL wait:0.3 click:$SV_APPLY wait:1
    fslog "helper my-config" && fslog "< listen=all" && fslog "< port=3306" && fslog "< max_connections=151"
    expect_true $? "other computers allowed, Apply: the helper's my-config (as an administrator)" "$(cat "$FS/log")"

    # MySQL: Databases (no account; Create My Account; new; delete; password)
    pointer click:$SV_TAB2 wait:1.5
    away; shot mysql-no-account
    pointer click:$MY_CREATE wait:1.5
    fslog "helper my-role $me" && ! fslog "helper my-role $me admin"
    expect_true $? "no account yet: Create My Account asks the helper (my-role, not an administrator)" "$(cat "$FS/log")"
    away; shot mysql-databases
    pointer click:$MY_NEW wait:0.8
    away; shot mysql-new
    pointer type:shop key:Return wait:1.2
    [ -e "$FS/dbs/${me}_shop" ] && grep -qF "CREATE DATABASE \`${me}_shop\`;" "$FS/mariadb.log"
    expect_true $? "New: named ${me}_... to begin with; CREATE DATABASE as the user" "$(ls "$FS/dbs"); $(tail -3 "$FS/mariadb.log")"
    pointer click:$MY_ROW2 wait:0.3 click:$MY_DELETE wait:0.6
    away; shot mysql-delete
    pointer key:Return wait:1.2
    [ ! -e "$FS/dbs/${me}_shop" ] && grep -qF "DROP DATABASE \`${me}_shop\`;" "$FS/mariadb.log"
    expect_true $? "Delete, Yes: DROP DATABASE" "$(ls "$FS/dbs"); $(tail -2 "$FS/mariadb.log")"
    pointer click:$MY_PASSWORD wait:0.8 type:sesame key:Return type:sesame wait:0.3
    away; shot mysql-password
    pointer key:Return wait:1.2
    fslog "helper my-password $me" && grep -A1 "helper my-password" "$FS/log" | grep -qx "  < sesame"
    expect_true $? "Set Network Password: the helper gets it on its standard input (not an argument)" "$(cat "$FS/log")"
    pointer key:Return wait:0.4 click:$SV_CANCEL wait:1

    # SQLite: the files in ~/Databases, what's in them; New; Recycle Bin
    pointer click:$SV_ROW_SQLITE wait:0.4 key:Return wait:2
    query list | grep -q "^SQLite Properties|win95control|"; expect_true $? "SQLite's Settings: SQLite Properties" "$(query list | tr '\n' ' ')"
    away; shot sqlite-general
    pointer click:$SV_TAB2 wait:1
    svwait "sqlite files empty.db shop.db"; expect_true $? "Databases: the SQLite files in ~/Databases (not other files)" "$(grep "sqlite files" "$WORK/$SUITE-control.log" | tail -1)"
    pointer click:$SQ_ROW2 wait:0.8
    svwait "sqlite info shop.db customers=3 orders=2 recent=view"; expect_true $? "what's in one: its tables with their rows, and views" "$(grep "sqlite info" "$WORK/$SUITE-control.log" | tail -1)"
    away; shot sqlite-databases
    [ "$(md5sum <"$db/shop.db")" = "$shopsum" ] && [ ! -e "$db/shop.db-journal" ]
    expect_true $? "(looking doesn't change it: opened read-only)" "$(ls "$db")"
    pointer click:$SQ_NEW wait:0.8 type:inventory wait:0.3
    away; shot sqlite-new
    pointer key:Return wait:1
    head -c 15 "$db/inventory.db" 2>/dev/null | grep -q "SQLite format 3" && svwait "sqlite files empty.db inventory.db shop.db"
    expect_true $? "New: inventory.db, a real (empty) SQLite database, listed" "$(ls -la "$db")"
    svwait "sqlite info inventory.db"
    pointer click:$SQ_TRASH wait:0.6
    away; shot sqlite-trash
    pointer key:Return wait:1
    away; shot sqlite-trashed
    [ ! -e "$db/inventory.db" ] && [ -e "$WORK/data-$SUITE/Trash/files/inventory.db" ] \
        && grep -q "^Path=$db/inventory.db$" "$WORK/data-$SUITE/Trash/info/inventory.db.trashinfo"
    expect_true $? "Move to Recycle Bin: it's in the Recycle Bin (to be put back from), not deleted" "$(find "$WORK/data-$SUITE" 2>&1)"
}

# Control Panel > Passwords > Log On: the login screen. The real root helper
# runs, as a scratch copy working on a scratch /etc and /usr/share/sddm
# (tests/services/run.sh --setup), through tests/services' stand-in pkexec:
# nothing of this computer's is changed. The "other" theme is a stand-in
# Breeze chosen by KDE's kde_settings.conf, as on a computer with Plasma.
start_logon_applet() {
    LR=$(bash "$HERE/services/run.sh" --setup | sed -n 's/^export W95_FAKE_ROOT=//p')
    # (never on: with no scratch folder these paths would be this computer's own)
    [ -n "$LR" ] && [ -x "$LR/helper" ] || { bad "the scratch /etc" "tests/services/run.sh --setup made none"; return 1; }
    mkdir -p "$LR/usr/share/sddm/themes/breeze" "$LR/etc/sddm.conf.d" "$LR/etc/systemd/system"
    cp -r "$REPO/sddm/wayland95" "$LR/usr/share/sddm/themes/"
    printf '[SddmGreeterTheme]\nName=Breeze\nScreenshot=preview.png\n' >"$LR/usr/share/sddm/themes/breeze/metadata.desktop"
    printf '[Theme]\nCurrent=breeze\n' >"$LR/etc/sddm.conf.d/kde_settings.conf"
    ln -s /usr/lib/systemd/system/sddm.service "$LR/etc/systemd/system/display-manager.service"
    start_logon_applet_again
}
# (the sheet opens at 40,30: its radio buttons, OK and Apply)
LO_OURS=120,177; LO_OTHER=120,199; LO_OK=241,466; LO_APPLY=403,466
start_logon_applet_again() {
    PATH=$HERE/services/fakes:$PATH W95_FAKE_ROOT=$LR HOME=$WORK/home-$SUITE \
        XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95control" --applet passwords --tab 2 >>"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
}
suite_logon() {
    say "logon: Control Panel > Passwords > Log On, with the real helper on a scratch /etc"
    local conf
    fresh
    start_shell || return
    mkdir -p "$WORK/home-$SUITE"
    start_logon_applet || return
    conf=$LR/etc/sddm.conf.d/wayland95.conf
    query list | grep -q "^Passwords Properties|win95control|"; expect_true $? "Passwords Properties opens" "$(query list | tr '\n' ' ')"
    away; shot other
    [ ! -e "$conf" ]; expect_true $? "(nothing written by just looking)" "$(ls "$LR/etc/sddm.conf.d")"

    # Wayland 95's, Apply: the helper writes /etc/sddm.conf.d/wayland95.conf
    pointer click:$LO_OURS wait:0.5
    away; shot chosen
    pointer click:$LO_APPLY wait:2
    grep -qx 'Current=wayland95' "$conf" 2>/dev/null && [ -e "$LR/etc/sddm.conf.d/kde_settings.conf" ]
    expect_true $? "Wayland 95's, Apply: the helper chooses it in sddm.conf.d (KDE's file left alone)" "$(cat "$conf" 2>&1)"
    away; shot ours

    # back to the computer's own with OK: the window waits for the helper
    pointer click:$LO_OTHER wait:0.5 click:$LO_OK wait:2.5
    [ ! -e "$conf" ]; expect_true $? "the computer's own, OK: our file is removed" "$(ls "$LR/etc/sddm.conf.d")"
    [ "$(windows_of win95control)" -eq 0 ]; expect_true $? "(and the window closes once that's done)" "$(query list | tr '\n' ' ')"

    # its look: Display > Appearance > Log-on Screen..., for the skin chosen there
    local user=$LR/usr/share/sddm/themes/wayland95/theme.conf.user
    mkdir -p "$LR/usr/share/sddm/themes/wayland95/home-panel"
    grep '^[^#]' "$REPO/sddm/assets.txt" | while read -r f; do cp "$REPO/skins/$f" "$LR/usr/share/sddm/themes/wayland95/home-panel/"; done
    PATH=$HERE/services/fakes:$PATH W95_FAKE_ROOT=$LR HOME=$WORK/home-$SUITE \
        XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95control" --applet display --tab 2 >>"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # the Skin list's second: Home Panel; Apply
    pointer click:250,273 wait:0.5 click:200,314 wait:0.5 click:403,466 wait:1.5
    grep -qx "Skin=home-panel" "$CONFIG/wayland95/settings.ini" && [ ! -e "$user" ]
    expect_true $? "Home Panel applied to the desktop: the log-on screen is left alone" "$(cat "$user" 2>&1)"
    pointer click:380,278 wait:0.8; away; shot look-asks
    pointer key:Tab key:Return wait:1
    [ ! -e "$user" ]; expect_true $? "Log-on Screen..., No: nothing changes" "$(cat "$user" 2>&1)"
    pointer click:380,278 wait:0.8 key:Return wait:2; away; shot look-done
    grep -qx "skin=home-panel" "$user" 2>/dev/null
    expect_true $? "Log-on Screen..., Yes: the helper gives it that look" "$(cat "$user" 2>&1; tail -3 "$WORK/$SUITE-control.log")"
    pointer key:Return wait:0.5; query close "Display Properties"; sleep 0.8

    # /etc/sddm.conf comes last and wins: the tab says so
    printf '[Theme]\nCurrent=wayland95\n' >"$conf"
    printf '[Theme]\nCurrent=breeze\n' >"$LR/etc/sddm.conf"
    start_logon_applet_again
    away; shot overridden
    rm -rf "$LR"
}

# The login screen itself (sddm/wayland95): SDDM's own greeter in its test
# mode (it logs nobody in), in a window here, with a copy of the theme.
login_theme() { # NAME [theme.conf.user LINES]: a copy as it's installed
    LTHEME=$WORK/logintheme-$1
    rm -rf "$LTHEME"; cp -r "$REPO/sddm/wayland95" "$LTHEME"; mkdir -p "$LTHEME/home-panel"
    grep '^[^#]' "$REPO/sddm/assets.txt" | while read -r f; do cp "$REPO/skins/$f" "$LTHEME/home-panel/"; done
    [ -z "${2:-}" ] || printf '%s\n' "$2" >"$LTHEME/theme.conf.user"
}
login_shot() { # NAME: the greeter with $LTHEME, its picture taken
    fresh
    mkdir -p "$WORK/home-login"
    HOME=$WORK/home-login XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland \
        sddm-greeter-qt6 --test-mode --theme "$LTHEME" >"$WORK/$SUITE-$1.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ -n "$(query list)" ] && break; sleep 0.25; done
    sleep 1.5
    # (a user name of the test's own; the password field has the keyboard: a
    # button has it for the picture, as a text cursor blinks)
    pointer key:alt+u wait:0.2 key:ctrl+a type:visitor wait:0.2 key:alt+p type:abcd wait:0.2 key:Tab key:Tab wait:0.4
    away; shot "$1"
}
same_picture() { [ "$(magick "$WORK/$SUITE-$1.png" "$WORK/$SUITE-$2.png" -alpha off -compose difference -composite -format '%[fx:round(maxima*255)]' info:)" -le 3 ]; } # (3: a gradient's rounding)
suite_loginscreen() {
    say "loginscreen: SDDM's greeter with Wayland 95's theme, both looks, and with files missing"
    command -v sddm-greeter-qt6 >/dev/null || { say "(skipped: no sddm-greeter-qt6)"; return; }
    local f
    login_theme plain; login_shot plain
    expect_pixel "as it comes: the Windows 95 look" plain 640 60 008080
    ! grep -E '\.qml:[0-9]+' "$WORK/$SUITE-plain.log"; expect_true $? "(nothing wrong in its QML)" "$(tail -3 "$WORK/$SUITE-plain.log")"
    login_theme panel $'[General]\nskin=home-panel'; login_shot panel
    expect_pixel "skin=home-panel: the dark one" panel 640 60 !008080
    ! grep -E '\.qml:[0-9]+' "$WORK/$SUITE-panel.log"; expect_true $? "(nothing wrong in its QML)" "$(tail -3 "$WORK/$SUITE-panel.log")"
    pointer key:alt+d wait:0.8; away; shot panel-shutdown
    login_theme odd $'[General]\nskin=../../etc'; login_shot odd
    same_picture plain odd; expect_true $? "a skin it doesn't know: Windows 95, the same picture" "$SUITE-odd.png"
    for f in Inter.ttf background.png key.svg start.svg; do
        login_theme "no-$f" $'[General]\nskin=home-panel'; rm "$LTHEME/home-panel/$f"; login_shot "no-$f"
        same_picture plain "no-$f"; expect_true $? "home-panel with $f missing: Windows 95, the same picture" "$SUITE-no-$f.png"
    done
    login_theme broken $'[General]\nskin=home-panel'; echo nonsense >"$LTHEME/home-panel/Inter.ttf"; login_shot broken
    same_picture plain broken; expect_true $? "home-panel with a broken font: Windows 95, the same picture" "$SUITE-broken.png"
    login_theme bare $'[General]\nskin=home-panel'; rm -r "$LTHEME/home-panel"; login_shot bare
    same_picture plain bare; expect_true $? "home-panel with none of its files: Windows 95, the same picture" "$SUITE-bare.png"
}

suite_nginx() {
    say "nginx: Control Panel > Services > nginx Web Server, with stand-ins"
    fresh
    start_shell || return
    mkdir -p "$WORK/home-$SUITE"
    start_services_applet
    svwait "nginx Running"; expect_true $? "Services lists the nginx Web Server (running)" "$(grep services: "$WORK/$SUITE-control.log" | tail -8)"
    away; shot list
    pointer click:$SV_ROW_NGINX wait:0.4 key:Return wait:2
    query list | grep -q "^nginx Properties|win95control|"; expect_true $? "its Settings: nginx Properties" "$(query list | tr '\n' ' ')"
    away; shot general
    # Website: /var/www/html made yours; or ~/Website, with its files listed
    pointer click:$SV_TAB2 wait:1
    away; shot website
    pointer click:$NG_MAKE_YOURS wait:1
    fslog "helper www-own"; expect_true $? "Make It Yours: the helper's www-own" "$(cat "$FS/log")"
    pointer click:$NG_MY_WEBSITE wait:0.6 click:$NG_LIST wait:0.3
    away; shot my-website
    grep -q "It works" "$WORK/home-$SUITE/Website/index.html" 2>/dev/null; expect_true $? "Use my Website folder: ~/Website, with a first page" "$(ls -la "$WORK/home-$SUITE/Website" 2>&1)"
    # General: this computer only; Apply
    pointer click:$SV_TAB1 wait:0.6 click:$NG_LOCAL wait:0.3 click:$SV_APPLY wait:1
    fslog "helper nginx-config" && fslog "< listen=localhost" && fslog "< port=80" && fslog "< root=$WORK/home-$SUITE/Website" && fslog "< autoindex=yes"
    expect_true $? "this computer only, Apply: the helper's nginx-config with that folder, its files listed" "$(cat "$FS/log")"
    away; shot applied
}
NG_LOCAL=111,244; NG_MAKE_YOURS=167,329; NG_MY_WEBSITE=162,183; NG_LIST=95,214
SB_ADD=248,310; SB_ANYONE=124,387; SB_OK=323,429; SB_ROW1=200,153; SB_WORKGROUP=288,220; SB_PASSWORD=156,414

# Control Panel > Services > Samba File Sharing: the real root helper runs,
# as a scratch copy on a scratch /etc (tests/services/run.sh --setup), through
# tests/services' stand-ins (pkexec, systemctl, smbpasswd, testparm); the
# Services list's dpkg-query is tests/fakes-services'. The home is the one
# the stand-in getent gives you there.
start_samba_applet() {
    PATH=$HERE/services/fakes:$HERE/fakes-services:$PATH W95_FAKE_ROOT=$SR W95_FAKE_SERVICES=$FS HOME=$SR/home/user \
        XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_SERVICES_DEBUG=1 "$BUILD/win95control" --applet services >>"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95control)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
}
suite_samba() {
    say "samba: Control Panel > Services > Samba File Sharing, with the real helper on a scratch /etc"
    local ours music=/tmp/w95samba-$$/music
    fresh
    start_shell || return
    SR=$(bash "$HERE/services/run.sh" --setup | sed -n 's/^export W95_FAKE_ROOT=//p')
    # (never on: with no scratch folder these paths would be this computer's own)
    [ -n "$SR" ] && [ -x "$SR/helper" ] || { bad "the scratch /etc" "tests/services/run.sh --setup made none"; return 1; }
    FS=$WORK/services-$SUITE; rm -rf "$FS"; mkdir -p "$FS"; echo samba >"$FS/installed"
    # (a folder of yours whose path w95input can type: no capitals)
    mkdir -p "$SR/etc/samba" "$SR/units" "$SR/active" "$SR/enabled" "$music"
    printf '%s\n' "[global]" "   workgroup = WORKGROUP" "   server string = %h server (Samba, Debian)" \
        "[printers]" "   path = /var/tmp" "   printable = yes" >"$SR/etc/samba/smb.conf"
    for u in smbd nmbd; do : >"$SR/units/$u.service"; : >"$SR/active/$u.service"; : >"$SR/enabled/$u.service"; done
    ours=$SR/etc/samba/wayland95.conf
    start_samba_applet || return
    svwait "samba Running"; expect_true $? "Services lists Samba File Sharing (running)" "$(grep services: "$WORK/$SUITE-control.log" | tail -9)"
    away; shot list
    pointer click:$SV_ROW_SAMBA wait:0.4 key:Return wait:2
    query list | grep -q "^Samba Properties|win95control|"; expect_true $? "its Settings: Samba Properties" "$(query list | tr '\n' ' ')"
    svwait 'samba WORKGROUP "%h server (Samba, Debian)" shares'
    expect_true $? "(it shows smb.conf's workgroup and description)" "$(grep "services: samba" "$WORK/$SUITE-control.log" | tail -1)"
    away; shot general
    pointer click:$SV_TAB2 wait:1
    away; shot shares-empty
    pointer click:$SB_ADD wait:0.8
    away; shot add
    # a new share: the folder typed, named after it; anyone, read-only
    pointer type:"$music" wait:0.3 click:$SB_ANYONE wait:0.3
    away; shot add-filled
    pointer click:$SB_OK wait:0.6 click:$SB_ROW1 wait:0.4
    away; shot shares
    [ ! -e "$ours" ]; expect_true $? "(nothing written before Apply)" "$(ls "$SR/etc/samba")"
    # General: the workgroup; Apply: the real helper writes it all
    pointer click:$SV_TAB1 wait:0.6 click:$SB_WORKGROUP wait:0.3 key:ctrl+a type:homenet wait:0.3 click:$SV_APPLY wait:2.5
    grep -qx "   workgroup = homenet" "$ours" 2>/dev/null && grep -qx "\[music\]" "$ours" \
        && grep -qx "   path = $music" "$ours" && grep -qx "   guest ok = yes" "$ours" && grep -qx "   read only = yes" "$ours" \
        && grep -qx "   server string = %h server (Samba, Debian)" "$ours" && grep -qF "include = $ours" "$SR/etc/samba/smb.conf"
    expect_true $? "Apply: the helper shares music (anyone, read-only), with the new workgroup; smb.conf includes it" "$(cat "$ours" 2>&1)"
    grep -q "reload smbd.service" "$SR/log" && grep -q "restart nmbd.service" "$SR/log"
    expect_true $? "(Samba reloaded with them)" "$(cat "$SR/log")"
    away; shot applied
    # Set Password: the helper gets it on its standard input
    pointer click:$SB_PASSWORD wait:0.8 type:sesame key:Return type:sesame wait:0.3
    away; shot password
    pointer key:Return wait:1.5
    [ "$(cat "$SR/smbpasswd.log" 2>/dev/null)" = "smbpasswd -a -s $(id -un)
sesame
sesame
smbpasswd -e $(id -un)" ]
    expect_true $? "Set Password: smbpasswd gets yours on its standard input" "$(cat "$SR/smbpasswd.log" 2>&1)"
    away; shot password-set
    pointer key:Return wait:0.4 click:$SV_CANCEL wait:1
    # opened again: what the helper wrote is what it shows
    pointer click:$SV_ROW_SAMBA wait:0.4 key:Return wait:2
    svwait 'samba homenet "%h server (Samba, Debian)" shares music'
    expect_true $? "opened again: the workgroup and the shared folder, as written" "$(grep "services: samba" "$WORK/$SUITE-control.log" | tail -1)"
    pointer click:$SV_TAB2 wait:0.8 click:$SB_ROW1 wait:0.4
    away; shot reopened
    rm -rf "$SR" "${music%/music}"
}

# --- Wayland Studio (win95studio): design a form, its code, run it, the Data view, make a program ---
# The Studio's window is 1000x680 with its inside at 43,55. A form on the
# canvas starts at 177,199 (ST_FORM); the Properties rows are 18 apart from
# 442; a program the Studio starts opens at 73,85 inside.
stf() { echo "$((177 + $1)),$((199 + $2))"; }          # a point on the form being designed
stprop() { echo "960,$((442 + 18 * $1))"; }            # the Nth property's value
stprop_out() { echo "960,$((386 + 18 * $1))"; }        # the same with the Output pane open (after a run)
stapp() { echo "$((73 + $1)),$((85 + $2))"; }          # a point on the running program's form
# a TYPE in the Toolbox, for `pointer`: scrolled into view and clicked (CLICKS
# times); its place is elements.json's. OUT: the Output pane's open (after a run)
sttool() { # TYPE [CLICKS] [OUT]
    python3 - "$REPO/apps/studio/runtime/elements.json" "$1" "${2:-2}" "${3:-}" <<'PY'
import json, sys
types = [""] + [e["type"] for e in json.load(open(sys.argv[1]))["elements"]]
i, room = types.index(sys.argv[2]), 456 if sys.argv[4] else 580
down = 24 * (i + 1) > room
y = 131 + 24 * i + 12 - (24 * len(types) - room if down else 0)
print(f"move:99,300 wheel:{30 if down else -30} wait:0.7 " + " ".join([f"click:99,{y}"] * int(sys.argv[3])))
PY
}
stjson() { # FORM ELEMENT EXPRESSION(c is the element, f the form): from the saved project
    python3 - "$STHOME/contacts.w95proj" "$1" "$2" "$3" <<'PY' 2>&1
import json, sys
p = json.load(open(sys.argv[1]))
f = [f for f in p["forms"] if f["name"] == sys.argv[2]][0]
c = next((c for c in f["controls"] if c["name"] == sys.argv[3]), None)
print(eval(sys.argv[4]))
PY
}
strows() { sqlite3 "$STHOME/contacts.db" "$1" 2>&1; }
sttable() { # TABLE FIELD EXPRESSION(f is the field): from the saved project
    python3 - "$STHOME/contacts.w95proj" "$1" "$2" "$3" <<'PY' 2>&1
import json, sys
p = json.load(open(sys.argv[1]))
t = [t for t in p["tables"] if t["name"] == sys.argv[2]][0]
f = next((f for f in t["fields"] if f["name"] == sys.argv[3]), None)
print(eval(sys.argv[4]))
PY
}
suite_studio() {
    say "studio: Wayland Studio (win95studio): the form designer, properties, code, Start, the Data view, Make Program"
    [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95apprun" ] || { bad "win95studio" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    cp "$REPO/tests/studio/contacts.w95proj" "$STHOME/"
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        PATH="$HERE/fakes:$PATH" W95_FAKE_LOG=$WORK/$SUITE-fakes.log W95_MARKDOWN_DEBUG=1 \
        "$BUILD/win95studio" "$STHOME/contacts.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    query list | grep -q "^contacts.w95proj - Wayland Studio|win95studio|"
    expect_true $? "the Studio opens a project" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot open
    expect_pixel "the form is on the canvas (its face)" open $(stf 402 302 | tr ',' ' ') c0c0c0
    expect_pixel "with its grid's dots" open $(stf 400 304 | tr ',' ' ') 000000
    expect_pixel "on the designer's white" open 700 620 ffffff
    expect_pixel "its DataGrid drawn as the real one (white inside)" open $(stf 380 100 | tr ',' ' ') ffffff

    # drag an element: it moves by the grid
    drag $(stf 136 212 | tr ',' ' ') $(stf 225 307 | tr ',' ' ')
    away; shot dragged
    expect_pixel "a dragged element is selected (a handle at its corner)" dragged $(stf 184 296 | tr ',' ' ') 000080
    pointer key:ctrl+s wait:0.5
    [ "$(stjson Main saveButton '(c["x"], c["y"])')" = "(184, 296)" ]
    expect_true $? "dragging Save by 89,95 moves it 88,96 (the grid of 8); Ctrl+S saves the project" "$(stjson Main saveButton '(c["x"], c["y"])')"

    # Properties: the selected element's
    pointer click:$(stprop 1) wait:0.3 type:go key:Return wait:0.3 key:ctrl+s wait:0.4
    [ "$(stjson Main saveButton 'c["props"]["text"]')" = go ]
    expect_true $? "Properties: typing a Caption changes the element" "$(stjson Main saveButton 'c["props"]')"
    away; shot caption
    # Undo takes it back
    pointer click:327,94 wait:0.4 key:ctrl+s wait:0.4
    [ "$(stjson Main saveButton 'c["props"]["text"]')" = Save ]
    expect_true $? "Undo puts the Caption back" "$(stjson Main saveButton 'c["props"]')"

    # the Toolbox: double-click puts one in the middle; or drag out where it goes
    pointer $(sttool Button) wait:0.5 key:ctrl+s wait:0.4
    [ "$(stjson Main button1 '(c["type"], c["x"], c["y"], c["width"], c["height"], c["props"]["text"])')" = "('Button', 224, 160, 80, 24, 'Button1')" ]
    expect_true $? "double-clicking Button in the Toolbox adds button1 in the middle of the form" "$(stjson Main button1 c)"
    pointer $(sttool TextBox 1) wait:0.3
    drag $(stf 16 296 | tr ',' ' ') $(stf 121 321 | tr ',' ' ')
    pointer key:ctrl+s wait:0.4
    [ "$(stjson Main textBox1 '(c["type"], c["x"], c["y"], c["width"], c["height"])')" = "('TextBox', 16, 296, 104, 24)" ]
    expect_true $? "TextBox in the Toolbox, then a drag on the form: textBox1 where it was dragged" "$(stjson Main textBox1 c)"
    away; shot added
    # (Name): code calls it by this
    pointer click:$(stprop 0) wait:0.3 type:total key:Return wait:0.3 key:ctrl+s wait:0.4
    [ "$(stjson Main total 'c["type"]')" = TextBox ]; expect_true $? "(Name) renames it" "$(stjson Main total c)"
    pointer click:$(stprop 0) wait:0.3 type:form key:Return wait:0.5
    away; shot badname
    pointer key:Return wait:0.3 key:ctrl+s wait:0.4
    [ "$(stjson Main total 'c["type"]')" = TextBox ]; expect_true $? "a name code already uses (form) is refused" "$(stjson Main form c)"
    # Delete
    pointer click:$(stf 60 308) wait:0.3 key:Delete wait:0.3 key:ctrl+s wait:0.4
    [ "$(stjson Main total c)" = None ]; expect_true $? "Delete removes the selected element" "$(stjson Main total c)"

    # code: double-click an element for its event; what's typed is its handler
    pointer click:$(stf 312 212) click:$(stf 312 212) wait:0.7
    away; shot code
    pointer key:ctrl+a type:db key:period type:insert key:shift+9 type:table key:comma key:space type:record key:shift+0 wait:0.3 key:ctrl+s wait:0.5
    [ "$(stjson Main aboutButton 'c["events"]["clicked"]')" = "db.insert(table, record)" ]
    expect_true $? "double-click About: its clicked code; what's typed there is saved as the event's code" "$(stjson Main aboutButton 'c["events"]')"

    # Start: the project runs as its own program
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of contacts)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    [ "$(windows_of contacts)" -ge 1 ]; expect_true $? "F5 starts the app (its window: Contacts)" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot running
    expect_pixel "the app's form shows its elements (the Name box)" running $(stapp 160 38 | tr ',' ' ') ffffff
    # Save with nothing typed: the table's rules refuse it, and say why
    pointer click:$(stapp 224 308) wait:1
    [ "$(windows_of contacts)" -ge 2 ]; expect_true $? "Save with no Name: a message box (Name is required.)" "$(query list | tr '\n' ' ')"
    away; shot refused
    pointer key:Return wait:0.6
    [ "$(strows 'select count(*) from Contacts')" = 0 ]; expect_true $? "and nothing is written" "$(strows 'select * from Contacts')"
    away; shot marked
    expect_pixel "the Name box is marked (a red frame)" marked $(stapp 162 26 | tr ',' ' ') ff0000
    # the code typed in the Studio runs: About now inserts the form's record
    pointer click:$(stapp 160 38) type:zed wait:0.2 click:$(stapp 312 212) wait:0.8
    [ "$(strows 'select Name, Kind, Active from Contacts')" = "zed|Friend|1" ]
    expect_true $? "typing a Name and pressing About runs the new code: the record is in the database, defaults filled in" "$(strows 'select * from Contacts')"
    away; shot inserted
    query close Contacts; sleep 1
    [ "$(windows_of contacts)" -eq 0 ]; expect_true $? "closing its window ends it" "$(query list | tr '\n' ' ')"

    # the Data Designer: Contacts, then its records
    pointer click:835,232 wait:0.6
    away; shot table
    pointer click:113,143 wait:1
    away; shot data
    pointer click:89,168 wait:0.6
    # a drop-down in the dialog (Kind, F4) opens over it, not behind it: Family, under the pointer, lit
    pointer click:420,443 wait:0.3 key:F4 wait:0.5 move:560,500 wait:0.3
    away; shot record-dropdown
    expect_pixel "a list in the New Record dialog (Kind) opens over the dialog" record-dropdown 585 500 000080
    pointer key:Escape wait:0.3 click:629,559 wait:0.6
    away; shot record-refused
    # (red text, whatever the smoothing made of its edges: a pixel that's mostly red)
    magick "$WORK/$SUITE-record-refused.png" -crop 100x16+345+509 -depth 8 txt:- \
        | awk -F'[(,)]' '$3 > 150 && $4 < 90 && $5 < 90 { found = 1 } END { exit !found }'
    expect_true $? "New Record, Save with no Name: the dialog says what's wrong (in red)" "no red text under the fields in $SUITE-record-refused.png"
    [ "$(strows 'select count(*) from Contacts')" = 1 ]; expect_true $? "and writes nothing" "$(strows 'select * from Contacts')"
    pointer click:600,247 wait:0.3 type:amy key:Return wait:0.3 click:629,559 wait:0.8
    [ "$(strows 'select Name from Contacts order by id')" = "zed
amy" ]
    expect_true $? "with a Name typed, Save writes the record" "$(strows 'select * from Contacts')"
    away; shot record-saved

    # a Validation Rule from the list: Phone, its 10th property (F4 opens
    # the list: a menu for a Phone; 13 down is Phone number (US and Canada))
    pointer click:70,143 wait:0.5 click:140,268 wait:0.4 click:150,400 wait:0.2
    pointer key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down wait:0.2 key:F4 wait:0.8
    away; shot rule-list
    pointer key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down wait:0.2 key:Return wait:0.5
    away; shot rule-picked
    # Validation Text starts from the rule's own message, in grey
    pointer key:Down wait:0.2 key:F4 wait:0.3 key:End key:space type:thanks key:Return wait:0.3 key:ctrl+s wait:0.5
    [ "$(sttable Contacts Phone '(f.get("validator"), f.get("message"))')" = "('phone_nanp', 'Phone has to be a US or Canadian phone number, like (212) 555-0123. thanks')" ]
    expect_true $? "Validation Rule: Phone number (US and Canada) picked from the list; Validation Text starts from its message" \
        "$(sttable Contacts Phone f)"
    # and the table's rule refuses a record that doesn't meet it
    pointer click:113,143 wait:1 click:89,168 wait:0.6 click:600,247 wait:0.3 type:cy key:Return wait:0.3
    pointer click:600,283 wait:0.3 type:5550123 key:Return wait:0.3 click:629,559 wait:0.8
    away; shot rule-refused
    [ "$(strows 'select count(*) from Contacts')" = 2 ]; expect_true $? "a Phone the rule refuses isn't written" "$(strows 'select * from Contacts')"
    pointer click:600,283 wait:0.3 key:ctrl+a type:2125550123 key:Return wait:0.3 click:629,559 wait:0.8
    [ "$(strows "select Phone from Contacts where Name = 'cy'")" = 2125550123 ]
    expect_true $? "and one it takes is" "$(strows 'select * from Contacts')"
    away; shot rule-taken

    # a date's Default Value from its list: Seen (Last Seen), "When the record is saved" (4th down)
    # (the field list scrolled down to it; picking it puts the property grid back at its top)
    pointer click:70,143 wait:0.5 move:300,300 wheel:3 wait:1.5 click:140,265 wait:0.4 click:150,401 wait:0.3
    pointer key:Down key:Down key:Down key:Down key:Down wait:0.2 key:F4 wait:0.6 key:Down key:Down key:Down key:Down wait:0.2
    away; shot date-default-list
    pointer key:Return wait:0.4 key:ctrl+s wait:0.5
    [ "$(sttable Contacts Seen '(f.get("auto"), f.get("default"))')" = "('modified', None)" ]
    expect_true $? "Default Value of a Date and Time: When the record is saved, from its list" "$(sttable Contacts Seen f)"
    away; shot date-default
    # and the database fills it in when a record is saved
    pointer click:113,143 wait:1 click:89,168 wait:0.6 click:600,247 wait:0.3 type:dee key:Return wait:0.3 click:629,559 wait:0.8
    case "$(strows "select Seen from Contacts where Name = 'dee'")" in "$(date +%Y-%m-%d)"*) true ;; *) false ;; esac
    expect_true $? "a record saved in the Data view gets Last Seen: now" "$(strows "select Name, Seen from Contacts")"

    # Make Program: the app as a file of its own
    pointer click:60,67 wait:0.4 click:100,169 wait:0.8
    away; shot make
    pointer key:Return wait:1
    for _ in $(seq 40); do [ "$(tail -c 8 "$STHOME/contacts" 2>/dev/null)" = W95APP01 ] && break; sleep 0.25; done
    [ -x "$STHOME/contacts" ] && [ "$(tail -c 8 "$STHOME/contacts")" = W95APP01 ]
    expect_true $? "File > Make Program writes contacts, a program" "$(ls -la "$STHOME" 2>&1)"
    away; shot made
    pointer key:Return wait:0.4
    # and it runs by itself, with its own data folder
    W95APP_DATA_DIR=$STHOME/appdata XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        PATH="$HERE/fakes:$PATH" W95_FAKE_LOG=$WORK/$SUITE-fakes.log "$STHOME/contacts" >"$WORK/$SUITE-program.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of contacts)" -ge 1 ] && break; sleep 0.25; done
    [ "$(windows_of contacts)" -ge 1 ] && [ -s "$STHOME/appdata/contacts.db" ]
    expect_true $? "the program runs on its own, its database in its data folder" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-program.log")"
    away; shot program
    query close Contacts; sleep 0.8

    # a Menu: Main again, Menu in the Toolbox (double-click): across the top, the rest moved down
    pointer click:835,159 wait:0.6 $(sttool Menu 2 out) wait:0.6 key:ctrl+s wait:0.5
    [ "$(stjson Main menu1 '(c["x"], c["y"], c["width"], c["height"], [m["name"] for m in c["props"]["menus"]])')" = "(0, 0, 520, 20, ['fileMenu', 'helpMenu'])" ] \
        && [ "$(stjson Main saveButton 'c["y"]')" = 316 ]
    expect_true $? "Menu in the Toolbox: a menu bar across the top (File, Help to start with); what was there moves down" \
        "$(stjson Main menu1 c) $(stjson Main saveButton c)"
    away; shot menu-added
    # the Menu Editor (Menus, F4): Help > About opens the About form
    pointer click:$(stprop_out 1) wait:0.3 key:F4 wait:0.8
    away; shot menu-editor
    pointer click:370,431 wait:0.3 click:487,274 wait:0.4 key:Down key:Down key:Return wait:0.3
    pointer click:687,274 wait:0.4 key:Down key:Down key:Return wait:0.3
    away; shot menu-edited
    pointer click:658,592 wait:0.5 key:ctrl+s wait:0.5
    [ "$(stjson Main menu1 'sorted(c["props"]["menus"][1]["items"][1].items())')" = "[('action', 'openForm'), ('form', 'About'), ('name', 'helpAbout'), ('text', '&About')]" ]
    expect_true $? "Menu Editor: About's Action is Open a form, its Form About" "$(stjson Main menu1 'c["props"]["menus"]')"
    # and in the program: Help > About opens it; File > Exit ends it
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of contacts)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    pointer click:$(stapp 42 10) wait:0.5
    away; shot menu-running
    pointer click:$(stapp 56 49) wait:1
    [ "$(windows_of contacts)" -ge 2 ]; expect_true $? "in the program, Help > About opens the About form" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot menu-about
    query activate Contacts; sleep 0.4
    pointer click:$(stapp 12 10) wait:0.5 click:$(stapp 30 31) wait:1
    [ "$(windows_of contacts)" -eq 0 ]; expect_true $? "and File > Exit (Action: quit) ends it" "$(query list | tr '\n' ' ')"

    # the code window: coloured, and a list of what can be typed (About is 20 lower under the Menu)
    pointer click:$(stf 312 232) click:$(stf 312 232) wait:0.7 key:ctrl+End key:Return type:form key:period wait:0.4 type:sa wait:0.4
    away; shot code-complete
    pointer key:Return wait:0.3 key:Return key:shift+a type:pp key:period type:open key:shift+f type:orm key:shift+9 key:shift+apostrophe key:shift+a type:b wait:0.4
    away; shot code-complete-string
    pointer key:Return key:shift+apostrophe key:shift+0 wait:0.3 key:ctrl+s wait:0.5
    [ "$(stjson Main aboutButton 'c["events"]["clicked"]')" = 'db.insert(table, record)
form.save()
App.openForm("About")' ]
    expect_true $? "code: form.sa and Enter puts in form.save(); in App.openForm(\"Ab, Enter puts in About" "$(stjson Main aboutButton 'c["events"]')"

    # a DateTimePicker (Toolbox, double-click: the middle of the form, 184,168 under the Menu);
    # its changed code logs the value; in the program, ▼, Right and Enter: tomorrow
    pointer click:69,143 wait:0.5 $(sttool DateTimePicker 2 out) wait:0.6
    # (its changed code puts the value in the window's title, for the test to read)
    pointer click:$(stf 230 178) click:$(stf 230 178) wait:0.7 key:ctrl+a type:form key:period type:title key:space key:equal key:space \
        type:date key:shift+p type:icker1 key:period type:value wait:0.3 key:ctrl+s wait:0.5
    [ "$(stjson Main datePicker1 '(c["type"], c["x"], c["y"], c["events"]["changed"])')" = "('DateTimePicker', 184, 168, 'form.title = datePicker1.value')" ]
    expect_true $? "DateTimePicker in the Toolbox; its changed code" "$(stjson Main datePicker1 c)"
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of contacts)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    pointer click:$(stapp 324 178) wait:0.6
    away; shot picker-calendar
    pointer key:Right key:Return wait:0.5
    away; shot picker-picked
    query list | grep -q "^$(date -d tomorrow +%Y-%m-%d)|contacts|"
    expect_true $? "in the program: its calendar (▼), Right and Enter pick tomorrow (not the form's default button)" "$(query list | tr '\n' ' ')"
    query activate "$(date -d tomorrow +%Y-%m-%d)"; sleep 0.3
    pointer click:$(stapp 12 10) wait:0.5 click:$(stapp 30 31) wait:1

    # a MediaPlayer (Toolbox, double-click: 104,80, 320x206) playing media/tone.wav (typed in
    # its Source); its started code puts its title in the window's; in the program, ▶
    if command -v ffmpeg >/dev/null && "$REPO/tests/studio/make-media.sh" "$STHOME/media" 2>/dev/null; then
        query activate "contacts.w95proj - Wayland Studio"; sleep 0.4
        pointer click:69,143 wait:0.5 $(sttool MediaPlayer 2 out) wait:0.6
        pointer click:$(stprop_out 1) wait:0.3 type:media key:slash type:tone key:period type:wav key:Return wait:0.4
        away; shot media-designer
        pointer click:$(stf 200 120) click:$(stf 200 120) wait:0.7 key:ctrl+a type:form key:period type:title key:space key:equal key:space \
            type:player1 key:period type:title wait:0.3 key:ctrl+s wait:0.5
        [ "$(stjson Main player1 '(c["type"], c["x"], c["y"], c["props"].get("source"), c["events"].get("started"))')" = "('MediaPlayer', 104, 80, 'media/tone.wav', 'form.title = player1.title')" ]
        expect_true $? "MediaPlayer in the Toolbox: its Source typed, its started code" "$(stjson Main player1 c)"
        pointer key:F5
        for _ in $(seq 40); do [ "$(windows_of contacts)" -ge 1 ] && break; sleep 0.25; done
        sleep 1.5
        away; shot media-running
        pointer click:$(stapp 118 273) wait:1.5
        query list | grep -q "^tone.wav|contacts|"
        expect_true $? "in the program: ▶ plays it (its file inside the program)" "$(query list | tr '\n' ' ')"
        away; shot media-playing
        query activate "tone.wav"; sleep 0.3
        pointer click:$(stapp 12 10) wait:0.5 click:$(stapp 30 31) wait:1
    else
        echo "SKIP  [studio] MediaPlayer (no ffmpeg to make a sound)"
    fi

    # Help: the manual, in the Markdown Reader (win95markdown --reader: it says what it does in the Studio's log)
    pointer key:Escape wait:0.3 key:F1
    for _ in $(seq 40); do [ "$(windows_of win95markdown)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    query list | grep -q "^index.md - Markdown Reader|win95markdown|" && grep -q "markdown: opened .*/studio-manual/index.md" "$WORK/$SUITE-studio.log"
    expect_true $? "F1: the manual's Contents, in the Markdown Reader" "$(query list | tr '\n' ' ')$(grep 'markdown: ' "$WORK/$SUITE-studio.log" | tail -2)"
    away; shot manual-contents
    query close "index.md - Markdown Reader"; sleep 1
    query activate "contacts.w95proj - Wayland Studio"; sleep 0.4
    # Help > Writing Code (the 5th), then its Contents link (the first on the page)
    pointer click:296,66 wait:0.4 key:Down key:Down key:Down key:Down key:Down key:Return
    for _ in $(seq 40); do [ "$(windows_of win95markdown)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    query list | grep -q "^code.md - Markdown Reader|win95markdown|"
    expect_true $? "Help > Writing Code: that chapter" "$(query list | tr '\n' ' ')"
    away; shot manual-code
    xy=$(grep "markdown: linkat 0 " "$WORK/$SUITE-studio.log" | tail -1 | awk '{ print $(NF-1) + 73 "," $NF + 86 }')
    pointer click:$xy wait:1.5
    query list | grep -q "^index.md - Markdown Reader|win95markdown|"
    expect_true $? "its Contents link goes back to the Contents" "$(query list | tr '\n' ' ') (clicked $xy)"
    # the reader's history: Back (Alt+Left) to Writing Code, Forward (Alt+Right) to the Contents again
    pointer key:alt+Left wait:1
    query list | grep -q "^code.md - Markdown Reader|win95markdown|"
    expect_true $? "Back (Alt+Left): Writing Code again" "$(query list | tr '\n' ' ')"
    away; shot manual-back
    pointer key:alt+Right wait:1
    query list | grep -q "^index.md - Markdown Reader|win95markdown|"
    expect_true $? "Forward (Alt+Right): the Contents" "$(query list | tr '\n' ' ')"
    # nothing to edit with: typing changes nothing, and Ctrl+S, Ctrl+N and Ctrl+M do nothing
    pointer type:abc key:Return key:ctrl+s key:ctrl+n key:ctrl+m wait:0.8
    query list | grep -q "^index.md - Markdown Reader|win95markdown|" && ! grep -q "markdown: saved\|markdown: view markdown" "$WORK/$SUITE-studio.log"
    expect_true $? "the reader doesn't edit: typing, Ctrl+S, Ctrl+N and Ctrl+M do nothing" "$(query list | tr '\n' ' ')$(grep 'markdown: ' "$WORK/$SUITE-studio.log" | tail -3)"
    query close "index.md - Markdown Reader"; sleep 0.8
    # Help > Open the Book Club Sample (the 10th): copied to ~/Book Club, and opened
    query activate "contacts.w95proj - Wayland Studio"; sleep 0.4
    pointer click:296,66 wait:0.4 key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Return wait:1.5
    query list | grep -q "^bookclub.w95proj - Wayland Studio|win95studio|" && [ -s "$STHOME/Book Club/bookclub.w95proj" ] \
        && [ -s "$STHOME/Book Club/bookclub.db" ]
    expect_true $? "Help > Open the Book Club Sample: copied to ~/Book Club, and open" "$(query list | tr '\n' ' '; ls -la "$STHOME/Book Club" 2>&1)"
    away; shot sample-open

    # Start > Programs > Programming > Wayland Studio
    pointer key:ctrl+Escape wait:0.6 key:p wait:0.5 key:p wait:0.5
    away; shot start-programming
    pointer key:w
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 2 ] && break; sleep 0.25; done
    sleep 1
    query list | grep -q "^Project1 - Wayland Studio|win95studio|"
    expect_true $? "Start > Programs > Programming > Wayland Studio starts it, on a new project" "$(query list | tr '\n' ' ')"
    away; shot from-start
}


# --- Wayland Studio: a database that was there already, into a project (Project > Import Tables) ---
# --- Claude's tools (win95studio-mcp) and an open Studio --------------------------
# one tool call through the MCP server, as Claude makes it: mcp_call TOOL JSON-ARGUMENTS
mcp_call() {
    python3 - "$BUILD/win95studio-mcp" "$1" "$2" <<'PY' 2>&1
import json, subprocess, sys
p = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
msgs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "1"}}},
        {"jsonrpc": "2.0", "method": "notifications/initialized"},
        {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": sys.argv[2], "arguments": json.loads(sys.argv[3])}}]
out, _ = p.communicate("".join(json.dumps(m) + "\n" for m in msgs), timeout=60)
r = [json.loads(l) for l in out.splitlines()][-1]["result"]
print(("ERROR " if r["isError"] else "") + " ".join(c.get("text", "") for c in r["content"]))
PY
}

suite_studioplayer() {
    say "studioplayer: what came in with the music player: App's Open box, clicked through; a Slider, a Visualizer, a Timer; the Toolbox and Properties for them"
    [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95apprun" ] || { bad "win95studio" "not built"; return; }
    command -v ffmpeg >/dev/null || { echo "SKIP  [studioplayer] (no ffmpeg to make the songs)"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME/Music/testers/tones"
    local n t
    for n in 1 2 3; do
        t=$(printf '%02d' $n)
        ffmpeg -hide_banner -loglevel error -y -f lavfi -i "sine=frequency=$((400 * n)):duration=20" -metadata title="Tone $n" \
            -metadata artist="The Testers" -c:a libmp3lame "$STHOME/Music/testers/tones/$t-tone-$n.mp3"
    done
    python3 "$REPO/tests/studio/player.py" "$STHOME" "$STHOME/Music/testers/tones"
    ( cd "$STHOME" && HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        exec "$BUILD/win95apprun" player.w95proj >"$WORK/$SUITE-app.log" 2>&1 ) &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of playertest)" -ge 1 ] && break; sleep 0.25; done
    sleep 1
    away; shot app
    pointer click:90,74 wait:1.2
    query list | grep -q "^Add Songs|playertest|activated"
    expect_true $? "App.chooseFiles: the Open box, a window of its own, with the title given" "$(query list | tr '\n' ' ')"
    away; shot openbox
    # the first song, Shift and the second, Open
    pointer click:145,137 wait:0.3 keydown:shift click:145,155 keyup:shift wait:0.3 click:465,320 wait:2.5
    grep -q '^qml: CHOSE \["01-tone-1.mp3","02-tone-2.mp3"\]' "$WORK/$SUITE-app.log"
    expect_true $? "two songs chosen with a click and a Shift+click, then Open: the callback gets both" "$(grep -v ffmpeg "$WORK/$SUITE-app.log" | tail -5)"
    grep -q '^qml: TAGS Tone 1 | The Testers' "$WORK/$SUITE-app.log" && grep -q '^qml: TAGS Tone 2 | The Testers' "$WORK/$SUITE-app.log"
    expect_true $? "App.readTags reads each one's title and artist" "$(grep TAGS "$WORK/$SUITE-app.log")"
    away; shot playing
    query list >"$WORK/$SUITE-list1.txt"
    grep -q '^qml: LOUD' "$WORK/$SUITE-app.log"
    expect_true $? "the first plays (muted), and the Timer sees the sound's level go up" "$(grep -v ffmpeg "$WORK/$SUITE-app.log" | tail -3)"
    expect_pixel "the Visualizer's bar for it (green)" playing 310 150 00b400
    expect_pixel "and black where the other bands are quiet" playing 340 150 000000
    # the Slider: a click on its groove moves it there (its changed code sets the volume)
    pointer click:160,70 wait:0.5
    grep -q '^qml: VOLUME 1[0-9]$' "$WORK/$SUITE-app.log"
    expect_true $? "a click near the Slider's left end: changed, with a value near the start (10-19)" "$(grep VOLUME "$WORK/$SUITE-app.log")"
    pointer key:Right wait:0.3
    [ "$(grep -c '^qml: VOLUME' "$WORK/$SUITE-app.log")" = 2 ]
    expect_true $? "and Right moves it on one (SmallChange)" "$(grep VOLUME "$WORK/$SUITE-app.log")"
    # a form's height set by its code: the window follows (Jukebox 95's equalizer panel)
    away; shot short
    pointer click:$((43 + 280)),$((55 + 20)) wait:0.8
    away; shot tall
    pointer click:$((43 + 280)),$((55 + 20)) wait:0.8
    away; shot short-again
    expect_pixel "a form's height set by its code: its window grows (the form's grey where the desktop was)" tall 200 $((55 + 290 + 20)) c0c0c0
    expect_pixel "and shrinks back" short-again 200 $((55 + 290 + 20)) 008080
    # the Equalizer: On, then the 31 Hz band clicked near its top
    pointer click:61,191 wait:0.4
    grep -q '^qml: EQ \[0,0,0,0,0,0,0,0,0,0\] on true' "$WORK/$SUITE-app.log"
    expect_true $? "the Equalizer's On: the player's equalizer on (changed)" "$(grep '^qml: EQ' "$WORK/$SUITE-app.log")"
    pointer click:137,216 wait:0.4
    grep -q '^qml: EQ \[1[0-2],0,0,0,0,0,0,0,0,0\] on true' "$WORK/$SUITE-app.log"
    expect_true $? "a click near the top of its 31 Hz slider: that band up 10 to 12 dB" "$(grep '^qml: EQ' "$WORK/$SUITE-app.log")"
    away; shot equalizer
    # Cancel (Escape): the callback gets nothing
    pointer click:90,74 wait:1.2 key:Escape wait:0.6
    grep -q '^qml: CHOSE \[\]' "$WORK/$SUITE-app.log" && ! query list | grep -q "^Add Songs|"
    expect_true $? "Escape in the Open box: it closes, and the callback gets no paths" "$(grep CHOSE "$WORK/$SUITE-app.log"; query list | tr '\n' ' ')"
    # MediaKeys: the media keys reach it through the shell (MPRIS), and the
    # sound menu (the tray's speaker) shows what it's playing
    query activate "Player Test"; sleep 0.3
    pointer click:$((43 + 8 + 12)),$((55 + 44 + 58)) wait:0.8   # (its own ▶: playing again, whatever Escape did)
    pointer key:XF86AudioPlay wait:0.8
    grep -q '^qml: PAUSED' "$WORK/$SUITE-app.log"
    expect_true $? "MediaKeys: the Play/Pause key pauses it (compositor -> shell -> MPRIS)" "$(grep -v ffmpeg "$WORK/$SUITE-app.log" | tail -4)"
    pointer key:XF86AudioNext wait:0.5 key:XF86AudioPrev wait:0.5
    grep -q '^qml: NEXT' "$WORK/$SUITE-app.log" && grep -q '^qml: PREVIOUS' "$WORK/$SUITE-app.log"
    expect_true $? "the Next and Previous keys: its nextTrack and previousTrack events" "$(grep -v ffmpeg "$WORK/$SUITE-app.log" | tail -4)"
    pointer key:XF86AudioPlay wait:0.8
    [ "$(grep -c '^qml: STARTED' "$WORK/$SUITE-app.log")" -ge 2 ]
    expect_true $? "Play/Pause again: it plays on" "$(grep -c STARTED "$WORK/$SUITE-app.log")"
    query activate "Player Test"; sleep 0.3
    pointer click:1203,783 wait:0.8
    away; shot soundmenu
    expect_pixel "the sound menu (the tray's speaker): Now Playing beside the volume, its picture's box" soundmenu 1112 630 000000
    pointer click:1207,719 wait:0.6
    [ "$(grep -c '^qml: NEXT' "$WORK/$SUITE-app.log")" -ge 2 ]
    expect_true $? "its ⏭ asks the app for the next one" "$(grep -c NEXT "$WORK/$SUITE-app.log")"
    pointer key:Escape wait:0.3 click:403,43 wait:0.8   # (the player minimized)
    query list | grep -q "^Player Test|playertest|activated"
    expect_true $((! $?)) "(the player minimized first)" "$(query list | tr '\n' ' ')"
    pointer click:1203,783 wait:0.8 click:1165,750 wait:0.8
    query list | grep -q "^Player Test|playertest|activated"
    expect_true $? "Show the Player brings its window to the front" "$(query list | tr '\n' ' ')"
    query activate "Player Test"; sleep 0.3
    pointer click:440,43 wait:1

    # the Studio: the new elements in the Toolbox, the Timer drawn, Properties for them
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$STHOME/player.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    away; shot studio
    pointer $(sttool Visualizer) wait:0.6
    away; shot vis-added
    pointer click:$(stprop 1) wait:0.4 click:1012,$((442 + 18 * 1)) wait:0.6
    away; shot vis-player
    pointer click:930,$((442 + 18 * 3)) wait:0.4 key:ctrl+s wait:0.6
    pjson() { python3 -c "import json; f=json.load(open('$STHOME/player.w95proj'))['forms'][0]; c={x['name']: x for x in f['controls']}; print($1)"; }
    [ "$(pjson "(c['visualizer1']['type'], c['visualizer1']['props'].get('player'))")" = "('Visualizer', 'player1')" ]
    expect_true $? "Visualizer in the Toolbox (double-click), and player1 chosen as its Player" "$(pjson "c.get('visualizer1')")"
    # renaming the MediaPlayer: the Visualizers that show it follow
    pointer click:$(stf 40 50) wait:0.4 click:$(stprop 0) wait:0.3 key:ctrl+a type:song key:Return wait:0.4 key:ctrl+s wait:0.6
    [ "$(pjson "(c['song']['type'], c['vis1']['props'].get('player'), c['visualizer1']['props'].get('player'))")" = "('MediaPlayer', 'song', 'song')" ]
    expect_true $? "renaming the MediaPlayer renames it in each Visualizer's Player" "$(pjson "[(n, x.get('props', {}).get('player')) for n, x in c.items()]")"
    # a Timer: double-click in the Toolbox; the stopwatch is drawn
    pointer $(sttool Timer) wait:0.6 key:ctrl+s wait:0.6
    [ "$(pjson "(c['timer2']['type'], c['timer2']['width'], c['timer2']['height'])")" = "('Timer', 28, 28)" ]
    expect_true $? "Timer in the Toolbox: timer2, 28x28" "$(pjson "c.get('timer2')")"
    "$BUILD/win95apprun" --check "$STHOME/player.w95proj" >"$WORK/$SUITE-check.out" 2>&1
    expect_true $? "and the project still compiles" "$(cat "$WORK/$SUITE-check.out")"
    away; shot studio-done
}

suite_studiomcp() {
    say "studiomcp: Claude's tools (win95studio-mcp) change a project the Studio has open: it follows"
    [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95studio-mcp" ] || { bad "win95studio-mcp" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    cp "$REPO/tests/studio/contacts.w95proj" "$STHOME/"
    local proj=$STHOME/contacts.w95proj
    # a stand-in claude (Help > Build Apps with Claude adds the server to it): what it's asked
    mkdir -p "$STHOME/bin"
    printf '#!/bin/sh\necho "$*" >>"%s"\necho "Added stdio MCP server wayland-studio"\n' "$WORK/$SUITE-claude.log" >"$STHOME/bin/claude"
    chmod +x "$STHOME/bin/claude"
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        PATH="$STHOME/bin:$PATH" "$BUILD/win95studio" "$proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    away; shot open
    expect_pixel "the form is open in the designer (nothing red where the new Shape goes)" open $(stf 430 305 | tr ',' ' ') '!ff0000'

    # a red Shape, put on the form through the MCP server: the Studio shows it, with nothing to save
    local said
    said=$(mcp_call put_element "{\"path\": \"$proj\", \"form\": \"Main\", \"element\": {\"type\": \"Shape\", \"name\": \"mcpBox\", \"x\": 400, \"y\": 290, \"width\": 64, \"height\": 32, \"props\": {\"backColor\": \"#ff0000\"}}}")
    case "$said" in "Added mcpBox (Shape) on Main at 400,290, 64x32."*) ok "put_element adds a Shape to the project's file" ;; *) bad "put_element adds a Shape to the project's file" "$said" ;; esac
    sleep 1
    away; shot reloaded
    expect_pixel "the open Studio shows it on its own" reloaded $(stf 430 305 | tr ',' ' ') ff0000
    query list | grep -q "^contacts.w95proj - Wayland Studio|"
    expect_true $? "with nothing to save (the title has no *)" "$(query list | tr '\n' ' ')"

    # Undo takes the change back; then (unsaved changes) a change on disk asks first
    pointer click:327,94 wait:0.5   # (the toolbar's Undo)
    away; shot undone
    expect_pixel "Undo takes the change from outside back" undone $(stf 430 305 | tr ',' ' ') '!ff0000'
    query list | grep -q "^contacts.w95proj \* - Wayland Studio|"
    expect_true $? "(and the project has a change to save)" "$(query list | tr '\n' ' ')"
    said=$(mcp_call put_element "{\"path\": \"$proj\", \"form\": \"Main\", \"element\": {\"name\": \"mcpBox\", \"props\": {\"backColor\": \"#0000ff\"}}, \"merge\": true}")
    sleep 1
    away; shot asking
    expect_pixel "with unsaved changes, it isn't taken without asking" asking $(stf 430 305 | tr ',' ' ') '!0000ff'
    pointer key:Return wait:0.8
    away; shot taken
    expect_pixel "Yes: it's loaded (the Shape blue now)" taken $(stf 430 305 | tr ',' ' ') 0000ff
    query list | grep -q "^contacts.w95proj - Wayland Studio|"
    expect_true $? "and there's nothing to save" "$(query list | tr '\n' ' ')"

    # the Studio's own save doesn't come back as a change from outside
    pointer click:$(stf 40 292) wait:0.3 key:Delete wait:0.3 key:ctrl+s wait:1
    away; shot saved
    query list | grep -q "^contacts.w95proj - Wayland Studio|" && [ "$(stjson Main optFriend c)" = None ]
    expect_true $? "its own Ctrl+S isn't taken for another program's change (no question, saved)" "$(query list | tr '\n' ' ') $(stjson Main optFriend c)"
    expect_pixel "(and nothing asks)" saved 640 400 '!c0c0c0'

    # Help > Build Apps with Claude: the command, and Add to Claude Code
    pointer click:296,66 wait:0.5
    away; shot help-menu
    pointer click:340,276 wait:0.6
    away; shot claude
    pointer key:Return wait:1
    grep -qx "mcp add --scope user wayland-studio -- $BUILD/win95studio-mcp" "$WORK/$SUITE-claude.log"
    expect_true $? "Help > Build Apps with Claude: Add to Claude Code runs claude mcp add with the server" "$(cat "$WORK/$SUITE-claude.log" 2>&1)"
    away; shot added
    pointer key:Return wait:0.4
    query list | sed -n 's/^\([^|]*\)|win95studio|.*/\1/p' | while read -r t; do query close "$t"; done
    sleep 0.5
}

# --- Wayland Studio: Output and View > Network, for the Assistant and to copy from ---
suite_studiopanes() {
    say "studiopanes: what Output and Network show, read by the Assistant (studio_output), a crash included; selecting and copying in both"
    [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95studio-mcp" ] && [ -x "$BUILD/win95apprun" ] || { bad "win95studio" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    cp "$REPO/tests/studio/contacts.w95proj" "$STHOME/"
    local proj=$STHOME/contacts.w95proj said port=$((20000 + $$ % 20000))
    echo '{"temp": 21}' >"$STHOME/weather.json"
    ( cd "$STHOME" && exec python3 -m http.server "$port" --bind 127.0.0.1 >"$WORK/$SUITE-http.log" 2>&1 ) &
    PIDS+=($!)
    # its load: a console.log, two requests (one not there), a mistake in its code
    said=$(mcp_call set_code "$(python3 -c 'import json,sys; print(json.dumps({"path": sys.argv[1], "form": "Main", "event": "load", "code":
        "status(\"Ready\");\nconsole.log(\"hello from the app\");\n"
        "App.http.get(\"http://127.0.0.1:%s/weather.json\", function (r) { console.log(\"weather \" + r.status); });\n"
        "App.http.get(\"http://127.0.0.1:%s/missing\", function (r) { console.log(\"missing \" + r.status); nosuch.thing(); });" % (sys.argv[2], sys.argv[2])}))' "$proj" "$port")")
    case "$said" in "Set the code for Main's load."*) ok "set_code: the app's load" ;; *) bad "set_code: the app's load" "$said" ;; esac
    said=$(mcp_call studio_output "{\"path\": \"$proj\"}")
    case "$said" in *"hasn't had this project open"*) ok "studio_output: nothing before the Studio opens it" ;; *) bad "studio_output: nothing before the Studio opens it" "$said" ;; esac

    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    pointer key:F5 wait:3
    said=$(mcp_call studio_output "{\"path\": \"$proj\"}")
    case "$said" in *"still running"*"hello from the app"*"line 4: ReferenceError: nosuch is not defined"*) ok "studio_output: the Output window, the running app's mistake by form, event and line" ;;
        *) bad "studio_output: the Output window, the running app's mistake by form, event and line" "$said" ;; esac
    said=$(mcp_call studio_output "{\"path\": \"$proj\", \"pane\": \"network\"}")
    case "$said" in *"2 requests (1 failed)"*"/missing -> 404"*) ok "studio_output pane network: the requests, the failed one's status" ;;
        *) bad "studio_output pane network: the requests, the failed one's status" "$said" ;; esac
    said=$(mcp_call studio_output "{\"path\": \"$proj\", \"pane\": \"network\", \"request\": 1}")
    case "$said" in "GET http://127.0.0.1:$port/"*"--- Answer"*) ok "studio_output request: one in full" ;; *) bad "studio_output request: one in full" "$said" ;; esac
    # a crash: said so, in Output and to the Assistant
    pkill -SEGV -f "win95apprun $proj"
    sleep 1.5
    said=$(mcp_call studio_output "{\"path\": \"$proj\", \"lines\": 3}")
    case "$said" in *"not running"*"The app crashed: Segmentation fault (signal 11)."*"--- ended ---"*) ok "a crash: Output says which signal, and the Assistant reads it" ;;
        *) bad "a crash: Output says which signal, and the Assistant reads it" "$said" ;; esac
    away; shot crashed

    # copying: a selection in Output and Ctrl+C; its Copy All
    drag 51 637 205 637
    pointer key:ctrl+c wait:0.3
    start_probe B wayland 0000cc || return
    local n use_b
    use_b() { query activate B; sleep 0.3; pointer type:c; n=$(pmark B); probe_cmd B paste; }
    use_b
    pexpect "Output: Ctrl+C copies what's selected" B "$n" "clipboard qml: hello from the app"
    query activate "contacts.w95proj - Wayland Studio"; sleep 0.5
    pointer click:300,660,right wait:0.5
    away; shot outputmenu
    pointer key:Escape wait:0.3 click:972,600 wait:0.3
    use_b
    pexpect "Output: Copy All" B "$n" "clipboard .*contacts started"
    # View > Network: Ctrl+C in its list copies the chosen request in full; a selection below too
    query activate "contacts.w95proj - Wayland Studio"; sleep 0.5
    pointer click:128,66 wait:0.5 click:153,292 wait:1
    query list | grep -q "^Network - contacts|"
    expect_true $? "View > Network opens" "$(query list | tr '\n' ' ')"
    pointer click:300,178 wait:0.3 key:ctrl+c wait:0.3
    use_b
    pexpect "Network: Ctrl+C in the list copies the chosen request" B "$n" "clipboard GET http://127.0.0.1:$port/"
    query activate "Network - contacts"; sleep 0.5
    pointer click:300,178,right wait:0.5
    away; shot rowmenu
    pointer key:Escape wait:0.3
    drag 113 381 240 381
    pointer key:ctrl+c wait:0.3
    use_b
    pexpect "Network: a selection in the request below, Ctrl+C" B "$n" "clipboard GET http"
}

# --- the Icon chooser: a Button's Icon (Properties) and a ToolBar button's (the Menu Editor)
suite_studioicons() {
    say "studioicons: Wayland 95's icons in the Studio: the Icon chooser, a Button's Icon, a ToolBar button's"
    [ -x "$BUILD/win95studio" ] || { bad "win95studio" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    local proj=$STHOME/contacts.w95proj
    python3 - "$proj" <<'PY'
import json, sys
form = {"name": "Main", "width": 320, "height": 160, "props": {"title": "Icons"}, "code": {},
        "controls": [{"type": "ToolBar", "name": "toolBar1", "x": 0, "y": 0, "width": 320, "height": 28,
                      "props": {"buttons": [{"text": "Save", "name": "saveTool", "action": "save"}]}},
                     {"type": "Button", "name": "goButton", "x": 16, "y": 60, "width": 96, "height": 24, "props": {"text": "Go"}}]}
json.dump({"format": 1, "app": {"name": "icons", "title": "Icons", "version": "1.0", "startForm": "Main"},
           "database": {"driver": "sqlite", "file": "icons.db"}, "tables": [], "forms": [form]}, open(sys.argv[1], "w"), indent=1)
PY
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # (its own: stjson is the studio suites' helper)
    icjson() { python3 -c "import json,sys; f=json.load(open('$proj'))['forms'][0]; c={x['name']: x for x in f['controls']}; print($1)"; }

    # the Button: its Icon row in Properties, the … button: the chooser
    pointer click:$(stf 64 72) wait:0.4
    away; shot button
    pointer click:$(stprop 2) wait:0.4
    away; shot icon-row
    pointer click:1012,$((442 + 18 * 2)) wait:0.8
    away; shot chooser
    # (None) is first; Right x3: New, Open, Save
    pointer key:Right key:Right key:Right wait:0.3 key:Return wait:0.5 key:ctrl+s wait:0.6
    away; shot button-icon
    [ "$(icjson "c['goButton']['props'].get('icon')")" = save ]
    expect_true $? "Properties > Icon > …: the Icon chooser; Save chosen is the Button's icon" "$(icjson "c['goButton']['props']")"
    expect_pixel "and the designer draws it (the floppy's navy, left of Go)" button-icon $(stf 50 71 | tr ',' ' ') 000080

    # the ToolBar: its Buttons in the Menu Editor, Choose… for the icon
    pointer click:$(stf 160 14) wait:0.4
    pointer click:$(stprop 1) wait:0.4 click:1028,$((442 + 18 * 1)) wait:0.8
    away; shot editor
    pointer click:448,244 wait:0.8   # (Choose… beside Icon)
    away; shot editor-chooser
    expect_pixel "the chooser opens over the Menu Editor (its title bar, not the editor's grey)" editor-chooser 340 219 '!c0c0c0'
    pointer key:Right key:Right key:Right key:Right wait:0.3 key:Return wait:0.5
    away; shot editor-chosen
    pointer click:659,593 wait:0.5 key:ctrl+s wait:0.6   # (the Menu Editor's OK)
    [ "$(icjson "c['toolBar1']['props']['buttons'][0].get('icon')")" = print ]
    expect_true $? "the Menu Editor's Choose…: the ToolBar button gets the icon chosen (Print)" "$(icjson "c['toolBar1']['props']['buttons']")"
    away; shot toolbar-icon
    query list | sed -n 's/^\([^|]*\)|win95studio|.*/\1/p' | while read -r t; do query close "$t"; done
    sleep 0.5
}

suite_studioimport() {
    say "studioimport: Wayland Studio: Import Tables from a database the Studio didn't make, and forms for them"
    [ -x "$BUILD/win95studio" ] && command -v sqlite3 >/dev/null || { bad "studioimport" "not built, or no sqlite3"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME/shop"
    sqlite3 "$STHOME/shop/shop.db" <<'SQL'
CREATE TABLE customers (customer_id INTEGER PRIMARY KEY, "Full Name" VARCHAR(80) NOT NULL, email VARCHAR(120) UNIQUE);
CREATE TABLE products (sku VARCHAR(20) PRIMARY KEY, title VARCHAR(100) NOT NULL, price NUMERIC(8,2));
CREATE TABLE orders (id INTEGER PRIMARY KEY, customer_id INTEGER NOT NULL REFERENCES customers(customer_id),
                     sku VARCHAR(20) REFERENCES products(sku), qty INTEGER NOT NULL);
INSERT INTO customers VALUES (7, 'Ada Lovelace', 'ada@example.com'), (9, 'Grace Hopper', 'grace@example.com');
INSERT INTO products VALUES ('A-1', 'Anvil', 99.95), ('B-2', 'Bell', 5);
INSERT INTO orders VALUES (1, 7, 'A-1', 2);
SQL
    echo '{"format": 1, "app": {"name": "shop", "title": "Shop", "startForm": ""}, "database": {"driver": "sqlite", "file": "shop.db"}, "tables": [], "forms": []}' \
        >"$STHOME/shop/shop.w95proj"
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$STHOME/shop/shop.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # Project > Import Tables... (sixth from the end: then APIs, Add API Table, Import API Description, Secrets, Properties)
    pointer click:171,66 wait:0.4 key:Up key:Up key:Up key:Up key:Up key:Up key:Return wait:1.5
    away; shot import-dialog
    query list | grep -q "^shop.w95proj - Wayland Studio|"
    expect_true $? "Project > Import Tables: the Studio opens on the project" "$(query list | tr '\n' ' ')"
    # Import (its default button), a form for each ticked
    pointer key:Return wait:1.5 key:ctrl+s wait:0.6
    sq() { python3 -c "import json, sys; p = json.load(open('$STHOME/shop/shop.w95proj')); print(eval(sys.argv[1]))" "$1" 2>&1; }
    [ "$(sq '[t["name"] for t in p["tables"]]')" = "['customers', 'orders', 'products']" ] \
        && [ "$(sq '[(t["key"], t["keyAuto"]) for t in p["tables"]]')" = "[('customer_id', True), ('id', True), ('sku', False)]" ] \
        && [ "$(sq '[f.get("column") for f in p["tables"][0]["fields"]]')" = "['Full Name', None]" ]
    expect_true $? "Import: the three tables, with their own keys and the name with a space" "$(sq 'p["tables"]')"
    [ "$(sq '[f["name"] for f in p["forms"]]')" = "['customersForm', 'ordersForm', 'productsForm']" ] && [ "$(sq 'p["app"]["startForm"]')" = customersForm ] \
        && [ "$(sq '[(c["type"], c["props"].get("field")) for c in p["forms"][1]["controls"] if c["type"] == "ComboBox"]')" = "[('ComboBox', 'customer_id'), ('ComboBox', 'sku')]" ]
    expect_true $? "and a form for each, its foreign keys as lists (Lookups)" "$(sq '[(f["name"], [(c["type"], c["name"]) for c in f["controls"]]) for f in p["forms"]]')"
    away; shot import-done
    # the records are the database's: the app shows them
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of shop)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    query list | grep -q "^customers|shop|"
    expect_true $? "F5: the app opens on customersForm" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot import-running
    # (its grid, white with rows: Ada's row is dark text on white at the grid's first row)
    [ "$(sqlite3 "$STHOME/shop/shop.db" 'select count(*) from customers')" = 2 ]
    expect_true $? "and the database is as it was (nothing made, nothing lost)" "$(sqlite3 "$STHOME/shop/shop.db" '.tables')"
}

# --- Wayland Studio: a web API's endpoint as a table (Project > APIs, Add API Table) ---
suite_studioapi() {
    say "studioapi: Wayland Studio: an API's endpoint as a table, a form for it, records added through the form"
    [ -x "$BUILD/win95studio" ] && command -v python3 >/dev/null && command -v curl >/dev/null || { bad "studioapi" "not built, or no python3/curl"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME/shop"
    python3 "$REPO/tests/studio/mockapi.py" "$STHOME/port" 2>"$WORK/$SUITE-mock.err" &
    PIDS+=($!)
    for _ in $(seq 40); do [ -s "$STHOME/port" ] && break; sleep 0.1; done
    local base="http://127.0.0.1:$(cat "$STHOME/port")"
    python3 "$REPO/tests/studio/api-project.py" "$(cat "$STHOME/port")" "$STHOME/shop/shop.w95proj"
    # (the key one first in the dialog's list)
    python3 - "$STHOME/shop/shop.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["apis"].sort(key=lambda a: a["name"] != "key")
p["app"]["name"] = "shop"
json.dump(p, open(sys.argv[1], "w"))
PY
    # its keys, as if typed at the first run (so the app doesn't ask)
    echo '{"shop": {"shop_key": "k1", "extra": "x"}}' >"$STHOME/secrets.json"
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95APP_SECRETS_FILE=$STHOME/secrets.json \
        "$BUILD/win95studio" "$STHOME/shop/shop.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # Project > APIs... (fifth from the end: Add API Table, Import API Description, Secrets
    # and Properties after it): the connections, and their sign-in
    pointer click:171,66 wait:0.4 key:Up key:Up key:Up key:Up key:Up key:Return wait:1
    away; shot apis
    query list | grep -q "^shop.w95proj - Wayland Studio|"
    expect_true $? "Project > APIs: the dialog" "$(query list | tr '\n' ' ')"
    pointer key:Escape wait:0.5
    # Project > Add API Table... (fourth from the end): /key/products, Read, Add (a form for it)
    pointer click:171,66 wait:0.4 key:Up key:Up key:Up key:Up key:Return wait:1
    pointer key:slash type:key key:slash type:products key:Return wait:1.5
    away; shot read
    pointer click:672,604 wait:1.5 key:ctrl+s wait:0.6
    sq() { python3 -c "import json, sys; p = json.load(open('$STHOME/shop/shop.w95proj')); print(eval(sys.argv[1]))" "$1" 2>&1; }
    [ "$(sq '[(t["name"], t["source"], t["api"], t["endpoint"], t["recordsPath"], t["key"]) for t in p["tables"]]')" = "[('Products', 'api', 'key', '/key/products', 'data', 'id')]" ] \
        && [ "$(sq '[f["name"] for f in p["tables"][0]["fields"]]')" = "['name', 'price', 'inStock', 'released', 'vendor_name', 'vendor_email', 'updated']" ] \
        && [ "$(sq '[f["name"] for f in p["forms"]]')" = "['ProductsForm']" ]
    expect_true $? "Add API Table: /key/products read as a table (its fields, its id), and a form for it" "$(sq 'p["tables"]') $(sq '[f["name"] for f in p["forms"]]')"
    away; shot added
    # the app: its records are the API's; one typed into the form and saved is POSTed
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of shop)" -ge 1 ] && break; sleep 0.25; done
    sleep 2
    query list | grep -q "^Products|shop|"
    expect_true $? "F5: the app opens on ProductsForm" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot running
    pointer click:$(stapp 160 22) wait:0.3 type:cup click:$(stapp 140 225) wait:2
    away; shot saved
    curl -s -H "X-Api-Key: k1" "$base/key/products" | grep -q '"name": "cup"'
    expect_true $? "a record typed into the form and saved: POSTed to the API" "$(curl -s -H 'X-Api-Key: k1' "$base/key/products" | head -c 600)"
}

# --- Wayland Studio: an AI Chat on a form, talking to Claude (mockclaude.py stands in for Anthropic) ---
suite_studioai() {
    say "studioai: Wayland Studio: an AIChat from the Toolbox, the key in Project > Properties; in the app: Claude's tools, a change asked about first"
    [ -x "$BUILD/win95studio" ] && command -v python3 >/dev/null && command -v sqlite3 >/dev/null || { bad "studioai" "not built, or no python3/sqlite3"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    python3 "$REPO/tests/studio/mockclaude.py" "$STHOME/port" "$STHOME/requests.log" 2>"$WORK/$SUITE-mock.err" &
    PIDS+=($!)
    for _ in $(seq 40); do [ -s "$STHOME/port" ] && break; sleep 0.1; done
    # aichat.w95proj's table and text boxes, without its chat (the Toolbox gives one)
    python3 - "$REPO/tests/studio/aichat.w95proj" "$STHOME/contacts.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["app"].update(name="chatapp", title="Chat App")
p["database"]["file"] = "chatapp.db"
p.pop("ai", None)   # (no key yet: Project > Properties gives it)
f = p["forms"][0]
f.update(width=520, height=340, code={})
f["props"]["title"] = "Customers"
f["controls"] = [dict(c, width=80) for c in f["controls"] if c["type"] == "TextBox"]
json.dump(p, open(sys.argv[2], "w"), indent=1)
PY
    env -u ANTHROPIC_API_KEY HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        ANTHROPIC_BASE_URL="http://127.0.0.1:$(cat "$STHOME/port")" \
        "$BUILD/win95studio" "$STHOME/contacts.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    query list | grep -q "^contacts.w95proj - Wayland Studio|win95studio|"
    expect_true $? "the Studio opens the project" "$(query list | tr '\n' ' ')"
    # AIChat in the Toolbox (double-click: the middle of the form)
    pointer click:69,143 wait:0.5 $(sttool AIChat) wait:0.6 key:ctrl+s wait:0.5
    away; shot designer
    [ "$(stjson Main chat1 '(c["type"], c["width"], c["height"])')" = "('AIChat', 320, 260)" ]
    expect_true $? "AIChat in the Toolbox: chat1 on the form" "$(stjson Main chat1 c)"
    # DataAccess (the 7th property; F4 on its name): Read and Change (Up: the last)
    pointer click:830,$(stprop 7 | cut -d, -f2) wait:0.4 key:F4 wait:0.5
    away; shot properties
    pointer key:Up wait:0.2 key:Return wait:0.4 key:ctrl+s wait:0.5
    [ "$(stjson Main chat1 'c["props"].get("dataAccess")')" = "Read and Change" ]
    expect_true $? "its DataAccess set to Read and Change" "$(stjson Main chat1 c)"

    # Project > Properties... (the last): the AI Chat's key, a wrong one tested, then the right one
    pointer click:171,66 wait:0.4 key:Up key:Return wait:0.8 click:561,456 wait:0.3 type:wrong click:669,456 wait:1.2
    away; shot key-wrong
    pointer click:561,456 wait:0.2 key:ctrl+a type:test key:minus type:key click:669,456 wait:1.2
    away; shot key-works
    grep '"method": "GET"' "$STHOME/requests.log" | python3 -c "import json, sys; print([json.loads(l)['key'] for l in sys.stdin])" | grep -qx "\['wrong', 'test-key'\]"
    expect_true $? "Project > Properties: Test asks Anthropic about the key (a wrong one, then the right one)" "$(cat "$STHOME/requests.log")"
    pointer click:561,456 key:Return wait:0.6 key:ctrl+s wait:0.5
    [ "$(python3 -c "import json; print(json.load(open('$STHOME/contacts.w95proj'))['ai'])" 2>&1)" = "{'apiKey': 'test-key'}" ]
    expect_true $? "and the key is the project's (saved in it)" "$(python3 -c "import json; print(json.load(open('$STHOME/contacts.w95proj')).get('ai'))" 2>&1)"

    # the app: the chat has no key box (the project's key), and talks at once
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of chatapp)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    query list | grep -q "^Customers|chatapp|"
    expect_true $? "F5: the app opens" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot running
    pointer click:$(stapp 160 288) wait:0.3
    # a message; Claude adds a record: asked first (Yes)
    pointer type:add key:space type:ada key:Return wait:2
    away; shot confirm
    query list | grep -q "^Claude|chatapp|"
    expect_true $? "Claude wants to add a record: the person is asked" "$(query list | tr '\n' ' ')"
    pointer key:Return wait:2
    away; shot added
    [ "$(sqlite3 "$STHOME/chatapp.db" "select Name || '/' || City from Customers")" = "Ada/London" ]
    expect_true $? "Yes: the record is added" "$(sqlite3 "$STHOME/chatapp.db" 'select * from Customers' 2>&1)"
    # another: No
    pointer type:add key:space type:bob key:Return wait:2 key:Escape wait:2
    away; shot declined
    [ "$(sqlite3 "$STHOME/chatapp.db" "select count(*) from Customers")" = 1 ] \
        && tail -1 "$STHOME/requests.log" | python3 -c "import json, sys; r = json.load(sys.stdin)['body']['messages'][-1]['content'][0]
sys.exit(not (r.get('is_error') is True and r['content'].startswith('The person using the app said no')))"
    expect_true $? "No: nothing added, and Claude is told so" "$(sqlite3 "$STHOME/chatapp.db" 'select * from Customers' 2>&1; tail -1 "$STHOME/requests.log" | head -c 600)"
    # a new conversation fills in the form (read_form, set_element x2, then save: Yes)
    pointer type:fill key:space type:the key:space type:form key:Return wait:2.5
    away; shot fill-confirm
    pointer key:Return wait:2
    away; shot filled
    [ "$(sqlite3 "$STHOME/chatapp.db" "select Name || '/' || City from Customers order by id desc limit 1")" = "Grace/Paris" ]
    expect_true $? "Claude fills in the form's boxes and saves it (asked first)" "$(sqlite3 "$STHOME/chatapp.db" 'select * from Customers' 2>&1)"
    # Markdown in an answer
    pointer type:hello key:Return wait:2
    away; shot markdown
}

# --- Wayland Studio: a Graph from the Toolbox, its Graph Editor, the app showing a table as a pie ---
suite_studiograph() {
    say "studiograph: Wayland Studio: a Graph from the Toolbox, the Graph Editor (Type, Display, Data, preview), the app's pie, a click on a slice"
    [ -x "$BUILD/win95studio" ] && command -v python3 >/dev/null && command -v magick >/dev/null || { bad "studiograph" "not built, or no python3/magick"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    # graphs.w95proj's Sales table and records, and an empty form
    python3 - "$REPO/tests/studio/graphs.w95proj" "$STHOME/contacts.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["app"].update(name="salesapp", title="Sales")
p["database"]["file"] = "sales.db"
p["forms"] = [{"name": "Main", "width": 520, "height": 340, "props": {"title": "Sales"}, "code": {}, "controls": []}]
json.dump(p, open(sys.argv[2], "w"), indent=1)
PY
    cat >"$STHOME/seed.js" <<'JS'
[["North", 100], ["South", 50], ["North", 25], ["East", 80], ["South", 10], ["West", 5]].forEach(function (r) {
    Db.insert("Sales", { Region: r[0], Amount: r[1], Sold: "2026-01-05", Units: 1, Paid: true });
});
Test.out(Db.count("Sales"));
JS
    ( cd "$STHOME" && QT_QPA_PLATFORM=offscreen "$BUILD/win95apprun" --eval seed.js contacts.w95proj >/dev/null 2>&1 )
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$STHOME/contacts.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # Graph in the Toolbox (double-click): the Graph Editor opens at once, on Type
    pointer click:69,143 wait:0.5 $(sttool Graph) wait:1
    away; shot editor-type
    # Pie; Data: Sales, its Region as labels, the sum of Amount; Display: a title, values on it
    pointer click:285,350 wait:0.3 click:350,215 wait:0.4
    pointer click:450,271 wait:0.4 key:Down key:Down key:Return wait:0.5
    pointer click:450,299 wait:0.4 key:Down key:Down key:Down key:Return wait:0.5
    pointer click:400,355 wait:0.4 key:Down key:Down key:Down key:Down key:Return wait:0.8
    away; shot editor-data
    pointer click:305,215 wait:0.4 click:450,243 wait:0.2 type:sales key:space type:by key:space type:region \
        click:256,495 wait:0.6
    away; shot editor-display
    pointer click:742,588 wait:0.6 key:ctrl+s wait:0.5
    [ "$(stjson Main graph1 'c["type"] == "Graph" and c["props"]["graph"] == {"type": "Pie", "title": "sales by region", "showValues": True, "table": "Sales", "labelField": "Region", "series": [{"field": "Amount", "aggregate": "sum"}]}')" = True ]
    expect_true $? "Graph in the Toolbox: the Graph Editor at once; Pie, Sales by Region, the sum of Amount, a title and values: in the project" \
        "$(stjson Main graph1 c)"
    away; shot designer
    # its clicked code (double-click it: the code window) puts the slice's label in the form's title
    pointer click:$(stf 264 174) click:$(stf 264 174) wait:0.8 key:ctrl+a type:form key:period type:title key:space key:equal \
        key:space type:graph1 key:period type:clicked key:shift+l type:abel wait:0.3 key:Escape key:ctrl+s wait:0.5
    [ "$(stjson Main graph1 'c["events"].get("clicked")')" = "form.title = graph1.clickedLabel" ]
    expect_true $? "its clicked code" "$(stjson Main graph1 c)"
    # the app: Sales's records as a pie (North 125, South 60, East 80, West 5)
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of salesapp)" -ge 1 ] && break; sleep 0.25; done
    sleep 2
    query list | grep -q "^Sales|salesapp|"
    expect_true $? "F5: the app opens" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot running
    expect_pixel "North's slice, the first (Windows: lavender), top right of the middle" running $(stapp 250 140 | tr ',' ' ') 9999ff
    expect_pixel "South's, the second (Windows: plum)" running $(stapp 202 225 | tr ',' ' ') 993366
    pointer click:$(stapp 202 225) wait:0.8
    query list | grep -q "^South|salesapp|"
    expect_true $? "a click on South's slice: clicked, with graph1.clickedLabel South" "$(query list | tr '\n' ' ')"
    away; shot clicked
}

# --- Wayland Studio: a stock graph in the Graph Editor (Type, Data, Stock), the app's candles ---
# --- Wayland Studio's Source Control, through Repositories' D-Bus service --------------
# A project in a folder that isn't a repository yet: started as one, committed,
# published to (stand-in) GitHub, a branch made, committed, merged, pushed; and
# Repositories, asked by the Studio, shows it.
# --- the form designer with Tabs and a StatusBar: elements dropped on a page, a tab clicked,
# the bar along the bottom ---
suite_studioforms() {
    say "studioforms: the form designer: Tabs and what's on their pages, a StatusBar along the bottom"
    [ -x "$BUILD/win95studio" ] || { bad "win95studio" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    python3 - "$STHOME/contacts.w95proj" <<'PY'
import json, sys
json.dump({"format": 1, "app": {"name": "forms", "title": "Forms", "version": "1.0", "startForm": "Main"}, "database": {"driver": "sqlite", "file": "forms.db"},
           "tables": [], "forms": [{"name": "Main", "width": 440, "height": 320, "props": {"title": "Forms"}, "code": {}, "controls": []}]}, open(sys.argv[1], "w"))
PY
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$STHOME/contacts.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # (the form's inside starts at 177,197 on the canvas)
    stform() { echo "$((177 + $1)) $((197 + $2))"; }
    pointer $(sttool TabControl 1)
    drag $(stform 16 16) $(stform 336 216)
    away; shot tabs
    pointer $(sttool Button 1)
    drag $(stform 40 64) $(stform 120 96)
    away; shot button
    pointer key:ctrl+s wait:0.6
    [ "$(stjson Main tabControl1 'c["type"]')" = TabControl ] && [ "$(stjson Main button1 '(c["props"].get("tabControl"), c["props"].get("tabPage", 0))')" = "('tabControl1', 0)" ]
    expect_true $? "a Button drawn on the Tabs' page is on that page" "$(stjson Main button1 c)"
    away; shot saved
    # its second tab, clicked: that page, without the Button, and a TextBox put there
    pointer click:$(stform 90 27 | tr ' ' ,) wait:0.5
    away; shot page2
    expect_pixel "a click on the second tab shows its page: the Button's gone from sight" page2 $(stform 60 65) c0c0c0
    pointer $(sttool TextBox 1)
    drag $(stform 40 120) $(stform 200 144)
    pointer key:ctrl+s wait:0.6
    [ "$(stjson Main textBox1 '(c["props"].get("tabControl"), c["props"].get("tabPage"))')" = "('tabControl1', 1)" ]
    expect_true $? "a TextBox drawn there is on the second page" "$(stjson Main textBox1 c)"
    # a StatusBar: along the bottom, as wide as the form
    pointer $(sttool StatusBar 2) wait:0.5
    pointer key:ctrl+s wait:0.6
    away; shot statusbar
    [ "$(stjson Main statusBar1 '(c["x"], c["width"] - f["width"], c["y"] + c["height"] - f["height"])')" = "(0, 0, 0)" ]
    expect_true $? "a StatusBar lies along the bottom" "$(stjson Main statusBar1 c)"
    # the Tabs moved: what's on both pages goes along
    drag $(stform 300 180) $(stform 332 188)
    pointer key:ctrl+s wait:0.6
    away; shot moved
    [ "$(stjson Main tabControl1 '(c["x"], c["y"])')" = "(48, 24)" ] && [ "$(stjson Main button1 '(c["x"], c["y"])')" = "(72, 72)" ] \
        && [ "$(stjson Main textBox1 '(c["x"], c["y"])')" = "(72, 128)" ]
    expect_true $? "the Tabs moved: the elements on both pages go with it" "$(stjson Main tabControl1 '[(c["name"], c["x"], c["y"]) for c in f["controls"]]')"
    # deleted: they go too, and Undo brings them all back
    pointer key:Delete wait:0.4 key:ctrl+s wait:0.6
    gone=$(stjson Main statusBar1 '[c["name"] for c in f["controls"]]')
    pointer key:ctrl+z wait:0.4 key:ctrl+s wait:0.6
    [ "$gone" = "['statusBar1']" ] && [ "$(stjson Main statusBar1 'len(f["controls"])')" = 4 ]
    expect_true $? "deleted, with what's on it; Undo brings it all back" "$gone, $(stjson Main statusBar1 'len(f["controls"])')"
}

# --- breakpoints: a running app paused at a line, stepped through, its variables read ---
suite_studiodebug() {
    say "studiodebug: Wayland Studio's breakpoints: pausing, stepping, variables, errors"
    [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95apprun" ] || { bad "win95studio" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    python3 "$REPO/tests/studio/debugging.py" "$STHOME"
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$STHOME/debug.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    away; shot open
    # (a line of the code is 13 high, the first at 211)
    stline() { echo $((211 + 13 * ($1 - 1))); }
    pointer click:253,234 click:253,234 wait:0.8
    pointer click:65,$(stline 3) wait:0.3
    away; shot code
    expect_pixel "a click beside a comment: the breakpoint's on the next line with code" code 56 $(stline 5) c00000
    pointer key:F5 wait:2
    pointer click:$(stapp 76 36) wait:1.2
    away; shot paused
    expect_pixel "the app's button: paused at the breakpoint, its line shown" paused 700 $(stline 5) ffff80
    [ ! -e "$STHOME/step.txt" ]; expect_true $? "nothing after it has run"
    # (the Studio has come to the front: its keys work)
    pointer key:F8 wait:0.8
    away; shot into
    expect_pixel "F8: into the function given to forEach" into 700 $(stline 6) ffff80
    pointer key:F8 wait:0.8
    away; shot shared
    expect_pixel "F8 again: into Shared Code's twice()" shared 700 $(stline 3) ffff80
    # Look at: what JavaScript gives there
    pointer click:800,700 wait:0.2 'type:App.writeTextFile("~/look.txt",String(n+10))' key:Return wait:0.8
    away; shot look
    [ "$(cat "$STHOME/look.txt" 2>&1)" = 11 ]; expect_true $? "Look at: worked out where it's paused (n is 1)" "$(cat "$STHOME/look.txt" 2>&1)"
    pointer key:ctrl+shift+F8 wait:0.8
    away; shot out
    expect_pixel "Ctrl+Shift+F8: out again, to what comes after the call" out 700 $(stline 7) ffff80
    pointer key:F5 wait:1.2
    away; shot on
    [ "$(cat "$STHOME/step.txt" 2>&1)" = "Ann 6" ]; expect_true $? "F5: it goes on, to the end" "$(cat "$STHOME/step.txt" 2>&1)"
    expect_pixel "and nothing's marked as paused" on 700 $(stline 5) ffffff
    # a breakpoint in what's called for each: each time (F9 on the line the cursor's on)
    pointer click:300,$(stline 5) wait:0.2 key:F9 wait:0.2 click:300,$(stline 6) wait:0.2 key:F9 wait:0.3
    away; shot moved
    expect_pixel "F9: the breakpoint there taken off" moved 56 $(stline 5) "$(pixel moved 56 $(stline 8))"
    expect_pixel "and one on" moved 56 $(stline 6) c00000
    rm -f "$STHOME/step.txt"
    pointer click:290,783 wait:0.6 click:$(stapp 76 36) wait:1
    pointer click:800,700 wait:0.2 'type:App.writeTextFile("~/total.txt",String(total))' key:Return wait:0.6 key:F5 wait:0.8
    first=$(cat "$STHOME/total.txt" 2>&1)
    pointer key:F5 wait:0.8
    away; shot third
    [ "$first" = 2 ] && [ "$(cat "$STHOME/total.txt" 2>&1)" = 6 ] && [ ! -e "$STHOME/step.txt" ]
    expect_true $? "it pauses there each time round (total is 0, 2, then 6), F5 to the next" "$first, $(cat "$STHOME/total.txt" 2>&1)"
    pointer key:F5 wait:1
    [ "$(cat "$STHOME/step.txt" 2>&1)" = "Ann 6" ]; expect_true $? "then on to the end" "$(cat "$STHOME/step.txt" 2>&1)"
    pointer click:300,$(stline 1) wait:0.2 key:Home wait:0.1 key:Return wait:0.4
    away; shot typed
    expect_pixel "a line typed in above: the breakpoint goes down with its own" typed 56 $(stline 7) c00000
    pointer key:ctrl+z wait:0.4
    # Pause on Errors (Run's menu), and End while it's paused
    pointer click:65,$(stline 6) wait:0.3
    pointer click:261,66 wait:0.4 key:Down key:Down key:Down key:Down key:Down key:Return wait:0.4
    pointer click:290,783 wait:0.6 click:$(stapp 76 36) wait:1.2
    away; shot error
    expect_pixel "Pause on Errors: paused at the mistake" error 700 $(stline 10) ffff80
    pointer click:472,94 wait:2.5
    away; shot ended
    [ "$(windows_of win95apprun)" = 0 ] && [ "$(windows_of win95studio)" = 1 ]
    expect_true $? "End, while it's paused: the app ends" "$(query list | tr '\n' ' ')"
}

# --- an app's help, written in the Markdown Editor ----------------------------------
suite_studiohelp() {
    say "studiohelp: Wayland Studio: Project > Add Help Page makes the help's first page and opens it in the Markdown Editor; another, linked from it; the Project window lists them"
    [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95markdown" ] || { bad "studiohelp" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME/money"
    cp "$REPO/tests/studio/contacts.w95proj" "$STHOME/money/money.w95proj"
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_MARKDOWN_DEBUG=1 "$BUILD/win95studio" "$STHOME/money/money.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    H=$STHOME/money/money.help
    # Project > Add Help Page (after Add Form, Add Table and Shared Code)
    pointer click:171,66 wait:0.4 key:Down key:Down key:Down key:Down key:Return wait:2
    for _ in $(seq 20); do [ "$(windows_of win95markdown)" -ge 1 ] && break; sleep 0.25; done
    away; shot first
    grep -qx "# Contacts Help" "$H/index.md" 2>/dev/null && [ "$(windows_of win95markdown)" -ge 1 ]
    expect_true $? "the first page: index.md, headed with the app's title, open in the Markdown Editor" "$(cat "$H/index.md" 2>&1)"
    # back to the Studio (its taskbar button), another page, by its title
    pointer click:150,783 wait:0.6 click:171,66 wait:0.4 key:Down key:Down key:Down key:Down key:Return wait:0.8
    away; shot ask
    pointer type:paying\ a\ bill key:Return wait:2
    for _ in $(seq 20); do [ "$(windows_of win95markdown)" -ge 2 ] && break; sleep 0.25; done
    [ -f "$H/paying-a-bill.md" ] && grep -qx "# paying a bill" "$H/paying-a-bill.md" && grep -qF -- "- [paying a bill](paying-a-bill.md)" "$H/index.md" \
        && [ "$(windows_of win95markdown)" -ge 2 ]
    expect_true $? "another page, by its title: its file, a link to it on the first page, open in the Markdown Editor" "$(ls "$H" 2>&1; cat "$H/index.md" 2>&1)"
    grep -q "read again $H/index.md" "$WORK/$SUITE-studio.log"
    expect_true $? "the first page, open in the Markdown Editor, read again with its new link (it had no changes of its own)" "$(grep -v '^qml: checkbox\|^qml: linkat' "$WORK/$SUITE-studio.log" | tail -5)"
    pointer click:150,783 wait:2.5
    away; shot tree
    [ "$(magick "$WORK/$SUITE-tree.png" -crop 240x60+634+240 -colorspace gray -threshold 40% -negate -format '%[fx:int(mean*w*h)]' info:)" -gt 150 ]
    expect_true $? "the Project window lists the help's pages under Help" ""
}

# --- the Assistant's chats, kept beside the project -----------------------------------
suite_studiochats() {
    say "studiochats: Wayland Studio's Assistant: History lists the chats kept with the project, opens one; New keeps it"
    [ -x "$BUILD/win95studio" ] || { bad "studiochats" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME/money/money.chats"
    cp "$REPO/tests/studio/contacts.w95proj" "$STHOME/money/money.w95proj"
    cat >"$STHOME/money/money.chats/2026-12-01-100000.json" <<'J'
{"title": "add a Bills table", "provider": "ollama", "model": "qwen3:8b", "started": "2026-12-01T10:00:00", "updated": "2026-12-01T10:05:00",
 "transcript": [{"kind": "user", "text": "add a Bills table"}, {"kind": "tool", "tool": "put_table Bills", "ok": true, "text": ""},
                {"kind": "assistant", "text": "I added the Bills table with Payee, Amount and Due Date."}],
 "context": {"messages": [{"role": "user", "content": "add a Bills table"}, {"role": "assistant", "content": "I added the Bills table with Payee, Amount and Due Date."}]}}
J
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$STHOME/money/money.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    pointer key:ctrl+shift+a wait:1
    away; shot pane
    pointer click:1144,119 wait:0.6
    away; shot history
    [ "$(magick "$WORK/$SUITE-history.png" -crop 120x14+1027+160 -colorspace gray -threshold 40% -negate -format '%[fx:int(mean*w*h)]' info:)" -gt 60 ]
    expect_true $? "History: the chats kept with the project (its title and when)" ""
    pointer key:Down key:Down key:Return wait:2.5
    away; shot opened
    [ "$(magick "$WORK/$SUITE-opened.png" -crop 300x80+902+220 -colorspace gray -threshold 40% -negate -format '%[fx:int(mean*w*h)]' info:)" -gt 300 ] \
        && grep -q '"updated": "2026-12-01T10:05:00"' "$STHOME/money/money.chats/2026-12-01-100000.json"
    expect_true $? "a chat opened from History: what was said shown (and only read, it isn't marked as changed)" "$(head -c 300 "$STHOME/money/money.chats/2026-12-01-100000.json")"
    pointer click:1182,119 wait:1
    away; shot new
    [ "$(magick "$WORK/$SUITE-new.png" -crop 300x80+902+220 -colorspace gray -threshold 40% -negate -format '%[fx:int(mean*w*h)]' info:)" -lt 100 ] \
        && [ "$(ls "$STHOME/money/money.chats" | wc -l)" -eq 1 ]
    expect_true $? "New: an empty chat, the last one kept as it was" "$(ls "$STHOME/money/money.chats")"
}

# --- the Assistant's conversation and what's asked: scrolling, lines, attachments -------------
INPUT_XY=1040,700   # what's asked (its bottom line), in the Assistant pane
ATTACH_XY=911,699   # its paperclip (Attach...)
asay() { grep "assistant: $1" "$WORK/$SUITE-studio.log" | tail -1; }  # the pane's last word on it (W95_ASSISTANT_DEBUG)
suite_studioassist() {
    say "studioassist: Wayland Studio's Assistant: the conversation stays at the end as it comes (and where it's read), Shift+Enter, pictures pasted and files attached"
    [ -x "$BUILD/win95studio" ] && command -v python3 >/dev/null || { bad "studioassist" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME/money/money.chats" "$STHOME/pics"
    cp "$REPO/tests/studio/contacts.w95proj" "$STHOME/money/money.w95proj"
    # a long conversation kept, its last words "the very end"
    python3 - "$STHOME/money/money.chats/2026-12-01-100000.json" <<'P'
import json, sys
t = []
for i in range(30):
    t.append({"kind": "user", "text": "question %d" % i})
    t.append({"kind": "tool", "tool": "put_table T%d" % i, "ok": True, "text": ""})
    t.append({"kind": "assistant", "text": "Answer %d.\n\n- one point\n- another point\n\n```\ncode line\n```\n\nAnd a long paragraph that wraps over several lines in the narrow pane, said again and again so it does." % i})
t.append({"kind": "assistant", "text": "the very end"})
json.dump({"title": "a long one", "provider": "ollama", "model": "mock-vision", "started": "2026-12-01T10:00:00",
           "updated": "2026-12-01T10:05:00", "transcript": t, "context": {"messages": []}}, open(sys.argv[1], "w"))
P
    python3 -c "
import struct, zlib, sys
def png(w, h, rgb):
    raw = b''.join(b'\x00' + bytes(rgb) * w for _ in range(h))
    c = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(raw)) + c(b'IEND', b'')
open(sys.argv[1], 'wb').write(png(60, 40, (0, 160, 0)))" "$STHOME/pics/green.png"
    echo "some notes" >"$STHOME/pics/notes.txt"
    python3 "$REPO/tests/studio/mockollama.py" "$WORK/$SUITE-port" "$WORK/$SUITE-requests.log" 2>"$WORK/$SUITE-mock.err" &
    PIDS+=($!)
    for _ in $(seq 50); do [ -s "$WORK/$SUITE-port" ] && break; sleep 0.1; done
    mkdir -p "$CONFIG/win95-wayland"
    printf '[assistant]\nprovider=ollama\nollamaUrl=http://127.0.0.1:%s\nmodel=mock-vision\n' "$(cat "$WORK/$SUITE-port")" \
        >"$CONFIG/win95-wayland/win95studio.conf"
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        W95_ASSISTANT_DEBUG=1 "$BUILD/win95studio" "$STHOME/money/money.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    pointer key:ctrl+shift+a wait:1
    pointer click:1144,119 wait:0.6 key:Down key:Down key:Return wait:2
    away; shot opened
    local v y end
    v=$(asay "view y"); y=$(awk '{print $6}' <<<"$v"); end=$(awk '{print $8}' <<<"$v")
    [ -n "$end" ] && [ "$end" -gt 1000 ] && [ "$y" = "$end" ] && grep -q "pinned true entries 91" <<<"$v"
    expect_true $? "a long chat opened: shown at its end (the last message all there)" "$v"
    # scrolled up with the wheel: left there
    pointer move:1050,400 wheel:-5 wait:1
    v=$(asay "view y"); y=$(awk '{print $6}' <<<"$v")
    [ -n "$y" ] && [ "$y" -lt "$end" ] && grep -q "pinned false" <<<"$v"
    expect_true $? "the wheel scrolls it up, and it stays there" "$v"
    pointer wheel:40 wait:1
    v=$(asay "view y"); y=$(awk '{print $6}' <<<"$v")
    [ "$y" = "$end" ] && grep -q "pinned true" <<<"$v"
    expect_true $? "and down again all the way to the end" "$v"

    # what's asked: Shift+Enter a new line (the box grows), Enter sends
    pointer click:$INPUT_XY wait:0.3 type:"first line" key:shift+Return type:"second line" key:shift+Return type:"hello" wait:0.6
    away; shot lines
    v=$(asay "input height"); local h=${v##* }
    [ -n "$h" ] && [ "${h%.*}" -gt 40 ]
    expect_true $? "Shift+Enter: a new line, the box taller to show them" "$v"
    # a picture pasted (a program copies one), a file attached
    start_probe A qt cc0000 || return
    query activate A; sleep 0.3; pointer type:c; probe_cmd A "copy-image 40x30 cc0000"; sleep 1
    query activate "money.w95proj - Wayland Studio"; sleep 0.5
    pointer click:$INPUT_XY wait:0.3 key:End key:ctrl+v wait:1
    v=$(asay "pending")
    grep -q 'attachments/screenshot-[0-9]*-[0-9]*.png' <<<"$v" && ls "$STHOME/money/attachments/"screenshot-*.png >/dev/null 2>&1
    expect_true $? "Ctrl+V with a picture on the clipboard: saved in the project's attachments/, waiting to go" "$v $(ls "$STHOME/money/attachments" 2>&1)"
    pointer click:$ATTACH_XY wait:1 type:"pics/green.png" key:Return wait:1
    pointer click:$ATTACH_XY wait:1 type:"pics/notes.txt" key:Return wait:1
    away; shot attached
    v=$(asay "pending")
    grep -q 'attachments/green.png' <<<"$v" && grep -q 'attachments/notes.txt' <<<"$v" && [ -f "$STHOME/money/attachments/green.png" ]
    expect_true $? "Attach...: the files picked copied there too" "$v"
    local made; made=$(asay "view y" | awk '{print $NF}')
    pointer click:$INPUT_XY wait:0.2 key:Return wait:3
    away; shot sent
    v=$(asay "view y")
    python3 - "$WORK/$SUITE-requests.log" <<'P'
import json, sys
r = json.loads(open(sys.argv[1]).readlines()[-1])
m = [m for m in r["messages"] if m["role"] == "user"][-1]
c = m["content"]
assert "first line\nsecond line\nhello" in c, c[-300:]
assert "attachments/green.png" in c and "attachments/notes.txt" in c and "attachments/screenshot-" in c, c[-300:]
assert len(m.get("images", [])) == 2, len(m.get("images", []))
P
    expect_true $? "Enter sends the lines, the pictures with them (a model that sees), every file named" "$(tail -c 400 "$WORK/$SUITE-requests.log")"
    # (the answer came in pieces: each entry made once, not the list again for each piece)
    local now; now=$(awk '{print $NF}' <<<"$v")
    grep -q "pinned true" <<<"$v" && [ -n "$made" ] && [ $((now - made)) -le 4 ] && [ "$(awk '{print $6}' <<<"$v")" = "$(awk '{print $8}' <<<"$v")" ]
    expect_true $? "the answer streams in at the end without making the conversation again (no flashing)" "before: made $made; after: $v"
    [ "$(green_in sent 300x500+900+100)" -gt 200 ]
    expect_true $? "the message sent shows the picture attached" ""
}

green_in() { magick "$WORK/$SUITE-$1.png" -crop "$2" -fx '(g-r>0.15&&g-b>0.15)?1:0' -format '%[fx:int(mean*w*h)]' info:; } # SHOT WxH+X+Y
suite_studiogit() {
    say "studiogit: Wayland Studio's Source Control through Repositories (org.wayland95.Repositories): start, commit, publish, branch, merge, push"
    [ -x "$BUILD/win95studio" ] && [ -x "$BUILD/win95repos" ] || { bad "studiogit" "not built"; return; }
    fresh
    start_shell || return
    repos_setup
    local proj=$RHOME/money
    mkdir -p "$proj" && cp "$REPO/tests/studio/contacts.w95proj" "$proj/money.w95proj"
    # Repositories as D-Bus starts it: no window until one's asked for
    HOME=$RHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        PATH=$REPO/tests/fakes-gh:$PATH FAKE_GH=$FAKE_GH W95_REPOS_DEBUG=1 "$BUILD/win95repos" --service >"$WORK/$SUITE-repos.log" 2>&1 &
    PIDS+=($!)
    sleep 1
    [ "$(windows_of win95repos)" -eq 0 ]
    expect_true $? "Repositories as a service: no window" "$(query list | tr '\n' ' ')"
    HOME=$RHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        PATH=$REPO/tests/fakes-gh:$PATH FAKE_GH=$FAKE_GH \
        "$BUILD/win95studio" "$proj/money.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    pointer key:ctrl+shift+g wait:1.5
    away; shot start
    query list | grep -q "^Source Control - money|win95studio|"
    expect_true $? "File > Source Control (Ctrl+Shift+G): its window" "$(query list | tr '\n' ' ')"
    # Start a Repository: the project's files to commit, a .gitignore leaving out its data
    pointer click:176,186 wait:1.5
    away; shot started
    [ -d "$proj/.git" ] && grep -qx '/contacts.db' "$proj/.gitignore" && grep -qx '\*.deb' "$proj/.gitignore"
    expect_true $? "Start a Repository: one, with a .gitignore leaving out the app's data and what's made from it" "$(cat "$proj/.gitignore" 2>&1)"
    [ "$(magick "$WORK/$SUITE-started.png" -crop 200x30+110+200 -colorspace gray -threshold 40% -negate -format '%[fx:int(mean*w*h)]' info:)" -gt 40 ]
    expect_true $? "the project's files are listed to commit" ""
    # a file's changes; then Commit (the summary typed)
    pointer click:200,228 wait:1
    away; shot diff
    [ "$(green_in diff 400x200+346+180)" -gt 200 ]
    expect_true $? "a file's changes: a new one's lines, green" ""
    pointer click:460,547 wait:0.3 type:"first version" wait:0.3 click:176,599 wait:2.5
    away; shot committed
    [ "$(git -C "$proj" log --format=%s 2>&1)" = "first version" ] && [ -z "$(git -C "$proj" status --porcelain)" ]
    expect_true $? "Commit: everything committed, with its summary" "$(git -C "$proj" log --format=%s 2>&1; git -C "$proj" status --short)"
    # Publish to GitHub (private): made there, and pushed
    pointer click:511,129 wait:3
    away; shot published
    [ "$(git --git-dir="$FAKE_GH/remotes/tester/money.git" log --format=%s main 2>&1)" = "first version" ] \
        && grep -q '"nameWithOwner": "tester/money"' "$FAKE_GH/state.json" && grep -q 'repo	create	money	--source	.*--private' "$FAKE_GH/log"
    expect_true $? "Publish to GitHub: a private repository made from it, the commit pushed" "$(tail -3 "$FAKE_GH/log")"
    # Branches: a new one (switched to), a commit on it
    pointer click:238,155 wait:0.8 click:255,241 wait:0.2 type:bills wait:0.2 click:420,241 wait:2
    away; shot branched
    [ "$(git -C "$proj" branch --show-current)" = bills ]
    expect_true $? "Branches: a new branch, switched to" "$(git -C "$proj" branch -a 2>&1)"
    printf 'Rent: the 1st\n' >"$proj/notes.md"
    pointer click:110,155 wait:0.3 click:445,99 wait:1.5 click:460,547 wait:0.3 type:"add notes" wait:0.3 click:176,599 wait:2.5
    [ "$(git -C "$proj" log -1 --format=%s bills 2>&1)" = "add notes" ]
    expect_true $? "a commit on the new branch (Refresh shows the file made outside the Studio)" "$(git -C "$proj" log --oneline --all 2>&1)"
    # a pull request for it: the branch pushed first, then asked for
    pointer click:293,155 wait:0.8
    away; shot prtab
    pointer click:488,205 wait:0.2 type:"bills from the calendar" wait:0.2 click:460,340 wait:0.2 type:"adds the notes" wait:0.2 click:172,436 wait:3
    away; shot pr
    git --git-dir="$FAKE_GH/remotes/tester/money.git" rev-parse -q --verify refs/heads/bills >/dev/null \
        && grep -q 'pr	create	--title	bills from the calendar	--body	adds the notes	--head	bills' "$FAKE_GH/log"
    expect_true $? "Pull Request: the branch pushed, the pull request made" "$(grep pr "$FAKE_GH/log")"
    # back on main, the branch merged in, pushed
    pointer click:238,155 wait:0.8 click:228,209 wait:2 click:422,314 wait:2.5
    away; shot merged
    [ "$(git -C "$proj" branch --show-current)" = main ] && [ "$(git -C "$proj" log -1 --format=%s main)" = "add notes" ]
    expect_true $? "Branches: switched back to main; bills merged into it" "$(git -C "$proj" log --oneline --all --graph 2>&1)"
    pointer click:390,99 wait:2.5
    [ "$(git --git-dir="$FAKE_GH/remotes/tester/money.git" log -1 --format=%s main 2>&1)" = "add notes" ]
    expect_true $? "Push: GitHub's main has the merge" "$(git --git-dir="$FAKE_GH/remotes/tester/money.git" log --oneline main 2>&1)"
    # Open in Repositories: its window, on this repository
    pointer click:540,99 wait:3
    away; shot repos
    query list | grep -q "^tester/money - Repositories|win95repos|"
    expect_true $? "Open in Repositories: Repositories' window, on the project's repository" "$(query list | tr '\n' ' ')"
    # another program merges through the service, and the two branches clash: the
    # Studio's window (told by Repositories) shows the merge and the file to fix
    git -C "$proj" switch -q -c other && printf 'Rent: the 2nd\n' >"$proj/notes.md" && git -C "$proj" commit -qam "2nd" \
        && git -C "$proj" switch -q main && printf 'Rent: the 3rd\n' >"$proj/notes.md" && git -C "$proj" commit -qam "3rd"
    out=$(DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS gdbus call --session -d org.wayland95.Repositories -o /org/wayland95/Repositories \
              -m org.wayland95.Repositories.Merge "$proj" other 2>&1)
    case "$out" in *conflicts*notes.md*'ok\":false'*) ok "Merge over D-Bus: stopped, notes.md to fix" ;; *) bad "Merge over D-Bus: stopped, notes.md to fix" "$out" ;; esac
    pointer click:305,783 wait:0.8 click:110,155 wait:1.5
    away; shot conflict
    expect_pixel "the Studio's window shows the merge (its bar)" conflict 600 182 !c0c0c0
    pointer click:770,190 wait:2
    ! git -C "$proj" rev-parse -q --verify MERGE_HEAD >/dev/null && [ -z "$(git -C "$proj" status --porcelain)" ]
    expect_true $? "Abort Merge: as it was before" "$(git -C "$proj" status 2>&1 | head -5)"
}

suite_studiostock() {
    say "studiostock: Wayland Studio: a Candlestick graph in the Graph Editor (its fields, an SMA, Volume and RSI), the app's candles, a click on one"
    [ -x "$BUILD/win95studio" ] && command -v python3 >/dev/null && command -v magick >/dev/null || { bad "studiostock" "not built, or no python3/magick"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"
    # stocks.w95proj's tables, thirty days of bars, and an empty form
    python3 - "$REPO/tests/studio/stocks.w95proj" "$STHOME/contacts.w95proj" <<'PY'
import json, sys
p = json.load(open(sys.argv[1]))
p["app"].update(name="stockapp", title="Stocks")
p["database"]["file"] = "stocks.db"
p["forms"] = [{"name": "Main", "width": 520, "height": 340, "props": {"title": "Stocks"}, "code": {}, "controls": []}]
json.dump(p, open(sys.argv[2], "w"), indent=1)
PY
    cat >"$STHOME/seed.js" <<'JS'
var p = 20;
for (var d = 1; d <= 30; ++d) {
    var o = p, c = o + (d % 4 === 0 ? -1.5 : d % 3 === 0 ? -0.5 : 1);
    Db.insert("Bars", { Day: "2026-03-" + (d < 10 ? "0" : "") + d, Open: o, High: Math.max(o, c) + 0.6, Low: Math.min(o, c) - 0.4,
                        Close: c, Volume: 1000 + d * 50 });
    p = c;
}
Test.out(Db.count("Bars"));
JS
    ( cd "$STHOME" && QT_QPA_PLATFORM=offscreen "$BUILD/win95apprun" --eval seed.js contacts.w95proj >/dev/null 2>&1 )
    HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95studio" "$STHOME/contacts.w95proj" >"$WORK/$SUITE-studio.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do [ "$(windows_of win95studio)" -ge 1 ] && break; sleep 0.25; done
    sleep 1.5
    # Graph in the Toolbox (double-click): the Graph Editor; Candlestick
    pointer click:69,143 wait:0.5 $(sttool Graph) wait:1
    pointer click:537,334 wait:0.4
    away; shot editor-type
    # Data: Bars, a bar a Day, its Close, Open, High, Low and Volume
    pointer click:350,215 wait:0.4
    pointer click:450,272 wait:0.4 key:Down key:Down key:Down key:Return wait:0.5
    pointer click:450,300 wait:0.4 key:Down key:Down key:Down key:Return wait:0.5
    pointer click:450,356 wait:0.4 key:Down key:Down key:Down key:Down key:Down key:Down key:Return wait:0.3
    pointer click:450,382 wait:0.4 key:Down key:Down key:Down key:Return wait:0.3
    pointer click:450,408 wait:0.4 key:Down key:Down key:Down key:Down key:Return wait:0.3
    pointer click:450,434 wait:0.4 key:Down key:Down key:Down key:Down key:Down key:Return wait:0.3
    pointer click:450,460 wait:0.4 key:Down key:Down key:Down key:Down key:Down key:Down key:Down key:Return wait:0.8
    away; shot editor-data
    # Stock: an SMA (20, as it starts) over the prices, Volume and an RSI (14) under them, the latest 25
    pointer click:395,215 wait:0.4
    pointer click:425,275 wait:0.4 key:Down key:Down key:Return wait:0.3
    pointer click:373,355 wait:0.2
    pointer click:425,381 wait:0.4 key:Down key:Down key:Return wait:0.3
    pointer click:395,465 wait:0.2 type:25 wait:0.8
    away; shot editor-stock
    pointer click:742,588 wait:0.6 key:ctrl+s wait:0.5
    [ "$(stjson Main graph1 'c["props"]["graph"] == {"type": "Candlestick", "table": "Bars", "labelField": "Day", "groupDates": "day", "closeField": "Close", "openField": "Open", "highField": "High", "lowField": "Low", "volumeField": "Volume", "overlays": ["SMA 20"], "studies": ["Volume", "RSI 14"], "showLast": 25}')" = True ]
    expect_true $? "the Graph Editor: Candlestick, Bars a Day, its five fields, an SMA, Volume and RSI, the latest 25: in the project" \
        "$(stjson Main graph1 c)"
    away; shot designer
    # the app: the bars as candles, the last close (down) in red on the axis, the volume in lavender
    pointer key:F5
    for _ in $(seq 40); do [ "$(windows_of stockapp)" -ge 1 ] && break; sleep 0.25; done
    sleep 2
    query list | grep -q "^Stocks|stockapp|"
    expect_true $? "F5: the app opens" "$(query list | tr '\n' ' ')$(tail -3 "$WORK/$SUITE-studio.log")"
    away; shot running
    colors=$(magick "$WORK/$SUITE-running.png" -crop "320x220+$(stapp 104 64 | tr ',' '+')" +repage -format %c histogram:info:- 2>/dev/null)
    echo "$colors" | grep -qi "#FF0000" && echo "$colors" | grep -qi "#9999FF" && echo "$colors" | grep -qi "#000080"
    expect_true $? "its candles: the last price on the axis (red: down), the volume (lavender), the SMA (navy)" \
        "$(echo "$colors" | sort -rn | head -8 | tr '\n' ' ')"
}

# --- other programs' look: GTK's theme and fonts, browsers' title bars ----------
# (the shell, as the session's desktop: src/programlook.cpp; GNOME's settings
# go to a keyfile in the test's own config, never your dconf)
gkey() { # KEY: its value in the test's GSettings keyfile, as written ('...' for strings)
    sed -n "/^\[org\/gnome\/desktop\/interface\]/,/^\[/s/^$1=//p" "$CONFIG/glib-2.0/settings/keyfile" 2>/dev/null
}
suite_programlook() {
    say "program look: GTK's theme and fonts, browsers' Win95 title bars, the session's fonts"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    fresh
    local home=$WORK/home-$SUITE ff
    ff=$home/.mozilla/firefox
    mkdir -p "$CONFIG/chromium/Default" "$CONFIG/chromium/Profile 1" "$CONFIG/google-chrome/Default" \
        "$ff/abc.default-esr" "$ff/run.other"
    printf '{"browser":{"show_home_button":true},"big":13385000000000001,"profile":{"name":"Me"}}' >"$CONFIG/chromium/Default/Preferences"
    printf '{"browser":{"custom_chrome_frame":true}}' >"$CONFIG/chromium/Profile 1/Preferences"
    printf '{}' >"$CONFIG/google-chrome/Default/Preferences"
    ln -s "somehost-$$" "$CONFIG/google-chrome/SingletonLock"      # (running: this script's process)
    printf '// Mozilla User Preferences\nuser_pref("browser.tabs.inTitlebar", 1);\nuser_pref("x.y", "z");\n' >"$ff/abc.default-esr/prefs.js"
    printf 'user_pref("a", 1);\n' >"$ff/run.other/prefs.js"
    ln -s "127.0.0.1:+$$" "$ff/run.other/lock"
    start_shell --desktop-session || return
    for _ in $(seq 40); do shell_said "Program look: GTK uses" && break; sleep 0.25; done

    # GTK: GNOME's settings name the theme and the desktop's font
    [ "$(gkey gtk-theme)" = "'Wayland95'" ] && [ "$(gkey font-name)" = "'Liberation Sans 8.25'" ] \
        && [ "$(gkey monospace-font-name)" = "'Liberation Mono 10'" ] && [ "$(gkey icon-theme)" = "'Adwaita'" ]
    expect_true $? "GTK's settings: the Wayland95 theme, Liberation Sans 8.25 (the desktop's 11 pixels), Adwaita icons" \
        "$(cat "$CONFIG/glib-2.0/settings/keyfile" 2>/dev/null | tr '\n' ' ')"
    local css=$home/.local/share/themes/Wayland95
    grep -q "@define-color w95_face #c0c0c0;" "$css/gtk-3.0/gtk.css" && grep -q "@define-color w95_title #000080;" "$css/gtk-3.0/gtk.css" \
        && grep -q "Adwaita/gtk-contained.css" "$css/gtk-3.0/gtk.css" && grep -q "Default-light.css" "$css/gtk-4.0/gtk.css"
    expect_true $? "the theme is written for GTK 3 and 4, in the colour scheme's colours" "$(ls -R "$css" 2>&1 | tr '\n' ' ')"

    # browsers: the system title bar, once per profile, not while one runs
    python3 -I - "$CONFIG/chromium" <<'PY'
import json, sys
d = sys.argv[1]
a = json.load(open(d + "/Default/Preferences")); b = json.load(open(d + "/Profile 1/Preferences"))
ok = (a["browser"] == {"show_home_button": True, "custom_chrome_frame": False} and a["big"] == 13385000000000001
      and a["profile"]["name"] == "Me" and b["browser"]["custom_chrome_frame"] is False)
sys.exit(0 if ok else 1)
PY
    expect_true $? "Chromium: its profiles get the system title bar (and keep the rest)" \
        "$(cat "$CONFIG/chromium/Default/Preferences") / $(cat "$CONFIG/chromium/Profile 1/Preferences")"
    [ "$(cat "$CONFIG/google-chrome/Default/Preferences")" = "{}" ]
    expect_true $? "(not Chrome's: it's running)" "$(cat "$CONFIG/google-chrome/Default/Preferences")"
    [ "$(grep -c inTitlebar "$ff/abc.default-esr/prefs.js")" = 1 ] && grep -q '^user_pref("browser.tabs.inTitlebar", 0);$' "$ff/abc.default-esr/prefs.js" \
        && grep -q '^user_pref("x.y", "z");$' "$ff/abc.default-esr/prefs.js"
    expect_true $? "Firefox: its Title Bar box" "$(cat "$ff/abc.default-esr/prefs.js")"
    [ "$(cat "$ff/run.other/prefs.js")" = 'user_pref("a", 1);' ]
    expect_true $? "(not a profile that's open)" "$(cat "$ff/run.other/prefs.js")"
    [ "$(wc -l <"$home/.local/state/wayland95/browser-title-bars")" = 3 ]
    expect_true $? "(each remembered: changing it back in the browser sticks)" "$(cat "$home/.local/state/wayland95/browser-title-bars" 2>&1)"

    # a GTK window with a header bar: a Win95 title bar
    GSETTINGS_BACKEND=keyfile XDG_CONFIG_HOME=$CONFIG XDG_DATA_HOME=$home/.local/share start_probe G headerbar 00cc00 || return
    locate_probe G 300 250 || return
    away; shot gtk
    expect_color "a GTK header bar takes the Win95 title bar (navy)" gtk $((PX + 3)) $((PY - 12)) 000080
    # a new colour scheme reaches it
    printf '[Appearance]\nactiveTitle=#800000\nactiveTitle2=#c06050\n' >>"$CONFIG/wayland95/settings.ini"
    for _ in $(seq 20); do grep -q "w95_title #800000" "$css/gtk-3.0/gtk.css" && break; sleep 0.25; done
    sleep 1; away; shot gtk-brick
    expect_color "the colour scheme changes: GTK's title bar follows (maroon)" gtk-brick $((PX + 3)) $((PY - 12)) 800000
    pointer key:alt+F4 wait:0.5

    # the browsers themselves: the Win95 frame
    local title
    in_compositor chromium --ozone-platform=wayland --user-data-dir="$CONFIG/chromium" --no-first-run \
        --no-default-browser-check --disable-gpu "data:text/html,<title>Look</title><body style='background:%23ff00ff'>" \
        >"$WORK/$SUITE-chromium.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 80); do query list | grep -q "|chromium|" && break; sleep 0.25; done
    title=$(query list | grep "|chromium|" | head -1 | cut -d'|' -f1)
    query maximize "$title"; sleep 1.5; away; shot chromium
    expect_color "Chromium: the Win95 title bar (Use system title bar), in the scheme's colours" chromium 2 11 800000
    query close "$title"; sleep 1.5
    mkdir -p "$ff/abc.default-esr"
    printf 'user_pref("browser.shell.checkDefaultBrowser", false);\nuser_pref("browser.aboutwelcome.enabled", false);\nuser_pref("datareporting.policy.dataSubmissionEnabled", false);\nuser_pref("browser.startup.homepage_override.mstone", "ignore");\n' \
        >"$ff/abc.default-esr/user.js"
    WAYLAND_DISPLAY=$SOCKET MOZ_ENABLE_WAYLAND=1 firefox --no-remote --profile "$ff/abc.default-esr" \
        "data:text/html,<title>Fox</title><body style='background:%23ff00ff'>" >"$WORK/$SUITE-firefox.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 160); do query list | grep -q "|firefox" && break; sleep 0.25; done
    sleep 2.5
    # (a new profile asks to start maximized, between its first commit and
    # its first drawing: it opens so, title bar at the top)
    query list | grep "|firefox" | grep -q maximized
    expect_true $? "Firefox opens maximized, as it asked" "$(query list | tr '\n' ' ')"
    title=$(query list | grep "|firefox" | head -1 | cut -d'|' -f1)
    away; shot firefox
    expect_color "Firefox: the Win95 title bar (its Title Bar box)" firefox 2 11 800000
    query close "$title"; sleep 1

    # turned off (Control Panel > Display > Appearance): GTK's settings go
    # back to their defaults
    sleep 1; [ "$(query list | wc -l)" -eq 0 ] || query list | cut -d'|' -f1 | while read -r t; do query close "$t"; done
    sleep 1
    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland "$BUILD/win95control" --applet display --tab 2 \
        >"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do query list | grep -q "^Display Properties" && break; sleep 0.25; done
    sleep 1; away; shot control
    expect_pixel "Control Panel > Display > Appearance: Other programs use this look (on)" control 62 427 000000
    pointer click:63,425 wait:0.3 click:241,466 wait:1
    grep -q "^OtherPrograms=false" "$CONFIG/wayland95/settings.ini"
    expect_true $? "(unticked and OK: saved)" "$(grep -A3 Appearance "$CONFIG/wayland95/settings.ini")"
    for _ in $(seq 20); do shell_said "Program look: turned off" && break; sleep 0.25; done
    [ -z "$(gkey gtk-theme)" ] && [ -z "$(gkey font-name)" ]
    expect_true $? "Other programs use this look, off: GTK's settings go back to their defaults" "$(cat "$CONFIG/glib-2.0/settings/keyfile" | tr '\n' ' ')"

    # the session's fonts (wayland95-session's FONTCONFIG_FILE)
    local fc=$REPO/session/wayland95-fonts.conf
    FONTCONFIG_FILE=$fc fc-match -f '%{family[0]}' ':family=sans-serif' | grep -qx "Liberation Sans" \
        && FONTCONFIG_FILE=$fc fc-match -f '%{family[0]}' ':family=system-ui' | grep -qx "Liberation Sans" \
        && FONTCONFIG_FILE=$fc fc-match -f '%{family[0]}' ':family=DejaVu Sans' | grep -qx "DejaVu Sans"
    expect_true $? "the session's fonts: sans-serif and system-ui are Liberation Sans (a named font stays itself)" \
        "$(FONTCONFIG_FILE=$fc fc-match ':family=sans-serif')"
}

# --- X11 programs on a scaled display: drawn at its own pixels -------------------
# (xscale.c) The test display at 125%: the desktop is 1024x640, X11's screen
# 1280x800 at 120 DPI, and an X11 window shown pixel for pixel
stripes_sharp() { # SHOT X Y: ten pixels from X,Y across are only black and white, both
    local c i seen=""
    for i in 0 1 2 3 4 5 6 7 8 9; do
        c=$(pixel "$1" $(($2 + i)) "$3")
        case "$c" in 000000|ffffff) seen="$seen$c " ;; *) return 1 ;; esac
    done
    case "$seen" in *000000*ffffff*|*ffffff*000000*) return 0 ;; esac
    return 1
}
suite_x11sharp() {
    say "x11sharp: X11 programs drawn at a scaled display's own pixels"
    fresh
    displays_write $'[HEADLESS-1]\nScale=1.25'
    export W95INPUT_EXTENT=1024x640 # (the pointer's positions are the desktop's)
    local dims dpi
    dims=$(DISPLAY=$XDISPLAY timeout 10 xdpyinfo 2>/dev/null | sed -n 's/^ *dimensions: *\([0-9x]*\) pixels.*/\1/p')
    [ "$dims" = 1280x800 ]; expect_true $? "X11's screen is the display's own pixels (1280x800, the desktop 1024x640)" "xdpyinfo: $dims"
    dpi=$(DISPLAY=$XDISPLAY xrdb -query 2>/dev/null | sed -n 's/^Xft.dpi:[[:space:]]*//p')
    [ "$dpi" = 120 ]; expect_true $? "and 120 DPI (Xft.dpi), so programs draw at that size" "Xft.dpi: $dpi ($(grep -i "x11 programs" "$CLOG"))"

    start_probe X x11stripes 000000 || return
    local n line x1 x2 py
    n=$(pmark X); pointer click:300,250 wait:0.8 click:340,250 wait:0.5
    x1=$(pevents X "$n" | tr '|' '\n' | grep "^press 1" | sed -n 1p | cut -d' ' -f3)
    x2=$(pevents X "$n" | tr '|' '\n' | grep "^press 1" | sed -n 2p | cut -d' ' -f3)
    py=$(pevents X "$n" | tr '|' '\n' | grep "^press 1" | sed -n 1p | cut -d' ' -f4)
    [ -n "$x1" ] && [ $((x2 - x1)) -eq 50 ]
    expect_true $? "the pointer: 40 desktop pixels are 50 of the X11 window's" "presses at $x1 and $x2"
    away; shot sharp
    stripes_sharp sharp 370 312; expect_true $? "its one-pixel stripes stay sharp (only black and white)" \
        "$(for i in 0 1 2 3 4 5 6 7 8 9; do printf '%s ' "$(pixel sharp $((370 + i)) 312)"; done)"
    local size; size=$(size_of X)
    [ $((${size%x*} % 5)) -eq 0 ] && [ $((${size#*x} % 5)) -eq 0 ]
    expect_true $? "(its size: whole desktop pixels, multiples of 5 X11 pixels)" "size $size"
    # its frame where it is
    expect_color "it has the Win95 frame, in place" sharp $(((300 - x1 * 4 / 5) * 5 / 4 + 2)) $(((250 - py * 4 / 5 - 12) * 5 / 4)) 000080

    # turned off: X11 programs are enlarged instead (the old way)
    printf '[Display]\nSharpX11=false\n' >>"$CONFIG/wayland95/settings.ini"
    sleep 1.5
    dims=$(DISPLAY=$XDISPLAY timeout 10 xdpyinfo 2>/dev/null | sed -n 's/^ *dimensions: *\([0-9x]*\) pixels.*/\1/p')
    [ "$dims" = 1024x640 ]; expect_true $? "Sharp older programs off: X11's screen is the desktop's size" "xdpyinfo: $dims"
    away; shot blurry
    ! stripes_sharp blurry 370 312; expect_true $? "(and the stripes are enlarged: blurred)" \
        "$(for i in 0 1 2 3 4 5 6 7 8 9; do printf '%s ' "$(pixel blurry $((370 + i)) 312)"; done)"
    unset W95INPUT_EXTENT
}

# --- skins (skins/README.md) ----------------------------------------------------
# the frames: another skin's sizes and shape, on open, maximized and snapped
# windows, live; and what's wrong with a skin that isn't used
suite_skins() {
    say "skins: window frames, live switching, missing and broken skins"
    local dir=$WORK/skins good=$REPO/skins/home-panel b reason
    mkdir -p "$dir"; ln -sfn "$good" "$dir/home-panel"; ln -sfn "$REPO/skins/solaris-11" "$dir/solaris-11"; ln -sfn "$REPO/skins/nextstep" "$dir/nextstep"
    local -A why=(
        [no-format]="its Format isn't 1" [format-2]="its Format isn't 1" [no-name]="it has no Name"
        [odd-style]="its Style isn't flat, bevel or square" [bad-color]="Colors/accent isn't a color: cyan"
        [no-face]="Colors/face is missing" [bad-metric]="Metrics/frameTitle isn't a number from 0 to 200: -4"
        [huge-metric]="Metrics/frameTitle isn't a number from 0 to 200: 900" [no-edge]="Colors/edgeShadow is missing" [empty]="its Format isn't 1")
    for b in "${!why[@]}"; do mkdir -p "$dir/$b"; done
    sed '/^Format=/d' "$good/skin.ini" >"$dir/no-format/skin.ini"
    sed 's/^Format=.*/Format=2/' "$good/skin.ini" >"$dir/format-2/skin.ini"
    sed '/^Name=/d' "$good/skin.ini" >"$dir/no-name/skin.ini"
    sed 's/^Style=.*/Style=shiny/' "$good/skin.ini" >"$dir/odd-style/skin.ini"
    sed 's/^accent=.*/accent=cyan/' "$good/skin.ini" >"$dir/bad-color/skin.ini"
    sed '/^face=/d' "$good/skin.ini" >"$dir/no-face/skin.ini"
    sed 's/^frameTitle=.*/frameTitle=-4/' "$good/skin.ini" >"$dir/bad-metric/skin.ini"
    sed 's/^frameTitle=.*/frameTitle=900/' "$good/skin.ini" >"$dir/huge-metric/skin.ini"
    : >"$dir/empty/skin.ini"
    sed '/^edgeShadow=/d' "$REPO/skins/nextstep/skin.ini" >"$dir/no-edge/skin.ini"
    # one with 3D edges, the scheme's colors and a taller title bar
    mkdir -p "$dir/tall"; printf '[Skin]\nFormat=1\nName=Tall\nStyle=bevel\n[Metrics]\nframeTitle=40\n' >"$dir/tall/skin.ini"

    local unread; unread=$(python3 -I "$HERE/readable.py")
    expect_true $? "every skin's text can be read on its colors, and no program's text is left black" "$unread"
    unread=$(python3 -I "$HERE/skinicons.py")
    expect_true $? "Home Panel, Solaris 11 and NeXTSTEP have a drawing for every icon the desktop uses" "$unread"
    export WAYLAND95_SKINS_DIR=$dir
    fresh
    unset WAYLAND95_SKINS_DIR
    start_probe A qt cc0000 || return
    locate_probe A 300 250 || return
    local AX=$PX AY=$PY size W H
    size=$(size_of A); W=${size%x*}; H=${size#*x}

    # live: the frame's outer corner stays, the program's size too
    settings_write "[Appearance]
Skin=home-panel"
    locate_probe A 300 250 || return
    [ "$PX" -eq $((AX - 2)) ] && [ "$PY" -eq $((AY + 4)) ] && [ "$(size_of A)" = "${W}x$H" ]
    expect_true $? "Home Panel's thinner border and taller title, at once, the frame's corner where it was" \
        "at $PX,$PY ($(size_of A)), expected $((AX - 2)),$((AY + 4)) (${W}x$H)"
    local HX=$PX HY=$PY FX=$((PX - 1)) FY=$((PY - 29)) FW=$((W + 2)) FH=$((H + 30)) # the frame
    away; shot flat
    expect_pixel "its top left corner is round (the desktop shows)" flat $FX $FY 000000
    expect_pixel "the top right one too" flat $((FX + FW - 1)) $FY 000000
    expect_pixel "the bottom left corner is square" flat $FX $((FY + FH - 1)) !000000
    expect_pixel "the bottom right one too" flat $((FX + FW - 1)) $((FY + FH - 1)) !000000
    expect_color "the title in the skin's color" flat $((FX + 30)) $((FY + 3)) 173640
    expect_color "with the active window's cyan dot" flat $((FX + 13)) $((FY + 15)) 5ee7f7

    # hit testing: past the round corner resizes, inside it moves
    drag $((FX + 1)) $((FY + 1)) $((FX + 41)) $((FY + 31)); sleep 0.3
    [ "$(size_of A)" = "$((W - 40))x$((H - 30))" ]
    expect_true $? "dragging just past the round corner resizes" "size $(size_of A), expected $((W - 40))x$((H - 30))"
    drag $((FX + 41)) $((FY + 31)) $((FX + 1)) $((FY + 1)); sleep 0.3
    [ "$(size_of A)" = "${W}x$H" ]; expect_true $? "(and back)" "size $(size_of A)"
    drag $((FX + 8)) $((FY + 8)) $((FX + 38)) $((FY + 28)); sleep 0.3
    locate_probe A 300 250 || return
    [ "$PX" -eq $((HX + 30)) ] && [ "$PY" -eq $((HY + 20)) ] && [ "$(size_of A)" = "${W}x$H" ]
    expect_true $? "inside the round corner it's the title bar: it moves" "at $PX,$PY ($(size_of A)), expected $((HX + 30)),$((HY + 20))"
    HX=$PX; HY=$PY
    # (its buttons: 18 wide, 4 apart, 8 from the right)
    pointer click:$((HX + W - 39)),$((HY - 14)) wait:0.6
    [ "$(size_of A)" = "1280x772" ]; expect_true $? "its maximize button maximizes, below the taller title" "size $(size_of A), expected 1280x772"
    away; shot flat-max
    expect_color "maximized, the corner is square" flat-max 0 1 173640

    # live, maximized: the window fills what the other frame leaves
    settings_write "[Appearance]
Skin=windows95"
    [ "$(size_of A)" = "1280x778" ]; expect_true $? "switched while maximized: it fills the screen again" "size $(size_of A), expected 1280x778"
    away; shot back-max
    expect_color "with the Windows 95 title bar" back-max 2 11 000080
    pointer click:$(max_x 0 1280),$(title_y 22) wait:0.6
    [ "$(size_of A)" = "${W}x$H" ]; expect_true $? "restored: its size from before" "size $(size_of A), expected ${W}x$H"
    locate_probe A 300 250 || return
    [ "$PX" -eq $((HX + 2)) ] && [ "$PY" -eq $((HY - 4)) ]
    expect_true $? "and its place (the frame's corner)" "at $PX,$PY, expected $((HX + 2)),$((HY - 4))"
    AX=$PX; AY=$PY

    # live, snapped
    drag $((AX + 60)) $(title_y $AY) 0 $(title_y $AY); sleep 0.5
    [ "$(size_of A)" = "634x772" ]; expect_true $? "(snapped to the left half)" "size $(size_of A)"
    settings_write "[Appearance]
Skin=home-panel"
    [ "$(size_of A)" = "638x770" ]; expect_true $? "switched while snapped: the new frame fits the half" "size $(size_of A), expected 638x770"

    # High Contrast is a color scheme: the skin gives way
    settings_write "[Appearance]
Skin=home-panel
[Accessibility]
highContrast=true"
    [ "$(size_of A)" = "634x772" ]; expect_true $? "High Contrast on: Windows 95's frame" "size $(size_of A), expected 634x772"

    # Solaris 11: a frame 5 wide with a title bar of 20 in it, square corners,
    # window buttons in colors of their own (19x17, 5 apart) and a menu button
    settings_write "[Appearance]
Skin=solaris-11"
    [ "$(size_of A)" = "630x770" ]; expect_true $? "Solaris 11: its frame fits the half too" "size $(size_of A), expected 630x770"
    away; shot solaris
    expect_color "a dark line round it" solaris 200 0 2b2e33
    expect_color "the title bar shades down, to the frame's gray" solaris 200 22 aaafb9
    expect_color "minimize is orange" solaris 575 18 c36d16
    expect_color "maximize green" solaris 599 18 6b7e13
    expect_color "close red" solaris 623 18 9b1610
    # as much of the bar above the buttons as below: they start 4 below the
    # frame's top (its line and 3) and the line round the program is 4 under them
    expect_color "the buttons are in the middle of the bar: its shade above them" solaris 626 3 e1e3e6
    expect_color "their top edge" solaris 626 4 430100
    expect_color "their bottom edge" solaris 626 20 430100
    expect_color "a line of light under them" solaris 626 21 ccced4
    expect_color "the bar below that" solaris 626 23 aaafb9
    expect_color "and the line round the program" solaris 626 24 6c7280
    pointer click:$((5 + 10)),15 wait:0.5; away
    [ "$(size_of A)" = "630x770" ]; expect_true $? "a click on the menu button at the left moves and resizes nothing" "size $(size_of A)"

    # NeXTSTEP: a black line round the window, a title bar of 22 with buttons of
    # 15 at both ends, a bar of 9 along the bottom to resize by
    settings_write "[Appearance]
Skin=nextstep"
    [ "$(size_of A)" = "638x768" ]; expect_true $? "NeXTSTEP: its frame fits the half too" "size $(size_of A), expected 638x768"
    away; shot next
    expect_color "a black line round it" next 200 0 000000
    expect_color "the title bar's light edge" next 200 1 aaaaaa
    expect_color "black in the active window" next 200 10 000000
    expect_color "its dark edge" next 200 21 555555
    expect_color "the minimize button at the left, 3 from the top" next 8 4 ffffff
    expect_color "maximize beside it" next 25 4 ffffff
    expect_color "close at the right" next 625 4 ffffff
    expect_color "as far from the bottom" next 625 18 000000
    expect_color "the bar along the bottom: a dark line" next 300 791 555555
    expect_color "a light one" next 300 792 ffffff
    expect_color "then gray" next 300 795 aaaaaa
    expect_color "a groove where the left corner begins" next 29 796 555555
    expect_color "and the right one" next 610 796 ffffff
    expect_color "with the black line under it" next 300 799 000000
    pointer click:28,11 wait:0.6
    [ "$(size_of A)" = "1280x778" ]; expect_true $? "its maximize button, at the left, maximizes" "size $(size_of A), expected 1280x778"
    pointer click:26,10 wait:0.6
    [ "$(size_of A)" = "638x768" ]; expect_true $? "and restores" "size $(size_of A), expected 638x768"

    # a skin with 3D edges and the scheme's colors
    settings_write "[Appearance]
Skin=tall
activeTitle=#800000
activeTitle2=#800000"
    away; shot tall
    [ "$(size_of A)" = "634x754" ]; expect_true $? "a skin with only a taller title bar" "size $(size_of A), expected 634x754"
    expect_pixel "keeps the color scheme's colors" tall 320 6 800000
    expect_pixel "and the 3D edges" tall 0 0 ffffff

    # anything wrong with it: Windows 95, and the log says why
    for b in nosuch ../skins/home-panel "${!why[@]}"; do
        settings_write "[Appearance]
Skin=home-panel"
        settings_write "[Appearance]
Skin=$b"
        reason=${why[$b]:-"there's no such skin"}
        [ "$(size_of A)" = "634x772" ] && grep -qF "skin \"$b\": $reason" "$CLOG"
        expect_true $? "skin \"$b\": Windows 95 instead ($reason)" "size $(size_of A); $(grep -F "skin \"$b\":" "$CLOG" | tail -1)"
    done
}
# the shell and the programs, switched in Control Panel > Display
suite_skinswitch() {
    say "skinswitch: Control Panel > Display > Appearance > Skin, on the whole desktop"
    [ -x "$SHELL_BIN" ] || { bad "win95shell" "not built"; return; }
    # beside Home Panel, the same with one icon only: Start's
    local dir=$WORK/switchskins; mkdir -p "$dir/partial/icons"
    ln -sfn "$REPO/skins/home-panel" "$dir/home-panel"; ln -sfn "$REPO/skins/solaris-11" "$dir/solaris-11"; ln -sfn "$REPO/skins/nextstep" "$dir/nextstep"
    sed 's/^Name=.*/Name=Partial/' "$REPO/skins/home-panel/skin.ini" >"$dir/partial/skin.ini"
    cp "$REPO/skins/home-panel/icons/start.svg" "$dir/partial/icons/"
    export WAYLAND95_SKINS_DIR=$dir
    fresh
    local ini=$CONFIG/wayland95/settings.ini
    # a color scheme and desktop color of one's own, to come back to
    local mine="[Appearance]
Scheme=Brick
face=#c2bfa5
menu=#c2bfa5
activeTitle=#800000
activeTitle2=#c06050"
    settings_write "$mine
[Display]
BackgroundColor=#400000
[Taskbar]
ShowClock=false
[Keyboard]
CursorFlashTime=0"
    # another company's program: an icon of its own, half red, half green
    local data=$WORK/home-$SUITE/.local/share; mkdir -p "$data/applications"
    magick -size 24x48 xc:'#e01010' xc:'#10a010' +append "$data/two.png"
    printf '[Desktop Entry]\nType=Application\nName=Probe\nExec=true\nIcon=%s\n' "$data/two.png" >"$data/applications/w95probe-qt.desktop"
    start_shell || return
    start_probe P qt 101319 || return
    away; shot own-icon
    expect_color "another program's icon in the taskbar: its own colors" own-icon 86 783 e01010
    expect_color "(both of them)" own-icon 94 783 10a010
    settings_write "$(cat "$ini")
[Appearance]
Skin=home-panel"
    sleep 0.8; away; shot tinted-icon
    local left right; left=$(pixel tinted-icon 96 776); right=$(pixel tinted-icon 104 776)
    [ $((16#${left:0:2})) -lt $((16#${left:4:2})) ] && [ $((16#${right:0:2})) -lt $((16#${right:4:2})) ] && [ "$left" != "$right" ]
    expect_true $? "with Home Panel both are shades of its cyan, still told apart" "$left and $right"
    query close P; sleep 0.8
    settings_write "$mine
[Display]
BackgroundColor=#400000
[Taskbar]
ShowClock=false
[Keyboard]
CursorFlashTime=0"
    sleep 0.5; away; shot before
    expect_pixel "before: the color scheme's taskbar" before 640 783 c2bfa5
    expect_pixel "and desktop" before 640 400 400000
    expect_pixel "Windows 95's own icons: Start's" before 20 776 ff0000
    expect_pixel "and My Computer's" before 38 20 008080

    XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland "$BUILD/win95control" --applet display --tab 2 \
        >"$WORK/$SUITE-control.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do query list | grep -q "^Display Properties" && break; sleep 0.25; done
    sleep 1
    # the Skin list's second: Home Panel; Apply
    pointer click:300,273 wait:0.5 click:200,314 wait:0.5; away; shot chosen
    expect_color "choosing Home Panel shows it in the preview" chosen 300 220 12151c
    expect_pixel "(not applied yet)" chosen 640 783 c2bfa5
    pointer click:403,466 wait:1.2; away; shot home
    grep -qx "Skin=home-panel" "$ini"; expect_true $? "Apply saves it" "$(tr '\n' ' ' <"$ini")"
    grep -qx "Scheme=Brick" "$ini" && grep -qix "face=#c2bfa5" "$ini" && grep -qix "BackgroundColor=#400000" "$ini"
    expect_true $? "and leaves the color scheme and desktop as they were" "$(tr '\n' ' ' <"$ini")"
    expect_color "at once: the taskbar" home 640 776 0d1118
    expect_color "round it the backdrop shows" home 640 798 05070d
    expect_color "the desktop is the skin's" home 640 400 07080e
    expect_pixel "the skin's icons: Start's" home 20 776 !ff0000
    expect_pixel "and My Computer's" home 38 20 !008080
    expect_color "the open window's body (Display Properties)" home 100 470 12151c
    expect_color "and its frame" home 200 33 173640

    # the taller taskbar's room: a maximized window ends above it
    start_probe A qt 101319 || return
    query maximize A; sleep 0.6
    [ "$(size_of A)" = "1280x724" ]; expect_true $? "a maximized window ends above the floating taskbar" "size $(size_of A), expected 1280x724"
    pointer click:35,776 wait:0.8; away; shot start
    expect_color "the Start menu opens above it, without the sidebar" start 130 745 101319
    pointer key:Escape wait:0.4
    query close A; sleep 0.6
    # a wallpaper color chosen here is this skin's alone
    pointer click:85,76 wait:0.5 click:329,280 wait:0.3 click:401,471 wait:1
    grep -A9 "^\[Skin-home-panel\]" "$ini" | grep -q "^BackgroundColor=" && grep -qix "BackgroundColor=#400000" "$ini"
    expect_true $? "a desktop color chosen with this skin is kept apart from the other's" "$(tr '\n' ' ' <"$ini")"

    # and back
    pointer click:252,76 wait:0.5 click:300,278 wait:0.5 click:200,301 wait:0.5 click:401,471 wait:1.2; away; shot after
    grep -qx "Skin=windows95" "$ini"; expect_true $? "Windows 95 chosen again" "$(tr '\n' ' ' <"$ini")"
    expect_pixel "the taskbar is the color scheme's" after 640 783 c2bfa5
    expect_pixel "and so is the desktop" after 640 400 400000
    expect_color "the window's title too" after 45 53 800000
    query maximize "Display Properties"; query close "Display Properties"; sleep 0.8; away; shot closed
    [ "$(magick "$WORK/$SUITE-before.png" "$WORK/$SUITE-closed.png" -alpha off -compose difference -composite -format '%[fx:round(maxima*255)]' info:)" -le 3 ]
    expect_true $? "with the window closed the desktop is what it was, pixel for pixel" "see $SUITE-before.png, $SUITE-closed.png"

    # a skin with one icon only
    settings_write "$mine
Skin=partial"
    sleep 0.5; away; shot partial
    expect_pixel "a skin with only Start's icon: that one is the skin's" partial 20 776 !ff0000
    expect_pixel "and the others Windows 95's" partial 38 20 008080

    # Solaris 11: the menu button at the left of a window's title bar
    settings_write "$mine
Skin=solaris-11"
    start_probe M qt cc0000 || return
    locate_probe M 300 250 || return
    away; shot solaris
    expect_color "Solaris 11: the taskbar shades from dark to light" solaris 640 797 f3f3f3
    query maximize M; sleep 0.8; away; shot solaris-max
    expect_color "maximized, the bar is 1 pixel above the close button" solaris-max 1266 0 d9dce0
    expect_color "its top edge is on the screen" solaris-max 1266 1 430100
    query maximize M; sleep 0.8
    pointer click:$((PX + 9)),$((PY - 10)) wait:0.8; away; shot solaris-menu
    expect_color "the menu button opens the window menu, below the title bar" solaris-menu $((PX + 8)) $((PY + 8)) eff0f2
    pointer key:Escape wait:0.4
    query close M; sleep 0.6

    # its Start button: a curved, shaded one with the icon only
    away; shot solaris-start
    pointer click:1,798 wait:0.8; away; shot solaris-start-open
    pointer key:Escape wait:0.5; away; shot solaris-start-closed
    expect_color "its Start button: shaded" solaris-start 6 783 e9eaee
    expect_color "from the bar's top edge" solaris-start 6 769 fafafb
    expect_color "to its bottom one" solaris-start 6 798 f4f7fc
    expect_color "its right side bends out in the middle" solaris-start 51 783 6f7482
    expect_color "(not at the top)" solaris-start 51 770 97989a
    expect_color "and its left side is the screen's edge, all the way down" solaris-start 0 783 e9eaee
    expect_color "(at the top)" solaris-start 0 769 fafafb
    expect_color "(at the bottom)" solaris-start 0 798 f4f7fc
    expect_color "with no words" solaris-start 80 783 c1c1c2
    # small icons: those in the notification area have lines a whole pixel wide
    local solid; solid=$(magick "$WORK/$SUITE-solaris-start.png" -crop 100x30+1180+769 +repage txt: | grep -ci '#34495F')
    [ "$solid" -ge 10 ]; expect_true $? "its small icons' lines are on whole pixels" "$solid pixels in the lines' own color"
    expect_color "a click in the very corner of the screen opens the menu" solaris-start-open 120 730 eff0f2
    expect_color "with the button blue meanwhile" solaris-start-open 6 783 a6bacd
    expect_color "and not afterwards" solaris-start-closed 6 783 e9eaee
    # its tabs: all as high as the chosen one, with room above their text
    HOME=$WORK/home-$SUITE XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        "$BUILD/win95control" --applet taskbar >"$WORK/$SUITE-tabs.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 40); do query list | grep -q "^Taskbar Properties|" && break; sleep 0.25; done
    sleep 1; query maximize "Taskbar Properties"; sleep 0.8; away; shot solaris-tabs
    expect_color "Solaris 11: the chosen tab's top edge" solaris-tabs 40 28 4a5f73
    expect_color "the other tab is as high" solaris-tabs 160 28 6c7280
    local room; room=$(magick "$WORK/$SUITE-solaris-tabs.png" -crop 120x4+122+29 +repage -colorspace gray -format '%[fx:round(minima*255)]' info:)
    [ "$room" -ge 230 ]; expect_true $? "with 4 pixels between it and the text" "something as dark as $room there"
    expect_color "(then the text)" solaris-tabs 160 33 2b2e33
    query close "Taskbar Properties"; sleep 0.6

    # a missing skin: the shell and the programs fall back as the frames do
    settings_write "$mine
Skin=nosuch
[Display]
BackgroundColor=#400000"
    sleep 0.5; away; shot missing
    expect_pixel "a missing skin: Windows 95 with the color scheme" missing 640 783 c2bfa5
    shell_said 'skin "nosuch": there.s no such skin; using Windows 95'
    expect_true $? "(the shell says why)" "$(tail -3 "$WORK/$SUITE-shell.log")"
    unset WAYLAND95_SKINS_DIR
}
# A Studio app's buttons with each skin (AppButton.qml): the one Enter presses
# has a black frame only where Windows 95's look does.
suite_studiobuttons() {
    say "studiobuttons: a Studio app's default, disabled and focused buttons, with each skin"
    [ -x "$BUILD/win95apprun" ] || { bad "win95apprun" "not built"; return; }
    fresh
    start_shell || return
    STHOME=$WORK/home-$SUITE
    rm -rf "$STHOME"; mkdir -p "$STHOME"; cp "$REPO/tests/studio/buttons.w95proj" "$STHOME/"
    export WAYLAND95_SKINS_DIR=$REPO/skins
    local skin
    for skin in none home-panel solaris-11 nextstep; do
        settings_write "[Appearance]
Skin=$skin"
        sleep 0.6
        ( cd "$STHOME" && HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
            exec "${APPRUN:-$BUILD/win95apprun}" buttons.w95proj >"$WORK/$SUITE-app.log" 2>&1 ) &
        PIDS+=($!)
        for _ in $(seq 40); do query list | grep -q "^Buttons|" && break; sleep 0.25; done
        sleep 1
        away; shot "$skin"
        pointer key:Tab wait:0.4; away; shot "$skin-tab1"
        pointer key:Tab wait:0.4; away; shot "$skin-tab2"
        query close Buttons; sleep 0.8
    done
    # a program that's running when the skin changes looks as one started with it
    settings_write "[Appearance]
Skin=none"
    sleep 0.6
    ( cd "$STHOME" && HOME=$STHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        exec "${APPRUN:-$BUILD/win95apprun}" buttons.w95proj >"$WORK/$SUITE-app.log" 2>&1 ) &
    PIDS+=($!)
    for _ in $(seq 40); do query list | grep -q "^Buttons|" && break; sleep 0.25; done
    sleep 1
    settings_write "[Appearance]
Skin=solaris-11"
    sleep 1.5; away; shot live
    # (it opened inside Windows 95's frame, 2 pixels narrower at the left)
    magick "$WORK/$SUITE-live.png" -crop 240x90+47+60 +repage "$WORK/$SUITE-live-crop.png"
    magick "$WORK/$SUITE-solaris-11.png" -crop 240x90+45+60 +repage "$WORK/$SUITE-started-crop.png"
    local off; off=$(magick compare -fuzz 1.2% -metric AE "$WORK/$SUITE-live-crop.png" "$WORK/$SUITE-started-crop.png" null: 2>&1 | cut -d' ' -f1)
    [ "$off" = 0 ]; expect_true $? "Solaris 11 chosen while the program runs: its buttons and text are as if started with it" "$off pixels differ: $SUITE-live.png, $SUITE-solaris-11.png"
    query close Buttons; sleep 0.8
    # its text: strokes on whole pixels, gray and not in the colors of a smoothed
    # one, and charcoal, not black ("Close", on an almost gray button)
    local tint dark
    tint=$(magick "$WORK/$SUITE-solaris-11.png" -crop 34x12+216+82 +repage -colorspace HSV -channel S -separate -format '%[fx:round(maxima*100)]' info:)
    [ "$tint" -le 30 ]; expect_true $? "Solaris 11's text has no colored edges" "the most colorful pixel: $tint%"
    dark=$(magick "$WORK/$SUITE-solaris-11.png" -crop 34x12+216+82 +repage -colorspace gray -format '%[fx:round(minima*255)]' info:)
    [ "$dark" -ge 38 ] && [ "$dark" -le 60 ]; expect_true $? "it's charcoal, and its strokes are as dark as that" "the darkest pixel: $dark, expected about 46"
    unset WAYLAND95_SKINS_DIR
    expect_color "Windows 95: a black frame round the default button" none 63 75 000000
    expect_color "it goes to the one with the keyboard" none-tab2 183 75 000000
    expect_color "which has the dotted line" none-tab2 187 85 000000
    expect_color "Solaris 11: no frame round the default button's corner" solaris-11 63 75 e8e9ed
    expect_color "it's shaded blue" solaris-11 72 90 a8bcce
    expect_color "nor round a disabled one's" solaris-11 63 119 e8e9ed
    expect_color "which isn't blue" solaris-11 72 134 e9eaee
    expect_color "with the keyboard on another, that one is blue" solaris-11-tab2 192 90 a8bcce
    expect_color "with a dotted line in it" solaris-11-tab2 187 79 4a5f73
    expect_color "(dots, not a line)" solaris-11-tab2 188 79 e2e9ef
    expect_color "and the default one is plain" solaris-11-tab2 72 90 e9eaee
    expect_color "Home Panel: no frame round the default button's corner" home-panel 63 75 12151c
    expect_color "it's in the accent color" home-panel 72 90 1e373f
}

# --- pictures of the desktop, to compare two builds or two skins ------------------
# Not a test (it isn't in ALL): the same scenes saved to $LOOK_DIR, with what
# changes by itself (the clock, the text cursor) turned off. Two builds that
# should look the same: tests/look-compare.sh. LOOK_SKIN: that skin's.
look_settings() { # EXTRA-APPEARANCE-LINES
    settings_write "[Appearance]
${LOOK_SKIN:+Skin=$LOOK_SKIN}
$1
[Taskbar]
ShowClock=false
[ScreenSaver]
Name=blank
[Keyboard]
CursorFlashTime=0"
    sleep 0.4
}
look_app() { # PROGRAM ARGS...: started in the test's home, its window waited for
    local app=$1 n; shift
    n=$(windows_of "$app")
    HOME=$FHOME XDG_CONFIG_HOME=$CONFIG WAYLAND_DISPLAY=$SOCKET QT_QPA_PLATFORM=wayland DBUS_SESSION_BUS_ADDRESS=$SHELL_BUS \
        WAYLAND95_TEST_AGENTS_ON_SESSION_BUS=1 "$BUILD/$app" "$@" >>"$WORK/$SUITE-apps.log" 2>&1 &
    PIDS+=($!)
    for _ in $(seq 60); do [ "$(windows_of "$app")" -gt "$n" ] && break; sleep 0.25; done
    sleep 1.5
}
look_close() { # every window
    query list | cut -d'|' -f1 | while read -r t; do query close "$t"; done
    for _ in $(seq 20); do [ -z "$(query list)" ] && break; sleep 0.25; done
    sleep 0.4
}
look() { away; sleep 0.3; in_compositor grim "$LOOK_DIR/$1.png"; }
look_start() { # a desktop with the same few files in its home
    say "$SUITE: pictures to compare, in ${LOOK_DIR:-LOOK_DIR, not set}"
    [ -n "${LOOK_DIR:-}" ] || return 1
    mkdir -p "$LOOK_DIR"
    fresh
    start_shell || return 1
    FHOME=$WORK/home-look
    mkdir -p "$FHOME/Documents" "$FHOME/Music" "$FHOME/Pictures"
    printf 'Notes for the week\n\n- water the plants\n- fix the gate\n' >"$FHOME/notes.txt"
    head -c 5000 /dev/zero >"$FHOME/data.bin"
    find "$FHOME" -exec touch -h -d '2026-01-02 03:04:05' {} +
    look_settings ""
}
suite_look() { # the desktop itself, and window frames
    look_start || return
    look desktop
    start_menu; look start
    pointer key:p wait:0.8; look start-programs
    pointer key:Escape key:Escape wait:0.5
    start_menu key:r; look run; pointer key:Escape wait:0.5
    start_menu key:u key:u key:Return wait:0.6; look shutdown; pointer key:Escape wait:0.5
    pointer click:640,300,right wait:0.6; look desktop-menu; pointer key:Escape wait:0.4
    notify -t 60000 -a "Look" "A notification" "The same in both." >/dev/null 2>&1; sleep 1; look notification
    close_notes; sleep 0.8
    start_probe A qt cc0000; start_probe B qt 0000cc; start_probe X x11 00cc00
    look frames
    query maximize B; sleep 0.8; look maximized
}
suite_lookprograms() {
    look_start || return
    look_app win95files "$FHOME"; look files
    # its address and the free space are different every time: painted over
    magick "$LOOK_DIR/files.png" -fill gray -draw "rectangle 96,110 676,130" -draw "rectangle 300,494 662,514" "$LOOK_DIR/files.png"
    pointer key:alt+F4 wait:0.8
    look_app win95notepad "$FHOME/notes.txt"; look notepad
    pointer click:55,66 wait:0.6; look notepad-menu; pointer key:Escape wait:0.4 key:alt+F4 wait:0.8
    look_app win95calc; look calc; look_close
    look_app win95volume; look volume; look_close
}
suite_lookapps1() { # the rest of the programs
    look_start || return
    magick -size 320x200 gradient:orange-navy "$FHOME/Pictures/one.png"; magick -size 200x200 gradient:white-green "$FHOME/Pictures/two.png"
    printf '# Plan\n\nSome *text*, a [link](https://example.org) and `code`.\n\n- one\n- two\n\n> quoted\n\n| a | b |\n|---|---|\n| 1 | 2 |\n' >"$FHOME/plan.md"
    look_app win95calc; pointer key:alt+v wait:0.4 key:s wait:0.6; look calc-scientific; look_close
    W95_GAMES_SEED=7 look_app win95mines; pointer click:200,200 wait:0.5; look mines; look_close
    W95_GAMES_SEED=7 look_app win95solitaire; look solitaire; look_close
    look_app win95markdown "$FHOME/plan.md"; look markdown; look_close
    look_app win95photos "$FHOME/Pictures"; sleep 1; look photos; look_close
    look_app win95photos "$FHOME/Pictures/one.png"; sleep 1; look photos-one; look_close
    look_app win95terminal; look terminal; look_close
    look_app win95archive; look archive; look_close
    look_app win95calendar; look calendar; look_close
    look_app win95sysmon; look sysmon; look_close
}
suite_lookapps2() {
    look_start || return
    look_app win95studio; sleep 1; look studio; look_close
    look_app win95tradinglab; sleep 1; look tradinglab; look_close
    look_app win95athenaeum; sleep 1; look athenaeum; look_close
    look_app win95imagewriter; look imagewriter; look_close
    look_app win95keyring; look keyring; look_close
    look_app win95netmanager; look netmanager; look_close
    look_app win95disks; look disks; look_close
    look_app win95machines; look machines; look_close
    look_app win95email; look email; look_close
    look_app win95repos; look repos; look_close
    look_app win95web about:blank; sleep 1; look web; look_close
}
suite_lookcontrol() {
    look_start || return
    look_app win95control; look control; look_close
    local t
    for t in 0 1 2 3; do look_app win95control --applet display --tab $t; look display-$t; look_close; done
    look_app win95control --applet mouse; look mouse; look_close
    look_app win95control --applet taskbar; look taskbar; look_close
    look_app win95control --applet keyboard; look keyboard
}
suite_lookschemes() { # every color scheme, over the same few windows
    look_start || return
    start_probe C qt 336699
    look_app win95notepad "$FHOME/notes.txt"; look_app win95calc
    local name colors
    while IFS='|' read -r name colors; do
        look_settings "Scheme=$name
$(echo "$colors" | tr ' ' '\n')"
        start_menu; look "scheme-$(echo "$name" | tr ' ' '-')"; pointer key:Escape wait:0.3
    done < <(python3 -I "$HERE/schemes.py" "$REPO/apps/common/wayland95settings.cpp")
}

ALL=(input firefox windows popups x11 x11sharp clipboard qt frames skins skinswitch snap places programlook alttab settings taskbar layout traylayout shell startitems dialogs notifications clipboardtray session screensaver power capture accessibility windowkeys shellstart timezone network games files filemove find repos markdown markdownscroll startup dbusview drives backup machines calc email web dbservices nginx samba logon loginscreen studio studioplayer studiobuttons studiomcp studiopanes studioforms studiodebug studioicons studioimport studioapi studioai studiograph studiostock studiogit studiochats studioassist studiohelp monitors screen classic vscode)
# none may be left off that list (but the look* ones, which only make pictures)
for s in $(declare -F | sed -n 's/^declare -f suite_//p' | grep -v '^look'); do
    case " ${ALL[*]} " in *" $s "*) ;; *) echo "suite_$s isn't in ALL: a full run would leave it out" >&2; exit 2 ;; esac
done
if [ $# -eq 0 ]; then SUITES=("${ALL[@]}"); else SUITES=("$@"); fi
for s in "${SUITES[@]}"; do
    SUITE=$s
    if declare -f "suite_$s" >/dev/null; then "suite_$s"; else bad "suite $s" "no such suite"; fi
done
SUITE=all
say "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
